"""Compile C, assemble listed OS procedures and compare their linked bytes with PAL."""
import argparse
import atexit
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
import csv
from dataclasses import dataclass
from io import BytesIO
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import time

from rom import BOOT, BUILD, CODE_END, MAIN, MAIN_HASH, ROOT, decode, image, loader_parts, original

# A clean checkout can display the command list before setup installs wheels.
MISSING_MODULE = None
try:
    from export import disasm
    import assembly
    from ido_storage import object_sizes
    from inline_test import constant_return, fixed_arguments, without_body
    from sections import (ACCESS, DATA_NAME, LOAD, bss_layout, byte_difference, check_buffers, check_pool, check_storage,
                          check_switch, index_stride, indexed_access, linker_addresses, literal_region, mapping,
                          unmapped_storage, written_register)
    from elftools.elf.elffile import ELFFile
    from elftools.common.exceptions import ELFError
    from rabbitizer import Instruction
except ModuleNotFoundError as error:
    if __name__ != "__main__" or error.name not in ("rabbitizer", "elftools", "unicorn"):
        raise
    MISSING_MODULE = error.name

INDEX = ROOT / "docs/items.tsv"
FLAGS = ["-non_shared", "-G", "0", "-mips2", "-O2", "-Wab,-r4300_mul", "-c"]
WORD = struct.Struct(">I")
RETURN_STUB = struct.pack(">II", 0x03E00008, 0)  # jr ra, nop


@dataclass(frozen=True)
class Item:
    id: str
    address: int
    size: int
    file: str
    symbol: str


@dataclass
class Result:
    item: Item
    actual: bytes | None = None
    error: str = ""
    differences: tuple = ()
    unlinked_size: int | None = None
    initialized: tuple = ()
    objects: tuple = ()
    assembly: str = ""
    model_storage: tuple | None = None
    labels: tuple = ()
    private: bool = False
    assembly_objects: tuple = ()

    @property
    def passed(self):
        return self.actual is not None and not self.error and not self.differences


