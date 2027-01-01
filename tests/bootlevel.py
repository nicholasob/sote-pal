"""Synthetic level, pointer bitmap and cartridge regions for the boot comparison."""
import struct

from listcalls import SPECS as ACTOR_SPECS
from resources import ULL_TO_F, packed_flags
from levelsupply import LEVEL_DEST
from processor import U32

SETUP_LEVEL = 0x8001A768
SET_RANGE, SET_BG, SET_FOG = 0x800BBB48, 0x800BBD20, 0x800BBBA8
RELOC_LEVEL, LOAD_TEX, CLEAR_AREA, LOAD_SPR, LOAD_DISP = (
    0x80019DE4, 0x80019CF0, 0x8001A0B0, 0x8001A0CC, 0x8001A20C,
)
READ_ROM, DMA_READ = 0x8001972C, 0x800196B8
READ_WORD, RAW_READ_WORD = 0x800C1C80, 0x800C99E0
PI_CREATE_Q, PI_GET_ACCESS, PI_REL_ACCESS = 0x800CB110, 0x800CB160, 0x800CB1A4
CREATE_MQ, PI_START_DMA, SEND_MESG, RECV_MESG, PI_GET_Q = (
    0x800BE940, 0x800BE5D0, 0x800C4A90, 0x800BE6E0, 0x800C4A60,
)
LOAD_DISPLAYS = 0x8001A2F4
OPEN_STREAM, FILL_STREAM, READ_STREAM = 0x8001AE78, 0x8001AD48, 0x8001B2E8
GET_TICKS, LL_LSHIFT = 0x800BAD48, 0x800C0474
INSTALL_VIEW, PIXEL_ASPECT, UNPACK_MTX = 0x800199E4, 0x800BAE60, 0x800BB3F0
PERSP_FIXED, PERSP_FLOAT, IDENT_MTX, PACK_MTX = 0x800C1F60, 0x800C1D30, 0x800CB530, 0x800CB430
COS_F, SIN_F = 0x800C00A0, 0x800C0210
INSTALL_LISTS, FIND_LIST = 0x80011DB4, 0x80011D70
RESET_GRID = 0x800BD998
RESET_OVL, SET_OVL_POS, SET_REC_POS = 0x800077D0, 0x800077BC, 0x800093DC
APPLY_OPTS = 0x80035F74
SYNC_PROPS, UNLINK_PROP, LINK_PROP = 0x8005B684, 0x8005B2E0, 0x8005B240
AREA_GET, AREA_SET, SET_NODE_HI = 0x80019038, 0x80018FA8, 0x8001193C
SCREEN_DATA = 0x8001C244  # .data carrier for D_800D5BD0..D_800D5C1F (src/screen_size.c)

EXECUTED = {
    SETUP_LEVEL, SET_RANGE, SET_BG, SET_FOG,
    RELOC_LEVEL, LOAD_TEX, CLEAR_AREA, LOAD_SPR, LOAD_DISP,
    READ_ROM, DMA_READ, READ_WORD, RAW_READ_WORD,
    PI_CREATE_Q, PI_GET_ACCESS, PI_REL_ACCESS, CREATE_MQ,
    PI_START_DMA, SEND_MESG, RECV_MESG, PI_GET_Q,
    LOAD_DISPLAYS, OPEN_STREAM, FILL_STREAM, READ_STREAM, GET_TICKS, LL_LSHIFT,
    INSTALL_VIEW, PIXEL_ASPECT, UNPACK_MTX, PERSP_FIXED, PERSP_FLOAT, IDENT_MTX, PACK_MTX,
    COS_F, SIN_F, INSTALL_LISTS, FIND_LIST, RESET_GRID,
    RESET_OVL, SET_OVL_POS, SET_REC_POS, APPLY_OPTS,
    SYNC_PROPS, UNLINK_PROP, LINK_PROP, AREA_GET, AREA_SET, SET_NODE_HI,
}
POST_SETUP, LOAD_SLOT, LOAD_LEVEL, MAIN_THREAD = 0x8001A94C, 0x8001AA0C, 0x8001AB1C, 0x80019308
SET_PAUSE = 0x800264D0
INIT_ACTORS, RESET_CAMS, SELECT_CAM = 0x80026090, 0x800095D0, 0x80009998
SELECT_SONG = 0x80006C30
SET_STEP, START_CLOCK, GET_SECONDS = 0x800B98D0, 0x800B9858, 0x800B97D0
LL_MUL, ULL_DIV = 0x800C0538, 0x800C0438
SET_LINE = 0x8000D820
QUEUE_DATA, CLOCK_DATA = 0x80019998, 0x800C0690  # .data carriers

