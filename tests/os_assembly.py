"""Verify mixed C and assembly selection, function boundaries and linked bytes."""
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from io import BytesIO
from pathlib import Path
import tempfile

import assembly
from quotes import named
from rom import BOOT, BUILD, ROOT
from rebuild import build_elf, load_elf
from variables import ELFFile


def entry_controls(check, entry, callers, sections, tool, symbols, memory):
    """Deny wrong jumps, initial stack, delay slots and ELF entry metadata."""
    draft_source = (assembly.DIRECTORY / "entry.s").read_text(encoding="ascii")
    changes = (("loadMain", "decodeHuffmanLzss"), ("D_80114A10", "D_80114A00"),
               ("addiu  sp, sp", "addiu  t1, sp"))
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        draft = Path(folder, "entry.s")
        for before, after in changes:
            draft.write_text(draft_source.replace(named(before), named(after)), encoding="ascii", newline="\n")
            wrong = assembly.entry(check, tool, symbols, memory, draft)
            if wrong.passed or wrong.error or not wrong.differences:
                raise ValueError(f"unexpected entry comparison for {after}: {check.describe(wrong)}")

        # Replacing a reference with its current address can preserve all
        # five instruction words while breaking the next link.
        for changeset, expected in (
                ((("loadMain", "func_800010C0"),), "obsolete reference"),
                ((("loadMain", "D_800010C0"),), "entry lacks a symbolic code or stack reference"),
                ((("%hi(loadMain)", "0x8000"), ("%lo(loadMain)", "0x10C0"),
                  ("%hi(D_80114A10)", "0x8011"), ("%lo(D_80114A10)", "0x4A10")),
                 "unrelocated RAM address")):
            text = draft_source
            for before, after in changeset:
                before = named(before)
                if before not in text:
                    raise ValueError(f"stale entry control {before}")
                text = text.replace(before, after)
            draft.write_text(text, encoding="ascii", newline="\n")
            wrong = assembly.entry(check, tool, symbols, memory, draft)
            if wrong.passed or expected not in wrong.error:
                raise ValueError(f"entry did not reject {expected}: {check.describe(wrong)}")

    from struct import pack_into, unpack_from
    for results, expected in ((callers, 0), ([entry], 0), ([entry, *callers], BOOT)):
        data = bytearray(build_elf(results, sections))
        if unpack_from(">I", data, 24)[0] != expected:
            raise ValueError("wrong game entry selection")
        load_elf(data, results, sections)
        pack_into(">I", data, 24, expected + 4)
        try:
            load_elf(data, results, sections)
        except ValueError as exc:
            if "wrong rebuilt entry point" not in str(exc):
                raise
        else:
            raise ValueError("accepted stale ELF entry")
    # Keep the import and export labels intact. Neither changing the initial
    # stack pointer nor extending the entry across the gap to bootHook is OK.
    good = build_elf(results, sections)
    elf = ELFFile(BytesIO(good))
    p = elf.get_segment(0)
    if p["p_vaddr"] != BOOT or p["p_filesz"] != entry.item.size:
        raise ValueError("the entry is not a separate load range")
    changed = bytearray(good)
    changed[p["p_offset"] + entry.item.size - 1] ^= 4
    gap = bytearray(good)
    pack_into(">II", gap, elf["e_phoff"] + 16, 0x50, 0x50)
    pack_into(">I", gap, elf["e_shoff"] + elf["e_shentsize"] + 20, 0x50)
    for bad, reason in ((changed, "bytes differ"), (gap, "load range")):
        try:
            load_elf(bad, results, sections)
        except ValueError as exc:
            if reason not in str(exc):
                raise
        else:
            raise ValueError("accepted corrupt startup code or a bridged entry gap")
    return len(changes) + 8


