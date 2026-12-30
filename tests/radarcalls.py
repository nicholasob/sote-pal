"""Exercise radar messages, target selection and the drone reply in the rebuilt program."""
import math
import struct

from linked import CallBuffers, guarded_calls
from resources import GUARD, RAM, STACK

VEC2_DIST_SQ = 0x8000EF20
FIND_ACTOR = 0x800265F0
SEND_MSG = 0x80026744
BROADCAST_MSG = 0x800267BC
SEND_PING = 0x800268AC
TAKE_DRONE = 0x80028610
UPDATE_DRONE = 0x80028708
DRONE_HANDLER = 0x80028A3C
TURRET_HANDLER = 0x8005B148
RELEASE_CABLE = 0x80087030
FIND_NEAREST_ATAT = 0x8008729C
SPEEDER_HANDLER = 0x8009271C
FIGHTER_HANDLER = 0x8009D33C

ROUTINES = {
    VEC2_DIST_SQ, FIND_ACTOR, SEND_MSG, BROADCAST_MSG, SEND_PING,
    TAKE_DRONE, UPDATE_DRONE, DRONE_HANDLER, TURRET_HANDLER, RELEASE_CABLE, FIND_NEAREST_ATAT,
    SPEEDER_HANDLER, FIGHTER_HANDLER,
}

ACTOR_LISTS = 0x80113E00        # ActorList **D_80113E00
DRONE_LIST = 0x80113E98
DRONE_BASE = 0x80113EC0
AREA_FLAG = 0x800D5AB0          # Area *D_800D5AB0 (0 in space, non-zero in area)
SPEEDER_COUNT = 0x800E2C74      # int D_800E2C74 (0..16)
CABLE_TEXT_TIMER = 0x800E2D10   # float D_800E2D10
CABLE_ACTIVE = 0x800E2F00       # int D_800E2F00
CABLE_TARGET = 0x800E2F04       # Atat *D_800E2F04
CABLE_COOLDOWN = 0x800E2F14     # float D_800E2F14
FIGHTER_COUNT = 0x800E2FB0      # int D_800E2FB0 (0..32)
FALL_TIMER = 0x8018F7B0         # float D_8018F7B0 (4-byte pad at 0x8018F7B4)
SPEEDER_RADAR = 0x8018F7B8      # RadarEntry D_8018F7B8[16] (512 B, ends 0x8018F9B8)
FIGHTER_RADAR = 0x8018FB38      # FighterRadarTarget D_8018FB38[32] (1024 B, ends 0x8018FF38)
RANGE_LIMIT_RODATA = 0x800EE030 # double 9000000.0 in src/ship_system.c .rodata

ENTRY_SIZE = 32
SPEEDER_CAP = 16
FIGHTER_CAP = 32

KIND_SPDR = 0x53706472          # 'Spdr'
KIND_STFT = 0x53746674          # 'Stft'
KIND_ASTR = 0x41737472          # 'Astr'
KIND_CHOR = 0x43686F72          # 'Chor'
MSG_SDKT = 0x53444B74           # 'SDKt'
MSG_CTUR = 0x63547572           # 'cTur'
KIND_TIEF = 0x54696546          # 'TieF'
KIND_ATAT = 0x41544154          # 'ATAT'
KIND_PRBT = 0x50524254          # 'PRBT'
MSG_PING = 0x70696E67           # 'ping'
MSG_KCHK = 0x4B43686B           # 'KChk'

FIGHTER_SIZE = 0x254
SPEEDER_SIZE = 0x25C
DRONE_SIZE = 0xDC
TURRET_SIZE = 0x174
ATAT_SIZE = 0x248
QNAN_BITS = 0x7FC00000
QNAN = struct.unpack(">f", struct.pack(">I", QNAN_BITS))[0]


def _f32(value):
    return struct.unpack(">I", struct.pack(">f", value))[0]


