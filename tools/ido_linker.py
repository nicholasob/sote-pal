"""Place complete IDO objects with the original linker."""
from io import BytesIO
from pathlib import Path
import re

from rom import BUILD, ROOT
from variables import ELFFile, source_name


def linker_path(tool):
    cc, _ = tool
    path = cc.with_name("ld" + cc.suffix)
    if not path.is_file():
        raise ValueError(f"missing IDO linker {path} (see README.md)")
    return path


def link_objects(check, tool, objects, imports=None, bases=None, entry=None):
    cc, env = tool
    linker = linker_path(tool)
    with check.CompilerDirectory(dir=BUILD) as folder:
        root = Path(folder)

        def run(program, *args):
            # Python may run anywhere. Only IDO resolves paths from ROOT.
            cmd = [str(program)] + [arg.relative_to(ROOT).as_posix() if isinstance(arg, Path) else arg
                                    for arg in args]
            result = check.run_compiler(cmd, env, folder)
            # IDO ld can exit successfully after taking only the first
            # definition of a name. The other input then has no effect.
            log = (result.stderr or b"") + (result.stdout or b"")
            if result.returncode or b"multiply defined" in log:
                message = " ".join(log.decode("utf-8", "replace").split())
                raise ValueError(f"IDO link failed: {message[:400]}")

        paths = []
        for i, body in enumerate(objects):
            path = root / f"part{i}.o"
            path.write_bytes(body)
            paths.append(path)
        if imports:
            # Supply a symbol table without any instructions or data.
            lines = [".text"]
            for name, value in sorted(imports.items()):
                if not re.fullmatch(r"[a-zA-Z_]\w*", name):
                    raise ValueError(f"invalid import {name}")
                name = source_name(name)  # the objects contain what the sources say
                lines.extend((f".globl {name}", f"{name} = 0x{value:08X}"))
            src, obj = root / "extern.s", root / "extern.o"
            src.write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")
            run(cc, "-c", "-G", "0", "-mips2", "-non_shared", src, "-o", obj)
            elf = ELFFile(BytesIO(obj.read_bytes()))
            if any(s.data_size and s.name in (".text", ".data", ".rodata", ".bss")
                   for s in elf.iter_sections()):
                raise ValueError("the external symbol table supplied storage")
            paths.append(obj)

        flags = ["-non_shared", "-G", "0"]
        if bases is None:
            flags.append("-r")
        else:
            # PAL permits a branch in the last word of a page (800CAFFC).
            flags += ["-N", "-allow_jump_at_eop", "-e", entry, "-T", f"{bases['.text']:08X}"]
            data = bases.get(".rodata", bases.get(".data"))
            if data is not None:
                flags += ["-D", f"{data:08X}"]
            if ".bss" in bases:
                flags += ["-B", f"{bases['.bss']:08X}"]
        out = root / "linked.elf"
        run(linker, *flags, "-o", out, *paths)
        return ELFFile(BytesIO(out.read_bytes()))


def external_addresses(check, objects, symbols, items, files, sections, *, merged=False):
    """Use absolute addresses only for names outside the group."""
    imports, exports, used, jumps = {}, set(), set(), set()
    for data in objects:
        elf = ELFFile(BytesIO(data))
        table = elf.get_section_by_name(".symtab")
        for sym in table.iter_symbols():
            if not sym.name or sym["st_info"]["bind"] != "STB_GLOBAL":
                continue
            if sym["st_shndx"] == "SHN_UNDEF":
                imports[sym.name] = sym
            elif sym.name in exports:
                raise ValueError(f"duplicate linked definition {sym.name}")
            else:
                exports.add(sym.name)
        for rel in elf.iter_sections():
            if rel["sh_type"] == "SHT_REL":
                for record in rel.iter_relocations():
                    name = table.get_symbol(record["r_info_sym"]).name
                    used.add(name)
                    if record["r_info_type"] == 4:  # R_MIPS_26
                        jumps.add(name)
    check.canonical_imports(imports, symbols)
    own = {x.symbol for x in items}
    spans = [(a, a + n) for (f, _), (a, n) in sections.items() if f in files]
    spans.extend((item.address, item.address + item.size) for item in items)
    addresses, missing = {}, []
    for name in sorted(imports.keys() - exports):
        # IDO keeps the name of a lowered intrinsic (sqrtf) even when no
        # instruction uses it. Only actual relocations need addresses here.
        if merged and name not in used:
            continue
        address = addresses[name] = check.resolved_address(imports[name], symbols, call=name in jumps)
        # The owner is in this link but does not export the name, so ld would
        # leave it undefined. docs/addresses.tsv lists the linker's constants.
        if name in used and (name in own or name not in symbols and any(lo <= address < hi for lo, hi in spans)):
            missing.append(name)
    if missing:
        raise ValueError(f"no object in the IDO link exports {' '.join(missing)}")
    return addresses
