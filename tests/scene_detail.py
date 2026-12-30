"""Exercise scene detail selection and node flag updates in the locally rebuilt ELF."""
import struct

from linked import guarded_calls
from resources import GUARD, RAM, STACK

DETAIL_NESTED = 1
DETAIL_CHILDREN = 2
TYPE_MESHES = 0x3064
TYPE_GROUP = 0x5064
TYPE_SELECT = 0x5065
TYPE_BRANCH = 0x4001  # generic CHILDREN bit, neither TYPE_GROUP nor TYPE_SELECT

CAMERA_POS = 0x80113DD0       # D_80113100.camera.position (0x80113100 + 0xCD0)
TIE_DISTANCES = 0x800E324C    # D_800E324C[] = { 200.0f, -1.0f } in src/tie_flight.c

SET_NESTED = 0x800BA404
DETAIL_FLAGS = 0x800BA5C8
SET_SELECT = 0x800BA760
DETAIL_SELECT = 0x800BA834
SET_NODE_FLAGS = 0x8001193C
SET_SELECTED = 0x800114E8
GET_TYPE = 0x800114F8
GET_COUNT = 0x80011500
GET_CHILD = 0x80011508
VEC3_DIST_SQ = 0x8000F0E4
TIE_DATA = 0x8009E630         # carries the path and detail settings in src/tie_flight.c

CODE_ROUTINES = {
    SET_NESTED, DETAIL_FLAGS, SET_SELECT, DETAIL_SELECT, SET_NODE_FLAGS,
    SET_SELECTED, GET_TYPE, GET_COUNT, GET_CHILD, VEC3_DIST_SQ,
}
ROUTINES = CODE_ROUTINES | {TIE_DATA}

POINT = 0x80200100
DISTS = 0x80200200
ARENA = 0x80201000
LISTS = 0x80202000


