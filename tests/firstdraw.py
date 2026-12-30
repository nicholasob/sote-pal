"""Graphics submissions and simulated interrupts for the first three frames.

The CPU builds and submits a real task. Only the addresses and lengths of
microcode transfers are checked. Neither graphics processor executes here.
"""
import struct

import bootlevel
import contexts
import framecalls
import lightcalls
import mainpad
import matrixcalls
import os_calls
from resources import GUARD, RAM

RENDER, SCENE = 0x800BC3D0, 0x800BBD4C
WAIT_SP, WAIT_DP = 0x80013358, 0x800133D0
CLEAR_ROUTINES = {
    # Frame buffers, view matrices, lighting, clearing, task setup.
    RENDER, 0x800BB5F8, 0x800BB5D4, 0x800BB4E0, 0x80010F10, 0x800BB1F0,
    framecalls.INIT, framecalls.SEGMENT, framecalls.LIGHTS, framecalls.PREPARE,
    lightcalls.CLEAR_FRAME, 0x800BC260,
    # Queue processing, submission, busy flags and their waits.
    0x800135D0, 0x80013828, 0x8001332C, 0x80013398, 0x800133A4, 0x80013418,
    # Task conversion, load and start, status, PC and DMA.
    0x800C09C0, 0x800C0ADC, 0x800C0C3C, 0x800C9E40, 0x800C9E50, 0x800C9E90, 0x800C9F20,
}

RENDER_RETURN = 0x800194D4
VIEW_ROUTINES = {
    SCENE, 0x800088A0, 0x8000D830, 0x8000D8C4, 0x8000D940, 0x800114F8,
    0x8001CF20, 0x8001E44C, 0x8001E574, 0x80021190, 0x80024208, 0x80025F98,
    0x800BD6D4, 0x800BC6D0, 0x800BD864,
}
END_FRAME, AFTER_SWAP = 0x800BC4B0, 0x80019598
THIRD_PASS, NEXT_BUFFER = 0x800BBDD0, 0x800C3520
SWAP_ROUTINES = {END_FRAME, 0x800BB720, 0x8001C140, NEXT_BUFFER, 0x800C3560}
ROUTINES = CLEAR_ROUTINES | VIEW_ROUTINES | SWAP_ROUTINES | {THIRD_PASS}

SP, SP_PC, MI_MODE = 0x04040000, 0x04080000, 0x04300000
SP_STATUS = SP + 0x10
DMEM_TASK, IMEM = 0x04000FC0, 0x04001000
TASK, BOOT, BOOT_SIZE = 0x801957B0, 0x800CEE60, 0xD0
LOAD, LAUNCH, DONE = 0x2B00, 0x125, 0x243
SP_IRQ, DP_IRQ = 1, 32
DYNAMIC, STRIDE = 0x80116FA0, 0x139C8
LIST = DYNAMIC + 0x148
VIEW, DRAM_STACK, FIFO, YIELD = 0x801944E0, 0x801900E0, 0x801904E0, 0x80194720
PICTURE_SIZE = 320 * 240 * 2
COLOR = 0x80400000 - PICTURE_SIZE
DEPTH = bootlevel.DIRECTORY
QUEUE, MESSAGES = 0x801145C0, 0x801145D8


def _f32(x):
    return struct.unpack(">f", struct.pack(">f", x))[0]


def check_matrices(vm, verify, bank):
    """Recompute the product with one rounding per single-precision operation."""
    def matrix(offset):
        return [struct.unpack(">4f", vm.mem_read(VIEW - RAM + offset + row * 16, 16))
                for row in range(4)]

    def dot(row, col):
        value = 0.0
        for a, b in zip(row, col):
            value = _f32(value + _f32(a * b))
        return value

    view, projection = matrix(0x40), matrix(0xC0)
    identity = [[float(i == j) for j in range(4)] for i in range(4)]
    product = [[dot(row, col) for col in zip(*projection)] for row in view]
    for i, rows in enumerate((projection, view, identity, product)):
        verify(bank + i * 64, matrixcalls._pack_fixed(rows))
    norm = vm.mem_read(VIEW - RAM + 0x100, 2)
    verify(bank + 0x140, norm)
    return int.from_bytes(norm, "big")


