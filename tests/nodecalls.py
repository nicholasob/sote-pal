"""Exercise compiled PAL NodeState reset, level load, flags, difficulty and camera projection."""
import math
import struct

from linked import CallBuffers, guarded_calls
from resources import RAM

RESET_NODES = 0x80011990        # func_80011990 (src/node_state.c)
LOAD_LEVEL = 0x800199E4         # func_800199E4 (src/resource_load.c)
APPLY_OPTIONS = 0x80035F74      # func_80035F74 (src/menu.c)
CLAMP_CEILING = 0x8000D778      # func_8000D778 (src/action_update.c)
RESET_SPEEDER = 0x8008D6FC      # func_8008D6FC (src/vehicle_system.c)
PROJECT_POINT = 0x800BAA8C      # func_800BAA8C (src/frame_time.c)

LEVEL_DATA = 0x80017BA0        # carries D_800D4040 and D_800D4044 from src/motion.c
CODE_ROUTINES = {
    RESET_NODES, LOAD_LEVEL, APPLY_OPTIONS, CLAMP_CEILING, RESET_SPEEDER, PROJECT_POINT,
    # Hook-free callees of LOAD_LEVEL, CLAMP_CEILING and PROJECT_POINT
    0x80019038, 0x8000F3C8, 0x800BA908,
    0x800BAE60, 0x800BB3F0, 0x800C1F60, 0x800C1D30, 0x800CB430, 0x800CB530,
    0x800C00A0, 0x800C0210,
}
ROUTINES = CODE_ROUTINES | {LEVEL_DATA}

NODES = 0x80113100              # NodeState D_80113100 (0xCFC bytes, src/node_state.c .bss)
NODES_SIZE = 0xCFC
LEVEL_SIZE = 0xFF8
NEIGHBOR_BEFORE = 0x801130E0    # bitmap and glyph storage before 0x80113100
ACTOR_LISTS = 0x80113E00        # ActorList **D_80113E00 (after 4-byte pad 0x80113DFC..0x80113DFF)
VIEW = 0x801944E0               # View D_801944E0 (0x114 bytes)
WORLD_CLIP = 0x801900A0         # Mat4 D_801900A0 (src/frame_time.c .bss)
VIEW_TIME = 0x800E7FA4          # static float viewTime = -1000000.0f (src/frame_time.c .data)
PREV_TIME = 0x80190078          # double D_80190078
SAVE_DATA = 0x8018D2C8          # D_8018D2C8 save block read by func_80035F74
SCREEN_INDEX = 0x800D5BD0       # short D_800D5BD0
SCREEN_MODES = 0x800D5BD4       # ScreenMode D_800D5BD4[]
SPEEDER_LIVES = 0x800E2D18      # int D_800E2D18 set from BY_DIFFICULTY(-1, 6, 3)

ITEM_CEILING = 5
AREA_SIZE = 0x2BC

LEVEL_WRITABLE = (
    (0x800D1380, 4), (0x800D5B64, 2), (0x800D4040, 8), (0x800D5AB0, 4),
    (0x800E90C4, 4), (0x800D5C20, 4), (0x800DDCE0, 8), (ACTOR_LISTS, 4),
    (0x801126D0, 320), (0x80112810, 320), (0x80112950, 80),
    (0x800DE0E0, 36), (0x8018F340, 12), (0x8018F350, 12), (0x8018F360, 12),
    (NODES, NODES_SIZE), (VIEW + 0xC0, 66), (VIEW + 0x104, 16),
)


def _f32_bits(value):
    return struct.unpack(">I", struct.pack(">f", value))[0]


def _identity_mat4():
    return struct.pack(">16f", 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0,
                       0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0)


def _node_pattern(seed):
    return bytes(((i * 37 + seed) & 0x7F) | 0x80 for i in range(NODES_SIZE))


def _apply_reset(raw):
    out = bytearray(raw)
    for row in range(5):
        for i in range(20):
            off = row * 0x258 + i * 12 + 8
            struct.pack_into(">f", out, off, -6000.0)
    out[0xC80:0xCD0] = bytes(80)
    struct.pack_into(">fiiihh", out, 0xCE8, 1.0, -1, 0, 1, 0, 2)
    return bytes(out)


