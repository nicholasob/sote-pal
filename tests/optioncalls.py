"""Follow the option tables through both menus, the saved nibbles and the pause text."""
import struct

import unicorn as uc
from unicorn import mips_const as reg

from linked import CallBuffers, guarded_calls
from resources import RAM

PAGE, PICTURE = 0x800359F0, 0x8003CFDC
MENU_PAGE = 0x80036FFC          # the only cited user of two values in src/menu_state.c, not called
MAIN, PAUSE, DRAW = 0x8003B95C, 0x800147C4, 0x80021420
TEXT = 0x8000E054
CODE_ROUTINES = {
    PAGE, PICTURE, MAIN, PAUSE, DRAW, TEXT,
    0x800093DC, 0x8000948C, 0x800072C0, 0x800070A8,  # sprites and click requests
    0x800265E4, 0x80026684, 0x80017B50, 0x80035F74,  # pause, actors and input
    0x8000D8F8, 0x8000D914, 0x8000D948, 0x800B9750,  # cursor, color, glyph and RNG
}
ROUTINES = CODE_ROUTINES | {MENU_PAGE}
LINE, ACTIVE, LABELS, NAMES = 0x800DE150, 0x800DE154, 0x800DE158, 0x800DE18C
VALUES, OVERRIDE, NEXT = 0x800DE1E4, 0x800DE280, 0x800DE2B8
PAD, SAVE, FLAGS = 0x80114668, 0x8018D2C8, 0x80113DF4
REQUESTS, FADE = 0x801125A8, 0x800D12D8
RIGHT, LEFT, DOWN, UP = range(8, 12)


def menu_text(vm, mem):
    """Supply a blank synthetic font and record cursor and text inputs."""
    draws = []
    font = mem.alloc(6 + 95 * 14)
    mem.store(font, "Ih", mem.alloc(4096), 8)
    for index in range(95):
        mem.store(font + 6 + 14 * index, "4h", 4, 0, 0, -1)
    mem.store(0x800D3E70, "II", font, font)

    def observe_text(cpu, pc, size, data):
        draws.append((*mem.load(0x800D3E68, "hh"), cpu.reg_read(reg.UC_MIPS_REG_A1) & 0xFFFFFFFF))

    vm.hook_add(uc.UC_HOOK_CODE, observe_text, begin=TEXT, end=TEXT)
    return draws


