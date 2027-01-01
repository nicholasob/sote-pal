"""Check gaps, aliases, relocations and a MIPS III calling convention."""
from io import BytesIO
import struct

import unicorn as uc
from unicorn import mips_const as reg
from rebuild import build_elf, load_elf, verified_image
from resources import GUARD, OUTPUT, RAM, STACK, STOP, machine
from rom import BOOT
from variables import ELFFile


def boot_image(results, sections, items, memory, routines, helpers, *, objects=(), code_slices=()):
    """Build the emulator's code from verified C and assembled OS routines."""
    if routines & helpers:
        raise ValueError("boot helper overlaps linked bytes")
    slices = dict(code_slices)
    if len(slices) != len(code_slices) or slices.keys() & (routines | helpers):
        raise ValueError("duplicate boot code slice")
    required = routines | helpers | slices.keys()
    found = {}
    for r in results:
        pc = r.item.address
        if pc not in required:
            continue
        if pc in found or items.get(r.item.id) != r.item:
            raise ValueError(f"duplicate or inconsistent boot function at {pc:08X}")
        if r.passed:
            found[pc] = r
    missing = required - found.keys()
    if missing:
        raise ValueError(f"missing linked boot functions {sorted(map(hex, missing))}")
    for pc in helpers | slices.keys():
        r = found[pc]
        size = r.item.size
        if not r.assembly or len(r.actual) != size or r.actual != memory[pc-BOOT:pc-BOOT+size]:
            raise ValueError(f"unverified assembly at {pc:08X}")

    selected = [found[pc] for pc in routines | helpers]
    sizes = {r.item.address: r.item.size for r in selected}
    image = verified_image(selected, sections)

    # The hardware hooks and the final RAM comparison address each OS
    # routine separately. Retain the ELF bytes, splitting adjacent runs.
    def separate(address, size):
        end = address + size
        for start, data in image.items():
            if start <= address and end <= start + len(data):
                break
        else:
            raise ValueError(f"missing linked region at {address:08X}")
        del image[start]
        if start < address:
            image[start] = data[:address-start]
        image[address] = data[address-start:end-start]
        if end < start + len(data):
            image[end] = data[end-start:]

    regions = set()
    for pc in helpers:
        regions.add((pc, sizes[pc]))
        regions.update((a, len(data)) for a, data in found[pc].initialized)
    for address, size in sorted(regions):
        separate(address, size)

    def add(address, data):
        if any(start < address + len(data) and address < start + len(body) for start, body in image.items()):
            raise ValueError(f"boot fixture overlaps linked bytes at {address:08X}")
        image[address] = data

    # Early startup copies just the first four exception instructions.
    for pc, length in slices.items():
        if not 0 < length <= found[pc].item.size or length % 4:
            raise ValueError(f"invalid boot code slice at {pc:08X}")
        add(pc, found[pc].actual[:length])
    for pc, data in objects:
        if pc < BOOT or not data or pc - BOOT + len(data) > len(memory):
            raise ValueError(f"invalid boot fixture at {pc:08X}")
        if any(i.address < pc + len(data) and pc < i.address + i.size for i in items.values()):
            raise ValueError(f"boot object shadows executable code at {pc:08X}")
        add(pc, data)
        if data != memory[pc-BOOT:pc-BOOT+len(data)]:
            raise ValueError(f"boot object differs at {pc:08X}")
    return image, sizes


class CallBuffers:
    """Big-endian fixtures in emulated RAM, separated by guard bytes."""

    def __init__(self, vm, start=0x80201000):
        self.vm = vm
        self.next = start
        self.guards = []

    def alloc(self, size, fill=0):
        address = self.next + len(GUARD)
        size = (size + 3) & ~3
        self.guards.extend((self.next, address + size))
        data = GUARD + bytes([fill]) * size + GUARD
        self.vm.mem_write(self.next - RAM, data)
        self.next += len(data)
        return address

    def store(self, address, fmt, *values):
        self.vm.mem_write(address - RAM, struct.pack(">" + fmt, *values))

    def read(self, address, size):
        return bytes(self.vm.mem_read(address - RAM, size))

    def load(self, address, fmt):
        layout = struct.Struct(">" + fmt)
        return layout.unpack(self.read(address, layout.size))

    def check_guards(self, verify):
        for address in self.guards:
            verify(address, GUARD)


