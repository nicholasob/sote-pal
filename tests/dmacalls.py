"""Run the heap, DMA cache and list operations with synthetic buffers and no hardware I/O."""
from linked import CallBuffers, guarded_calls

LOOKUP, CALLBACK, RETIRE = 0x80006364, 0x800064E0, 0x800064F8
HEAP_INIT, ALLOC, HEAP = 0x800BE970, 0x80005E04, 0x80112298
CLEAR_VOLUMES, REQUESTS = 0x800065E8, 0x801125A8
ROUTINES = {HEAP_INIT, ALLOC, CLEAR_VOLUMES, 0x800BE820, 0x80005DF4,
            LOOKUP, CALLBACK, RETIRE, 0x800BE880, 0x800BE8B0, 0x800BEBC0}
USED, FREE, POOL, FRAME = 0x800F0138, 0x800F013C, 0x800F0140, 0x800F0500


def exercise(results, sections):
    if sections.get(("src/sound_driver.c", ".bss")) != (0x800F00D0, 0x801126A8 - 0x800F00D0):
        raise ValueError("DMA cache needs the driver storage map")
    vm, invoke, verify, executed = guarded_calls(results, sections, ROUTINES, "DMA pool", 20000, ())
    mem = CallBuffers(vm)
    store, load = mem.store, mem.load

    # The driver aligns its pool to 64 bytes. The allocator itself rounds
    # to 16, preserving the requested length even for an unaligned base.
    mem.store(HEAP - 4, "I", 0xA5A5A5A5)
    untouched = b"\x5A" * 512
    store(HEAP + 16, "512s", untouched)
    for start, length in (((0x800F0B28 + 63) & ~63, 0x21728), (mem.alloc(80) + 1, 64)):
        base = (start + 15) & ~15
        store(HEAP, "4I", *([0xFFFFFFFF] * 4))
        invoke(HEAP_INIT, HEAP, start, length, writable=((HEAP, 16),))
        current = base
        for count, size in ((3, 7), (1, (length & ~15) - 32), (1, 1)):
            advance = (count * size + 15) & ~15
            fits = current + advance <= base + length
            result = invoke(ALLOC, 0, HEAP, count, size, writable=((HEAP + 4, 4),) if fits else ())
            if result != (current if fits else 0):
                raise ValueError(f"wrong heap result {result:08X} at {current:08X}")
            if fits:
                current += advance
            if load(HEAP - 4, "6I") != (0xA5A5A5A5, base, current, length, 0, 0x5A5A5A5A):
                raise ValueError("heap state or alignment guards changed")

    # The two unrolled iterations clear exactly eight volume words.
    # Give the next word after each array a distinct value to catch overruns.
    store(REQUESTS - 256, "256s", b"\xC3" * 256)
    store(REQUESTS, "256sI", b"\xA5" * 256, 0xDEADBEEF)
    invoke(CLEAR_VOLUMES, writable=tuple((REQUESTS + i*32 + 24, 4) for i in range(8)))
    verify(REQUESTS, (b"\xA5" * 24 + bytes(4) + b"\xA5" * 4) * 8)
    verify(REQUESTS - 256, b"\xC3" * 256)
    verify(REQUESTS + 256, b"\xDE\xAD\xBE\xEF")
    verify(HEAP + 16, untouched)

    def links(nodes):
        for i, node in enumerate(nodes):
            yield node, nodes[i+1] if i+1 < len(nodes) else 0, nodes[i-1] if i else 0

    def chain(head, nodes):
        store(head, "I", nodes[0] if nodes else 0)
        for node, after, before in links(nodes):
            store(node, "II", after, before)

    def check(head, nodes):
        if load(head, "I") != (nodes[0] if nodes else 0,):
            raise ValueError(f"wrong DMA list head at {head:08X}")
        for node, after, before in links(nodes):
            if load(node, "II") != (after, before):
                raise ValueError(f"wrong DMA links at {node:08X}")

    # The last slot ends immediately before the frame number.
    a, b, c, d, x, y = [POOL + i * 20 for i in (0, 1, 47, 2, 3, 4)]
    state = mem.alloc(4)
    callback = invoke(CALLBACK, state, writable=((state, 4),))
    if callback != LOOKUP or load(state, "I") != (USED,):
        raise ValueError("wrong DMA callback or state pointer")

    def hit(frame, address, length, node, expected):
        store(FRAME, "I", frame)
        got = invoke(callback, address, length, USED, writable=((node + 12, 4),))
        if got != expected or load(node + 12, "I") != (frame,):
            raise ValueError(f"wrong DMA hit for {length} bytes at {address:08X}")

    # Consecutive requests overlap. A complete hit in the first pool entry
    # takes precedence. The third entry exercises uncached address translation.
    chain(USED, [a, b, c])
    chain(FREE, [x])
    store(a + 8, "III", 0x100000, 1, 0x800F0C00)
    store(b + 8, "III", 0x100200, 2, 0x800F1000)
    store(c + 8, "III", 0x101000, 3, 0xA0200000)
    hit(10, 0x100000, 0, a, 0xF0C00)
    hit(11, 0x100000, 1, a, 0xF0C00)
    hit(12, 0x100300, 0x100, a, 0xF0F00)
    hit(13, 0x100000, 1024, a, 0xF0C00)
    hit(14, 0x100123, 0x200, a, 0xF0D23)
    hit(15, 0x1003FF, 1, a, 0xF0FFF)
    hit(16, 0x100400, 0, a, 0xF1000)
    hit(17, 0x100300, 0x200, b, 0xF1100)
    hit(18, 0x1013FF, 1, c, 0x2003FF)

    def setup(times, free):
        nodes = [a, b, c, d][:len(times)]
        chain(USED, nodes)
        chain(FREE, free)
        for i, (node, last) in enumerate(zip(nodes, times)):
            store(node + 8, "III", 0x100000 + 1024*i, last, 0x800F0C00 + 1024*i)

    def retire(frame, used, free, *, unchanged=False, count=0):
        store(FRAME, "I", frame)
        writable = () if unchanged else [(USED, 8)] + [(n, 8) for n in used + free]
        invoke(RETIRE, count, writable=writable)
        check(USED, used)
        check(FREE, free)

    setup([], [x])
    retire(10, [], [x], unchanged=True)
    retire(10, [], [x], unchanged=True, count=-1)
    setup([9, 10], [x])
    retire(10, [a, b], [x], unchanged=True)
    setup([0xFFFFFFFF, 0], [])
    retire(0, [a, b], [], unchanged=True)
    retire(1, [b], [a])

    # The free list retains its head. New entries go just after it.
    setup([8, 9], [])
    retire(10, [b], [a])
    setup([9, 8, 10], [x, y])
    retire(10, [a, c], [x, b, y])
    setup([9, 8], [x])
    retire(10, [a], [x, b])
    setup([7, 8, 9, 8], [])
    retire(10, [c], [a, d, b])

    # Refresh the middle slot, then advance through the retention boundary.
    setup([8, 8, 9], [])
    hit(10, 0x100500, 0x80, b, 0xF1100)
    retire(10, [b, c], [a])
    retire(11, [b], [a, c])
    retire(12, [], [a, b, c])
    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"untested DMA routines {ROUTINES - executed}")
    print("MIPS heap alignment, eight request volumes, allocation limits, DMA cache hits, expiry and free lists passed")
