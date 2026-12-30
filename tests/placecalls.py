"""Exercise one-based route building (func_8004011C) and ground snapping (func_8003E850) in the rebuilt ELF."""
import math
import struct

from linked import CallBuffers, guarded_calls

LINK_NEGATIVE = 1
NO_LINK = 9999

WAYPOINT_SIZE = 0x6C
PLACE_SIZE = 0x1C
AREA_SIZE = 0x2BC
NODE_SIZE = 0x14
MESH_SIZE = 0x24

NODE_MESHES = 0x3064
ITEM_FLOOR = 1
ITEM_NEIGHBORS = 7
ITEM_NODE_9 = 9

GROUND_BASE = 0x800DF6D4        # Vec3 D_800DF6D4 in src/navigation.c .data
GROUND_DROP = 0x800DF6E4        # float D_800DF6E4 in src/navigation.c .data
AREA_HEAD = 0x800D5AB0          # Area *D_800D5AB0
AREA_RESET = 0x800D13B0         # int D_800D13B0
RAY_BACKFACE = 0x800D1180       # int D_800D1180
COLLISION_STATE = 0x800EFD00    # D_800EFD00..D_800EFD5F scratch globals
VERTEX_ARRAY = 0x8013E500       # void *D_8013E500

BUILD_PLACES = 0x8004011C       # func_8004011C (src/navigation.c)
SNAP_GROUND = 0x8003E850        # func_8003E850 (src/navigation.c)

ROUTINES = {
    # Target routines (src/navigation.c)
    BUILD_PLACES, SNAP_GROUND,
    # Vector and math helpers (src/geometry.c, src/main/800BE510.c)
    0x8000EF4C, 0x8000EF6C, 0x8000F040, 0x8000F0A4,
    0x8000F1E0, 0x8000F240, 0x8000F2C8, 0x8000F2F4,
    0x800BE510,
    # Area lookup and ground height (src/actions.c, src/lookup.c)
    0x8000C570, 0x8000C454, 0x8000BDD4, 0x80019038,
    # Raycast and empty-list world checks (src/particles.c, racer_contact.c, scenery.c, train.c)
    0x80065CF4, 0x80065738, 0x800656B8, 0x80065624,
    0x80035910, 0x80055048, 0x800A3BA8,
    # Mesh, triangle, intersection, plane and distance helpers
    0x80003E40, 0x80003D5C, 0x80003C88, 0x80004598, 0x800044F4, 0x80004340, 0x800039A8,
    0x800038D0, 0x80002A0C, 0x80002DF8,
    0x80002830, 0x800026E4, 0x80001E40,
    0x800111BC,
    0x800B9D4C, 0x800B9D28, 0x800B9CE8,
    # Node/mesh getters (src/geometry.c)
    0x800114F8, 0x800115A8, 0x800115B0, 0x80011538, 0x80011530, 0x80011548, 0x80011574,
}

POISON_BYTE = 0xA5
POISON_WORD = 0xA5A5A5A5


def _f32_bits(value):
    return struct.unpack(">I", struct.pack(">f", value))[0]