def guarded_calls(results, sections, routines, name, limit, tables, *, timeout_us=1_000_000,
                  void_calls=None, wide=False):
    """Run a bounded linked example and check writes outside its buffers."""
    selected = [r for r in results if r.item.address in routines and r.passed]
    if {r.item.address for r in selected} != routines:
        raise ValueError(f"{name} needs all its compiled functions")
    image = verified_image(selected, sections)
    for address, size in tables:
        if not any(base <= address and address + size <= base + len(body)
                   for base, body in image.items()):
            raise ValueError(f"{name} missing verified data at {address:08X}")
    ranges = [(r.item.address, r.item.address + r.item.size) for r in selected]
    entries = set(routines)
    # A test may observe requests to a void function beyond its compiled boundary.
    # No linked byte may be shadowed. Observers do not count as executed routines.
    observers = void_calls or {}
    for address in observers:
        if address == STOP or any(a <= address < a + len(body) for a, body in image.items()):
            raise ValueError(f"{name} cannot substitute linked address {address:08X}")
    vm, call, verify = machine(image, name=name, limit=limit, timeout_us=timeout_us, wide=wide)
    executed = set()
    fault = None

    def check_block(cpu, pc, size, data):
        nonlocal fault
        pc &= 0xFFFFFFFF  # O32 addresses can be sign-extended in a 64-bit VM.
        if pc in observers:
            observers[pc](*(cpu.reg_read(reg.UC_MIPS_REG_A0 + i) for i in range(4)))
            cpu.reg_write(reg.UC_MIPS_REG_PC, cpu.reg_read(reg.UC_MIPS_REG_RA))
            return
        if pc in entries:
            executed.add(pc)
        if pc != STOP and not any(first <= pc < end for first, end in ranges):
            fault = pc
            cpu.emu_stop()

    vm.hook_add(uc.UC_HOOK_BLOCK, check_block)

    def invoke(pc, *args, writable=()):
        # Snapshot RAM because write hooks can change zero stores on
        # MIPS32. Allow the callee's stack and four O32 register homes.
        before = vm.mem_read(0, 0x400000)
        for i in range(4, len(args)):
            struct.pack_into(">I", before, STACK - RAM + 4*i, args[i] & 0xFFFFFFFF)
        try:
            result = call(pc, *args)
        except ValueError:
            if fault is not None:
                raise ValueError(f"{name} called missing code at {fault:08X}") from None
            raise
        after = vm.mem_read(0, len(before))
        for address, length in (*writable, (STACK - 0x2000, 0x2010)):
            offset = address - RAM
            after[offset:offset+length] = before[offset:offset+length]
        if after != before:
            pos = next(i for i, (a, b) in enumerate(zip(before, after)) if a != b)
            raise ValueError(f"{name} unexpected write at {RAM + pos:08X}")
        return result

    return vm, invoke, verify, executed


