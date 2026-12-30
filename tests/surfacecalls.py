"""Exercise surface setup list selection in func_800BC6D0 (src/render_frame.c)."""
import struct

from linked import CallBuffers, guarded_calls

DRAW_NODE, GET_TYPE, GET_COUNT, GET_CHILD = 0x800BC6D0, 0x800114F8, 0x80011500, 0x80011508
ROUTINES = {DRAW_NODE, GET_TYPE, GET_COUNT, GET_CHILD}

# Globals read or written by func_800BC6D0 on NODE_MESHES / NODE_GROUP / NODE_CHOICE.
PLAIN_MODE, NO_TEXTURES, NO_LIGHTING, NO_FOG = 0x800D1390, 0x800D5B4C, 0x800D5B50, 0x800D5B54
SETUP_FLAG, SETUP_TABLE, FOG_RANGE = 0x800D5BFC, 0x800E8E30, 0x800E8F5C
NO_TEX_LIST, SCALE_MATRIX, SCALE_PUSHED, MATRIX_DEPTH = 0x800E9010, 0x800E9078, 0x800E90B8, 0x800E90BC
FRAME_NUM, DL_CURSOR, GEO_CACHE, TEX_CACHE = 0x80190080, 0x801945F8, 0x8019460C, 0x80194614

SETUP_ROWS, SETUP_COLS = 14, 4
SETUP_TABLE_BYTES = SETUP_ROWS * SETUP_COLS * 4
SETUP_LISTS_START = 0x800E7FB0

NODE_MESHES, NODE_GROUP, NODE_CHOICE = 0x3064, 0x5064, 0x5065
NODE_VISIBLE, NODE_STARTS_PUSHED, NODE_ENDS_PUSHED, NODE_KEEP_LIST, NODE_SORTED = 0x0100, 0x80, 0x40, 0x20, 0x10

SURF_SCROLLS, SURF_LIT, SURF_FOG, SURF_SMOOTH = 0x01, 0x02, 0x04, 0x08
SURF_TWO_SIDED, SURF_TEXGEN, SURF_TEXGEN_LIN, SURF_COLOR, SURF_COLOR_TEX = 0x10, 0x20, 0x40, 0x80, 0x100

G_ZBUFFER, G_SHADE, G_SHADING_SMOOTH, G_CULL_FRONT, G_CULL_BACK = 0x1, 0x4, 0x200, 0x1000, 0x2000
G_FOG, G_LIGHTING, G_TEXTURE_GEN, G_TEXTURE_GEN_LINEAR = 0x10000, 0x20000, 0x40000, 0x80000
ALL_GEO = (G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH | G_CULL_FRONT | G_CULL_BACK |
           G_FOG | G_LIGHTING | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR)
BASE_GEO = G_CULL_BACK | G_SHADING_SMOOTH | G_SHADE | G_ZBUFFER
PLAIN_RENDER_MODE = (1 << 22) | (1 << 20) | 0x4000 | 0x200 | 0x40

# Independent Fast3D combiner mux tuples: ((a0,b0,c0,d0), (aa0,ab0,ac0,ad0), cycle1...).
COMBINE_PLAIN = ("SETCOMBINE", (15, 15, 31, 3), (7, 7, 7, 3), (15, 15, 31, 3), (7, 7, 7, 3))
COMBINE_COLOR = ("SETCOMBINE", (15, 15, 31, 3), (1, 7, 3, 7), (15, 15, 31, 3), (1, 7, 3, 7))
COMBINE_PRODUCT = ("SETCOMBINE", (1, 15, 3, 7), (1, 7, 3, 7), (1, 15, 3, 7), (1, 7, 3, 7))


