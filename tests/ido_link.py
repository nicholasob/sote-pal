"""Place complete C and MIPS objects with IDO's linker and check the resulting spans."""
from concurrent.futures import ThreadPoolExecutor
from dataclasses import replace
from io import BytesIO

from elftools.elf.elffile import ELFFile
from rom import BOOT, ROOT
from ido_linker import external_addresses as _externals, link_objects
from sections import DATA_NAME, unmapped_storage
import assembly
import ido_order
import ido_pair

HEAD = (
    "os/pi_start", "os/messages", "audio/heap", "audio/globals", "os/queue",
    "audio/heap_init", "os/ai", "os/ai_buffer", "os/address", "audio/synth", "audio/frame",
)
SOUND = (
    "audio/dispatch", "audio/bank", "audio/player_allocate", "audio/player",
    "audio/player_state", "audio/player_volume", "audio/player_pitch", "audio/player_pan",
    "audio/player_play", "os/format", "math/cosine", "math/sine", "libc/wide_integer",
)
SERVICES = (
    "os/initialize", "os/ai_status", "os/status", "os/events", "os/sp_task", "os/sp_yield",
    "os/eeprom", "os/eeprom_store", "os/eeprom_probe", "os/controller_query", "os/controller_io",
    "os/device", "os/thread", "os/thread_start", "os/vi_manager", "os/vi_black", "os/pi",
    "os/thread_set_priority", "os/io", "os/vi_event", "math/perspective", "os/video",
)
PAK = (
    "os/controller_count", "os/controller", "os/pak_probe", "os/pak_files",
    "os/pak_file_state", "os/pak_free", "os/pak_check", "os/vi_control", "libc/wide_float",
)
PFS = (
    "os/vi_framebuffer", "os/pfs", "os/pfs_io", "os/pak_write", "os/priority",
    "os/pi_queue", "os/message_send",
)
AUDIO = tuple("audio/" + name for name in (
    "filters", "fx_init", "aux_bus", "mixer", "load_filter", "resample", "effects",
    "aux_mixer", "save", "event", "voice", "voice_start", "voice_pan", "voice_volume",
    "voice_pitch", "voice_fx", "voice_stop", "voice_free",
))
NAN = ("math/nan",)
PRINT = ("libc/print", "libc/string")
MIDDLE = (
    "os/sp_status_write", "os/sp_pc", "os/sp_dma", "os/sp_busy", "os/eeprom_read",
    "os/delay", "os/eeprom_io", "os/access", "os/si_dma", "os/vi_swap", "os/time",
    "os/thread_priority", "os/buffer", "os/pi_access", "os/transfer", "math/fixed",
    "os/current_time",
)
TAIL = (
    "os/pak_scan", "os/pak_status", "os/pak_alloc", "os/pfs_crc", "os/debug_io",
    "os/debug_send", "os/thread_end", "audio/filter_init", "audio/fx_bus", "audio/copy",
    "libc/print_int", "libc/print_float", "os/si_busy",
)

