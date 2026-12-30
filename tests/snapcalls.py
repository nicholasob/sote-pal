"""Exercise the compiled camera snapshot and restore routines in src/camera.c."""
import struct

from linked import CallBuffers, guarded_calls
from resources import RAM

SNAPSHOT = 0x8000AFAC           # func_8000AFAC (src/camera.c)
RESTORE = 0x8000B160            # func_8000B160 (src/camera.c)
ROUTINES = {SNAPSHOT, RESTORE}

CAMERAS_PTR = 0x800D1380        # Camera *D_800D1380 (.data, 18 B through 0x800D1391)
CURRENT_PTR = 0x800D1384        # Camera *D_800D1384
CURRENT_IDX = 0x800D1388        # int D_800D1388
MANUAL_FLAG = 0x800D1390        # short D_800D1390
SCRATCH_BSS = 0x80112D00        # Vec3..float + 2B gap @ D12 + 4B gap @ D1C (32 B)
MOVE_LIVE = 0x80112D20          # CameraMove D_80112D20 (136 B)
SAVED_ACTIVE = 0x80112DA8       # int D_80112DA8[10] (40 B, last word @ 0x80112DCC)
SAVED_MATS = 0x80112DD0         # Mat4 D_80112DD0[10] (640 B)
MOVE_SAVED = 0x80113050         # CameraMove D_80113050 (136 B)
SAVED_IDX = 0x801130D8          # int D_801130D8
NEXT_BSS = 0x801130E0           # src/bitmap_text.c .bss (8 B)

COUNT, CAM_SIZE, MOVE_SIZE = 10, 0x80, 0x88


def _mat(slot, dx=0.0, dy=0.0, dz=0.0):
    vals = [float(slot * 16 + k + 1) * 0.25 for k in range(16)]
    vals[12], vals[13], vals[14], vals[15] = vals[12] + dx, vals[13] + dy, vals[14] + dz, 1.0 + slot * 0.5
    return struct.pack(">16f", *vals)


def _camera_bytes(slot, active, look_kind, look_at, dx=0.0, dy=0.0, dz=0.0):
    head = struct.pack(">IhhIhHI", active, slot % 5, (slot + 1) % 4, 0x80260000 + slot * 16,
                       look_kind, 0xBEE0 + slot, look_at)
    tail = struct.pack(">9fII", *(float(slot + k) * 0.5 for k in range(9)),
                       0x80270000 + slot * 8, 0x80280000 + slot * 8)
    return head + _mat(slot, dx, dy, dz) + tail


def _move_bytes(from_idx, to_idx, look_kind, look_at, seed=1):
    body = bytearray((seed + i * 7) & 0xFF for i in range(MOVE_SIZE))
    struct.pack_into(">Ihh", body, 0x00, 0x10203040 + seed, from_idx, to_idx)
    struct.pack_into(">hHI", body, 0x80, look_kind, 0xCAFE, look_at)
    return bytes(body)


