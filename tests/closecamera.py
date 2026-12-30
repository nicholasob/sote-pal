"""Exercise close-camera follow edges (func_800620C4) with bounded synthetic scenes."""
import math
import struct

import unicorn as uc

from linked import CallBuffers, guarded_calls
from placecalls import (
    AREA_SIZE, COLLISION_STATE, ITEM_NEIGHBORS, ITEM_NODE_9, MESH_SIZE,
    NODE_MESHES, NODE_SIZE, RAY_BACKFACE, VERTEX_ARRAY,
)
from resources import RAM

TRACE = 0x80065DF0
CLOSE_CAMERA = 0x800620C4       # func_800620C4 (src/level_events.c)

# Verified linked .data and shared runtime state.
CAMERA_USED = 0x800E17CC        # float D_800E17CC (initial 100000.0f, src/level_events.c .data)
USUAL_DIST = 0x800E2370         # float D_800E2370
TURN_KEEP = 0x800E2374          # float D_800E2374
TURN_LIMIT = 0x800E2378         # float D_800E2378
TURN_SLOW = 0x800E237C          # float D_800E237C
LAYOUT_IDX = 0x800D5B48         # short D_800D5B48
CONTROLS_KEYS = 0x800E7C88      # ControlLayout D_800E7C88[8]
HELD_BUTTONS = 0x8011467C       # D_80114668[0].mask
ACTOR_LISTS = 0x80113E00        # ActorList **D_80113E00
BLOCK_COUNT = 0x80113F30        # D_80113F28.count
BOXX_COUNT = 0x80113FF0         # D_80113FE8.count
BOXX_PTR = 0x80114010           # Boxx *D_80114010
TRAIN_COUNT = 0x80114500        # D_801144F8.count

DOLLY_SIZE = 0xD0
HUMAN_SIZE = 0x150
ACTOR_SIZE = 0x70
ACTOR_LIST_SIZE = 0x28
BOXX_SIZE = 0xE0
PROP_SIZE = 0xA4
ITEM_CEILING = 5
LIST_SOLID = 2

# 42 matched compiled routines across 17 units (zero mocks, zero hooks; func_80026940 excluded).
ROUTINES = {
    CLOSE_CAMERA, 0x80019038,
    0x8000EA00, 0x8000EC80, 0x800C00A0, 0x800C0210, 0x800BE510,
    0x8000F0A4, 0x8000F1E0, 0x8000F240, 0x8000F2C8, 0x8000F2F4,
    0x800102E0, 0x80010398, 0x800111BC,
    TRACE, 0x80065CF4, 0x80065738, 0x800656B8, 0x80065624,
    0x80035910, 0x800A3BA8,
    0x80055048, 0x80054AEC, 0x80054978, 0x80054A7C,
    0x80004598, 0x800044F4, 0x80004340, 0x800039A8, 0x800038D0, 0x80002DF8,
    0x80002830, 0x800026E4, 0x80001E40,
    0x800114F8, 0x800115A8, 0x800115B0, 0x80011538, 0x80011530, 0x80011548, 0x80011574,
}


def _bits(val):
    return struct.unpack(">I", struct.pack(">f", val))[0]


def _f32(bits):
    return struct.unpack(">f", struct.pack(">I", bits & 0xFFFFFFFF))[0]


def _mat4_fwd(fwd=(0.0, 1.0, 0.0), pos=(0.0, 0.0, 0.0)):
    fx, fy, fz = fwd
    h = math.hypot(fx, fy)
    rx, ry = (fy / h, -fx / h) if h > 1e-6 else (1.0, 0.0)
    return (rx, ry, 0.0, 0.0, fx, fy, fz, 0.0, -fx * fz, -fy * fz, fx * fx + fy * fy, 0.0, *pos, 1.0)


