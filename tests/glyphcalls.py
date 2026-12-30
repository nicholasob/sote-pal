"""Run the linked text renderer with synthetic glyphs and no font assets."""
import struct

import framequeue
from linked import CallBuffers, guarded_calls
from resources import RAM, STACK

SIZE, FONT, DEFAULT = 0x8000D820, 0x8000D830, 0x8000D8C4
POSITION, COLOR, GLYPH, TEXT = 0x8000D8F8, 0x8000D914, 0x8000D948, 0x8000E054
AREA, DRAW_AREAS, SCREEN = 0x800BD740, 0x800BD864, 0x8001C244
DRAW_FRAMES = 0x80021190
ROUTINES = {SIZE, FONT, DEFAULT, POSITION, COLOR, GLYPH, TEXT, AREA, DRAW_AREAS, SCREEN,
            framequeue.ENQUEUE, DRAW_FRAMES}
CURRENT, BOUNDS = 0x800D3E70, 0x801130F4
COUNT, RECTS, CURSOR = 0x800E90C0, 0x80194618, 0x801945F8
FONTS = (0x800D33D0, 0x800D3908)


def screen_areas(vm, call, verify, buf, commands):
    """Fill all 31 live slots, check both clipping passes and drain once."""
    buf.store(COUNT, "h", 0)
    # Watch the space before the yield buffer and the first 16 bytes of it.
    guard = b"\xA5" * 32
    vm.mem_write(RECTS + 31 * 8 - RAM, guard)
    call(AREA, 20, 10, 12, 14)  # inverted even after expansion
    sync = (0xE7000000, 0)
    words = [sync, (0xBA001402, 0), (0xB900031D, 0x0F5A4240)]
    for i in range(31):
        slot = RECTS + 8 * i
        call(AREA, i, i + 1, 299 + i, 224 + i, writable=[(COUNT, 2), (slot, 8)])
        left, top = max(0, i - 1), i
        right, bottom = min(319, 300 + i), min(239, 225 + i)
        verify(slot, struct.pack(">hhhh", left, top, right, bottom))
        verify(COUNT, struct.pack(">h", i + 1))
        # Fill rectangles use a further one-pixel expansion. Coordinates
        # at the top or left edge wrap through the ten-bit command field.
        words.append((0xF6000000 | (right + 1) << 14 | (bottom + 1) << 2,
                      ((left - 1) & 1023) << 14 | ((top - 1) & 1023) << 2))
    call(AREA, 6, 7, 9, 15)  # full, no write allowed
    expected = b"".join(struct.pack(">II", *pair) for pair in [*words, sync, sync])
    buf.store(CURSOR, "I", commands)
    call(DRAW_AREAS, writable=[(COUNT, 2), (CURSOR, 4), (commands, len(expected))])
    verify(commands, expected)
    verify(CURSOR, struct.pack(">I", commands + len(expected)))
    verify(COUNT, b"\0\0")
    call(DRAW_AREAS)  # empty, no cursor movement or new commands
    verify(RECTS + 31 * 8, guard)


