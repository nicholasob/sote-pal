"""Bounded loader examples. Never enter main or access emulated peripherals."""
from dataclasses import replace
from hashlib import sha256
import struct
import unicorn as uc
from unicorn import mips_const as reg
from lzh import distance_prefixes
from rom import BOOT, DISTANCE_TABLES, MAIN, MAIN_HASH, loader_parts, original

BASE = 0x80000000
ENTRY = 0x80019120
STACK = 0x80114A10
TEMP = 0x80300000
CLEAR = 0x400000
GUARD = b"\xA5" * 64
STACK_LOW = 0x80114908
STACK_SPAN = 0x80114A50 - STACK_LOW
CALLEE_SAVED = (*range(reg.UC_MIPS_REG_S0, reg.UC_MIPS_REG_S7 + 1),
                reg.UC_MIPS_REG_GP, reg.UC_MIPS_REG_FP)
LIVE_COMPRESSED = (
    (0x80114978, 8),   # rebuildHuffman ($s0, $s1) at SP=0x80114970
    (0x80114998, 8),   # updateHuffman ($s0, $ra) at SP=0x80114980
    (0x801149B8, 40),  # decodeHuffmanLzss ($s0..$s7, $fp, $ra) at SP=0x801149A0
    (0x801149F4, 8),   # loadMain ($ra, $a2) at SP=0x801149E0
)
LIVE_RAW = ((0x801149F4, 4),)  # loadMain ($ra) at SP=0x801149E0
_REBUILD_STREAM = None


def machine(data, code):
    vm = uc.Uc(uc.UC_ARCH_MIPS, uc.UC_MODE_MIPS32 | uc.UC_MODE_BIG_ENDIAN)
    # The loader stores a full 4 MiB *after* the output. Use a linear model
    # large enough for the final address, without assuming RAM mirroring.
    vm.mem_map(0, 0x500000, uc.UC_PROT_READ | uc.UC_PROT_WRITE)
    vm.mem_protect(0, 0x2000, uc.UC_PROT_ALL)
    if code is None:
        vm.mem_write(BOOT - BASE, data[0x1000:0x2A40])
    else:
        # Only the compression flag and the input bounds come from the header.
        vm.mem_write(0x1276, data[0x1E76:0x1E80])
        for pc, body in code.items():
            vm.mem_write(pc - BASE, body)
    vm.reg_write(reg.UC_MIPS_REG_SP, STACK)
    return vm


def run(vm, start, stop):
    try:
        vm.emu_start(start, stop, timeout=30_000_000)
    except uc.UcError as error:
        raise ValueError(f"loader stopped at {vm.reg_read(reg.UC_MIPS_REG_PC):08X}: {error}") from error
    if vm.reg_read(reg.UC_MIPS_REG_PC) != stop:
        pc = vm.reg_read(reg.UC_MIPS_REG_PC)
        raise ValueError(f"loader stopped at {pc:08X} before {stop:08X}")


def _check_pre_clear_stack(vm, poison, live_ranges, saved_ra, saved_regs=None, *, compressed=True):
    """Verify exact live loader stack accesses before loadMain's 4 MiB zero loop."""
    window = bytes(vm.mem_read(STACK_LOW - BASE, STACK_SPAN))
    allowed = bytearray(STACK_SPAN)
    for start, length in live_ranges:
        lo = start - STACK_LOW
        allowed[lo:lo + length] = b"\x01" * length
    for i, byte in enumerate(window):
        if not allowed[i] and byte != poison:
            raise ValueError(f"unexpected loader stack write at {STACK_LOW + i:08X}")

    def word(addr):
        return struct.unpack_from(">I", window, addr - STACK_LOW)[0]

    if word(0x801149F4) != (saved_ra & 0xFFFFFFFF):
        raise ValueError(f"loader stack slot at 801149F4: {word(0x801149F4):08X} != {saved_ra & 0xFFFFFFFF:08X}")
    if compressed:
        if word(0x801149F8) != 0:
            raise ValueError(f"loader stack slot at 801149F8: {word(0x801149F8):08X} != 00000000")
        if word(0x801149DC) != 0x80001198:
            raise ValueError(f"loader stack slot at 801149DC: {word(0x801149DC):08X} != 80001198")
        if word(0x8011499C) != 0x80000F50:
            raise ValueError(f"loader stack slot at 8011499C: {word(0x8011499C):08X} != 80000F50")
        if saved_regs is not None:
            expected_saved = [saved_regs[r] & 0xFFFFFFFF for r in
                              (*range(reg.UC_MIPS_REG_S0, reg.UC_MIPS_REG_S7 + 1), reg.UC_MIPS_REG_FP)]
            actual_saved = [word(0x801149B8 + 4 * i) for i in range(9)]
            if actual_saved != expected_saved:
                raise ValueError(f"decodeHuffmanLzss saved register mismatch: {actual_saved} != {expected_saved}")
    return window


