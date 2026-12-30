"""Exercise trooper shooting edges (func_800B20C0) with real raycasts, shot rings, and sound requests."""
import math
import struct

from linked import CallBuffers, guarded_calls
from placecalls import (
    AREA_SIZE, COLLISION_STATE, ITEM_NEIGHBORS, ITEM_NODE_9, MESH_SIZE,
    NODE_MESHES, NODE_SIZE, RAY_BACKFACE, VERTEX_ARRAY,
)
from resources import RAM

TROOP_SHOOT = 0x800B20C0        # func_800B20C0 (src/troop_motion.c)
TROOP_STATE = 0x800B1018        # func_800B1018 (src/troop_motion.c)

# Verified linked .data and shared runtime state.
TROOP_WATCHED = 0x800E7374      # Troop *D_800E7374 (src/troop_motion.c .data)
TROOP_SHOTS = 0x800E7A80        # TroopShot D_800E7A80[7] (140 B, src/troop_motion.c .data)
SHOT_CURSOR = 0x800DE0E0        # short D_800DE0E0[6] (src/racer_math.c .data)
SHOT_FIRST = 0x800DE0EC         # short D_800DE0EC[6]
SHOT_END = 0x800DE0F8           # short D_800DE0F8[6]
FRAME_DATA = 0x800E7F90         # first 13 bytes of src/frame_time.c .data
RNG_READY = 0x800E7F9C          # unsigned char D_800E7F9C
RNG_SEED = 0x80190084           # static int seed in func_800B9750
FRAME_COUNT = 0x80190080        # int D_80190080

JEDI_MODE = 0x800D5B30          # int D_800D5B30
STEREO_MODE = 0x800D5B3C        # int D_800D5B3C (0 = mono)
SFX_VOLUME = 0x800D5B40         # float D_800D5B40
SOUND_MIN = 0x800D12B8          # float D_800D12B8
SOUND_MAX = 0x800D12BC          # float D_800D12BC
CAMERA_INDEX = 0x800D1388       # int D_800D1388 (-1 = NO_CAMERA)
CAMERA_MOVE_MAT = 0x80112D48    # D_80112D20.matrix (+0x28)
REQ_CHANNELS = 0x801125A8       # SoundChannel D_801125A8[8]
DIFFICULTY = 0x80113DFA         # short D_80113100.difficulty
ACTOR_LISTS = 0x80113E00        # ActorList **D_80113E00
BOXX_COUNT = 0x80113FF0         # D_80113FE8.count
BOXX_PTR = 0x80114010           # Boxx *D_80114010
SHOT_ARRAY = 0x80114430         # Shot *D_80114430
LEVEL_ID = 0x8013E4E6           # short D_8013E4E6

TROOP_SIZE = 0x120
CLIP_SIZE = 0x20
ACTOR_SIZE = 0x70
ACTOR_LIST_SIZE = 0x28
BOXX_SIZE = 0xE0
PROP_SIZE = 0xA4
SHOT_SIZE = 0xB8
CHANNEL_SIZE = 0x20

MOTION_PLAY = 1
MOTION_BLEND = 3
TROOP_STATE_TURNS = 2
TROOP_STATE_SHOOTS = 3
TROOP_GOES_LEFT = 0x1000
TROOP_GOES_RIGHT = 0x2000
TROOP_COUNT = 0xF0000
LIST_SOLID = 2
SHOT_IN_USE = 0x10000
SHOT_NEW = 0x20000