def scene_tail(address, corners):
    """Check all display words emitted after the second setup list."""
    # The two overlay passes bracket the scene tree. With hidden sprites
    # and a blank HUD they still set and restore the draw modes.
    render_mode = (3 << 26) | (3 << 24) | (2 << 18) | (2 << 16) | 0x7008
    begin = mainpad._words(
        0xE7000000, 0, 0xBA001402, 0, 0xBB000001, 0x80008000, 0xB9000002, 0,
        0xBA001301, 0, 0xBA000C02, 0, 0xBA000903, 6 << 9, 0xBA001102, 0,
        0xBA001001, 0, 0xBA000E02, 0, 0xB900031D, render_mode)
    end = mainpad._words(0xBB000000, 0x80008000, 0xFCFFFFFF, 0xFFFE793C)
    overlay = (begin + mainpad._words(0xBA000602, 2 << 6) +
               end + mainpad._words(0xBA001301, 1 << 19))
    address += len(overlay)
    # A visible root with eight corners calls its embedded sublist, skips
    # over it on return, and pops the matrix left on the stack by that list.
    node = b""
    if corners:
        node = mainpad._words(
            0x06000000, address + 16, 0x06010000, address + 48,
            0x01040040, 0x800E9078, 0x0400107F, corners,
            0xBE000000, 8 * 40, 0xB8000000, 0, 0xBD000000, 0)
    return overlay + node + overlay + begin + end, address + 16


def check_writeback(trace):
    writes = [op[2] & 0xFFFFFFFF for op in trace if op[:2] == ("cpuCache", 0x19)]
    if writes[-4:] != list(range(TASK, TASK + 64, 16)):
        raise ValueError("missing writeback of the task")


