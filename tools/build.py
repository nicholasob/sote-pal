"""Link the PAL sources with IDO. Default builds must reproduce the PAL cartridge."""
import argparse
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from io import BytesIO
from pathlib import Path
import struct
import sys

import rom
import cartridge
from rom import BOOT, BOOT_DATA, MAIN, MAIN_END, CODE_END, BUILD, ROOT

# Let argparse handle --help even in a fresh checkout without the toolchain.
MISSING_MODULE = None
try:
    import check
    import assembly
    import ido_order
    from ido_linker import external_addresses, link_objects, linker_path
    from sections import DATA_NAME, bss_layout
    from elftools.elf.elffile import ELFFile
except ModuleNotFoundError as error:
    if __name__ != "__main__" or error.name not in ("rabbitizer", "elftools", "unicorn"):
        raise
    MISSING_MODULE = error.name


BUNDLE = BUILD / "pal-inputs.bin"
# Authenticate both the destinations and the data, including the two ROM slices.
INPUT_HASH = "2b3c580fdc2b60da75ac449ebadaaf37731cdc4f0f991e3e923d19c554387ac8"
ENTRY = "src/os/asm/entry.s"


def table(name):
    return check.read_table(ROOT / "docs" / (name + ".tsv"))


def bundle(plan, assets):
    """Do not store any unpacked CPU code or the original compressed main block."""
    return b"".join([assets.prefix, *(assets.data[a] for a, _ in plan.external), assets.suffix])


def inputs(plan, raw):
    """The two ROM ranges enclose only the explicit, nonzero RAM inputs."""
    digest = sha256(struct.pack(">I", len(plan.external)))
    for (address, size), kind in zip(plan.external, plan.kinds, strict=True):
        digest.update(struct.pack(">II", address, size))
        digest.update(kind.encode("ascii") + b"\0")
    digest.update(raw)
    if digest.hexdigest() != INPUT_HASH:
        raise ValueError("external inputs differ from PAL, check the bundle and docs/rom-inputs.tsv")
    pos = cartridge.HEADER_SIZE
    parts = {}
    for address, size in plan.external:
        parts[address] = raw[pos:pos + size]
        pos += size
    if len(raw) - pos != cartridge.CART_SIZE - cartridge.NEXT_OFFSET:
        raise ValueError("input table and bundle disagree")
    return cartridge.Inputs(raw[:cartridge.HEADER_SIZE], parts, raw[pos:])


def extract(plan):
    """Only this preparatory step may read the original cartridge."""
    original = rom.original()
    decoded = original[cartridge.HEADER_SIZE:cartridge.MAIN_OFFSET] + rom.decode(original)
    for address, size in plan.gaps:
        if any(decoded[address - BOOT:address - BOOT + size]):
            raise ValueError(f"undeclared data in PAL gap at {address:08X}")
    assets = cartridge.extract(plan, original, decoded)
    raw = bundle(plan, assets)
    if inputs(plan, raw) != assets:
        raise ValueError("incorrect external input order")
    cartridge.write_verified(BUNDLE, raw)
    print(f"Extracted {len(raw)} bytes to {BUNDLE.relative_to(ROOT)} "
          f"(header and boot, {len(plan.external)} external ranges, remaining files)")


def ordered_files(code, sections):
    """Preserve function order and insert objects with storage alone."""
    order = list(code)
    for path in sorted({p for p, _ in sections} - code.keys()):
        if not path.startswith("src/") or ".." in Path(path).parts or not path.endswith(".c"):
            raise ValueError(f"invalid storage file {path}")
        parts = [kind for p, kind in sections if p == path]
        if len(parts) != 1 or parts[0] not in (".rodata", ".data", ".bss"):
            raise ValueError(f"expected one storage section in {path}")
        kind = parts[0]
        address, _ = sections[path, kind]
        # guess: insert immediately after the previous piece of this
        # section. Objects without that section leave the choice open.
        earlier = (i + 1 for i, p in enumerate(order)
                   if (p, kind) in sections and sections[p, kind][0] < address)
        order.insert(max(earlier, default=1), path)
    return {path: code.get(path, []) for path in order}