FINISH = {
    POST_SETUP, LOAD_SLOT, LOAD_LEVEL, MAIN_THREAD,
    SET_PAUSE,
    INIT_ACTORS, RESET_CAMS, SELECT_CAM, SELECT_SONG,
    SET_STEP, START_CLOCK, GET_SECONDS, LL_MUL, ULL_DIV, ULL_TO_F, SET_LINE,
}
# This routine cites the button latch and page count. The other
# references to the initial overlay state include the first draw.
OVERLAY_UPDATE = 0x80007A6C
ROUTINES = EXECUTED | FINISH | {SCREEN_DATA, QUEUE_DATA, CLOCK_DATA, OVERLAY_UPDATE}

LOOP = 0x80007008
TEX_ROM, SPR_ROM, ARC_ROM = 0x00120000, 0x00140000, 0x00160000
TEX_LINK, SPR_LINK, ARC_LINK = 0x80900000, 0x80700000, 0x80400000
DIR_SIZE, DIRECTORY = 24000, 0x80166540
NODE_STATE = 0x80113100
ARRAY_BASES = tuple(0x80201000 + 0x1000 * i for i in range(7))
TAG_STRIDES = (0x48, 0x48, 0x14, 0x18, 0x18, 0x2C, 0x0C)
CAMERA_COUNT, CAMERA_SIZE = 10, 0x80


def flags(data):
    """Use a one-byte lookback for runs. Slot zero is the end token."""
    tokens = []
    i = 0
    while i < len(data):
        slot = i & 0xFFF
        end = i
        if slot:
            while end < min(i + 17, len(data)) and data[end] == data[i - 1]:
                end += 1
        if end - i >= 2:
            tokens.append((slot, end - i))
            i = end
        else:
            tokens.append(data[i])
            i += 1
    return packed_flags(tokens)


def _words(*vals):
    return struct.pack(f">{len(vals)}I", *(v & U32 for v in vals))