def exercise(results, sections):
    vm, call, verify, visited = guarded_calls(
        results, sections, ROUTINES, "glyphs", 120000,
        [(0x800D3E40, 56), (0x800D5BD0, 68), (COUNT, 2), (framequeue.COUNT, 2), (0x800EABC0, 8)])
    buf = CallBuffers(vm)
    gfx, commands = buf.alloc(4), buf.alloc(4096)
    images = [buf.alloc(4096) for _ in FONTS]
    for i, font in enumerate(FONTS):
        buf.store(font, "Ih", images[i], 11 + i)
        for char in range(32, 127):
            # A blank space advances the cursor without a rectangle.
            buf.store(font + 6 + (char - 32) * 14, "7h",
                      6, 2, 1, -1 if char == 32 else 3, 5, 4, 7)

    verify(CURRENT, struct.pack(">II", FONTS[0], FONTS[0]))
    verify(0x800D3E6C, struct.pack(">h", 16))
    call(SIZE, 12, writable=[(0x800D3E6C, 2)])
    verify(0x800D3E6C, struct.pack(">h", 12))
    call(DEFAULT, 3, writable=[(CURRENT, 8)])
    for index in [-1, 0, 1, 2, 3, 4]:
        call(FONT, index, writable=[(CURRENT, 4)])
        verify(CURRENT, struct.pack(">II", FONTS[index == 3], FONTS[1]))
    call(DEFAULT, 0, writable=[(CURRENT, 8)])
    if call(SCREEN, 320, 240) != 0:
        raise ValueError("the default screen size changed")
    screen_areas(vm, call, verify, buf, commands)

    def draw(text, x, y, points, *, scale=1, font=0):
        addr = buf.alloc(len(text) + 1)
        vm.mem_write(addr - RAM, text)
        buf.store(0x800D5BD0, "h", 0 if scale == 1 else 2)
        buf.store(gfx, "I", commands)
        buf.store(COUNT, "h", 0)
        call(POSITION, x, y, writable=[(0x800D3E68, 4)])
        call(COLOR, 4, 5, 6, 127, writable=[(0x800D3E64, 4)])
        call(TEXT, gfx, addr, writable=[
            (gfx, 4), (commands, 4096), (0x800D3E64, 8), (CURRENT, 4),
            (BOUNDS, 8), (COUNT, 2), (RECTS, 8)])
        verify(CURRENT, struct.pack(">II", FONTS[0], FONTS[0]))
        length = buf.load(gfx, "I")[0] - commands
        if not 0 < length <= 4096 or length % 8:
            raise ValueError(f"invalid display list length {length}")
        words = list(struct.iter_unpack(">II", buf.read(commands, length)))
        if [b for a, b in words if a >> 24 == 0xFD] != [images[font]]:
            raise ValueError(f"wrong texture selection for {text!r}")
        boxes = []
        step = 1024 // scale
        for i, (a, b) in enumerate(words):
            if a >> 24 != 0xE4:
                continue
            if words[i+1:i+3] != [(0xB3000000, (3 << 21) | (5 << 5)),
                                  (0xB2000000, (step << 16) | step)]:
                raise ValueError(f"wrong texture origin or step for {text!r}")
            boxes.append(((b >> 12) & 4095, b & 4095, (a >> 12) & 4095, a & 4095))
        expected = [tuple(n * scale * 4 for n in (u-1, v-2, u+3, v+5)) for u, v in points]
        if boxes != expected:
            raise ValueError(f"wrong glyph rectangles for {text!r}: {boxes}")
        verify(COUNT, struct.pack(">h", int(bool(points))))
        if points:
            left, top, right, bottom = [
                fn(axis) // 4 for fn, axis in zip((min, min, max, max), zip(*expected))]
            verify(BOUNDS, struct.pack(">4h", top, bottom, left, right))
            verify(RECTS, struct.pack(">4h", max(0, left-1), max(0, top-1),
                                      min(320*scale-1, right+1), min(240*scale-1, bottom+1)))
        return [b for a, b in words if a >> 24 == 0xFA]

    colors = draw(b"~0~1~2~3~4~5~6~7~8~9", 10, 10, [])
    palette = [int.from_bytes(buf.read(0x800D3E44 + 3*i, 3) + b"\x7f", "big") for i in range(10)]
    if colors != [0x0405067F, *palette]:
        raise ValueError("text palette traversal or retained alpha differs")
    draw(b"~f3~cA B~n~rC", 32, 15, [(23, 15), (35, 15), (26, 27)], font=1)
    draw(b"AB", 294, 14, [(294, 14), (294, 25)], scale=2)
    draw(b"~sA~pB", 1, 2, [(2, 3), (1, 2), (7, 2)])
    draw(b"~oA", 40, 30, [(39, 29), (41, 31), (41, 29), (39, 31), (39, 30),
                          (41, 30), (40, 29), (40, 31), (40, 30)])
    draw(b"A~fB", 18, 235, [(18, 235), (23, 235), (25, 235), (24, 234), (24, 236), (24, 235)])

    # Give # and $ distinct texture origins so an exchanged edge is visible.
    for symbol in b"#$":
        buf.store(FONTS[0] + 6 + (symbol - 32) * 14 + 6, "h", symbol)
    for width, height, columns, rows in ((65, 35, 2, 2), (160, 15, 5, 0), (31, 16, 0, 1), (-33, -17, 0, 0)):
        buf.store(gfx, "I", commands)
        buf.store(COUNT, "h", 0)
        call(framequeue.ENQUEUE, 32, 32, 32 + width, 32 + height, 4, 5, 6, 127,
             writable=[(framequeue.COUNT, 2), (framequeue.FRAMES, 8), (framequeue.COLORS, 4)])
        frame = STACK - 0x378
        vm.mem_write(frame - RAM, b"\xA5" * 0x378)
        call(DRAW_FRAMES, gfx, writable=[
            (gfx, 4), (commands, 4096), (0x800D3E64, 8), (CURRENT, 4),
            (BOUNDS, 8), (COUNT, 2), (RECTS, 8 * (2 + 2 * rows)), (framequeue.COUNT, 2)])
        verify(frame + 0x60, b"\xA5" * 0x200)
        verify(frame + 0x260, b"#" * columns + b"\0\xA5")
        verify(framequeue.COUNT, bytes(2))
        end = buf.load(gfx, "I")[0]
        if not commands < end <= commands + 4096 or (end - commands) % 8:
            raise ValueError("invalid frame display list length")
        words = list(struct.iter_unpack(">II", buf.read(commands, end - commands)))
        points = [(ord("#"), 32 + 6 * j, y) for y in (30, 31 + 16 * rows) for j in range(columns)]
        points += [(ord("$"), x, 32 + 16 * j) for j in range(rows) for x in (30, 31 + 32 * columns)]
        expected = [((char << 21) | (5 << 5), (x - 1) * 4, (y - 2) * 4) for char, x, y in points]
        actual = [(words[i + 1][1], (b >> 12) & 4095, b & 4095)
                  for i, (a, b) in enumerate(words) if a >> 24 == 0xE4]
        if actual != expected:
            raise ValueError(f"wrong frame edge glyphs or positions for {width} by {height}: {actual}")
        call(DRAW_FRAMES, gfx)  # empty queue leaves even the display list cursor alone

    buf.check_guards(verify)
    if visited != ROUTINES:
        raise ValueError(f"unvisited glyph routines {ROUTINES - visited}")
    print("MIPS glyph calls passed with both fonts, effects, 31 screen areas and queued frame edges")
