"""Exercise the camera frame of the player on foot (func_80070934) in areas with and without a fixed camera.

PAL calls func_8006AA8C at 8007095C with the player still in a0 and does not load it again. The compiled caller and
callee run together here for players in different areas, so a lost or stale a0 gives another place or none.
"""
import struct

import unicorn as uc
from unicorn import mips_const as reg

from closecamera import BLOCK_COUNT, BOXX_COUNT, ITEM_CEILING, TRAIN_COUNT
from linked import CallBuffers, guarded_calls
from placecalls import (
    AREA_RESET, AREA_SIZE, COLLISION_STATE, ITEM_NEIGHBORS, ITEM_SCENERY, MESH_SIZE,
    NODE_MESHES, NODE_SIZE, RAY_BACKFACE, VERTEX_ARRAY,
)
from resources import RAM

FRAME = 0x80070934              # func_80070934, one frame of the camera
FIXED = 0x8006AA8C              # func_8006AA8C, puts the free camera into the place that the area gives
FIXED_RETURN = 0x80070964       # behind the call at 8007095C and its delay slot
FOLLOW = 0x8006A494             # func_8006A494, moves the free camera or gives the fixed one up

ROUTINES = {
    FRAME, FIXED, FOLLOW, 0x80069F98, 0x8006AB64, 0x80069F1C, 0x80069D54, 0x8007CBD0,
    # Camera list and area items (src/camera.c, src/area.c, src/area_collision.c)
    0x800096C0, 0x800097D8, 0x8000987C, 0x80009998, 0x8000AB00, 0x80019038, 0x8000D458,
    # Vectors and matrices
    0x8000EF6C, 0x8000F0A4, 0x8000F1E0, 0x8000F240, 0x8000F2C8, 0x8000F2F4, 0x8000F380,
    0x800102E0, 0x80010398, 0x80010F10, 0x800111BC, 0x800113E8, 0x800BE510,
    # The line from a camera to the eyes, in the open and through a wall
    0x80065DF0, 0x80065CF4, 0x80065738, 0x800656B8, 0x80065624, 0x80033338, 0x80033544, 0x80035910, 0x80055048,
    0x800A3BA8,
    0x80004598, 0x800044F4, 0x80004340, 0x800039A8, 0x800038D0, 0x80002DF8, 0x80002830, 0x800026E4, 0x80001E40,
    0x800114F8, 0x800115A8, 0x800115B0, 0x80011538, 0x80011530, 0x80011548, 0x80011574,
}

VIEW = 0x8018F4B8               # short D_8018F4B8, how the player is seen now
VIEW_1, VIEW_FREE, VIEW_NEAR = 1, 4, 5
STAYS = 0x800E2364              # int D_800E2364, the free camera keeps its place; int D_800E2368, it gives up at once;
                                # short D_800E236C, the view to go back to
PUSH = 0x800E2348               # Vec3 D_800E2348, moves a free camera that is not fixed
TIMES = 0x800E28A4              # two static floats of func_8006A494: time hidden, time to wait
FREE = 0x8018F438               # Mat4 D_8018F438 of the free camera
NEAR = 0x8018F478               # Mat4 D_8018F478 of the near camera
AGAIN = 0x8018F3F0              # int D_8018F3F0, guess: another try is needed
END_TIME = 0x800DF6E8           # float D_800DF6E8, time left of the end of the level, else negative
PATH = 0x800E2944               # short D_800E2944, kind of the running path or -1
DEATH_TIME = 0x800E2320         # float D_800E2320, time left during death
SIGHT = 0x800E231C              # float D_800E231C, guess: how far the player sees
FRAME_TIME = 0x80190068         # double D_80190068
LEVEL_FLAGS = 0x80113DF4        # D_80113100.options, without LEVEL_WALLS walls do not push the near camera

CAMERAS = 0x800D1380            # Camera *D_800D1380, the one in use, its number, D_800D138C, short D_800D1390 (by hand)
CAMERA_SIZE = 0x80
HAND_CAMERA, NEAR_CAMERA, BEHIND, FREE_CAMERA = 5, 6, 7, 9
MOVE = 0x80112D20               # CameraMove D_80112D20

