"""Exercise CPU scheduling of silent audio with and without active graphics.

The CPU schedules SP work and submits a zero buffer. Completion interrupts
arrive at polling loops. No voices, samples or microcode are loaded.
"""
from dataclasses import replace
import struct

import contexts
import firstdraw as draw
import firsttick
import framecalls
from mainpad import QUEUE_FMT, _words as words
from resources import GUARD, RAM

ROUTINES = {
    0x80005DFC, 0x80006198, 0x80006268, 0x800064F8, 0x80006898, 0x80006C1C,
    0x800138B4, 0x8001391C, 0x800139B8, 0x800BEB10, 0x800C54E0, 0x800BEC40,
    0x800BECE8, 0x800BED98, 0x800BF3DC, 0x800C5E20, 0x800C7154, 0x800C749C,
    0x800C7A20, 0x800C7B34, 0x800CCF68, 0x800CD020, 0x800CD1A8, 0x800CD334, 0x800CD788,
    0x800C08D0, 0x800C0C80, 0x800C9B20,
}
WAIT_YIELD, WAIT_AUDIO = 0x80013974, 0x800138F0
AUDIO_MGR, AUDIO_TASK = 0x800F00D8, 0x800D11D0
YIELDED, FINISHED = 0x1C3, 0x2C3
SET_YIELD = 0x400
CASES = (
    replace(firsttick.CASES[0], stop=draw.AFTER_SWAP, third=False, audio="idle"),
    replace(firsttick.CASES[0], stop=draw.AFTER_SWAP, third=False, audio="partial"),
    *(firsttick.Case(0, True, 5, 0, 0, False, draw.AFTER_SWAP, scene=True,
                     third=False, audio=mode)
      for mode in ("yield", "finish", "dp_at_yield", "dp_at_audio")),
)
YIELD_CASE = next(t for t in CASES if t.audio == "yield")


def check_commands(data, out, samples):
    """Check each output block, including the final short one."""
    chunks = (samples + 159) // 160
    if not data or len(data) % 8:
        raise ValueError("invalid audio command length")
    segments = interleaves = 0
    saves = []
    commands = list(struct.iter_unpack(">II", data))
    for pos, (w0, w1) in enumerate(commands):
        op = w0 >> 24
        # No voice decoder, resampler, envelope, volume or loop commands.
        if op not in (2, 4, 6, 7, 8, 10, 11, 12, 13, 14):
            raise ValueError(f"unexpected silent audio opcode {op}")
        if op == 7:
            segments += 1
        elif op == 13:
            if w1 != (0x440 << 16 | 0x580):
                raise ValueError("wrong stereo interleave")
            count = min(160, samples - interleaves * 160)
            if (not pos or commands[pos - 1] != (8 << 24, 2 * count)
                    or commands[pos + 1:pos + 3] != [(8 << 24, 4 * count),
                                                     (6 << 24, out + interleaves * 640)]):
                raise ValueError("wrong stereo output length or address")
            interleaves += 1
        elif op == 6 and out <= w1 < out + samples * 4:
            saves.append(w1)
    if segments != chunks or interleaves != chunks or saves != list(range(out, out + samples * 4, 640)):
        raise ValueError("wrong silent output blocks")
    return len(data) // 8