# 55 genuine compiled routines across 24 units (zero mocks, zero hooks).
ROUTINES = {
    TROOP_SHOOT, TROOP_STATE,
    # Shot spawning, sound request, camera pose, noise broadcast, actor raycast, RNG
    0x800324B0,
    0x8000743C, 0x800070A8, 0x8000A204,
    0x800267BC, 0x80026940, 0x800046F0,
    0x800B9750,
    # Angles, transforms, matrices, vectors, math
    0x8000EA00, 0x8000EA60, 0x8000EC80,
    0x800108D8, 0x80010AF8, 0x800102E0, 0x80010398,
    0x800111BC, 0x80011290,
    0x8000F0A4, 0x8000F1E0, 0x8000F240, 0x8000F2C8, 0x8000F2F4,
    0x800BE510, 0x800C00A0, 0x800C0210,
    # Area lookup and raycast pipeline (static walls + Boxx + empty Block/Train)
    0x80019038,
    0x80065DF0, 0x80065CF4, 0x80065738, 0x800656B8, 0x80065624,
    0x80035910, 0x800A3BA8,
    0x80055048, 0x80054AEC, 0x80054978, 0x80054A7C,
    0x80004598, 0x800044F4, 0x80004340, 0x800039A8,
    0x800038D0, 0x80002DF8,
    0x80002830, 0x800026E4, 0x80001E40,
    0x800114F8, 0x800115A8, 0x800115B0, 0x80011538, 0x80011530, 0x80011548, 0x80011574,
}

# Verified kind table: (ring_flags, base_strength, time, speed, length)
KIND_SHOT = {
    0: (0, 10.0, 5.0, 200.0, 30.0),
    1: (3, 20.0, 1.2, 2.0, 9.0),
    2: (3, 50.0, 1.2, 2.0, 5.0),
    3: (0, 10.0, 5.0, 200.0, 30.0),
    4: (0, 10.0, 5.0, 200.0, 30.0),
    5: (3, 30.0, 1.0, 1.0, 8.0),
    6: (3, 40.0, 0.5, 2.0, 9.0),
}


def _tag(text):
    return int.from_bytes(text, "big")


def _f32(value):
    return struct.unpack(">f", struct.pack(">f", value))[0]


def _lcg_raw(state):
    state = (state * 1103515245 + 12345) & 0xFFFFFFFF
    mag = state if state < 0x80000000 else (0x100000000 - state)
    return state, mag


def _lcg_unit(state):
    state, mag = _lcg_raw(state)
    return state, _f32(_f32(mag) / 2147483648.0)


def _lcg_signed(state):
    state, mag = _lcg_raw(state)
    return state, _f32(_f32(_f32(mag) / 1073741824.0) - 1.0)


def _mat4(tx=0.0, ty=0.0, tz=0.0):
    return (1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, tx, ty, tz, 1.0)


def _near(a, b, tol=1e-4):
    return abs(a - b) <= tol


def _near3(got, want, tol=1e-4):
    return all(abs(a - b) <= tol for a, b in zip(got, want))


