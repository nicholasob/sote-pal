"""Assemble the OS parts supplied as MIPS source and verify the actual linked text."""
from collections import Counter, defaultdict
from dataclasses import replace
from io import BytesIO
from pathlib import Path
import re
import struct
import subprocess

from elftools.common.exceptions import ELFError
from elftools.elf.elffile import ELFFile

from ido_linker import link_objects
from rom import BOOT, BUILD, ROOT
from sections import DATA_NAME, DataObject

INDEX = ROOT / "docs/assembly.tsv"
DIRECTORY = ROOT / "src/os/asm"


def entry(check, tool, symbols, memory, draft=None):
    """The game entry precedes the index and has no ordinary C caller."""
    path = "src/os/asm/entry.s"
    item = check.Item("__start", BOOT, 20, path, "__start")
    r, = compare(check, [item], draft or DIRECTORY / "entry.s", tool, symbols, memory)
    r.assembly = path
    return r


class Unit(list):
    """A contiguous set of indexed routines, possibly with interior entry labels."""
    def __init__(self):
        super().__init__()
        self.entries = []


def inventory(items, rows):
    """Keep the original C owner and the assembly translation unit separate."""
    files, units = {}, defaultdict(Unit)
    names = {i.symbol for i in items.values()} | items.keys() | {"__start"}
    for row in rows:
        key, path = row["id"], row["file"]
        if key in files or key not in items or not items[key].file.startswith("src/os/"):
            raise ValueError(f"invalid or repeated OS assembly item {key}")
        if path == "src/os/asm/entry.s" or not re.fullmatch(r"src/os/asm/[a-z][a-z0-9_]*\.s", path):
            raise ValueError(f"invalid assembly path {path}")
        group = units[path]
        item = items[key]
        if group and group[-1].address + group[-1].size != item.address:
            raise ValueError(f"nonconsecutive assembly in {path} at {key}")
        if not group and item.address % 16:
            raise ValueError(f"unaligned start of assembly object {key}")
        # An address taken inside a routine may need its own C model.
        # Check the label in the object without creating an indexed row.
        label, model = row.get("label"), row.get("model")
        if label or model:
            if (not re.fullmatch(r"D_[0-9A-F]{8}", label or "")
                    or not re.fullmatch(r"[a-zA-Z_]\w*", model or "")
                    or model in names or DATA_NAME.fullmatch(model)):
                raise ValueError(f"invalid model label in {key}")
            address = int(label[2:], 16)
            end = item.address + item.size
            if address % 4 or not item.address < address < end:
                raise ValueError(f"entry {label} outside {key}")
            group.entries.append(replace(item, id=label, symbol=model, address=address, size=end-address))
            names.add(model)
        files[key] = path
        group.append(item)
    return files, units


def instructions(expanded):
    """Accept labels, procedure boundaries and instructions in the preprocessed source."""
    code, procedure, table = [], None, False
    for line in expanded.splitlines():
        line = line.strip()
        if not line or re.match(r'^#\s*\d+', line):
            continue
        if not procedure and line == ".rdata" and not table:
            table = True
            code.append(line)
            continue
        if table:
            # Data may describe priorities and local code labels. Keep raw
            # instruction encodings and absolute destinations out of .text.
            if not (re.fullmatch(r"[a-zA-Z_.$]\w*:", line)
                    or re.fullmatch(r"\.byte\s+[0-9(), *+]+", line)
                    or re.fullmatch(r"\.word\s+[a-zA-Z_.$]\w*", line)):
                raise ValueError(f"unexpected assembly data {line[:80]}")
            code.append(line)
            continue
        if not (re.fullmatch(r"\.text|\.set\s+(?:noat|at|noreorder|reorder)", line)
                or re.fullmatch(r"\.(?:globl|ent|end)\s+[a-zA-Z_]\w*", line)
                or re.fullmatch(r"(?:[a-zA-Z_.$]\w*|\d+):", line)
                or re.fullmatch(r"[a-zA-Z][a-zA-Z0-9_.]*(?:\s+[^:;#=]*)?", line)):
            raise ValueError(f"unexpected assembly statement {line[:80]}")
        fields = line.split()
        if fields[0] == ".ent":
            if procedure:
                raise ValueError(f"nested assembly procedure {fields[1]}")
            procedure = fields[1]
        elif fields[0] == ".end":
            if procedure != fields[1]:
                raise ValueError(f"wrong procedure end at {fields[1]}")
            procedure = None
        elif not procedure and not line.startswith("."):
            raise ValueError(f"assembly outside procedure: {line[:80]}")
        code.append(line)
    if procedure:
        raise ValueError(f"missing end of {procedure}")
    return "\n".join(code) + "\n"


