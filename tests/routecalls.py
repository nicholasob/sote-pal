"""Exercise waypoint graph construction and shortest-path search in the rebuilt ELF."""
import heapq
import math
import struct

from linked import guarded_calls
from resources import GUARD, RAM

LINK_COUNT = 8
LINK_NEGATIVE = 1
NO_LINK = 9999
WAYPOINT_SIZE = 0x6C
STEP_SIZE = 0x0C

GLAD_COUNT = 52
GLAD_DIRECTED_LINKS = 110
GLAD_POS = 0x800DE8C8       # Vec3 D_800DE8C8[52] in src/navigation.c
GLAD_LINKS = 0x800DEB38     # int  D_800DEB38[52][8] in src/navigation.c

BUILD_GRAPH = 0x800055D8    # func_800055D8 (src/aim.c)
SHORTEST_HOP = 0x80005724   # func_80005724 (src/aim.c)
VEC3_COPY = 0x8000EF6C      # vec3Copy (src/geometry.c)
VEC3_SUB = 0x8000F040       # vec3Subtract (src/geometry.c)
VEC3_LEN = 0x8000F0A4       # vec3Length (src/geometry.c)
SQRT_FLOAT = 0x800BE510     # sqrtf (src/main/800BE510.c)
NAV_DATA = 0x8003DDF4       # matched 8-byte routine carrying src/navigation.c .data

CODE_ROUTINES = {BUILD_GRAPH, SHORTEST_HOP, VEC3_COPY, VEC3_SUB, VEC3_LEN, SQRT_FLOAT}
ROUTINES = CODE_ROUTINES | {NAV_DATA}

WAYPOINTS = 0x80201000
STEPS = 0x80203000
FLAG_OUT = 0x80203800
SYN_POS = 0x80204000
SYN_LINKS = 0x80204200
SYN_POINTS = 0x80204800


def _reference_dijkstra(positions, links, start, goal):
    """Independent shortest-path reference returning (first_hop, first_flag, distance, path)."""
    if start == goal:
        return start, None, 0.0, [start]
    n = len(positions)
    dist = [math.inf] * n
    prev = [NO_LINK] * n
    dist[start] = 0.0
    heap = [(0.0, start)]
    while heap:
        du, u = heapq.heappop(heap)
        if du > dist[u]:
            continue
        if u == goal:
            break
        pu = positions[u]
        for raw in links[u]:
            if raw == NO_LINK:
                continue
            v = abs(raw)
            nd = du + math.dist(pu, positions[v])
            if nd < dist[v]:
                dist[v] = nd
                prev[v] = u
                heapq.heappush(heap, (nd, v))
    if prev[goal] == NO_LINK:
        return start, None, math.inf, [start]
    path = [goal]
    while path[-1] != start:
        path.append(prev[path[-1]])
    path.reverse()
    hop = path[1]
    flag = next(LINK_NEGATIVE if raw < 0 else 0 for raw in links[start] if raw != NO_LINK and abs(raw) == hop)
    return hop, flag, dist[goal], path