def object_labels():
    """Private names may repeat across files. BSS has a size but no bytes."""
    from check import Item, Result
    from sections import DataObject
    start, const, bss = 0x80010000, 0x800EC000, 0x80120000
    mapping = {}
    results = []
    for i in range(3):
        file = f"src/table{i}.c"
        item = Item(f"func_{start+4*i:08X}", start + 4*i, 4, file, f"sample{i}")
        pool, zero = const + 4*i, bss + 16*i
        mapping[file, ".rodata"] = (pool, 4)
        mapping[file, ".bss"] = (zero, 12)
        labels = (DataObject("scale", pool, 4, ".rodata", True),
                  DataObject(f"D_{zero:08X}", zero, 12, ".bss", False))
        results.append(Result(item, b"code", differences=(0,) if i == 2 else (),
                              initialized=((pool, b"data"),), objects=labels, private=i == 0))
    data = build_elf(results, mapping)
    if load_elf(data, results, mapping) != {start: b"codecode", const: b"datadata"}:
        raise ValueError("unverified object or BSS in load ranges")
    elf = ELFFile(BytesIO(data))
    table = elf.get_section_by_name(".symtab")
    names = list(table.iter_symbols())
    private = [i for i, sym in enumerate(names) if sym.name == "scale"]
    if ([names[i]["st_value"] for i in private] != [const, const+4] or
            any(names[i]["st_info"]["bind"] != "STB_LOCAL" for i in private)):
        raise ValueError("private names collapsed or exported")
    local, = [i for i, s in enumerate(names) if s.name == "sample0"]
    other, = table.get_symbol_by_name("sample1")
    if (names[local]["st_info"]["bind"] != "STB_LOCAL" or names[local]["st_info"]["type"] != "STT_FUNC"
            or names[local - 1].name != "src/table0.c" or private[0] != local + 1
            or other["st_info"]["bind"] != "STB_GLOBAL"):
        raise ValueError("wrong function binding or private symbol owner")
    zeros = [s for s in names if s.name.startswith("D_")]
    if ([(s["st_value"], s["st_size"]) for s in zeros] != [(bss, 12), (bss+16, 12)] or
            any(elf.get_section(s["st_shndx"])["sh_type"] != "SHT_NOBITS" for s in zeros)):
        raise ValueError("wrong BSS symbols")
    pos = table["sh_offset"] + private[0] * table["sh_entsize"]
    header = elf["e_shoff"] + elf.get_section_index(".symtab") * elf["e_shentsize"]
    zero_header = elf["e_shoff"] + zeros[0]["st_shndx"] * elf["e_shentsize"]
    # Address, size, binding, section, first global, BSS extent and type,
    # and a fictitious BSS load that leaves p_filesz unchanged.
    faults = [(table["sh_offset"] + local * table["sh_entsize"] + 12, ">B", 0x12),
              (pos + 4, ">I", const + 4), (pos + 8, ">I", 3), (pos + 12, ">B", 0x11),
              (pos + 14, ">H", zeros[0]["st_shndx"]), (header + 28, ">I", 1),
              (zero_header + 20, ">I", 16), (zero_header + 4, ">I", 1),
              (elf["e_phoff"] + 20, ">I", bss - start + 12)]
    # Platform, address, alignment, null symbol, visibility and data integrity.
    first, pool = elf.get_segment(0), elf.get_segment(1)
    ph = elf["e_phoff"]
    faults += [(18, ">H", 3), (36, ">I", 0), (ph + 12, ">I", 0),
               (ph + 28, ">I", 0), (table["sh_offset"] + 4, ">I", 1),
               (pos + 13, ">B", 2), (header + 36, ">I", 8),
               (first["p_offset"], ">B", 1), (pool["p_offset"], ">B", 1)]
    for offset, fmt, value in faults:
        bad = bytearray(data)
        struct.pack_into(fmt, bad, offset, value)
        try:
            load_elf(bad, results, mapping)
        except ValueError:
            continue
        raise ValueError(f"rebuilt ELF accepted a damaged field at {offset:#x}")
    return len(faults)