def exercise(results, sections):
    vm, call, verify, visited = guarded_calls(
        results, sections, ROUTINES, "menu options", 120000,
        [(0x800DE110, 370), (0x800EB840, 9), (0x800DE294, 38)])
    mem = CallBuffers(vm)
    reads = []
    draws = menu_text(vm, mem)

    def trace(cpu, access, addr, size, value, data):
        reads.append((RAM + addr, size))

    vm.hook_add(uc.UC_HOOK_MEM_READ, trace, begin=VALUES - RAM, end=OVERRIDE - RAM - 1)
    mem.store(SAVE + 5, "B", 0)
    mem.store(SAVE + 0x1A, "4B", 0, 0, 0, 0xA0)

    # Picture zero consumes the page request on entry, once.
    picture = mem.alloc(0x30)
    mem.store(picture + 8, "h", 1)
    verify(OVERRIDE, b"\xff\xff")
    call(PAGE, writable=[(OVERRIDE, 2)])
    verify(OVERRIDE, struct.pack(">h", 2))
    for page in [2, 0]:
        mem.store(0x800DDE20, "i", 0)
        call(PICTURE, picture, writable=[
            (OVERRIDE, 2), (0x800DE144, 4), (0x800DE298, 4), (0x800DE2A4, 4),
            (0x800DE2B0, 6), (NEXT, 2), (0x800DDE20, 4), (0x800DDE30, 4),
            (0x8018D2C0, 4), (FADE, 8), (0x80112810, 4)])
        verify(OVERRIDE, b"\xff\xff")
        verify(NEXT, struct.pack(">h", page))
        verify(FADE, struct.pack(">4h", 0, 0, 0, 255))

    mem.store(0x800DE2B4, "h", 4)
    mem.store(NEXT, "h", -1)
    mem.store(0x800DDE2C, "i", 1)
    mem.store(0x800D3EF0, "i", 0)
    mem.store(0x800D5B40, "f", 1)
    mem.store(ACTIVE, "i", 1)
    mem.store(FLAGS, "I", 0xA5A50002)
    lists = mem.alloc(8)
    mem.store(0x80113E00, "I", lists)
    for index in range(8):
        mem.store(REQUESTS + 32 * index, "i", -1)
    common = [(LINE, 2), (SAVE + 0x1A, 4), (0x800D5B34, 4), (0x800D5B3C, 14),
              (FLAGS, 4), (REQUESTS, 8 * 32)]
    changes = {
        MAIN: [(0x800DE2B0, 4), (0x800DE318, 4)],
        PAUSE: [(0x800D3ED4, 20), (0x800D4018, 1), (0x800DE2AC, 4)],
    }

    def press(menu, button):
        vm.mem_write(PAD - RAM, bytes(24))
        call(menu, writable=common + changes[menu])  # release the previous button
        mem.store(PAD + 4 + button, "B", 1)
        reads.clear()
        call(menu, writable=common + changes[menu])

    def nibble(row):
        return mem.read(SAVE + 0x1A + row // 2, 1)[0] >> (4 * (row & 1)) & 15

    # Main selects rows 0..5. Pause also reaches the controller layout on row 6.
    for menu, last_row in [(MAIN, 5), (PAUSE, 6)]:
        mem.store(LINE, "h", 0)
        press(menu, UP)
        verify(LINE, struct.pack(">h", last_row))
        press(menu, DOWN)
        verify(LINE, b"\0\0")
    for index, sound in enumerate([99, 101]):
        verify(REQUESTS + index * 32, struct.pack(">ii", -2, sound))

    for row, last in enumerate([1, 1, 3, 3, 1, 7], 1):
        menu = MAIN if row < 6 else PAUSE
        mem.store(LINE, "h", row)
        base = VALUES + 18 * row
        # The saved nibble becomes 15 before the check. On row 6 PAL
        # reads the third label's y coordinate at 0x800DE26E first.
        scan = [15, *range(1, last + 2)]
        for button, expected, columns in [(LEFT, last, scan), (RIGHT, 0, [last + 1]), (LEFT, last, scan)]:
            press(menu, button)
            if nibble(row) != expected or reads != [(base + 2 * col, 2) for col in columns]:
                raise ValueError(f"option {row}, button {button}, got {nibble(row)} and reads {reads}")
        verify(base + 2 * (last + 1), struct.pack(">h", 125))
    verify(0x800DE26E, struct.pack(">h", 90))
    verify(SAVE + 0x1A, bytes([0x10, 0x31, 0x13, 0xA7]))
    verify(0x800D5B48, struct.pack(">h", 7))
    verify(0x800D5B34, struct.pack(">i", 1))
    verify(0x800D5B3C, struct.pack(">iff", 0, 0.0, 0.0))
    verify(FLAGS, struct.pack(">I", 0xA5A50000))

    # Use the linked pointers. Supply one synthetic character at each
    # external label address and a font whose glyphs have no bitmap.
    labels = mem.load(LABELS, "8I")
    names = mem.load(NAMES, "22I")
    verify(labels[0], b"~s\0")
    verify(labels[7], b"\0")
    for address in set(labels[1:7] + names):
        if not 0x800D4000 <= address < 0x800D5AB0:
            raise ValueError(f"option text pointer outside the pool at {address:08X}")
        mem.store(address, "2s", b"!\0")
    mem.store(0x800E7F9C, "B", 1)
    mem.store(0x800D3EFC, "f", 0)
    mem.store(LINE, "h", 1)
    gfx, commands = mem.alloc(4), mem.alloc(4096)
    mem.store(gfx, "I", commands)
    reads.clear()
    call(DRAW, gfx, writable=[
        (0x800D3EFC, 4), (FADE, 8), (0x800D3E64, 8), (0x800D3E70, 4),
        (0x801130F8, 4), (0x80190084, 4), (gfx, 4), (commands, 4096)])
    expected = []
    for row, name in enumerate([1, 6, 6, 6, 6, 12, 20]):
        x, y = (90, 60 + row * 15) if row else (50, 50)
        expected.extend([(x, y, labels[row]), (x + 110, y, names[name])])
    if draws[3:] != expected or not {(0x800DE27C, 2), (0x800DE27E, 2), (0x800DE25E, 2)} <= set(reads):
        raise ValueError(f"wrong pause menu columns or labels {draws[3:]}")
    if not commands < mem.load(gfx, "I")[0] <= commands + 4096:
        raise ValueError("pause text produced an invalid display list")

    # The bike has a different layout cycle that bypasses the option table.
    bike = mem.alloc(0x28)
    mem.store(bike, "4sii", b"Bike", 0, 1)
    mem.store(lists, "I", bike)
    mem.store(LINE, "h", 6)
    for button, expected in [(RIGHT, 0), (RIGHT, 2), (RIGHT, 4), (RIGHT, 0), (LEFT, 4)]:
        press(PAUSE, button)
        if nibble(6) != expected or reads:
            raise ValueError(f"unexpected bike controls {nibble(6)} with table reads {reads}")
    mem.check_guards(verify)
    if visited != CODE_ROUTINES:
        raise ValueError(f"unvisited menu routines {CODE_ROUTINES - visited}")
    print("MIPS menu calls passed with both row limits, backward wrap, pause text and bike controls")
