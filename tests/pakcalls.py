"""Guard the Controller Pak list with one synthetic pixel per glyph."""
import struct

from linked import CallBuffers, guarded_calls
from resources import RAM

LINE, FREE = 0x8001BD50, 0x8001C00C
ROUTINES = {LINE, FREE, 0x8000B61C, 0x8000B6FC, 0x8000B7C0}
PICTURE, WIDTH = 0x80300000, 640
FILES, STATUS = 0x8018CDC0, 0x8018CFC0
FONT, CURSOR = 0x801130E0, 0x801130E4


def letters(word):
    return [26 + ord(c) - ord("A") for c in word]


def number(value):
    return [15 if c == " " else 16 + int(c) for c in f"{min(999, value):3}"]


def exercise(results, sections):
    vm, call, verify, visited = guarded_calls(results, sections, ROUTINES, "Pak file list",
                                              250000, [(0x800D5B90, 32), (0x800EAA80, 33)])
    buf = CallBuffers(vm)
    font = buf.alloc(52 * 32)
    buf.store(FONT, "I", font)
    for code in range(15, 66):
        buf.store(font + 32 * (code - 15) + 2 * (code // 16), "H", 0x8000 >> (code % 16))
    color, highlight, shadow = 0xFA03, 0x047F, 0x51
    background = b"\xA5" * (2 * WIDTH * 480)
    writable = [(PICTURE, len(background)), (CURSOR, 4)]

    def draw(x, y, glyphs, ink=color, shade=shadow):
        for code in glyphs:
            if code == 1:
                x += 5
                continue
            index = (y + code // 16) * WIDTH + x + code % 16
            struct.pack_into(">H", pixels, index * 2, ink)
            struct.pack_into(">H", pixels, (index + WIDTH + 1) * 2, shade)
            x += 16
        return x

    labels = [[0x3B, 1, *letters("ERASE")], [*letters("ERASE"), 1, *letters("OK")],
              letters("CANCEL")]
    # A too-long count can still draw the same text because of the terminator.
    if buf.load(0x800D5B9C, "3H") != tuple(map(len, labels)):
        raise ValueError("wrong Pak label lengths")
    for row, label, size, extension, error in (
            (0, 0, 0, False, 0), (8, 1, 257, True, 0), (9, 2, 256, False, 0),
            (15, 1, 1000 * 256, True, 0), (15, 2, 0, False, -1), (16, 0, 0, False, 0)):
        vm.mem_write(PICTURE - RAM, background)
        pixels = bytearray(background)
        y = 56 + 20 * row
        if row == 16:
            end = draw(94, y + 4, letters("QUIT"))
            y += 4
        else:
            name = letters("SYNTHETICEXAMPLE")
            suffix = letters("X")[0] if extension else 0
            buf.store(FILES + 32 * row, "IIH4B16B2x", size, 1, 2, suffix, 0, 0, 0, *name)
            buf.store(STATUS + row * 4, "i", error)
            if not error:
                x = draw(126, y, name)
                if extension:
                    draw(x, y, [0x3C])
                    draw(x + 8, y, [suffix])
                draw(406, y, number((size + 255) // 256))
                draw(462, y + (0, -10, 10)[label], labels[label], highlight)
            if row < 9:
                draw(99, y, [17 + row])
            else:
                draw(92, y, [17])
                draw(100, y, [16 + row - 9])
            end = draw(111, y, [0x3E])
        call(LINE, label, row, color, highlight, shadow, writable=writable)
        verify(PICTURE, pixels)
        verify(CURSOR, struct.pack(">I", PICTURE + 2 * (WIDTH * y + end)))

    for value in (0, 9, 10, 101, 999, 1000):
        vm.mem_write(PICTURE - RAM, background)
        pixels = bytearray(background)
        for y in range(380, 396):
            start = 2 * (WIDTH * y + 406)
            pixels[start:start + 96] = bytes(96)
        draw(406, 380, number(value), 0xFFFF, 1)
        call(FREE, value, writable=writable)
        verify(PICTURE, pixels)
    buf.check_guards(verify)
    if visited != ROUTINES:
        raise ValueError(f"unvisited Pak routines {ROUTINES - visited}")
    print("MIPS Pak file list passed for rows, extensions, page counts, labels and shadows")