def _pack_entry(kind, eid, x, y, z, word14, strength, flags):
    if isinstance(word14, float):
        return struct.pack(">II3fffI", kind, eid & 0xFFFFFFFF, x, y, z, word14, strength, flags & 0xFFFFFFFF)
    return struct.pack(">II3fIfI", kind, eid & 0xFFFFFFFF, x, y, z, word14 & 0xFFFFFFFF, strength, flags & 0xFFFFFFFF)


def _pack_ping(kind, eid, x, y, z, word14, strength, flags):
    return struct.pack(">I", MSG_PING) + _pack_entry(kind, eid, x, y, z, word14, strength, flags)


def _check_entry_nan(mem, addr, kind, eid, y, z, strength, flags):
    raw = mem.read(addr, ENTRY_SIZE)
    gk, ge, gx, gy, gz, gd, gs, gf = struct.unpack(">II3fffI", raw)
    if (gk, ge, gy, gz, gs, gf) != (kind, eid & 0xFFFFFFFF, y, z, strength, flags & 0xFFFFFFFF):
        raise ValueError(f"NaN entry header mismatch at {addr:08X}")
    if not (math.isnan(gx) and math.isnan(gd)):
        raise ValueError(f"expected NaN x/distSq at {addr:08X}, got {gx}, {gd}")