def exercise(results, sections):
    tables = ((GLAD_POS, GLAD_COUNT * 12), (GLAD_LINKS, GLAD_COUNT * LINK_COUNT * 4))
    vm, invoke, verify, executed = guarded_calls(results, sections, ROUTINES, "route", 300000, tables)

    def read_bytes(addr, size):
        return bytes(vm.mem_read(addr - RAM, size))

    def validate_graph(points_addr, positions, raw_links, *, expected_directed=None):
        directed = 0
        for i, (pos, row) in enumerate(zip(positions, raw_links)):
            raw = read_bytes(points_addr + i * WAYPOINT_SIZE, WAYPOINT_SIZE)
            links = struct.unpack_from(">8i", raw, 0x00)
            lengths = struct.unpack_from(">8f", raw, 0x20)
            flags = struct.unpack_from(">8i", raw, 0x40)
            built_pos = struct.unpack_from(">3f", raw, 0x60)
            if built_pos != pos:
                raise ValueError(f"waypoint {i} position {built_pos} != {pos}")
            for j, target in enumerate(row):
                if target == NO_LINK:
                    if links[j] != NO_LINK:
                        raise ValueError(f"waypoint {i}[{j}] link {links[j]} != NO_LINK")
                    if raw[0x20 + j * 4:0x24 + j * 4] != b"\xA5" * 4 or raw[0x40 + j * 4:0x44 + j * 4] != b"\xA5" * 4:
                        raise ValueError(f"waypoint {i}[{j}] NO_LINK overwrote length/flag slot")
                else:
                    directed += 1
                    dest = abs(target)
                    want_flag = LINK_NEGATIVE if target < 0 else 0
                    if links[j] != dest or flags[j] != want_flag:
                        raise ValueError(f"waypoint {i}[{j}] got ({links[j]}, {flags[j]}), expected ({dest}, {want_flag})")
                    want_len = math.dist(pos, positions[dest])
                    if not math.isclose(lengths[j], want_len, abs_tol=1e-4):
                        raise ValueError(f"waypoint {i}[{j}] length {lengths[j]} != {want_len}")
        if expected_directed is not None and directed != expected_directed:
            raise ValueError(f"expected {expected_directed} directed links, found {directed}")

    # 1. Read verified navigation.c tables directly from the loaded ELF and guard buffers.
    glad_pos_bytes = read_bytes(GLAD_POS, GLAD_COUNT * 12)
    glad_links_bytes = read_bytes(GLAD_LINKS, GLAD_COUNT * LINK_COUNT * 4)
    glad_pos = [struct.unpack_from(">3f", glad_pos_bytes, i * 12) for i in range(GLAD_COUNT)]
    glad_links = [struct.unpack_from(">8i", glad_links_bytes, i * 32) for i in range(GLAD_COUNT)]

    # Each link in these tables has a reverse and names a real waypoint.
    for i, row in enumerate(glad_links):
        for j in row:
            if j != NO_LINK and (not 0 <= j < GLAD_COUNT or i not in glad_links[j]):
                raise ValueError(f"invalid or one-way navigation link {i} to {j}")

    guards = (
        WAYPOINTS - len(GUARD), WAYPOINTS + GLAD_COUNT * WAYPOINT_SIZE,
        STEPS - len(GUARD), STEPS + GLAD_COUNT * STEP_SIZE,
        FLAG_OUT - len(GUARD), FLAG_OUT + 4,
        SYN_POS - len(GUARD), SYN_LINKS - len(GUARD),
        SYN_POINTS - len(GUARD), SYN_POINTS + 5 * WAYPOINT_SIZE,
    )
    for addr in guards:
        vm.mem_write(addr - RAM, GUARD)

    # Zero-count early return must not write to the waypoint buffer.
    vm.mem_write(WAYPOINTS - RAM, b"\xA5" * (GLAD_COUNT * WAYPOINT_SIZE))
    invoke(BUILD_GRAPH, WAYPOINTS, GLAD_POS, GLAD_LINKS, 0, writable=())

    # Build all 52 waypoints from verified D_800DE8C8 and D_800DEB38.
    invoke(BUILD_GRAPH, WAYPOINTS, GLAD_POS, GLAD_LINKS, GLAD_COUNT,
           writable=((WAYPOINTS, GLAD_COUNT * WAYPOINT_SIZE),))
    validate_graph(WAYPOINTS, glad_pos, glad_links, expected_directed=GLAD_DIRECTED_LINKS)

    # 2. Sample shortest-path first hops on connected pairs of the 52-node graph.
    # Include paths where the fewest hops would cover more distance.
    sample_pairs = (
        (19, 50), (50, 19), (20, 34), (34, 20),
        (0, 49), (49, 0), (1, 46), (36, 37), (26, 42), (51, 50), (4, 28), (11, 19),
    )
    glad_step_writes = ((STEPS, GLAD_COUNT * STEP_SIZE), (FLAG_OUT, 4))
    for start, goal in sample_pairs:
        want_hop, want_flag, want_dist, _ = _reference_dijkstra(glad_pos, glad_links, start, goal)
        vm.mem_write(FLAG_OUT - RAM, struct.pack(">i", 0x5A5A5A5A))
        got_hop = invoke(SHORTEST_HOP, WAYPOINTS, STEPS, FLAG_OUT, GLAD_COUNT, start, goal,
                         writable=glad_step_writes)
        got_flag = struct.unpack(">i", read_bytes(FLAG_OUT, 4))[0]
        step_prev, step_dist, step_done = struct.unpack(">ifi", read_bytes(STEPS + goal * STEP_SIZE, STEP_SIZE))
        if got_hop != want_hop or got_flag != want_flag:
            raise ValueError(f"glad ({start}->{goal}): got hop={got_hop} flag={got_flag}, expected ({want_hop}, {want_flag})")
        if step_done != 1 or step_prev == NO_LINK or not math.isclose(step_dist, want_dist, abs_tol=1e-3):
            raise ValueError(f"glad ({start}->{goal}): bad goal step ({step_prev}, {step_dist}, {step_done}) vs {want_dist}")

    # Follow one complete multi-hop route step by step from 0 to 49.
    _, _, _, expected_path = _reference_dijkstra(glad_pos, glad_links, 0, 49)
    walked = [0]
    while walked[-1] != 49 and len(walked) <= len(expected_path):
        nxt = invoke(SHORTEST_HOP, WAYPOINTS, STEPS, FLAG_OUT, GLAD_COUNT, walked[-1], 49,
                     writable=glad_step_writes)
        walked.append(nxt)
    if walked != expected_path:
        raise ValueError(f"walked path {walked} != {expected_path}")

    # Same start and goal returns start immediately without touching steps or *flag.
    vm.mem_write(FLAG_OUT - RAM, struct.pack(">i", 0x12345678))
    if invoke(SHORTEST_HOP, WAYPOINTS, STEPS, FLAG_OUT, GLAD_COUNT, 17, 17, writable=()) != 17:
        raise ValueError("same start/goal did not return start")

    # 3. Synthetic 5-node graph (count % 4 == 1): signed negative links,
    #    first-hop vs later-hop flag selection, same start/goal, and an isolated node.
    syn_pos = (
        (0.0, 0.0, 0.0),
        (4.0, 3.0, 0.0),     # d(0,1) = 5.0
        (0.0, 8.0, 6.0),     # d(0,2) = 10.0
        (4.0, 15.0, 0.0),    # d(1,3) = 12.0 (0->1->3 = 17.0), d(2,3) = sqrt(101) (~20.05)
        (50.0, 50.0, 50.0),  # isolated node 4
    )
    syn_links = (
        (1, -2, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK),
        (0, -3, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK),
        (0, -3, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK),
        (-1, 2, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK),
        (NO_LINK,) * LINK_COUNT,
    )
    vm.mem_write(SYN_POS - RAM, b"".join(struct.pack(">3f", *p) for p in syn_pos))
    vm.mem_write(SYN_LINKS - RAM, b"".join(struct.pack(">8i", *r) for r in syn_links))
    vm.mem_write(SYN_POINTS - RAM, b"\xA5" * (5 * WAYPOINT_SIZE))
    invoke(BUILD_GRAPH, SYN_POINTS, SYN_POS, SYN_LINKS, 5,
           writable=((SYN_POINTS, 5 * WAYPOINT_SIZE),))
    validate_graph(SYN_POINTS, syn_pos, syn_links, expected_directed=8)

    syn_writes = ((STEPS, 5 * STEP_SIZE), (FLAG_OUT, 4))
    for start, goal in ((0, 3), (3, 0), (0, 2), (2, 0), (2, 3), (1, 2)):
        want_hop, want_flag, want_dist, _ = _reference_dijkstra(syn_pos, syn_links, start, goal)
        vm.mem_write(FLAG_OUT - RAM, struct.pack(">i", 0x5A5A5A5A))
        got_hop = invoke(SHORTEST_HOP, SYN_POINTS, STEPS, FLAG_OUT, 5, start, goal, writable=syn_writes)
        got_flag = struct.unpack(">i", read_bytes(FLAG_OUT, 4))[0]
        _, step_dist, step_done = struct.unpack(">ifi", read_bytes(STEPS + goal * STEP_SIZE, STEP_SIZE))
        if got_hop != want_hop or got_flag != want_flag:
            raise ValueError(f"synthetic ({start}->{goal}): got ({got_hop}, {got_flag}), expected ({want_hop}, {want_flag})")
        if step_done != 1 or not math.isclose(step_dist, want_dist, abs_tol=1e-4):
            raise ValueError(f"synthetic ({start}->{goal}): distance {step_dist} != {want_dist}")

    # Same start/goal on synthetic graph: zero writes.
    vm.mem_write(FLAG_OUT - RAM, struct.pack(">i", 0x2468ACE0))
    if invoke(SHORTEST_HOP, SYN_POINTS, STEPS, FLAG_OUT, 5, 4, 4, writable=()) != 4:
        raise ValueError("isolated same start/goal did not return start")

    # Isolated start (node 4 has 8 NO_LINKs): hits closed == LINK_COUNT, returns 4, leaves *flag untouched.
    if invoke(SHORTEST_HOP, SYN_POINTS, STEPS, FLAG_OUT, 5, 4, 0, writable=((STEPS, 5 * STEP_SIZE),)) != 4:
        raise ValueError("isolated start did not return start")

    # 4. Confirm every required code routine executed and verified tables/guards stayed intact.
    if executed != CODE_ROUTINES:
        missing = sorted(hex(a) for a in CODE_ROUTINES - executed)
        raise ValueError(f"route routines not exercised: {missing}")
    verify(GLAD_POS, glad_pos_bytes)
    verify(GLAD_LINKS, glad_links_bytes)
    for addr in guards:
        verify(addr, GUARD)
    print("MIPS route example passed for 52 waypoints, 110 links, shortest hops, signed flags and isolated start")
