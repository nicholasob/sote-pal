"""Load synthetic level data through the PI register, access queue and texture cache."""
import struct

import unicorn as uc

from linked import CallBuffers, guarded_calls
from processor import DISABLE, RESTORE, STATUS, Hardware
from os_calls import REMOVE as REMOVE_THREAD
from resources import HEADER, RAM

LOAD_TEXTURE, RELOCATE_LEVEL, READ_ROM = 0x80019CF0, 0x80019DE4, 0x8001972C
READ_WORD, RAW_READ_WORD = 0x800C1C80, 0x800C99E0
PI_CREATE_Q, PI_GET_ACCESS, PI_REL_ACCESS = 0x800CB110, 0x800CB160, 0x800CB1A4
CREATE_MQ, RECV_MESG, SEND_MESG = 0x800BE940, 0x800BE6E0, 0x800C4A90
EXECUTED = {
    LOAD_TEXTURE, RELOCATE_LEVEL, READ_ROM, READ_WORD, RAW_READ_WORD,
    PI_CREATE_Q, PI_GET_ACCESS, PI_REL_ACCESS, CREATE_MQ, RECV_MESG, SEND_MESG,
}
CP0 = {DISABLE, RESTORE}

ROM_BASE_ADDR = 0x80000308
ROUTINES = EXECUTED | {REMOVE_THREAD}  # carries the initial thread lists
THREAD_TAIL = 0x800E9AD0
PI_INIT = 0x800E9EA0
PI_MSG, PI_QUEUE = 0x80197D00, 0x80197D08
PI_MMIO, CART_MMIO, CART_MMIO_SIZE = 0x04600000, 0x10000000, 0x00800000
CART_BASE, ALT_CART_BASE = 0x10000000, 0x10400000

TEXTURE_COUNT = 4000
TEXTURE_BASE = 0x80900000
TEX_ROM = 0x00120000
SENTINEL_WORD = 0xDEADBEEF
HEADER_EXTRA = (0x11223344, 0x55667788, 0x99AABBCC)
ARRAY_BASES = tuple(0x80301000 + 0x1000 * i for i in range(8))
TAG_STRIDES = (0x48, 0x48, 0x14, 0x18, 0x18, 0x2C, 0x0C, 0x10)
QUEUE_FMT = struct.Struct(">6I")


def _words(*values):
    return struct.pack(f">{len(values)}I", *(v & 0xFFFFFFFF for v in values))