def load(data, code, raw=None, *, vm=None, poison=0xA5):
    if vm is None:
        vm = machine(data, code)
    first, end = struct.unpack_from(">II", data, 0x1E78)
    if raw is None:
        payload = data[first:end]
        size, = struct.unpack_from(">I", payload)
    else:
        # Exercise the alternate branch with a small, uncompressed test payload.
        payload = raw
        size = len(payload)
        vm.mem_write(0x1276, struct.pack(">HII", 0, first, first + size))
    out = MAIN - BASE
    vm.mem_write(out, payload)
    vm.mem_write(out + size, bytes([poison]) * CLEAR + GUARD)
    if code is not None and len(code.get(BOOT, b"")) != 20:
        raise ValueError("missing game entry stub")
    # Prove that the game sets its own SP and jumps without changing RA.
    vm.reg_write(reg.UC_MIPS_REG_SP, 0x8123FFF0)
    saved = vm.reg_read(reg.UC_MIPS_REG_RA)
    incoming = {r: vm.reg_read(r) & 0xFFFFFFFF for r in CALLEE_SAVED}
    run(vm, BOOT, 0x800010C0)
    if vm.reg_read(reg.UC_MIPS_REG_SP) != STACK or vm.reg_read(reg.UC_MIPS_REG_RA) != saved:
        raise ValueError("unexpected entry stack or return address")
    copied = 0x80000DA0 if raw is None else 0x800011C8
    run(vm, 0x800010C0, copied)
    if vm.mem_read(TEMP - BASE, len(payload)) != payload:
        raise ValueError("loader copied the wrong input")
    # Pause right before loadMain's 4 MiB zero loop to verify live stack bounds.
    pre_clear = 0x80001198 if raw is None else 0x8000122C
    run(vm, copied, pre_clear)
    _check_pre_clear_stack(
        vm, poison, LIVE_COMPRESSED if raw is None else LIVE_RAW,
        saved, incoming, compressed=(raw is None),
    )
    run(vm, pre_clear, 0x80001250)
    result = bytes(vm.mem_read(out, size))
    if raw is None and sha256(result).hexdigest() != MAIN_HASH:
        raise ValueError("startup output hash mismatch")
    if raw is not None and result != raw:
        raise ValueError("uncompressed payload mismatch")
    if vm.mem_read(out + size, CLEAR) != bytes(CLEAR):
        raise ValueError("incomplete memory clear")
    if vm.mem_read(out + size + CLEAR, len(GUARD)) != GUARD:
        raise ValueError("memory clear overrun")
    # Execute just the call and its delay slot. Unicorn checks execute access
    # on the stop address too, so allow that page only for this last step.
    vm.mem_protect((ENTRY - BASE) & ~4095, 4096, uc.UC_PROT_ALL)
    run(vm, 0x80001250, ENTRY)
    if vm.reg_read(reg.UC_MIPS_REG_RA) != 0x80001258 or vm.reg_read(reg.UC_MIPS_REG_SP) != STACK - 0x30:
        raise ValueError("unexpected handoff registers")
    for r in CALLEE_SAVED:
        actual = vm.reg_read(r) & 0xFFFFFFFF
        if actual != incoming[r]:
            raise ValueError(f"loader altered callee-saved register {r}: {actual:08X} != {incoming[r]:08X}")
    return result