def inventory():
    """Only addresses, lengths and names come from the project tables."""
    items, symbols = check.inventory(table("items"))
    asm, units = assembly.inventory(items, table("assembly"))
    sections = {}
    for row in table("sections"):
        key = row["file"], row["section"]
        if key in sections:
            raise ValueError(f"duplicate mapping for {key}")
        sections[key] = int(row["vram"], 16), int(row["size"])
    for row in table("addresses"):
        name = row["symbol"]
        match = DATA_NAME.fullmatch(name)
        if not match or name in symbols:
            raise ValueError(f"invalid external symbol {name}")
        symbols[name] = int(match[1], 16)

    bss_layout(sections, table("bss-gaps"), symbols)

    # Keep compiler units in index order. Storage-only units contribute
    # their own sections without starting another run of code.
    files = defaultdict(list)
    files[ENTRY].append(check.Item("__start", BOOT, cartridge.ENTRY_SIZE, ENTRY, "__start"))
    for item in items.values():
        if item.id in asm:
            path = asm[item.id]
            # Retain interior labels such as the thread return address.
            files[path] = units[path]
        else:
            files[item.file].append(item)
    models = {items[key].file for key in asm}
    if models.intersection(files):
        raise ValueError("mixed C model and target code in one translation unit")
    files = ordered_files(files, sections)
    # Until its row exists, the external inputs would go on supplying its data.
    sources = (p.relative_to(ROOT).as_posix() for p in (ROOT / "src").rglob("*")
               if p.suffix.lower() in (".c", ".s") and p.is_file())
    check_sources(files, models, sources)
    plan = cartridge.plan(items.values(), sections, table("rom-inputs"))
    return files, models, sections, symbols, plan


def check_sources(files, models, sources):
    unused = set(sources) - files.keys() - models
    if unused:
        raise ValueError(f"no table lists {' '.join(sorted(unused))}")


def text_runs(plan):
    """Only the two explicit holes and the end of the loader interrupt IDO text."""
    for lo, hi in ((BOOT, BOOT_DATA), (MAIN, CODE_END)):
        cursor = lo
        for address, size in plan.gaps:
            if lo <= address < hi and size >= 16:
                yield cursor, address
                cursor = address + size
        yield cursor, hi


def definitions(path, obj, items, sections, symbols):
    """IDO ld -r clears global function sizes. Check them in its inputs."""
    if path.endswith(".s"):
        assembly.inspect_object(check, items, obj, symbols, sections.get((path, ".rodata")))
        return
    elf = ELFFile(BytesIO(obj))
    issue = check.unmapped_storage(path, elf, sections)
    if issue:
        raise ValueError(issue)
    index = elf.get_section_index(".text")
    functions = check.static_procedures(elf)
    for symbol in elf.get_section_by_name(".symtab").iter_symbols():
        if symbol["st_info"]["type"] == "STT_FUNC" and symbol["st_shndx"] == index:
            if symbol.name in functions:
                raise ValueError(f"duplicate function {symbol.name} in {path}")
            functions[symbol.name] = symbol["st_value"], symbol["st_size"]
    expected = {i.symbol: (i.address - items[0].address, i.size) for i in items}
    if functions != expected:
        raise ValueError(f"wrong function names, offsets or sizes in {path}")
    size = 0 if index is None else elf.get_section(index).data_size
    if not items:
        if size:
            raise ValueError(f"unexpected code in storage file {path}")
        return
    end = items[-1].address + items[-1].size - items[0].address
    if size != ((end + 15) & ~15):
        raise ValueError(f"unexpected text extent in {path}")


def compile_all(files, models, tool, originals=None):
    def one(path):
        source = ROOT / path
        if path in models:
            # Compile the storage shared with the separate OS assembly.
            return check.compile_file(source, path, tool, os_asm=True, listing=True)
        saved = originals.get(source, path, tool) if originals else None
        if saved is not None:
            return saved
        if path.endswith(".s"):
            return assembly.assemble(check, source, tool), None
        return check.compile_file(source, path, tool, listing=True)

    with ThreadPoolExecutor(max_workers=2) as pool:
        objects, listings = zip(*pool.map(one, files), strict=True)
        return objects, listings


def verify_storage(files, objects, listings, symbols, image):
    """Check BSS too. No cartridge hash can distinguish a change to its layout."""
    items, _ = check.inventory(table("items"))
    sections = check.mapping(table("sections"), [], items, image, table("alignment"),
                             buffers=table("buffers"), data_units=table("data-units"))
    for (path, group), obj, listing in zip(files.items(), objects, listings, strict=True):
        if path.endswith(".c"):
            check.linked_storage(path, obj, listing, group, sections, symbols, image)
    return sections


def collect(plan, files, placed):
    """Prove that every mapped byte was supplied once by the linker."""
    body = bytearray(MAIN_END - BOOT)
    used = bytearray(len(body))
    for path, section, addr, data in placed:
        start = addr - BOOT
        end = start + len(data)
        if not 0 <= start < end <= len(body) or any(used[start:end]):
            raise ValueError(f"invalid or overlapping {section} from {path} at {addr:08X}")
        if section == ".text":
            group = files.get(path)
            if not group or group[0].address != addr:
                raise ValueError(f"wrong linked text address for {path}")
            size = group[-1].address + group[-1].size - addr
            if len(data) != ((size + 15) & ~15):
                raise ValueError(f"wrong linked text extent for {path}")
            if any(data[size:]):
                raise ValueError(f"nonzero code alignment in {path}")
        elif (section not in (".rodata", ".data") or path not in files
              or not (BOOT_DATA <= addr < addr + len(data) <= MAIN
                      or CODE_END <= addr < addr + len(data) <= MAIN_END)):
            raise ValueError(f"invalid {section} placement from {path} at {addr:08X}")
        used[start:end] = b"\1" * len(data)
        body[start:end] = data
    result = {}
    for address, size in plan.linked:
        start = address - BOOT
        end = start + size
        if not all(used[start:end]):
            raise ValueError(f"missing linked bytes in range at {address:08X}")
        result[address] = bytes(body[start:end])
    for address, size in plan.external:
        if any(used[address - BOOT:address - BOOT + size]):
            raise ValueError(f"external data overlaps the link at {address:08X}")
    # Unclaimed alignment can be supplied only if it is zero.
    for address, size in plan.gaps:
        if any(body[address - BOOT:address - BOOT + size]):
            raise ValueError(f"nonzero bytes in gap at {address:08X}")
    # Verify the linker's absolute names in the generated instructions.
    items = {i.id: i for group in files.values() for i in group if i.file != ENTRY}
    check.linker_addresses(table("addresses"), body, items)
    return result