def _check_floats(got, want, label, tol=1e-3):
    for i, (g, w) in enumerate(zip(got, want, strict=True)):
        if not math.isclose(g, w, abs_tol=tol):
            raise ValueError(f"{label}[{i}]={g} != {w}")


def exercise(results, sections):
    tables = (
        (0x800EA1E0, 4), (0x800D4040, 8), (0x800EA9F0, 4),
        (VIEW_TIME, 4), (0x800EEDB0, 8), (0x800EEEE0, 8), (0x800EB9B0, 16),
    )
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "node state", 50000, tables)
    mem = CallBuffers(vm)

    verify(0x800EA1E0, struct.pack(">f", -6000.0))
    verify(0x800D4040, struct.pack(">2i", 0, 0))
    verify(0x800EA9F0, struct.pack(">f", 4.0 / 3.0))
    verify(VIEW_TIME, struct.pack(">f", -1000000.0))
    verify(0x800EEDB0, struct.pack(">d", -0.01))

    reset_writable = (
        *((NODES + row * 0x258 + i * 12 + 8, 4) for row in range(5) for i in range(20)),
        (NODES + 0xC80, 20 * 4),
        (NODES + 0xCE8, 0x14),
    )

    # Only the specified fields may change, even inside the 0xCFC-byte record.
    before_pad = bytes(range(0x11, 0x31))
    after_pad = b"\x5A\xA5\x3C\xC3\x13\x57\x9B\xDF"
    sentinel_nodes = _node_pattern(0x13)
    vm.mem_write(NEIGHBOR_BEFORE - RAM, before_pad + sentinel_nodes + after_pad)
    call(RESET_NODES, writable=reset_writable)
    verify(NEIGHBOR_BEFORE, before_pad + _apply_reset(sentinel_nodes) + after_pad)

    # Load a synthetic level with a distinct value in each group and a hard difficulty setting.
    level = mem.alloc(LEVEL_SIZE)
    level_raw = bytearray(LEVEL_SIZE)
    struct.pack_into(">9I", level_raw, 0x000,
                     0x80210000, 0x1234, 0x11223344, 0x55667788,
                     0x80220000, 0x19AABBCC, 0x80230000, 7, 0x80240000)
    for i in range(80):
        struct.pack_into(">hh", level_raw, 0x024 + i * 4, i * 3 - 50, i * 5 + 10)
        struct.pack_into(">4B", level_raw, 0x164 + i * 4, i, (i * 2) & 0xFF, (i * 3) & 0xFF, 0xFF)
    struct.pack_into(">I", level_raw, 0x2A4, 0x80250000)
    for g in range(6):
        for i in range(6):
            struct.pack_into(">h", level_raw, 0x2A8 + g * 12 + i * 2, g * 100 + i + 1)

    level_nodes = bytearray(_node_pattern(0x41))
    cam_pos = (12.5, -20.0, 35.0)
    struct.pack_into(">6f", level_nodes, 0xCD0, *cam_pos, 0.25, -0.5, 1.0)
    struct.pack_into(">fiiihh", level_nodes, 0xCE8, 2.5, 17, 42, 0, 9, 3)
    level_raw[0x2F0:0x2F0 + NODES_SIZE] = level_nodes
    near, far, fov = 10.0, 500.0, 60.0
    struct.pack_into(">3f", level_raw, 0xFEC, near, far, fov)
    vm.mem_write(level - RAM, bytes(level_raw))
    vm.mem_write(0x80112950 - RAM, b"\xEE" * 80)

    call(LOAD_LEVEL, level, writable=LEVEL_WRITABLE)
    verify(0x800D1380, struct.pack(">I", 0x80210000))
    verify(0x800D5B64, struct.pack(">h", 0x1234))
    verify(0x800D4040, struct.pack(">2I", 0x11223344, 0x55667788))
    verify(0x800D5AB0, struct.pack(">I", 0x80220000))
    verify(0x800E90C4, struct.pack(">I", 0x19AABBCC))
    verify(0x800D5C20, struct.pack(">I", 0x80230000))
    verify(0x800DDCE0, struct.pack(">2I", 0x80240000, 7))
    verify(NEIGHBOR_BEFORE, before_pad + bytes(level_nodes) + after_pad[:4] + struct.pack(">I", 0x80250000))
    verify(0x801126D0, bytes(level_raw[0x024:0x164]))
    verify(0x80112810, bytes(level_raw[0x164:0x2A4]))
    verify(0x80112950, bytes(80))
    verify(0x800DE0E0, bytes(level_raw[0x2A8:0x2CC]))
    verify(0x8018F340, bytes(level_raw[0x2CC:0x2D8]))
    verify(0x8018F350, bytes(level_raw[0x2D8:0x2E4]))
    verify(0x8018F360, bytes(level_raw[0x2E4:0x2F0]))
    verify(VIEW + 0x100, struct.pack(">H", int(2.0 * 65536.0 / (near + far))))
    verify(VIEW + 0x104, struct.pack(">4f", fov, 4.0 / 3.0, near, far))
    proj = mem.load(VIEW + 0xC0, "16f")
    cot = 1.0 / math.tan(math.radians(fov) * 0.5)
    want_proj = (
        cot / (4.0 / 3.0), 0.0, 0.0, 0.0,
        0.0, cot, 0.0, 0.0,
        0.0, 0.0, (near + far) / (near - far), -1.0,
        0.0, 0.0, 2.0 * near * far / (near - far), 0.0,
    )
    _check_floats(proj, want_proj, "projection", tol=2e-3)

    # Start on hard difficulty, then check the reset default and easy mode below.
    speeder_writable = (
        (0x800E2C74, 4), (0x800E2C78, 2), (0x800E2C7C, 8), (0x800E2C88, 12),
        (0x800E2CC0, 4), (0x800E2CC8, 4), (0x800E2CCC, 2), (0x800E2CD0, 4),
        (0x800E2CD8, 8), (0x800E2CF0, 4), (0x800E2D08, 4), (0x800E2D10, 4),
        (SPEEDER_LIVES, 4), (0x800E2D2C, 12),
        (0x800E2F08, 2), (0x800E2F0C, 2), (0x800E2F10, 2), (0x800E2F14, 8),
    )
    call(RESET_SPEEDER, 0, writable=speeder_writable)
    verify(SPEEDER_LIVES, struct.pack(">i", 3))

    # The menu sets bit 1. Ceiling clamping depends on bit 0.
    option_writable = (
        (0x800D5B34, 4), (0x800D5B3C, 12), (0x800D5B48, 2), (NODES + 0xCF4, 4),
    )
    mem.store(SAVE_DATA + 5, "B", 0)
    mem.store(SAVE_DATA + 0x1A, "4B", 0x10, 0x10, 0x02, 0x05)
    call(APPLY_OPTIONS, writable=option_writable)
    verify(0x800D5B40, struct.pack(">f", 0.65))
    verify(0x800D5B44, struct.pack(">f", 0.3))
    verify(NODES + 0xCF4, struct.pack(">i", 2))

    area = mem.alloc(AREA_SIZE)
    empty_area = mem.alloc(AREA_SIZE)
    mem.store(area + 0x18, "2B", ITEM_CEILING, 0)
    mem.store(area + 0x38, "f", 100.0)
    point = mem.alloc(12)
    mem.store(point, "3f", 1.0, 2.0, 96.0)

    # Bit 0 is 0 (unkCF4 == 2), so ceiling clamping must skip completely.
    if call(CLAMP_CEILING, area, point, _f32_bits(10.0), 0, 3, writable=()) != 0:
        raise ValueError("func_8000D778 clamped while unkCF4 bit 0 was clear")

    # Resetting NodeState sets unkCF4 = 1 and difficulty = 2 while preserving camera & unkBB8.
    call(RESET_NODES, writable=reset_writable)
    verify(NODES, _apply_reset(bytes(level_nodes)))
    call(RESET_SPEEDER, 0, writable=speeder_writable)
    verify(SPEEDER_LIVES, struct.pack(">i", 6))
    mem.store(NODES + 0xCFA, "h", 1)
    call(RESET_SPEEDER, 0, writable=speeder_writable)
    verify(SPEEDER_LIVES, struct.pack(">i", -1))

    # Toggling bit 1 on and off leaves bit 0 intact.
    call(APPLY_OPTIONS, writable=option_writable)
    verify(NODES + 0xCF4, struct.pack(">i", 3))
    mem.store(SAVE_DATA + 0x1B, "B", 0x21)
    call(APPLY_OPTIONS, writable=option_writable)
    verify(NODES + 0xCF4, struct.pack(">i", 1))

    if call(CLAMP_CEILING, 0, point, _f32_bits(10.0), 0, 3, writable=()) != 0:
        raise ValueError("func_8000D778 clamped on null area")
    if call(CLAMP_CEILING, empty_area, point, _f32_bits(10.0), 0, 3, writable=()) != 0:
        raise ValueError("func_8000D778 clamped on area without ceiling")
    if call(CLAMP_CEILING, area, point, _f32_bits(4.0), 0, 3, writable=()) != 0:
        raise ValueError("func_8000D778 clamped at exact ceiling boundary")
    if call(CLAMP_CEILING, area, point, _f32_bits(10.0), 0, 3, writable=((point + 8, 4),)) != 1:
        raise ValueError("func_8000D778 failed to clamp above ceiling")
    verify(point, struct.pack(">3f", 1.0, 2.0, 90.0))

    # Project points using the preserved camera and the level's projection matrix.
    vm.mem_write(VIEW - RAM, _identity_mat4())
    vm.mem_write(VIEW + 0x80 - RAM, _identity_mat4())
    mem.store(PREV_TIME, "d", 1.0)
    mem.store(SCREEN_INDEX, "h", 0)
    mem.store(SCREEN_MODES, "5h", 320, 240, 16, 0, 0)
    screen = mem.alloc(12, fill=0x77)

    mem.store(point, "3f", cam_pos[0] + 10.0, cam_pos[1] + 100.0, cam_pos[2] - 5.0)
    status = call(PROJECT_POINT, point, screen,
                  writable=((VIEW_TIME, 4), (WORLD_CLIP, 64), (screen, 12)))
    if status != 2:
        raise ValueError(f"func_800BAA8C on-screen returned {status} != 2")
    verify(VIEW_TIME, struct.pack(">f", 1.0))
    got_screen = mem.load(screen, "3f")
    want_screen = (
        (proj[0] * -10.0 / -100.0 + 1.0) * 160.0,
        (1.0 - proj[5] * 5.0 / -100.0) * 120.0,
        (proj[10] * 100.0 + proj[14]) / -100.0,
    )
    _check_floats(got_screen, want_screen, "on-screen projection", tol=1e-4)

    # With time unchanged, projecting another point must leave the cached matrix intact.
    mem.store(point, "3f", cam_pos[0] + 200.0, cam_pos[1] + 100.0, cam_pos[2])
    if call(PROJECT_POINT, point, screen, writable=((screen, 12),)) != 1:
        raise ValueError("func_800BAA8C off-screen did not return 1")
    off_screen = mem.load(screen, "3f")
    if not off_screen[0] >= 320.0:
        raise ValueError(f"expected off-screen X >= 320, got {off_screen[0]}")

    saved_screen = mem.read(screen, 12)
    mem.store(point, "3f", cam_pos[0], cam_pos[1] - 50.0, cam_pos[2])
    if call(PROJECT_POINT, point, screen, writable=()) != 0:
        raise ValueError("func_800BAA8C behind-camera did not return 0")
    verify(screen, saved_screen)

    mem.check_guards(verify)
    if executed != CODE_ROUTINES:
        delta = sorted(hex(a) for a in CODE_ROUTINES ^ executed)
        raise ValueError(f"Unexpected node coverage {delta}")
    print("MIPS node state passed for reset, level load, options, ceiling, difficulty and projection")