def _synthetic_rebuild_stream(count=32500, byte_val=0x41):
    """Build a small valid adaptive-Huffman stream that reaches rebuildHuffman (0x8000)."""
    global _REBUILD_STREAM
    if _REBUILD_STREAM is not None and count == 32500 and byte_val == 0x41:
        return _REBUILD_STREAM
    symbols = 314
    nodes = 2 * symbols - 1
    root = nodes - 1
    freq = [1] * symbols + [0] * (nodes - symbols) + [0xFFFF]
    child = [i + nodes for i in range(symbols)] + [0] * (nodes - symbols)
    parent = [0] * (nodes + symbols)
    for i in range(symbols):
        parent[i + nodes] = i
    i = 0
    for node in range(symbols, nodes):
        freq[node] = freq[i] + freq[i + 1]
        child[node] = i
        parent[i] = parent[i + 1] = node
        i += 2

    def rebuild():
        j = 0
        for idx in range(nodes):
            if child[idx] >= nodes:
                freq[j] = (freq[idx] + 1) // 2
                child[j] = child[idx]
                j += 1
        i2 = 0
        for j2 in range(symbols, nodes):
            w = freq[i2] + freq[i2 + 1]
            freq[j2] = w
            k = j2 - 1
            while w < freq[k]:
                k -= 1
            k += 1
            for m in range(j2, k, -1):
                freq[m] = freq[m - 1]
                child[m] = child[m - 1]
            freq[k] = w
            child[k] = i2
            i2 += 2
        for idx in range(nodes):
            k = child[idx]
            if k >= nodes:
                parent[k] = idx
            else:
                parent[k] = parent[k + 1] = idx

    bits = bytearray()
    acc = 0
    nbits = 0
    for _ in range(count):
        node = parent[byte_val + nodes]
        path = []
        while node != root:
            p = parent[node]
            path.append(node - child[p])
            node = p
        for b in reversed(path):
            acc = (acc << 1) | b
            nbits += 1
            if nbits == 8:
                bits.append(acc)
                acc = 0
                nbits = 0
        if freq[root] == 0x8000:
            rebuild()
        s = parent[byte_val + nodes]
        while True:
            freq[s] += 1
            w = freq[s]
            other = s + 1
            if w > freq[other]:
                while w > freq[other + 1]:
                    other += 1
                freq[s] = freq[other]
                freq[other] = w
                ci = child[s]
                parent[ci] = other
                if ci < nodes:
                    parent[ci + 1] = other
                cj = child[other]
                child[other] = ci
                parent[cj] = s
                if cj < nodes:
                    parent[cj + 1] = s
                child[s] = cj
                s = other
            s = parent[s]
            if s == 0:
                break
    if nbits:
        bits.append(acc << (8 - nbits))
    stream = struct.pack(">I", count) + bytes(bits)
    stream += bytes((-len(stream)) & 3)
    if count == 32500 and byte_val == 0x41:
        _REBUILD_STREAM = stream
    return stream