def placements(files, objects, sections, symbols, plan, tool):
    if len(objects) != len(files):
        raise ValueError("incomplete set of IDO objects")
    for (path, group), obj in zip(files.items(), objects, strict=True):
        definitions(path, obj, group, sections, symbols)
    items = [item for group in files.values() for item in group]
    imports = external_addresses(check, objects, symbols, items, files, sections, merged=True)
    for name, address in imports.items():
        if not DATA_NAME.fullmatch(name):
            raise ValueError(f"unresolved function {name}")
        # The name alone would supply the address of a lost definition.
        if name not in symbols and not any(lo <= address < lo + size for lo, size in plan.external):
            raise ValueError(f"no source or external input defines {name}")
    elf = link_objects(check, tool, objects)
    runs = list(text_runs(plan))
    placed = ido_order.placed(check, elf, list(files), objects, runs, sections, imports, ido_order.TEXT)
    return placed, elf.stream.getvalue()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--extract", action="store_true", help="prepare local external inputs and exit")
    mode.add_argument("--mod", action="store_true", help="build a layout-compatible mod in build/mod.z64")
    args = parser.parse_args()
    if not args.extract and not BUNDLE.is_file():
        raise ValueError("missing build/pal-inputs.bin. Run python tools/setup.py with your own PAL ROM first")
    if MISSING_MODULE:
        raise ValueError(f"missing {MISSING_MODULE}. Run python tools/setup.py first")
    BUILD.mkdir(exist_ok=True)
    files, models, sections, symbols, plan = inventory()
    if args.extract:
        extract(plan)
        return
    assets = inputs(plan, BUNDLE.read_bytes())
    tool = check.compiler()
    linker_path(tool)
    print(f"Compiling {len(files)} source files and linking with IDO", flush=True)
    objects, listings = compile_all(files, models, tool)
    try:
        placed, obj = placements(files, objects, sections, symbols, plan, tool)
        linked = collect(plan, files, placed)
        verify_storage(files, objects, listings, symbols, cartridge.program(plan, linked, assets.data))
    except ValueError as exc:
        if args.mod:
            raise ValueError(f"{exc}. Mods must fit the PAL layout. See docs/modding.md") from exc
        raise
    for suffix, language in ((".c", "C"), (".s", "assembly")):
        group = [i for path in files if path.endswith(suffix) and path != ENTRY for i in files[path]]
        print(f"Linked {len(group)} {language} functions ({sum(i.size for i in group)} bytes)")
    print(f"Linked the separate {cartridge.ENTRY_SIZE}-byte entry")
    print(f"Placed {sum(map(len, linked.values()))} linked bytes, "
          f"{sum(map(len, assets.data.values()))} external bytes and "
          f"{sum(size for _, size in plan.gaps)} zero bytes in the program image", flush=True)
    output = cartridge.assemble(plan, linked, assets, mod=args.mod)
    digest = sha256(output).hexdigest()
    if not args.mod and digest != rom.ROM_HASH:
        raise ValueError(f"linked cartridge differs, SHA-256 {digest}. Use --mod for intentional changes")
    stem = "mod" if args.mod else "linked"
    report = cartridge.manifest(plan, assets.data[BOOT_DATA], "IDO", mod=args.mod)
    cartridge.write_verified(BUILD / f"{stem}.o", obj)
    cartridge.write_verified(BUILD / f"{stem}.tsv", report.encode("ascii"))
    cartridge.write_verified(BUILD / f"{stem}.z64", output)
    print(f"Built build/{stem}.z64, {len(output)} bytes, SHA-256 {digest}")
    print("Custom build. No PAL match claimed." if args.mod else "PAL SHA-256 matches.")


if __name__ == "__main__":
    try:
        main()
    except ModuleNotFoundError as error:
        sys.exit(f"build: missing {error.name}. Run python tools/setup.py --tools-only")
    except (OSError, ValueError) as error:
        sys.exit(f"build: {error}")