class Audio(draw.Graphics):
    """Share the two graphics submissions and transfer checks with the frame test."""

    def __init__(self, vm, verify, test, case, trace):
        super().__init__(vm, verify, test, case)
        self.trace = trace
        self.mode = test.audio
        self.early = test.audio_first
        self.resume = self.mode == "yield"
        self.waited = self.early or self.mode in ("yield", "finish")
        self.requested = self.read_yield = False
        self.sp_writes, self.ai_writes, self.places = [], [], []
        self.queued = 256 if self.mode == "partial" else 0
        self.samples = 1136 if self.queued else 1200
        self.commands = self.ai_reads = 0
        self.output = None
        if not self.early:
            # First clear, then SP at the yield poll and at the audio
            # completion poll. A yielded task must be launched once more.
            self.events = [draw.SP_IRQ, draw.DP_IRQ, draw.SP_IRQ, draw.SP_IRQ]
            if self.mode == "dp_at_yield":
                self.events[2] |= draw.DP_IRQ
            elif self.mode == "dp_at_audio":
                self.events[3] |= draw.DP_IRQ
            else:
                if self.resume:
                    self.events.append(draw.SP_IRQ)
                self.events.append(draw.DP_IRQ)

    def begin_frame(self):
        if self.early:
            self.check_complete()
            # Graphics counters start at the first render. The scheduler
            # has already consumed one SP message from the same queue.
            self.prior_audio = True
            self.prepared = self.launched = 0
            self.acks.clear()
        super().begin_frame()

    def word(self, address):
        return struct.unpack(">I", self.vm.mem_read(address - RAM, 4))[0]

    def read_status(self):
        if self.status in (YIELDED, FINISHED):
            self.read_yield = True
        return super().read_status()

    def prepare(self):
        if self.prior_audio or (not self.early and self.launched < 2):
            super().prepare()
            return
        expected = 0 if self.early else 2
        if self.busy or not self.status & 1 or (not self.early and not self.read_yield):
            raise ValueError("SP task loaded before completion")
        if not expected <= self.launched <= expected + int(self.resume):
            raise ValueError("unexpected graphics resume")
        self.load_task()

    def write(self, address, value, pending):
        if self.prior_audio:
            return super().write(address, value, pending)
        if address == draw.SP_STATUS:
            self.sp_writes.append(value)
            if value == SET_YIELD:
                if self.launched != 2 or self.status != 0x40 or self.requested:
                    raise ValueError("unexpected SP yield")
                self.requested = True
                self.status |= 0x80
                self.waits = {WAIT_YIELD: 0}
                return pending
        pending = super().write(address, value, pending)
        if address == draw.SP_STATUS and value == draw.LAUNCH:
            if self.launched == (1 if self.early else 3):
                self.check_audio()
            elif self.launched == 4:
                self.check_resume()
        return pending

    def submitted_scene(self, visited, trace):
        super().submitted_scene(visited, trace)
        self.scene_descriptor = self.dmem

    def check_audio(self):
        if not self.early:
            self.verify(framecalls.TASK + 4, words(int(self.resume)))
        start, info = self.word(AUDIO_MGR), self.word(AUDIO_MGR + 4)
        self.output = self.word(info)
        self.verify(info, words(0x801069E0))
        self.verify(info + 4, struct.pack(">h", self.samples))
        length = self.word(AUDIO_TASK + 0x34)
        if not 0 < length <= 3000 * 8:
            raise ValueError("invalid audio list size")
        self.commands = check_commands(self.vm.mem_read(start - RAM, length), self.output - RAM, self.samples)
        task = words(2, 2, draw.BOOT, draw.BOOT_SIZE, 0xD0360, 0x1000, 0xEFA40, 0x800,
                     0, 0, 0, 0, start - RAM, length, 0x195320, 0x400)
        self.verify(draw.TASK, task)
        if self.dmem != task:
            raise ValueError("wrong audio task at launch")
        draw.check_writeback(self.trace)
        self.waits = {WAIT_AUDIO: 0}

    def check_resume(self):
        # The SP reads the saved state in place of the original data.
        task = bytearray(self.scene_descriptor)
        task[4:8] = words(1)
        task[24:32] = task[56:64]
        if self.dmem != task:
            raise ValueError("wrong saved graphics task")
        self.verify(draw.TASK, bytes(task))
        self.verify(framecalls.TASK + 4, words(0))
        self.verify(framecalls.TASK + 0x18, words(0x800EF240, 0x800))
        draw.check_writeback(self.trace)

    def interrupt(self, pc, trace):
        if self.prior_audio:
            return super().interrupt(pc, trace)
        if pc == WAIT_YIELD and self.launched == 2 and self.requested:
            self.verify(framecalls.TASK + 4, words(2))
            self.verify(0x800D3E80, words(0, 1, 1, 0, 0, 0, 0, 1, 1))
            self.status = YIELDED if self.resume else FINISHED
            return self.events[2]
        if pc == WAIT_AUDIO and self.launched == (1 if self.early else 3):
            self.status = draw.DONE
            self.waits.update({draw.WAIT_SP: 0, draw.WAIT_DP: 0})
            if self.early:
                return draw.SP_IRQ
            self.verify(0x800D3E80, words(0, int(not self.resume), 0, int(self.resume), 1,
                                         0, 0, 1, int(self.mode != "dp_at_yield")))
            return self.events[3]
        if self.launched == 1 and not self.early:
            return super().interrupt(pc, trace)
        if pc == draw.WAIT_SP and self.launched == 4 and self.resume:
            self.status = draw.DONE
            return draw.SP_IRQ
        if pc == draw.WAIT_DP and self.launched in (3, 4) and self.waited:
            return draw.DP_IRQ
        raise ValueError(f"unexpected wait at {pc:08X} after {self.launched} launches")

    def finish(self, visited):
        if self.early:
            super().finish(visited)
        else:
            self.check_complete()
            self.check_buffers(visited)

        missing = ROUTINES - visited
        if self.early:
            missing -= {0x800C08D0, 0x800C0C80, 0x800C9B20}
        if missing:
            raise ValueError(f"unvisited audio paths {sorted(map(hex, missing))}")

    def check_complete(self):
        sequence = [draw.LOAD, draw.LAUNCH, 8]
        messages = [1]
        if not self.early:
            sequence += [draw.LOAD, draw.LAUNCH, SET_YIELD, 8] + sequence * (1 + int(self.resume))
            messages = [1, 2, 1] + ([2, 1] if self.mode == "dp_at_yield" else [1] * (1 + int(self.resume)) + [2])
            self.verify(framecalls.TASK + 4, words(0))
            self.verify(0x8018D0A4, words(int(self.waited)))
        expected = [draw.SP_IRQ if msg == 1 else draw.DP_IRQ for msg in messages]
        if self.status != draw.DONE or self.sp_writes != sequence or self.acks != expected:
            raise ValueError("wrong SP launches or interrupt acknowledgements")
        if self.ai_reads != 1 or self.output is None or self.ai_writes != [
                (0, self.output - RAM), (4, self.samples * 4)]:
            raise ValueError(f"unexpected AI DMA {self.ai_writes}")
        self.verify(self.output, bytes(self.samples * 4))
        self.verify(0x800E90E0, bytes([int((self.output + 4 * self.samples) & 0x3FFF == 0x2000)]))
        self.verify(AUDIO_MGR + 0x5C, struct.pack(">h", 1))
        self.verify(0x800D11C4, words(0, 0))  # No sample transfers, first command list.
        self.verify(0x800F0138, words(0, 0x800F0140))
        self.verify(0x800F0500, words(1))
        self.verify(0x800D3E80, words(1, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0))
        self.verify(draw.QUEUE, QUEUE_FMT.pack(contexts.SENTINEL, contexts.SENTINEL, 0,
                                               len(messages), 20, draw.MESSAGES))
        self.verify(draw.MESSAGES, words(*messages, 0))
        self.verify(draw.YIELD, GUARD)

        # The trace code distinguishes an actual yield (200), finishing
        # first (300), audio completion (100) and display completion (2000).
        if 32 not in self.places:
            raise ValueError("missing audio scheduling request")
        events = [p for p in self.places[self.places.index(32):] if p not in (41, 42)]
        steps = [32]
        if not self.early:
            steps += [33, 5, 200 if self.resume else 300]
            if self.mode == "dp_at_yield":
                steps.append(2000)
            steps.append(34)
        steps += [35, 5, 100]
        if self.mode == "dp_at_audio":
            steps.append(2000)
        if self.early:
            steps += [4442, 13, 14, 15, 16, 17, 18, 0, 10]
        else:
            steps += [4441, 1] if self.resume else [4442, 4443]
            steps += [13, 14, 15, 16, 17, 61]
            if self.resume:
                steps += [5, 400]
            steps += [62, 63]
            if self.waited:
                steps.append(2000)
            steps.append(64)
        if events != steps:
            raise ValueError(f"wrong scheduler trace {events}")


