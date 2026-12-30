"""Exercise the display loader with a miniature level and synthetic cartridge."""
import struct

import unicorn as uc
from unicorn import mips_const as reg
from rebuild import verified_image
from resources import HEADER, OUTPUT, RAM, SOURCE, STACK, machine, o32, packed_flags
from streaming import STATE, STATE_END, TRANSFER

LOAD = 0x8001A2F4
READ_WORD = 0x800C1C80
COUNT = 0x800C3510
REQUEST_SIZE = 0x8001C244
ROUTINES = {REQUEST_SIZE, LOAD, 0x8001A0CC, 0x8001A20C, 0x8001972C, 0x8001AD48, 0x8001ADBC,
            0x8001AE78, 0x8001B2E8, 0x800BAD48, 0x800C0474}
SPRITES = SOURCE + 0x100
DISPLAYS = SOURCE + 0x300
DIRECTORY = 0x80166540
SPRITE_ROM, DISPLAY_ROM = 0x40000, 0x50000
DISPLAY_BASE = 0x80400000
STREAM_END = 0x80300000
SIZE = 24000


def words(*values):
    return struct.pack(f">{len(values)}I", *(x & 0xFFFFFFFF for x in values))


def archive(compressed):
    directory = bytearray(words(6, 6, 6, 6))
    files = []
    for i in range(6):
        address = DISPLAY_BASE + SIZE + 32 * i
        directory.extend(words(address + 8, address, address + 32) if i != 1 else bytes(12))
        files.append(bytes([i + 1]) * 8 + words(address, 10 + i) + bytes([i + 2]) * 16)
    body = b"".join(files)
    # Pad the directory with overlapping copies of the final literal zero.
    directory.append(0)
    copies, rest = divmod(SIZE - len(directory), 17)
    tokens = [*directory, *([(len(directory), 17)] * copies), *bytes(rest), *body]
    directory = bytes(directory).ljust(SIZE, b"\0")
    payload = packed_flags(tokens) if compressed else directory + body
    return directory, files, payload.ljust(SIZE, b"\0")