def _build_texture_rom():
    """Build a synthetic texture archive with poison sentinels, zero-size slot and duplicate offset."""
    blobs = {
        "p0": bytes(range(0x10, 0x1C)),  # 12 B (3 words, non-16-aligned)
        "p1": bytes(range(0x20, 0x28)),  # 8 B  (2 words, shared by indices 1 and 3)
        "p2": b"",                       # 0 B
        "p4": bytes(range(0x40, 0x54)),  # 20 B (5 words, non-16-aligned)
        "p5": bytes(range(0x60, 0x70)),  # 16 B (4 words, 16-aligned)
    }
    slots = ("p0", "p1", "p2", "p1", "p4", "p5")
    count = len(slots)
    table_end = 0x14 + 8 * count
    cursor = (table_end + 15) & ~15
    rel, body = {}, bytearray()
    for key, blob in blobs.items():
        body.extend(_words(0x5A5A5A5A))
        cursor += 4
        rel[key] = cursor
        body.extend(blob)
        cursor += len(blob)
        body.extend(_words(0xA5A5A5A5))
        cursor += 4
    table = bytearray(_words(count, *HEADER_EXTRA))
    table.extend(_words(*(TEXTURE_BASE + rel[k] for k in slots)))
    sentinel = TEX_ROM + len(table)
    table.extend(_words(SENTINEL_WORD))
    table.extend(_words(*(len(blobs[k]) // 4 for k in slots)))
    table.extend(bytes(((table_end + 15) & ~15) - len(table)))
    return bytes(table) + bytes(body), {
        "count": count,
        "sentinel": sentinel,
        "offsets": [rel[k] for k in slots],
        "payloads": [blobs[k] for k in slots],
    }


def _pack_map(size_bytes, entries):
    # One 32-bit mask covers 32 words. Derive the count from byte capacity.
    bwords = (size_bytes + 127) // 128
    nwords = size_bytes // 4
    bits = [0] * bwords
    words = [0x13579BD0 + (i & 0xFFFF) for i in range(nwords)]
    for idx, marked, value in entries:
        if idx < nwords:
            words[idx] = value & 0xFFFFFFFF
        if marked:
            bits[idx >> 5] |= 1 << (31 - (idx & 31))
    return _words(size_bytes, *bits, *words), bwords, words


def _tex_reads(meta, index):
    off = TEX_ROM + 0x10 + index * 4
    size = TEX_ROM + 0x14 + (meta["count"] + index) * 4
    base = TEX_ROM + meta["offsets"][index]
    return [off, size] + [base + 4 * k for k in range(len(meta["payloads"][index]) // 4)]


def exercise(results, sections):
    cp0_code = {r.item.address: r.actual for r in results
                if r.item.address in CP0 and r.passed and r.assembly}
    if set(cp0_code) != CP0:
        raise ValueError("level reads require both assembled interrupt helpers")
    vm, invoke, verify, executed = guarded_calls(
        results, sections, ROUTINES | CP0, "level reads", 1_500_000,
        [(PI_INIT, 4), (THREAD_TAIL, 24)], timeout_us=5_000_000)
    hw = Hardware()
    hw.intercept(vm, cp0_code)
    tex_rom, meta = _build_texture_rom()
    count = meta["count"]
    state = {
        "cart_base": CART_BASE, "status": 0x2000FF03, "locked": True,
        "polls": [], "polled": 0, "poll_count": 0, "inits": 0, "err": None, "reads": [],
    }

    def fail(cpu, msg):
        if state["err"] is None:
            state["err"] = msg
        cpu.emu_stop()

    def check_queue(cpu, label):
        want_valid = 0 if state["locked"] else 1
        if struct.unpack(">I", vm.mem_read(PI_INIT - RAM, 4))[0] != 1:
            return fail(cpu, f"{label} with uninitialized PI queue")
        q = QUEUE_FMT.unpack(vm.mem_read(PI_QUEUE - RAM, 24))
        want = (THREAD_TAIL, THREAD_TAIL, want_valid, 0, 1, PI_MSG)
        if q != want:
            return fail(cpu, f"{label} bad PI queue {q} != {want}")
        if hw.control[STATUS] != state["status"]:
            return fail(cpu, f"{label} bad CP0 Status {hw.control[STATUS]:08X} != {state['status']:08X}")
        return True

    def on_pi_read(cpu, off, size, data):
        if size != 4 or off != 0x10:
            fail(cpu, f"unexpected PI MMIO read +0x{off:X} width {size}")
            return 0
        if not check_queue(cpu, "PI_STATUS"):
            return 0
        state["polled"] += 1
        state["poll_count"] += 1
        return state["polls"].pop(0) if state["polls"] else 0

    def on_cart_read(cpu, off, size, data):
        phys = CART_MMIO + off
        if size != 4 or (phys & 3):
            fail(cpu, f"bad cart read width {size} at {phys:08X}")
            return 0
        if not check_queue(cpu, "cart read"):
            return 0
        if state["polled"] < 1:
            fail(cpu, f"cart read at {phys:08X} without PI_STATUS poll")
            return 0
        dev = phys - state["cart_base"]
        if dev == meta["sentinel"] or not TEX_ROM <= dev <= TEX_ROM + len(tex_rom) - 4:
            fail(cpu, f"out-of-range or sentinel cart read phys={phys:08X} dev={dev:08X}")
            return 0
        state["polled"] = 0
        state["reads"].append(dev)
        return struct.unpack_from(">I", tex_rom, dev - TEX_ROM)[0]

    def on_bad_write(cpu, off, size, value, data):
        fail(cpu, f"unexpected MMIO write +0x{off:X} width {size} val={value:08X}")

    def on_init(cpu, pc, size, data):
        state["inits"] += 1

    vm.mmio_map(PI_MMIO, 0x1000, on_pi_read, None, on_bad_write, None)
    vm.mmio_map(CART_MMIO, CART_MMIO_SIZE, on_cart_read, None, on_bad_write, None)
    vm.hook_add(uc.UC_HOOK_CODE, on_init, begin=PI_CREATE_Q, end=PI_CREATE_Q)

    def run(pc, *args, writable=(), polls=(), status=0x2000FF03, locked=True,
            cart_base=CART_BASE, want_inits=0, want_cs=None, want_polls=None):
        state.update(cart_base=cart_base, status=status, locked=locked,
                     polls=list(polls), polled=0, poll_count=0, inits=0, err=None)
        state["reads"].clear()
        hw.control[STATUS] = status
        hw.trace.clear()
        vm.mem_write(ROM_BASE_ADDR - RAM, _words(cart_base))
        try:
            res = invoke(pc, *args, writable=writable)
        except ValueError:
            if state["err"] is not None:
                raise ValueError(f"PI register error: {state['err']}") from None
            raise
        if state["err"] is not None:
            raise ValueError(f"PI register error: {state['err']}")
        if state["polls"]:
            raise ValueError(f"unconsumed PI_STATUS schedule {state['polls']}")
        if state["polled"]:
            raise ValueError("PI_STATUS polled without following cart read")
        if hw.control[STATUS] != status:
            raise ValueError(f"CP0 Status leaked: {hw.control[STATUS]:08X} != {status:08X}")
        if state["inits"] != want_inits:
            raise ValueError(f"PI queue init count {state['inits']} != {want_inits}")
        nwords = len(state["reads"])
        exp_cs = (2 * nwords + want_inits) if want_cs is None else want_cs
        writes = [row[2] for row in hw.trace if row[:2] == ("cpuWrite", STATUS)]
        if writes != [status & ~1, status] * exp_cs:
            raise ValueError(f"CP0 critical sections mismatch: got {len(writes)//2}, want {exp_cs}")
        if want_polls is None:
            want_polls = nwords
        if state["poll_count"] != want_polls:
            raise ValueError(f"PI_STATUS poll count {state['poll_count']} != {want_polls}")
        return res, list(state["reads"])

    # Verify initial linked .data and poison BSS/padding before cold start.
    verify(PI_INIT, bytes(4))
    verify(THREAD_TAIL, struct.pack(">Ii4I", 0, -1, THREAD_TAIL, THREAD_TAIL, 0, 0))
    vm.mem_write(PI_MSG - RAM, _words(0xCAFEBABE, 0x5A5A5A5A) + b"\x33" * 24)

    buf = CallBuffers(vm)
    word_out = buf.alloc(4, fill=0xDD)
    tail_buf = buf.alloc(16, fill=0xDD)
    level = buf.alloc(0x48, fill=0x77)
    for i, base in enumerate(ARRAY_BASES):
        buf.store(level + 0x14 + 4 * i, "I", base)
    textures = buf.alloc(TEXTURE_COUNT * 4, fill=0xCC)
    next_ptr = buf.alloc(4)
    tex_heap = buf.alloc(0x220, fill=0xEE)
    tex_base = (tex_heap + 15) & ~15
    vm.mem_write(HEADER + 0x28 - RAM, _words(TEX_ROM))

    # The first word initializes the queue once, waits for both busy bits to clear and preserves padding.
    cold_w = [(PI_INIT, 4), (PI_MSG, 4), (PI_QUEUE, 24), (word_out, 4)]
    ret, reads = run(READ_WORD, TEX_ROM, word_out, writable=cold_w,
                     polls=(1, 2, 3, 8), want_inits=1, want_polls=4)
    if ret != 0 or reads != [TEX_ROM]:
        raise ValueError(f"cold osPiReadIo mismatch: ret={ret} reads={reads}")
    verify(word_out, _words(count))
    verify(PI_INIT, _words(1))
    verify(PI_MSG, _words(0, 0x5A5A5A5A))
    verify(PI_QUEUE, QUEUE_FMT.pack(THREAD_TAIL, THREAD_TAIL, 1, 0, 1, PI_MSG))

    # Repeat with interrupts disabled and with a different cartridge base.
    for addr, status, base, polls in (
        (TEX_ROM + 4, 0x2000FF02, CART_BASE, (2, 0x10)),
        (TEX_ROM + 8, 0x2000FF03, ALT_CART_BASE, (1, 0)),
    ):
        ret, reads = run(READ_WORD, addr, word_out, writable=[(word_out, 4)],
                         polls=polls, status=status, cart_base=base, want_polls=len(polls))
        if ret != 0 or reads != [addr]:
            raise ValueError(f"steady osPiReadIo failed at {addr:08X}")
        verify(word_out, tex_rom[addr - TEX_ROM:addr - TEX_ROM + 4])

    ret, reads = run(RAW_READ_WORD, TEX_ROM + 12, word_out, writable=[(word_out, 4)],
                     polls=(3, 2, 1, 4), locked=False, want_cs=0, want_polls=4)
    if ret != 0 or reads != [TEX_ROM + 12]:
        raise ValueError("direct osPiRawReadIo failed")
    verify(word_out, tex_rom[12:16])

    # Check both empty and full queue edges without blocking.
    run(PI_GET_ACCESS, writable=[(PI_QUEUE + 8, 4)], want_cs=1)
    verify(PI_QUEUE + 8, _words(0))
    if run(RECV_MESG, PI_QUEUE, word_out, 0, want_cs=1)[0] != 0xFFFFFFFF:
        raise ValueError("empty non-blocking osRecvMesg did not return -1")
    run(PI_REL_ACCESS, writable=[(PI_QUEUE + 8, 4)], want_cs=1)
    verify(PI_QUEUE + 8, _words(1))
    run(PI_REL_ACCESS, want_cs=1)
    verify(PI_QUEUE + 8, _words(1))

    # A partial last word contributes only the requested high bytes.
    p0_addr = TEX_ROM + meta["offsets"][0]
    p0_bytes = meta["payloads"][0]
    for sz in (0, -4, 1, 2, 3, 5, 7):
        vm.mem_write(tail_buf - RAM, b"\xDD" * 16)
        nwords = (sz + 3) // 4 if sz > 0 else 0
        _, reads = run(READ_ROM, p0_addr, tail_buf, sz,
                       writable=[(tail_buf, sz)] if sz > 0 else ())
        if reads != [p0_addr + 4 * k for k in range(nwords)]:
            raise ValueError(f"func_8001972C({sz}) reads mismatch: {reads}")
        if sz > 0:
            verify(tail_buf, p0_bytes[:sz] + b"\xDD" * (16 - sz))

    # Entries 1 and 3 share an offset but have different cache slots. Entry 2 has size zero.
    vm.mem_write(textures - RAM, bytes(TEXTURE_COUNT * 4))
    buf.store(next_ptr, "I", tex_base + 4)
    for bad_idx, bad_cnt in ((count, count), (count + 3, count), (0, 0)):
        got, reads = run(LOAD_TEXTURE, bad_idx, textures, next_ptr, bad_cnt)
        if got != 0 or reads:
            raise ValueError(f"bad index>=count ({bad_idx}, {bad_cnt})")
    for idx, exp_ptr, exp_next, hit in (
        (0, tex_base + 4, tex_base + 16, False),
        (0, tex_base + 4, tex_base + 16, True),
        (1, tex_base + 16, tex_base + 24, False),
        (3, tex_base + 24, tex_base + 32, False),
        (2, tex_base + 32, tex_base + 32, False),
        (2, tex_base + 32, tex_base + 32, True),
    ):
        payload = meta["payloads"][idx]
        writable = [] if hit else [(textures + idx * 4, 4), (next_ptr, 4), (exp_ptr, len(payload))]
        got, reads = run(LOAD_TEXTURE, idx, textures, next_ptr, count, writable=writable)
        if got != exp_ptr or reads != ([] if hit else _tex_reads(meta, idx)):
            raise ValueError(f"func_80019CF0 idx={idx} hit={hit} failed")
        if payload and not hit:
            verify(exp_ptr, payload)
        verify(next_ptr, _words(exp_next))

    # Even a null level state clears the texture cache and reads the header.
    header_reads = [TEX_ROM + 4 * k for k in range(4)]
    vm.mem_write(textures - RAM, b"\xCC" * (TEXTURE_COUNT * 4))
    buf.store(next_ptr, "I", tex_base + 4)
    buf.store(level + 0x3C, "I", 0)
    got, reads = run(RELOCATE_LEVEL, level, next_ptr, textures, writable=[(textures, TEXTURE_COUNT * 4)],
                     polls=(1, 0, 2, 0), want_polls=6)
    if got != 0 or reads != header_reads:
        raise ValueError("null level->state mismatch")
    verify(textures, bytes(TEXTURE_COUNT * 4))
    verify(next_ptr, _words(tex_base + 4))

    def run_relocate(size_bytes, entries, next_start, *, extra_tail=0):
        blob, bwords, orig = _pack_map(size_bytes, entries)
        if extra_tail:
            blob += _words(*([0x09000005] * extra_tail))
        map_addr = buf.alloc(len(blob))
        vm.mem_write(map_addr - RAM, blob)
        data_addr = map_addr + 4 + 4 * bwords
        vm.mem_write(textures - RAM, b"\xCC" * (TEXTURE_COUNT * 4))
        vm.mem_write(tex_heap - RAM, b"\xEE" * 0x220)
        buf.store(next_ptr, "I", next_start)
        buf.store(level + 0x3C, "I", map_addr)
        want_w, want_r, want_s = list(orig), list(header_reads), [0] * TEXTURE_COUNT
        cursor, tex_out = next_start, bytearray()
        marked = {idx for idx, m, _ in entries if m}
        writable = [(textures, TEXTURE_COUNT * 4), (next_ptr, 4)]
        for i in range(size_bytes >> 2):
            if i not in marked:
                continue
            w = want_w[i]
            tag, idx = w >> 24, w & 0xFFFFFF
            if 1 <= tag <= 8:
                want_w[i] = (ARRAY_BASES[tag - 1] + idx * TAG_STRIDES[tag - 1]) & 0xFFFFFFFF
            elif tag == 9:
                if idx >= count:
                    want_w[i] = 0
                elif want_s[idx]:
                    want_w[i] = want_s[idx]
                else:
                    want_r.extend(_tex_reads(meta, idx))
                    want_s[idx] = cursor
                    tex_out.extend(meta["payloads"][idx])
                    cursor += len(meta["payloads"][idx])
                    want_w[i] = want_s[idx]
            elif w:
                want_w[i] = (w + data_addr) & 0xFFFFFFFF
            else:
                continue
            writable.append((data_addr + 4 * i, 4))
        aligned = (cursor + 15) & ~15
        if tex_out:
            writable.append((next_start, len(tex_out)))
        ret, got_r = run(RELOCATE_LEVEL, level, next_ptr, textures, writable=writable)
        if ret != data_addr or got_r != want_r:
            raise ValueError(f"relocate {size_bytes} B mismatch: ret={ret:08X} reads={len(got_r)}/{len(want_r)}")
        if want_w:
            verify(data_addr, _words(*want_w))
        if extra_tail:
            verify(data_addr + 4 * len(want_w), _words(*([0x09000005] * extra_tail)))
        verify(textures, _words(*want_s))
        verify(next_ptr, _words(aligned))
        if tex_out:
            verify(next_start, bytes(tex_out))
            if aligned > cursor:
                verify(cursor, b"\xEE" * (aligned - cursor))

    run_relocate(0, [], tex_base + 4)
    run_relocate(3, [(0, True, 0x09000000)], tex_base + 16, extra_tail=1)
    run_relocate(124, [(30, True, 0x10), (31, True, 0x09000005)], tex_base + 16, extra_tail=1)
    run_relocate(128, [
        (0, True, 0x01000003), (1, False, 0x09000000), (2, True, 0x02000005), (3, True, 0x03000002),
        (4, True, 0x04000007), (5, True, 0x05000004), (6, True, 0x06000003), (7, True, 0x07000009),
        (8, True, 0x08000006), (9, True, 0x00000054), (10, True, 0x00000000), (11, True, 0x0A000014),
        (12, True, 0xFF000020), (13, True, 0x09000000), (14, True, 0x09000000), (15, True, 0x09000001),
        (16, True, 0x09000003), (17, True, 0x09000006), (18, True, 0x09000009), (19, False, 0x01000001),
        (30, False, 0x00000020), (31, True, 0x09000004),
    ], tex_base + 4)
    # One extra byte needs another mask, but no additional complete word.
    for size in (129, 131):
        run_relocate(size, [(31, True, 0x08), (32, True, 0x09000005)], tex_base + 16, extra_tail=1)
    run_relocate(132, [(0, False, 0x08000001), (31, True, 0x08000000), (32, True, 0x09000005)], tex_base)
    run_relocate(4100, [
        (0, True, 0x01000002), (31, True, 0x02000003), (32, True, 0x03000004), (63, False, 0x09000000),
        (64, True, 0x04000005), (255, True, 0x05000006), (256, True, 0x06000007), (511, True, 0x07000008),
        (512, True, 0x08000009), (767, True, 0x09000001), (768, True, 0x09000003), (900, True, 0x09000001),
        (901, True, 0x09000006), (902, True, 0x00000000), (1023, True, 0x000003FC), (1024, True, 0x09000000),
    ], tex_base)

    buf.check_guards(verify)
    missing = (EXECUTED | CP0) - executed
    if missing:
        raise ValueError(f"unvisited level reader routines {sorted(map(hex, missing))}")
    print(f"MIPS level reads passed with {len(EXECUTED)} executed C routines, two PAL interrupt helpers and tags 1..9")