def read_table(path):
    with path.open(encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def inventory(rows):
    items = {}
    symbols = {}
    end = BOOT
    for row in rows:
        a, n = int(row["vram"], 16), int(row["size"])
        item = Item(row["id"], a, n, row["file"], row["symbol"])
        if (item.id != f"func_{a:08X}" or a < end or a % 4 or n < 8 or n % 4
                or not (0x80000450 <= a < a+n <= 0x80001268 or MAIN <= a < a+n <= CODE_END)):
            raise ValueError(f"invalid or overlapping range at {item.id}")
        if not re.fullmatch(r"src/(?:[\w-]+/)*[\w-]+\.c", item.file):
            raise ValueError(f"invalid path {item.file}")
        if not re.fullmatch(r"[a-zA-Z_]\w*", item.symbol) or DATA_NAME.fullmatch(item.symbol):
            raise ValueError(f"invalid symbol {item.symbol}")
        for name in {item.id, item.symbol}:
            if name in symbols:
                raise ValueError(f"ambiguous name {name}")
            symbols[name] = a
        items[item.id] = item
        end = a + n
    if not items:
        raise ValueError("empty item table")
    return items, symbols


def msys_bin(env):
    # PowerShell can expose cmd/git.exe, Git Bash mingw64/bin/git.exe.
    # A launcher earlier in PATH may also be unrelated to the real install.
    path = env.get("PATH", "")
    git = shutil.which("git", path=path)
    choices = []
    if git:
        base = Path(git).resolve().parent.parent
        choices += [base / "usr/bin", base.parent / "usr/bin"]
    choices.extend(Path(p.strip('"')) for p in path.split(os.pathsep) if p)
    choices.append(Path(env.get("PROGRAMFILES") or "C:/Program Files") / "Git/usr/bin")
    for folder in choices:
        if folder.is_absolute() and (folder / "msys-2.0.dll").is_file():
            return folder
    raise ValueError("missing msys-2.0.dll from Git for Windows (see README.md)")


def compiler():
    exe = "cc.exe" if os.name == "nt" else "cc"
    cc = Path(os.environ.get("SOTE_CC") or ROOT / "toolchain/ido5.3" / exe).resolve()
    if not cc.is_file():
        raise ValueError(f"missing compiler {cc} (see README.md)")
    env = os.environ.copy()
    if os.name == "nt":
        usr = msys_bin(env)
        env["PATH"] = os.pathsep.join(filter(None, (str(usr), env.get("PATH"))))
    return cc, env


def compiler_flags(dest):
    """Choose one recipe from the indexed translation unit, including for drafts."""
    flags = FLAGS.copy()
    profile = {"os": "-O1", "audio": "-O3"}.get(Path(dest).parts[1], "-O2")
    if dest in ("src/libc/print.c", "src/libc/print_int.c", "src/libc/print_float.c"):
        profile = "-O1"
    if dest in ("src/libc/wide_integer.c", "src/libc/wide_float.c"):
        # 64-bit instructions with the 32-bit argument convention.
        index = flags.index("-mips2")
        flags[index:index+1] = ["-mips3", "-32"]
        profile = "-O1"
    # The Controller Pak library uses MIPS I load delays and optimized loops.
    if dest.startswith("src/os/pak_") or dest in ("src/os/pfs.c", "src/os/pfs_io.c"):
        flags[flags.index("-mips2")] = "-mips1"
        profile = "-O2"
    flags[flags.index("-O2")] = profile
    return flags


_msys = threading.local()


def run_compiler(cmd, env, temp, *, cwd=ROOT):
    """Use one writable MSYS root per compiling thread on Windows."""
    if os.name == "nt":
        # CFE spills preprocessed input above 32 KiB under the MSYS root
        # even with TMPDIR set. The DLL's location determines that root.
        runtime = Path(env["PATH"].split(os.pathsep, 1)[0]) / "msys-2.0.dll"
        if getattr(_msys, "runtime", None) != runtime:
            root = CompilerDirectory(prefix="msys-", dir=Path(temp).parent)
            atexit.register(root.cleanup)
            private = Path(root.name, "usr", "bin")
            private.mkdir(parents=True)
            Path(root.name, "tmp").mkdir()
            shutil.copyfile(runtime, private / runtime.name)
            _msys.runtime, _msys.bin = runtime, str(private)
        env = dict(env, PATH=_msys.bin + os.pathsep + env["PATH"], TMPDIR="/tmp")
    return subprocess.run(cmd, cwd=cwd, env=env, capture_output=True, timeout=30)


class CompilerDirectory(tempfile.TemporaryDirectory):
    def cleanup(self):
        # Windows can briefly retain a handle on the private MSYS DLL
        # after IDO returns. Retry only removal of this invocation's files.
        if os.name == "nt":
            for delay in (0.01, 0.05, 0.2, 0.5):
                try:
                    return super().cleanup()
                except PermissionError:
                    time.sleep(delay)
        super().cleanup()


def compile_file(source, dest, tool, *, diagnostic=False, variant=None, listing=False, os_asm=False):
    cc, env = tool
    flags = compiler_flags(dest)
    if os_asm:
        flags.append("-DSOTE_OS_ASM")
    if diagnostic:
        flags[flags.index("-O3")] = "-O2"
    cmd = [str(cc), *flags, "-Isrc", "-I" + str(Path(dest).parent.as_posix()),
           source.resolve().relative_to(ROOT).as_posix(), "-o", "match.o"]
    # IDO's Windows port uses MSYS paths. Use a short, relative path for every argument.
    with CompilerDirectory(dir=BUILD) as temp:
        target = Path(temp, "match.o")
        cmd[-1] = target.relative_to(ROOT).as_posix()
        if variant is not None:
            draft = Path(temp, source.name)
            draft.write_text(variant, encoding="utf-8", newline="\n")
            # A quoted include in the original draft searches its own
            # directory before either -I path. Keep that order for probes.
            cmd.insert(cmd.index("-Isrc"), "-I" + source.resolve().parent.relative_to(ROOT).as_posix())
            cmd[-3] = draft.relative_to(ROOT).as_posix()
        if listing:
            # Give ugen the same listing option as -S, while continuing
            # through the assembler. Both outputs describe this exact input.
            text = target.with_suffix(".s")
            cmd.insert(1, "-Wc,-l," + text.relative_to(ROOT).as_posix())
        result = run_compiler(cmd, env, temp)
        if result.returncode or not target.exists():
            log = (result.stderr or result.stdout).decode("utf-8", "replace")
            raise ValueError(f"compiler exit {result.returncode}: {' '.join(log.split())[:500]}")
        data = target.read_bytes()
        return (data, text.read_bytes()) if listing else data


def data_object(file, source, tool, sections, memory):
    """Compile initialized storage with neither functions nor imported bytes."""
    obj, listing = compile_file(source, file, tool, listing=True)
    return obj, initialized_unit(file, obj, listing, sections, memory)


def initialized_unit(file, obj, listing, sections, memory):
    elf = ELFFile(BytesIO(obj))
    section = sections.data_kinds[file]
    data = elf.get_section_by_name(section)
    flags = 3 if section == ".data" else 2
    table = elf.get_section_by_name(".symtab")
    if (elf.elfclass != 32 or elf.little_endian or elf["e_machine"] != "EM_MIPS" or elf["e_type"] != "ET_REL"
            or not data or not table or data["sh_type"] != "SHT_PROGBITS" or data["sh_flags"] != flags):
        raise ValueError(f"invalid initialized data unit {file}")
    index = elf.get_section_index(section)
    for sec_idx, part in enumerate(elf.iter_sections()):
        if part["sh_type"] in ("SHT_REL", "SHT_RELA") or (
                part["sh_flags"] & 2 and sec_idx != index and part.name != ".reginfo" and part.data_size):
            raise ValueError(f"unexpected {part.name} in data unit {file}")
    for idx, sym in enumerate(table.iter_symbols()):
        if idx == 0:
            continue
        if sym["st_info"]["bind"] == "STB_LOCAL":
            if sym["st_info"]["type"] == "STT_FILE" and not sym["st_size"]:
                continue
            # IDO includes the rounded section length in the section symbol.
            if (sym["st_info"]["type"] == "STT_SECTION" and sym["st_shndx"] == index
                    and sym.name in ("", section) and sym["st_value"] == 0
                    and sym["st_size"] in (0, data.data_size)):
                continue
        if (not sym.name or sym["st_info"]["type"] != "STT_OBJECT"
                or sym["st_info"]["bind"] != "STB_GLOBAL" or sym["st_shndx"] != index):
            raise ValueError(f"unexpected data symbol {sym.name or idx}")
    private = defaultdict(dict)
    if static_procedures(elf, private) or any(private.values()):
        raise ValueError(f"private definition in data unit {file}")
    extents = object_sizes(elf, table, private, sections, file, lambda: listing)
    initialized, _, _, objects = check_storage(file, elf, table, sections, memory, extents, private, {}, {}, set())
    if section == ".rodata":
        fragments = []
        if error := check_pool(file, data.data(), sections, {}, {}, memory, fragments, 0):
            raise ValueError(error)
        initialized += tuple(fragments)
    origin = sections[file, section][0]
    if set(extents[section]) != {obj.address - origin for obj in objects}:
        raise ValueError(f"anonymous storage in data unit {file}")
    names = {obj.name for obj in objects}
    expected = {symbol for sites in sections.data_sites.values()
                for _, _, storage, symbol in sites if storage == file}
    by_name = {obj.name: obj for obj in objects}
    for symbol, owner in sections.data_words.items():
        if owner != file:
            continue
        word = by_name.get(symbol)
        if not word or word.size != 4 or symbol in expected:
            raise ValueError(f"invalid scalar definition {symbol}")
        direct = [obj for obj in objects if obj.name in expected]
        if (not any(obj.address + obj.size == word.address for obj in direct)
                or not any(obj.address == word.address + 4 for obj in direct)):
            raise ValueError(f"unbounded scalar definition {symbol}")
    expected.update(sym for sym, owner in sections.data_words.items() if owner == file)
    if names != expected:
        missing = sorted(expected - names)
        if missing:
            raise ValueError(f"no definition of {missing[0]} in {file}")
        extra = sorted(names - expected)
        raise ValueError(f"unreferenced definition {extra[0]} in {file}")
    if not objects or len(names) != len(objects) or len(initialized) != 1:
        raise ValueError(f"incomplete initialized data unit {file}")
    return initialized[0], objects


def linked_storage(file, obj, listing, group, sections, symbols, memory):
    """Check IDO's storage declarations against the layout used at link time."""
    if file in sections.data_units:
        return initialized_unit(file, obj, listing, sections, memory)[1]
    if not any((file, kind) in sections for kind in (".bss", ".data", ".rodata")):
        return ()
    elf = ELFFile(BytesIO(obj))
    if file in sections.buffer_units:
        return check_buffers(file, elf, sections)
    table = elf.get_section_by_name(".symtab")
    private = defaultdict(dict)
    static_procedures(elf, private)
    extents = object_sizes(elf, table, private, sections, file, lambda: listing)
    entries = {item.address - group[0].address: item.address for item in group}
    _, _, _, objects = check_storage(file, elf, table, sections, memory, extents,
                                     private, symbols, entries, set())
    return objects


def data_references(item, start, code, relocs, sections):
    """An absolute constant does not establish a link to a named definition."""
    relocated = {off - start for off, _, _ in relocs if start <= off < start + len(code)}
    for hi, lo, file, symbol in getattr(sections, "data_sites", {}).get(item.id, ()):
        actual = [(off - start, kind, sym.name, sym["st_shndx"])
                  for off, kind, sym in relocs if off - start in (hi, lo)]
        if sorted(actual) != [(hi, 5, symbol, "SHN_UNDEF"), (lo, 6, symbol, "SHN_UNDEF")]:
            return f"missing reference to {symbol} from {item.id}"
        if file not in sections.verified_data:
            return f"unverified data unit {file}"
        _, objects = sections.verified_data[file]
        match = [obj for obj in objects if obj.name == symbol]
        if len(match) != 1:
            return f"missing definition of {symbol} in {file}"
        obj = match[0]
        word, = WORD.unpack_from(code, lo)
        for addr, width, stride in external_uses(code, hi, lo, obj.address, word, relocated):
            if width:
                if not indexed_access(addr, width, stride, obj.address, obj.address + obj.size):
                    return f"access outside {symbol} from {item.id} at {addr:08X}"
            elif stride:
                if (obj.size < abs(stride)
                        or not indexed_access(addr, 0, stride, obj.address, obj.address + obj.size)):
                    return f"indexed access outside {symbol} from {item.id}"
    return ""


def canonical_imports(imports, symbols):
    """IDs select items, but a linker must see their actual symbol names."""
    for name, address in symbols.items():
        if name.startswith(("func_", "D_")):
            continue
        old = f"func_{address:08X}"
        if old in imports and symbols.get(old) == address:
            raise ValueError(f"obsolete reference {old}, use {name}")


def resolved_address(sym, symbols, call=False):
    name = sym.name
    defined = sym["st_shndx"] != "SHN_UNDEF"
    address = DATA_NAME.fullmatch(name)
    if address:
        if defined:
            raise ValueError(f"unmapped definition {name}")
        if call:
            raise ValueError(f"unmapped call to {name}")
        if sym["st_info"]["type"] == "STT_FUNC":
            raise ValueError(f"function used as data {name}")
        # A suffix names a distinct linker endpoint. Require its own
        # observed LUI/ADDIU pair even when the value lies inside RAM.
        if address[2] is None and 0x80000000 <= int(address[1], 16) < 0x80400000:
            return int(address[1], 16)
    if defined and (sym["st_info"]["type"] != "STT_FUNC" or name not in symbols):
        raise ValueError(f"unmapped definition {name}")
    if name in symbols:
        return symbols[name]
    raise ValueError(f"unmapped symbol {name}")


def static_procedures(elf, storage=None):
    """Read ECOFF procedure ranges and optionally collect private storage offsets."""
    debug = elf.get_section_by_name(".mdebug")
    if not debug or debug.data_size < 96:
        return {}
    data = debug.data()
    header = struct.unpack_from(">24I", data)
    if header[0] >> 16 != 0x7009 or not header[18]:
        return {}

    def block(count, offset, width):
        begin = offset - debug["sh_offset"]
        end = begin + width * count
        if not 0 <= begin <= end <= len(data):
            raise ValueError("invalid IDO debug table")
        return data[begin:end]

    entries = list(struct.iter_unpack(">III", block(header[8], header[9], 12)))
    strings = block(header[14], header[15], 1)
    procedures = {}
    for fd in struct.iter_unpack(">18I", block(header[18], header[19], 72)):
        base, size, first, count = fd[2:6]
        if first + count > len(entries) or base + size > len(strings):
            raise ValueError("invalid IDO file descriptor")
        for i, (name_index, length, flags) in enumerate(entries[first:first+count]):
            if storage is not None and flags >> 21 in (0x4F, 0x42, 0x43):  # stStatic
                section = {0x4F: ".rodata", 0x42: ".data", 0x43: ".bss"}[flags >> 21]
                begin = base + name_index
                label = strings[begin:strings.index(b"\0", begin, base + size)].decode("ascii")
                if length in storage[section]:
                    raise ValueError(f"duplicate private definition at {section}+{length:#x}")
                storage[section][length] = label  # st_value is the offset for objects
                continue
            start = flags & 0xFFFFF
            if flags >> 21 != 0x101 or start >= i:  # stEnd, scText
                continue
            name, offset, kind = entries[first + start]
            if kind >> 21 != 0x1C1 or name != name_index:  # stStaticProc, scText
                continue
            begin = base + name
            label = strings[begin:strings.index(b"\0", begin, base + size)].decode("ascii")
            if label in procedures:
                raise ValueError(f"duplicate static procedure {label}")
            procedures[label] = (offset, length)
    return procedures


def referenced_text(elf, symtab, ranges):
    """Find local calls and callbacks in the indexed code of this unit.

    An unplaced data pointer or a call in an extra function cannot verify
    an otherwise dead helper. Data relocations are not linked by this checker.
    """
    targets = set()
    for table in elf.iter_sections():
        if table["sh_type"] != "SHT_REL" or table["sh_info"] != elf.get_section_index(".text"):
            continue
        data = elf.get_section(table["sh_info"]).data()
        high = defaultdict(list)
        for r in table.iter_relocations():
            symbol = symtab.get_symbol(r["r_info_sym"])
            if symbol["st_shndx"] != table["sh_info"]:
                continue
            base = symbol["st_value"]
            pos = r["r_offset"]
            owner = next((p for p, n in ranges if p <= pos < p + n), None)
            if owner is None:
                continue
            word, = WORD.unpack_from(data, pos)
            kind = r["r_info_type"]
            if kind == 4 and word >> 26 == 3:
                targets.add(base + ((word & 0x03FFFFFF) << 2))
            elif kind == 5:
                high[owner, r["r_info_sym"]].append(base + ((word & 0xFFFF) << 16))
            elif kind == 6:
                lo = (word & 0x7FFF) - (word & 0x8000)
                targets.update(h + lo for h in high.pop((owner, r["r_info_sym"]), []))
    return targets


def external_uses(code, high, low, address, word, relocated):
    """Direct references and displacements from a retained extern address."""
    width = ACCESS.get(word >> 26, 1)
    yield address, width, index_stride(code, high, low, width)
    if word >> 26 != 9:
        return
    base = (word >> 16) & 31
    if low >= 4 and Instruction(WORD.unpack_from(code, low - 4)[0]).hasDelaySlot():
        return
    # Track values in the straight-line block, including its delay slot.
    # An upper half and the eventual load can be separated by unrelated
    # scheduled instructions. Stop tracking any register on reassignment.
    offsets = {base: 0}
    constants = {0: 0}
    delay = False
    for pos in range(low + 4, len(code), 4):
        op, = WORD.unpack_from(code, pos)
        insn = Instruction(op)
        kind = op >> 26
        rs, rt = (op >> 21) & 31, (op >> 16) & 31
        imm = (op & 0x7FFF) - (op & 0x8000)
        dst = written_register(insn)
        constant = relative = None
        if pos not in relocated:
            if kind in ACCESS and rs in offsets and kind != 9:
                yield (address + offsets[rs] + imm) & 0xFFFFFFFF, ACCESS[kind], 0
            elif kind == 15:  # lui
                constant = (op & 0xFFFF) << 16
            elif kind == 9:  # addiu
                if rs in constants:
                    constant = constants[rs] + imm
                if rs in offsets:
                    relative = offsets[rs] + imm
            elif op & 0xFC00003F in (0x20, 0x21, 0x2D):  # add, addu, daddu
                if rs in offsets and rt in constants:
                    relative = offsets[rs] + constants[rt]
                elif rt in offsets and rs in constants:
                    relative = offsets[rt] + constants[rs]
        if dst:
            offsets.pop(dst, None)
            constants.pop(dst, None)
            if relative is not None:
                offsets[dst] = relative
            if constant is not None:
                constants[dst] = constant
        if delay or not offsets:
            break
        delay = insn.hasDelaySlot()


def relocate(item, start, code, relocs, symbols, elf, sections, memory, local_targets, table, pool_error,
             linked, numeric_start, constants):
    """Apply REL addends. Never borrow bytes, addresses or mask bits from target code."""
    pending = defaultdict(list)
    paired = {}
    relocated = {pos - start for pos, _, _ in relocs if start <= pos < start + len(code)}
    switches = {addr: n for (file, key), (addr, n) in sections.items()
                if file == item.file and key.startswith(f".switch.{item.address:08X}.")}
    local_ranges = [(kind, *sections[item.file, kind])
                    for kind in (".rodata", ".strings", ".data", ".bss")
                    if (item.file, kind) in sections]
    seen = set()
    issue = ""

    def put_half(i, value):
        struct.pack_into(">H", code, i + 2, value & 0xFFFF)

    for offset, kind, sym in relocs:
        i = offset - start
        if not 0 <= i < len(code):
            continue
        name = sym.name
        word, = WORD.unpack_from(code, i)
        if kind == 4:  # R_MIPS_26
            addend = (word & 0x03FFFFFF) << 2
            if name == ".text":
                if start <= addend < start + len(code):
                    target = item.address + addend - start
                elif addend in local_targets and word >> 26 == 3:
                    target = local_targets[addend]
                else:
                    raise ValueError(f"local jump outside {item.id}")
            else:
                target = resolved_address(sym, symbols, call=True) + addend
            if target % 4 or (target ^ (item.address+i+4)) & 0xF0000000:
                raise ValueError("unrepresentable jump target")
            WORD.pack_into(code, i, (word & 0xFC000000) | ((target >> 2) & 0x03FFFFFF))
        elif kind == 5:  # R_MIPS_HI16 uses the signed addend of its matching LO16.
            pending[name].append((i, ((word & 0x7FFF) - (word & 0x8000)) << 16))
        elif kind == 6:
            lo, = struct.unpack_from(">h", code, i + 2)
            section_index = sym["st_shndx"]
            named = sym["st_info"]["type"] == "STT_OBJECT" and isinstance(section_index, int)
            # One LUI may serve consecutive stores or both halves of a double.
            if pending[name]:
                paired[name] = pending[name]
            highs = paired.get(name, [])
            if name == ".text":
                # IDO takes the address of a static callback via a section-relative pair.
                targets = {local_targets.get((hi + lo) & 0xFFFFFFFF) for _, hi in pending[name]}
                if None in targets or len(targets) != 1:
                    raise ValueError(f"unmapped local procedure at +0x{i:X}")
                target = targets.pop()
                for hi_pos, _ in pending.pop(name):
                    put_half(hi_pos, (target + 0x8000) >> 16)
                put_half(i, target)
                continue
            storage = elf.get_section(section_index).name if named else name
            if storage in (".data", ".bss") and (named or sym["st_info"]["type"] == "STT_SECTION"):
                # A global object must meet the same address limits as a static.
                if (item.file, storage) not in sections:
                    raise ValueError(f"unmapped section {storage} in {item.file}")
                origin, size = sections[item.file, storage]
                # IDO reports size 5 for the initialized 24-byte manager
                # in os/pi.c. Bound references by the verified section.
                displacement = sym["st_value"] if named else 0
                base = origin + displacement
                width = ACCESS.get(word >> 26)
                if width is None or not highs:
                    raise ValueError(f"unsupported {storage} reference at +0x{i:X}")
                for high, hi in highs:
                    stride = index_stride(code, high, i, width)
                    if not indexed_access(displacement + hi + lo, width, stride, 0, size):
                        raise ValueError(f"reference outside {storage} at +0x{i:X}")
            elif sym["st_info"]["type"] == "STT_SECTION" or named:
                pool = elf.get_section(section_index)
                if pool.name != ".rodata" or (item.file, pool.name) not in sections:
                    raise ValueError(f"unmapped section {pool.name} in {item.file}")
                displacement = sym["st_value"] if named else 0
                base = None
                section = pool.data()
                # Both pointers and indexed addressing expose more than a single element.
                pointer = word >> 26 == 0x09
                width = LOAD.get(word >> 26)
                if width is None or not highs:
                    raise ValueError(f"unsupported constant reference at +0x{i:X}")
                for high, hi in highs:
                    pos = displacement + hi + lo
                    using_index = index_stride(code, high, i, width)
                    bias = max(0, using_index)
                    # In a split object the string end can also be the
                    # start of a private array. IDO gives the latter a
                    # symbol in ECOFF, unlike anonymous numeric literals.
                    origin, first, size = literal_region(item.file, sections,
                        displacement if named else pos, numeric_start,
                        pointer=pointer and not named and pos not in constants,
                        bias=bias if not named and numeric_start in constants else 0)
                    if base is not None and base != origin + displacement:
                        raise ValueError("ambiguous split literal relocation")
                    base = origin + displacement
                    addr = origin + pos
                    if not indexed_access(pos, width, using_index, first, min(size, len(section))):
                        raise ValueError("literal outside mapped section")
                    if named and not indexed_access(pos, width, using_index, displacement,
                                                    displacement + constants[displacement]):
                        raise ValueError("literal outside named object")
                    if addr in switches and word >> 26 == 0x23:
                        if pos + switches[addr] > size:
                            raise ValueError("switch outside mapped pool")
                        seen.add(addr)
                        error = check_switch(item.address, start, len(code), table, section, pos,
                                             addr, switches[addr], memory, linked)
                        issue = issue or error
                        continue
                    if pointer or using_index:
                        # The prefix is checked independently of plain numeric
                        # constants. Mixed pools still need all relocated targets
                        # accounted for, including tables owned by a sibling.
                        if not numeric_start or first or table or (pointer and not named and pos == size) or any(
                                path == item.file and key.startswith(".switch.")
                                for path, key in sections):
                            issue = issue or pool_error
                        continue
                    # Check the whole object even for a fixed subscript.
                    # Private objects use a section-relative relocation.
                    lo_pos, extent = pos, width
                    for offset, size_ in constants.items():
                        if offset <= pos < offset + size_:
                            if pos + width > offset + size_:
                                raise ValueError("load crosses literal object boundary")
                            lo_pos, extent = offset, size_
                            break
                    if any(offset < lo_pos + extent and lo_pos < offset + 4 for offset in table):
                        raise ValueError("unsupported relocated literal")
                    if pool_error:
                        address = origin + lo_pos
                        value = section[lo_pos:lo_pos+extent]
                        if len(value) != extent:
                            raise ValueError(f"short literal at {address:08X}")
                        expected = memory[address-BOOT:address-BOOT+extent]
                        issue = issue or byte_difference("literal", address, value, expected)
                        if not issue:
                            linked.append((address, value))
            else:
                base = resolved_address(sym, symbols)
                # An extern cannot stand in for part of this unit. In
                # particular, zero alignment bytes can hide a missing global.
                for high, hi in (highs or [(i, 0)]) if local_ranges else ():
                    address = (base + hi + lo) & 0xFFFFFFFF
                    for addr, width, bias in external_uses(code, high, i, address, word, relocated):
                        for kind_name, origin, size in local_ranges:
                            literal = kind_name in (".rodata", ".strings")
                            # The exclusive end of an external table can
                            # equal the start of this file's data. Require
                            # its declared extent and a plain address.
                            # A later load or store is checked separately.
                            if (not literal and not width and not bias and base < origin
                                    and addr == origin == base + sym["st_size"]):
                                continue
                            limit = origin + size + (literal and not width)
                            if (addr + min(bias, 0) < limit
                                    and addr + max(width - 1, bias) >= origin):
                                area = "literal" if literal else kind_name
                                raise ValueError(f"external reference to local {area} {name}")
            if not pending[name]:
                for hi_pos, hi in highs:
                    previous, = struct.unpack_from(">H", code, hi_pos + 2)
                    if previous != ((base + hi + lo + 0x8000) >> 16) & 0xFFFF:
                        raise ValueError(f"inconsistent shared HI16 at +0x{hi_pos:X}")
            for hi_pos, hi in pending.pop(name, []):
                put_half(hi_pos, (base + hi + lo + 0x8000) >> 16)
            put_half(i, base + lo)
        else:
            raise ValueError(f"unsupported MIPS relocation {kind} at +0x{i:X}")
    if pending:
        raise ValueError(f"orphaned HI16 for {', '.join(pending)}")
    if switches.keys() - seen:
        return f"missing switch reference in {item.id}"
    return issue


def inlined_callers(source, file, tool, candidates):
    """Recover direct local calls before IDO's interprocedural optimization.

    An 8-byte local return might be either a dead procedure or an inlined one.
    The diagnostic build supplies the call graph and detects constant returns.
    Only the optimized build supplies comparison bytes.
    """
    elf = ELFFile(BytesIO(compile_file(source, file, tool, diagnostic=True)))
    local = static_procedures(elf)
    symtab = elf.get_section_by_name(".symtab")
    text = elf.get_section_by_name(".text").data()
    bodies = {pos: name for name, (pos, n) in local.items() if name in candidates
              and n >= 8 and text[pos:pos+n] != RETURN_STUB}
    funcs = local.copy()
    funcs.update({s.name: (s["st_value"], s["st_size"]) for s in symtab.iter_symbols()
                  if s["st_shndx"] == elf.get_section_index(".text") and s["st_info"]["type"] == "STT_FUNC"})
    callers = defaultdict(set)
    sites = defaultdict(list)
    calls = {}
    relocations = set()
    for section in elf.iter_sections():
        if section["sh_type"] != "SHT_REL" or section["sh_info"] != elf.get_section_index(".text"):
            continue
        for rel in section.iter_relocations():
            relocations.add(rel["r_offset"])
            if rel["r_info_type"] != 4 or symtab.get_symbol(rel["r_info_sym"]).name != ".text":
                continue
            at = rel["r_offset"]
            insn, = WORD.unpack_from(text, at)
            target = (insn & 0x03FFFFFF) << 2
            callee = bodies.get(target)
            if callee and insn >> 26 == 3:
                calls[at] = target, target + local[callee][1]
                for name, (start, length) in funcs.items():
                    if start <= at < start + length:
                        callers[callee].add(name)
                        sites[callee].append((name, start, start + length, at))

    def arguments(site, active=()):
        """Fixed arguments of one call, including those fixed in every call of the caller."""
        caller, start, end, at = site
        if caller in active:
            return set()
        outer = [arguments(s, (*active, caller)) for s in sites.get(caller, ())]
        incoming = set.intersection(*outer) if outer else ()
        return fixed_arguments(text, start, end, at, relocations, incoming)

    constants = {name for pos, name in bodies.items() if name in sites and all(
        constant_return(text, pos, pos + local[name][1], arguments(site), calls) for site in sites[name])}
    return callers, constants


def preprocess(source, file, tool):
    """Look for a helper in an include, without writing over any headers."""
    cc, env = tool
    flags = compiler_flags(file)
    flags.remove("-c")
    # -O3 runs uld even with -E in this IDO build. Verify the expanded
    # baseline at -O3 before accepting any diagnostic from this text.
    flags[flags.index("-O3")] = "-O2"
    cmd = [str(cc), *flags, "-E", "-Isrc", "-I" + Path(file).parent.as_posix(),
           source.resolve().relative_to(ROOT).as_posix()]
    try:
        with CompilerDirectory(dir=BUILD) as folder:
            result = run_compiler(cmd, env, folder)
        return result.stdout.decode("utf-8") if result.returncode == 0 else ""
    except (OSError, UnicodeError, subprocess.TimeoutExpired):
        return ""


def compare(group, source, tool, symbols, sections, memory, unit=None, *, variant=None, models=(), originals=None):
    """Compare selected procedures, checking the whole object's storage when possible.

    The unit is the complete inventory of the source file. Items can also be
    studied in isolation, e.g. one valid load in an incomplete draft.
    """
    if not source.exists():
        return [Result(x, error="no source") for x in group]
    try:
        saved = None
        if originals is not None and variant is None:
            saved = originals.get(source, group[0].file, tool)
        obj, listing = saved or compile_file(source, group[0].file, tool, variant=variant, listing=True)
        elf = ELFFile(BytesIO(obj))
        if elf.elfclass != 32 or elf.little_endian or elf["e_machine"] != "EM_MIPS" or elf["e_type"] != "ET_REL":
            raise ValueError("expected a big-endian ELF32 MIPS object")
        text = elf.get_section_by_name(".text")
        symtab = elf.get_section_by_name(".symtab")
        if not text or not symtab:
            raise ValueError("no text or symbols")
        data = text.data()
        text_index = elf.get_section_index(".text")
        procedures = [s for s in symtab.iter_symbols()
                      if s["st_shndx"] == text_index and s["st_info"]["type"] == "STT_FUNC"]
        funcs = {s.name: (s["st_value"], s["st_size"]) for s in procedures}
        storage = defaultdict(dict)
        local = static_procedures(elf, storage)
        if funcs.keys() & local.keys():
            raise ValueError("ambiguous static and global procedures")
        funcs.update(local)
        # A definition binds locally even if an extern of the same name
        # would have resolved to the right address in a different file.
        indexed = {x.symbol: x.address for x in unit or group}
        if unit is not None:
            misplaced = (funcs.keys() & symbols.keys()) - indexed.keys()
            if misplaced:
                raise ValueError(f"{min(misplaced)} defined outside its indexed unit or under an old name")
            # Inventory IDs remain useful for selection and callback checks.
            # An undefined reference must link to the current C name, even
            # when the old ID would resolve to exactly the same PAL address.
            imports = {s.name for s in symtab.iter_symbols() if s["st_shndx"] == "SHN_UNDEF"}
            canonical_imports(imports, symbols)
        complete = (unit is not None and variant is None
                    and (len(group) == len(unit) or indexed.keys() <= funcs.keys()))
        entries = {funcs[name][0]: address for name, address in indexed.items() if name in funcs}
        callbacks = set()
        try:
            file = group[0].file
            extents = object_sizes(elf, symtab, storage, sections, file, lambda: listing)
            initialized, numeric_start, needs_pool, objects = check_storage(
                file, elf, symtab, sections, memory, extents, storage, symbols, entries, callbacks)
        except ValueError as error:
            # Removing a helper can also remove its static data. The storage
            # error never establishes a match or inlining on its own. Retain
            # the measured caller lengths for the diagnostic below.
            return [Result(x, error=str(error), unlinked_size=funcs.get(x.symbol, (0, None))[1])
                    for x in group]
        functions = {symbols[name]: bounds for name, bounds in funcs.items() if name in symbols}
        indexed_ranges = [funcs[x.symbol] for x in unit or group if x.symbol in funcs]
        used = referenced_text(elf, symtab, indexed_ranges) | callbacks if local else set()
        stubs = {name for name, (pos, length) in local.items()
                 if length == 8 and data[pos:pos+length] == RETURN_STUB}
        referenced = {name for name in stubs if local[name][0] in used}
        callers = {}
        constants = set()
        checking = group
        extra = funcs.keys() - indexed.keys() if complete else set()
        if variant is None and (extra & stubs or any(x.symbol in stubs for x in group)):
            if "-O3" in compiler_flags(group[0].file) and stubs - referenced:
                callers, constants = inlined_callers(source, group[0].file, tool, stubs - referenced)
            # A request for just the stub must still validate its users.
            if (callers or referenced) and unit:
                checking = unit
        if extra:
            checking = unit
        local_targets = {pos: symbols[name] for name, (pos, size) in local.items()
                         if name in symbols and not DATA_NAME.fullmatch(name)
                         and size and pos + size <= len(data)}
        relocs = []
        table = {}
        rodata_index = elf.get_section_index(".rodata")
        for sec in elf.iter_sections():
            if sec["sh_type"] in ("SHT_REL", "SHT_RELA") and sec["sh_info"] == rodata_index:
                if sec["sh_type"] != "SHT_REL":
                    raise ValueError("unsupported RELA section")
                for r in sec.iter_relocations():
                    if r["r_offset"] in table:
                        raise ValueError("overlapping literal relocations")
                    table[r["r_offset"]] = r["r_info_type"], symtab.get_symbol(r["r_info_sym"]).name
            if sec["sh_type"] in ("SHT_REL", "SHT_RELA") and sec["sh_info"] == text_index:
                if sec["sh_type"] != "SHT_REL":
                    raise ValueError("unsupported RELA section")
                for r in sec.iter_relocations():
                    relocs.append((r["r_offset"], r["r_info_type"], symtab.get_symbol(r["r_info_sym"])))
        # Verify the mapped pool once per object. Keep every verified fragment
        # for the rebuild, including literals IDO emitted but optimized away.
        # A mismatch in a sibling still allows narrow, independently checked
        # loads. Pointers and indexed reads require the entire pool to match.
        file = group[0].file
        pool_error = "unmapped literal pool"
        if rodata_index is not None and (file, ".rodata") in sections:
            fragments = []
            try:
                pool_error = check_pool(file, elf.get_section(rodata_index).data(), sections,
                                        functions, table, memory, fragments, numeric_start)
            except (ValueError, struct.error) as error:
                pool_error = str(error)
            if not pool_error:
                initialized += tuple(fragments)
        if needs_pool and pool_error:
            raise ValueError(pool_error)
        if pool_error:
            objects = tuple(obj for obj in objects if obj.section != ".rodata")
        # A missing or changed literal need not have a load in this unit.
        # Another file may read it, or IDO may have folded away its load.
        unit_error = unmapped_storage(file, elf, sections)
        if not unit_error and (file, ".rodata") in sections:
            unit_error = pool_error
    except (OSError, ValueError, ELFError, struct.error, subprocess.TimeoutExpired) as e:
        return [Result(x, error=str(e)) for x in group]
    results = []
    for item in checking:
        if item.symbol not in funcs:
            results.append(Result(item, error=f"missing function {item.symbol}"))
            continue
        start, length = funcs[item.symbol]
        if item.symbol in local and start not in used and item.symbol not in callers:
            results.append(Result(item, error=f"unreferenced static function {item.symbol}"))
            continue
        if not length or length % 4 or start % 4 or start+length > len(data):
            results.append(Result(item, error="invalid ELF function size or offset"))
            continue
        actual = bytearray(data[start:start+length])
        linked = list(initialized)
        try:
            issue = relocate(item, start, actual, relocs, symbols, elf, sections, memory,
                             local_targets, table, pool_error, linked, numeric_start, extents[".rodata"])
        except (ValueError, struct.error) as e:
            # A changed length alone proves a code difference, even when a
            # removed helper also moved a jump table out of its mapped slot.
            results.append(Result(item, error=str(e), unlinked_size=length))
            continue
        index = item.address - BOOT
        expected = memory[index:index+item.size]
        diffs = tuple(i for i in range(0, max(length, item.size), 4)
                      if actual[i:i+4] != expected[i:i+4])
        if not issue and not diffs:
            issue = data_references(item, start, actual, relocs, sections)
        results.append(Result(item, bytes(actual), error=issue, differences=diffs,
                              initialized=tuple(dict.fromkeys(linked)) if not issue else (),
                              objects=objects if not issue and not diffs else (),
                              private=item.symbol in local))
    if variant is None and (callers or referenced):
        # Walk out to real, matching callers. A cycle of empty helpers proves nothing.
        by_name = {r.item.symbol: r for r in results}
        verified = {name: {name} for name, r in by_name.items() if r.passed and name not in stubs}
        if referenced:
            live = referenced_text(elf, symtab, [funcs[name] for name in verified]) | callbacks
            for name in referenced & by_name.keys():
                if by_name[name].passed and local[name][0] not in live:
                    by_name[name].error = f"unverified static reference to {name}"
        # Find chains of inline helpers starting from matching callers.
        pending = set(callers)
        original = source.read_text(encoding="utf-8") if pending else ""
        expanded = None
        while pending:
            ready = {name for name in pending if callers[name] <= verified.keys()
                     and (name not in by_name or by_name[name].passed)}
            if not ready:
                break
            pending -= ready
            for name in ready:
                roots = set().union(*(verified[p] for p in callers[name]))
                if name not in by_name:
                    verified[name] = roots
                    continue
                # A guard on a fixed result can fold away completely.
                # Changing that result changes the path, but the original
                # caller provides no evidence for the body of this helper.
                if name in constants:
                    by_name[name].error = f"no inline effect established for {name}"
                    continue
                # Erasing a dead body leaves the real caller untouched even if -O2 kept a call.
                definition = original
                changed = without_body(definition, name)
                roots_to_check = [by_name[p].item for p in sorted(roots)]
                if changed is None:
                    if expanded is None:
                        expanded = preprocess(source, group[0].file, tool)
                    if expanded:
                        baseline = compare(roots_to_check, source, tool, symbols, sections, memory,
                                           unit or checking, variant=expanded)
                        if all(r.passed for r in baseline):
                            definition = expanded
                            changed = without_body(definition, name)
                probe = compare(roots_to_check, source, tool, symbols, sections, memory,
                                unit or checking, variant=changed) if changed else []
                if not probe or not all(r.differences or r.unlinked_size not in (None, r.item.size)
                                        for r in probe):
                    by_name[name].error = f"no inline effect established for {name}"
                    continue
                # Erasing a return expression can introduce an undefined
                # result used as a guard. A constant-folded guard contributes
                # no body instructions even if erasing it changes the caller.
                if "return" in definition and all(
                        all(r.passed for r in compare(roots_to_check, source, tool, symbols,
                            sections, memory, unit or checking,
                            variant=without_body(definition, name, f"return {value};")))
                        for value in (1, 2)):
                    by_name[name].error = f"no inline effect established for {name}"
                    continue
                verified[name] = roots
        for name in pending & by_name.keys():
            if by_name[name].passed:
                by_name[name].error = f"unverified inline caller of {name}"
    if extra:
        # Even a bare return left by inlining occupies an indexed slot.
        # Allow extra helpers only if reached from a nonmatching model.
        pending = {r.item.symbol for r in results if not r.passed}
        while pending:
            targets = referenced_text(elf, symtab, [funcs[name] for name in pending & funcs.keys()])
            pending = {name for name in extra
                       if funcs[name][0] in targets or callers.get(name, set()) & pending}
            extra -= pending
        if extra:
            unit_error = unit_error or f"unindexed function {min(extra)} in {file}"
    if checking is not group:
        by_name = {r.item.symbol: r for r in results}
        results = [by_name[item.symbol] for item in group]
    if complete and unit_error:
        for result in results:
            if result.passed:
                result.error = unit_error
                result.initialized = ()
                result.objects = ()
    if not unit_error and unit is not None and models and any(i.id in models for i in unit):
        # The assembly replaces only the instructions. Every indexed C
        # model and interior entry in this unit must remain callable, even
        # when only a sibling was selected. A private helper does not count.
        exported = {s.name for s in procedures if s["st_info"]["bind"] == "STB_GLOBAL"
                    and s["st_size"] and not (s["st_value"] | s["st_size"]) % 4
                    and s["st_value"] + s["st_size"] <= len(data)}
        missing = indexed.keys() - exported
        for r in results:
            if r.item.id in models:
                if missing:
                    r.error = f"missing global C model {min(missing)}"
                elif complete:
                    r.model_storage = (initialized, objects)
    return results


def describe(r):
    if r.error and not r.differences:
        return r.error
    if r.passed:
        return f"match ({r.item.size} bytes)"
    return ((r.error + ", " if r.error else "") +
            f"{len(r.differences)} differing words, first +0x{r.differences[0]:X}, "
            f"{len(r.actual)}/{r.item.size} bytes")


def line(pc, buf, pos):
    if pos >= len(buf):
        return "-"
    w, = WORD.unpack_from(buf, pos)
    return f"{w:08X}  {disasm(pc, w)}"


def stack_offset(expected, actual, pos):
    """Only for diagnostics. A missing word or a changed register never qualifies."""
    if pos + 4 > min(len(expected), len(actual)) or expected[pos:pos+2] != actual[pos:pos+2]:
        return False
    word, = WORD.unpack_from(expected, pos)
    if (word >> 21 & 31) != 29:
        return False
    # addi(u), daddi(u), loads and stores relative to sp. Exclude CACHE and PREF.
    op = word >> 26
    return op in (8, 9, 24, 25, 26, 27) or (op >= 32 and op not in (47, 51))


def indexed_stack_offsets(expected, actual, address, candidates):
    """Track identical addu base, sp, index up to a load/store in one block."""
    if not candidates or len(expected) != len(actual) or len(expected) % 4:
        return set()
    entries = set()
    for code in (expected, actual):
        for pos in range(0, len(code), 4):
            insn = Instruction(WORD.unpack_from(code, pos)[0], address + pos)
            if not insn.isValid() or insn.isJumptableJump():
                return set()  # unknown destinations
            if insn.isBranch() or insn.isJumpWithAddress():
                entries.add(insn.getBranchVramGeneric() - address)
            if insn.hasDelaySlot():
                entries.update((pos + 4, pos + 8))

    bases, indexed = set(), set()
    for pos in range(0, len(expected), 4):
        if pos in entries:
            bases.clear()
        word = WORD.unpack_from(expected, pos)[0]
        rs, rt = (word >> 21) & 31, (word >> 16) & 31
        if (pos in candidates and rs in bases and ACCESS.get(word >> 26)
                and expected[pos:pos+2] == actual[pos:pos+2]):
            indexed.add(pos)
        if expected[pos:pos+4] != actual[pos:pos+4]:
            bases.clear()
            continue
        dst = written_register(Instruction(word))
        if dst == 29:
            bases.clear()
        else:
            bases.discard(dst)
            if (word & 0xFC0007FF == 0x21 and dst and 29 in (rs, rt)
                    and rs != rt and 0 not in (rs, rt)):
                bases.add(dst)
    return indexed


def stack_report(r, expected):
    others = {p for p in r.differences if not stack_offset(expected, r.actual, p)}
    indexed = indexed_stack_offsets(expected, r.actual, r.item.address, others)
    others -= indexed
    return len(r.differences) - len(others), indexed, min(others, default=None)


def stack_changes(r, expected):
    return stack_report(r, expected)[0]


def first_other(r, expected):
    return stack_report(r, expected)[2]


def first_slot_split(expected, actual):
    """Spot a repeated sp offset paired with two different ones at the same PCs.

    Check both directions, including identical words. A crossed operand or
    spill reuse can do this. It is a clue, never a condition for a match.
    """
    if len(expected) != len(actual):
        return None
    pal, compiled = {}, {}
    for pos in range(0, len(expected), 4):
        if not stack_offset(expected, actual, pos):
            continue
        word, = WORD.unpack_from(expected, pos)
        if word >> 26 in (8, 9, 24, 25) and (word >> 16 & 31) == 29:
            continue  # adjustment of sp itself
        a = word & 0xFFFF
        b = WORD.unpack_from(actual, pos)[0] & 0xFFFF
        other, first = pal.setdefault(a, (b, pos))
        if other != b:
            return "PAL", first, pos
        other, first = compiled.setdefault(b, (a, pos))
        if other != a:
            return "compiled", first, pos
    return None


def slot_detail(split):
    side, first, second = split
    return f"same {side} offset at +0x{first:X} and +0x{second:X} maps to different stack offsets"


def failure_detail(r, memory):
    """Return the report text and whether stack offsets account for the entire failure."""
    reason = describe(r)
    if not r.differences:
        return reason, False
    start = r.item.address - BOOT
    expected = memory[start:start+r.item.size]
    changed, indexed, other = stack_report(r, expected)
    if not changed:
        return reason, False
    only_offsets = changed == len(r.differences)
    if only_offsets:
        reason += ", all word differences are stack offsets"
    else:
        reason += f", {changed} stack offsets, first other +0x{other:X}"
    if indexed:
        reason += f", {len(indexed)} indexed"
    split = first_slot_split(expected, r.actual)
    if split:
        reason += ", " + slot_detail(split)
    return reason, only_offsets and not r.error


def show_result(r, memory, full):
    origin = f" [{r.assembly}]" if r.assembly else ""
    print(f"{r.item.id} {r.item.symbol}  {describe(r)}{origin}")
    if not r.actual or not (r.differences or full):
        return
    address = r.item.address
    expected = memory[address-BOOT:address-BOOT+r.item.size]
    changed, indexed, other = stack_report(r, expected)
    split = first_slot_split(expected, r.actual) if changed else None
    if changed:
        print(f"  {changed}/{len(r.differences)} differing words change only a stack offset")
    if indexed:
        print("  indexed stack access at " + ", ".join(f"+0x{x:X}" for x in sorted(indexed)))
    if split:
        print("  " + slot_detail(split))
    print(f"{'VRAM':10} {'PAL':55} compiled")
    if full:
        positions = range(0, max(r.item.size, len(r.actual)), 4)
    else:
        positions = list(r.differences[:1])
        if changed and other is not None:
            if other != positions[0]:
                positions.append(other)
        if indexed:
            positions = sorted(set(positions).union(indexed))
        if split:
            positions = sorted(set(positions).union(split[1:]))
    for pos in positions:
        mark = " " if r.actual[pos:pos+4] == expected[pos:pos+4] else "!"
        pc = address + pos
        print(f"{pc:08X} {mark} {line(pc, expected, pos):55} {line(pc, r.actual, pos)}")


def write_table(path, rows):
    with tempfile.NamedTemporaryFile("w", dir=path.parent, encoding="utf-8", newline="", delete=False) as f:
        writer = csv.DictWriter(f, fieldnames=rows[0].keys(), delimiter="\t", lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    os.replace(f.name, path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("items", metavar="ITEM", nargs="*")
    parser.add_argument("--draft", type=Path, action="append", help="check the named draft files, repeat for more files")
    parser.add_argument("--rom", action="store_true", help="rebuild the ELF and repack the local PAL cartridge")
    parser.add_argument("--rebuild", action="store_true", help="link matched code and data into build/rebuilt.elf")
    parser.add_argument("--c-only", action="store_true", help="compare C models without assembly or status changes")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--entry", action="store_true", help="show and check the game entry before the index")
    mode.add_argument("--assembly", action="store_true", help="check the listed OS assembly and its C storage")
    mode.add_argument("--all", action="store_true", help="check the full index even when using drafts")
    mode.add_argument("--show", metavar="ITEM")
    mode.add_argument("--owner", metavar="NAME", help="select the items held by one worker")
    mode.add_argument("--write", action="store_true")
    mode.add_argument("--controls", action="store_true")
    mode.add_argument("--link", action="store_true", help="use IDO ld on selected groups of whole objects")
    mode.add_argument("--decode", action="store_true", help="exercise the C decoder without changing status")
    mode.add_argument("--startup", action="store_true", help="exercise both loaders up to the call to main")
    mode.add_argument("--boot", action="store_true", help="compare PAL OS helpers and C models from startup through three frames")
    mode.add_argument("--stream", action="store_true", help="compare incremental reads and seeks in MIPS emulation")
    mode.add_argument("--os", action="store_true", help="compare memory operations and thread queues in MIPS emulation")
    mode.add_argument("--cpu", action="store_true", help="compare processor operations with simulated hardware")
    args = parser.parse_args()
    if MISSING_MODULE:
        raise ValueError(f"missing {MISSING_MODULE}. Run python tools/setup.py first")
    if args.rom:
        args.rebuild = True
    if args.entry and (args.c_only or args.rebuild or args.items or len(args.draft or []) > 1):
        parser.error("--entry takes at most one .s draft and no other selectors")
    examples = args.stream or args.os or args.cpu or args.boot or args.startup or args.decode
    if args.c_only and (args.write or args.rebuild or args.assembly or args.controls or args.link or examples):
        parser.error("--c-only is a code comparison without status, link or execution tests")
    if args.assembly and (args.items or args.rebuild):
        parser.error("--assembly selects its own items without rebuilding")
    if args.rebuild and (args.items or args.draft or args.controls or args.link or args.show or args.owner
                         or args.decode or args.startup or args.stream or args.os or args.cpu or args.boot):
        parser.error("--rebuild and --rom require a full check without drafts")
    if (args.write or args.controls) and (args.items or args.draft):
        parser.error("--write and --controls must each be used alone")
    if args.show is not None and args.items:
        parser.error("--show takes exactly one item")
    if args.owner is not None and (args.items or not args.owner.strip()):
        parser.error("--owner takes one nonempty name and no item IDs")
    if args.decode and args.items:
        parser.error("--decode selects the decoder routines itself")
    if args.startup and args.items:
        parser.error("--startup selects the loader routines itself")
    if (args.all or args.link or args.stream or args.os or args.cpu or args.boot) and args.items:
        parser.error("--all, --link, --stream, --os, --cpu and --boot select their own items")
    rows = read_table(INDEX)
    items, symbols = inventory(rows)
    asm_files, asm_units = assembly.inventory(items, read_table(assembly.INDEX))
    ids = [args.show] if args.show else args.items
    if args.assembly:
        ids = list(asm_files)
        if not ids:
            parser.error("no OS assembly in the index")
    if args.owner is not None:
        ids = [row["id"] for row in rows if row["owner"] == args.owner]
        if not ids:
            parser.error(f"no items held by {args.owner}")
    if args.decode:
        ids = ["80000630", "80000844", "80000C24", "80000DA0"]
    if args.startup:
        ids = [i.id for i in items.values() if i.address < MAIN]
    if args.link or args.controls:
        sys.path.insert(0, str(ROOT / "tests"))
        import ido_link
        if args.link:
            ids = list(items)
    if args.boot:
        sys.path.insert(0, str(ROOT / "tests"))
        import bootchain
        boot_ids = bootchain.ROUTINES | bootchain.CPU
        ids = [i.id for i in items.values() if i.address < MAIN or i.address in boot_ids]
    if args.stream or args.os or args.cpu:
        sys.path.insert(0, str(ROOT / "tests"))
        if args.stream:
            import streaming as example
        elif args.cpu:
            import processor as example
        else:
            import os_calls as example
        ids = [f"{addr:08X}" for addr in example.ROUTINES]
        if args.cpu:
            import contexts
            ids.extend(f"{addr:08X}" for addr in contexts.ROUTINES)
    selected = {}
    for key in ids:
        if key in symbols:
            name = f"func_{symbols[key]:08X}"
        else:
            name = "func_" + key.removeprefix("0x").upper()
        if name not in items:
            parser.error(f"unknown item {key}")
        selected[name] = items[name]
    groups = defaultdict(list)
    for item in (selected or items).values():
        groups[item.file].append(item)
    buffer_rows = read_table(ROOT / "docs/buffers.tsv")
    data_rows = read_table(ROOT / "docs/data-units.tsv")
    storage_rows = [*buffer_rows, *({**r, "file": items[r["id"]].file} for r in data_rows if r["id"] in items)]
    standalone = {r["storage"] for r in storage_rows} - {i.file for i in items.values()}
    overrides, asm_overrides = {}, {}
    entry_draft = None
    candidates = {asm_files[i] for i in (selected or items) if i in asm_files}
    for draft in args.draft or []:
        if not draft.is_file() or ROOT not in draft.resolve().parents:
            parser.error("put the draft under this project, e.g. build/NAME/file.c")
        if draft.suffix not in (".s", ".c"):
            parser.error("drafts must end in .c or .s")
        is_asm = draft.suffix == ".s"
        if args.entry or (args.assembly and draft.name == "entry.s"):
            if not is_asm or entry_draft is not None:
                parser.error("expected a single assembly draft for the entry")
            entry_draft = draft
            continue
        if draft.name == "entry.s":
            parser.error("use --entry or --assembly for an entry.s draft")
        if is_asm and (args.c_only or (examples and not args.boot)):
            parser.error("use an assembly draft in an instruction comparison")
        if args.assembly and not is_asm:
            parser.error("--assembly takes .s drafts only")
        choices = candidates if is_asm else groups
        drafts = asm_overrides if is_asm else overrides
        possible = [path for path in choices if Path(path).name == draft.name]
        storage = [f for f in standalone if Path(f).name == draft.name] if not is_asm else []
        if storage:
            if len(storage) != 1 or possible:
                parser.error("ambiguous storage draft")
            override, = storage
            if not any(r["storage"] == override and (
                    (r["id"] in selected if selected else r["file"] in groups)
                    if "id" in r else r["file"] in groups) for r in storage_rows):
                parser.error("select a routine that uses this storage unit")
        elif len(choices) == 1:
            override = next(iter(choices))
        elif len(possible) == 1:
            override = possible[0]
        else:
            parser.error("identify the draft with one file's item IDs or its unique basename")
        if args.link and override not in ido_link.FILES:
            parser.error(f"{override} is outside the IDO link groups")
        if override in drafts:
            parser.error(f"more than one draft for {override}")
        drafts[override] = draft
    if any(i.file in overrides for file in asm_overrides for i in asm_units[file]):
        parser.error("choose either an assembly or a C draft for a given item")
    if args.draft and not ids and not args.all:
        groups = defaultdict(list)
        users = {r["file"] for r in storage_rows if r["storage"] in overrides and r["storage"] in standalone}
        for i in items.values():
            if i.file in users or i.file in overrides or asm_files.get(i.id) in asm_overrides:
                groups[i.file].append(i)
        ids = [i.id for group in groups.values() for i in group]
    BUILD.mkdir(exist_ok=True)
    memory = image()
    symbols.update(linker_addresses(read_table(ROOT / "docs/addresses.tsv"), memory, items))
    sections = mapping(read_table(ROOT / 'docs/sections.tsv'), read_table(ROOT / 'docs/switches.tsv'),
                       items, memory, read_table(ROOT / "docs/alignment.tsv"), asm_units,
                       buffer_rows, data_rows)
    holes, gap_bytes = bss_layout(sections, read_table(ROOT / "docs/bss-gaps.tsv"), symbols)
    if args.rebuild or args.link:
        print(f"BSS has {holes} gaps beyond ordinary alignment ({gap_bytes} bytes including alignment)")
    tool = compiler()
    if args.controls or args.link:
        from ido_linker import linker_path
        linker_path(tool)
    originals = None
    if args.controls:
        import control_build
        from controls import check_stack_report, mutation_drafts, run
        originals = control_build.Originals(sys.modules[__name__], tool)
        drafts = mutation_drafts(items)

    storage_objects = {}
    for file, users in sections.buffer_units.items():
        if args.entry or (not users.intersection(groups) and not (args.link and file in ido_link.FILES)):
            continue
        data = compile_file(overrides.get(file, ROOT / file), file, tool)
        sections.verified_buffers[file] = check_buffers(file, ELFFile(BytesIO(data)), sections)
        storage_objects[file] = data
        print(f"Verified {file} against task descriptors ({sections[file, '.bss'][1]} BSS bytes)")

    active_ids = {i.id for group in groups.values() for i in group}
    for file in sections.data_units:
        used = any(storage == file for cid in active_ids
                   for _, _, storage, _ in sections.data_sites.get(cid, ()))
        if args.entry or (not used and not (args.link and file in ido_link.FILES)):
            continue
        obj, verified = data_object(file, overrides.get(file, ROOT / file), tool, sections, memory)
        sections.verified_data[file] = verified
        storage_objects[file] = obj
        print(f"Verified {file} ({len(verified[0][1])} initialized bytes)")

    # The game entry stub is outside the original function index. Run it
    # with the loader and include it once in the ELF, separately counted.
    entry = []
    if (args.entry or args.startup or args.assembly or args.boot or args.link or args.controls
            or (not ids and not args.c_only)):
        stub = assembly.entry(sys.modules[__name__], tool, symbols, memory, entry_draft)
        if args.entry or not stub.passed:
            show_result(stub, memory, True)
            return int(not stub.passed)
        entry.append(stub)
        print(f"Game entry matched separately ({stub.item.size} assembly bytes outside the index)")

    units = defaultdict(list)
    for item in items.values():
        units[item.file].append(item)

    for unit in asm_units.values():
        for label in unit.entries:
            units[label.file].append(label)

    def check(group, path):
        return compare(group, path, tool, symbols, sections, memory, units[group[0].file], originals=originals)

    def program(selection, c_only=False):
        # A C draft compares the draft itself. Boot runs a second image
        # with the model draft, keeping the assembly baseline independent.
        models = {} if c_only else {
            i.id: asm_files[i.id] for file, group in selection.items() if args.boot or file not in overrides
            for i in group if i.id in asm_files}

        def run_group(path):
            source = overrides.get(path, ROOT / path)
            if args.boot and any(i.id in models for i in selection[path]):
                source = ROOT / path
            return compare(selection[path], source, tool, symbols, sections,
                           memory, units[path], models=models, originals=originals)

        with ThreadPoolExecutor(max_workers=1 if args.owner else 2) as pool:
            results = [r for batch in pool.map(run_group, selection) for r in batch]
            if models:
                results = assembly.combine(sys.modules[__name__], results, models, asm_units,
                                           tool, symbols, sections, memory, asm_overrides, pool, originals=originals)
        return results

    if args.link or args.controls:
        link_errors = ido_link.exercise(sys.modules[__name__], items, tool, symbols, sections,
                                        memory, {**overrides, **asm_overrides}, asm_units,
                                        controls=args.controls, storage_objects=storage_objects, originals=originals)
        if args.link:
            return 0

    if args.controls or args.cpu or args.boot:
        # A simulated instruction has no linker address in the ROM. Keep
        # these hooks out of normal comparisons, reports and rebuilt ELFs.
        import processor

        def model_check(group, path, placements=None):
            bindings = symbols | processor.HOOKS
            if placements is not None:
                # The context tests place whole routines in their own memory
                # and include private helpers outside the comparison index.
                unit = {x.symbol: x for x in units[group[0].file]}
                unit.update((x.symbol, x) for x in group)
                return compare(group, path, tool, bindings | placements, sections, memory,
                               list(unit.values()), originals=originals)
            return compare(group, path, tool, bindings, sections, memory, units[group[0].file],
                           originals=originals)

        if args.controls:
            import os_assembly
            assembled, errors = os_assembly.exercise(sys.modules[__name__], items, asm_files, asm_units,
                                                     program, tool, symbols, sections, memory)
            loader = items["func_800010C0"]
            main, = check([loader], ROOT / loader.file)
            if not main.passed:
                raise ValueError(f"loader needed by entry controls: {describe(main)}")
            link_errors += errors + os_assembly.entry_controls(sys.modules[__name__], stub, [main],
                                                               sections, tool, symbols, memory)
            from buffer_cases import exercise as buffer_cases
            link_errors += buffer_cases(sys.modules[__name__], tool, sections)
            from data_cases import exercise as data_cases
            link_errors += data_cases(sys.modules[__name__], tool, sections, memory, items, asm_units)
            from cartridge_cases import exercise as cartridge_cases
            link_errors += cartridge_cases(items, sections, memory, read_table(ROOT / "docs/rom-inputs.tsv"))
            from standalone_cases import exercise as standalone_cases
            link_errors += standalone_cases(tool, originals, memory)
            check_stack_report(sys.modules[__name__])
            from link_cases import exercise as link_cases
            link_errors += link_cases(sys.modules[__name__])
            link_errors += control_build.exercise(sys.modules[__name__], tool)
            status = run(items, check, sections, memory, model_check, link_errors, assembled + entry, drafts)
            originals.finish()
            return status
        if args.boot:
            # The first run uses complete, verified C and assembler output.
            # Only the second relocates the C models to simulator addresses.
            results = program(groups)
            for r in results:
                if not r.passed:
                    raise ValueError(f"{r.item.id} required by --boot: {describe(r)}")
            bootchain.exercise(results + entry, sections, items, memory, model_check, overrides)
            print("Synthetic devices and inputs. No status or ELF changes.")
            return 0
        models = [r for file, group in groups.items()
                  if group[0].address in processor.ROUTINES
                  for r in model_check(group, overrides.get(file, ROOT / file))]
        mask_table = processor.exercise(models, memory)
        pal, draft = contexts.compile_image(items, model_check, memory, overrides)
        contexts.exercise(pal, draft, memory, mask_table)
        print("Simulated hardware only. No exact matches credited.")
        return 0

    results = program(groups, args.c_only or examples)
    passed = {r.item.id for r in results if r.passed}
    failures = sorted((r for r in results if not r.passed),
                      key=lambda r: (r.error == "no source", bool(r.error), len(r.differences), r.item.address))
    if args.stream or args.os:
        for r in results:
            print(r.item.symbol, describe(r))
        example.exercise(results, memory)
        print("Functional example only. Item status still requires exact code.")
        return 0
    if args.startup:
        sys.path.insert(0, str(ROOT / "tests"))
        from startup import exercise
        exercise(results + entry)
        print("Functional example only. Item status still requires exact code.")
        return 0
    if args.decode:
        for r in results:
            print(r.item.symbol, describe(r))
        main_data = decode(original(), loader_parts(results))
        print(f"C decoder reproduced {len(main_data)} bytes, SHA-256 {MAIN_HASH}")
        print("Functional example only. Item status still requires exact code.")
        return 0
    if args.rebuild:
        from rebuild import write_elf
        linked = write_elf(BUILD / "rebuilt.elf", results + entry, sections)
        if args.rom:
            if failures or passed != set(items):
                raise ValueError("the cartridge needs every indexed function to match")
            import cartridge
            layout = cartridge.plan(items.values(), sections, read_table(ROOT / "docs/rom-inputs.tsv"))
            cartridge.write(BUILD / "rebuilt.z64", layout, linked, original(), memory)
    if args.write:
        status = {r.item.id: ("asm" if r.assembly else "done") for r in results if r.passed}
        for row in rows:
            row["status"] = status.get(row["id"], "open")
        write_table(INDEX, rows)
    if ids:
        for r in results:
            show_result(r, memory, bool(args.show))
    else:
        report = BUILD / ("draft-failures.tsv" if args.draft else
                          "c-failures.tsv" if args.c_only else "failures.tsv")
        stack_only = []
        with report.open("w", encoding="utf-8") as out:
            print("id\tfile\treason", file=out)
            for index, r in enumerate(failures):
                detail, only_offsets = failure_detail(r, memory)
                print(r.item.id, r.assembly or r.item.file, detail, sep="\t", file=out)
                if index < 20:
                    print(r.item.id, detail)
                if only_offsets:
                    stack_only.append(r.item)
        print(f"{len(stack_only)} open functions ({sum(i.size for i in stack_only)} listed bytes) "
              "differ only in stack offsets.")
        print(f"{len(failures)} open, including {sum(r.error == 'no source' for r in failures)} "
              f"without source. All failures in build/{report.name}")
    for label, assembled in (("C", False), ("assembly", True)):
        exact = [r.item for r in results if r.passed and bool(r.assembly) == assembled]
        print(f"Exact {label}: {len(exact)} functions, {sum(i.size for i in exact)} listed CPU bytes")
    print(f"{len(passed)}/{len(results)} functions, "
          f"{sum(items[k].size for k in passed)}/{sum(r.item.size for r in results)} listed CPU bytes match")
    return int(bool(failures))


if __name__ == "__main__":
    try:
        sys.exit(main())
    except ModuleNotFoundError as error:
        if error.name not in ("rabbitizer", "elftools", "unicorn", "ipl3checksum"):
            raise
        sys.exit(f"check: missing {error.name}. Run python tools/setup.py --tools-only")
    except (OSError, ValueError, KeyError) as e:
        sys.exit(f"check: {e}")