def exercise(results, sections):
    vm, invoke, verify, executed = guarded_calls(
        results, sections, ROUTINES, "scene detail", 20000, [(TIE_DISTANCES, 8)])

    def store(addr, fmt, *values):
        vm.mem_write(addr - RAM, struct.pack(">" + fmt, *values))

    def read_u16(addr):
        return struct.unpack(">H", vm.mem_read(addr - RAM, 2))[0]

    def read_i32(addr):
        return struct.unpack(">i", vm.mem_read(addr - RAM, 4))[0]

    def expect_flags(pairs):
        for node, expected in pairs:
            actual = read_u16(node + 2)
            if actual != expected:
                raise ValueError(f"node {node:08X} flags 0x{actual:04X} != 0x{expected:04X}")

    def expect_selected(pairs):
        for node, expected in pairs:
            actual = read_i32(node + 0x14)
            if actual != expected:
                raise ValueError(f"node {node:08X} selected {actual} != {expected}")

    def expect_ret(got, want, label):
        if got != (want & 0xFFFFFFFF):
            raise ValueError(f"{label}: returned 0x{got:08X}, expected 0x{want & 0xFFFFFFFF:08X}")

    next_node = ARENA
    next_list = LISTS
    guards = []

    def guard(addr):
        vm.mem_write(addr - RAM, GUARD)
        guards.append(addr)

    def make_node(kind, *, flags=0x55AA, children=(), count=None, selected=-7):
        nonlocal next_node, next_list
        addr = next_node
        next_node += 0x48
        list_ptr = 0
        if children:
            list_ptr = next_list
            next_list += len(children) * 4 + len(GUARD)
            vm.mem_write(list_ptr - RAM, struct.pack(f">{len(children)}I", *children))
            guard(list_ptr + len(children) * 4)
        n = len(children) if count is None else count
        store(addr, "HHIIiIi", kind, flags, 0x11223344, 0x55667788, n, list_ptr, selected)
        guard(addr + 0x18)
        return addr

    def make_lod(low_byte):
        mesh = make_node(TYPE_MESHES, flags=0x3300 | low_byte)
        return make_node(TYPE_GROUP, flags=0x7700 | low_byte, children=(mesh,))

    tie_orig = bytes(vm.mem_read(TIE_DISTANCES - RAM, 8))
    guard(CAMERA_POS - len(GUARD))
    guard(CAMERA_POS + 12)
    guard(POINT - len(GUARD))
    guard(POINT + 12)
    guard(DISTS - len(GUARD))
    guard(DISTS + 20)

    # 1. Direct func_8001193C checks: low byte preserved, low byte of value
    #    shifted to high byte and sign-extended, 5th stack argument ignored and untouched.
    flag_node = make_node(TYPE_GROUP, flags=0x1234)
    for index, value, unused3, arg5, want_ret, want_flags in (
        (0x11111111, 0x0000FFFF, 0x22222222, 0xDEADBEEF, -0x100, 0xFF34),
        (0x33333333, 0x00000000, 0x44444444, 0xCAFEBABE, 0x0000, 0x0034),
        (0x00000001, 0x1234567F, 0x00000002, 0x55AA55AA, 0x7F00, 0x7F34),
        (0x00000003, 0x76543280, 0x00000004, 0x13579BDF, -0x8000, 0x8034),
        (0x00000005, 0x00000100, 0x00000006, 0x2468ACE0, 0x0000, 0x0034),
    ):
        got = invoke(SET_NODE_FLAGS, flag_node, index, value, unused3, arg5,
                     writable=((flag_node + 2, 2),))
        expect_ret(got, want_ret, f"func_8001193C(value=0x{value:X})")
        expect_flags(((flag_node, want_flags),))
        verify(STACK + 0x10, struct.pack(">I", arg5))

    # 2. func_800BA404: trailing LOD suffix detection, recursion through non-LOD
    #    prefix children, non-qualifying siblings, out-of-range level, and no-op edges.
    leaf_mesh = make_node(TYPE_MESHES, flags=0x4401)
    empty_group = make_node(TYPE_GROUP, flags=0x4402, count=0)
    neg_group = make_node(TYPE_GROUP, flags=0x4403, count=-2)
    only_lod = make_lod(0x0A)
    single_holder = make_node(TYPE_GROUP, flags=0x4404, children=(only_lod,))
    deep_lods = [make_lod(0x11), make_lod(0x22), make_lod(0x33)]
    sub_branch = make_node(TYPE_BRANCH, flags=0x4405, children=(single_holder, *deep_lods))
    two_mesh_group = make_node(TYPE_GROUP, flags=0x4406, children=(leaf_mesh, leaf_mesh))
    top_lods = [make_lod(0x44), make_lod(0x55)]
    nested_root = make_node(
        TYPE_GROUP, flags=0x4407,
        children=(leaf_mesh, sub_branch, two_mesh_group, *top_lods),
    )
    wrong_inner = make_node(TYPE_GROUP, flags=0x4408, children=(empty_group,))
    wrong_kind = make_node(TYPE_SELECT, flags=0x4409, children=(leaf_mesh,))
    bad_suffix = make_node(TYPE_GROUP, flags=0x440A, children=(wrong_inner, wrong_kind))

    for edge in (0, leaf_mesh, empty_group, neg_group, single_holder, bad_suffix):
        invoke(SET_NESTED, edge, 0, writable=())
    expect_flags(((only_lod, 0x770A), (wrong_inner, 0x4408), (wrong_kind, 0x4409)))

    all_lod_writes = tuple((n + 2, 2) for n in (*top_lods, *deep_lods))
    deep_lod_writes = tuple((n + 2, 2) for n in deep_lods)

    invoke(SET_NESTED, nested_root, 0, writable=all_lod_writes)
    expect_flags((
        (top_lods[0], 0xFF44), (top_lods[1], 0x0055),
        (deep_lods[0], 0xFF11), (deep_lods[1], 0x0022), (deep_lods[2], 0x0033),
        (only_lod, 0x770A), (two_mesh_group, 0x4406),
    ))
    invoke(SET_NESTED, nested_root, 1, writable=all_lod_writes)
    expect_flags((
        (top_lods[0], 0x0044), (top_lods[1], 0xFF55),
        (deep_lods[0], 0x0011), (deep_lods[1], 0xFF22), (deep_lods[2], 0x0033),
    ))
    # level=2 is >= root's 2-level suffix (left untouched) but < sub_branch's 3-level suffix.
    invoke(SET_NESTED, nested_root, 2, writable=deep_lod_writes)
    expect_flags((
        (top_lods[0], 0x0044), (top_lods[1], 0xFF55),
        (deep_lods[0], 0x0011), (deep_lods[1], 0x0022), (deep_lods[2], 0xFF33),
    ))

    # 3. func_800BA5C8: early returns, threshold < vs == vs >, 0.0 threshold,
    #    sentinel, flags precedence, DETAIL_CHILDREN clamp, and verified D_800E324C.
    store(CAMERA_POS, "3f", 1.0, 2.0, 3.0)
    flat_children = [make_node(TYPE_MESHES, flags=0x8861), make_node(TYPE_MESHES, flags=0x8862)]
    flat_parent = make_node(TYPE_GROUP, flags=0x8860, children=flat_children)
    flat_writes = tuple((n + 2, 2) for n in flat_children)

    store(POINT, "3f", 1.0, 2.0, 3.0)
    expect_ret(invoke(DETAIL_FLAGS, POINT, flat_parent, 0, DETAIL_CHILDREN, writable=()),
               -1, "func_800BA5C8(null distances)")
    store(DISTS, "3f", -1.0, 10.0, -1.0)
    expect_ret(invoke(DETAIL_FLAGS, POINT, flat_parent, DISTS, DETAIL_CHILDREN, writable=()),
               -1, "func_800BA5C8(negative first distance)")
    store(DISTS, "3f", -0.25, 10.0, -1.0)
    expect_ret(invoke(DETAIL_FLAGS, POINT, flat_parent, DISTS, DETAIL_NESTED, writable=()),
               -1, "func_800BA5C8(negative fractional distance)")

    # Trailing 1.0f after -1.0f sentinel must never be consumed.
    store(DISTS, "4f", 10.0, 20.0, -1.0, 1.0)
    for pt, want_lvl, label in (
        ((1.0, 2.0, 3.0), 0, "dist=0"),
        ((10.5, 2.0, 3.0), 0, "dist=9.5<10"),
        ((7.0, 10.0, 3.0), 0, "dist=10==10"),
        ((11.5, 2.0, 3.0), 1, "dist=10.5>10"),
        ((1.0, 2.0, 23.0), 1, "dist=20==20"),
        ((1.0, 2.0, 23.5), 2, "dist=20.5>20 sentinel"),
    ):
        store(POINT, "3f", *pt)
        expect_ret(invoke(DETAIL_FLAGS, POINT, flat_parent, DISTS, 0, writable=()),
                   want_lvl, f"func_800BA5C8(flags=0, {label})")
    expect_flags(((flat_children[0], 0x8861), (flat_children[1], 0x8862)))

    # Non-negative 0.0f threshold stays at 0 on exact equality and advances above 0.
    store(DISTS, "3f", 0.0, 10.0, -1.0)
    store(POINT, "3f", 1.0, 2.0, 3.0)
    expect_ret(invoke(DETAIL_FLAGS, POINT, 0, DISTS, DETAIL_CHILDREN, writable=()),
               0, "func_800BA5C8(0.0 threshold equality)")
    store(POINT, "3f", 2.0, 2.0, 3.0)
    expect_ret(invoke(DETAIL_FLAGS, POINT, 0, DISTS, DETAIL_CHILDREN, writable=()),
               1, "func_800BA5C8(0.0 threshold above)")

    # DETAIL_CHILDREN: non-CHILDREN, empty group clamp to -1, normal and clamped selection.
    store(DISTS, "4f", 10.0, 20.0, -1.0, 1.0)
    store(POINT, "3f", 1.0, 2.0, 23.5)  # level 2
    expect_ret(invoke(DETAIL_FLAGS, POINT, 0, DISTS, DETAIL_CHILDREN, writable=()),
               2, "func_800BA5C8(null node unclamped)")
    expect_ret(invoke(DETAIL_FLAGS, POINT, leaf_mesh, DISTS, DETAIL_CHILDREN, writable=()),
               2, "func_800BA5C8(non-CHILDREN unclamped)")
    expect_ret(invoke(DETAIL_FLAGS, POINT, empty_group, DISTS, DETAIL_CHILDREN, writable=()),
               -1, "func_800BA5C8(count=0 clamped to -1)")
    expect_ret(invoke(DETAIL_FLAGS, POINT, flat_parent, DISTS, DETAIL_CHILDREN, writable=flat_writes),
               1, "func_800BA5C8(DETAIL_CHILDREN clamped to count-1)")
    expect_flags(((flat_children[0], 0x0061), (flat_children[1], 0xFF62)))

    # DETAIL_NESTED alone updates nested LOD suffixes; DETAIL_NESTED | DETAIL_CHILDREN prefers nested.
    store(POINT, "3f", 1.0, 2.0, 3.0)  # level 0
    expect_ret(invoke(DETAIL_FLAGS, POINT, nested_root, DISTS,
                      DETAIL_NESTED, writable=all_lod_writes),
               0, "func_800BA5C8(DETAIL_NESTED level 0)")
    expect_flags((
        (top_lods[0], 0xFF44), (top_lods[1], 0x0055),
        (deep_lods[0], 0xFF11), (deep_lods[1], 0x0022), (deep_lods[2], 0x0033),
    ))
    store(POINT, "3f", 1.0, 2.0, 23.5)  # level 2
    expect_ret(invoke(DETAIL_FLAGS, POINT, nested_root, DISTS,
                      DETAIL_NESTED | DETAIL_CHILDREN, writable=deep_lod_writes),
               2, "func_800BA5C8(DETAIL_NESTED|DETAIL_CHILDREN)")
    expect_flags(((top_lods[0], 0xFF44), (top_lods[1], 0x0055), (deep_lods[2], 0xFF33)))

    # Verified D_800E324C = { 200.0f, -1.0f } from src/tie_flight.c (120^2 + 128^2 + 96^2 = 200^2).
    for pt, want_lvl, want_f0, want_f1, label in (
        ((121.0, 130.0, 98.0), 0, 0xFF61, 0x0062, "tie D_800E324C below 200"),
        ((121.0, 130.0, 99.0), 0, 0xFF61, 0x0062, "tie D_800E324C equal 200"),
        ((122.0, 130.0, 99.0), 1, 0x0061, 0xFF62, "tie D_800E324C above 200"),
    ):
        store(POINT, "3f", *pt)
        expect_ret(invoke(DETAIL_FLAGS, POINT, flat_parent, TIE_DISTANCES,
                          DETAIL_CHILDREN, writable=flat_writes),
                   want_lvl, label)
        expect_flags(((flat_children[0], want_f0), (flat_children[1], want_f1)))

    # 4. func_800BA760 and func_800BA834: selector clamping, unclamped level
    #    forwarding to selected child only, group broadcast, null children, and D_800E324C.
    empty_sel = make_node(TYPE_SELECT, count=0, selected=51)
    neg_sel = make_node(TYPE_SELECT, count=-1, selected=52)
    branch0_sel = make_node(TYPE_SELECT, children=(0, 0), selected=77)
    branch1_sel = make_node(TYPE_SELECT, children=(0, 0, 0, 0), selected=88)
    outer_sel = make_node(TYPE_SELECT, children=(branch0_sel, branch1_sel), selected=66)
    side_sel = make_node(TYPE_SELECT, children=(leaf_mesh, 0, 0), selected=99)
    mid_group = make_node(TYPE_GROUP, children=(side_sel,), selected=43)
    sel_root = make_node(TYPE_GROUP, children=(outer_sel, mid_group), selected=44)

    for edge in (0, leaf_mesh, empty_sel, neg_sel):
        invoke(SET_SELECT, edge, 1, writable=())
    expect_selected(((empty_sel, 51), (neg_sel, 52)))

    w_b0 = ((outer_sel + 0x14, 4), (branch0_sel + 0x14, 4), (side_sel + 0x14, 4))
    w_b1 = ((outer_sel + 0x14, 4), (branch1_sel + 0x14, 4), (side_sel + 0x14, 4))

    invoke(SET_SELECT, sel_root, 0, writable=w_b0)
    expect_selected(((sel_root, 44), (outer_sel, 0), (branch0_sel, 0), (branch1_sel, 88), (side_sel, 0)))

    invoke(SET_SELECT, sel_root, 2, writable=w_b1)
    expect_selected(((outer_sel, 1), (branch0_sel, 0), (branch1_sel, 2), (side_sel, 2)))

    invoke(SET_SELECT, sel_root, 5, writable=w_b1)
    expect_selected(((outer_sel, 1), (branch0_sel, 0), (branch1_sel, 3), (side_sel, 2)))

    # func_800BA834 early returns, null node, threshold equality, unclamped return, and D_800E324C.
    expect_ret(invoke(DETAIL_SELECT, POINT, sel_root, 0, writable=()),
               -1, "func_800BA834(null distances)")
    store(DISTS, "2f", -1.0, 10.0)
    expect_ret(invoke(DETAIL_SELECT, POINT, sel_root, DISTS, writable=()),
               -1, "func_800BA834(negative first distance)")
    store(DISTS, "4f", 10.0, 20.0, -1.0, 1.0)
    store(POINT, "3f", 1.0, 2.0, 23.5)
    expect_ret(invoke(DETAIL_SELECT, POINT, 0, DISTS, writable=()),
               2, "func_800BA834(null node)")

    store(POINT, "3f", 7.0, 10.0, 3.0)  # d == 10
    expect_ret(invoke(DETAIL_SELECT, POINT, sel_root, DISTS, writable=w_b0),
               0, "func_800BA834(d==10)")
    expect_selected(((outer_sel, 0), (branch0_sel, 0), (branch1_sel, 3), (side_sel, 0)))

    store(POINT, "3f", 1.0, 2.0, 23.0)  # d == 20
    expect_ret(invoke(DETAIL_SELECT, POINT, sel_root, DISTS, writable=w_b1),
               1, "func_800BA834(d==20)")
    expect_selected(((outer_sel, 1), (branch0_sel, 0), (branch1_sel, 1), (side_sel, 1)))

    store(POINT, "3f", 1.0, 2.0, 23.5)  # d > 20 -> returns unclamped 2 while outer_sel clamps to 1
    expect_ret(invoke(DETAIL_SELECT, POINT, sel_root, DISTS, writable=w_b1),
               2, "func_800BA834(d>20 unclamped return)")
    expect_selected(((outer_sel, 1), (branch0_sel, 0), (branch1_sel, 2), (side_sel, 2)))

    store(POINT, "3f", 121.0, 130.0, 99.0)  # d == 200 against verified D_800E324C
    expect_ret(invoke(DETAIL_SELECT, POINT, sel_root, TIE_DISTANCES, writable=w_b0),
               0, "func_800BA834(tie D_800E324C equal 200)")
    expect_selected(((outer_sel, 0), (branch0_sel, 0), (side_sel, 0)))

    store(POINT, "3f", 122.0, 130.0, 99.0)  # d > 200 against verified D_800E324C
    expect_ret(invoke(DETAIL_SELECT, POINT, sel_root, TIE_DISTANCES, writable=w_b1),
               1, "func_800BA834(tie D_800E324C above 200)")
    expect_selected(((outer_sel, 1), (branch1_sel, 1), (side_sel, 1)))

    # 5. Confirm every required routine actually executed and all guards/data stayed intact.
    if executed != CODE_ROUTINES:
        missing = sorted(hex(a) for a in CODE_ROUTINES - executed)
        raise ValueError(f"scene detail routines not exercised: {missing}")
    verify(TIE_DISTANCES, tie_orig)
    for addr in guards:
        verify(addr, GUARD)
    print("MIPS scene detail example passed for flags, recursion, thresholds, clamping, selectors and D_800E324C")