def elf_boundaries():
    """Alignment in the rebuilt file carries no data. BSS belongs in RAM after the image."""
    from check import Item, Result
    from sections import DataObject
    from variables import source_name

    file = "src/a.c"
    base, pool = 0x80019210, 0x800EC000
    # The letters fill up the name of the variable, so that a gap follows the string table.
    item = Item("func_80019210", base, 4, file, "sample" + "e" * (-2 - len(source_name("D_800EFD00")) & 3))

    def sample(bss):
        labels = (DataObject(f"D_{bss:08X}", bss, 12, ".bss", False),)
        results = [Result(item, b"abcd", initialized=((pool, b"hello"), (pool + 8, b"world")),
                          objects=labels)]
        return results, {(file, ".rodata"): (pool, 16), (file, ".bss"): (bss, 12)}

    expected = {base: b"abcd", pool: b"hello", pool + 8: b"world"}
    for boundary in (0x803FFFF4, 0x800EFD00):
        results, mapping = sample(boundary)
        data = build_elf(results, mapping)
        if load_elf(data, results, mapping) != expected:
            raise ValueError("valid BSS at an exact RAM boundary changed the image")
    elf = ELFFile(BytesIO(data))
    first, last = elf.get_segment(1), elf.get_segment(2)
    symbols = elf.get_section_by_name(".symtab")
    names = elf.get_section_by_name(".strtab")
    gaps = ((first["p_offset"] + 5, last["p_offset"]),
            (last["p_offset"] + 5, symbols["sh_offset"]),
            (names["sh_offset"] + names["sh_size"], elf["e_shoff"]))
    if any(not 0 < hi - lo < 4 for lo, hi in gaps):
        raise ValueError("ELF example lost an alignment gap")
    # Include the unused first string byte and the high bits of st_other.
    offsets = [byte for lo, hi in gaps for byte in range(lo, hi)]
    offsets += [names["sh_offset"], symbols["sh_offset"] + symbols["sh_entsize"] + 13]
    for off in offsets:
        wrong = bytearray(data)
        wrong[off] = 0x80
        try:
            load_elf(wrong, results, mapping)
        except ValueError:
            continue
        raise ValueError(f"unnoticed byte in rebuilt ELF at {off:#x}")

    for addr in (0x800EFCFC, 0x803FFFF8):
        try:
            build_elf(*sample(addr))
        except ValueError as exc:
            if "BSS" not in str(exc):
                raise
        else:
            raise ValueError(f"accepted BSS outside PAL RAM at {addr:08X}")
    return len(offsets) + 2


def layout():
    from check import Item, Result

    base, pool = 0x80010000, 0x800F1000
    file = "src/example.c"
    mapping = {(file, ".rodata"): (pool, 16)}
    items = [Item(f"func_{base+i*4:08X}", base + i * 4, 4, file, f"sample{i}") for i in range(4)]
    results = [Result(items[0], b"abcd", initialized=((pool, b"example"),)),
               Result(items[1], b"efgh", initialized=((pool + 3, b"mple!"),)),
               Result(items[2], b"skip", differences=(0,), initialized=((pool + 8, b"omit"),)),
               Result(items[3], b"ijkl", initialized=((pool + 9, b"end"),))]
    expected = {base: b"abcdefgh", base + 12: b"ijkl", pool: b"example!", pool + 9: b"end"}
    data = build_elf(results, mapping)
    if load_elf(data, results, mapping) != expected or build_elf(results[::-1], mapping) != data:
        raise ValueError("ELF ranges depend on compilation order or include unverified bytes")
    # Reject an ELF carrying correct symbols but missing an unnamed literal.
    # Filling the skipped instruction or truncating a segment must also fail.
    missing = [*results[:3], Result(items[3], b"ijkl")]
    bridge = [*results[:2], Result(items[2], b"skip"), results[3]]
    for wrong in (build_elf(missing, mapping), build_elf(bridge, mapping), data[:-1]):
        try:
            load_elf(wrong, results, mapping)
        except ValueError:
            continue
        raise ValueError("load ranges did not describe the verified fragments")
    problems = [
        (Result(items[1], b"efgh", initialized=((pool + 6, b"x"),)), "conflicting build data"),
        (Result(items[1], b"efgh", initialized=((pool + 15, b"xy"),)), "unmapped build data"),
        (Result(items[1], b"short"), "unverified code length"),
        (Result(Item("alias", base, 4, file, "alias"), b"abcd"), "overlapping build code"),
    ]
    for bad, reason in problems:
        try:
            build_elf([results[0], bad], mapping)
        except ValueError as e:
            if reason not in str(e):
                raise
        else:
            raise ValueError(f"rebuilt ELF accepted {reason}")
    # Missing C and shadowing a linked instruction or pool must fail even
    # if the test has access to a complete PAL image.
    indexed = {it.id: it for it in items}
    memory = bytearray(pool - BOOT + 16)
    memory[base-BOOT:base-BOOT+8] = b"abcdefgh"
    helper = Result(items[1], b"efgh", assembly="helper.s")
    valid = [results[0], helper]
    for whole in (True, False):
        image, sizes = boot_image(valid, mapping, indexed, memory, {base},
                                  {base+4} if whole else set(),
                                  code_slices=() if whole else ((base+4, 4),))
        if image != {base: b"abcd", base+4: b"efgh", pool: b"example"} or (base+4 in sizes) != whole:
            raise ValueError("boot image lost a boundary between C and assembly")
    cases = [
        (results, {base + 8}, set(), (), "missing linked boot functions"),
        (results, {base}, {base}, (), "overlaps linked bytes"),
        (results, {base}, {base+4}, (), "unverified assembly"),
        (valid, {base}, {base+8}, (), "missing linked boot functions"),
        (valid + [helper], {base}, {base+4}, (), "duplicate or inconsistent"),
        (valid, {base}, set(), ((base+4, 8),), "invalid boot code slice"),
        (valid, {base}, {base+4}, ((base+4, 4),), "duplicate boot code slice"),
        ([results[0], Result(items[1], b"bad!", assembly="helper.s")],
         {base}, {base+4}, (), "unverified assembly"),
    ]
    for inputs, routines, helpers, slices, message in cases:
        try:
            boot_image(inputs, mapping, indexed, memory, routines, helpers, code_slices=slices)
        except ValueError as error:
            if message not in str(error):
                raise
        else:
            raise ValueError(f"boot image accepted {message}")
    object_cases = [
        (pool - 1, bytes(2), "overlaps linked bytes"),
        (BOOT - 1, bytes(1), "invalid boot fixture"),
        (base + 8, bytes(4), "shadows executable code"),
        (pool, bytes(4), "overlaps linked bytes"),
        (pool + 12, bytes(8), "invalid boot fixture"),
        (pool + 12, b"WRNG", "boot object differs"),
    ]
    for address, data, message in object_cases:
        try:
            boot_image(results, mapping, indexed, memory, {base}, set(), objects=[(address, data)])
        except ValueError as error:
            if message not in str(error):
                raise
        else:
            raise ValueError(f"boot image accepted {message}")
    return 3 + len(problems) + len(cases) + len(object_cases) + object_labels() + elf_boundaries()