AREA_FIXED_CAMERA = 0x400000    # guess: name as in src/human_camera.h
ITEM_CAMERA = 0x21
HUMAN_SIZE = 0x264
HUMAN_LOOK = 0x108
HUMAN_UNDER_WATER = 0x400
HUMAN_FELL = 0x10000000
IDENTITY = (1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0)
STEP = 1 / 32                   # exact as float and double


def _bits(value):
    return struct.unpack(">I", struct.pack(">f", value))[0]


def exercise(results, sections):
    vm, invoke, verify, executed = guarded_calls(
        results, sections, ROUTINES, "fixed camera", 100000, ((TIMES, 8), (STAYS, 10), (0x800ECBC8, 8)))
    mem = CallBuffers(vm)

    def expect(address, fmt, *values):
        verify(address, struct.pack(">" + fmt, *values))

    expect(TIMES, "2f", 0.0, 0.0)
    expect(STAYS, "2ih", 0, 0, VIEW_1)
    expect(0x800ECBC8, "d", 0.1)    # what func_8006AA8C takes off the ceiling
    for address in (BLOCK_COUNT, BOXX_COUNT, TRAIN_COUNT, RAY_BACKFACE, LEVEL_FLAGS, AGAIN):
        mem.store(address, "I", 0)
    mem.store(END_TIME, "f", -1.0)
    mem.store(DEATH_TIME, "f", 0.0)
    mem.store(SIGHT, "f", 1000.0)
    mem.store(FRAME_TIME, "d", STEP)
    mem.store(PUSH, "3f", 0.0625, 0.0, 0.0)

    # One large triangle at x = 0. The cameras at x < 0 see its back, which only counts while D_800D1180 is set.
    corners = mem.alloc(9 * 4)
    mem.store(corners, "9f", 0.0, -90.0, -90.0, 0.0, 0.0, 180.0, 0.0, 90.0, -90.0)
    mesh = mem.alloc(MESH_SIZE)
    mem.store(mesh, "6fhhII", -1.0, -91.0, -91.0, 1.0, 91.0, 181.0, 1, 3, 0, 0)
    meshes = mem.alloc(4)
    mem.store(meshes, "I", mesh)
    wall = mem.alloc(NODE_SIZE)
    mem.store(wall, "HHIIiI", NODE_MESHES, 0, 0, 0, 1, meshes)
    mem.store(VERTEX_ARRAY, "I", corners)

    def area(place, flags, *items):
        record, near = mem.alloc(AREA_SIZE), mem.alloc(8)
        mem.store(near, "2I", record, 0)
        kinds, values = zip(*items, (ITEM_NEIGHBORS, near))
        mem.store(record, "I3fI", 0x1234, *place, flags)
        mem.store(record + 0x18, f"{len(kinds)}B", *kinds)
        mem.store(record + 0x38, f"{len(kinds)}I", *values)
        return record

    def player(record, eyes, flags=0):
        human = mem.alloc(HUMAN_SIZE, 0x5A)
        mem.store(human + 0x70, "2I", record, flags)
        mem.store(human + HUMAN_LOOK, "16f", *IDENTITY, *eyes, 1)
        return human

    cameras = mem.alloc(10 * CAMERA_SIZE)
    # Installed before the first call, so that Unicorn translates the entry with it.
    entries = []
    def capture_entry(cpu, *args):
        entries.append((cpu.reg_read(reg.UC_MIPS_REG_A0) & 0xFFFFFFFF,
                        cpu.reg_read(reg.UC_MIPS_REG_RA) & 0xFFFFFFFF))

    vm.hook_add(uc.UC_HOOK_CODE, capture_entry, begin=FIXED, end=FIXED)

    def frame(label, who, end, *, enters, view=VIEW_1, wanted=VIEW_1, camera=BEHIND, by_hand=0, impatient=0,
              hidden=0.25, writable=()):
        """Run one frame and compare its end. Every byte that is neither compared nor listed has to stay as it was."""
        vm.mem_write(cameras - RAM, b"\x5A" * (10 * CAMERA_SIZE))
        for i in range(10):
            mem.store(cameras + i * CAMERA_SIZE, "I", i == camera)
        mem.store(CAMERAS, "2IiIh", cameras, cameras + camera * CAMERA_SIZE, camera, 0x55, by_hand)
        mem.store(VIEW, "h", view)
        mem.store(STAYS, "2ih", 0, impatient, wanted)
        mem.store(TIMES, "2f", hidden, 1.0)
        for matrix in (FREE, NEAR):
            mem.store(matrix, "16f", *(7,) * 12, 3.0, -4.0, 5.0, 7)
        mem.store(AREA_RESET, "2I", 0, 0)
        mem.store(PATH, "h", 3)
        entries.clear()
        marks = [(cameras + i * CAMERA_SIZE, 4) for i in range(10)]
        try:
            invoke(FRAME, who, writable=(
                (PATH, 2), (VIEW, 2), (CAMERAS + 4, 14), (STAYS, 4), (TIMES, 8), *marks, *writable))
        finally:    # also when a wrong a0 ended the run
            expected = [(who, FIXED_RETURN)] * enters
            if entries != expected:
                raise ValueError(f"fixed camera, {label}: a0 and ra at func_8006AA8C {entries}, expected {expected}")
        expect(PATH, "h", -1)
        used, number, unk138C, hand = mem.load(CAMERAS + 4, "IiIh")
        got = dict(view=mem.load(VIEW, "h")[0], used=(used - cameras) / CAMERA_SIZE, number=number, unk138C=unk138C,
                   by_hand=hand, active=[i for i, (a, _) in enumerate(marks) if mem.load(a, "I") != (0,)],
                   stays=mem.load(STAYS, "i")[0], times=mem.load(TIMES, "2f"))
        if got != end or any(mem.load(a, "I")[0] > 1 for a, _ in marks):
            raise ValueError(f"fixed camera, {label}: " + ", ".join(
                f"{k} is {got[k]}, expected {end[k]}" for k in end if got[k] != end[k]))

    def attached(camera, matrix, human):
        """The camera stands at a matrix and looks at the eyes of the player."""
        record = cameras + camera * CAMERA_SIZE
        expect(record + 4, "2hIh", 3, 0, matrix, 0)
        expect(record + 0x10, "I", human + HUMAN_LOOK)

    def links(camera):
        return (cameras + camera * CAMERA_SIZE + 4, 10), (cameras + camera * CAMERA_SIZE + 0x10, 4)

    # The camera item goes before the ceiling, the ceiling replaces the height of the area, and without both the
    # area's own place counts. The players stand in different areas, so each frame needs its own a0.
    point = mem.alloc(12)
    mem.store(point, "3f", -8.0, 2.0, 6.0)
    ceiling = (ITEM_CEILING, _bits(40.25))
    hall = area((10.0, 20.0, 30.0), AREA_FIXED_CAMERA, ceiling, (ITEM_CAMERA, point), (ITEM_SCENERY, wall))
    shaft = area((-12.5, 1.5, 100.0), AREA_FIXED_CAMERA, ceiling)
    yard = area((-30.0, -6.0, 12.0), AREA_FIXED_CAMERA)
    eyes = (-2.0, 1.0, 4.0)
    in_hall, in_shaft, in_yard = (player(a, eyes) for a in (hall, shaft, yard))
    behind_wall = player(hall, (5.0, 0.0, 4.0))

    def fixed(label, who, place, *, gives_up=False, seen_after=0.0, **start):
        """func_8006AA8C gets the player in a0, the free camera takes the place and is then used."""
        camera = BEHIND if gives_up else FREE_CAMERA
        frame(label, who, dict(
            view=VIEW_1 if gives_up else VIEW_FREE, used=camera, number=camera, unk138C=0, by_hand=0,
            active=[camera], stays=int(not gives_up), times=(seen_after, 1 - 2 * STEP)), enters=1,
            writable=((AREA_RESET, 8), (FREE, 64), (COLLISION_STATE, 0x60), *links(FREE_CAMERA)), **start)
        expect(AREA_RESET, "2I", 1, 1)          # D_800D13B0 and D_800D13B4
        expect(FREE, "16f", *IDENTITY, *place, 1)
        attached(FREE_CAMERA, FREE, who)

    fixed("camera item", in_hall, (-8.0, 2.0, 6.0))
    fixed("ceiling", in_shaft, (-12.5, 1.5, 40.25 - 0.1), view=VIEW_NEAR, wanted=VIEW_NEAR, camera=NEAR_CAMERA)
    fixed("own place", in_yard, (-30.0, -6.0, 12.0), camera=HAND_CAMERA, by_hand=1)
    fixed("next frame", in_yard, (-30.0, -6.0, 12.0), view=VIEW_FREE, camera=FREE_CAMERA)

    # The wall hides the player. More than half a second of it, or any with D_800E2368, brings the usual view back.
    for hidden, impatient, gives_up in ((0.5 - STEP, 0, False), (0.5, 0, True), (0.0, 1, True)):
        fixed(f"hidden for {hidden} s", behind_wall, (-8.0, 2.0, 6.0), hidden=hidden, impatient=impatient,
              gives_up=gives_up, seen_after=hidden + STEP)

    # A player who fell gets the view too, but the free camera stays where it is and nothing is traced.
    fallen = player(yard, eyes, HUMAN_FELL)
    frame("fallen", fallen, dict(
        view=VIEW_FREE, used=FREE_CAMERA, number=FREE_CAMERA, unk138C=0, by_hand=0, active=[FREE_CAMERA],
        stays=1, times=(0.25, 1 - 2 * STEP)), enters=1, writable=((AREA_RESET, 8),))
    expect(AREA_RESET, "2I", 1, 1)

    # Every other flag together, or no area at all, leaves the camera alone.
    outside = area((1.0, 2.0, 3.0), 0xFFFFFFFF ^ AREA_FIXED_CAMERA, ceiling, (ITEM_CAMERA, point))
    walker, lost, diver = player(outside, eyes), player(0, eyes), player(outside, eyes, HUMAN_UNDER_WATER)
    for label, who in (("other flags", walker), ("no area", lost)):
        frame(label, who, dict(
            view=VIEW_1, used=HAND_CAMERA, number=HAND_CAMERA, unk138C=0x55, by_hand=1, active=[HAND_CAMERA],
            stays=0, times=(0.25, 1.0)), enters=0, camera=HAND_CAMERA, by_hand=1)

    # A free camera outside a fixed area moves on by D_800E2348.
    frame("free camera", walker, dict(
        view=VIEW_FREE, used=FREE_CAMERA, number=FREE_CAMERA, unk138C=0x55, by_hand=0, active=[FREE_CAMERA],
        stays=0, times=(0.0, 1 - STEP)), enters=0, view=VIEW_FREE, camera=FREE_CAMERA, writable=((FREE + 48, 12),))
    expect(FREE + 48, "3f", 3.0625, -4.0, 5.0)

    # The near camera is taken when there is room for it, and given up under water.
    for label, who, view, camera, to in (
            ("near camera", walker, VIEW_1, BEHIND, NEAR_CAMERA),
            ("under water", diver, VIEW_NEAR, NEAR_CAMERA, BEHIND)):
        near = to == NEAR_CAMERA
        frame(label, who, dict(
            view=VIEW_NEAR if near else VIEW_1, used=camera, number=-1, unk138C=0x55, by_hand=0,
            active=[NEAR_CAMERA, BEHIND], stays=0, times=(0.25, 1.0)), enters=0, view=view, wanted=VIEW_NEAR,
            camera=camera,
            writable=((AREA_RESET, 4), (NEAR, 64), (MOVE + 4, 4), (MOVE + 0x20, 0x48), *links(NEAR_CAMERA)))
        expect(AREA_RESET, "I", near)
        expect(NEAR, "16f", *IDENTITY, eyes[0], eyes[1] - 4, eyes[2] + 12, 1)
        attached(NEAR_CAMERA, NEAR, who)
        expect(MOVE + 4, "2h", camera, to)
        expect(MOVE + 0x20, "2f", 0.0, 0.3)
        verify(MOVE + 0x28, b"\x5A" * 64)     # starts at the matrix of the camera that was in use

    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"fixed camera test did not run {sorted(map(hex, ROUTINES - executed))}")
    print("MIPS fixed camera passed (a0 at func_8006AA8C, 8 frames in fixed areas, 5 elsewhere)")