# -N puts all read-only data immediately before writable data. Split
# where those addresses diverge. The -r passes below use complete runs.
LOADER = ("boot", "boot_main")
CACHE_START = ("os/asm/dcache_invalidate",)
FLUSH_ALL = ("os/asm/dcache_all",)
FLUSH = ("os/asm/dcache_writeback",)
INTERRUPTS = ("os/asm/count",) + PFS + ("os/asm/interrupt", "os/thread_queue")
EXCEPTION = ("os/asm/exception",)
AUDIO_START = ("audio/interface", "os/ai_busy", "os/asm/tlb_probe")
MASK = ("os/asm/mask",)
HARDWARE = (
    "os/asm/status", "os/asm/fpcsr", "os/si_io", "os/asm/icache_invalidate",
    "os/asm/tlb_debug", "os/pi_io",
)
MEMORY = ("os/asm/bzero", "os/sp_status_read", "os/asm/bcopy")
DEVICE_IO = MEMORY + MIDDLE + TAIL[:8]
END = ("os/asm/compare", "os/asm/cause", "os/counter", "libc/divide")
GROUPS = (
    ("bitmap_text",), ("action_update",), ("geometry", "node_state", "node_update", "actor_init"),
    ("scheduler",), ("lookup",), ("input_flags",), ("texture_scroll",), ("actor_update",),
    ("racer_shot",), ("racer_contact",), ("particle_update", "particle_anim"), ("info_actor",), ("patrol",), ("platform",),
    ("texture_update",), ("main_init",), ("screen_size",), ("os/file_io", "main/800BE510"),
    ("level_switches",), ("scene_effect",),
    LOADER, CACHE_START + HEAD[:9], HEAD[9:], FLUSH_ALL + SOUND,
    SERVICES[:20], SERVICES[20:], FLUSH + PAK[:8], PAK[8:],
    INTERRUPTS, EXCEPTION, AUDIO_START + AUDIO[:1], AUDIO[2:6], AUDIO[7:],
    MASK, PRINT[1:] + HARDWARE, DEVICE_IO,
    NAN + TAIL[8:10], TAIL[10:11], TAIL[11:] + END,
)
# PAL has 64 more zero bytes after pi_io than IDO emits. Leave that
# interval unassigned and start the second link at the first clear.
KERNEL = (CACHE_START + HEAD + FLUSH_ALL + SOUND + SERVICES + FLUSH + PAK + INTERRUPTS
          + EXCEPTION + AUDIO_START + AUDIO[:1])
LIBRARY = KERNEL + AUDIO[1:] + MASK + PRINT + NAN + HARDWARE
SUPPORT = DEVICE_IO + TAIL[8:] + END
# Relocatable links compare the complete .text, including alignment.
# Keep separate proofs for contiguous data sections and for objects that
# still need individual data origins.
FRONT = ("intersection", "aim")
SPRITES = ("screen_size", "path", "sprite", "emit", "terrain", "texture_scroll",
           "status_draw", "actor_update", "actor_list", "actor_events",
           "actor_effect", "actor_visibility", "bike")
RENDER = ("train_troop", "troop_motion", "walker", "frame_time", "render_frame", "yield_buffers",
          "os/file_io", "main/800BE510")
STARTUP = ("input_flags", "motion", "lookup", "main_init", "resource_load")
RACE = ("racer_math", "racer_path", "racer_shot", "racer_contact")
SCENERY = ("scenery", "parts", "hazards", "level_switches")
PLAY = (
    "level_events", "scene_effect", "particles", "particle_update", "particle_anim", "human_update",
    "info_actor", "missile", "patrol", "platform", "probe_actor", "gun_actor", "vehicle_system",
    "ship_system", "target_actor", "texture_update",
)
# Retain smaller single links even where a longer run needs two placements.
CONTIGUOUS = (
    LOADER, FRONT, ("sound_driver",), ("overlay",), ("camera", "bitmap_text", "actions", "action_update"),
    ("glyph", "geometry", "node_state", "node_update", "actor_init", "scheduler", "pause_state"),
    STARTUP[:2], STARTUP[-1:], SPRITES[:3], SPRITES[4:-1],
    ("bike", "racer_move") + RACE, ("menu", "menu_picture", "navigation"),
    SCENERY, PLAY, ("chaser", "train", "train_gun"),
    RENDER[:3], RENDER[3:] + KERNEL, AUDIO[1:6], AUDIO[6:] + MASK,
    # The NaN has no text. Its section fits between print and fx_bus
    # on either side of the unresolved 64-byte interval in the code.
    PRINT + NAN + HARDWARE, DEVICE_IO + NAN + TAIL[8:10], TAIL[10:] + END,
)
PAIRS = tuple(group for group in CONTIGUOUS if group != LOADER)
ORDERED = (
    ("overlay", "camera", "bitmap_text", "actions", "action_update", "glyph"),
    STARTUP, RENDER + LIBRARY, SUPPORT,
)
# The mapped data of emit.c start inside a 16-byte block. All its
# aligned output bytes match when placed there, but it cannot start
# a native IDO data section at that address.
PROJECTED = (SPRITES + ("racer_move",) + RACE,)
MERGED = CONTIGUOUS + ORDERED + PROJECTED
# Compile only the storage from the two C models that share data
# with assembly. Their sections fit the larger text run.
LIBRARY_TEXT = list(LIBRARY)
LIBRARY_TEXT.insert(LIBRARY_TEXT.index("os/asm/exception"), "os/exception")
LIBRARY_TEXT.insert(LIBRARY_TEXT.index("audio/aux_mixer"), "os/processor")
# These runs also cross data gaps where some of IDO's trailing
# alignment would cover unrelated bytes in PAL. Preserve all shorter
# full-section comparisons above and count text coverage separately.
TEXT = (
    FRONT + ("sound_task", "sound_driver", "sound_select", "sound_request", "overlay_state",
             "overlay", "camera", "bitmap_text", "actions", "action_update",
             "glyph", "geometry", "node_state", "node_update", "actor_init", "scheduler",
             "pause_state", "savegame")
    + STARTUP + ("pak_labels",) + SPRITES[:-1] + ("racer_state", "bike", "racer_move") + RACE
    + ("menu_options", "menu_state", "menu", "menu_picture", "navigation") + SCENERY + ("sequence",) + PLAY
    + ("tie_axis", "tie_flight", "chaser", "train", "train_gun", "rail_hud", "rail_player")
    + RENDER[:3] + ("control_layouts",) + RENDER[3:] + tuple(LIBRARY_TEXT),
)