def exercise(results, sections):
    vm, invoke, verify, executed = guarded_calls(
        results, sections, ROUTINES, "closecamera", 100000, ((CAMERA_USED, 4),)
    )
    mem = CallBuffers(vm)

    def expect(addr, fmt, *vals):
        verify(addr, struct.pack(">" + fmt, *vals))

    expect(CAMERA_USED, "f", 100000.0)
    mem.store(RAY_BACKFACE, "I", 0)
    mem.store(LAYOUT_IDX, "H", 0)
    mem.store(CONTROLS_KEYS + 0x1E, "3H", 0x0100, 0x0200, 0x0400)
    mem.store(BLOCK_COUNT, "I", 0)
    mem.store(TRAIN_COUNT, "I", 0)

    # Solid actors placed on BOTH the backward ray and upward ray to enforce withActors == 0.
    actors = mem.alloc(2 * ACTOR_SIZE)
    for i, pos in enumerate(((0.0, -1.5, 0.7), (0.0, -2.0, 1.2))):
        a = actors + i * ACTOR_SIZE
        mem.store(a, "I", 0x54726F70)
        mem.store(a + 0x20, "16f", *_mat4_fwd(pos=pos))
        mem.store(a + 0x60, "4f", 1.5, 1.5, -1.5, 1.5)
    alist = mem.alloc(ACTOR_LIST_SIZE)
    mem.store(alist, "5I", 0x54726F70, LIST_SOLID, 2, ACTOR_SIZE, actors)
    atab = mem.alloc(8)
    mem.store(atab, "2I", alist, 0)
    mem.store(ACTOR_LISTS, "I", atab)

    # Reusable geometry slots: up to 2 triangles (wall + ceiling), area, Boxx, dolly, human, target mat.
    verts = mem.alloc(6 * 12)
    mesh = mem.alloc(MESH_SIZE)
    mesh_list = mem.alloc(4)
    mem.store(mesh_list, "I", mesh)
    mesh_node = mem.alloc(NODE_SIZE)
    mem.store(mesh_node, "HHIIiI", NODE_MESHES, 0, 0, 0, 1, mesh_list)
    area = mem.alloc(AREA_SIZE)
    nbr = mem.alloc(8)
    mem.store(nbr, "2I", area, 0)
    prop = mem.alloc(PROP_SIZE)
    mem.store(prop + 0x60, "I", area)
    boxx = mem.alloc(BOXX_SIZE)
    dolly = mem.alloc(DOLLY_SIZE)
    human = mem.alloc(HUMAN_SIZE)
    mat = mem.alloc(64)

    # Install before the first call so Unicorn translates the entry with this hook.
    entries = []
    handle = vm.hook_add(uc.UC_HOOK_CODE, lambda *args: entries.append(1), begin=TRACE, end=TRACE)

    def run(label, *, dist=4.0, fwd=(0.0, 1.0, 0.0), wall_y=None, ceil_z=None, box_y=None,
            null_area=False, item_ceil=None, turn_keep=1.0, dolly_pos=(0.0, -5.0, 0.7),
            buttons=0, touch_mesh=False):
        tris = []
        if wall_y is not None:
            tris.append(((-20.0, wall_y, -10.0), (0.0, wall_y, 20.0), (20.0, wall_y, -10.0)))
        if ceil_z is not None:
            tris.append(((-20.0, -2.5, ceil_z), (0.0, -0.5, ceil_z), (20.0, -2.5, ceil_z)))
        if tris:
            flat = [c for t in tris for v in t for c in v]
            mem.store(verts, f"{len(flat)}f", *flat)
            xs, ys, zs = ([v[k] for t in tris for v in t] for k in range(3))
            mem.store(mesh, "6fhhII", min(xs) - 1.0, min(ys) - 1.0, min(zs) - 1.0,
                      max(xs) + 1.0, max(ys) + 1.0, max(zs) + 1.0, len(tris), 3, 0, 0)
        mem.store(VERTEX_ARRAY, "I", verts if tris else 0)
        vm.mem_write(area - RAM, bytes(AREA_SIZE))
        kinds, ptrs = [], []
        if item_ceil is not None:
            kinds.append(ITEM_CEILING)
            ptrs.append(_bits(item_ceil))
        kinds.append(ITEM_NEIGHBORS)
        ptrs.append(nbr)
        if tris:
            kinds.append(ITEM_NODE_9)
            ptrs.append(mesh_node)
        mem.store(area + 0x18, f"{len(kinds) + 1}B", *kinds, 0)
        mem.store(area + 0x38, f"{len(ptrs) + 1}I", *ptrs, 0)

        if box_y is not None:
            mem.store(boxx, "I", 0x426F7878)
            mem.store(boxx + 0x20, "16f", *_mat4_fwd(pos=(0.0, box_y - 2.0, 0.7)))
            mem.store(boxx + 0x70, "I", prop)
            mem.store(boxx + 0x80, "2f", 2.0, 10.0)
            mem.store(boxx + 0x92, "H", 0)
            mem.store(boxx + 0x98, "16f", *_mat4_fwd(pos=(0.0, 2.0 - box_y, -0.7)))
        mem.store(BOXX_COUNT, "I", 1 if box_y is not None else 0)
        mem.store(BOXX_PTR, "I", boxx if box_y is not None else 0)

        vm.mem_write(dolly - RAM, bytes(DOLLY_SIZE))
        vm.mem_write(human - RAM, bytes(HUMAN_SIZE))
        mem.store(dolly + 0x20, "16f", *_mat4_fwd(pos=dolly_pos))
        mem.store(dolly + 0x60, "I", human)
        mem.store(human, "I", 0x48756D6E)
        mem.store(human + 0x70, "II", 0 if null_area else area, 0)
        mem.store(mat, "16f", *_mat4_fwd(fwd=fwd))
        mem.store(USUAL_DIST, "f", dist)
        mem.store(TURN_KEEP, "f", turn_keep)
        mem.store(TURN_LIMIT, "f", 40.0)
        mem.store(TURN_SLOW, "f", 25.0)
        mem.store(HELD_BUTTONS, "I", buttons)
        mem.store(CAMERA_USED, "f", 999.0)

        writable = () if null_area else ((dolly + 0x50, 12), (CAMERA_USED, 4))
        if touch_mesh:
            writable += ((COLLISION_STATE, 0x60),)
        ret = invoke(CLOSE_CAMERA, dolly, mat, writable=writable)
        pos = mem.load(dolly + 0x50, "3f")
        used, = mem.load(CAMERA_USED, "f")
        return ret, pos, used

    # 1. Null area: returns 0 and writes nothing (strictly empty writable set).
    ret, pos, used = run("null_area", null_area=True, item_ceil=2.0, dolly_pos=(1.0, -5.0, 8.0))
    if ret != 0 or pos != (1.0, -5.0, 8.0) or used != 999.0:
        raise ValueError(f"null_area: {(ret, pos, used)}")

    # 2. Outer 9.0f boundary (< 9.0f vs exact 9.0f on open and wall hits) + [6.25, 9.0) band.
    for label, kw, want_ret, want_used in (
        ("outer_9_exact", {"dist": 3.0}, 0, 3.0),
        ("outer_9_below", {"dist": _f32(_bits(3.0) - 1)}, 1, _f32(_bits(3.0) - 1)),
        ("outer_9_wall", {"dist": 4.0, "wall_y": -6.0, "touch_mesh": True}, 0, 3.0),
        ("mid_band_wall", {"dist": 4.0, "wall_y": -5.5, "touch_mesh": True}, 1, 2.75),
    ):
        ret, pos, used = run(label, **kw)
        if ret != want_ret or abs(used - want_used) > 1e-5 or abs(pos[2] - 0.7) > 1e-5:
            raise ValueError(f"{label}: {(ret, pos, used)}")

    # 3. Inner 6.25f boundary (< 6.25f vs exact 6.25f) using upward-tilted fwd=(0, 0.8, 0.6):
    #    place[2] < eye[2] == height at flat_dist==2.5, so <=6.25f would lift Z by +0.9375!
    u625 = 0x402AE14C
    ret, pos_below, _ = run("inner_625_below", dist=_f32(u625 - 1), fwd=(0.0, 0.8, 0.6))
    ret2, pos_exact, _ = run("inner_625_exact", dist=_f32(u625), fwd=(0.0, 0.8, 0.6))
    if ret != 1 or ret2 != 1 or abs(pos_below[2] - 0.7) > 1e-4 or pos_exact[2] > 0.0:
        raise ValueError(f"inner 6.25 boundary: below={pos_below}, exact={pos_exact}")

    # 4. Strict height cutoff (place[2] < height vs >= height) using downward fwd=(0, 0.8, -0.6):
    #    - below_active (diff=+0.025 > 0.001): lifts to height (1.392) or pushes down to 0.874 on ceil 1.874.
    #    - below_short  (diff=+0.0006 <= 0.001): func_80065CF4 short-circuits before +radius, lifting to 1.3746.
    #    - above_clear  (diff=-0.225): skips upward trace and keeps natural Z (1.4374 > height 1.2124).
    for label, dist, ceil_z, want_z in (
        ("height_below_open", 1.90, None, 1.3921),
        ("height_below_ceil", 1.90, 1.874, 0.874),
        ("height_short_guard", 1.9195, 1.874, 1.3746),
        ("height_above_skip", 2.10, 1.874, 1.4374),
    ):
        r, p, _ = run(label, dist=dist, fwd=(0.0, 0.8, -0.6), ceil_z=ceil_z, touch_mesh=(ceil_z is not None))
        if r != 1 or abs(p[2] - want_z) > 1e-3:
            raise ValueError(f"{label}: ret={r}, z={p[2]}, want {want_z}")

    # At equal heights a spurious second trace is too short to change Z.
    # Count entries without intercepting the trace or changing its return.
    try:
        # The central distance puts old and required Z at exactly 1.37415743f.
        # Rounding one float to either side brings the camera below that cutoff.
        for step, calls in ((-1, 2), (0, 1), (1, 2), (2, 1)):
            entries.clear()
            run("equal height", dist=_f32(0x3FF5C296 + step), fwd=(0.0, 0.8, -0.6))
            if len(entries) != calls:
                raise ValueError(f"height cutoff {step:+d} ULP made {len(entries)} traces, expected {calls}")
    finally:
        vm.hook_del(handle)

    # 5. Radius-one adjustment (+1.0 reach and -1.0 offset) & optional upward ray outcomes.
    #    wall_y=-4.0 -> used=2.0, place[2]=0.7, height=0.775, max upward reach = 1.775.
    for label, ceil_z, want_z in (
        ("up_no_ceil", None, 0.775),
        ("up_close_pushdown", 1.3, 0.3),          # found=0.6 < 1.0 pushes below eye height
        ("up_margin_minus", _f32(_bits(1.7) - 1), _f32(_bits(1.7) - 1) - 1.0),
        ("up_margin_exact", 1.7, 0.7),            # found==1.0 -> zero net Z shift
        ("up_radius_reach_hit", 1.765, 0.765),    # above raised[2]=0.775; only hit via +radius=1.0
        ("up_radius_reach_miss", 1.785, 0.775),   # above height+1.0 -> miss, keeps raised[2]
    ):
        ret, pos, used = run(label, wall_y=-4.0, ceil_z=ceil_z, touch_mesh=True)
        if ret != 1 or abs(used - 2.0) > 1e-5 or abs(pos[2] - want_z) > 1e-4:
            raise ValueError(f"{label}: got z={pos[2]}, want {want_z} (used={used})")

    # 6. Zero actor mode: solid ActorList actors ignored (checked on every call above!), while
    #    real Boxx (func_80055048) still collides under withActors==0; plus KEEP_BELOW & turn/button.
    ret, pos_box, used_box = run("boxx_hit", box_y=-4.0)
    if ret != 1 or abs(used_box - 2.0) > 1e-5 or abs(pos_box[2] - 0.775) > 1e-4:
        raise ValueError(f"boxx_hit: {(ret, pos_box, used_box)}")
    _, pos_turn, _ = run("turn_slow_ceil", wall_y=-4.0, item_ceil=3.0, turn_keep=0.5,
                         dolly_pos=(1.5, -5.0, 10.0), touch_mesh=True)
    _, pos_btn, _ = run("sideways_zero_turn", wall_y=-4.0, turn_keep=0.5,
                        dolly_pos=(1.5, -5.0, 10.0), buttons=0x0100, touch_mesh=True)
    if abs(pos_turn[0]) < 0.05 or abs(pos_btn[0]) > 1e-5:
        raise ValueError(f"turn/button mismatch: turn={pos_turn}, btn={pos_btn}")

    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"closecamera missed routines: {sorted(hex(a) for a in ROUTINES - executed)}")
    print(f"MIPS closecamera passed ({len(ROUTINES)} routines, 9/6.25, height cutoff, radius-1, withActors=0)")