class Graphics:
    """Respond to CPU register accesses and signal completion at the wait loops."""

    def __init__(self, vm, verify, test, case):
        self.vm, self.verify, self.test = vm, verify, test
        self.root, self.corners = case["root"], case["corners"]
        self.irqs = [SP_IRQ | DP_IRQ] if test.together else [SP_IRQ, DP_IRQ]
        self.passes = 1 if test.stop == SCENE else 2 + int(test.third)
        self.events = self.irqs * self.passes
        self.waits, self.acks, self.lengths = {}, [], []
        self.prepared = self.launched = self.checked = 0
        self.status = 1  # halted
        self.busy = False
        self.frame = -1
        self.prior_audio = False
        self.end = mainpad._words(0xE9000000, 0, 0xB8000000, 0)
        self.guards = [(DYNAMIC - 8, GUARD[:8]), (DRAM_STACK, GUARD), (FIFO, GUARD), (YIELD, GUARD)]
        self.previous = []
        # Guard both command banks, including whichever one is inactive.
        for offset in (0, STRIDE):
            tails = self.make_tails(LIST + offset, COLOR)[0]
            stop = LIST + offset + 13 * 8 + len(self.end)
            self.guards.extend(((DYNAMIC + offset + 0x100, GUARD * 4),
                                (DYNAMIC + offset + STRIDE - 24, GUARD),
                                (stop + len(tails[1]), GUARD * 4)))
            prefix = len(tails[0]) + 13 * 8 + len(self.end)
            original = bytes(prefix) + GUARD * 4
            self.previous.append(original)
            vm.mem_write(LIST + offset - RAM, original)
        for address, data in self.guards:
            vm.mem_write(address - RAM, data)
        vm.mem_write(DYNAMIC + STRIDE - RAM, GUARD)
        vm.mem_write(COLOR - RAM, GUARD)

    def check_scheduler(self, first, running):
        flags = (0, 1) if running else (1, 0)
        done = int(self.prior_audio)
        self.verify(0x800D3E80, mainpad._words(*flags, 0, 0, 0, done, 0, 1, 1, 0, 0))
        self.verify(QUEUE, mainpad.QUEUE_FMT.pack(contexts.SENTINEL, contexts.SENTINEL,
                                                0, first + done, 20, MESSAGES))
        slots = [1] * done + [1, 2] * (first // 2) + [1] * (first % 2)
        self.verify(MESSAGES, mainpad._words(*slots, 0))

    def make_tails(self, start, color):
        fill = 0x00010001 if self.test.color else None
        clear = lightcalls.clear_commands(DEPTH - RAM, color - RAM, 2, fill)
        scene, node = scene_tail(start + 13 * 8, self.corners if self.test.scene else None)
        return (clear, scene, b""), node

    def begin_frame(self):
        self.frame += 1
        if self.frame >= self.test.frames or self.checked != self.frame * self.passes:
            raise ValueError("unexpected render iteration")
        self.bank = DYNAMIC + (self.frame % 2) * STRIDE
        self.start = self.bank + 0x148
        self.color = COLOR - (self.frame % 3) * PICTURE_SIZE
        self.tails, self.node = self.make_tails(self.start, self.color)
        self.verify(self.start, self.previous[self.frame % 2])

    def prepare(self):
        if self.prepared >= self.test.frames * self.passes or self.prepared != self.checked or self.busy:
            raise ValueError("unexpected graphics task")
        if not self.status & 1 or self.acks != [SP_IRQ, DP_IRQ] * self.prepared:
            raise ValueError("task started before graphics completion")
        self.load_task()

    def load_task(self):
        self.prepared += 1
        self.pc = self.mem = self.dram = self.dmem = None
        self.dmas = []
        self.waits = {WAIT_SP: 0, WAIT_DP: 0}
        self.status = 0x41  # halted, interrupt on break

    def read_status(self):
        # Expose one busy poll for each transfer.
        status = self.status | (4 if self.busy else 0)
        self.busy = False
        return status

    def write(self, address, value, pending):
        if address == SP:
            self.mem = value
        elif address == SP + 4:
            self.dram = value
        elif address == SP + 8:
            dma = self.mem, self.dram, value + 1
            transfers = ((DMEM_TASK, TASK - RAM, 64), (IMEM, BOOT - RAM, BOOT_SIZE))
            if self.launched == self.prepared or self.busy or len(self.dmas) >= 2 or transfers[len(self.dmas)] != dma:
                raise ValueError(f"unexpected SP transfer {dma}")
            if self.mem == DMEM_TASK:
                self.dmem = bytes(self.vm.mem_read(self.dram, 64))
            self.dmas.append(dma)
            self.busy = True
        elif address == SP_PC and self.status & 1:
            self.pc = value
        elif address == SP_STATUS and value == LOAD:
            self.prepare()
        elif address == SP_STATUS and value == LAUNCH:
            if self.busy or self.pc != IMEM or len(self.dmas) != 2 or self.launched + 1 != self.prepared:
                raise ValueError("premature SP launch")
            self.launched += 1
            self.status &= ~1
        elif address == SP_STATUS and value == 8 and pending & SP_IRQ:
            self.acks.append(SP_IRQ)
            return pending & ~SP_IRQ
        elif address == MI_MODE and value == 0x800 and pending & DP_IRQ:
            self.acks.append(DP_IRQ)
            return pending & ~DP_IRQ
        else:
            raise ValueError(f"invalid graphics register write {address:08X}={value:08X}")
        return pending

    def pause(self, pc):
        # Visit the loop twice to include one genuine empty-queue poll.
        self.waits[pc] += 1
        if self.waits[pc] > 3:
            raise ValueError(f"interrupt did not clear wait at {pc:08X}")
        return self.waits[pc] == 2

    def interrupt(self, pc, trace):
        if pc == WAIT_DP:
            if self.test.together or self.acks != [SP_IRQ, DP_IRQ] * (self.launched - 1) + [SP_IRQ]:
                raise ValueError("unexpected DP wait")
            self.check_scheduler(len(self.acks), False)
            return DP_IRQ

        if self.launched != self.prepared or self.status != 0x40:
            raise ValueError("SP wait without a running task")
        # Pass two is submitted asynchronously and checked on return from
        # rendering. The first and optional third pass wait immediately.
        if self.launched != self.frame * self.passes + 2:
            self.check_submission(trace)
        elif self.checked != self.launched:
            raise ValueError("unexpected blocking second pass")
        self.check_scheduler(len(self.acks), True)
        self.status = DONE
        return self.irqs[0]

    def check_submission(self, trace):
        if self.launched != self.checked + 1 or self.status != 0x40:
            raise ValueError("missing SP launch")
        verify = self.verify
        norm = check_matrices(self.vm, verify, self.bank)
        self.setup = framecalls.setup_commands(self.bank, DEPTH - RAM, norm)
        data = self.setup + self.tails[self.checked % self.passes] + self.end
        length = len(data)
        # A shorter replacement cannot change the rest of the preceding list.
        self.previous[self.frame % 2] = data + self.previous[self.frame % 2][length:]
        self.lengths.append(length // 8)
        self.checked += 1
        verify(self.start, self.previous[self.frame % 2])
        verify(framecalls.CURSOR, mainpad._words(self.start + length))
        verify(framecalls.FRAME, mainpad._words(self.bank))
        verify(lightcalls.COLOR_FB, mainpad._words(self.color))
        verify(framecalls.PACKET, bytes((255, 255, 255, 0)) * 2 + bytes(8) + bytes((0, 0, 120)) + bytes(5))
        task = [1, 2, BOOT, BOOT_SIZE, 0x800CEF30, 0x1000, 0x800EF240, 0x800,
                DRAM_STACK, 0x400, FIFO, VIEW, self.start, length, YIELD, 0xC00]
        verify(framecalls.TASK, mainpad._words(*task))
        for i in (4, 6, 8, 10, 11, 12, 14):
            task[i] -= RAM
        physical = mainpad._words(*task)
        verify(TASK, physical)
        if self.dmem != physical:
            raise ValueError("task changed between DMA and launch")
        check_writeback(trace)

    def begin_scene(self, visited):
        first = self.frame * self.passes + 1
        if self.checked != first or self.acks != [SP_IRQ, DP_IRQ] * first:
            raise ValueError("incomplete graphics interrupts")
        missing = (CLEAR_ROUTINES | {os_calls.MOVE}) - visited
        if missing:
            raise ValueError(f"unvisited submission functions {sorted(hex(a) for a in missing)}")
        self.check_scheduler(2 * first, False)
        self.verify(lightcalls.FRAME_SYNC, mainpad._words(1))
        # Pass two rewrites the same setup commands and leaves the first tail.
        self.verify(self.start, self.previous[self.frame % 2])
        self.verify(framecalls.CURSOR, mainpad._words(self.start + len(self.setup)))
        if not self.frame:
            self.verify(COLOR, GUARD)

    def submitted_scene(self, visited, trace):
        self.check_submission(trace)
        missing = VIEW_ROUTINES - visited
        if missing != (set() if self.test.scene else {0x800114F8}):
            raise ValueError(f"unexpected scene coverage {missing}")
        verify = self.verify
        verify(lightcalls.FRAME_SYNC, mainpad._words(0))
        self.check_scheduler(len(self.acks), True)
        verify(0x800DDDFC, mainpad._words(self.frame + 1))
        verify(0x800DDE10, mainpad._words(self.frame + 1, 0))
        verify(0x8019460C, struct.pack(">i", -1 if self.test.scene else 0x2205))
        verify(0x8018D070, mainpad._words(320, 240, 0, 0))
        verify(0x8013E4FC, mainpad._words(self.root))
        if self.test.scene:
            verify(self.root, struct.pack(">HH5I", 0x3064, 0xFF40, self.frame + 1, self.node, 0, 0, self.corners))
        else:
            verify(self.root, bytes(24))
        verify(self.corners, bytes(128))
        if not self.frame:
            verify(COLOR, GUARD)

    def finish(self, visited):
        total = self.passes * self.test.frames
        if self.checked != total or self.acks != [SP_IRQ, DP_IRQ] * total or self.status != DONE:
            raise ValueError("wrong number of completed graphics tasks")
        self.check_scheduler(2 * total, False)
        self.check_buffers(visited)

    def check_buffers(self, visited):
        for i, data in enumerate(self.previous):
            self.verify(LIST + STRIDE * i, data)
            self.verify(DYNAMIC + STRIDE * (i + 1) - 8, bytes(8))
        for address, data in self.guards:
            self.verify(address, data)
        if self.test.frames == 1:
            self.verify(DYNAMIC + STRIDE, GUARD)
        if self.test.stop == AFTER_SWAP:
            if not SWAP_ROUTINES <= visited or (THIRD_PASS in visited) != self.test.third:
                raise ValueError("incomplete end of frame")