def exercise(results, sections):
    tables = ((GROUND_BASE, 12), (GROUND_DROP, 4))
    vm, invoke, verify, executed = guarded_calls(results, sections, ROUTINES, "place calls", 200000, tables)

    memory = CallBuffers(vm)
    load, store, alloc = memory.load, memory.store, memory.alloc
    if load(GROUND_BASE, "3f") != (0.0, 0.0, 0.0) or load(GROUND_DROP, "f") != (0.0,):
        raise ValueError("unexpected initial D_800DF6D4/D_800DF6E4 values")

    # Two counterclockwise floor triangles, one flat at Z = 10 and the
    # other sloping up from 10 to 30 with Z = X / 2 - 10.
    verts = alloc(6 * 12)
    store(
        verts, "18f",
        0.0, 0.0, 10.0, 40.0, 0.0, 10.0, 0.0, 40.0, 10.0,
        40.0, 0.0, 10.0, 80.0, 0.0, 30.0, 40.0, 40.0, 10.0,
    )
    mesh = alloc(MESH_SIZE)
    store(mesh, "6fhhII", 0.0, 0.0, 10.0, 80.0, 40.0, 30.0, 2, 3, 0, 0)
    mesh_list = alloc(4)
    store(mesh_list, "I", mesh)
    floor_node = alloc(NODE_SIZE)
    store(floor_node, "HHIIiI", NODE_MESHES, 0, 0, 0, 1, mesh_list)

    area = alloc(AREA_SIZE)
    neighbors = alloc(8)
    store(neighbors, "II", area, 0)
    store(area, "I3fIhh", 1, 0.0, 0.0, 0.0, 0, 0, 0)
    store(area + 0x18, "4B", ITEM_FLOOR, ITEM_NEIGHBORS, ITEM_NODE_9, 0)
    store(area + 0x38, "4I", floor_node, neighbors, floor_node, 0)

    # Scratch buffers for direct func_8003E850 and func_8004011C calls.
    point_buf = alloc(12)
    drop_buf = alloc(4)
    places_buf = alloc(5 * PLACE_SIZE, fill=POISON_BYTE)
    points_buf = alloc(4 * WAYPOINT_SIZE, fill=POISON_BYTE)

    store(RAY_BACKFACE, "I", 0)
    store(VERTEX_ARRAY, "I", verts)

    base_ground_writes = ((GROUND_BASE, 12), (AREA_RESET, 4), (COLLISION_STATE, 0x60))

    def check_vec3(got, want, label, tol=1e-4):
        for i, (g, w) in enumerate(zip(got, want)):
            if not math.isclose(g, w, abs_tol=tol):
                raise ValueError(f"{label}: pos[{i}]={g} != {w} (got={got}, want={want})")

    def run_snap(label, area_head, start_pos, height, *, want_pos, want_drop):
        store(AREA_HEAD, "I", area_head)
        store(point_buf, "3f", *start_pos)
        store(drop_buf, "f", -999.0)
        writable = list(base_ground_writes)
        if want_drop is not None:
            writable.extend(((point_buf, 12), (drop_buf, 4)))
        invoke(SNAP_GROUND, point_buf, drop_buf, _f32_bits(height), writable=tuple(writable))
        check_vec3(load(point_buf, "3f"), want_pos, label)
        got_drop, = load(drop_buf, "f")
        exp_drop = -999.0 if want_drop is None else want_drop
        if not math.isclose(got_drop, exp_drop, abs_tol=1e-4):
            raise ValueError(f"{label}: drop={got_drop} != {exp_drop}")
        if load(GROUND_BASE, "3f") != (-900.0, -900.0, -850.0):
            raise ValueError(f"{label}: unexpected D_800DF6D4={load(GROUND_BASE, '3f')}")

    # The downward ray begins at the supplied position plus the height.
    run_snap("no areas", 0, (10.0, 10.0, 25.0), 8.5, want_pos=(10.0, 10.0, 25.0), want_drop=None)
    run_snap("outside floor XY", area, (-10.0, -10.0, 25.0), 8.5, want_pos=(-10.0, -10.0, 25.0), want_drop=None)
    run_snap("below floor+height", area, (10.0, 10.0, 5.0), 2.0, want_pos=(10.0, 10.0, 5.0), want_drop=None)
    run_snap("out of range (>100)", area, (10.0, 10.0, 115.0), 8.5, want_pos=(10.0, 10.0, 115.0), want_drop=None)
    run_snap("just past 100 range", area, (10.0, 10.0, 102.0), 8.5, want_pos=(10.0, 10.0, 102.0), want_drop=None)
    run_snap("exact 100 range hits", area, (10.0, 10.0, 101.5), 8.5, want_pos=(10.0, 10.0, 10.0), want_drop=91.5)
    run_snap("flat floor snap", area, (10.0, 10.0, 22.0), 8.5, want_pos=(10.0, 10.0, 10.0), want_drop=12.0)
    run_snap("sloped ramp snap", area, (50.0, 10.0, 27.0), 8.5, want_pos=(50.0, 10.0, 15.0), want_drop=12.0)
    run_snap("upward snap within height", area, (50.0, 10.0, 11.0), 8.5, want_pos=(50.0, 10.0, 15.0), want_drop=-4.0)

    # Null pointers and counts below two must leave all buffers intact.
    store(AREA_HEAD, "I", area)
    for label, p_arg, pl_arg, cnt in (
        ("null points", 0, places_buf, 5),
        ("null places", points_buf, 0, 5),
        ("count=0", points_buf, places_buf, 0),
        ("count=1", points_buf, places_buf, 1),
        ("count=-2", points_buf, places_buf, -2),
    ):
        invoke(BUILD_PLACES, p_arg, pl_arg, cnt, writable=())

    # Index zero stays poisoned. The four usable places lie over the flat
    # floor, under the ramp, above the ray limit and outside the mesh.
    place_specs = (
        ((10.0, 10.0, 26.0), (2, -3, NO_LINK, 4, NO_LINK, NO_LINK, NO_LINK, NO_LINK), (10.0, 10.0, 10.0)),
        ((50.0, 10.0, 11.0), (-1, 3, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK), (50.0, 10.0, 15.0)),
        ((10.0, 20.0, 130.0), (1, -4, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK), (10.0, 20.0, 130.0)),
        ((-15.0, -5.0, 42.0), (NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, -2), (-15.0, -5.0, 42.0)),
    )
    for idx, (pos, links, _) in enumerate(place_specs, start=1):
        store(places_buf + idx * PLACE_SIZE, "3f8h", *pos, *links)
    places_snapshot = memory.read(places_buf, 5 * PLACE_SIZE)

    store(GROUND_DROP, "f", 123.0)
    build_writes = (*base_ground_writes, (GROUND_DROP, 4), (points_buf, 4 * WAYPOINT_SIZE))
    invoke(BUILD_PLACES, points_buf, places_buf, 5, writable=build_writes)

    # Only the first two places hit. The final drop belongs to the ramp.
    verify(places_buf, places_snapshot)
    got_last_drop, = load(GROUND_DROP, "f")
    if not math.isclose(got_last_drop, -4.0, abs_tol=1e-4):
        raise ValueError(f"D_800DF6E4={got_last_drop} != -4.0 after 1-based route build")

    snapped = [spec[2] for spec in place_specs]
    for i, (_, raw_links, want_pos) in enumerate(place_specs):
        raw = memory.read(points_buf + i * WAYPOINT_SIZE, WAYPOINT_SIZE)
        links = struct.unpack_from(">8i", raw, 0x00)
        lengths = struct.unpack_from(">8f", raw, 0x20)
        flags = struct.unpack_from(">8I", raw, 0x40)
        pos = struct.unpack_from(">3f", raw, 0x60)
        check_vec3(pos, want_pos, f"points[{i}].position")
        for j, raw_link in enumerate(raw_links):
            if raw_link == NO_LINK:
                if links[j] != NO_LINK:
                    raise ValueError(f"points[{i}].links[{j}]={links[j]} != NO_LINK")
                if raw[0x20 + j * 4:0x24 + j * 4] != bytes([POISON_BYTE]) * 4:
                    raise ValueError(f"points[{i}].lengths[{j}] overwritten on NO_LINK")
                if flags[j] != POISON_WORD:
                    raise ValueError(f"points[{i}].flags[{j}]=0x{flags[j]:08X} overwritten on NO_LINK")
            else:
                want_dest = abs(raw_link) - 1
                want_flag = LINK_NEGATIVE if raw_link < 0 else 0
                if links[j] != want_dest or flags[j] != want_flag:
                    raise ValueError(
                        f"points[{i}][{j}]: got (link={links[j]}, flag={flags[j]}), "
                        f"expected ({want_dest}, {want_flag})"
                    )
                want_len = math.dist(want_pos, snapped[want_dest])
                if not math.isclose(lengths[j], want_len, abs_tol=1e-4):
                    raise ValueError(f"points[{i}].lengths[{j}]={lengths[j]} != {want_len}")

    memory.check_guards(verify)
    if executed != ROUTINES:
        missing = sorted(hex(a) for a in ROUTINES - executed)
        raise ValueError(f"place calls routines not exercised: {missing}")
    print("MIPS waypoint placement passed for signed links, unused slots and flat and sloped floors")