def exercise(results, sections):
    tables = ((TROOP_WATCHED, 4), (TROOP_SHOTS, 140), (SHOT_CURSOR, 36), (FRAME_DATA, 13))
    vm, invoke, verify, executed = guarded_calls(results, sections, ROUTINES, "shotedges", 120000, tables)
    mem = CallBuffers(vm)

    def expect(address, fmt, *values):
        verify(address, struct.pack(">" + fmt, *values))

    expect(TROOP_WATCHED, "I", 0)
    expect(SHOT_CURSOR, "18h", *([-1] * 18))
    expect(RNG_READY, "B", 0)

    # Seed RNG and configure mono camera/audio globals so sound requests execute cleanly.
    mem.store(RNG_READY, "B", 1)
    mem.store(FRAME_COUNT, "i", 7)
    mem.store(CAMERA_INDEX, "i", -1)
    mem.store(CAMERA_MOVE_MAT, "16f", *_mat4())
    mem.store(SOUND_MIN, "f", 1000.0)
    mem.store(SOUND_MAX, "f", 1000.0)
    mem.store(STEREO_MODE, "i", 0)
    mem.store(SFX_VOLUME, "f", 1.0)
    mem.store(RAY_BACKFACE, "I", 0)

    # Shot rings 0 (slots 0..3) and 3 (slots 4..7) surrounded by poisoned guard slots.
    shots_buf = mem.alloc(10 * SHOT_SIZE, fill=0x55)
    shots = shots_buf + SHOT_SIZE
    mem.store(SHOT_ARRAY, "I", shots)
    mem.store(SHOT_CURSOR, "6h", 0, -1, -1, 4, -1, -1)
    mem.store(SHOT_FIRST, "6h", 0, -1, -1, 4, -1, -1)
    mem.store(SHOT_END, "6h", 4, -1, -1, 8, -1, -1)
    ring_pos = {0: 0, 3: 4}

    # Static wall at y=20, x in [-20, 20], z in [0, 12], facing -Y.
    verts = mem.alloc(6 * 12)
    mem.store(
        verts, "18f",
        -20.0, 20.0, 0.0, 20.0, 20.0, 0.0, 20.0, 20.0, 12.0,
        -20.0, 20.0, 0.0, 20.0, 20.0, 12.0, -20.0, 20.0, 12.0,
    )
    mem.store(VERTEX_ARRAY, "I", verts)
    mesh = mem.alloc(MESH_SIZE)
    mem.store(mesh, "6fhhII", -20.0, 20.0, 0.0, 20.0, 20.0, 12.0, 2, 3, 0, 0)
    mesh_list = mem.alloc(4)
    mem.store(mesh_list, "I", mesh)
    wall_node = mem.alloc(NODE_SIZE)
    mem.store(wall_node, "HHIIiI", NODE_MESHES, 0, 0, 0, 1, mesh_list)

    open_area = mem.alloc(AREA_SIZE)
    open_nbr = mem.alloc(8)
    mem.store(open_nbr, "II", open_area, 0)
    mem.store(open_area, "I3fIhh", 1, 0.0, 0.0, 0.0, 0, 0, 0)
    mem.store(open_area + 0x18, "2B", ITEM_NEIGHBORS, 0)
    mem.store(open_area + 0x38, "2I", open_nbr, 0)

    wall_area = mem.alloc(AREA_SIZE)
    wall_nbr = mem.alloc(8)
    mem.store(wall_nbr, "II", wall_area, 0)
    mem.store(wall_area, "I3fIhh", 2, 0.0, 0.0, 0.0, 0, 0, 0)
    mem.store(wall_area + 0x18, "3B", ITEM_NEIGHBORS, ITEM_NODE_9, 0)
    mem.store(wall_area + 0x38, "3I", wall_nbr, wall_node, 0)

    # Neighbor list [open_area, wall_area] triggers func_80065738's stale-*actor edge case:
    # open_area sets *actor = box0 at y=30, then wall_area updates best=20 without clearing *actor.
    stale_area = mem.alloc(AREA_SIZE)
    stale_nbr = mem.alloc(12)
    mem.store(stale_nbr, "III", open_area, wall_area, 0)
    mem.store(stale_area, "I3fIhh", 3, 0.0, 0.0, 0.0, 0, 0, 0)
    mem.store(stale_area + 0x18, "2B", ITEM_NEIGHBORS, 0)
    mem.store(stale_area + 0x38, "2I", stale_nbr, 0)

    open_prop = mem.alloc(PROP_SIZE)
    mem.store(open_prop + 0x60, "I", open_area)
    box0 = mem.alloc(BOXX_SIZE)
    mem.store(box0, "I", _tag(b"Boxx"))
    mem.store(box0 + 0x20, "16f", *_mat4(0.0, 30.0, 3.75))
    mem.store(box0 + 0x70, "I", open_prop)
    mem.store(box0 + 0x80, "ff", 3.0, 3.0)
    mem.store(box0 + 0x98, "16f", *_mat4(0.0, -30.0, -3.75))

    # Solid 'Humn' actors for real func_80026940 cylinder hits, plus handlerless 'Trop' list.
    humns = mem.alloc(2 * ACTOR_SIZE)
    humn_target = humns
    humn_bystander = humns + ACTOR_SIZE
    for addr, aid, pos in ((humn_target, 1, (0.0, 40.0, 0.0)), (humn_bystander, 2, (0.0, 15.0, 0.0))):
        mem.store(addr, "Ihh", _tag(b"Humn"), aid, 0)
        mem.store(addr + 0x20, "16f", *_mat4(*pos))
        mem.store(addr + 0x60, "4f", 2.0, 2.0, 0.0, 8.0)

    humn_list = mem.alloc(ACTOR_LIST_SIZE)
    trop_list = mem.alloc(ACTOR_LIST_SIZE)
    mem.store(humn_list, "IiiiI5I", _tag(b"Humn"), LIST_SOLID, 0, ACTOR_SIZE, humns, 0, 0, 0, 0, 0)
    mem.store(trop_list, "IiiiI5I", _tag(b"Trop"), 0, 0, TROOP_SIZE, 0, 0, 0, 0, 0, 0)
    list_ptrs = mem.alloc(12)
    mem.store(list_ptrs, "III", humn_list, trop_list, 0)
    mem.store(ACTOR_LISTS, "I", list_ptrs)

    troop = mem.alloc(TROOP_SIZE)
    clip = mem.alloc(CLIP_SIZE)
    goal_buf = mem.alloc(12)

    def reset_channels():
        for i in range(8):
            ch = REQ_CHANNELS + i * CHANNEL_SIZE
            vm.mem_write(ch - RAM, bytes(CHANNEL_SIZE))
            mem.store(ch, "i", -1)

    def setup_troop(*, kind=0, options=None, state=TROOP_STATE_SHOOTS, last_time=1.0,
                    clip_time=0.5, motion_state=MOTION_PLAY, area=open_area,
                    target=humn_target, tid=0, watched=False, diff=3, level=1, jedi=0,
                    humn_count=0, has_box=False, seed=17):
        vm.mem_write(troop - RAM, bytes(TROOP_SIZE))
        mem.store(troop, "Ihh", _tag(b"Trop"), tid, 0)
        mem.store(troop + 0x20, "16f", *_mat4())
        mem.store(troop + 0x74, "I", kind if options is None else options)
        mem.store(troop + 0x78, "i", state)
        mem.store(troop + 0x84, "f", last_time)
        mem.store(troop + 0x9C, "I", target)
        mem.store(troop + 0xA4, "I", area)
        mem.store(troop + 0xB8, "i", motion_state)
        mem.store(troop + 0xCC, "I", clip)
        mem.store(clip + 0x04, "f", clip_time)
        mem.store(TROOP_WATCHED, "I", troop if watched else 0)
        mem.store(DIFFICULTY, "h", diff)
        mem.store(LEVEL_ID, "h", level)
        mem.store(JEDI_MODE, "i", jedi)
        mem.store(humn_list + 0x08, "i", humn_count)
        mem.store(BOXX_COUNT, "i", 1 if has_box else 0)
        mem.store(BOXX_PTR, "I", box0 if has_box else 0)
        mem.store(RNG_SEED, "I", seed)
        reset_channels()

    def run_shot(label, kind, goal, *, expect_fire, expect_turn=False, expect_sound=False,
                 expect_wall_write=False, want_pos=None, want_strength=None, want_areas=None,
                 want_options=None, want_last_time=None, seed=17, check_aim=False, spread=1.0):
        mem.store(goal_buf, "3f", *goal)
        writable = [(troop + 0x74, 4), (troop + 0x78, 4), (troop + 0x80, 8), (RNG_SEED, 4)]
        if expect_wall_write:
            writable.append((COLLISION_STATE, 0x60))
        ring = KIND_SHOT[kind][0]
        shot_addr = None
        if expect_fire:
            slot = ring_pos[ring]
            shot_addr = shots + slot * SHOT_SIZE
            ring_pos[ring] = (0 if ring == 0 else 4) + (slot + 1) % 4
            writable.extend(((SHOT_CURSOR + 2 * ring, 2), (shot_addr, SHOT_SIZE)))
        if expect_sound:
            writable.append((REQ_CHANNELS, CHANNEL_SIZE))
        invoke(TROOP_SHOOT, troop, goal_buf, kind, writable=tuple(writable))

        if want_options is not None:
            expect(troop + 0x74, "I", want_options)
        if want_last_time is not None:
            expect(troop + 0x84, "f", want_last_time)

        if expect_fire:
            expect(SHOT_CURSOR + 2 * ring, "h", ring_pos[ring])
            rflags, base_str, stime, sspeed, slen = KIND_SHOT[kind]
            got_pos = mem.load(shot_addr + 0x50, "3f")
            if want_pos is not None and not _near3(got_pos, want_pos):
                raise ValueError(f"{label}: shot pos {got_pos}, want {want_pos}")
            if want_pos is not None and not _near3(mem.load(shot_addr + 0x94, "3f"), want_pos):
                raise ValueError(f"{label}: ray origin mismatch")
            if check_aim and want_pos is not None:
                wx, wy, wz = (goal[i] - want_pos[i] for i in range(3))
                wlen = math.sqrt(wx * wx + wy * wy + wz * wz)
                s = seed
                s, te = _lcg_signed(s)
                s, re = _lcg_signed(s)
                turn = math.degrees(math.atan2(-wx / wlen, wy / wlen)) + te * spread
                rise = math.degrees(math.asin(wz / wlen)) + re * spread
                ya, pa = math.radians(turn), math.radians(rise)
                want_dir = (-math.sin(ya) * math.cos(pa), math.cos(ya) * math.cos(pa), math.sin(pa))
                got_dir = mem.load(shot_addr + 0xA0, "3f")
                if not _near3(got_dir, want_dir, tol=1e-3):
                    raise ValueError(f"{label}: ray dir {got_dir}, want {want_dir}")
            strength = base_str if want_strength is None else want_strength
            got_flags, got_owner, got_time, got_str, got_len, got_speed = mem.load(shot_addr + 0x60, "II4f")
            if (got_flags != (rflags | SHOT_IN_USE | SHOT_NEW) or got_owner != troop
                    or not _near(got_time, stime) or not _near(got_str, strength)
                    or not _near(got_len, slen) or not _near(got_speed, sspeed)):
                raise ValueError(f"{label}: shot fields {(got_flags, got_owner, got_time, got_str, got_len, got_speed)}")
            if want_areas is not None:
                expect(shot_addr + 0xB0, "I", want_areas)
            if expect_sound:
                s = seed
                s, _ = _lcg_signed(s)
                s, _ = _lcg_signed(s)
                s, pitch_draw = _lcg_signed(s)
                want_pitch = _f32(_f32((pitch_draw * 0.2 + 1.0) * 0.5) * 2.0)
                cid, sid, cont, lframe, prio, gpitch, gvol, gpan = mem.load(REQ_CHANNELS, "iiiiifih")
                if (cid, sid, cont, lframe, prio, gvol, gpan) != (-2, 3, 0, 7, 4, 25000, 64) or not _near(gpitch, want_pitch):
                    raise ValueError(f"{label}: sound {(cid, sid, cont, lframe, prio, gpitch, gvol, gpan)} vs pitch {want_pitch}")
            else:
                expect(REQ_CHANNELS, "i", -1)
        else:
            expect(REQ_CHANNELS, "i", -1)
            if expect_turn:
                expect(troop + 0x78, "i", TROOP_STATE_TURNS)
                s = seed
                s, _ = _lcg_signed(s)
                s, _ = _lcg_signed(s)
                s, tdraw = _lcg_unit(s)
                want_t = _f32(tdraw + 1.0)
                s, side_gate = _lcg_unit(s)
                want_side = 0
                if side_gate < 0.75:
                    s, side_pick = _lcg_unit(s)
                    want_side = TROOP_GOES_LEFT if side_pick < 0.5 else TROOP_GOES_RIGHT
                got_t, = mem.load(troop + 0x80, "f")
                got_opts, = mem.load(troop + 0x74, "I")
                if not _near(got_t, want_t) or (got_opts & (TROOP_GOES_LEFT | TROOP_GOES_RIGHT)) != want_side:
                    raise ValueError(f"{label}: turn state time={got_t} (want {want_t}), opts={got_opts:#x}")
            else:
                expect(troop + 0x78, "i", TROOP_STATE_SHOOTS)
        return shot_addr

    # 1. Non-PLAY motion sets lastTime=-1 without firing; time>=lastTime updates lastTime without firing.
    setup_troop(motion_state=MOTION_BLEND, last_time=2.5, clip_time=0.2)
    run_shot("blend inactive", 0, (0.0, 40.0, 3.75), expect_fire=False, want_last_time=-1.0)
    setup_troop(last_time=1.0, clip_time=1.0)
    run_shot("time >= lastTime", 0, (0.0, 40.0, 3.75), expect_fire=False, want_last_time=1.0)

    # 2. Clear kind-0 shot (open_area and null area) + degenerate <=0.001f ray returning -1.
    setup_troop(area=open_area, tid=2, diff=1, seed=17)
    run_shot("kind 0 clear", 0, (0.0, 40.0, 3.75), expect_fire=True, expect_sound=True,
             want_pos=(0.8, 2.7, 3.75), want_areas=open_nbr, want_last_time=0.5, seed=17,
             check_aim=True, spread=6.5)
    setup_troop(area=0, seed=19)
    run_shot("kind 0 null area", 0, (0.0, 40.0, 3.75), expect_fire=True, expect_sound=True,
             want_pos=(0.8, 2.7, 3.75), want_areas=0, want_last_time=0.5, seed=19)
    setup_troop(area=wall_area, seed=21)
    run_shot("kind 0 zero-len trace", 0, (0.0, 0.0005, 3.75), expect_fire=True, expect_sound=True,
             want_pos=(0.8, 2.7, 3.75), want_areas=wall_nbr, want_last_time=0.5, seed=21)

    # 3. Core firing-choice edges on kind 0:
    #    3a. Static wall blocks normal trooper -> TROOP_STATE_TURNS + STEP_ASIDE + lastTime updated.
    for seed in (1, 17, 29):
        setup_troop(area=wall_area, options=TROOP_GOES_LEFT | TROOP_GOES_RIGHT, seed=seed)
        run_shot(f"wall blocked seed={seed}", 0, (0.0, 40.0, 3.75), expect_fire=False,
                 expect_turn=True, expect_wall_write=True, want_last_time=0.5, seed=seed)

    #    3b. Real Humn target cylinder hit (withActors=1): hitActor == troop->target -> FIRES.
    setup_troop(area=open_area, target=humn_target, humn_count=1, seed=23)
    run_shot("hit Humn target", 0, (0.0, 40.0, 3.75), expect_fire=True, expect_sound=True,
             want_pos=(0.8, 2.7, 3.75), want_last_time=0.5, seed=23)

    #    3c. Closer Humn bystander blocks target (hitActor == bystander != target) -> TURNS.
    setup_troop(area=open_area, target=humn_target, humn_count=2, seed=23)
    run_shot("hit Humn bystander", 0, (0.0, 40.0, 3.75), expect_fire=False,
             expect_turn=True, want_last_time=0.5, seed=23)

    #    3d. Player-controlled override (troop == D_800E7374) fires through solid static wall.
    setup_troop(area=wall_area, target=humn_target, watched=True, seed=25)
    run_shot("watched troop wall override", 0, (0.0, 40.0, 3.75), expect_fire=True, expect_sound=True,
             expect_wall_write=True, want_pos=(0.8, 2.7, 3.75), want_last_time=0.5, seed=25)

    #    3e. Null target + static wall: hitActor==0 == troop->target (no hitActor!=0 guard!) -> FIRES.
    setup_troop(area=wall_area, target=0, watched=False, seed=27)
    run_shot("null target hits wall", 0, (0.0, 40.0, 3.75), expect_fire=True, expect_sound=True,
             expect_wall_write=True, want_pos=(0.8, 2.7, 3.75), want_last_time=0.5, seed=27)

    #    3f. Real func_80065738 stale-*actor: open_area Boxx at y=30, closer wall_area wall at y=20.
    setup_troop(area=stale_area, target=box0, has_box=True, seed=31)
    run_shot("stale Boxx == target fires through wall", 0, (0.0, 40.0, 3.75), expect_fire=True,
             expect_sound=True, expect_wall_write=True, want_pos=(0.8, 2.7, 3.75), want_last_time=0.5, seed=31)
    setup_troop(area=stale_area, target=humn_target, has_box=True, seed=31)
    run_shot("stale Boxx != target turns", 0, (0.0, 40.0, 3.75), expect_fire=False,
             expect_turn=True, expect_wall_write=True, want_last_time=0.5, seed=31)

    # 4. Kind 2 bypasses func_80065DF0 completely (distance == 0.0 <= 0.0) and fires through wall.
    setup_troop(kind=2, area=wall_area, target=humn_target, seed=33)
    run_shot("kind 2 bypasses wall trace", 2, (0.0, 40.0, 3.75), expect_fire=True, expect_sound=False,
             expect_wall_write=False, want_pos=(1.0, 2.0, 3.7), want_strength=50.0, want_last_time=0.5, seed=33)

    # 5. Pitch outside [-45, 45] turns and returns early WITHOUT updating troop->lastTime.
    for label, gz in (("pitch > +45", 30.0), ("pitch < -45", -25.0)):
        setup_troop(area=open_area, options=TROOP_GOES_LEFT | TROOP_GOES_RIGHT, last_time=1.25, clip_time=0.25, seed=17)
        run_shot(label, 0, (0.0, 10.0, gz), expect_fire=False, expect_turn=True, want_last_time=1.25, seed=17)

    # 6. Burst counters, isLeft muzzle flips, sound gating, and strength scaling across kinds 1, 3, 4, 5, 6.
    #    Kind 1: 2-shot alternation (up=-1 -> +3), ring 3, no sound.
    setup_troop(kind=1, options=1, last_time=1.0, clip_time=0.5, seed=41)
    run_shot("kind 1 shot 1", 1, (0.0, 40.0, 1.0), expect_fire=True, expect_sound=False,
             want_pos=(0.0, 2.2, -1.0), want_options=0x10001, want_last_time=0.5, seed=41)
    mem.store(clip + 0x04, "f", 0.8)  # time >= lastTime still fires while TROOP_COUNT != 0
    mem.store(RNG_SEED, "I", 41)
    run_shot("kind 1 shot 2", 1, (0.0, 40.0, 1.0), expect_fire=True, expect_sound=False,
             want_pos=(0.0, 2.2, 3.0), want_options=1, want_last_time=0.8, seed=41)

    #    Kind 3: 2-shot alternation (side=+1.3 -> -1.3), ring 0, sound 3, strength overridden to 1.0x on lvl>=25.
    setup_troop(kind=3, options=3, level=30, diff=1, last_time=1.0, clip_time=0.5, seed=43)
    run_shot("kind 3 shot 1", 3, (0.0, 40.0, 5.9), expect_fire=True, expect_sound=True,
             want_pos=(1.3, 4.84, 5.9), want_strength=10.0, want_options=0x10003, want_last_time=0.5, seed=43)
    mem.store(clip + 0x04, "f", 0.9)
    mem.store(RNG_SEED, "I", 43)
    reset_channels()
    run_shot("kind 3 shot 2", 3, (0.0, 40.0, 5.9), expect_fire=True, expect_sound=True,
             want_pos=(-1.3, 4.84, 5.9), want_strength=10.0, want_options=3, want_last_time=0.9, seed=43)

    #    Kind 4: 3-step burst when time<10 (0->0x20000 fire right, 0x20000->0x10000 skip, 0x10000->0 fire left),
    #            plus time>=10 reset; ring 0, sound 3, strength overridden to 1.0x on lvl>=25.
    setup_troop(kind=4, options=4, level=30, diff=1, last_time=0.0, clip_time=9.5, seed=47)
    run_shot("kind 4 burst 1", 4, (0.0, 40.0, 4.75), expect_fire=True, expect_sound=True,
             want_pos=(2.0, 1.83, 4.75), want_strength=10.0, want_options=0x20004, want_last_time=9.5, seed=47)
    mem.store(clip + 0x04, "f", 9.6)
    reset_channels()
    run_shot("kind 4 burst 2 skip", 4, (0.0, 40.0, 4.75), expect_fire=False, expect_sound=False,
             want_options=0x10004, want_last_time=9.6, seed=47)
    mem.store(clip + 0x04, "f", 9.7)
    mem.store(RNG_SEED, "I", 47)
    run_shot("kind 4 burst 3 left", 4, (0.0, 40.0, 4.75), expect_fire=True, expect_sound=True,
             want_pos=(-2.0, 1.83, 4.75), want_strength=10.0, want_options=4, want_last_time=9.7, seed=47)
    setup_troop(kind=4, options=0x20004, clip_time=10.0, last_time=9.7, seed=47)
    run_shot("kind 4 time>=10 reset", 4, (0.0, 40.0, 4.75), expect_fire=False, expect_sound=False,
             want_options=4, want_last_time=10.0, seed=47)

    #    Kind 5: ring 3, no sound, all four strength scaling branches (Jedi, <14, 14..24, >=25).
    for label, jedi, lvl, diff, mult in (
        ("kind 5 jedi", 1, 30, 1, 1.0),
        ("kind 5 lvl<14", 0, 13, 1, 1.0),
        ("kind 5 lvl14 diff1", 0, 14, 1, 1.5),
        ("kind 5 lvl14 diff3", 0, 14, 3, 1.2),
        ("kind 5 lvl25 diff1", 0, 25, 1, 2.0),
        ("kind 5 lvl25 diff3", 0, 25, 3, 1.5),
    ):
        setup_troop(kind=5, jedi=jedi, level=lvl, diff=diff, seed=51)
        run_shot(label, 5, (0.0, 40.0, 3.7), expect_fire=True, expect_sound=False,
                 want_pos=(1.0, 2.0, 3.7), want_strength=30.0 * mult, want_last_time=0.5, seed=51)

    #    Kind 6: 2-shot alternation (up=-4 -> +12, ahead=8.8), ring 3, no sound.
    setup_troop(kind=6, options=6, last_time=1.0, clip_time=0.5, seed=53)
    run_shot("kind 6 shot 1", 6, (0.0, 40.0, 4.0), expect_fire=True, expect_sound=False,
             want_pos=(0.0, 8.8, -4.0), want_options=0x10006, want_last_time=0.5, seed=53)
    mem.store(clip + 0x04, "f", 0.9)
    mem.store(RNG_SEED, "I", 53)
    run_shot("kind 6 shot 2", 6, (0.0, 40.0, 4.0), expect_fire=True, expect_sound=False,
             want_pos=(0.0, 8.8, 12.0), want_options=6, want_last_time=0.9, seed=53)

    mem.store(TROOP_WATCHED, "I", 0)
    verify(shots_buf, b"\x55" * SHOT_SIZE)
    verify(shots + 8 * SHOT_SIZE, b"\x55" * SHOT_SIZE)
    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"shotedges missed routines: {sorted(hex(a) for a in ROUTINES - executed)}")
    print(f"MIPS shotedges passed ({len(ROUTINES)} compiled routines, firing choice, kinds 0-6, rings, sound and guards)")
