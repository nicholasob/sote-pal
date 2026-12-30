"""Synthetic VI retraces at the end of real CPU frame submissions."""
import struct

import contexts
import firstboot as boot
import firstdraw as draw
import lightcalls
import mainpad
import vicalls
from resources import RAM

IRQ = 8
VI_SP = 0x80196930
VI_PADDING = VI_SP + 0x24


class Video:
    """Issue a retrace by interrupt, then verify the resumed main thread."""

    def __init__(self, vm, verify, test, *, waited=True):
        self.waited = waited
        self.vm, self.verify, self.test = vm, verify, test
        self.frame = self.count = self.polls = self.current = 0
        self.interrupted = None
        self.sequence = [(0, 0)] + vicalls.pal_writes(0x27F, 0x311E)
        self.live, self.next = vicalls.CTX1, vicalls.CTX0
        self.complete = False

    def queue(self):
        full = int(self.count != 0)
        self.verify(mainpad.RETRACE_Q, mainpad.QUEUE_FMT.pack(
            contexts.SENTINEL, contexts.SENTINEL, full, 0, 1, mainpad.RETRACE_MSG))
        if full:
            self.verify(mainpad.RETRACE_MSG, mainpad._words(3))
        self.verify(0x80197CEC, mainpad._words(self.count))

    def check_frame(self):
        verify = self.verify
        number = self.frame + 1
        verify(0x800DE124, bytes([max(0, 2 - number)]))
        verify(0x8013E4E8, bytes([number % 3, number % 2]))
        verify(0x8018D0A4, mainpad._words(int(self.waited)))
        verify(lightcalls.FRAME_SYNC, mainpad._words(1))
        verify(0x80190080, mainpad._words(number + 1))
        # The CPU clears all three pictures on the first frame. No rasterizer
        # is running in this test, so no task changes the pixels afterward.
        size = 3 * draw.PICTURE_SIZE
        verify(RAM + 0x400000 - size - 16, bytes(16))
        verify(RAM + 0x400000 - size, b"\x00\x01" * (size // 2))

    def before(self, pc):
        self.check_frame()
        self.queue()
        self.queued = draw.COLOR - self.frame * draw.PICTURE_SIZE
        self.blank = self.frame < 2
        self.verify(vicalls.CURR_PTR, mainpad._words(self.live, self.next))
        self.verify(self.live + 4, mainpad._words(self.current))
        self.verify(self.next, struct.pack(">HHI", 0x38 if self.blank else 0x18, 1, self.queued))
        self.interrupted = pc
        self.saved = [self.vm.reg_read(r) for r in contexts.INTEGER]
        self.padding = bytes(self.vm.mem_read(VI_PADDING - RAM, 4))

    def resumed(self, models):
        # The handler saves every non-kernel integer register and LO/HI,
        # including caller scratch values that can differ between models.
        verify = self.verify
        verify(boot.MAIN_T + 0x20, struct.pack(">31Q", *self.saved))
        # The entry vector first saves t0, t1 and t2 at the same offsets
        # in the separate scratch context (before it knows the IRQ source).
        verify(contexts.SCRATCH + 0x58, struct.pack(">3Q", *self.saved[7:10]))
        if self.saved != [self.vm.reg_read(r) for r in contexts.INTEGER]:
            raise ValueError("main registers changed after retrace")
        # A leaf read of Count at 800C1904 leaves the VI stack untouched.
        # The model calls a hook and spills the return address into the
        # gap at +0x24 in the subsequent blocked receive frame.
        verify(boot.VI_T + 0xF4, mainpad._words(VI_SP))
        verify(VI_PADDING, mainpad._words(0x800C190C) if models else self.padding)
        self.count += 1
        self.current = self.queued
        self.live, self.next = self.next, self.live
        self.interrupted = None
        self.sequence += [(0x10, 0)] + vicalls.pal_writes(
            self.current - RAM + 320 * 2, 0x13016, blank=self.blank)
        verify(vicalls.CURR_PTR, mainpad._words(self.live, self.next))
        verify(self.live + 4, mainpad._words(self.current))
        verify(self.live + 16, mainpad._words(mainpad.RETRACE_Q, 3))
        verify(self.next, bytes(self.vm.mem_read(self.live - RAM, 48)))
        verify(0x801969FC, struct.pack(">H", 1))
        self.queue()

    def pause(self, pc, models):
        # Normally present at the frame boundary. In the delayed case,
        # skip the second retrace. Frame three then needs buffer zero,
        # which is still on screen. Allow two full polls before release.
        stalled = self.test.delayed and self.frame == 2
        if self.interrupted == pc:
            self.resumed(models)
            if pc == draw.NEXT_BUFFER:
                return False
        elif pc == draw.NEXT_BUFFER:
            self.polls += 1
            if self.polls > (3 if stalled else 1):
                raise ValueError("graphics buffer still busy")
            if not stalled or self.polls < 3:
                return False
            self.before(pc)
            return True
        elif not self.test.delayed or self.frame == 0:
            self.before(pc)
            return True
        else:
            self.check_frame()
        if self.polls != (3 if stalled else 1):
            raise ValueError("wrong number of framebuffer polls")
        self.polls = 0
        self.frame += 1
        self.complete = self.frame == self.test.frames
        return self.complete

    def finish(self, accesses):
        if not self.complete or self.count != self.test.frames - int(self.test.delayed):
            raise ValueError("missing retrace")
        writes = [(op[1] - boot.VI, op[3]) for op in accesses
                  if op[0] == "write" and boot.VI <= op[1] < boot.VI + 0x38]
        if writes != self.sequence:
            raise ValueError("unexpected VI register writes")

    def normalize(self, snapshot):
        # a0, a1, t0 and t6 are dead after the buffer query. At the top
        # of its retry loop t1 also differs. The save and restoration of all
        # these values have already been checked on each interrupt.
        def clear(address, size):
            start = address - RAM
            snapshot[start:start + size] = bytes(size)

        for offset in (0x38, 0x40, 0x58, 0x88):
            clear(boot.MAIN_T + offset, 8)
        if self.test.delayed:
            clear(boot.MAIN_T + 0x60, 8)
            clear(contexts.SCRATCH + 0x60, 8)
        clear(VI_PADDING, 4)