def run(image, compressed):
    vm, call, verify = machine(image, name="display", wide=True, limit=5000000, timeout_us=3000000)

    def put(address, data):
        vm.mem_write(address - RAM, bytes(data))

    directory, files, payload = archive(compressed)
    # A plain sprite and one with a palette, a tile and a relocated image pointer.
    base = 0x80700160
    sprites = bytearray(0x1A8)
    sprites[4:12] = words(0x80700100, 0x80700180)
    sprites[0x100:0x104] = words(0x12345678)
    pixels = bytes(range(8)) + words(0x00020004, base + 16) + bytes(range(16))
    sprites[0x160:0x180] = pixels
    sprites[0x198:0x1A8] = words(base, 0x00010004, 0, base + 8)
    reads = []

    def external(cpu, pc, size, data):
        if pc == o32(COUNT):
            result = 123456
        else:
            addr, dst, n = [cpu.reg_read(reg.UC_MIPS_REG_A0 + i) & 0xFFFFFFFF for i in range(3)]
            if pc == o32(READ_WORD):
                n = 4
            offset, source = ((addr - DISPLAY_ROM, payload) if addr >= DISPLAY_ROM
                              else (addr - SPRITE_ROM, sprites))
            if offset < 0 or offset + n > len(source) or not RAM <= dst <= RAM + 0x400000 - n:
                raise ValueError(f"display transfer out of bounds at {addr:08X}")
            put(dst, source[offset:offset + n])
            reads.append((addr, n))
            result = 0
        cpu.reg_write(reg.UC_MIPS_REG_V0, result)
        cpu.reg_write(reg.UC_MIPS_REG_PC, cpu.reg_read(reg.UC_MIPS_REG_RA))

    for pc in (TRANSFER, READ_WORD, COUNT):
        vm.hook_add(uc.UC_HOOK_CODE, external, begin=o32(pc), end=o32(pc))

    put(HEADER + 0x20, words(SPRITE_ROM))
    put(HEADER + 0x30, words(DISPLAY_ROM, DISPLAY_ROM + len(payload)))
    put(0x8013E4E4, struct.pack(">H", compressed))
    put(0x8018D010, words(STREAM_END))
    verify(0x800D5C08, words(320 * 240))
    # This stack word is read before assignment. Its product goes unused.
    put(STACK - 0x34, words(0x4A5 if compressed else 0))
    put(DIRECTORY + SIZE, bytes([0xCC]) * (16 + 6 * 12))
    put(SOURCE + 0x30, words(DISPLAYS, SPRITES))
    plain, tiled = 0xAA000001, 0xAA000002
    aliases = [plain, 0, tiled, plain, 0x11223344] + [0] * 71 + [plain, tiled, plain, tiled]
    put(SPRITES, words(*aliases))
    refs = [3, 2, -1, 0, 3, 6, -2]
    put(DISPLAYS, b"".join(words(i, 0x12345678, slot, 7) for i, slot in enumerate(refs)))
    before = vm.mem_read(0, 0x400000)
    call(LOAD, SOURCE, OUTPUT)

    # Repeated sprites keep the address of the first copy. Repeated display
    # indices are patched through the last slot recorded for that file.
    replacements = {plain: OUTPUT, tiled: OUTPUT + 48}
    verify(SPRITES, words(*(replacements.get(x, x) for x in aliases)))
    verify(OUTPUT, sprites[0x100:0x128])
    verify(OUTPUT + 72, words(OUTPUT + 96, 0x00010004, 0, OUTPUT + 104))
    verify(OUTPUT + 96, pixels[:12] + words(OUTPUT + 112) + pixels[16:])
    verify(0x8018D000, words(DIRECTORY))
    verify(DIRECTORY, directory)
    for i in (1, 2, 5):
        # Record 1 is empty even though slot 1 requests the valid file 2.
        verify(DISPLAYS + 16 * i, words(i, 0x5678, 0, 0))
    verify(DISPLAYS, words(0, 0x12345678, 3, 7))
    verify(DISPLAYS + 96, words(6, 0x12345678, 0, 7))
    for j, (i, slot) in enumerate(((0, 3), (3, 4))):
        dest = OUTPUT + 128 + 32 * j
        verify(DISPLAYS + 16 * slot, words(slot, (10 + i) << 16 | 0x5678, dest + 8, dest))
        fixup = words(0xBC001006, dest - (DISPLAY_BASE + SIZE + 32 * i))
        verify(dest, files[i][:8] + fixup + files[i][16:])

    expected = [(DISPLAY_ROM, SIZE)]
    if compressed:
        expected.append((DISPLAY_ROM, len(payload)))
    else:
        expected.extend((DISPLAY_ROM + SIZE + 32 * i + n, 4) for i in (0, 3) for n in range(0, 32, 4))
    if reads.count((SPRITE_ROM + 4, 4)) != 1 or [r for r in reads if r[0] >= DISPLAY_ROM] != expected:
        raise ValueError("unexpected transfers for the display archive or repeated sprite")
    after = vm.mem_read(0, len(before))
    for address, size in [(STACK - 0x1000, 0x1010), (DIRECTORY, SIZE + 16 + 6*12),
                          (OUTPUT, 192), (SPRITES, 320), (DISPLAYS, 16 * len(refs)),
                          (0x8018D000, 4), (0x8013E50C, 4), (0x800E7FA8, 8),
                          (STATE, STATE_END - STATE), (STREAM_END - SIZE, SIZE if compressed else 0)]:
        off = address - RAM
        after[off:off + size] = before[off:off + size]
    if after != before:
        first = next(i for i, (x, y) in enumerate(zip(before, after)) if x != y)
        raise ValueError(f"display loader wrote outside buffers at {RAM + first:08X}")


def exercise(results, sections):
    # The directory temporarily occupies the aligned depth image.
    chosen = [r for r in results if r.item.address in ROUTINES and r.passed]
    loader, = (r for r in chosen if r.item.address == LOAD)
    depth, = (obj for obj in loader.objects if obj.name == "D_80166518")
    if (depth.section != ".bss" or ((depth.address + 63) & ~63) != DIRECTORY
            or depth.address + depth.size != STATE or STATE - (DIRECTORY + 320 * 240 * 2) != 24):
        raise ValueError("level directory and depth allocation disagree")
    if {r.item.address for r in chosen} != ROUTINES:
        raise ValueError("display needs all its compiled functions")
    image = verified_image(chosen, sections)
    for compressed in (0, 1):
        run(image, compressed)
    print("MIPS display loader passed for raw and compressed archives, sprite aliases and display patches")
