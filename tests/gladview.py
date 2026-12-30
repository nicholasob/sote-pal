"""Exercise glad stage 1 lost sight, caller outcomes, goal distance and nearby states."""
import math
import struct

import unicorn as uc
from linked import CallBuffers, guarded_calls
from resources import RAM

DECIDE, MOVE_GLAD, FRAME_STEP = 0x8004A1B0, 0x8004F858, 0x80051A44
SIGHT_TEST, NEXT_WAYPOINT = 0x8003E168, 0x80040018
ENTER_STATE = 0x80040478        # Observe the request, without entering the new state.

ROUTINES = {
    DECIDE, MOVE_GLAD, FRAME_STEP, SIGHT_TEST, NEXT_WAYPOINT, 0x8003FEDC, 0x8003DB00,
    0x800049E0, 0x80004B40, 0x800052B4, 0x8000547C, 0x80005724, 0x80005BA4,
    0x800185CC, 0x80018904, 0x80018D24, 0x800072C0, 0x800B9750,
    0x80019038, 0x80065624, 0x800656B8, 0x80065738, 0x80065CF4, 0x80065DF0,
    0x80035910, 0x80055048, 0x800A3BA8,
    0x80001E40, 0x800026E4, 0x80002830, 0x80002DF8,
    0x800038D0, 0x800039A8, 0x80004340, 0x800044F4, 0x80004598, 0x800111BC,
    0x800114F8, 0x80011530, 0x80011538, 0x80011548, 0x80011574, 0x800115A8, 0x800115B0,
    0x8000EF4C, 0x8000EF6C, 0x8000F040, 0x8000F074, 0x8000F0A4,
    0x8000F1E0, 0x8000F240, 0x8000F2C8, 0x8000F2F4,
    0x8000F35C, 0x8000F380, 0x80010398, 0x800105F8, 0x800108D8, 0x80010B54,
    0x8000EA00, 0x8000EA60, 0x8000EC58, 0x8000EC80, 0x800BE510, 0x800C00A0, 0x800C0210,
}

# Verified linked .data and shared runtime globals
RAY_BACKFACE, TASK_TABLE, SOUND_VOLUME = 0x800D1180, 0x800D1190, 0x800D5B40
DESCENT, GLAD_COOLDOWN, GLAD_ACTIONS = 0x800DE728, 0x800DE72C, 0x800DE730
ROOM_CENTER, GLAD_TIMER, SMOKE_TIME = 0x800DE850, 0x800DF6E8, 0x800DF81C
FRAME_DATA, RNG_READY, COLLISION_STATE = 0x800E7F90, 0x800E7F9C, 0x800EFD00
VERTEX_ARRAY, CENTER_METRICS, GOAL_DIR = 0x8013E500, 0x8018EB0C, 0x8018EB28
WAYPOINT_MOVED, WAYPOINT_STEPS, WAYPOINT_NEAR = 0x8018EB48, 0x8018EB70, 0x8018F278
BEAM_START_Z, FRAME_DT, FRAME_TIME, RNG_SEED = 0x8018F310, 0x80190068, 0x80190078, 0x80190084

BOSS_SIZE, TARGET_SIZE, HOME_SIZE, PART_SIZE = 0x7C8, 0x74, 0xA0, 0x80
AREA_SIZE, NODE_SIZE, MESH_SIZE, WAYPOINT_SIZE, CLIP_SIZE = 0x2BC, 0x14, 0x24, 0x6C, 0x1C
NODE_MESHES, ITEM_NEIGHBORS, ITEM_NODE_9, NO_LINK, HOME_STOPPED = 0x3064, 7, 9, 9999, 0x1000
GLAD_TAG, HUMN_TAG = int.from_bytes(b"glad", "big"), int.from_bytes(b"Humn", "big")


def _mat4(tx=0.0, ty=0.0, tz=0.0, yaw_deg=0.0):
    s, c = math.sin(math.radians(yaw_deg)), math.cos(math.radians(yaw_deg))
    return (c, s, 0.0, 0.0, -s, c, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, tx, ty, tz, 1.0)


def _near(got, want, tol=1e-3):
    return all(abs(a - b) <= tol for a, b in zip(got, want))