def assemble(check, source, tool):
    if not source.is_file():
        raise ValueError(f"missing assembly source {source.name}")
    cc, env = tool
    # IDO's driver otherwise selects a 64-bit ABI for -mips3. Give the
    # instruction-set option to the assembler and keep 32-bit objects.
    flags = [str(cc), "-non_shared", "-G", "0", "-mips2", "-Wab,-mips3"]
    with check.CompilerDirectory(dir=BUILD) as folder:
        def run(*args, cwd=ROOT):
            p = check.run_compiler([*flags, *args], env, folder, cwd=cwd)
            if p.returncode or p.stderr:
                log = (p.stderr or p.stdout).decode("utf-8", "replace")
                raise ValueError(f"assembler exit {p.returncode}: {' '.join(log.split())[:300]}")
            return p.stdout

        path = source.resolve().relative_to(ROOT).as_posix()
        headers = DIRECTORY.relative_to(ROOT).as_posix()
        data = run("-E", "-I" + headers, path)
        local = Path(folder)
        # IDO records its input path in .mdebug. Keep the relative
        # source name stable inside this invocation's private directory.
        expanded = local / headers / source.name
        expanded.parent.mkdir(parents=True)
        expanded.write_text(instructions(data.decode("ascii")), encoding="ascii", newline="\n")
        run("-c", expanded.relative_to(local).as_posix(), "-o", "program.o", cwd=local)
        return (local / "program.o").read_bytes()


def references(check, obj, symbols, entry):
    """Keep RAM addresses and direct jumps relocatable even if the bytes match."""
    text = obj.get_section_by_name(".text").data()
    table = obj.get_section_by_name(".symtab")
    names = {s.name for s in table.iter_symbols()
             if s["st_shndx"] == "SHN_UNDEF" and s["st_info"]["bind"] == "STB_GLOBAL"}
    check.canonical_imports(names, symbols)
    refs, imports, pairs = {}, {}, Counter()
    reloc = obj.get_section_by_name(".rel.text")
    if reloc:
        if (reloc["sh_info"] != obj.get_section_index(".text")
                or reloc["sh_link"] != obj.get_section_index(".symtab")):
            raise ValueError("invalid assembly relocation table")
        for r in reloc.iter_relocations():
            pos, kind = r["r_offset"], r["r_info_type"]
            if pos % 4 or pos + 4 > len(text) or pos in refs or kind not in (4, 5, 6):
                raise ValueError("invalid assembly text relocation")
            refs[pos] = kind
            s = table.get_symbol(r["r_info_sym"])
            if kind in (5, 6):
                pairs[r["r_info_sym"]] += 1 if kind == 5 else -1
            if s["st_shndx"] == "SHN_UNDEF":
                if s["st_info"]["bind"] != "STB_GLOBAL":
                    raise ValueError(f"unresolved local assembly reference {s.name}")
                imports[s.name] = check.resolved_address(s, symbols, call=kind == 4)
            elif kind == 4 and s["st_shndx"] != obj.get_section_index(".text"):
                raise ValueError("assembly jump outside text")
    for pos in range(0, len(text), 4):
        word, = struct.unpack_from(">I", text, pos)
        op, imm = word >> 26, word & 0xFFFF
        if op in (2, 3) and refs.get(pos) != 4:
            raise ValueError(f"unrelocated assembly jump at +0x{pos:X}")
        # A plain 0x8000 is also the cache index base, a sign bit or a
        # segment selector. In the entry it instead points to the loader.
        if op == 15 and (0x8000 < imm <= 0x8040 or (entry and imm == 0x8000)):
            raise ValueError(f"unrelocated RAM address at +0x{pos:X}")
    if any(pairs.values()):
        raise ValueError("unpaired assembly reference")
    if imports.keys() != names:
        raise ValueError("unused assembly import")
    if entry and (len(imports) != 2 or sum(bool(DATA_NAME.fullmatch(k)) for k in imports) != 1):
        raise ValueError("entry lacks a symbolic code or stack reference")
    return imports


