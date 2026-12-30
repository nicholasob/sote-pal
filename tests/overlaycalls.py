"""Inspect the display lists produced by the compiled overlay and sprite routines."""
import struct

from linked import CallBuffers, guarded_calls
from resources import RAM

PLACE, RESET, DRAW, POSITION = 0x800077BC, 0x800077D0, 0x800088A0, 0x800093DC
OPEN, UPDATE, ACTORS = 0x800079A0, 0x80007A6C, 0x80026150
MODES, ACTOR_DATA, PAD_DATA = 0x8001C244, 0x800264D0, 0x8001BD50
CODE = {
    PLACE, RESET, OPEN, UPDATE, ACTORS, DRAW, POSITION, 0x8000D830, 0x8000D8C4,
    0x8001CF20, 0x8001CF44, 0x8001CF50, 0x8001CFA0,
    0x8001CFC4, 0x8001E44C, 0x8001E574, 0x8001E628,
}
ROUTINES = CODE | {MODES, ACTOR_DATA, PAD_DATA}
STATE, ENABLE = 0x800D12C0, 0x800D12E4
IMAGE, TILE, FADE, BAR = 0x800D1300, 0x800D1320, 0x800D1328, 0x800D1350
MODE, POINTS = 0x800D5BD0, 0x801126D0


def exercise(results, sections):
    tables = [(STATE, 32), (ENABLE - 4, 24), (TILE, 88), (MODE, 44), (0x800D5CF0, 6), (0x800D3E40, 56),
              (0x800DDE20, 58), (0x800D5BAC, 4)]
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "overlays", 50000, tables)
    buf = CallBuffers(vm)
    verify(ENABLE - 4, struct.pack(">6i", 0, 0, 1, 0, 0, 0))
    verify(TILE, struct.pack(">hhI", 16, 1, IMAGE))
    for address, rgb in ((FADE, 255), (BAR, 0)):
        verify(address, struct.pack(">4h2fH4B2xI2h2B2xI", 0, 0, 16, 1, 1, 1, 0x201,
                                    rgb, rgb, rgb, 255, 0, 1, 1, 0, 2, TILE))
    # Only an address is needed for the texture command.
    vm.mem_write(IMAGE - RAM, b"\x5A" * 32)
    vm.mem_write(BAR + 40 - RAM, b"\xA5" * 8)
    vm.mem_write(POINTS - RAM, struct.pack(">hh", -1000, 0) * 80)
    call(PLACE, 12, 34, writable=((STATE + 20, 4),))
    verify(STATE + 20, struct.pack(">hh", 12, 34))
    buf.store(STATE, "iiiff", 3, 7, 5, 2.5, 1)
    for slot in (3, 5):
        buf.store(POINTS + slot*4, "hh", 11, 12)
    call(RESET, writable=((STATE, 24), (POINTS + 12, 4), (POINTS + 20, 4)))
    verify(STATE, struct.pack(">iiiffhh", -1, 0, -1, 0, 0, 45, 75))
    verify(POINTS, struct.pack(">hh", -1000, 0) * 80)

    # After RESET the second index is -1. Open a one-page overlay, then
    # run the actor update that calls UPDATE(32, 33) while it is visible.
    # With no time on the second icon, POSITION still gets that -1.
    message = buf.alloc(4)
    buf.store(message, "4s", b"ABC\0")
    buf.store(0x80190068, "d", 0.125)
    hidden = struct.pack(">hh", -1000, 0)
    for slot in (-1, 31):
        before = b"\xA5" * 40
        vm.mem_write(POINTS - 40 - RAM, before)
        for index in (31, 32, 33):
            buf.store(POINTS + 4*index, "hh", 11, 12)
        writes = ((POINTS + 4*slot, 4), (POINTS + 128, 8), (STATE, 4), (0x800DFA60, 2))
        if slot == -1:
            call(OPEN, message, 0, writable=((0x800D12F4, 4), (0x800D3E40, 4), (0x800DDE3C, 6)))
            verify(0x800DDE3C, struct.pack(">fh", 12, 10))
            call(ACTORS, writable=writes + ((0x800DDE3C, 4), (0x800D12F0, 4)))
            verify(0x800DDE3C, struct.pack(">fh", 11.875, 10))
            verify(0x800DFA60, struct.pack(">h", 10))
            buf.store(0x800DDE40, "h", 0)
        else:
            buf.store(STATE + 8, "i", slot)
            call(UPDATE, 32, 33, writable=writes)
        verify(POINTS - 40, before if slot == 31 else before[:-4] + hidden)
        verify(POINTS + 124, (hidden if slot == 31 else struct.pack(">hh", 11, 12)) + hidden*2)
    buf.store(STATE + 8, "i", -1)
    verify(POINTS, hidden * 80)

    cursor, output = buf.alloc(4), buf.alloc(2048)
    writes = ((cursor, 4), (output, 2048), (0x800D1234, 4), (FADE, 40), (BAR, 40),
              (0x800D3E70, 8), (0x800D5CF0, 6), (0x8018D070, 16))

    def draw(mode, color, rectangles):
        buf.store(MODE, "h", mode)
        buf.store(cursor, "I", output)
        call(DRAW, cursor, 0, writable=writes)
        end, = buf.load(cursor, "I")
        if not output < end <= output + 2048 or (end - output) % 8:
            raise ValueError(f"invalid overlay display list end at {end:08X}")
        words = list(struct.iter_unpack(">II", buf.read(output, end - output)))
        # G_SETPRIMCOLOR, G_SETTIMG, G_LOADBLOCK and G_SETTILESIZE.
        for op, value in ((0xFA, color), (0xFD, IMAGE), (0xF3, (7 << 24) | (15 << 12)), (0xF2, 60 << 12)):
            if [b for a, b in words if a >> 24 == op] != [value] * len(rectangles):
                raise ValueError(f"wrong overlay command {op:02X} in mode {mode}")
        # Texture rectangle coordinates are in quarter pixels.
        actual = [((b >> 12) & 4095, b & 4095, (a >> 12) & 4095, a & 4095)
                  for a, b in words if a >> 24 == 0xE4]
        if actual != [tuple(x * 4 for x in rect) for rect in rectangles]:
            raise ValueError(f"wrong overlay rectangles in mode {mode} at {actual}")

    call(POSITION, -201, 1, 0, writable=((ENABLE, 4),))
    draw(0, 0x000000FF, [(0, 0, 319, 16), (0, 155, 319, 239)])
    draw(2, 0x000000FF, [(0, 0, 639, 32), (0, 155, 639, 325)])
    call(POSITION, -201, -1000, 0, writable=((ENABLE, 4),))
    call(POSITION, -101, 10, 20, writable=((STATE + 24, 4),))
    call(POSITION, -102, 30, 128, writable=((STATE + 28, 4),))
    draw(0, 0x0A141E80, [(0, 0, 319, 239)])
    draw(2, 0x0A141E80, [(0, 0, 639, 479)])
    verify(IMAGE, b"\x5A" * 32)
    verify(BAR + 40, b"\xA5" * 8)
    buf.check_guards(verify)
    if executed != CODE:
        raise ValueError("incomplete overlay call graph")
    print("MIPS overlay reset, index -1, bars, fades and display list bounds passed in two screen modes")