def exercise(results, sections):
    tables = ((TASK_TABLE, 24), (GLAD_ACTIONS, 288), (ROOM_CENTER, 12),
              (SMOKE_TIME, 4), (FRAME_DATA, 13))
    requests = []

    def observe(boss, state, *_):
        requests.append((boss, state))

    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "gladview", 150000, tables,
                                               void_calls={ENTER_STATE: observe})

    def invoke(pc, *args, writable=()):
        requests.clear()
        call(pc, *args, writable=writable)

    mem = CallBuffers(vm)

    if mem.load(ROOM_CENTER, "3f") != (31.0, -34.0, 123.0):
        raise ValueError("unexpected D_800DE850 room center")
    mem.store(SOUND_VOLUME, "f", 0.0)
    mem.store(RNG_READY, "B", 1)
    mem.store(FRAME_DT, "d", 0.05)
    mem.store(FRAME_TIME, "d", 0.0)

    # Static wall at y = -14, x in [-20, 80], z in [120, 136], facing -Y.
    verts = mem.alloc(6 * 12)
    mem.store(verts, "18f",
              -20.0, -14.0, 120.0, 80.0, -14.0, 120.0, 80.0, -14.0, 136.0,
              -20.0, -14.0, 120.0, 80.0, -14.0, 136.0, -20.0, -14.0, 136.0)
    mem.store(VERTEX_ARRAY, "I", verts)
    mesh, mesh_list, wall_node = mem.alloc(MESH_SIZE), mem.alloc(4), mem.alloc(NODE_SIZE)
    mem.store(mesh, "6fhhII", -20.0, -14.0, 120.0, 80.0, -14.0, 136.0, 2, 3, 0, 0)
    mem.store(mesh_list, "I", mesh)
    mem.store(wall_node, "HHIIiI", NODE_MESHES, 0, 0, 0, 1, mesh_list)

    def make_area(aid, node=0):
        area, nbr = mem.alloc(AREA_SIZE), mem.alloc(8)
        mem.store(nbr, "II", area, 0)
        mem.store(area, "I3fIhh", aid, 0.0, 0.0, 0.0, 0, 0, 0)
        if node:
            mem.store(area + 0x18, "3B", ITEM_NEIGHBORS, ITEM_NODE_9, 0)
            mem.store(area + 0x38, "3I", nbr, node, 0)
        else:
            mem.store(area + 0x18, "2B", ITEM_NEIGHBORS, 0)
            mem.store(area + 0x38, "2I", nbr, 0)
        return area

    wall_area, open_area = make_area(1, wall_node), make_area(2)
    waypoints = mem.alloc(3 * WAYPOINT_SIZE)
    for idx, (pos, links) in enumerate((
        ((31.0, -34.0, 123.0), (1,)), ((51.0, -34.0, 123.0), (0, 2)), ((51.0, 6.0, 123.0), (1,))
    )):
        base = waypoints + idx * WAYPOINT_SIZE
        mem.store(base, "8i", *links, *([NO_LINK] * (8 - len(links))))
        mem.store(base + 0x60, "3f", *pos)

    boss, target, home = mem.alloc(BOSS_SIZE), mem.alloc(TARGET_SIZE), mem.alloc(HOME_SIZE)
    body, clip, clip_info = mem.alloc(PART_SIZE), mem.alloc(CLIP_SIZE), mem.alloc(CLIP_SIZE)

    goal_reads, watch = [], [False]
    vm.hook_add(uc.UC_HOOK_MEM_READ,
                lambda c, ac, addr, sz, val, d: goal_reads.append(RAM + addr - boss) if watch[0] else None,
                begin=(boss + 0x6DC) - RAM, end=(boss + 0x6E7) - RAM)

    def setup(*, state=0, stage=1, bpos=(31.0, -34.0, 123.0), yaw=0.0, tpos=(31.0, 6.0, 123.0),
              bt=(-2.0, 2.0), target_ptr=True, wall=False, goal=(31.0, -24.0, 123.0), goal_dist=10.0,
              timer=5, action_idx=1, clip_ends=True, unk_a8=0.0, home_active=True, home_flags=0,
              next_wp=0, seed=1, jump_speed=0.0):
        area = wall_area if wall else open_area
        vm.mem_write(target - RAM, bytes(TARGET_SIZE))
        mem.store(target, "I", HUMN_TAG)
        mem.store(target + 0x20, "16f", *_mat4(*tpos))
        mem.store(target + 0x68, "2fI", bt[0], bt[1], area)
        vm.mem_write(home - RAM, bytes(HOME_SIZE))
        mem.store(home + 0x06, "h", home_flags)
        mem.store(home + 0x68, "h", 2 if home_active else 0)
        mem.store(home + 0x84, "i", 1 if home_active else 0)
        vm.mem_write(body - RAM, bytes(PART_SIZE))
        mem.store(clip_info + 0x10, "f", 1.0)
        mem.store(clip, "Iff", clip_info, 1.0 if clip_ends else 0.0, 10.0)
        vm.mem_write(boss - RAM, bytes(BOSS_SIZE))
        mem.store(boss + 0x08, "3f3f", *bpos, yaw, 0.0, 0.0)
        mem.store(boss + 0x20, "16f", *_mat4(*bpos, yaw))
        mem.store(boss + 0x70, "IIi", area, home, GLAD_TAG)
        mem.store(boss + 0x94, "I", clip)
        mem.store(boss + 0xA8, "f", unk_a8)
        mem.store(boss + 0xC4, "3f", -math.sin(math.radians(yaw)), math.cos(math.radians(yaw)), 0.0)
        mem.store(boss + 0x534, "I", body)
        mem.store(boss + 0x584, "iii", state, stage, timer)
        mem.store(boss + 0x5C0, "ff", jump_speed, 100.0)
        mem.store(boss + 0x5C8, "I", target if target_ptr else 0)
        mem.store(boss + 0x6A8, "4H", 0, 1, 2, 3)
        mem.store(boss + 0x6C4, "3f", *goal)
        mem.store(boss + 0x6DC, "f", goal_dist)
        mem.store(boss + 0x6E8, "fi", 0.0, action_idx)
        mem.store(boss + 0x6F0, "ff", 0.5, 0.0)
        mem.store(boss + 0x7B4, "iIiii", 3, waypoints, next_wp, 0, 0)
        mem.store(RNG_SEED, "I", seed)
        mem.store(SMOKE_TIME, "f", 1.0)
        mem.store(DESCENT, "f", 0.0)
        mem.store(GLAD_COOLDOWN, "f", 0.0)
        mem.store(GLAD_TIMER, "f", 0.0)

    def want_states(label, expected):
        if any(ptr != boss for ptr, _ in requests) or [st for _, st in requests] != list(expected):
            raise ValueError(f"{label}: state requests {requests}, expected {list(expected)}")

    # Tight write slices: tasks->goal (+0x6C4..+0x6CF) and goalDistance (+0x6DC..+0x6DF) stay guarded.
    ray_writes = ((boss + 0x6D0, 12), (boss + 0x6E0, 8))
    frame_base = ((boss + 0x5C0, 4), (boss + 0x5C8, 48), (boss + 0x6A8, 28),
                  *ray_writes, (body + 0x7C, 4), (CENTER_METRICS, 12))
    wall_scratch = ((COLLISION_STATE, 0x60),)

    # 1. Stage 1 caller outcomes via func_80051A44 -> func_8004A1B0 -> func_8003E168 -> func_80065DF0.
    for label, kw in (("inactive home", dict(home_active=False)), ("stopped home", dict(home_flags=HOME_STOPPED))):
        setup(**kw)
        invoke(FRAME_STEP, boss)
        want_states(label, ())

    # Visible at exact 3D distance 40.0 (dy=32, dz=24) facing away (yaw=180): state 5, Z flattened.
    setup(stage=1, yaw=180.0, tpos=(31.0, -2.0, 147.0))
    invoke(FRAME_STEP, boss, writable=frame_base + ((boss + 0x6C4, 12),))
    want_states("stage1 visible d==40 facing away", (5,))
    if not _near(mem.load(boss + 0x6C4, "3f"), (31.0, -2.0, 123.0)) or not _near(mem.load(boss + 0x6E0, "2f"), (32.0, 32.0)):
        raise ValueError("stage1 visible did not flatten goal Z to boss Z")

    # 3D aim.distance ~41.18 > 40 while flat unkEC == 36 <= 40 -> state 0; exact 40.5 -> state 0.
    for label, tpos, want_d in (
        ("stage1 visible 3D>40 flat<=40", (31.0, 2.0, 143.0), 36.0),
        ("stage1 visible d==40.5", (31.0, 6.5, 123.0), 40.5),
    ):
        setup(stage=1, tpos=tpos)
        invoke(FRAME_STEP, boss, writable=frame_base + ((boss + 0x6C4, 12),))
        want_states(label, (0,))
        if not _near(mem.load(boss + 0x6E0, "2f"), (want_d, want_d)):
            raise ValueError(f"{label}: goal distances mismatch")

    # Stage 1 lost sight (real wall occlusion & null target) across unkEC <, ==, > goalDistance:
    # NO state change, retained goal write-guarded, and ZERO reads of goalDistance/unkEC in func_8004A1B0.
    for label, wall, tptr, gdist in (
        ("stage1 lost sight wall unkEC<goalDist", True, True, 15.0),
        ("stage1 lost sight wall unkEC==goalDist", True, True, 10.0),
        ("stage1 lost sight wall unkEC>goalDist", True, True, 5.0),
        ("stage1 lost sight null target", False, False, 15.0),
    ):
        setup(stage=1, wall=wall, target_ptr=tptr, goal_dist=gdist)
        invoke(FRAME_STEP, boss, writable=frame_base + (wall_scratch if wall else ()))
        want_states(label, ())
        if mem.load(boss + 0x6C4, "3f") != (31.0, -24.0, 123.0) or not _near(mem.load(boss + 0x6E0, "2f"), (10.0, 10.0)):
            raise ValueError(f"{label}: retained goal mismatch")
        if mem.load(boss + 0x5C0, "f") != (9.0,) or mem.load(body + 0x7C, "f") != (20.0,):
            raise ValueError(f"{label}: jumpSpeed or body offset mismatch")
        goal_reads.clear()
        watch[0] = True
        invoke(DECIDE, boss, writable=((boss + 0x5C0, 4), *ray_writes, (body + 0x7C, 4), (CENTER_METRICS, 12))
               + (wall_scratch if wall else ()))
        watch[0] = False
        want_states(label + " direct", ())
        if goal_reads:
            raise ValueError(f"{label}: unexpected reads of goalDistance/unkEC: {goal_reads}")

    # Stage 1 eye height (z=15, mid 135.5 <= 136 -> wall hit) vs stage 2 (z=20, mid 138 > 136 -> clears).
    for label, stage, want in (("stage1 eye z=15 hits wall", 1, ()), ("stage2 eye z=20 clears wall", 2, (5,))):
        setup(stage=stage, wall=True, bt=(2.0, 8.0))
        invoke(FRAME_STEP, boss, writable=frame_base + wall_scratch)
        want_states(label, want)

    # 2. Compare related goal-distance checks (func_8004F858 stage 1 & 2, func_8004A1B0 stage 2).
    move_writes = ((boss + 0x08, 24), (boss + 0x20, 64), (boss + 0xC4, 12), *ray_writes,
                   (SMOKE_TIME, 4), (DESCENT, 4), (GLAD_COOLDOWN, 4), (GOAL_DIR, 12), (BEAM_START_Z, 4))
    for label, gdist, should_move in (
        ("mover s1 unkEC>goalDist moves", 5.0, True),
        ("mover s1 unkEC==goalDist stops", 10.0, False),
        ("mover s1 unkEC<goalDist stops", 15.0, False),
    ):
        setup(stage=1, goal_dist=gdist, jump_speed=9.0)
        invoke(0x80004B40, boss + 0x6C4, boss + 0x50, writable=ray_writes)
        goal_reads.clear()
        watch[0] = True
        invoke(MOVE_GLAD, boss, writable=move_writes)
        watch[0] = False
        want_states(label, ())
        if not ({0x6DC, 0x6E4} <= set(goal_reads)):
            raise ValueError(f"{label}: expected reads of goalDistance and unkEC, got {goal_reads}")
        new_y, = mem.load(boss + 0x54, "f")
        if not math.isclose(new_y, -34.0 + (0.45 if should_move else 0.0), abs_tol=1e-3):
            raise ValueError(f"{label}: y={new_y}, want {-34.0 + (0.45 if should_move else 0.0)}")

    s2_writes = (*frame_base, *wall_scratch, (boss + 0x58C, 4), (boss + 0x6C4, 12),
                 (boss + 0x08, 24), (boss + 0x7BC, 12), (RAY_BACKFACE, 4),
                 (GOAL_DIR, 12), (WAYPOINT_MOVED, 4), (WAYPOINT_STEPS, 1800), (WAYPOINT_NEAR, 64), (RNG_SEED, 4))
    for label, gdist, yaw, next_wp, seed, want_req, want_goal in (
        ("stage2 unkEC>goalDist skips wp", 5.0, 0.0, 0, 1, (), (31.0, -24.0, 123.0)),
        ("stage2 unkEC==goalDist turn->7", 10.0, 0.0, 0, 1, (7,), (51.0, -34.0, 123.0)),
        ("stage2 unkEC==goalDist turn->0", 10.0, 0.0, 0, 2, (0,), (51.0, -34.0, 123.0)),
        ("stage2 unkEC==goalDist aligned", 10.0, -90.0, 0, 1, (), (51.0, -34.0, 123.0)),
        ("stage2 unkEC==goalDist same wp->5", 10.0, 0.0, 1, 1, (5,), (31.0, -24.0, 123.0)),
    ):
        setup(stage=2, wall=True, yaw=yaw, tpos=(51.0, 16.0, 123.0), goal_dist=gdist, next_wp=next_wp, seed=seed)
        goal_reads.clear()
        watch[0] = True
        invoke(FRAME_STEP, boss, writable=s2_writes)
        watch[0] = False
        want_states(label, want_req)
        if not ({0x6DC, 0x6E4} <= set(goal_reads)) or not _near(mem.load(boss + 0x6C4, "3f"), want_goal):
            raise ValueError(f"{label}: goal/read mismatch")

    for label, gdist, want_req, moved in (
        ("mover s2 unkEC<goalDist turn->7", 15.0, (7,), False),
        ("mover s2 unkEC==goalDist moves", 10.0, (), True),
    ):
        setup(stage=2, goal=(41.0, -34.0, 123.0), goal_dist=gdist, jump_speed=18.0)
        invoke(0x80004B40, boss + 0x6C4, boss + 0x50, writable=ray_writes)
        invoke(MOVE_GLAD, boss, writable=move_writes)
        want_states(label, want_req)
        new_x, = mem.load(boss + 0x50, "f")
        if not math.isclose(new_x, 31.0 + (0.9 if moved else 0.0), abs_tol=1e-3):
            raise ValueError(f"{label}: x={new_x}")

    # 3. Nearby states in func_8004A1B0: state 1, stage 0 (range/facing/MAY_STOP/tail), states 5, 7, 8.
    setup(state=1, stage=1)
    invoke(DECIDE, boss, writable=(*ray_writes, (CENTER_METRICS, 12)))
    want_states("state1 asleep", ())
    if mem.load(body + 0x7C, "f") != (0.0,):
        raise ValueError("state1 should return before setting body offset")

    s0_writes = (*frame_base, (boss + 0x58C, 4), (boss + 0x80, 4), (boss + 0x6E8, 8))
    for label, tpos, yaw, timer, unk_a8, bpos, want_req, want_act in (
        ("stage0 visible d==20->5", (31.0, -14.0, 123.0), 0.0, 1, 0.0, (31.0, -34.0, 123.0), (5,), 1),
        ("stage0 visible d==20.5->0", (31.0, -13.5, 123.0), 0.0, 1, 0.0, (31.0, -34.0, 123.0), (0,), 1),
        ("stage0 facing away no call", (31.0, -19.0, 123.0), 180.0, 1, 0.0, (31.0, -34.0, 123.0), (), 1),
        ("stage0 MAY_STOP->8", (31.0, -4.0, 123.0), 0.0, 5, 22.0, (31.0, -34.0, 123.0), (8,), 1),
        ("stage0 mid-step no 8", (31.0, -4.0, 123.0), 0.0, 5, 10.0, (31.0, -34.0, 123.0), (), 1),
        ("stage0 tail guard->7+PLAY(3)", (31.0, -100.0, 123.0), 180.0, 5, 10.0, (31.0, -90.0, 123.0), (7,), 3),
    ):
        setup(stage=0, bpos=bpos, yaw=yaw, tpos=tpos, timer=timer, unk_a8=unk_a8, goal=(31.0, -34.0, 123.0))
        invoke(FRAME_STEP, boss, writable=s0_writes)
        want_states(label, want_req)
        if mem.load(boss + 0x6EC, "i") != (want_act,):
            raise ValueError(f"{label}: action.index mismatch")

    setup(stage=1, bpos=(31.0, -90.0, 123.0), yaw=180.0, target_ptr=False, goal=(31.0, -34.0, 123.0))
    invoke(FRAME_STEP, boss, writable=frame_base)
    want_states("stage1 no tail guard", ())

    s5_writes = (*s0_writes, *wall_scratch)
    for label, stage, wall, clip_ends, timer, tpos, want_req, want_act in (
        ("state5 clip not ended", 1, False, False, 1, (31.0, 6.0, 123.0), (), 1),
        ("state5 timer->5", 1, False, True, 1, (31.0, 6.0, 123.0), (5,), 1),
        ("state5 wall lost->0+PLAY(3)", 1, True, True, 5, (31.0, 6.0, 123.0), (0,), 3),
        ("state5 s1 d==90 stays", 1, False, True, 5, (31.0, 56.0, 123.0), (), 1),
        ("state5 s1 d==91->0", 1, False, True, 5, (31.0, 57.0, 123.0), (0,), 1),
        ("state5 s2 d==91 stays", 2, False, True, 5, (31.0, 57.0, 123.0), (), 1),
    ):
        setup(state=5, stage=stage, wall=wall, clip_ends=clip_ends, timer=timer, tpos=tpos)
        invoke(FRAME_STEP, boss, writable=s5_writes)
        want_states(label, want_req)
        if mem.load(boss + 0x6EC, "i") != (want_act,):
            raise ValueError(f"{label}: action.index mismatch")

    s7_writes = (*frame_base, *wall_scratch, (boss + 0x6C4, 12), (boss + 0x08, 24), (boss + 0x20, 64), (GOAL_DIR, 12))
    setup(state=7, stage=1, tpos=(31.0, 6.0, 140.0))
    invoke(FRAME_STEP, boss, writable=s7_writes)
    want_states("state7 s1 visible->5", (5,))
    if not _near(mem.load(boss + 0x6C4, "3f"), (31.0, 6.0, 140.0)):
        raise ValueError("state7 s1 visible should preserve full 3D target Z in goal")

    setup(state=7, stage=1, wall=True, yaw=10.0)
    invoke(FRAME_STEP, boss, writable=s7_writes)
    want_states("state7 s1 lost |turn|<18->0", (0,))
    setup(state=7, stage=1, wall=True, yaw=0.0, goal=(41.0, -34.0, 123.0))
    invoke(FRAME_STEP, boss, writable=s7_writes)
    want_states("state7 s1 lost |turn|==90 turns", ())
    if not math.isclose(mem.load(boss + 0x14, "f")[0], -18.0, abs_tol=1e-2):
        raise ValueError(f"state7 s1 turn yaw={mem.load(boss + 0x14, 'f')[0]}, want -18")

    for label, timer, y, want_req in (("state8 d==90 stays", 5, 56.0, ()), ("state8 d==91 timer==1->0,8", 1, 57.0, (0, 8))):
        setup(state=8, stage=1, timer=timer, tpos=(31.0, y, 123.0))
        invoke(FRAME_STEP, boss, writable=(*frame_base, (boss + 0x58C, 4)))
        want_states(label, want_req)

    mem.check_guards(verify)
    if executed != ROUTINES:
        missing = sorted(hex(a) for a in ROUTINES - executed)
        raise ValueError(f"gladview missed routines: {missing}")
    print(f"MIPS gladview passed ({len(ROUTINES)} compiled routines, state requests recorded, sight and distance gates)")