def boot_stack(data, code):
    """Check live loader stack bounds and callee-saved preservation across dual poisons and differing saved regs."""
    count = 32500
    payload = _synthetic_rebuild_stream(count, 0x41)
    first, _ = struct.unpack_from(">II", data, 0x1E78)
    out = MAIN - BASE
    profiles = (
        (0xA5, 0x81234560, {
            **{reg.UC_MIPS_REG_S0 + i: 0x11110000 + i for i in range(8)},
            reg.UC_MIPS_REG_GP: 0x33330028,
            reg.UC_MIPS_REG_FP: 0x22220030,
        }),
        (0x5A, 0x87654320, {
            **{reg.UC_MIPS_REG_S0 + i: 0xA5A50010 + i for i in range(8)},
            reg.UC_MIPS_REG_GP: 0x5A5A0028,
            reg.UC_MIPS_REG_FP: 0x44440030,
        }),
    )
    written_union = set()
    for poison, saved_ra, saved_regs in profiles:
        vm = machine(data, code)
        vm.mem_write(0x1276, struct.pack(">HII", 1, first, first + len(payload)))
        vm.mem_write(out, payload)
        vm.mem_write(out + count, bytes([poison]) * CLEAR + GUARD)
        vm.reg_write(reg.UC_MIPS_REG_SP, 0x8123FFF0)
        vm.reg_write(reg.UC_MIPS_REG_RA, saved_ra)
        for r, val in saved_regs.items():
            vm.reg_write(r, val)
        rebuild_sps = []

        def on_rebuild(cpu, pc, sz, _):
            rebuild_sps.append(cpu.reg_read(reg.UC_MIPS_REG_SP) & 0xFFFFFFFF)

        vm.hook_add(uc.UC_HOOK_CODE, on_rebuild, begin=0x80000848, end=0x80000848)
        run(vm, BOOT, 0x800010C0)
        if vm.reg_read(reg.UC_MIPS_REG_SP) != STACK or vm.reg_read(reg.UC_MIPS_REG_RA) != saved_ra:
            raise ValueError("unexpected entry stack or return address")
        run(vm, 0x800010C0, 0x80001198)
        if not rebuild_sps or min(rebuild_sps) != STACK - 0xA0:
            raise ValueError(f"unexpected rebuildHuffman stack pointer: {rebuild_sps}")
        window = _check_pre_clear_stack(vm, poison, LIVE_COMPRESSED, saved_ra, saved_regs, compressed=True)
        for i, byte in enumerate(window):
            if byte != poison:
                written_union.add(STACK_LOW + i)
        run(vm, 0x80001198, 0x80001250)
        if bytes(vm.mem_read(out, count)) != b"A" * count:
            raise ValueError("synthetic boot_stack output mismatch")
        if bytes(vm.mem_read(STACK_LOW - BASE, STACK_SPAN)) != bytes(STACK_SPAN):
            raise ValueError("loader clear loop did not wipe its own stack")
        vm.mem_protect((ENTRY - BASE) & ~4095, 4096, uc.UC_PROT_ALL)
        run(vm, 0x80001250, ENTRY)
        if vm.reg_read(reg.UC_MIPS_REG_RA) != 0x80001258 or vm.reg_read(reg.UC_MIPS_REG_SP) != STACK - 0x30:
            raise ValueError("unexpected handoff registers")
        for r, expected in saved_regs.items():
            actual = vm.reg_read(r) & 0xFFFFFFFF
            if actual != expected:
                raise ValueError(f"loader altered callee-saved register {r}: {actual:08X} != {expected:08X}")
    expected_union = {a for start, length in LIVE_COMPRESSED for a in range(start, start + length)}
    if written_union != expected_union:
        missing = sorted(hex(a) for a in expected_union - written_union)
        extra = sorted(hex(a) for a in written_union - expected_union)
        raise ValueError(f"loader live stack write set mismatch: missing={missing}, extra={extra}")


def lzss(data, code):
    # Three literal bytes, an overlapping back-reference and the end marker.
    vm = machine(data, code)
    vm.mem_write(TEMP - BASE, b"\x07abc\x70\x01\x00\x00")
    vm.mem_write(MAIN - BASE, GUARD)
    vm.reg_write(reg.UC_MIPS_REG_A0, TEMP)
    vm.reg_write(reg.UC_MIPS_REG_A1, MAIN)
    vm.reg_write(reg.UC_MIPS_REG_RA, 0x80001268)
    run(vm, 0x80000458, 0x80001268)
    expected = b"abc" * 4
    if (vm.reg_read(reg.UC_MIPS_REG_V0) != MAIN + len(expected)
            or vm.mem_read(MAIN - BASE, len(GUARD)) != expected + GUARD[len(expected):]):
        raise ValueError("LZSS copy or return pointer mismatch")