def exercise(results, sections):
    tables = ((RANGE_LIMIT_RODATA, 8),)
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "radar calls", 120000, tables)
    mem = CallBuffers(vm)

    verify(RANGE_LIMIT_RODATA, struct.pack(">d", 9000000.0))
    # Verify compiled vehicle_system.c .data initializes speeder radar count and cable state to 0.
    for addr in (SPEEDER_COUNT, CABLE_TEXT_TIMER, CABLE_ACTIVE, CABLE_TARGET, CABLE_COOLDOWN):
        verify(addr, struct.pack(">I", 0))

    # Guard immediately outside both radar tables (including the 4-byte gap 0x8018F7B4) and fighter count.
    boundary_guards = (
        (FALL_TIMER - 16, GUARD),                       # 0x8018F7A0..0x8018F7AF
        (SPEEDER_RADAR - 4, GUARD[:4]),                 # 0x8018F7B4..0x8018F7B7 (pad after D_8018F7B0)
        (SPEEDER_RADAR + SPEEDER_CAP * ENTRY_SIZE, GUARD),  # 0x8018F9B8..0x8018F9C7
        (FIGHTER_RADAR - 16, GUARD),                    # 0x8018FB28..0x8018FB37
        (FIGHTER_RADAR + FIGHTER_CAP * ENTRY_SIZE, GUARD),  # 0x8018FF38..0x8018FF47
        (FIGHTER_COUNT - 16, GUARD),                    # 0x800E2FA0..0x800E2FAF
        (FIGHTER_COUNT + 4, GUARD),                     # 0x800E2FB4..0x800E2FC3
    )
    for addr, pattern in boundary_guards:
        vm.mem_write(addr - RAM, pattern)

    # Set up synthetic ActorList table at D_80113E00 for 'Spdr', 'Stft', 'Astr', 'Chor' and 'ATAT'.
    spdr_arr = mem.alloc(2 * SPEEDER_SIZE)
    stft_arr = mem.alloc(2 * FIGHTER_SIZE)
    drones = mem.alloc(2 * DRONE_SIZE)
    atat_arr = mem.alloc(3 * ATAT_SIZE)
    turret = mem.alloc(TURRET_SIZE)
    sender = mem.alloc(0x20)
    pos_buf = mem.alloc(12)
    msg_buf = mem.alloc(40)

    list_spdr = mem.alloc(0x28)
    list_stft = mem.alloc(0x28)
    list_chor = mem.alloc(0x28)
    list_atat = mem.alloc(0x28)
    ptrs = mem.alloc(24)
    # ActorList: +0x00 kind, +0x04 flags, +0x08 count, +0x0C size, +0x10 actors, +0x24 handler
    for addr, kind, count, size, actors, handler in (
        (list_spdr, KIND_SPDR, 2, SPEEDER_SIZE, spdr_arr, SPEEDER_HANDLER),
        (list_stft, KIND_STFT, 2, FIGHTER_SIZE, stft_arr, FIGHTER_HANDLER),
        (DRONE_LIST, KIND_ASTR, 2, DRONE_SIZE, drones, DRONE_HANDLER),
        (list_chor, KIND_CHOR, 1, TURRET_SIZE, turret, TURRET_HANDLER),
        (list_atat, KIND_ATAT, 3, ATAT_SIZE, atat_arr, 0),
    ):
        mem.store(addr, "5I", kind, 0, count, size, actors)
        mem.store(addr + 0x24, "I", handler)
    mem.store(ptrs, "6I", list_spdr, list_stft, DRONE_LIST, list_chor, list_atat, 0)
    mem.store(ACTOR_LISTS, "I", ptrs)

    # Place id=1 at index 0 and id=0 at index 1 so broadcast tests skipping non-zero IDs first.
    spdr1, spdr0 = spdr_arr, spdr_arr + SPEEDER_SIZE
    stft1, stft0 = stft_arr, stft_arr + FIGHTER_SIZE
    atat10, atat20, atat30 = atat_arr, atat_arr + ATAT_SIZE, atat_arr + 2 * ATAT_SIZE
    mem.store(spdr1, "Ihh", KIND_SPDR, 1, 0)
    mem.store(spdr0, "Ihh", KIND_SPDR, 0, 0)
    mem.store(spdr0 + 0x50, "3f", 0.0, 0.0, 500.0)
    mem.store(stft1, "Ihh", KIND_STFT, 1, 0)
    mem.store(stft0, "Ihh", KIND_STFT, 0, 0)
    mem.store(stft0 + 0x50, "3f", 10.0, -20.0, 500.0)
    mem.store(stft0 + 0x220, "I", turret)
    mem.store(atat10, "Ihh", KIND_ATAT, 10, 0)
    mem.store(atat20, "Ihh", KIND_ATAT, 20, 0)
    mem.store(atat30, "Ihh", KIND_ATAT, 30, 0)

    # Speeder radar (D_8018F7B8[16], D_800E2C74): id filter, exact 32 B copy, cap 16.
    p0 = _pack_ping(KIND_ATAT, 7, 1.5, -2.5, 3.5, 0x12345678, 0.75, 0x01000005)
    vm.mem_write(msg_buf - RAM, p0)
    call(SEND_MSG, spdr1, msg_buf, writable=())
    call(BROADCAST_MSG, KIND_SPDR, msg_buf, writable=((SPEEDER_RADAR, ENTRY_SIZE), (SPEEDER_COUNT, 4)))
    verify(SPEEDER_COUNT, struct.pack(">i", 1))
    verify(SPEEDER_RADAR, p0[4:])
    verify(msg_buf, p0)

    # Real func_800268AC: null actor is a no-op; negative short sender->id sign-extends to int.
    mem.store(sender, "Ihh", KIND_ATAT, -3, 0)
    mem.store(pos_buf, "3f", -11.0, 22.0, 33.0)
    call(SEND_PING, 0, sender, pos_buf, _f32(0.5), 0x9, writable=())
    call(
        SEND_PING, spdr0, sender, pos_buf, _f32(0.5), 0x00000009,
        writable=((SPEEDER_RADAR + ENTRY_SIZE, ENTRY_SIZE), (SPEEDER_COUNT, 4)),
    )
    verify(SPEEDER_COUNT, struct.pack(">i", 2))
    got_s1 = mem.read(SPEEDER_RADAR + ENTRY_SIZE, ENTRY_SIZE)
    if got_s1[:20] != struct.pack(">Ii3f", KIND_ATAT, -3, -11.0, 22.0, 33.0) or got_s1[24:] != struct.pack(">fI", 0.5, 9):
        raise ValueError("func_800268AC speeder payload mismatch")

    # Real func_800268AC with null sender and null position -> zeros kind/id/position.
    call(
        SEND_PING, spdr0, 0, 0, _f32(0.25), 1,
        writable=((SPEEDER_RADAR + 2 * ENTRY_SIZE, ENTRY_SIZE), (SPEEDER_COUNT, 4)),
    )
    verify(SPEEDER_COUNT, struct.pack(">i", 3))
    got_s2 = mem.read(SPEEDER_RADAR + 2 * ENTRY_SIZE, ENTRY_SIZE)
    if got_s2[:20] != struct.pack(">Ii3f", 0, 0, 0.0, 0.0, 0.0) or got_s2[24:] != struct.pack(">fI", 0.25, 1):
        raise ValueError("func_800268AC null sender/position mismatch")

    # Fill slots 3..15 to exact capacity 16.
    for slot in range(3, SPEEDER_CAP):
        pkt = _pack_ping(KIND_ATAT, 100 + slot, float(slot), float(-slot), 10.0, 0xA000 + slot, 1.0, slot)
        vm.mem_write(msg_buf - RAM, pkt)
        call(SEND_MSG, spdr0, msg_buf, writable=((SPEEDER_RADAR + slot * ENTRY_SIZE, ENTRY_SIZE), (SPEEDER_COUNT, 4)))
        verify(SPEEDER_RADAR + slot * ENTRY_SIZE, pkt[4:])
    verify(SPEEDER_COUNT, struct.pack(">i", SPEEDER_CAP))

    # 17th ping dropped silently (count stays 16, zero writes).
    vm.mem_write(msg_buf - RAM, _pack_ping(KIND_ATAT, 999, 0.0, 0.0, 0.0, 0xDEADBEEF, 1.0, 1))
    call(SEND_MSG, spdr0, msg_buf, writable=())
    verify(SPEEDER_COUNT, struct.pack(">i", SPEEDER_CAP))

    # Real speeder radar consumer (func_8008729C -> vec2DistanceSquared,
    #    func_800265F0, func_80087030): reads D_8018F7B8 populated by SEND_PING.
    mem.store(SPEEDER_COUNT, "i", 0)
    samples = (
        (KIND_PRBT, 10, 1.0, 0.0, 500.0),    # closer, but non-ATAT -> ignored
        (KIND_ATAT, 10, 100.0, 0.0, 0.0),    # ATAT distSq = 10000
        (KIND_ATAT, 20, 30.0, 0.0, 999.0),   # ATAT distSq = 900 (2D XY, Z ignored)
        (KIND_ATAT, 30, 0.0, 30.0, 500.0),   # ATAT tied distSq = 900 -> strict '<' keeps id=20
    )
    for idx, (kind, eid, x, y, z) in enumerate(samples):
        mem.store(sender, "Ihh", kind, eid, 0)
        mem.store(pos_buf, "3f", x, y, z)
        call(
            SEND_PING, spdr0, sender, pos_buf, _f32(1.0), 1,
            writable=((SPEEDER_RADAR + idx * ENTRY_SIZE, ENTRY_SIZE), (SPEEDER_COUNT, 4)),
        )
    verify(SPEEDER_COUNT, struct.pack(">i", len(samples)))

    # Early return when D_8018F7B0 > 0.0f or D_800E2D10 > 0.0f.
    mem.store(FALL_TIMER, "f", 1.5)
    call(FIND_NEAREST_ATAT, spdr0, writable=())
    mem.store(FALL_TIMER, "f", 0.0)
    mem.store(CABLE_TEXT_TIMER, "f", 0.5)
    call(FIND_NEAREST_ATAT, spdr0, writable=())
    mem.store(CABLE_TEXT_TIMER, "f", 0.0)

    # Selects nearest ATAT (id=20) via func_800265F0.
    call(FIND_NEAREST_ATAT, spdr0, writable=((CABLE_TARGET, 4),))
    verify(CABLE_TARGET, struct.pack(">I", atat20))

    # Fallen ATAT (state == 7) clears D_800E2F04 and triggers func_80087030 when cable active.
    mem.store(atat20 + 0x1EC, "i", 7)
    mem.store(CABLE_ACTIVE, "i", 1)
    call(FIND_NEAREST_ATAT, spdr0, writable=((CABLE_TARGET, 4), (CABLE_ACTIVE, 4), (CABLE_COOLDOWN, 4)))
    verify(CABLE_TARGET, struct.pack(">I", 0))
    verify(CABLE_ACTIVE, struct.pack(">i", 0))
    verify(CABLE_COOLDOWN, struct.pack(">f", 3.0))

    # Gone ATAT (flags & 0x20) also clears D_800E2F04.
    mem.store(atat20 + 0x1EC, "i", 0)
    mem.store(atat20 + 6, "h", 0x20)
    call(FIND_NEAREST_ATAT, spdr0, writable=((CABLE_TARGET, 4),))
    verify(CABLE_TARGET, struct.pack(">I", 0))

    # Exact zero 2D distance (nearestDistance == 0.0) is rejected by strict '> 0.0'.
    mem.store(SPEEDER_COUNT, "i", 0)
    mem.store(sender, "Ihh", KIND_ATAT, 10, 0)
    mem.store(pos_buf, "3f", 0.0, 0.0, 123.0)
    call(SEND_PING, spdr0, sender, pos_buf, _f32(1.0), 1, writable=((SPEEDER_RADAR, ENTRY_SIZE), (SPEEDER_COUNT, 4)))
    call(FIND_NEAREST_ATAT, spdr0, writable=((CABLE_TARGET, 4),))
    verify(CABLE_TARGET, struct.pack(">I", 0))

    # Fighter radar (D_8018FB38[32], D_800E2FB0): id filter, 2D XY distSq,
    #    area 9,000,000 cutoff, space uncapped, exact cap 32, tie eviction.
    mem.store(FIGHTER_COUNT, "i", 0)
    mem.store(AREA_FLAG, "I", 0x80200000)

    # Non-zero fighter->id ignored (even msg+0x18 untouched).
    f_ign = _pack_ping(KIND_TIEF, 1, 13.0, -16.0, -900.0, 0x55555555, 0.8, 0x01000001)
    vm.mem_write(msg_buf - RAM, f_ign)
    call(SEND_MSG, stft1, msg_buf, writable=())
    verify(msg_buf, f_ign)

    # Broadcast hits stft1 (ignored) then stft0: dx=-3, dy=-4, dz=1400 -> distSq=25.0 (Z ignored).
    call(BROADCAST_MSG, KIND_STFT, msg_buf, writable=((msg_buf + 0x18, 4), (FIGHTER_RADAR, ENTRY_SIZE), (FIGHTER_COUNT, 4)))
    verify(FIGHTER_COUNT, struct.pack(">i", 1))
    verify(FIGHTER_RADAR, _pack_entry(KIND_TIEF, 1, 13.0, -16.0, -900.0, 25.0, 0.8, 0x01000001))
    verify(msg_buf + 0x18, struct.pack(">f", 25.0))

    # Exact area boundary: dx=3000.0 -> distSq=9,000,000.0 ACCEPTED.
    vm.mem_write(msg_buf - RAM, _pack_ping(KIND_TIEF, 2, 3010.0, -20.0, 0.0, 0, 0.6, 0x02000001))
    call(SEND_MSG, stft0, msg_buf, writable=((msg_buf + 0x18, 4), (FIGHTER_RADAR + ENTRY_SIZE, ENTRY_SIZE), (FIGHTER_COUNT, 4)))
    verify(FIGHTER_COUNT, struct.pack(">i", 2))
    verify(FIGHTER_RADAR + ENTRY_SIZE, _pack_entry(KIND_TIEF, 2, 3010.0, -20.0, 0.0, 9000000.0, 0.6, 0x02000001))

    # Over area limit: dx=3001.0 -> distSq=9,006,001.0 > 9,000,000.0 REJECTED (msg+0x18 still written).
    vm.mem_write(msg_buf - RAM, _pack_ping(KIND_TIEF, 3, 3011.0, -20.0, 0.0, 0, 0.5, 1))
    call(SEND_MSG, stft0, msg_buf, writable=((msg_buf + 0x18, 4),))
    verify(FIGHTER_COUNT, struct.pack(">i", 2))
    verify(msg_buf + 0x18, struct.pack(">f", 9006001.0))

    # Space mode (D_800D5AB0 == 0): dx=4000.0 -> distSq=16,000,000.0 ACCEPTED via real func_800268AC.
    mem.store(AREA_FLAG, "I", 0)
    mem.store(sender, "Ihh", KIND_TIEF, 4, 0)
    mem.store(pos_buf, "3f", 4010.0, -20.0, 77.0)
    call(
        SEND_PING, stft0, sender, pos_buf, _f32(0.4), 0x10000001,
        writable=((FIGHTER_RADAR + 2 * ENTRY_SIZE, ENTRY_SIZE), (FIGHTER_COUNT, 4)),
    )
    verify(FIGHTER_COUNT, struct.pack(">i", 3))
    verify(FIGHTER_RADAR + 2 * ENTRY_SIZE, _pack_entry(KIND_TIEF, 4, 4010.0, -20.0, 77.0, 16000000.0, 0.4, 0x10000001))

    # Reset and fill exact 32 slots with two tied farthest entries at indices 5 and 19 (distSq=2500.0).
    mem.store(FIGHTER_COUNT, "i", 0)
    mem.store(AREA_FLAG, "I", 0x80200000)
    for slot in range(FIGHTER_CAP):
        dx = 50.0 if slot in (5, 19) else float(slot + 1)
        vm.mem_write(msg_buf - RAM, _pack_ping(KIND_TIEF, 200 + slot, 10.0 + dx, -20.0, float(slot), 0, 1.0, slot))
        call(SEND_MSG, stft0, msg_buf, writable=((msg_buf + 0x18, 4), (FIGHTER_RADAR + slot * ENTRY_SIZE, ENTRY_SIZE), (FIGHTER_COUNT, 4)))
        verify(FIGHTER_RADAR + slot * ENTRY_SIZE, _pack_entry(KIND_TIEF, 200 + slot, 10.0 + dx, -20.0, float(slot), dx * dx, 1.0, slot))
    verify(FIGHTER_COUNT, struct.pack(">i", FIGHTER_CAP))
    slot5_orig = mem.read(FIGHTER_RADAR + 5 * ENTRY_SIZE, ENTRY_SIZE)
    slot19_orig = mem.read(FIGHTER_RADAR + 19 * ENTRY_SIZE, ENTRY_SIZE)

    # Full table tie with maxDist (distSq == 2500.0): strict '<' refuses replacement.
    vm.mem_write(msg_buf - RAM, _pack_ping(KIND_TIEF, 300, 60.0, -20.0, 0.0, 0, 0.5, 9))
    call(SEND_MSG, stft0, msg_buf, writable=((msg_buf + 0x18, 4),))
    verify(FIGHTER_RADAR + 5 * ENTRY_SIZE, slot5_orig)
    verify(FIGHTER_RADAR + 19 * ENTRY_SIZE, slot19_orig)

    # Full table farther (distSq == 3600.0): refused.
    vm.mem_write(msg_buf - RAM, _pack_ping(KIND_TIEF, 301, 70.0, -20.0, 0.0, 0, 0.5, 9))
    call(SEND_MSG, stft0, msg_buf, writable=((msg_buf + 0x18, 4),))

    # Full table closer (distSq == 100.0): strict '>' picks FIRST tied max (slot 5, not 19).
    vm.mem_write(msg_buf - RAM, _pack_ping(KIND_TIEF, 302, 20.0, -20.0, 1.0, 0, 0.9, 0x04000001))
    call(SEND_MSG, stft0, msg_buf, writable=((msg_buf + 0x18, 4), (FIGHTER_RADAR + 5 * ENTRY_SIZE, ENTRY_SIZE)))
    verify(FIGHTER_RADAR + 5 * ENTRY_SIZE, _pack_entry(KIND_TIEF, 302, 20.0, -20.0, 1.0, 100.0, 0.9, 0x04000001))
    verify(FIGHTER_RADAR + 19 * ENTRY_SIZE, slot19_orig)

    # Next closer (distSq == 49.0): now evicts slot 19.
    vm.mem_write(msg_buf - RAM, _pack_ping(KIND_TIEF, 303, 17.0, -20.0, 2.0, 0, 0.85, 0x04000005))
    call(SEND_MSG, stft0, msg_buf, writable=((msg_buf + 0x18, 4), (FIGHTER_RADAR + 19 * ENTRY_SIZE, ENTRY_SIZE)))
    verify(FIGHTER_RADAR + 19 * ENTRY_SIZE, _pack_entry(KIND_TIEF, 303, 17.0, -20.0, 2.0, 49.0, 0.85, 0x04000005))

    # IEEE-754 qNaN behavior in fighter MSG_PING (MIPS c.lt.d / c.lt.s).
    nan_pkt = _pack_ping(KIND_TIEF, 400, QNAN, -20.0, 0.0, 0, 0.5, 1)
    vm.mem_write(msg_buf - RAM, nan_pkt)
    call(SEND_MSG, stft0, msg_buf, writable=((msg_buf + 0x18, 4),))
    if not math.isnan(mem.load(msg_buf + 0x18, "f")[0]):
        raise ValueError("expected qNaN distSq in message")

    # Existing qNaN at slot 3 in full table: skipped by '>', finite farthest slot 31 (1024.0) evicted.
    nan_slot = _pack_entry(KIND_TIEF, 401, QNAN, -20.0, 3.0, QNAN, 0.5, 1)
    vm.mem_write(FIGHTER_RADAR + 3 * ENTRY_SIZE - RAM, nan_slot)
    near3 = _pack_ping(KIND_TIEF, 402, 11.0, -20.0, 4.0, 0, 0.7, 2)
    vm.mem_write(msg_buf - RAM, near3)
    call(SEND_MSG, stft0, msg_buf, writable=((msg_buf + 0x18, 4), (FIGHTER_RADAR + 31 * ENTRY_SIZE, ENTRY_SIZE)))
    verify(FIGHTER_RADAR + 3 * ENTRY_SIZE, nan_slot)
    verify(FIGHTER_RADAR + 31 * ENTRY_SIZE, _pack_entry(KIND_TIEF, 402, 11.0, -20.0, 4.0, 1.0, 0.7, 2))

    # All 32 slots qNaN: maxDist=-1.0f, maxIdx=-1, finite distSq>=0 never writes [-1].
    for slot in range(FIGHTER_CAP):
        vm.mem_write(FIGHTER_RADAR + slot * ENTRY_SIZE - RAM, nan_slot)
    vm.mem_write(msg_buf - RAM, near3)
    call(SEND_MSG, stft0, msg_buf, writable=((msg_buf + 0x18, 4),))

    # Incoming qNaN when < 32 (even with D_800D5AB0 != 0): c.lt.d(9e6, qNaN) false -> appended.
    mem.store(FIGHTER_COUNT, "i", 0)
    vm.mem_write(msg_buf - RAM, nan_pkt)
    call(SEND_MSG, stft0, msg_buf, writable=((msg_buf + 0x18, 4), (FIGHTER_RADAR, ENTRY_SIZE), (FIGHTER_COUNT, 4)))
    verify(FIGHTER_COUNT, struct.pack(">i", 1))
    _check_entry_nan(mem, FIGHTER_RADAR, KIND_TIEF, 400, -20.0, 0.0, 0.5, 1)

    # 'Chor' centers the gun and the camera on its own angles.
    angles = (13.5, -17.25, 38.0)
    mem.store(turret, "Ihh", KIND_CHOR, 0, 0)
    mem.store(turret + 0x14, "3f", *angles)
    mem.store(msg_buf, "I", MSG_CTUR)
    call(SEND_MSG, turret, msg_buf, writable=((turret + 0x114, 12), (turret + 0x12C, 12)))
    for offset in (0x114, 0x12C):
        verify(turret + offset, struct.pack(">3f", *angles))

    # Leave the first Astr busy. Allocating a large one must keep its owner.
    drone = drones + DRONE_SIZE
    mem.store(DRONE_BASE, "I", drones)
    for i, actor in enumerate((drones, drone)):
        mem.store(actor, "Ihh", KIND_ASTR, i, 0)
        mem.store(actor + 0xD0, "4hI", 1 - i, 3, 5, 6, stft0)
    actual = call(TAKE_DRONE, 1, writable=((drone + 0x60, 16), (drone + 0xD0, 8)))
    if actual != drone or call(TAKE_DRONE, 0) != 0:
        raise ValueError("Astr allocation did not take exactly the free slot")
    verify(drone + 0x60, struct.pack(">4f", 40, 50, -50, 50))
    verify(drone + 0xD0, struct.pack(">4hI", 1, 1, 25, -1, stft0))

    # SDKt stores a signed halfword on the drone. The fighter compares
    # a full word in KChk and replies to the sender only on equality.
    for number, stored in ((42, 42), (0x12348000, -32768), (0x1234FFFF, -1)):
        mem.store(msg_buf, "II", MSG_SDKT, number)
        call(SEND_MSG, drone, msg_buf, writable=((drone + 0xD6, 2),))
        verify(drone + 0xD6, struct.pack(">h", stored))
    for point, sent, kill in ((42, 41, False), (42, 42, True), (-1, 0xFFFF, False),
                              (-1, -1, True), (0x1234FFFF, 0x1234FFFF, True)):
        mem.store(turret + 0x6C, "i", point)
        mem.store(drone + 0xD0, "h", 1)
        mem.store(msg_buf, "IIi", MSG_KCHK, drone, sent)
        call(SEND_MSG, stft0, msg_buf, writable=((drone + 0xD0, 2),) if kill else ())
        verify(drone + 0xD0, struct.pack(">h", 0 if kill else 1))

    # Exercise the actual sender as well. A -1 path point suppresses the
    # message even if the fighter would reply. Other negatives sign-extend.
    frame = STACK - 0x78
    for owner, active, number, point in (
        (0, 1, 42, 42), (stft0, 0, 42, 42), (stft0, 1, -1, -1),
        (stft0, 1, 0, 0), (stft0, 1, 42, 41), (stft0, 1, -32768, 32768),
        (stft0, 1, -32768, -32768), (stft0, 1, 0x1002A, 42),
    ):
        mem.store(turret + 0x6C, "i", point)
        mem.store(drone + 0xD0, "h", active)
        mem.store(drone + 0xD8, "I", owner)
        mem.store(msg_buf, "Ii", MSG_SDKT, number)
        call(SEND_MSG, drone, msg_buf, writable=((drone + 0xD6, 2),))
        signed = (number & 0x7FFF) - (number & 0x8000)
        sent = owner and active and signed != -1
        kill = sent and signed == point
        vm.mem_write(frame - RAM, b"\xA5" * 0x78)
        call(UPDATE_DRONE, drone, writable=((drone + 0xD0, 2),) if kill else ())
        verify(drone + 0xD0, struct.pack(">h", 0 if kill else active))
        verify(frame + 0x18, b"\xA5" * 0x20)
        verify(frame + 0x38, struct.pack(">IIi", MSG_KCHK, drone, signed) if sent else b"\xA5" * 12)
        verify(frame + 0x44, b"\xA5" * 0x34)

    for addr, pattern in boundary_guards:
        verify(addr, pattern)
    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"radarcalls missed routines: {sorted(hex(a) for a in ROUTINES - executed)}")
    print(f"MIPS radarcalls passed ({len(ROUTINES)} compiled routines, cap 16/32, consumer, ties, NaNs, cTur, Astr allocation, SDKt, KChk->KKil)")