def inspect_object(check, unit, data, symbols, pool):
    """Validate procedure starts and sizes before ld loses the input symbol sizes."""
    obj = ELFFile(BytesIO(data))
    if obj.elfclass != 32 or obj.little_endian or obj["e_machine"] != "EM_MIPS" or obj["e_type"] != "ET_REL":
        raise ValueError("expected a big-endian ELF32 MIPS assembly object")
    for section in obj.iter_sections():
        if section["sh_flags"] & 2 and section.data_size and section.name not in (".text", ".reginfo", ".rodata"):
            raise ValueError(f"unexpected assembly storage {section.name}")
    origin = unit[0].address
    length = unit[-1].address + unit[-1].size - origin
    text = obj.get_section_by_name(".text")
    if text is None or text.data_size != ((length + 15) & ~15) or any(text.data()[length:]):
        raise ValueError(f"wrong text extent or alignment at {origin:08X}")
    index = obj.get_section_index(".text")
    declared = {i.symbol: (i.address - origin, i.size) for i in unit}
    interior = {e.id: e.address for e in getattr(unit, "entries", ())}
    imports = references(check, obj, symbols, origin == BOOT)
    labels, actual = {}, {}
    for sym in obj.get_section_by_name(".symtab").iter_symbols():
        if sym["st_shndx"] == "SHN_ABS" and sym["st_info"]["type"] != "STT_FILE":
            raise ValueError(f"unexpected assembly constant {sym.name}")
        if sym["st_info"]["bind"] != "STB_GLOBAL" or sym["st_shndx"] == "SHN_UNDEF":
            continue
        if (sym["st_shndx"] == index and sym["st_info"]["type"] == "STT_NOTYPE"
                and sym.name in interior and not sym["st_size"] and sym.name not in labels):
            labels[sym.name] = origin + sym["st_value"]
        elif (sym["st_shndx"] == index and sym["st_info"]["type"] == "STT_FUNC"
                and sym.name not in actual):
            actual[sym.name] = (sym["st_value"], sym["st_size"])
        else:
            raise ValueError(f"unexpected assembly definition {sym.name}")
    if labels != interior:
        raise ValueError(f"wrong assembly interior labels at {origin:08X}")
    if actual != declared:
        raise ValueError(f"wrong assembly functions, offsets or sizes at {origin:08X}")

    bases = {".text": origin}
    rodata = obj.get_section_by_name(".rodata")
    if pool:
        base, size = pool
        if not rodata or rodata.data_size != ((size + 15) & ~15) or any(rodata.data()[size:]):
            raise ValueError("wrong assembly .rodata extent or alignment")
        bases[".rodata"] = base
    elif rodata and rodata.data_size:
        raise ValueError("unmapped assembly .rodata")
    return obj, imports, bases, length, interior


def linked_text(check, unit, data, tool, symbols, memory, pool):
    """Resolve the named imports and compare the result of IDO's final link."""
    obj, imports, bases, length, interior = inspect_object(check, unit, data, symbols, pool)
    text = obj.get_section_by_name(".text")
    origin = bases[".text"]
    elf = link_objects(check, tool, [data], imports, bases, unit[0].symbol)
    linked = elf.get_section_by_name(".text")
    if not linked or linked["sh_addr"] != origin or linked.data_size != text.data_size:
        raise ValueError(f"wrong linked assembly extent at {origin:08X}")
    names = {s.name: s["st_value"] for s in elf.get_section_by_name(".symtab").iter_symbols()
             if s["st_shndx"] == elf.get_section_index(".text") and s["st_info"]["type"] == "STT_FUNC"}
    # ld promotes global text labels to STT_FUNC, including the return
    # address that as1 recorded as an interior STT_NOTYPE symbol.
    if names != ({i.symbol: i.address for i in unit} | interior):
        raise ValueError(f"wrong linked assembly definitions at {origin:08X}")
    tables = {}
    if pool:
        base, size = pool
        rodata = obj.get_section_by_name(".rodata")
        section = elf.get_section_by_name(".rodata")
        if not section or section["sh_addr"] != base or section.data_size != rodata.data_size:
            raise ValueError("wrong linked assembly table position")
        body = section.data()
        issue = check.byte_difference("linked assembly .rodata", base, body,
                                      memory[base-BOOT:base-BOOT+len(body)])
        if issue:
            raise ValueError(issue)
        owner, objects = table_owner(check, obj, unit, base, body[:size])
        tables[owner.id] = ((base, body[:size]),), objects
    return linked.data()[:length], tables