def _path(name):
    return "src/" + name + (".s" if name.startswith("os/asm/") else ".c")


FILES = {_path(name) for group in GROUPS + PAIRS + MERGED + TEXT for name in group}


def _inspect(check, file, data, items, sections):
    """Each object defines exactly its indexed functions and no unmapped storage."""
    elf = ELFFile(BytesIO(data))
    issue = unmapped_storage(file, elf, sections)
    if issue:
        raise ValueError(issue)
    # IDO's linker sets the exported function lengths to zero. Check the
    # lengths on the input objects and the addresses after the link.
    lengths = [(k, n) for k, (_, n) in check.static_procedures(elf).items()]
    text = elf.get_section_index(".text")
    lengths += [(x.name, x["st_size"]) for x in elf.get_section_by_name(".symtab").iter_symbols()
                if x["st_shndx"] == text and x["st_info"]["type"] == "STT_FUNC"]
    if sorted(lengths) != sorted((x.symbol, x.size) for x in items):
        raise ValueError(f"unexpected set of functions or sizes in {file}")
    users = [item for item in items if item.id in getattr(sections, "data_sites", {})]
    if users:
        table = elf.get_section_by_name(".symtab")
        raw = elf.get_section(text).data()
        relocs = [(r["r_offset"], r["r_info_type"], table.get_symbol(r["r_info_sym"]))
                  for part in elf.iter_sections() if part["sh_type"] == "SHT_REL" and part["sh_info"] == text
                  for r in part.iter_relocations()]
        for item in users:
            definition, = table.get_symbol_by_name(item.symbol)
            start = definition["st_value"]
            issue = check.data_references(item, start, raw[start:start + item.size], relocs, sections)
            if issue:
                raise ValueError(issue)


def _verify(check, elf, bounds, items, memory, *, moved=None, delta=0, data=None):
    for name in (".text", ".rodata", ".data", ".bss"):
        section = elf.get_section_by_name(name)
        if name not in bounds:
            if section and section.data_size:
                raise ValueError(f"unexpected linked {name}")
            continue
        start, end = bounds[name]
        expected_start = start + delta if name == moved else start
        if not section or section["sh_addr"] != expected_start or section["sh_size"] != end - start:
            raise ValueError(f"wrong linked {name} extent at {start:08X}")
        if name == ".bss":
            if section["sh_type"] != "SHT_NOBITS":
                raise ValueError("linked BSS has contents")
            continue
        reference = data[name] if data is not None else memory[start-BOOT:end-BOOT]
        issue = check.byte_difference(f"linked {name}", expected_start, section.data(), reference)
        if issue:
            raise ValueError(issue)
    _definitions(check, elf, items)
    # An exported variable need not occur in any instruction of this link.
    for sym in elf.get_section_by_name(".symtab").iter_symbols():
        label = DATA_NAME.fullmatch(sym.name)
        if label and isinstance(sym["st_shndx"], int):
            key = elf.get_section(sym["st_shndx"]).name
            if sym["st_value"] != int(label[1], 16) + (delta if key == moved else 0):
                raise ValueError(f"linked {sym.name} lies at {sym['st_value']:08X}")


