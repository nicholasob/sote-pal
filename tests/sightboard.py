"""Exercise boss line-of-sight checks (func_8003E168) with real wall and Boxx raycasts."""
import math
import struct

import unicorn as uc
from unicorn import mips_const as reg
from linked import CallBuffers, guarded_calls
from placecalls import (
    AREA_SIZE, COLLISION_STATE, ITEM_NEIGHBORS, ITEM_NODE_9, MESH_SIZE,
    NODE_MESHES, NODE_SIZE, RAY_BACKFACE, VERTEX_ARRAY,
)
from resources import RAM

SIGHT_TEST = 0x8003E168         # func_8003E168 (src/navigation.c)
DEBUG_KIND = 0x800B9A64         # func_800B9A64 (src/frame_time.c)

IG88_GUN0 = 0x800DF698          # Vec3 D_800DF698 in src/navigation.c .data
IG88_GUN1 = 0x800DF6A4          # Vec3 D_800DF6A4 in src/navigation.c .data
BOXX_COUNT = 0x80113FF0         # D_80113FE8.count
BOXX_PTR = 0x80114010           # Boxx *D_80114010

BOSS_SIZE = 0x7C8
ACTOR_SIZE = 0x70
BOXX_SIZE = 0xE0
PROP_SIZE = 0xA4

# 41 genuine compiled routines across 15 units (zero mocks).
ROUTINES = {
    SIGHT_TEST,
    # Vector, matrix, math, and debug leaf
    0x8000EF4C, 0x8000EF6C, 0x8000F0A4, 0x8000F1E0,
    0x8000F240, 0x8000F2C8, 0x8000F2F4,
    0x800102E0, 0x80010398,
    0x800BE510, DEBUG_KIND,
    # Area lookup and raycast pipeline
    0x80019038,
    0x80065DF0, 0x80065CF4, 0x80065738, 0x800656B8, 0x80065624,
    0x80035910, 0x800A3BA8,
    # Real Boxx raycast (writes *actor even when withActors == 0)
    0x80055048, 0x80054AEC, 0x80054978, 0x80054A7C,
    # Real static mesh/triangle/plane raycast
    0x80004598, 0x800044F4, 0x80004340, 0x800039A8,
    0x800038D0, 0x80002DF8,
    0x80002830, 0x800026E4, 0x80001E40,
    0x800111BC,
    # Node/mesh getters
    0x800114F8, 0x800115A8, 0x800115B0, 0x80011538, 0x80011530, 0x80011548, 0x80011574,
}


def _tag(text):
    return int.from_bytes(text, "big")


def _mat4(tx=0.0, ty=0.0, tz=0.0, yaw_deg=0.0):
    s, c = math.sin(math.radians(yaw_deg)), math.cos(math.radians(yaw_deg))
    return (c, s, 0.0, 0.0, -s, c, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, tx, ty, tz, 1.0)


