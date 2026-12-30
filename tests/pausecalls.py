"""Follow the compiled pause cursor and quit confirmation into the text renderer."""
import struct

from linked import CallBuffers, guarded_calls
from optioncalls import (PAUSE, DRAW, PAD, SAVE, FLAGS, REQUESTS, FADE,
                         UP, DOWN, TEXT, LEFT, RIGHT, menu_text)
from resources import RAM

SCAN, RESET, ACCEPT = 0x80014550, 0x80013F84, 15
CURSOR, ACTIVE, CONFIRM = 0x800D3EEC, 0x800D3EF0, 0x800D3EF4
REPEAT, PAUSE_TEXT, QUIT_TEXT = 0x800D4018, 0x800D3F0C, 0x800D3F20
ROUTINES = {
    PAUSE, DRAW, TEXT, SCAN, RESET, 0x80013ED8,
    0x80035A00, 0x80035EC0, 0x800265E4,  # check progress and pause state
    0x800072C0, 0x800070A8, 0x800B9750,  # click requests and random colors
    0x800093DC, 0x80007750, 0x800210EC,  # overlay and frames
    0x8000D8F8, 0x8000D914, 0x8000D948,  # cursor, color and glyph
    0x800BFFF0, 0x800C005C, 0x800C8600, 0x800C8E2C, 0x800C9790, 0x800C97BC, 0x800C97E4,
}