def _altered(check, elf, *rest, **moved):
    """Accept this link, then refuse it with one wrong word, section address or name at a time."""
    _verify(check, elf, *rest, **moved)
    raw, places = elf.stream.getvalue(), []
    for i, part in enumerate(elf.iter_sections()):
        at = part["sh_offset"]
        if part.name in (".text", ".rodata", ".data", ".bss"):
            places.append(elf["e_shoff"] + i * elf["e_shentsize"] + 12)  # sh_addr
            if part.name != ".bss":
                places += range(at, at + part["sh_size"], 4)
        elif part.name == ".symtab":
            places += (at + k * part["sh_entsize"] + 4 for k, sym in enumerate(part.iter_symbols())  # st_value
                       if isinstance(sym["st_shndx"], int) and (sym["st_info"]["type"] == "STT_FUNC" or DATA_NAME.fullmatch(sym.name)))
    for at in places:
        try:
            _verify(check, ELFFile(BytesIO(raw[:at+3] + bytes([raw[at+3] ^ 16]) + raw[at+4:])), *rest, **moved)
        except ValueError:
            continue
        raise ValueError(f"missed a wrong word at {at:#x} in a final link that moves {moved['moved']}")


def _definitions(check, elf, items, origin=0):
    funcs = {k: a for k, (a, _) in check.static_procedures(elf).items()}
    text = elf.get_section_index(".text")
    for sym in elf.get_section_by_name(".symtab").iter_symbols():
        if sym["st_shndx"] == text and sym["st_info"]["type"] == "STT_FUNC":
            funcs[sym.name] = sym["st_value"]
    for item in items:
        if funcs.get(item.symbol) != item.address - origin:
            raise ValueError(f"wrong linked definition for {item.symbol}")


def _coverage(index, covered, contiguous, expected, linked):
    """Check the links actually run against the full index and storage map."""
    remaining = {}
    for key, item in index.items():
        if key not in covered:
            raise ValueError(f"missing function {key} in IDO links")
        if covered[key] != item.size:
            raise ValueError(f"wrong size for {key} in IDO links")
        if key not in contiguous:
            remaining[item.file] = remaining.get(item.file, 0) + 1
    extra = covered.keys() - index.keys()
    if extra:
        raise ValueError(f"unexpected function {min(extra)} in IDO links")
    if expected - linked:
        raise ValueError(f"missing object {min(expected - linked)} in IDO links")
    if linked - expected:
        raise ValueError(f"unexpected object {min(linked - expected)} in IDO links")
    return remaining