def arithmetic(results, sections):
    integer = [r for r in results if r.item.file == "src/libc/wide_integer.c"]
    code = verified_image(integer, sections)
    vm, call, verify = machine(code, name="arithmetic", wide=True)
    mask = (1 << 64) - 1

    def halves(value):
        return value >> 32, value & 0xFFFFFFFF

    def check(pc, a, b, expected):
        high = call(pc, *halves(a), *halves(b))
        low = vm.reg_read(reg.UC_MIPS_REG_V1) & 0xFFFFFFFF
        if high << 32 | low != expected & mask:
            raise ValueError(f"64-bit arithmetic failed at {pc:08X}, arguments {a}, {b}")

    for n in (1, 31, 32, 63):
        x = 0xCBA9876543210FED
        check(0x800C03D0, x, n, x >> n)
        check(0x800C0474, x, n, x << n)
        check(0x800C0664, x, n, (x - (1 << 64)) >> n)
    for x, y in ((mask, 65537), (1 << 48, 0x123456789), (128, 512), (0, 7)):
        check(0x800C0538, x, y, x * y)
        check(0x800C0438, x, y, x // y)
        check(0x800C03FC, x, y, x % y)
        check(0x800C04A0, x, y, x % y)
    for x, y in ((-100, 7), (100, -7), (-100, -7), (-10, 5), (1 << 45, 59)):
        check(0x800C04DC, x, y, (-1 if (x < 0) != (y < 0) else 1) * (abs(x) // abs(y)))
        check(0x800C05C8, x, y, x % y)
    vm.mem_write(OUTPUT - RAM, GUARD * 3)
    x = 0x123456789ABCDEF0
    call(0x800C0568, OUTPUT + 16, OUTPUT + 24, *halves(x), 137)
    verify(OUTPUT, GUARD + struct.pack(">QQ", *divmod(x, 137)) + GUARD)
    print("MIPS III arithmetic passed for 10 rebuilt helpers, including shifts across the word boundary")