def decode_gfx(w0, w1):
    """Independently decode one 64-bit Fast3D display command by opcode and fields."""
    op = (w0 >> 24) & 0xFF
    if op == 0x01:
        return ("MTX", (w0 >> 16) & 0xFF, w0 & 0xFFFF, w1)
    if op == 0x04:
        return ("VTX", (w0 >> 16) & 0xFF, (w0 >> 9) & 0x7F, (w0 & 0x1FF) + 1, w1)
    if op == 0x06 and ((w0 >> 16) & 0xFF) in (0, 1) and (w0 & 0xFFFF) == 0:
        return ("DL_BRANCH" if ((w0 >> 16) & 0xFF) == 1 else "DL_CALL", w1)
    if op == 0xB6 and (w0 & 0xFFFFFF) == 0:
        return ("CLEAR_GEO", w1)
    if op == 0xB7 and (w0 & 0xFFFFFF) == 0:
        return ("SET_GEO", w1)
    if op == 0xB8 and w0 == 0xB8000000 and w1 == 0:
        return ("ENDDL",)
    if op == 0xB9 and ((w0 >> 16) & 0xFF) == 0:
        return ("OTHERMODE_L", (w0 >> 8) & 0xFF, w0 & 0xFF, w1)
    if op == 0xBD and w0 == 0xBD000000 and w1 == 0:
        return ("POPMTX",)
    if op == 0xBE and w0 == 0xBE000000 and w1 % 40 == 0:
        return ("CULLDL", 0, w1 // 40)
    if op == 0xE7 and w0 == 0xE7000000 and w1 == 0:
        return ("PIPESYNC",)
    if op == 0xF2 and ((w1 >> 24) & 0xFF) == 0:
        return ("SETTILESIZE", 0, (w0 >> 12) & 0xFFF, w0 & 0xFFF, (w1 >> 12) & 0xFFF, w1 & 0xFFF)
    if op == 0xFA and (w0 & 0xFFFFFF) == 0:
        return ("SETPRIMCOLOR", (w1 >> 24) & 0xFF, (w1 >> 16) & 0xFF, (w1 >> 8) & 0xFF, w1 & 0xFF)
    if op == 0xFC:
        c0 = ((w0 >> 20) & 0xF, (w1 >> 28) & 0xF, (w0 >> 15) & 0x1F, (w1 >> 15) & 0x7)
        a0 = ((w0 >> 12) & 0x7, (w1 >> 12) & 0x7, (w0 >> 9) & 0x7, (w1 >> 9) & 0x7)
        c1 = ((w0 >> 5) & 0xF, (w1 >> 24) & 0xF, w0 & 0x1F, (w1 >> 6) & 0x7)
        a1 = ((w1 >> 21) & 0x7, (w1 >> 3) & 0x7, (w1 >> 18) & 0x7, w1 & 0x7)
        return ("SETCOMBINE", c0, a0, c1, a1)
    raise ValueError(f"unexpected GBI command: w0={w0:08X} w1={w1:08X}")


def _geo(mode):
    return [("PIPESYNC",), ("SET_GEO", mode & ALL_GEO), ("CLEAR_GEO", (~mode) & ALL_GEO)]


def _plain(setup_ptr, unk20, depth):
    rgba = (255, 255, 0, 255) if unk20 == 0 else (0, 255, 0, 255 if depth >= 2 else 128 if depth > 0 else 64)
    return [("DL_CALL", setup_ptr), ("DL_CALL", NO_TEX_LIST), COMBINE_PLAIN,
            ("SETPRIMCOLOR", *rgba), ("OTHERMODE_L", 3, 29, PLAIN_RENDER_MODE)]


def _sublist(dl_start, body):
    return [("DL_CALL", dl_start + 16), ("DL_BRANCH", dl_start + (len(body) + 3) * 8), *body, ("ENDDL",)]


def _vtx_cull(corners, push_scale=False):
    head = [("MTX", 0x04, 0x40, SCALE_MATRIX)] if push_scale else []
    return [*head, ("VTX", 0, 8, 128, corners), ("CULLDL", 0, 8)]


def material_rows(mem):
    """Check all four addresses per kind, including duplicate but separate lists."""
    sizes = (5, 8, 8, 9, 9, 9, 8, 8, 8, 8, 8, 10, 10, 8)
    rows = []
    address = SETUP_LISTS_START
    for kind, size in enumerate(sizes):
        pointers = mem.load(SETUP_TABLE + 16 * kind, "4I")
        for column, ptr in enumerate(pointers):
            if ptr != address:
                raise ValueError(f"material {kind} column {column} points to {ptr:08X}, expected {address:08X}")
            commands = list(struct.iter_unpack(">II", mem.read(address, 8 * size)))
            if decode_gfx(*commands[0]) != ("PIPESYNC",) or decode_gfx(*commands[-1]) != ("ENDDL",):
                raise ValueError(f"material {kind} has invalid boundaries")
            # Only kinds 3 through 5 always mix mip levels. Kind 2 uses
            # one cycle even in the fog columns.
            two_cycles = kind in (3, 4, 5) or (kind != 2 and column % 2 == 1)
            cycle, value = commands[1]
            if cycle >> 24 != 0xBA or (cycle >> 8 & 255, cycle & 255, value) != (20, 2, int(two_cycles) << 20):
                raise ValueError(f"unexpected cycle count for material {kind} column {column}")
            if decode_gfx(*commands[2])[0] != "SETCOMBINE" or decode_gfx(*commands[3])[:3] != ("OTHERMODE_L", 3, 29):
                raise ValueError(f"missing combiner or blender for material {kind}")
            address += 8 * size
        rows.append(pointers)
    if address != SETUP_TABLE or len(rows) != SETUP_ROWS:
        raise ValueError("material lists do not end at their pointer table")
    return rows


def exercise(results, sections):
    """Pass synthetic nodes to the compiled drawing code and decode its commands."""
    tables = ((SETUP_LISTS_START, SETUP_TABLE + SETUP_TABLE_BYTES - SETUP_LISTS_START),)
    vm, invoke, verify, executed = guarded_calls(results, sections, ROUTINES, "surface calls", 100000, tables)
    mem = CallBuffers(vm)
    alloc, store, load = mem.alloc, mem.store, mem.load
    table = material_rows(mem)
    table_snapshot = mem.read(SETUP_TABLE, SETUP_TABLE_BYTES)
    dl_buf = alloc(0x1000)

    def make_tex(kind, load_ptr, width=64, height=32):
        addr = alloc(0x0C)
        store(addr, "4hI", width, height, kind, 0, load_ptr)
        return addr

    def make_surf(flags, tex_ptr, s=0, t=0):
        addr = alloc(0x0C)
        store(addr, "IhhI", flags, s, t, tex_ptr)
        return addr

    def make_part(surf_ptr, list_ptr, unk20=0):
        addr = alloc(0x2C)
        store(addr + 0x20, "iII", unk20, surf_ptr, list_ptr)
        return addr

    def make_node(kind, items, tail, *, flags=NODE_VISIBLE, frame=-1, signed_tail=False):
        arr = alloc(len(items) * 4) if items else 0
        if items:
            store(arr, f"{len(items)}I", *items)
        addr = alloc(0x18)
        store(addr, "HHiIiI" + ("i" if signed_tail else "I"), kind, flags, frame, 0, len(items), arr, tail)
        return addr

    def set_globals(*, plain=0, no_tex=0, no_lit=0, no_fog=0, setup_flag=1, fog_range=10,
                    scale_pushed=0, depth=0, frame=1, geo_cache=-1, tex_cache=0xFFFFFFFF):
        for addr, fmt, val in (
            (PLAIN_MODE, "h", plain), (NO_TEXTURES, "B", no_tex), (NO_LIGHTING, "B", no_lit),
            (NO_FOG, "B", no_fog), (SETUP_FLAG, "i", setup_flag), (FOG_RANGE, "h", fog_range),
            (SCALE_PUSHED, "h", scale_pushed), (MATRIX_DEPTH, "h", depth), (FRAME_NUM, "i", frame),
            (DL_CURSOR, "I", dl_buf), (GEO_CACHE, "i", geo_cache), (TEX_CACHE, "I", tex_cache),
        ):
            store(addr, fmt, val)

    def run_draw(label, node, expected_cmds, *, written_nodes=(), writes_scale=True, writes_tex=True):
        expected_bytes = len(expected_cmds) * 8
        writable = [*((n + 2, 10) for n in written_nodes)]
        if expected_cmds:
            writable.extend(((dl_buf, expected_bytes), (DL_CURSOR, 4)))
        if expected_cmds or written_nodes:
            writable.append((GEO_CACHE, 4))
        if writes_tex:
            writable.append((TEX_CACHE, 4))
        if writes_scale:
            writable.append((SCALE_PUSHED, 2))
        invoke(DRAW_NODE, node, writable=tuple(writable))
        cursor, = load(DL_CURSOR, "I")
        if cursor != dl_buf + expected_bytes:
            raise ValueError(f"{label}: cursor 0x{cursor:08X} != 0x{dl_buf + expected_bytes:08X}")
        raw = mem.read(dl_buf, expected_bytes)
        got = [decode_gfx(*struct.unpack_from(">II", raw, i * 8)) for i in range(len(expected_cmds))]
        if got != expected_cmds:
            idx = next((i for i, (a, b) in enumerate(zip(got, expected_cmds)) if a != b), len(got))
            raise ValueError(f"{label}: cmd[{idx}] got {got[idx]} != expected {expected_cmds[idx]}")

    # 1. Early exits (null, invisible) and empty NODE_MESHES.
    set_globals(frame=1)
    run_draw("null node", 0, [], writes_scale=False, writes_tex=False)
    invis_mesh = make_node(NODE_MESHES, [], 0x802C0000, flags=0x00FF)
    run_draw("invisible node", invis_mesh, [], writes_scale=False, writes_tex=False)

    empty_mesh = make_node(NODE_MESHES, [], 0x802C0080)
    set_globals(frame=2, scale_pushed=0, geo_cache=0x1234, tex_cache=0x802E0000)
    run_draw("empty mesh", empty_mesh, _sublist(dl_buf, _vtx_cull(0x802C0080, True)), written_nodes=(empty_mesh,))
    if load(empty_mesh + 2, "HiI") != (NODE_VISIBLE | NODE_ENDS_PUSHED, 2, dl_buf + 16):
        raise ValueError("empty mesh header fields mismatch")
    if load(SCALE_PUSHED, "h") != (1,) or load(GEO_CACHE, "i") != (-1,) or load(TEX_CACHE, "I") != (0xFFFFFFFF,):
        raise ValueError("empty mesh post-state mismatch")

    # 2. All 56 entries of D_800E8E30[14][4]: columns 0 & 1 (D_800D5BFC=1), then 2 & 3 (D_800D5BFC=0).
    all_parts = [
        make_part(make_surf(SURF_SMOOTH | (SURF_FOG if fog else 0),
                            make_tex(row, 0x802E0000 + (row * 2 + fog) * 0x10)),
                  0x802D0000 + (row * 2 + fog) * 0x10)
        for row in range(SETUP_ROWS) for fog in (0, 1)
    ]
    grid_mesh = make_node(NODE_MESHES, all_parts, 0x802C0100)
    for setup_flag, scale_pushed, frame in ((1, 0, 3), (0, 1, 4)):
        col_base = 0 if setup_flag else 2
        body = _vtx_cull(0x802C0100, push_scale=not scale_pushed)
        for row in range(SETUP_ROWS):
            for fog in (0, 1):
                body.extend([*_geo(BASE_GEO | (G_FOG if fog else 0)),
                             ("DL_CALL", table[row][col_base + fog]),
                             ("DL_CALL", 0x802E0000 + (row * 2 + fog) * 0x10),
                             ("DL_CALL", 0x802D0000 + (row * 2 + fog) * 0x10)])
        set_globals(frame=frame, setup_flag=setup_flag, scale_pushed=scale_pushed)
        run_draw(f"all 14 rows cols {col_base}/{col_base + 1}", grid_mesh,
                 _sublist(dl_buf, body), written_nodes=(grid_mesh,), writes_scale=not scale_pushed)
        if load(grid_mesh + 2, "H") != (NODE_VISIBLE | NODE_ENDS_PUSHED | (NODE_STARTS_PUSHED if scale_pushed else 0),):
            raise ValueError(f"grid mesh flags mismatch for setup_flag={setup_flag}")

    # 3. BFC transitions (SURFACE_TWO_SIDED), unchanged-mode elision, and global mode overrides.
    tex_bfc = make_tex(1, 0x802E1000)
    bfc_mesh = make_node(NODE_MESHES, [
        make_part(make_surf(SURF_SMOOTH | SURF_LIT, tex_bfc), 0x802D1000),
        make_part(make_surf(SURF_SMOOTH | SURF_LIT, tex_bfc), 0x802D1010),
        make_part(make_surf(SURF_SMOOTH | SURF_LIT | SURF_TWO_SIDED, tex_bfc), 0x802D1020),
        make_part(make_surf(SURF_SMOOTH | SURF_LIT | SURF_TWO_SIDED, tex_bfc), 0x802D1030),
        make_part(make_surf(SURF_TEXGEN | SURF_TEXGEN_LIN, tex_bfc), 0x802D1040),
    ], 0x802C0200)
    bfc_body = [
        *_vtx_cull(0x802C0200, True),
        *_geo(BASE_GEO | G_LIGHTING), ("DL_CALL", table[1][0]), ("DL_CALL", 0x802E1000), ("DL_CALL", 0x802D1000),
        ("PIPESYNC",), ("DL_CALL", 0x802D1010),
        *_geo((BASE_GEO | G_LIGHTING) & ~G_CULL_BACK), ("PIPESYNC",), ("DL_CALL", 0x802D1020),
        ("PIPESYNC",), ("DL_CALL", 0x802D1030),
        *_geo((BASE_GEO & ~G_SHADING_SMOOTH) | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR),
        ("PIPESYNC",), ("DL_CALL", 0x802D1040),
    ]
    set_globals(frame=5, setup_flag=1, scale_pushed=0)
    run_draw("bfc transitions", bfc_mesh, _sublist(dl_buf, bfc_body), written_nodes=(bfc_mesh,))

    ovr_mesh = make_node(NODE_MESHES, [make_part(make_surf(SURF_FOG | SURF_LIT | SURF_SMOOTH, tex_bfc), 0x802D1050)],
                         0x802C0280)
    for idx, (label, no_fog, fog_range, no_lit, mode, col) in enumerate((
        ("no_fog global", 1, 10, 0, BASE_GEO | G_LIGHTING, 0),
        ("fog_range zero", 0, 0, 0, BASE_GEO | G_LIGHTING, 0),
        ("fog_range negative", 0, -5, 0, BASE_GEO | G_LIGHTING, 0),
        ("no_lit global", 0, 10, 1, BASE_GEO | G_FOG, 1),
    ), start=6):
        body = [*_vtx_cull(0x802C0280), *_geo(mode),
                ("DL_CALL", table[1][col]), ("DL_CALL", 0x802E1000), ("DL_CALL", 0x802D1050)]
        set_globals(frame=idx, no_fog=no_fog, fog_range=fog_range, no_lit=no_lit, setup_flag=1, scale_pushed=1)
        run_draw(label, ovr_mesh, _sublist(dl_buf, body), written_nodes=(ovr_mesh,), writes_scale=False)

    # 4. Texture transitions vs PIPESYNC cache, SURFACE_SCROLLS, SURFACE_COLOR, and null part->list.
    tex_a, tex_b, tex_c = make_tex(3, 0x802E2000, 64, 32), make_tex(5, 0x802E2010), make_tex(6, 0x802E2020)
    tex_mesh = make_node(NODE_MESHES, [
        make_part(make_surf(SURF_SMOOTH | SURF_SCROLLS, tex_a, s=12, t=20), 0x802D2000),
        make_part(make_surf(SURF_SMOOTH, tex_a), 0x802D2010),
        make_part(make_surf(SURF_SMOOTH | SURF_SCROLLS, tex_a, s=4, t=8), 0x802D2020),
        make_part(make_surf(SURF_SMOOTH | SURF_COLOR, tex_b, s=-0x5534, t=-0x7F01), 0x802D2030),
        make_part(make_surf(SURF_SMOOTH | SURF_COLOR | SURF_COLOR_TEX, tex_c, s=0x1122, t=0x3344), 0),
        make_part(make_surf(SURF_SMOOTH, tex_a), 0x802D2050),
    ], 0x802C0300)
    tex_body = [
        *_vtx_cull(0x802C0300), *_geo(BASE_GEO),
        ("DL_CALL", table[3][2]), ("DL_CALL", 0x802E2000), ("SETTILESIZE", 0, 12, 20, 76, 52), ("DL_CALL", 0x802D2000),
        ("PIPESYNC",), ("DL_CALL", 0x802D2010),
        ("PIPESYNC",), ("SETTILESIZE", 0, 4, 8, 68, 40), ("DL_CALL", 0x802D2020),
        ("DL_CALL", table[5][2]), ("DL_CALL", 0x802E2010), COMBINE_COLOR,
        ("SETPRIMCOLOR", 0xAA, 0xCC, 0x80, 0xFF), ("DL_CALL", 0x802D2030),
        ("DL_CALL", table[6][2]), ("DL_CALL", 0x802E2020), COMBINE_PRODUCT, ("SETPRIMCOLOR", 0x11, 0x22, 0x33, 0x44),
        ("DL_CALL", table[3][2]), ("DL_CALL", 0x802E2000), ("DL_CALL", 0x802D2050),
    ]
    set_globals(frame=10, setup_flag=0, scale_pushed=1)
    run_draw("texture transitions", tex_mesh, _sublist(dl_buf, tex_body), written_nodes=(tex_mesh,), writes_scale=False)
    if load(TEX_CACHE, "I") != (tex_a,):
        raise ValueError("texture cache did not track final texture")

    # 5. Row 0 fallbacks (null surface/texture/load, D_800D5B4C) and D_800D1390 plain-color mode.
    tex_noload = make_tex(9, 0)
    fb_mesh = make_node(NODE_MESHES, [
        make_part(0, 0x802D3000),
        make_part(make_surf(SURF_SMOOTH | SURF_FOG, 0), 0x802D3010),
        make_part(make_surf(SURF_SMOOTH | SURF_FOG, tex_noload), 0x802D3020),
        make_part(make_surf(SURF_SMOOTH | SURF_FOG, tex_noload), 0x802D3030),
    ], 0x802C0400)
    fb_body = [
        *_vtx_cull(0x802C0400),
        *_geo(BASE_GEO), ("DL_CALL", table[0][2]), ("DL_CALL", NO_TEX_LIST), ("DL_CALL", 0x802D3000),
        *_geo(BASE_GEO | G_FOG), ("DL_CALL", table[0][3]), ("DL_CALL", NO_TEX_LIST), ("DL_CALL", 0x802D3010),
        ("DL_CALL", table[0][3]), ("DL_CALL", NO_TEX_LIST), ("DL_CALL", 0x802D3020),
        ("PIPESYNC",), ("DL_CALL", 0x802D3030),
    ]
    set_globals(frame=11, setup_flag=0, scale_pushed=1)
    run_draw("row 0 fallbacks", fb_mesh, _sublist(dl_buf, fb_body), written_nodes=(fb_mesh,), writes_scale=False)
    if load(TEX_CACHE, "I") != (tex_noload,):
        raise ValueError("tex_noload fallback did not update D_80194614")

    notex_mesh = make_node(NODE_MESHES, [
        make_part(make_surf(SURF_SMOOTH | SURF_FOG | SURF_SCROLLS, tex_a, s=2, t=3), 0x802D3040),
    ], 0x802C0480)
    set_globals(frame=12, no_tex=1, setup_flag=1, scale_pushed=1)
    run_draw("D_800D5B4C no textures", notex_mesh, _sublist(dl_buf, [
        *_vtx_cull(0x802C0480), *_geo(BASE_GEO | G_FOG),
        ("DL_CALL", table[0][1]), ("DL_CALL", NO_TEX_LIST), ("DL_CALL", 0x802D3040),
    ]), written_nodes=(notex_mesh,), writes_scale=False)
    if load(TEX_CACHE, "I") != (0xFFFFFFFF,):
        raise ValueError("D_800D5B4C != 0 should leave D_80194614 reset")

    plain_mesh = make_node(NODE_MESHES, [
        make_part(make_surf(SURF_SMOOTH | SURF_FOG | SURF_SCROLLS, make_tex(2, 0x802E3000), s=5, t=6), 0x802D3050),
        make_part(make_surf(SURF_SMOOTH | SURF_FOG, make_tex(4, 0x802E3010)), 0x802D3060),
    ], 0x802C0500)
    set_globals(frame=13, plain=1, setup_flag=1, scale_pushed=1)
    run_draw("plain mode kind 2 skip", plain_mesh, _sublist(dl_buf, [
        *_vtx_cull(0x802C0500), *_geo(BASE_GEO | G_FOG),
        *_plain(table[0][0], 0, 0), *_plain(table[0][0], 0, 0), ("DL_CALL", 0x802D3060),
    ]), written_nodes=(plain_mesh,), writes_scale=False)

    depth_mesh = make_node(NODE_MESHES, [make_part(0, 0x802D3070, unk20=1)], 0x802C0580)
    for idx, depth in enumerate((0, 1, 2), start=14):
        set_globals(frame=idx, plain=1, setup_flag=0, scale_pushed=1, depth=depth)
        run_draw(f"plain depth {depth}", depth_mesh, _sublist(dl_buf, [
            *_vtx_cull(0x802C0580), *_geo(BASE_GEO), *_plain(table[0][2], 1, depth), ("DL_CALL", 0x802D3070),
        ]), written_nodes=(depth_mesh,), writes_scale=False)

    # 6. Cached frame reuse (NODE_STARTS_PUSHED, NODE_ENDS_PUSHED, NEED/DROP_SCALE_MATRIX).
    cached_empty, cached_tex = load(empty_mesh + 8, "I")[0], load(tex_mesh + 8, "I")[0]
    for label, node, frame, pushed, cmds, end_pushed in (
        ("cached drop matrix", empty_mesh, 2, 1, [("POPMTX",), ("DL_CALL", cached_empty)], 1),
        ("cached already unpushed", empty_mesh, 2, 0, [("DL_CALL", cached_empty)], 1),
        ("cached need matrix", tex_mesh, 10, 0, [("MTX", 0x04, 0x40, SCALE_MATRIX), ("DL_CALL", cached_tex)], 1),
    ):
        set_globals(frame=frame, scale_pushed=pushed, geo_cache=BASE_GEO)
        run_draw(label, node, cmds, writes_tex=False)
        if load(SCALE_PUSHED, "h") != (end_pushed,) or load(GEO_CACHE, "i") != (-1,):
            raise ValueError(f"{label}: post-state mismatch")

    keep_group = make_node(NODE_GROUP, [], 0, flags=NODE_VISIBLE | NODE_KEEP_LIST)
    set_globals(frame=20, scale_pushed=0)
    run_draw("keep_list empty group", keep_group, _sublist(dl_buf, []),
             written_nodes=(keep_group,), writes_scale=False, writes_tex=False)
    set_globals(frame=20, scale_pushed=1)
    run_draw("cached ends unpushed", keep_group, [("POPMTX",), ("DL_CALL", load(keep_group + 8, "I")[0])],
             writes_tex=False)
    if load(SCALE_PUSHED, "h") != (0,):
        raise ValueError("cached NODE_ENDS_PUSHED=0 did not clear D_800E90B8")

    # 7. NODE_CHOICE bounds and NODE_GROUP (unsorted and NODE_SORTED layer order 3..0).
    leaf_a = make_node(NODE_MESHES, [], 0x802C0600, flags=NODE_VISIBLE | (0 << 2))
    leaf_b = make_node(NODE_MESHES, [], 0x802C0680, flags=NODE_VISIBLE | (2 << 2))
    leaf_c = make_node(NODE_MESHES, [], 0x802C0700, flags=NODE_VISIBLE | (1 << 2))
    leaf_d = make_node(NODE_MESHES, [], 0x802C0780, flags=NODE_VISIBLE | (3 << 2))
    invis_l3 = make_node(NODE_MESHES, [], 0x802C0800, flags=0x000C)

    choice = make_node(NODE_CHOICE, [invis_l3, leaf_a], -1, signed_tail=True)
    set_globals(frame=30, scale_pushed=1)
    for sel in (-1, 2, 0):
        store(choice + 0x14, "i", sel)
        run_draw(f"choice skip sel={sel}", choice, [], writes_scale=False, writes_tex=False)
    store(choice + 0x14, "i", 1)
    run_draw("choice valid sel=1", choice, _sublist(dl_buf, _vtx_cull(0x802C0600)),
             written_nodes=(leaf_a,), writes_scale=False)

    unsorted = make_node(NODE_GROUP, [0, invis_l3, leaf_a, leaf_b], 0)
    set_globals(frame=31, scale_pushed=1)
    u_a = _sublist(dl_buf, _vtx_cull(0x802C0600))
    u_b = _sublist(dl_buf + len(u_a) * 8, _vtx_cull(0x802C0680))
    run_draw("group unsorted", unsorted, u_a + u_b, written_nodes=(leaf_a, leaf_b), writes_scale=False)

    sorted_group = make_node(NODE_GROUP, [leaf_a, invis_l3, leaf_b, leaf_c, leaf_d], 0,
                             flags=NODE_VISIBLE | NODE_SORTED)
    set_globals(frame=32, scale_pushed=1)
    expected_sorted = []
    for corners in (0x802C0780, 0x802C0680, 0x802C0700, 0x802C0600):
        expected_sorted.extend(_sublist(dl_buf + len(expected_sorted) * 8, _vtx_cull(corners)))
    run_draw("group sorted 3->2->1->0", sorted_group, expected_sorted,
             written_nodes=(leaf_a, leaf_b, leaf_c, leaf_d), writes_scale=False)

    verify(SETUP_TABLE, table_snapshot)
    mem.check_guards(verify)
    if executed != ROUTINES:
        missing = sorted(hex(a) for a in ROUTINES - executed)
        raise ValueError(f"surface calls routines not exercised: {missing}")
    print("MIPS surfaces passed for 56 material lists, textures, fallbacks, cache and node bounds")