def table_owner(check, obj, unit, base, data):
    """Require a table of relocated destinations within one assembled function."""
    reloc = obj.get_section_by_name(".rel.rodata")
    if not reloc or reloc["sh_info"] != obj.get_section_index(".rodata"):
        raise ValueError("assembly table lacks label relocations")
    symbols = obj.get_section(reloc["sh_link"])
    targets = set()
    for r in reloc.iter_relocations():
        pos = r["r_offset"]
        sym = symbols.get_symbol(r["r_info_sym"])
        if (r["r_info_type"] != 2 or sym["st_shndx"] != obj.get_section_index(".text")
                or pos % 4 or pos + 4 > len(data) or pos in targets):
            raise ValueError("invalid assembly table relocation")
        targets.add(pos)
    if not targets or targets != set(range(min(targets), len(data), 4)):
        raise ValueError("noncontiguous assembly jump table")
    # The first relocated word separates the priority bytes from the
    # handler addresses. ECOFF gives both local labels but no sizes.
    labels = defaultdict(dict)
    check.static_procedures(obj, labels)
    positions = sorted({0, min(targets)})
    objects = []
    for pos, end in zip(positions, [*positions[1:], len(data)]):
        name = labels[".rodata"].get(pos)
        if not name:
            raise ValueError(f"missing assembly table label at {base + pos:08X}")
        address = DATA_NAME.fullmatch(name)
        if address and int(address[1], 16) != base + pos:
            raise ValueError(f"private assembly definition {name} at {base + pos:08X}")
        objects.append(DataObject(name, base + pos, end - pos, ".rodata", True))
    dest = [struct.unpack_from(">I", data, p)[0] for p in targets]
    for i in unit:
        if all(i.address <= pc < i.address + i.size and not pc % 4 for pc in dest):
            return i, tuple(objects)
    raise ValueError("nonlocal assembly jump targets")


def compare(check, unit, source, tool, symbols, memory, table=None, *, originals=None):
    """Return one independent instruction comparison per assembly procedure."""
    try:
        saved = originals.get(source, "src/os/asm/" + source.name, tool) if originals is not None else None
        data = saved[0] if saved else assemble(check, source, tool)
        body, tables = linked_text(check, unit, data, tool, symbols, memory, table)
    except (OSError, ValueError, ELFError, struct.error, subprocess.TimeoutExpired) as exc:
        return [check.Result(i, error=str(exc)) for i in unit]

    results = []
    for item in unit:
        start = item.address - unit[0].address
        actual = body[start:start + item.size]
        base = item.address - BOOT
        expected = memory[base:base + item.size]
        differences = tuple(k for k in range(0, item.size, 4)
                            if actual[k:k+4] != expected[k:k+4])
        initialized, objects = tables.get(item.id, ((), ()))
        results.append(check.Result(item, actual, differences=differences, initialized=initialized,
                                    assembly_objects=objects))
    return results


def combine(check, compiled, models, units, tool, symbols, sections, memory, overrides, pool, *, originals=None):
    """Use one text source per item, retaining only validated C data."""
    def run(file):
        source = overrides.get(file, DIRECTORY / Path(file).name)
        return compare(check, units[file], source, tool, symbols, memory, sections.get((file, ".rodata")),
                       originals=originals)

    results = {r.item.id: r for group in pool.map(run, sorted(set(models.values()))) for r in group}
    output = []
    for c in compiled:
        key = c.item.id
        if key not in models:
            output.append(c)
            continue
        r = results[key]
        r.assembly = models[key]
        if c.passed:
            r.error = "exact C available, remove this item from docs/assembly.tsv"
        elif c.model_storage is None:
            r.error = f"invalid C model or storage in {c.item.file}: {c.error or 'incomplete unit'}"
        if r.passed:
            data, r.objects = c.model_storage
            r.initialized += data
            r.labels = tuple((e.id, e.address) for e in units[r.assembly].entries
                             if r.item.address < e.address < r.item.address + r.item.size)
        else:
            r.initialized = ()
            r.assembly_objects = ()
        output.append(r)
    return output