def exercise(results, sections):
    vm, call, verify, visited = guarded_calls(results, sections, ROUTINES, "pause", 120000, [
        (0x800D3ED0, 48), (0x800D3F08, 300), (0x800D3E40, 56)])
    mem = CallBuffers(vm)
    verify(ACTIVE, struct.pack(">ii", 1, 0))
    verify(CURSOR, bytes(2))
    verify(REPEAT, bytes(1))
    verify(0x800D3EE8, b"\x01")

    # Port zero is flagged as present, but didn't respond. Port two works.
    mem.store(0x80114648, "B", 5)
    mem.store(0x8011463B, "B", 8)
    call(SCAN, writable=[(0x80114630, 4)])
    verify(0x80114630, struct.pack(">i", 2))
    mem.store(0x80114648, "B", 1)
    call(SCAN, writable=[(0x80114630, 4), (0x800D3EE8, 1)])
    verify(0x80114630, struct.pack(">i", -1))
    verify(0x800D3EE8, b"\0")

    mem.store(SAVE + 5, "B", 0)
    mem.store(SAVE + 0x1A, "I", 0xEFEFEFEF)
    call(RESET, 0, writable=[(SAVE + 6, 0x7A)])
    verify(SAVE + 0x1A, bytes([1, 1, 0, 0]))
    mem.store(0x800DDE2C, "i", 1)
    mem.store(0x800D5B40, "f", 1.0)
    mem.store(0x800E7F9C, "B", 1)
    for i in range(8):
        mem.store(REQUESTS + i * 32, "i", -1)

    # Keep the linked label pointers. Use synthetic one-character labels and
    # zero-bitmap glyphs so the checks need neither images nor original text.
    normal, quit_menu = mem.load(PAUSE_TEXT, "5I"), mem.load(QUIT_TEXT, "4I")
    if normal[-1] != 0x800EA204 or quit_menu[-1] != 0x800EA208:
        raise ValueError("pause terminators misplaced")
    for address in normal[:-1] + quit_menu[:-1] + (0x800D4ABC, 0x800D4A50):
        if not 0x800D4000 <= address < 0x800D5AB0:
            raise ValueError("pause label outside the external pool")
        mem.store(address, "2s", b"!\0")
    draws = menu_text(vm, mem)
    gfx, commands = mem.alloc(4), mem.alloc(4096)
    unlock = [(0x800DE2DC, 8)]

    def draw(labels):
        mem.store(gfx, "I", commands)
        mem.store(0x800DDCF8, "h", 0)
        draws.clear()
        call(DRAW, gfx, writable=unlock + [
            (0x800D3E64, 8), (0x800D3E70, 4), (0x801130F4, 8), (0x80190084, 4),
            (FADE, 8), (0x800DDCF8, 2), (0x8018D0A8, 8), (0x8018D128, 4),
            (gfx, 4), (commands, 4096)])
        if draws[2:] != [(160, 96 + 18 * i, p) for i, p in enumerate(labels)]:
            raise ValueError(f"pause label mismatch {draws}")
        verify(0x8018D0A8, struct.pack(">4h", 64, 35, 256, 83))
        verify(0x8018D128, bytes([80, 160, 80, 255]))

    def tick(button, cursor, confirm, delay):
        vm.mem_write(PAD - RAM, bytes(24))
        if button is not None:
            mem.store(PAD + 4 + button, "B", 1)
        call(PAUSE, writable=unlock + [
            (0x800D3ED0, 24), (CURSOR, 2), (CONFIRM, 4), (REPEAT, 1), (0x800DE2AC, 4),
            (0x800D5B34, 4), (0x800D5B3C, 14), (FLAGS, 4), (REQUESTS, 8 * 32)])
        verify(CURSOR, struct.pack(">h", cursor))
        verify(CONFIRM, struct.pack(">i", confirm))
        verify(REPEAT, bytes([delay]))

    mem.store(0x8013E4E6, "b", 1)
    draw(normal[:3])
    tick(UP, 2, 0, 1)
    tick(UP, 2, 0, 1)
    tick(None, 2, 0, 0)
    tick(ACCEPT, 1, 1, 1)
    draw(quit_menu[:3])
    for key, before, after in [(UP, 1, 2), (DOWN, 2, 1), (ACCEPT, 1, 0)]:
        tick(None, before, 1, 0)
        tick(key, after, int(after != 0), 1)
    tick(None, 0, 0, 0)
    mem.store(0x8013E4E6, "b", 0)
    draw(normal[:4])

    # Walk both ends of the debug list. Only the selected line may
    # change when the stick toggles the setting at index four.
    lines = mem.load(0x800D3F3C, "34I")
    if lines[0] != 0x800EA20C or lines[-1] != 0x800EA480 or any(
            x >= y for x, y in zip(lines, lines[1:])):
        raise ValueError("wrong debug text pointers")
    mem.store(0x800D3F30, "i", 1)
    for button, selected in [(LEFT, 33), (None, 33), (RIGHT, 0), (None, 0)]:
        vm.mem_write(PAD - RAM, bytes(24))
        if button is not None:
            mem.store(PAD + 4 + button, "B", 1)
        call(PAUSE, writable=[(0x800D3ED4, 20), (0x800D3F38, 2), (0x800D4028, 1)])
        verify(0x800D3F38, struct.pack(">h", selected))
        verify(0x800D4028, bytes([int(button is not None)]))
    mem.store(0x800D3F38, "h", 4)
    mem.store(0x80190068, "d", 0.125)
    for stick, slider in [(100, 0.5), (100, 1), (100, 1), (-100, 0.5), (-100, 0), (-100, 0)]:
        flag = slider > 0.5
        mem.store(PAD + 2, "h", stick)
        call(PAUSE, writable=[(0x800D3ED4, 20), (0x800D402C, 4), (0x800DDE34, 4),
                              (lines[4], lines[5] - lines[4])])
        verify(0x800DDE34, struct.pack(">i", flag))
        verify(0x800D402C, struct.pack(">f", slider))
        label = mem.read(lines[4], lines[5] - lines[4]).split(b"\0", 1)[0]
        if not label or (b"n't" in label) == flag:
            raise ValueError("debug label did not track the slider")
    mem.check_guards(verify)
    if visited != ROUTINES:
        raise ValueError(f"unvisited pause routines {visited ^ ROUTINES}")
    print("MIPS pause menu passed with port selection, slot reset, quit cancellation, debug wrap and slider limits")