def synthetic_level(base=LEVEL_DEST, *, clear_color=False, scene=False, third=True):
    """Create one synthetic level with its own textures, sprites and display records."""
    # Two textures with a gap between them and sentinel words after each.
    tex0, tex1 = bytes(range(0x10, 0x1C)), bytes(range(0x20, 0x28))
    tex_body_off = 0x30
    tex_rom = bytearray(_words(2, 0x11112222, 0x33334444, 0x55556666,
                               TEX_LINK + tex_body_off, TEX_LINK + tex_body_off + 16,
                               0xDEADBEEF, len(tex0) // 4, len(tex1) // 4))
    tex_rom.extend(bytes(tex_body_off - len(tex_rom)))
    tex_rom.extend(tex0 + _words(0xA5A5A5A5) + tex1 + _words(0x5A5A5A5A))

    # The first sprite is plain. The next has a palette and two tiles.
    spr_rom = bytearray(0x1C0)
    spr_rom[4:12] = _words(SPR_LINK + 0x100, SPR_LINK + 0x190)
    spr_rom[0x100:0x104] = _words(0x00100020)  # plain sprite x/y
    pal_base = SPR_LINK + 0x160
    spr_pix = (bytes(range(8))
               + _words(0x00020004, pal_base + 24, 0x00040004, pal_base + 32)
               + bytes(range(0x40, 0x50)))
    spr_rom[0x160:0x160 + len(spr_pix)] = spr_pix
    spr_rom[0x190:0x1B8] = _words(0x00300040, 0x00080008, 0x3F800000, 0x3F800000,
                                  0x0000FFFF, 0xFFFF0000, pal_base, 0x00020004, 0, pal_base + 8)

    # A directory followed by three 32-byte display files.
    arc_dir = bytearray(_words(3, 3, 3, 3))
    disp_files = []
    for i in range(3):
        f_start = ARC_LINK + DIR_SIZE + 32 * i
        arc_dir.extend(_words(f_start + 8, f_start, f_start + 32))
        disp_files.append(bytes([0x30 + i]) * 8 + _words(f_start, 10 + i) + bytes([0x40 + i]) * 16)
    arc_dir.extend(bytes(DIR_SIZE - len(arc_dir)))
    arc_rom = bytes(arc_dir) + b"".join(disp_files)

    # Contiguous level layout starting at base.
    array_slot_off = 0x48
    sprites_off = 0x4C
    displays_off = sprites_off + 80 * 4          # 0x18C
    names_off = displays_off + 4 * 16            # 0x1CC
    map_off = (names_off + 80 * 4 + 15) & ~15    # 0x310

    # The bitmap covers the state, pointer probes, actor lists, props, area,
    # actors, nodes and ten consecutive camera records.
    probe_off = 0xFF8
    al_tab_off = probe_off + 12 * 4              # 0x1028 (39 words)
    al_arr_off = al_tab_off + 39 * 4             # 0x10C4 (38 * 0x28)
    props_off = al_arr_off + len(ACTOR_SPECS) * 0x28   # 0x16B4 (3 * 0xA4)
    area_off = props_off + 3 * 0xA4              # 0x18A0 (0x2BC)
    actors_off = area_off + 0x2BC                # 0x1B5C (2 * 0x70)
    nodes_off = actors_off + 2 * 0x70            # 0x1C3C (3 * 0x44)
    camera_off = nodes_off + 3 * 0x44
    subject_off = camera_off + CAMERA_COUNT * CAMERA_SIZE
    # The array slot points into the level. Only the corners pointer inside
    # a visible root is relative, so it must be tagged in the PointerMap.
    root_off = (subject_off + 24 + 15) & ~15
    corners_off = root_off + 0x40
    data_size = corners_off + 128

    data = bytearray(data_size)
    marked = set()

    def set_ptr(off, val):
        if off % 4 or off // 4 in marked:
            raise ValueError(f"invalid pointer offset {off:#x}")
        struct.pack_into(">I", data, off, val & U32)
        marked.add(off >> 2)

    # LevelFile header fields (+0x000..+0x2A7)
    set_ptr(0x000, camera_off)
    for i in range(CAMERA_COUNT):
        off = camera_off + CAMERA_SIZE * i
        struct.pack_into(">ihh", data, off, int(i == 0), 1 if i & 1 else 3, 1)
        if i & 1:
            set_ptr(off + 8, subject_off)
    struct.pack_into(">3f", data, subject_off, 10.0, 20.0, 30.0)
    struct.pack_into(">3I", data, 0x004, 7, 0x11112222, 0x33334444)
    set_ptr(0x010, area_off)                     # areas -> synthetic Area
    struct.pack_into(">I", data, 0x014, 0)
    set_ptr(0x018, 0x03000002)                   # path -> array3 + 2*0x14
    struct.pack_into(">I", data, 0x01C, 2)       # terrainCount
    set_ptr(0x020, 0x04000001)                   # terrains -> array4 + 1*0x18
    for i in range(80):
        struct.pack_into(">2h", data, 0x024 + 4 * i, -1000, 20 + i)
        struct.pack_into(">4B", data, 0x164 + 4 * i, i, 255 - i, (i * 3) & 255, 0xC0)
    set_ptr(0x2A4, al_tab_off)                   # actorLists
    for i in range(6):
        struct.pack_into(">h", data, 0x2A8 + 2 * i, 10 + i)    # shotNext
        struct.pack_into(">h", data, 0x2B4 + 2 * i, 20 + i)    # shotFirst
        struct.pack_into(">h", data, 0x2C0 + 2 * i, 30 + i)    # shotEnd
        struct.pack_into(">h", data, 0x2CC + 2 * i, 40 + i)    # particleFirst
        struct.pack_into(">h", data, 0x2D8 + 2 * i, 50 + i)    # particleNext
        struct.pack_into(">h", data, 0x2E4 + 2 * i, 60 + i)    # particleLast
    # LevelState (+0x2F0..+0xFEB) + near/far/fov (+0xFEC..+0xFF7)
    struct.pack_into(">3f", data, 0x2F0, 1.0, 2.0, 3.0)
    # Keep stars off. Bit 1 requests a color clear in addition to the depth clear.
    flags = (4 if third else 0) | (2 if clear_color else 0)
    struct.pack_into(">f3I2h", data, 0x2F0 + 0xCE8, 1.5, 42, 9, 0x10, flags, 0)
    struct.pack_into(">3f", data, 0xFEC, 10.0, 2000.0, 60.0)

    # Tags 2 and 5 through 9, cache hits, invalid, null and unmarked words.
    probes = (
        (0x02000002, True), (0x05000003, True), (0x06000001, True), (0x07000004, True),
        (0x08000002, True), (0x09000000, True), (0x09000000, True), (0x09000001, True),
        (0x09000009, True), (0x00000000, True), (0x09000000, False), (0x00000024, True),
    )
    for k, (val, is_ptr) in enumerate(probes):
        if is_ptr:
            set_ptr(probe_off + 4 * k, val)
        else:
            struct.pack_into(">I", data, probe_off + 4 * k, val)

    # 38 ActorLists + NULL-terminated pointer table
    for i, (kind, *_) in enumerate(ACTOR_SPECS):
        off = al_arr_off + i * 0x28
        set_ptr(al_tab_off + 4 * i, off)
        if kind == b"Dfob":
            struct.pack_into(">4s3I", data, off, kind, 1, 3, 0xA4)
            set_ptr(off + 0x10, props_off)
        else:
            struct.pack_into(">4s4I", data, off, kind, 1 + i, 0, 0x70, 0x80220000 + i * 0x40)
        for k in range(5):
            struct.pack_into(">I", data, off + 0x14 + 4 * k, 0x80230000 + i * 32 + 4 * k)

    # 3 synthetic 'Dfob' Props, 1 Area, 2 Actors, 3 Nodes
    p0, p1, p2 = props_off, props_off + 0xA4, props_off + 2 * 0xA4
    a0, a1 = actors_off, actors_off + 0x70
    n0, n1, n2 = nodes_off, nodes_off + 0x44, nodes_off + 2 * 0x44

    # Prop 0 starts linked and hidden on Easy. It points to prop 2.
    struct.pack_into(">4shh", data, p0, b"Dfob", 1, 0)
    set_ptr(p0 + 0x60, area_off)
    set_ptr(p0 + 0x64, area_off)
    struct.pack_into(">h", data, p0 + 0x68, 2)
    struct.pack_into(">3f", data, p0 + 0x6C, 3.0, 4.0, 5.0)
    set_ptr(p0 + 0x84, n0)
    struct.pack_into(">i", data, p0 + 0x94, 2)
    set_ptr(p0 + 0x98, a0)
    set_ptr(p0 + 0xA0, p2)

    # Prop 1 starts unlinked. Easy is its only visible difficulty.
    struct.pack_into(">4shh", data, p1, b"Dfob", 2, 0x1000)
    set_ptr(p1 + 0x64, area_off)
    set_ptr(p1 + 0x84, n1)
    struct.pack_into(">i", data, p1 + 0x94, -1)
    set_ptr(p1 + 0x98, a1)

    # Prop 2 starts linked after prop 0 and is always hidden.
    struct.pack_into(">4shh", data, p2, b"Dfob", 3, 0)
    set_ptr(p2 + 0x60, area_off)
    set_ptr(p2 + 0x64, area_off)
    struct.pack_into(">h", data, p2 + 0x68, 2)
    set_ptr(p2 + 0x84, n2)
    struct.pack_into(">i", data, p2 + 0x88, 1)

    # Area 42 has a property list beginning at prop 0.
    struct.pack_into(">I", data, area_off, 42)
    data[area_off + 0x18] = 0x17
    set_ptr(area_off + 0x38, p0)

    # Actors (flags + radius at +0x06, +0x60) & Nodes (type + flags at +0x00, +0x02)
    struct.pack_into(">h", data, a0 + 0x06, 2)
    struct.pack_into(">f", data, a0 + 0x60, 12.5)
    struct.pack_into(">h", data, a1 + 0x06, 0x1002)
    struct.pack_into(">f", data, a1 + 0x60, -8.0)
    for n_off, n_flags in ((n0, 0xFF34), (n1, 0x0056), (n2, 0xAB78)):
        struct.pack_into(">2H", data, n_off, 0x3064, n_flags)

    if scene:
        struct.pack_into(">HH", data, root_off, 0x3064, 0xFF00)  # visible with zero meshes
        set_ptr(root_off + 0x14, corners_off)

    # Pack PointerMap bitmap words
    bwords = (data_size + 127) // 128
    bits = [0] * bwords
    for idx in marked:
        bits[idx >> 5] |= 1 << (31 - (idx & 31))
    pmap = _words(data_size, *bits) + bytes(data)

    # Keep the corner array 16-byte aligned after the relocation bitmap.
    map_off += (-(base + map_off + 4 + 4 * bwords + corners_off)) & 15
    total_len = (map_off + len(pmap) + 15) & ~15
    blob = bytearray(total_len)
    # Level header (+0x00..+0x47)
    struct.pack_into(">3I", blob, 0x00, 0x4C564C53, base, base + total_len)
    struct.pack_into(">7I", blob, 0x14, *ARRAY_BASES)
    struct.pack_into(">6I", blob, 0x30,
                     base + displays_off, base + sprites_off, base + names_off,
                     base + map_off, base + array_slot_off, 0x80211000)
    data_addr = base + map_off + 4 + 4 * bwords
    struct.pack_into(">I", blob, array_slot_off, data_addr + root_off)

    # Sprites[80]
    spr_table = [0] * 80
    spr_table[0], spr_table[2], spr_table[3], spr_table[4], spr_table[79] = (
        0xAA000001, 0xAA000002, 0xAA000001, 0x11223344, 0xAA000002,
    )
    blob[sprites_off:sprites_off + 320] = _words(*spr_table)

    # Two valid entries, one out-of-range entry, then the -2 sentinel.
    disp_slots = (0, 99, 2, -2)
    for i, slot in enumerate(disp_slots):
        struct.pack_into(">Ihhii", blob, displays_off + 16 * i, i, 0x1234, 0x5678, slot, 7)

    blob[map_off:map_off + len(pmap)] = pmap
    return {
        "level": bytes(blob),
        "next": base + total_len,
        "tex_rom": bytes(tex_rom),
        "spr_rom": bytes(spr_rom),
        "arc_rom": arc_rom,
        "arc_dir": bytes(arc_dir),
        "disp_files": disp_files,
        "spr_pix": spr_pix,
        "tex_payloads": (tex0, tex1),
        "data_addr": data_addr,
        "root": data_addr + root_off,
        "corners": data_addr + corners_off,
        "scene": scene,
        "cameras": data_addr + camera_off,
        "sprites_addr": base + sprites_off,
        "names": base + names_off,
        "displays_addr": base + displays_off,
        "probe_addr": data_addr + probe_off,
        "al_tab_addr": data_addr + al_tab_off,
        "props": (data_addr + p0, data_addr + p1, data_addr + p2),
        "area": data_addr + area_off,
        "subject": data_addr + subject_off,
        "node": data_addr + n0,
    }


def verify_level(case, verify):
    """Check level contents independently of the comparison between the OS implementations."""
    # The payload ends at the first texture. Repeated tags must reuse that
    # location, invalid tags become null and unmarked words stay untouched.
    tex0, tex1 = case["tex_payloads"]
    start = case["next"]
    verify(start, tex0 + tex1)
    verify(case["probe_addr"], _words(
        ARRAY_BASES[1] + 2 * TAG_STRIDES[1], ARRAY_BASES[4] + 3 * TAG_STRIDES[4],
        ARRAY_BASES[5] + TAG_STRIDES[5], ARRAY_BASES[6] + 4 * TAG_STRIDES[6],
        case["displays_addr"] + 32, start, start, start + len(tex0),
        0, 0, 0x09000000, case["data_addr"] + 0x24))
    verify(0x800D5C20, _words(ARRAY_BASES[2] + 2 * TAG_STRIDES[2]))
    verify(0x800DDCE0, _words(ARRAY_BASES[3] + TAG_STRIDES[3], 2))

    # The array slot and names are absolute. The corner pointer, if
    # present, must have gone through the relocation bitmap.
    verify(0x8013E4FC, _words(case["root"]))
    verify(case["root"] + 0x14, _words(case["corners"] if case["scene"] else 0))
    verify(0x8013E508, _words(case["names"]))
    verify(case["names"], bytes(80 * 4))
    verify(0x801126D0, b"".join(struct.pack(">hh", -1000, 20 + i) for i in range(80)))

    # Two distinct sprites, one duplicate and two tiles sharing a palette.
    plain = (start + len(tex0) + len(tex1) + 15) & ~15
    tiled, pixels = plain + 0x30, plain + 0x60
    verify(case["sprites_addr"], _words(plain, 0, tiled, plain, 0x11223344))
    verify(case["sprites_addr"] + 79 * 4, _words(tiled))
    verify(plain, _words(0x00100020))
    verify(tiled + 0x18, _words(pixels, 0x00020004, 0, pixels + 8))
    verify(pixels + 8, _words(0x00020004, pixels + 24, 0x00040004, pixels + 32))

    # The out-of-range entry consumes no space. The two valid entries each
    # insert a segment command with a different address delta.
    verify(0x8018D000, _words(DIRECTORY))
    verify(DIRECTORY, case["arc_dir"])
    displays = case["displays_addr"]
    base = (pixels + len(case["spr_pix"]) + 15) & ~15
    for index, dst in ((0, base), (2, base + 32)):
        original = case["disp_files"][index]
        source = ARC_LINK + DIR_SIZE + 32 * index
        verify(displays + index * 16, struct.pack(">IhhII", index, 10 + index, 0x5678, dst + 8, dst))
        verify(dst, original[:8] + _words(0xBC001006, dst - source) + original[16:])
    verify(displays + 16, struct.pack(">IhhII", 1, 0, 0x5678, 0, 0))
    verify(displays + 48, struct.pack(">IhhII", 3, 0x1234, 0x5678, 0, 7))

    # All list pointers now point to the installed slots. Only Dfob has
    # instances. At difficulty 2 only the first prop stays in the area.
    for i, (kind, slot, update, late, draw, handle) in enumerate(ACTOR_SPECS):
        actors = case["props"][0] if kind == b"Dfob" else 0x80220000 + i * 0x40
        shape = (1, 3, 0xA4) if kind == b"Dfob" else (1 + i, 0, 0x70)
        verify(slot, struct.pack(">4s10I", kind, *shape, actors, 0, update, late, draw, handle, actors))
        verify(case["al_tab_addr"] + 4 * i, _words(slot))
    verify(NODE_STATE + 0xCFA, struct.pack(">h", 2))
    first, second, third = case["props"]
    verify(case["area"] + 0x38, _words(first))
    verify(first + 0xA0, _words(0))
    for prop, flag in ((first, 0), (second, 0x1000), (third, 0x1000)):
        verify(prop + 6, struct.pack(">H", flag))

    # The level selects camera seven. Camera zero was initially active.
    # Reset clears the kind only for cameras without a subject.
    cameras = case["cameras"]
    for i in range(CAMERA_COUNT):
        subject = case["subject"] if i % 2 else 0
        record = struct.pack(">ihhI", int(i == 7), 1 if subject else 0, 1, subject)
        verify(cameras + i * CAMERA_SIZE, record.ljust(CAMERA_SIZE, b"\0"))
    verify(0x800D1380, _words(cameras, cameras + 7 * CAMERA_SIZE, 7, 0))
    verify(0x800E7F90, struct.pack(">d", -1.0))