def interrupt_table(result):
    """Check all pending masks using the assembled priority offsets and labels."""
    import struct
    tables = [body for addr, body in result.initialized if addr == 0x800EEF00]
    if len(tables) != 1 or len(tables[0]) != 68:
        raise ValueError("missing interrupt dispatch data")
    table, = tables
    handlers = struct.unpack_from(">9I", table, 32)
    expected = (0x800C513C, 0x800C5104, 0x800C50E4, 0x800C4F58, 0x800C4F24,
                0x800C5088, 0x800C5188, 0x800C5188, 0x800C4F04)
    for mask in range(256):
        slot = (mask >> 4) or (16 + mask)
        offset = table[slot]
        if offset != mask.bit_length() * 4 or handlers[offset // 4] != expected[mask.bit_length()]:
            raise ValueError(f"wrong priority or destination for pending mask {mask:#x}")


def exercise(check, items, files, units, program, tool, symbols, sections, memory):
    selected = defaultdict(list)
    for key in files:
        i = items[key]
        selected[i.file].append(i)
    results = program(selected)
    by_id = {r.item.id: r for r in results}
    if not files or by_id.keys() != files.keys():
        raise ValueError("assembly selection lost a function")
    for r in results:
        i = r.item
        start = i.address - BOOT
        if not r.passed or r.assembly != files[i.id] or r.actual != memory[start:start+i.size]:
            raise ValueError(f"{i.id} expected exact assembly: {check.describe(r)}")
    handler = by_id["func_800C4C60"]
    interrupt_table(handler)
    # Its C model has separate writable data. Only the assembly owns
    # these two read-only labels in the ELF.
    selected = [handler]
    image = build_elf(selected, sections)
    load_elf(image, selected, sections)
    owner = ""
    found = {}
    for symbol in ELFFile(BytesIO(image)).get_section_by_name(".symtab").iter_symbols():
        if symbol["st_info"]["type"] == "STT_FILE":
            owner = symbol.name
        elif symbol["st_info"]["bind"] == "STB_LOCAL" and owner == handler.assembly:
            found[symbol.name] = (symbol["st_value"], symbol["st_size"], symbol["st_info"]["type"])
    if found != {".Lirq_priority": (0x800EEF00, 32, "STT_OBJECT"),
                 ".Lirq_targets": (0x800EEF20, 36, "STT_OBJECT")}:
        raise ValueError("interrupt table symbols lost their owner, offset or length")
    count = by_id["func_800C3510"]
    if not any(o.name == "D_800EF020" for o in count.objects):
        raise ValueError("assembled processor lost the C interrupt mask table")

    errors = 0
    rows = [{"id": key, "file": file} for key, file in files.items()]
    for bad in ([*rows, rows[0]], [{"id": "func_80000450", "file": files[count.item.id]}],
                [{"id": count.item.id, "file": "src/os/asm/../count.s"}],
                [{"id": count.item.id, "file": "src/os/asm/entry.s"}],
                [{"id": count.item.id, "file": files[count.item.id],
                  "label": "D_800C3514", "model": "D_800C3514"}],
                [{"id": count.item.id, "file": files[count.item.id],
                  "label": "D_800C3514", "model": "func_800010C0"}],
                [{"id": "func_800C3510", "file": files[count.item.id],
                  "label": "D_800C351C", "model": "modelEnd"}],
                [{"id": "func_800C4C00", "file": files[count.item.id]},
                 {"id": count.item.id, "file": files[count.item.id]}]):
        try:
            assembly.inventory(items, bad)
        except ValueError:
            errors += 1
        else:
            raise ValueError("accepted an invalid assembly index")

    # The change of Count to Cause still assembles and has the right size.
    # Moving the mask base affects only the linked address operands.
    changes = (
        ("count", "C0_COUNT", "C0_CAUSE", (0,)),
        ("count", ".text", ".text\n#define RAW .word\nRAW 0", "unexpected assembly statement"),
        ("count", ".text", ".text\nnop", "assembly outside procedure"),
        ("count", ".end", "    nop\n.end", "wrong assembly functions"),
        ("count", "func_800C3510", "func_800CEC60", "wrong assembly functions"),
        ("count", ".text", ".data", "unexpected assembly statement"),
        ("mask", "D_800EF020", "D_800EF024", (44,)),
        ("mask", "D_800EF020", "unknown_table", "unmapped symbol"),
        ("mask", "%hi(D_800EF020)", "0x800F", "invalid assembly text relocation"),
        ("mask", "func_800C85A0:", "func_800C85A0:\nfake_hi = 0x800F", "unexpected assembly statement"),
        ("exception", "func_800CCA88", "D_800CCA88", "unmapped call"),
        ("mask", "%hi(D_800EF020)\n    addu    t2, t2, t0\n    lhu     t2, %lo(D_800EF020)",
         "0x800F\n    addu    t2, t2, t0\n    lhu     t2, -0xFE0", "unrelocated RAM address"),
        ("interrupt", "t0, 1", "t0, 0", (16,)),
        ("exception", "PRIORITY_IDLE, PRIORITY_SW0", "PRIORITY_SW0, PRIORITY_IDLE",
         "linked assembly .rodata differs"),
        ("exception", ".word softInterrupt0", ".word softInterrupt1", "linked assembly .rodata differs"),
        ("exception", ".Lirq_targets:\n    .word chooseThread", ".word chooseThread\n.Lirq_targets:",
         "missing assembly table label"),
        ("exception", ".Lirq_priority", "D_800EEF08", "private assembly definition D_800EEF08 at 800EEF00"),
        ("exception", ".word softInterrupt0", ".word 0", "unexpected assembly data"),
        ("exception", ".globl D_800C54C8", "", "wrong assembly interior labels"),
    )
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        for stem, before, after, expect in changes:
            before, after = named(before), named(after)
            source = assembly.DIRECTORY / (stem + ".s")
            unit = units["src/os/asm/" + source.name]
            text = source.read_text(encoding="ascii")
            if before not in text:
                raise ValueError(f"stale assembly control: {before}")
            draft = Path(folder, source.name)
            draft.write_text(text.replace(before, after), encoding="ascii", newline="\n")
            table = sections.get((files[unit[0].id], ".rodata"))
            first, *rest = assembly.compare(check, unit, draft, tool, symbols, memory, table)
            if isinstance(expect, tuple):
                failed = first.error or first.differences != expect or any(not r.passed for r in rest)
            else:
                failed = expect not in first.error
            if first.passed or failed:
                raise ValueError(f"unexpected assembly result for {before}: {check.describe(first)}")
            errors += 1

        # A valid assembly file cannot cover up a missing C model or bad C data.
        item = count.item
        unit = [i for i in items.values() if i.file == item.file]
        text = (ROOT / item.file).read_text()
        models = {item.id: files[item.id]}
        for before, after in (("func_800C3510", "missingCount"), ("MI_MASK_ROW(8)", "MI_MASK_ROW(0)")):
            draft = Path(folder, "processor.c")
            draft.write_text(text.replace(named(before), after), newline="\n")
            raw = check.compare([item], draft, tool, symbols, sections, memory, unit, models=models)
            with ThreadPoolExecutor(max_workers=1) as pool:
                bad, = assembly.combine(check, raw, models, units, tool, symbols, sections, memory, {}, pool)
            if bad.passed or "invalid C model or storage" not in bad.error or bad.initialized or bad.objects:
                raise ValueError(f"assembly masked bad C input: {before}")
            errors += 1

        # A partial model file must not give an assembly sibling its C
        # data on a full check when that same item would fail in isolation.
        definition = named("unsigned int func_800C3510(void)")
        block = text[text.index(definition):text.index("\n}", text.index(definition)) + 2]
        sibling = items["func_800C85A0"]
        for replacement in ("", "static " + block):
            draft.write_text(text.replace(block, replacement), newline="\n")
            for selection in (unit, [sibling]):
                raw = check.compare(selection, draft, tool, symbols, sections, memory, unit, models=files)
                if any(r.model_storage is not None or "missing global C model" not in r.error for r in raw):
                    raise ValueError("assembly retained data from a missing or private processor model")
                errors += 1

        # The return PC initialized in thread.c is an entry within the
        # dispatcher. Its model must exist even though it has no index row.
        item = items["func_800C5388"]
        unit = [i for i in items.values() if i.file == item.file] + units[files[item.id]].entries
        draft = Path(folder, "exception.c")
        text = (ROOT / item.file).read_text()
        for replacement in ("void staleReturn(void)", "static void threadReturn(void)"):
            draft.write_text(text.replace("void threadReturn(void)", replacement), newline="\n")
            bad, = check.compare([item], draft, tool, symbols, sections, memory, unit, models=files)
            if bad.model_storage is not None or bad.passed:
                raise ValueError("the return entry lost its C model")
            errors += 1

    print(f"OS assembly passed for {len(results)} functions, {sum(r.item.size for r in results)} bytes"
          f" and {errors} negative controls")
    return results, errors