def exercise(check, index, tool, symbols, sections, memory, overrides, asm_units, *,
             controls=False, storage_objects=None, originals=None):
    size = errors = 0
    covered, paired = {}, {}
    linked = set()
    units = dict(asm_units)
    assembly_ids = {item.id for group in asm_units.values() for item in group}
    models = {index[key].file for key in assembly_ids}
    for item in index.values():
        if item.id not in assembly_ids:
            units.setdefault(item.file, []).append(item)
    if models.intersection(units):
        raise ValueError("mixed C model and target code in one translation unit")
    for path, _ in sections:
        units.setdefault(path, [])
    cache = dict(storage_objects or {})
    standalone = sections.buffer_units.keys() | sections.data_units.keys()
    for file in FILES.intersection(standalone):
        verified = sections.verified_buffers if file in sections.buffer_units else sections.verified_data
        if file not in cache or file not in verified:
            raise ValueError(f"unverified storage unit {file}")
        units[file] = []

    def build(file):
        source = overrides.get(file, ROOT / file)
        # The normal cache includes the model functions, which would
        # duplicate the assembly definitions in these target objects.
        saved = None
        if originals is not None and file not in overrides and file not in models:
            saved = originals.get(source, file, tool)
        if file.endswith(".s"):
            data = saved[0] if saved else assembly.assemble(check, source, tool)
            assembly.inspect_object(check, units[file], data, symbols, sections.get((file, ".rodata")))
        else:
            data, listing = saved or check.compile_file(source, file, tool, listing=True, os_asm=file in models)
            check.linked_storage(file, data, listing, units[file], sections, symbols, memory)
        _inspect(check, file, data, units[file], sections)
        return file, data

    with ThreadPoolExecutor(max_workers=2) as pool:
        cache.update(pool.map(build, sorted(FILES.difference(standalone))))
    for group in GROUPS + PAIRS:
        pair = group in PAIRS
        files = [_path(name) for name in group]
        items = [item for f in files for item in units[f]]
        spans = [(".text", x.address, x.size) for x in items]
        spans += [(".rodata" if key == ".strings" else key, addr, n)
                  for (f, key), (addr, n) in sections.items()
                  if f in files and key in (".strings", ".rodata", ".data", ".bss")]
        bounds = {}
        for key, addr, length in spans:
            lo, hi = bounds.get(key, (addr, addr))
            bounds[key] = min(addr, lo), max(hi, (addr + length + 15) & ~15)
        bases = {k: lo for k, (lo, hi) in bounds.items()}
        objects = [cache[f] for f in files]
        imports = _externals(check, objects, symbols, items, files, sections)
        start, end = bounds[".text"]
        # dispatch.c begins with a private helper. IDO requires a global entry.
        private = {name for data in objects for name in check.static_procedures(ELFFile(BytesIO(data)))}
        entry = min((x for x in items if x.symbol not in private), key=lambda x: x.address).symbol

        def place(parts, refs, origins, verify=_verify):
            if pair:
                ido_pair.place(check, tool, parts, refs, origins, entry, bounds, items, memory, verify)
            else:
                output = link_objects(check, tool, parts, refs, origins, entry)
                verify(check, output, bounds, items, memory)

        def swapped_helpers(check, elf, bounds, items, memory, **moved):
            # The two inlined functions leave identical return stubs.
            # Exercise the name check in every placement of this object.
            nonlocal errors
            _verify(check, elf, bounds, items, memory, **moved)
            a, b = 0x800BEC50, 0x800BED90
            changed = [replace(x, address=a + b - x.address) if x.address in (a, b) else x
                       for x in items]
            try:
                _verify(check, elf, bounds, changed, memory, **moved)
            except ValueError as exc:
                if not str(exc).startswith("wrong linked definition"):
                    raise
                errors += 1
            else:
                raise ValueError("missed interchanged inline helpers")

        if controls and "audio/frame" in group:
            place(objects, imports, bases, swapped_helpers)
        elif controls and group == ("sound_driver",):
            # The smallest pair, with exported names in all three data sections.
            place(objects, imports, bases, _altered)
        else:
            place(objects, imports, bases)
        linked.update(files)
        if pair:
            paired.update((item.id, item.size) for item in items)
        else:
            covered.update((item.id, item.size) for item in items)
            size += end - start
        mode = "two final links" if pair else "linked"
        print(f"IDO {mode} {start:08X}..{end-1:08X} ({end-start} bytes, functions {len(items)})")

        if controls:
            faults = []
            if "audio/filters" in group:
                key = "func_800CCEA0"
                faults.append((objects, {**imports, key: imports[key] + 4}, bases))
            if group[:1] == NAN:
                faults.append((objects, imports, {**bases, ".rodata": bases[".rodata"] + 16}))
            if group == LOADER:
                faults.append((objects, imports, {**bases, ".data": bases[".data"] + 16}))
            if group == INTERRUPTS:
                faults.append(([*objects[:2], objects[3], objects[2], *objects[4:]], imports, bases))
            if group[0] in ("audio/aux_bus", "chaser", "intersection"):
                faults.append(([objects[1], objects[0], *objects[2:]], imports, bases))
            if ".bss" in bases:
                faults.append((objects, imports, {**bases, ".bss": bases[".bss"] + 16}))
            if pair:
                faults.append((objects, imports, {**bases, ".data": bases[".data"] + 16}))
                # Only the first of the two links uses this origin.
                faults.append((objects, imports, {**bases, ".rodata": bases[".rodata"] + 16}))
            for parts, refs, origins in faults:
                try:
                    place(parts, refs, origins)
                except ValueError as exc:
                    if not str(exc).startswith(("linked .text differs", "wrong linked .bss extent",
                                                "wrong linked .data extent", "wrong linked .rodata extent")):
                        raise
                    errors += 1
                else:
                    raise ValueError(f"missed altered IDO link at {start:08X}")
    print(f"IDO final links passed for {len(covered)} distinct functions, {size} bytes including alignment")
    added = set(paired) - set(covered)
    print(f"IDO pairs checked {len(paired)} distinct functions in two placements each, "
          f"{len(added)} additional functions and {sum(paired[x] for x in added)} additional indexed bytes")
    covered.update(paired)
    contiguous = covered.copy()
    aligned = covered.copy()
    complete = covered.copy()
    for group in MERGED + TEXT:
        if group in CONTIGUOUS:
            placement = ido_order.CONTIGUOUS
        elif group in ORDERED:
            placement = ido_order.ORDERED
        elif group in PROJECTED:
            placement = ido_order.PROJECTED
        else:
            placement = ido_order.TEXT
        files = [_path(name) for name in group]
        items = [item for f in files for item in units[f]]
        objects = [cache[f] for f in files]
        start = min(i.address for i in items)
        end = (max(i.address + i.size for i in items) + 15) & ~15
        elf = link_objects(check, tool, objects)
        imports = _externals(check, objects, symbols, items, files, sections, merged=True)
        _definitions(check, elf, items, start)

        def verify(mapping, mode=placement, image=memory):
            ido_order.verify(check, elf, files, objects, start, end, mapping, imports, image,
                             placement=mode)

        verify(sections)
        linked.update(files)
        current = {item.id: item.size for item in items}
        covered.update(current)
        if group in CONTIGUOUS:
            contiguous.update(current)
        if group in CONTIGUOUS + ORDERED:
            aligned.update(current)
        if group in MERGED:
            complete.update(current)
        print(f"IDO -r ({placement}) passed for {start:08X}..{end-1:08X} "
              f"({end-start} bytes, functions {len(items)})")
        if not controls:
            continue
        # A gap, an unaligned origin and a nonmatching data tail must
        # never be counted as the stronger form of placement.
        if group not in CONTIGUOUS:
            stronger = {ido_order.ORDERED: ido_order.CONTIGUOUS,
                        ido_order.PROJECTED: ido_order.ORDERED,
                        ido_order.TEXT: ido_order.PROJECTED}[placement]
            try:
                verify(sections, stronger)
            except ValueError as exc:
                if not str(exc).startswith("merged "):
                    raise
                errors += 1
            else:
                raise ValueError(f"{group[0]} also passed {stronger}, update the comparison")
        if group in TEXT:
            # Exercise code and a mapped byte right next to an
            # unassigned data tail, without altering the map.
            probes = [start, end - 1]
            for key in ("sound_select", "overlay_state", "pause_state", "savegame", "control_layouts",
                        "racer_state", "menu_state", "sequence", "tie_axis", "rail_player"):
                if key in group:
                    addr, length = sections[_path(key), ".data"]
                    probes.append(addr + length - 1)
            # Shift the string prefixes and numeric pools independently.
            # The two OS models supply only storage in this link. Check
            # its placement and its last byte as well.
            parts = [(_path(unit), kind) for unit in ("overlay", "rail_hud", "rail_player")
                     if unit in group for kind in (".strings", ".rodata")]
            for part, (origin, span) in sections.items():
                if part[0] in models and part[0] in files:
                    parts.append(part)
                    probes.append(origin + span - 1)
            for part in parts:
                origin, span = sections[part]
                try:
                    verify({**sections, part: (origin + 4, span)})
                except ValueError as exc:
                    if not str(exc).startswith("merged "):
                        raise
                    errors += 1
                else:
                    raise ValueError(f"unnoticed movement of {part}")
            for pos in probes:
                damaged = bytearray(memory)
                damaged[pos - BOOT] ^= 1
                try:
                    verify(sections, image=damaged)
                except ValueError as exc:
                    if f"differs at {pos:08X}" not in str(exc):
                        raise
                    errors += 1
                else:
                    raise ValueError(f"unnoticed changed byte in IDO text run at {pos:08X}")
            continue
        # Perturb one block from each formerly separate run. Keep the
        # tests of data ordering when joining runs with assembly between.
        probes = ("boot_main", "aim", "sound_driver", "overlay", "action_update", "glyph", "motion", "lookup",
                  "resource_load", "screen_size", "terrain",
                  "status_draw", "actor_list", "scenery", "parts",
                  "actor_effect", "bike", "racer_math", "hazards", "level_events", "particles", "human_update", "probe_actor",
                  "vehicle_system", "ship_system", "target_actor", "train", "train_gun", "train_troop", "frame_time", "render_frame",
                  "os/ai_buffer", "os/pi", "os/vi_control", "audio/effects", "libc/print", "libc/print_int",
                  "os/debug_io", "os/debug_send", "pause_state", "audio/fx_init")
        faults = [(name, ".data") for name in probes]
        faults.extend((("os/asm/exception", ".rodata"), ("sprite", ".rodata"), ("sprite", ".bss"),
                       ("os/pak_status", ".bss"), ("os/debug_io", ".bss"), ("math/nan", ".rodata"),
                       ("bike", ".rodata"), ("bike", ".bss"), ("racer_move", ".rodata"),
                       ("main_init", ".bss"), ("main_init", ".rodata"),
                       ("resource_load", ".bss"), ("resource_load", ".rodata"), ("screen_size", ".bss"),
                       ("menu", ".data"), ("menu", ".rodata"), ("menu", ".bss"),
                       ("navigation", ".data"), ("navigation", ".rodata"), ("navigation", ".bss"),
                       ("sound_driver", ".bss"), ("glyph", ".bss"), ("actor_init", ".bss"),
                       ("scenery", ".rodata"), ("parts", ".rodata"),
                       ("level_switches", ".rodata"), ("level_events", ".rodata"), ("scene_effect", ".rodata"),
                       ("particles", ".rodata"), ("particles", ".bss"), ("particle_anim", ".rodata"),
                       ("human_update", ".strings"), ("human_update", ".rodata"), ("human_update", ".bss"),
                       ("info_actor", ".rodata"), ("missile", ".data"), ("missile", ".rodata"),
                       ("vehicle_system", ".bss"), ("vehicle_system", ".rodata"), ("train_gun", ".rodata"),
                       ("ship_system", ".strings"), ("ship_system", ".rodata"), ("ship_system", ".bss"),
                       ("node_update", ".rodata"), ("racer_contact", ".rodata"),
                       ("troop_motion", ".data"), ("troop_motion", ".strings"), ("troop_motion", ".rodata"),
                       ("troop_motion", ".bss"), ("walker", ".data"), ("walker", ".rodata"),
                       ("frame_time", ".rodata"), ("frame_time", ".bss"),
                       ("render_frame", ".rodata"), ("render_frame", ".bss"), ("yield_buffers", ".bss")))
        for name, section in faults:
            if name not in group:
                continue
            key = _path(name), section
            base, length = sections[key]
            bad = {**sections, key: (base - 16, length)}
            try:
                verify(bad)
            except ValueError as exc:
                if not str(exc).startswith("merged "):
                    raise
                errors += 1
            else:
                raise ValueError(f"unnoticed movement of {key[0]} data")
    remaining = _coverage(index, covered, contiguous, units.keys(), linked)
    for label, totals in (("final or contiguous sections", contiguous),
                          ("including aligned pieces", aligned),
                          ("including other separate data origins", complete),
                          ("including text with mapped data", covered)):
        print(f"IDO links ({label}) cover {len(totals)} distinct indexed functions, "
              f"{sum(totals.values())} CPU bytes excluding alignment")
    print(f"IDO links checked all {len(linked)} objects for the index and its storage")
    if remaining:
        print(f"{sum(remaining.values())} functions in {len(remaining)} files need separate data placement")
        for path, count in remaining.items():
            print(f"  {path}  {count}")
    return errors