def mistakes():
    idle, partial, resume, finish, concurrent, _ = CASES
    return (
        (partial, 0x80006268, "samplesLeft = func_800BEC40() >> 2;",
         "samplesLeft = func_800BEC40() >> 1;", "differs at 801069D4"),
        (idle, 0x80006198, "info->samples * 4", "info->samples * 2", "unexpected AI DMA"),
        (idle, 0x80013788, "func_800C0950(EVENT_SP_TASK, &D_801145C0", "func_800C0950(11, &D_801145C0",
         "interrupt did not clear wait at 800138F0"),
        (idle, 0x800BEB10, "AUDIO_LENGTH_REG = size;", "AUDIO_DRAM_ADDR_REG = size;", "unexpected AI DMA"),
        (idle, 0x800C7B34, "aInterleave(ptr++, AL_MAIN_L_OUT, AL_MAIN_R_OUT);",
         "aInterleave(ptr++, AL_MAIN_R_OUT, AL_MAIN_L_OUT);", "wrong stereo interleave"),
        (idle, 0x800C7B34, "outCount << 2", "outCount << 3", "wrong stereo output length"),
        (resume, 0x800C0C80, "#define SP_SET_YIELD 0x400", "#define SP_SET_YIELD 0x200",
         "invalid graphics register write"),
        (resume, 0x800C08D0, "#define SP_STATUS_YIELDED 0x100", "#define SP_STATUS_YIELDED 0x200",
         "differs at 800E903C"),
        (resume, 0x800C0ADC, "task->data = task->yieldData;", "task->data = task->code;",
         "wrong saved graphics task"),
        (resume, 0x800C0ADC, "source->flags &= ~TASK_YIELDED;", "source->flags &= ~TASK_DP_WAIT;",
         "differs at 800E903C"),
        (finish, 0x800139B8, "if (D_800D3E80 == 0)", "if (D_800D3E80 != 0)", "unexpected wait"),
        (concurrent, 0x800BC4B0, "if (D_800D3E9C != 0 || D_800D3EA0 != 0)",
         "if (D_800D3E9C != 0 || D_800D3EA0 == 0)", "differs at 8018D0A4"),
    )