def exercise(results, sections):
    vm, call, verify, executed = guarded_calls(
        results, sections, ROUTINES, "camera snapshot", 10000, ((CAMERAS_PTR, 18),)
    )
    verify(CAMERAS_PTR, bytes(18))
    mem = CallBuffers(vm)
    cams = mem.alloc(COUNT * CAM_SIZE)
    off_buf = mem.alloc(12)
    scratch_sentinel = bytes((0x40 + i) for i in range(32))
    next_sentinel = bytes.fromhex("D1D2D3D4D5D6D7D8")
    vm.mem_write(MANUAL_FLAG - RAM, struct.pack(">h", 0x1234))
    vm.mem_write(SCRATCH_BSS - RAM, scratch_sentinel)
    vm.mem_write(NEXT_BSS - RAM, next_sentinel)
    mem.store(CAMERAS_PTR, "4I", cams, cams + 3 * CAM_SIZE, 9, 0x13572468)

    actives = [1, 0, 1, 1, 0, 1, 0, 1, 0, 0x76543210]
    for i in range(COUNT):
        vm.mem_write(cams + i * CAM_SIZE - RAM, _camera_bytes(i, actives[i], i % 4, 0x80250000 + i * 4))
    move_a = _move_bytes(2, 9, 1, 0x8025AAAA, seed=3)
    vm.mem_write(MOVE_LIVE - RAM, move_a)

    # The snapshot writes only the 824 bytes from 0x80112DA8 through 0x801130DF.
    call(SNAPSHOT, writable=((SAVED_ACTIVE, 824),))
    verify(SAVED_ACTIVE, struct.pack(">10I", *actives))
    verify(SAVED_MATS, b"".join(_mat(i) for i in range(COUNT)))
    verify(MOVE_SAVED, move_a)
    verify(SAVED_IDX, struct.pack(">II", 9, 0x13572468))

    # Clear live state, make both cameras target the same object and restore.
    for i in range(COUNT):
        vm.mem_write(cams + i * CAM_SIZE - RAM, struct.pack(">I", 0xDEADBEEF))
        vm.mem_write(cams + i * CAM_SIZE + 0x14 - RAM, bytes(64))
    mem.store(cams + 2 * CAM_SIZE + 0x0C, "hHI", 3, 0xBEE2, 0x80259999)
    mem.store(cams + 9 * CAM_SIZE + 0x10, "I", 0x80259999)
    vm.mem_write(MOVE_LIVE - RAM, bytes([0xCC] * MOVE_SIZE))
    mem.store(CURRENT_PTR, "3I", 0, 0, 0)
    dx1, dy1, dz1 = 10.5, -20.25, 3.75
    mem.store(off_buf, "3f", dx1, dy1, dz1)
    restore_writable = tuple(
        r for i in range(COUNT) for r in (
            (cams + i * CAM_SIZE, 4), (cams + i * CAM_SIZE + 0x14, 64), (SAVED_MATS + i * 64 + 48, 12),
        )
    ) + ((MOVE_LIVE, MOVE_SIZE), (CURRENT_PTR, 12))
    call(RESTORE, off_buf, writable=restore_writable)
    for i in range(COUNT):
        lk = 3 if i == 2 else i % 4
        la = 0x80259999 if i in (2, 9) else 0x80250000 + i * 4
        verify(cams + i * CAM_SIZE, _camera_bytes(i, actives[i], lk, la, dx1, dy1, dz1))
    verify(SAVED_MATS, b"".join(_mat(i, dx1, dy1, dz1) for i in range(COUNT)))
    want_move = bytearray(move_a)
    struct.pack_into(">h", want_move, 0x80, 3)
    struct.pack_into(">I", want_move, 0x84, 0x80259999)
    verify(MOVE_LIVE, bytes(want_move))
    verify(CURRENT_PTR, struct.pack(">3I", cams + 9 * CAM_SIZE, 9, 0x13572468))

    # A second restore adds to the saved offset. Distinct targets retain the saved lookAt.
    mem.store(cams + 9 * CAM_SIZE + 0x10, "I", 0x80258888)
    vm.mem_write(MOVE_LIVE - RAM, bytes([0x33] * MOVE_SIZE))
    dx2, dy2, dz2 = -1.5, 4.25, -0.75
    mem.store(off_buf, "3f", dx2, dy2, dz2)
    call(RESTORE, off_buf, writable=restore_writable)
    verify(SAVED_MATS, b"".join(_mat(i, dx1 + dx2, dy1 + dy2, dz1 + dz2) for i in range(COUNT)))
    verify(MOVE_LIVE, move_a)
    # Even NO_CAMERA forms a pointer one record before the array in PAL.
    mem.store(CURRENT_IDX, "iI", -1, 0)
    call(SNAPSHOT, writable=((SAVED_ACTIVE, 824),))
    mem.store(off_buf, "3f", 0.0, 0.0, 0.0)
    call(RESTORE, off_buf, writable=restore_writable)
    verify(CURRENT_PTR, struct.pack(">IiI", (cams - CAM_SIZE) & 0xFFFFFFFF, -1, 0))

    verify(MANUAL_FLAG, struct.pack(">h", 0x1234))
    verify(SCRATCH_BSS, scratch_sentinel)
    verify(NEXT_BSS, next_sentinel)
    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError("incomplete camera snapshot call graph")
    print("MIPS camera snapshot passed for 10 slots, CameraMove, offsets, lookAt branches and gaps")