def exercise(results, sections):
    tables = ((IG88_GUN0, 12), (IG88_GUN1, 12))
    vm, invoke, verify, executed = guarded_calls(results, sections, ROUTINES, "sightboard", 100000, tables)
    mem = CallBuffers(vm)

    # Read-only observer on empty leaf func_800B9A64 (no register or PC changes).
    kinds = []

    def on_kind(cpu, pc, size, data):
        kinds.append(cpu.reg_read(reg.UC_MIPS_REG_A0) & 0xFFFFFFFF)

    vm.hook_add(uc.UC_HOOK_CODE, on_kind, begin=DEBUG_KIND, end=DEBUG_KIND)

    # Static wall at y = 20, x in [-20, 20], z in [0, 12], facing -Y (blocks rays from y=0 to y=40).
    verts = mem.alloc(6 * 12)
    mem.store(
        verts, "18f",
        -20.0, 20.0, 0.0, 20.0, 20.0, 0.0, 20.0, 20.0, 12.0,
        -20.0, 20.0, 0.0, 20.0, 20.0, 12.0, -20.0, 20.0, 12.0,
    )
    mesh = mem.alloc(MESH_SIZE)
    mem.store(mesh, "6fhhII", -20.0, 20.0, 0.0, 20.0, 20.0, 12.0, 2, 3, 0, 0)
    mesh_list = mem.alloc(4)
    mem.store(mesh_list, "I", mesh)
    wall_node = mem.alloc(NODE_SIZE)
    mem.store(wall_node, "HHIIiI", NODE_MESHES, 0, 0, 0, 1, mesh_list)

    wall_area = mem.alloc(AREA_SIZE)
    wall_nbr = mem.alloc(8)
    mem.store(wall_nbr, "II", wall_area, 0)
    mem.store(wall_area, "I3fIhh", 1, 0.0, 0.0, 0.0, 0, 0, 0)
    mem.store(wall_area + 0x18, "3B", ITEM_NEIGHBORS, ITEM_NODE_9, 0)
    mem.store(wall_area + 0x38, "3I", wall_nbr, wall_node, 0)

    open_area = mem.alloc(AREA_SIZE)
    open_nbr = mem.alloc(8)
    mem.store(open_nbr, "II", open_area, 0)
    mem.store(open_area, "I3fIhh", 2, 0.0, 0.0, 0.0, 0, 0, 0)
    mem.store(open_area + 0x18, "2B", ITEM_NEIGHBORS, 0)
    mem.store(open_area + 0x38, "2I", open_nbr, 0)

    wall_prop = mem.alloc(PROP_SIZE)
    mem.store(wall_prop + 0x60, "I", wall_area)
    open_prop = mem.alloc(PROP_SIZE)
    mem.store(open_prop + 0x60, "I", open_area)

    boxes = mem.alloc(2 * BOXX_SIZE)
    boss = mem.alloc(BOSS_SIZE)
    target = mem.alloc(ACTOR_SIZE)

    mem.store(RAY_BACKFACE, "I", 0)
    mem.store(VERTEX_ARRAY, "I", verts)

    def set_box(idx, kind, pos, half, prop):
        addr = boxes + idx * BOXX_SIZE
        vm.mem_write(addr - RAM, bytes(BOXX_SIZE))
        mem.store(addr, "I", kind)
        mem.store(addr + 0x20, "16f", *_mat4(*pos))
        mem.store(addr + 0x70, "I", prop)
        mem.store(addr + 0x80, "ff", half, half)
        mem.store(addr + 0x98, "16f", *_mat4(-pos[0], -pos[1], -pos[2]))
        return addr

    def check_case(label, name, *, wall=False, boxes_spec=(), target_mode="actor",
                   tpos=(0.0, 40.0, 0.0), bt=(2.0, 10.0), boss_mat=None,
                   gun=0, stage=0, facing=0.8, min_facing=0.5, other=0,
                   want_ret, want_kinds=()):
        kinds.clear()
        area = wall_area if wall else open_area
        prop = wall_prop if wall else open_prop
        box_ptrs = [set_box(i, k, p, h, prop) for i, (k, p, h) in enumerate(boxes_spec)]
        mem.store(BOXX_COUNT, "i", len(box_ptrs))
        mem.store(BOXX_PTR, "I", boxes if box_ptrs else 0)

        if target_mode == "null":
            tptr = 0
        elif target_mode == "box0":
            tptr = box_ptrs[0]
            mem.store(tptr + 0x68, "ff", *bt)
        else:
            tptr = target
            vm.mem_write(target - RAM, bytes(ACTOR_SIZE))
            mem.store(target, "I", _tag(b"Humn"))
            mem.store(target + 0x20, "16f", *_mat4(*tpos))
            mem.store(target + 0x68, "ff", *bt)

        vm.mem_write(boss - RAM, bytes(BOSS_SIZE))
        mem.store(boss + 0x20, "16f", *(boss_mat or _mat4()))
        mem.store(boss + 0x70, "I", area)
        mem.store(boss + 0x78, "I", name)
        mem.store(boss + 0x550, "i", gun)
        mem.store(boss + 0x588, "i", stage)
        mem.store(boss + 0x5C8, "I", tptr)
        mem.store(boss + 0x5E4, "f", facing)
        mem.store(boss + 0x6F0, "f", min_facing)

        writable = ((COLLISION_STATE, 0x60),) if wall else ()
        got = invoke(SIGHT_TEST, boss, other, writable=writable)
        if got != want_ret or kinds != list(want_kinds):
            raise ValueError(f"{label}: got (ret={got}, kinds={kinds}), want ({want_ret}, {list(want_kinds)})")

    ATST, LOAD, SLAV = _tag(b"ATST"), _tag(b"load"), _tag(b"slav")
    BOBA, IG88, GLAD = _tag(b"boba"), _tag(b"IG88"), _tag(b"glad")
    BOXX, CRTE = _tag(b"Boxx"), _tag(b"Crte")

    # 1. Null target and facing gates (flatFacing < 0, == 0, < minFacing, == minFacing).
    check_case("null target", ATST, target_mode="null", want_ret=0)
    check_case("ATST behind (<0)", ATST, facing=-0.01, min_facing=-0.5, want_ret=0)
    check_case("ATST flatFacing==0", ATST, facing=0.0, min_facing=-0.1, want_ret=1)
    check_case("ATST < minFacing", ATST, facing=0.499, min_facing=0.5, want_ret=0)
    check_case("ATST == minFacing", ATST, facing=0.5, min_facing=0.5, want_ret=1)

    # 2. glad stage cases: behind allowed; stage 0 gates on minFacing, stages 1/2 ignore it;
    #    stage 1 (z=15) hits wall z<=12 at y=20 while stage 0/2 (z=20) clear it (mid z=12.5).
    check_case("glad s0 behind >= minFacing clears wall", GLAD, wall=True, stage=0,
               bt=(2.0, 3.0), facing=-0.5, min_facing=-0.6, want_ret=1)
    check_case("glad s0 behind < minFacing", GLAD, wall=True, stage=0,
               bt=(2.0, 3.0), facing=-0.5, min_facing=0.2, want_ret=0)
    check_case("glad s1 behind ignores minFacing (open)", GLAD, stage=1,
               bt=(2.0, 3.0), facing=-0.9, min_facing=0.9, want_ret=1)
    check_case("glad s1 z=15 hits wall", GLAD, wall=True, stage=1,
               bt=(2.0, 3.0), facing=-0.9, min_facing=0.9, want_ret=0)
    check_case("glad s2 z=20 clears wall", GLAD, wall=True, stage=2,
               bt=(2.0, 3.0), facing=-0.9, min_facing=0.9, want_ret=1)
    check_case("glad s2 blocked by wall", GLAD, wall=True, stage=2,
               bt=(1.0, 1.0), facing=-0.9, min_facing=0.9, want_ret=0)

    # 3. Origin/height distinctions verified purely from wall/Boxx outcomes:
    #    load (z=6) clears wall at mid z=13 while slav (z=0) hits on both rays (mid z=10,11).
    check_case("load z=6 clears wall", LOAD, wall=True, bt=(20.0, 22.0), want_ret=1)
    check_case("slav z=0 blocked on both rays", SLAV, wall=True, bt=(20.0, 22.0), want_ret=0)
    #    boba (z=6) aims at midpoint (bottom+top)/2: bt=(0,24) -> mid 12 -> wall hit z=9.
    check_case("boba midpoint hits wall", BOBA, wall=True, bt=(0.0, 24.0), want_ret=0)
    check_case("boba midpoint clears wall", BOBA, wall=True, bt=(16.0, 24.0), want_ret=1)
    #    IG88 gun 0 (D_800DF698, x=+1.25) hits Boxx at x=+1.5; gun 1 (D_800DF6A4, x=-2.37) clears it.
    ig_box = ((BOXX, (1.5, 20.0, 6.0), 1.0),)
    check_case("IG88 gun 0 hits +X Boxx", IG88, gun=0, boxes_spec=ig_box,
               tpos=(1.5, 40.0, 0.0), bt=(2.0, 6.0), other=0, want_ret=0, want_kinds=(BOXX,))
    check_case("IG88 gun 1 clears +X Boxx", IG88, gun=1, boxes_spec=ig_box,
               tpos=(1.5, 40.0, 0.0), bt=(2.0, 6.0), other=0, want_ret=1)
    #    Rotated boss transform moves IG88 gun 0 (+1.25, +2.5) by +90 deg Z to (-2.5, +1.25).
    check_case("IG88 rotated matrix hits rotated Boxx", IG88, gun=0, boss_mat=_mat4(yaw_deg=90.0),
               boxes_spec=((BOXX, (-1.25, 20.0, 6.0), 1.0),),
               tpos=(0.0, 40.0, 0.0), bt=(2.0, 6.0), other=BOXX, want_ret=1, want_kinds=(BOXX,))

    # 4. Paired high/low static wall outcomes (ATST z=15, wall y=20 z in [0,12]).
    check_case("ATST wall low only -> shoot", ATST, wall=True, bt=(2.0, 18.0), want_ret=1)
    check_case("ATST wall high only -> shoot", ATST, wall=True, bt=(-20.0, 2.0), want_ret=1)
    check_case("ATST wall both -> blocked", ATST, wall=True, bt=(1.0, 5.0), want_ret=0)

    # 5. Paired sight reads/writes to shared &actor + non-target kind + shared target (actor == target).
    low_box = (BOXX, (0.0, 20.0, 7.5), 3.0)
    high_box = (BOXX, (0.0, 20.0, 20.0), 3.0)
    high_crte = (CRTE, (0.0, 20.0, 20.0), 3.0)
    #    Low hits Boxx, non-degenerate high misses -> func_80065738 clears *actor=0 -> shoots.
    check_case("ATST low Boxx + high miss clears actor", ATST, boxes_spec=(low_box,),
               bt=(0.0, 25.0), other=0, want_ret=1)
    #    Low misses, high hits Boxx -> lowDistance < 0 skips actor check -> shoots.
    check_case("ATST low miss + high Boxx skips actor check", ATST, boxes_spec=(high_box,),
               bt=(0.0, 25.0), other=0, want_ret=1)
    #    Low hits wall (low>=0), high hits Boxx (*actor=Boxx) -> shared actor check triggers!
    check_case("ATST low wall + high Boxx matches other (below minFacing)", ATST, wall=True,
               boxes_spec=(high_box,), bt=(0.0, 25.0), facing=0.1, min_facing=0.9,
               other=BOXX, want_ret=1, want_kinds=(BOXX,))
    check_case("ATST low wall + high Boxx non-target kind", ATST, wall=True,
               boxes_spec=(high_box,), bt=(0.0, 25.0), other=CRTE, want_ret=0, want_kinds=(BOXX,))
    #    Low hits Boxx, high hits Crte -> high overwrites shared *actor from Boxx to Crte.
    check_case("ATST high Crte overwrites low Boxx (match Crte)", ATST, boxes_spec=(low_box, high_crte),
               bt=(0.0, 25.0), other=CRTE, want_ret=1, want_kinds=(CRTE,))
    check_case("ATST high Crte overwrites low Boxx (reject Boxx)", ATST, boxes_spec=(low_box, high_crte),
               bt=(0.0, 25.0), other=BOXX, want_ret=0, want_kinds=(CRTE,))
    #    Shared target (actor == boss->aim.target): low hits wall at y=20, high hits target Boxx at y=40;
    #    skips other-kind shortcut & func_800B9A64, falls through to (low>=0 && high>=0) -> returns 0.
    check_case("ATST shared target Boxx skips shortcut", ATST, wall=True, target_mode="box0",
               boxes_spec=((BOXX, (0.0, 40.0, 20.0), 3.0),), bt=(-18.0, 0.0), other=BOXX, want_ret=0)
    check_case("boba shared target Boxx skips shortcut", BOBA, target_mode="box0",
               boxes_spec=((BOXX, (0.0, 20.0, 6.0), 4.0),), bt=(-2.0, 2.0), other=BOXX, want_ret=0)
    check_case("boba Boxx matches other below minFacing", BOBA,
               boxes_spec=((BOXX, (0.0, 20.0, 6.0), 4.0),), bt=(2.0, 10.0),
               facing=0.1, min_facing=0.9, other=BOXX, want_ret=1, want_kinds=(BOXX,))
    check_case("boba Boxx non-target kind", BOBA,
               boxes_spec=((BOXX, (0.0, 20.0, 6.0), 4.0),), bt=(2.0, 10.0),
               other=CRTE, want_ret=0, want_kinds=(BOXX,))

    # 6. Stale actor on zero-length / <= 0.001f second trace (high returns -1 before clearing *actor).
    stale_box = ((BOXX, (0.0, 0.0, 7.5), 3.0),)
    check_case("ATST stale actor len=0, other=0 blocks", ATST, boxes_spec=stale_box,
               tpos=(0.0, 0.0, 0.0), bt=(0.0, 15.0), other=0, want_ret=0, want_kinds=(BOXX,))
    check_case("ATST stale actor len=0, other=Boxx allows below minFacing", ATST, boxes_spec=stale_box,
               tpos=(0.0, 0.0, 0.0), bt=(0.0, 15.0), facing=0.1, min_facing=0.9,
               other=BOXX, want_ret=1, want_kinds=(BOXX,))
    slav_box = ((BOXX, (0.0, 0.0, -7.5), 3.0),)
    check_case("slav stale actor exact len==0.001f blocks", SLAV, boxes_spec=slav_box,
               tpos=(0.0, 0.0, 0.0), bt=(-15.0, 0.001), other=0, want_ret=0, want_kinds=(BOXX,))
    check_case("slav non-degenerate len==0.0011f clears actor", SLAV, boxes_spec=slav_box,
               tpos=(0.0, 0.0, 0.0), bt=(-15.0, 0.0011), other=0, want_ret=1)

    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"sightboard missed routines: {sorted(hex(a) for a in ROUTINES - executed)}")
    print(f"MIPS sightboard passed ({len(ROUTINES)} compiled routines, paired rays, shared/stale actor, stages and guards)")