def distances(data, code):
    """Feed a single match to a fresh Huffman tree for every distance code."""
    vm = machine(data, code)
    out = 0x80010000
    window = 4096
    # Distinct triples distinguish the source positions, including short overlaps.
    seed = bytes(i & 255 if i % 2 == 0 else 2 * (i >> 8) + 1 for i in range(window + 128))
    vm.reg_write(reg.UC_MIPS_REG_RA, 0x80001268)
    for high, prefix in enumerate(distance_prefixes()):
        for low in range(64):
            d = high * 64 + low
            # Initial leaves are consecutive. Take their path to the root in reverse.
            length = 3 + d % 58
            node = 253 + length
            path = ""
            while node < 626:
                path = str(node % 2) + path
                node = 314 + node // 2
            bits = path + prefix + f"{low:06b}"
            packet = struct.pack(">II", length, int(bits.ljust(32, "0"), 2))
            vm.mem_write(TEMP - BASE, packet)
            vm.mem_write(out - BASE - window, seed)
            vm.reg_write(reg.UC_MIPS_REG_A0, TEMP)
            vm.reg_write(reg.UC_MIPS_REG_A1, out)
            vm.emu_start(0x80000DA0, 0x80001268, count=30000)
            # At the last 60 codes the source wraps into the output buffer.
            src = window - 1 - d
            if src < 60:
                src += window
            wanted = bytearray(seed)
            for i in range(length):
                wanted[window + i] = wanted[src + i]
            if (vm.reg_read(reg.UC_MIPS_REG_PC) != 0x80001268
                    or vm.reg_read(reg.UC_MIPS_REG_V0) != out + length
                    or vm.mem_read(out - BASE - window, len(seed)) != wanted):
                raise ValueError(f"distance {d}, length {length}, prefix {prefix}")


def placement(results):
    """Make sure missing table bytes cannot fall back to the original."""
    group = [r for r in results if r.item.address < MAIN]
    parts = loader_parts(group)
    item = next(r for r in group if r.item.symbol == "decodeHuffmanLzss")
    start = max(a for a in parts if a <= DISTANCE_TABLES)
    blob = parts[start]
    cases = [
        ((), "missing decoder distance tables"),
        (((start, blob[:-1]),), "missing decoder distance tables"),
        (((start, blob), (start + 1, blob[1:])), "overlapping loader parts"),
        (((start, blob), (start, blob[:-1])), "inconsistent loader data"),
        (((MAIN, blob),), "not loader data"),
    ]
    for fragments, expected in cases:
        try:
            loader_parts([replace(item, initialized=fragments)])
        except ValueError as error:
            if expected not in str(error):
                raise
        else:
            raise ValueError(f"loader accepted {expected}")
    return len(cases)


def exercise(results):
    data = original()
    code = loader_parts(results)
    # Supply only the compression flag and the input bounds from the header.
    # The rebuilt run must work without the original code or distance tables.
    isolated = bytearray(data)
    isolated[0x1000:0x2A40] = b"\xA5" * (0x2A40 - 0x1000)
    isolated[0x1E76:0x1E80] = data[0x1E76:0x1E80]
    for build, source in ((None, data), (code, bytes(isolated))):
        lzss(source, build)
        distances(source, build)
        boot_stack(source, build)
        load(source, build, bytes(range(44)))
        output = load(source, build)
        label = "PAL" if build is None else "Rebuilt MIPS and C"
        print(f"{label} copied and decoded {len(output)} bytes, SHA-256 {sha256(output).hexdigest()}")
    print(f"Both cleared {CLEAR} bytes and stopped at {ENTRY:08X} before main")
    print("Raw copy, overlapping LZSS, boot stack dual-poison and all 4,096 distance codes passed on both loaders")
