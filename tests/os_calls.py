"""Compare the PAL memory and thread primitives with compiled C on synthetic RAM."""

import struct
from collections import defaultdict
from itertools import product, zip_longest
from pathlib import Path
from tempfile import TemporaryDirectory

import unicorn as uc
from unicorn import mips_const as reg

from processor import DISABLE, RESTORE, STATUS, Hardware
from resources import GUARD, RAM, SOURCE, STACK, machine
from quotes import named
from rom import BOOT, BUILD, ROOT

ZERO, MOVE = 0x800C9A80, 0x800C9B30
REMOVE, INSERT, POP = 0x800C4C20, 0x800C5330, 0x800C5378
REGISTER, POST, RECEIVE = 0x800C0950, 0x800C51B8, 0x800BE6E0
ROUTINES = ZERO, MOVE, REMOVE, INSERT, POP, POST


# Major opcodes from 32 on.
ACCESS = dict(enumerate("lb lh lwl lw lbu lhu lwr lwu sb sh swl sw".split(), 32))
ACCESS |= {53: "ldc1", 55: "ld", 61: "sdc1", 63: "sd"}


def watch(vm, pc, code, orders):
    """Add each load and store outside the stack to the last list, as (instruction, offset).

    They are decoded from the instructions. A memory hook would report one swl as several
    bytes. In Unicorn 2.1.4 it also breaks most runs with an access in the delay slot of a
    branch, and every loop of PAL has one there.
    """
    words = struct.unpack(f">{len(code) // 4}I", code)

    def note(cpu, address, size, data):
        def value(field):
            return cpu.reg_read(reg.UC_MIPS_REG_ZERO + (field & 31))

        i = (address - pc) // 4
        word = words[i]
        opcode = word >> 26
        if opcode < 32:
            return
        # Unicorn may report a nullified delay slot. Both integer branch
        # forms occur in the PAL copy. Test the branch before recording it.
        before = words[i - 1] if i else 0
        if before >> 26 in (20, 21):
            equal = value(before >> 21) == value(before >> 16)
            if equal != (before >> 26 == 20):
                return
        displacement = ((word & 0xFFFF) ^ 0x8000) - 0x8000
        at = (value(word >> 21) + displacement) & 0xFFFFFFFF
        if STACK - 0x100 <= at < STACK + 16:
            return
        if opcode not in ACCESS:
            raise ValueError(f"unhandled memory instruction {word:08X} at {address:08X}")
        orders[-1].append((ACCESS[opcode], at - SOURCE))

    vm.hook_add(uc.UC_HOOK_CODE, note, begin=pc, end=pc + len(code) - 1)


def run_cases(pc, code, cases, orders=None):
    # Some C routines are longer than their PAL spans. Run each in isolation
    # at its true address so that they cannot overlap or fall into a neighbour.
    # These short calls have a strict instruction bound. Avoid starting a
    # wall-clock watchdog thread for each tiny memory operation.
    vm, call, _ = machine({pc: code}, name="OS", limit=5000, timeout_us=0)
    if orders is not None:
        watch(vm, pc, code, orders)
    count = 0
    for args, before, expected, result in cases:
        if orders is not None:
            orders.append([])
        vm.mem_write(SOURCE - RAM, bytes(before))
        returned = call(pc, *args)
        if result is not None and returned != result:
            raise ValueError(f"{pc:08X}{args} returned {returned:08X}, expected {result:08X}")
        after = vm.mem_read(SOURCE - RAM, len(before))
        if after != expected:
            changed = next(i for i, pair in enumerate(zip(after, expected)) if pair[0] != pair[1])
            raise ValueError(f"{pc:08X}{args} differs at {SOURCE + changed:08X}")
        count += 1
    return count


def buffers(pc):
    # Guard bytes on both sides, including near the 12 and 16 byte thresholds.
    before = bytes((i * 73 + 17) & 255 for i in range(384))
    sizes = [0, 1, 2, 3, 4, 7, 11, 12, 13, 15, 16, 17, 19, 31, 32, 33, 63, 64, 67, 70]
    if pc == ZERO:
        for start, n in product(range(16, 20), [-3, -1, *sizes, 127, 128, 131]):
            expected = bytearray(before)
            if n > 0:
                expected[start:start + n] = bytes(n)
            yield (SOURCE + start, n), before, expected, None
    else:
        for src, n in product(range(128, 132), sizes):
            distances = {0, 1, 2, 3, 4, 7, 16, 32, n - 1, n, n + 1, 90, 91}
            for offset in sorted(distances | {-d for d in distances}):
                dst = src + offset
                expected = bytearray(before)
                expected[dst:dst + n] = before[src:src + n]
                yield (SOURCE + src, SOURCE + dst, n), before, expected, SOURCE + dst


def same_order(label, wanted, found):
    for i, (expected, actual) in enumerate(zip_longest(wanted, found)):
        if actual != expected:
            raise ValueError(f"{label} access {i} expected {expected}, found {actual}")


def same_accesses(pc, original, compiled):
    """Check all accesses outside the stack and identify PAL's partial-word clears."""
    cases = examples(pc)
    pal, ours = [], []
    # Repeat with tracing enabled so an effect from the hook is also visible.
    run_cases(pc, original, cases, pal)
    run_cases(pc, compiled, cases, ours)
    if not any(pal):
        raise ValueError("no loads and stores were noted")
    partial = 0
    for (args, *_), wanted, found in zip(cases, pal, ours, strict=True):
        if pc == ZERO and args[1] >= 12 and args[0] % 4:
            # Big-endian swl clears through the end of the word. Only
            # this prefix may differ. Check the precise C breakdown too.
            start = args[0] - SOURCE
            prefix = {1: [("sb", start), ("sh", start + 1)],
                      2: [("sh", start)], 3: [("sb", start)]}[start % 4]
            if wanted[:1] != [("swl", start)]:
                raise ValueError(f"{pc:08X} missing unaligned PAL clear at {start}")
            if found[:1] != wanted[:1]:
                partial += 1
                wanted = prefix + wanted[1:]
        same_order(f"{pc:08X}{args}", wanted, found)
    return len(cases), partial


def queues():
    # Keep whole records, including the fields which should remain unchanged.
    # Nodes have distinct addresses even when priorities tie. The final -1
    # node is a sentinel and never participates in insertion or removal.
    priorities = (2, 9, 2, 0, 9, 4, 1, -1)
    records = [SOURCE + 0x200 * (i + 1) for i in range(len(priorities))]
    head = SOURCE + 16
    state = bytearray(b"\xA5" * (0x200 * (1 + len(records))))

    def store(addr, value):
        struct.pack_into(">I", state, addr - SOURCE, value & 0xFFFFFFFF)

    for address, priority in zip(records, priorities):
        store(address, 0)
        store(address + 4, priority)
        store(address + 8, 0)
    store(head, records[-1])
    order = []
    steps = [(REMOVE, 0)] + [(INSERT, i) for i in range(7)]
    steps += [(REMOVE, 1), (REMOVE, 5), (REMOVE, 3), (REMOVE, 3), (INSERT, 5)]
    steps += [(POP, None)] * 5 + [(REMOVE, 2)]
    for op, i in steps:
        before = bytes(state)
        result = None
        if op == POP:
            args = (head,)
            result = records[order.pop(0)]
        else:
            args = (head, records[i])
            if op == INSERT:
                order.append(i)
                order.sort(key=lambda k: priorities[k], reverse=True)
                store(records[i] + 8, head)
            elif i in order:
                order.remove(i)
        link = head
        for k in order:
            store(link, records[k])
            link = records[k]
        store(link, records[-1])
        yield op, (args, before, bytes(state), result)


def examples(pc):
    return list(buffers(pc) if pc in (ZERO, MOVE) else (case for op, case in queues() if op == pc))


def post_events(body, original):
    # Both versions use PAL's queue helpers. The C insertion routine would
    # overlap the next entry point here, so compare those helpers separately.
    code = {POST: body, INSERT: original[INSERT], POP: original[POP]}
    vm, call, verify = machine(code, name="event", limit=5000, timeout_us=0)
    orders = []
    watch(vm, POST, body, orders)
    events, ready = 0x80195730, 0x800E9AD8
    queue, messages = SOURCE + 16, SOURCE + 64
    sentinel, receiver, other = (SOURCE + i * 0x200 for i in range(1, 4))
    # The interrupt handler passes an offset in bytes. Use both ends of
    # the table, a queue with a wrapped write index, and a full queue.
    for event, enrolled, valid, priority in product((0, 7, 15), (False, True), (0, 2, 4), (None, 3, 5, 9)):
        table = bytearray(16 * 8)
        value = 0xA00000 | event
        struct.pack_into(">II", table, event * 8, queue if enrolled else 0, value)
        data = bytearray(b"\xA5" * 0x800)
        head = sentinel if priority is None else receiver
        struct.pack_into(">6I", data, queue - SOURCE, head, sentinel, valid, 3, 4, messages)
        struct.pack_into(">IiI", data, sentinel - SOURCE, 0, -1, 0)
        struct.pack_into(">III", data, receiver - SOURCE, sentinel, priority or 0, queue)
        struct.pack_into(">III", data, other - SOURCE, sentinel, 5, ready)
        vm.mem_write(SOURCE - RAM, bytes(data))
        vm.mem_write(events - RAM, bytes(table))
        vm.mem_write(ready - RAM, struct.pack(">I", other))
        orders.append([])
        call(POST, event * 8)
        run_head = other
        if enrolled and valid < 4:
            struct.pack_into(">I", data, messages - SOURCE + 4 * ((3 + valid) % 4), value)
            struct.pack_into(">I", data, queue - SOURCE + 8, valid + 1)
            if priority is not None:
                struct.pack_into(">I", data, queue - SOURCE, sentinel)
                struct.pack_into(">I", data, receiver - SOURCE + 8, ready)
                if priority > 5:
                    run_head = receiver
                    struct.pack_into(">I", data, receiver - SOURCE, other)
                else:
                    struct.pack_into(">I", data, other - SOURCE, receiver)
        verify(SOURCE, data)
        verify(ready, struct.pack(">I", run_head))
        verify(events, table)
    return orders


def same_posts(body, original):
    """Deliver the same events with PAL's routine and this one, and compare what the two access."""
    pal = post_events(original[POST], original)
    ours = post_events(body, original)
    for i, (wanted, found) in enumerate(zip(pal, ours, strict=True)):
        same_order(f"event delivery {i}", wanted, found)
    return len(pal)


def event_calls(code, sections):
    """Register each slot, deliver through PAL and take the message from a wrapped queue."""
    events, size = sections["src/os/events.c", ".bss"]
    if size != 16 * 8:
        raise ValueError("the interrupt table needs sixteen queue and message pairs")
    vm, call, verify = machine(code, name="event registration", limit=5000, timeout_us=0)
    hw = Hardware()
    hw.intercept(vm, {pc: code[pc] for pc in (DISABLE, RESTORE)})
    writes = []

    def store(cpu, access, address, width, value, data):
        writes.append((address, width, hw.control[STATUS] & 1))

    vm.hook_add(uc.UC_HOOK_MEM_WRITE, store, begin=events - RAM, end=events - RAM + size - 1)
    queue, sentinel, messages, result = SOURCE, SOURCE + 32, SOURCE + 64, SOURCE + 96
    initial = struct.pack(">6I", sentinel, sentinel, 0, 3, 4, messages)
    table = bytearray(b"\xA5" * size)
    vm.mem_write(events - RAM - len(GUARD), GUARD + table + GUARD)
    for event in range(16):
        status, value = 0x2000FF02 | (event & 1), 0xCA000000 | event
        hw.control[STATUS] = status
        hw.trace.clear()
        writes.clear()
        vm.mem_write(queue - RAM, initial)
        vm.mem_write(messages - RAM, GUARD)
        call(REGISTER, event, queue, value)
        offset = event * 8
        pos = events - RAM + offset
        masks = [row[2] for row in hw.trace if row[:2] == ("cpuWrite", STATUS)]
        if masks != [status & ~1, status] or writes != [(pos, 4, 0), (pos + 4, 4, 0)]:
            raise ValueError(f"event {event} critical section differs")
        struct.pack_into(">II", table, offset, queue, value)
        verify(events - len(GUARD), GUARD + table + GUARD)
        call(POST, offset)
        verify(messages, GUARD[:12] + struct.pack(">I", value))
        first = call(RECEIVE, queue, result, 0)
        empty = call(RECEIVE, queue, result, 0)
        if (first, empty) != (0, 0xFFFFFFFF):
            raise ValueError(f"event {event} receive result differs")
        verify(result, struct.pack(">I", value))
        verify(queue, struct.pack(">6I", sentinel, sentinel, 0, 0, 4, messages))
        verify(events - len(GUARD), GUARD + table + GUARD)
        if hw.control[STATUS] != status:
            raise ValueError(f"event {event} receive mask differs")


def registration_controls(good, items, check, sections, memory):
    def item(pc):
        return items[f"func_{pc:08X}"]

    code = {r.item.address: r.actual for r in good if r.item.address in (REGISTER, RECEIVE)}
    for pc in (POST, DISABLE, RESTORE):
        code[pc] = memory[pc - BOOT:pc - BOOT + item(pc).size]
    event_calls(code, sections)
    print("MIPS events passed registration, delivery and receive on all 16 slots")
    mistakes = (("D_80195730[event]", "D_80195730[event & 7]"),
                ("func_800C4C00(mask);", "func_800C4C00(0);"))
    routine = item(REGISTER)
    src = (ROOT / routine.file).read_text()
    with TemporaryDirectory(dir=BUILD) as folder:
        draft = Path(folder, Path(routine.file).name)
        for old, new in mistakes:
            old, new = named(old), named(new)
            if src.count(old) != 1:
                raise ValueError("stale registration control")
            draft.write_text(src.replace(old, new), newline="\n")
            r, = check([routine], draft)
            if r.error or not r.actual:
                raise ValueError(f"event control did not compile: {r.error}")
            try:
                event_calls({**code, REGISTER: r.actual}, sections)
            except ValueError as exc:
                if "critical section differs" in str(exc):
                    continue
                raise
            raise ValueError(f"missed planted event error in {new}")
    return len(mistakes)


def exercise(results, memory):
    compiled = {}
    original = {}
    for r in results:
        if not r.actual or r.error:
            raise ValueError(f"cannot run {r.item.id}: {r.error or 'missing code'}")
        pc = r.item.address
        compiled[pc] = r.actual
        original[pc] = memory[pc - BOOT:pc - BOOT + r.item.size]
    for label, code in (("PAL", original), ("compiled", compiled)):
        counts = []
        for pc in ROUTINES:
            if pc == POST:
                continue
            try:
                counts.append(run_cases(pc, code[pc], examples(pc)))
            except ValueError as exc:
                raise ValueError(f"{label} OS example failed: {exc}") from exc
    events = same_posts(compiled[POST], original)
    print(f"PAL and compiled code agree with the RAM model on {counts[0]} clears, "
          f"{counts[1]} copies, {sum(counts[2:])} queue operations and {events} event deliveries")
    clears, partial = same_accesses(ZERO, original[ZERO], compiled[ZERO])
    copies, _ = same_accesses(MOVE, original[MOVE], compiled[MOVE])
    print(f"Buffer instructions, order and addresses match in {copies} copies and "
          f"{clears - partial} clears. Verified the distinct swl prefixes in {partial} clears.")
    links = sum(same_accesses(pc, original[pc], compiled[pc])[0] for pc in (REMOVE, INSERT, POP))
    print(f"Heads, links and priorities are read and written in PAL's order in {links} queue operations.")
    print(f"Event posting matches PAL's access order in {events} cases.")
    return original


def controls(items, check, memory):
    """Make sure the functional examples also catch errors in open drafts."""
    groups = defaultdict(list)
    for pc in ROUTINES:
        item = items[f"func_{pc:08X}"]
        groups[item.file].append(item)
    results = [r for file, group in groups.items() for r in check(group, ROOT / file)]
    original = exercise(results, memory)
    mistakes = (
        (ZERO, "if (size > 0)", "if (size > 1)", "differs at"),
        (MOVE, "(int)to < (int)from + size", "(int)to < (int)from + size - 1", "differs at"),
        (INSERT, "current->priority >= priority", "current->priority > priority", "differs at"),
        # Every byte stays right with these: 12 bytes cleared one by one, a copy down although
        # source and target only touch, and a store before the last load of a block.
        (ZERO, "size >= 3 * WORD_SIZE", "size > 3 * WORD_SIZE", " access "),
        (MOVE, "(int)to < (int)from + size", "(int)to <= (int)from + size", " access "),
        (MOVE, "w7 = in[7];\n                out[0] = w0;", "out[0] = w0; w7 = in[7];", " access "),
        # Every queue stays right with these: the last link read only after the thread's queue is
        # stored, the new priority read again for each entry, and a second read of the head.
        (INSERT, "    thread->next = *link;\n    *link = thread;\n    thread->queue = queue;\n",
         "    thread->queue = queue;\n    thread->next = *link;\n    *link = thread;\n", " access "),
        (INSERT, "current->priority >= priority", "current->priority >= thread->priority", " access "),
        (POP, "*queue = first->next;", "*queue = (*queue)->next;", " access "),
        # The same for a delivery: the count read again after the message is stored, and the
        # waiting list read before the new count is stored.
        (POST, "mq->validCount = validCount + 1;", "mq->validCount++;", " access "),
        (POST, "(*waiting)->next", "mq->mtqueue->next", " access "),
    )
    with TemporaryDirectory(dir=BUILD) as folder:
        for pc, before, after, symptom in mistakes:
            item = items[f"func_{pc:08X}"]
            src = (ROOT / item.file).read_text()
            if src.count(before) != 1:
                raise ValueError(f"update the OS control for {item.id}")
            draft = Path(folder, Path(item.file).name)
            draft.write_text(src.replace(before, after), newline="\n")
            r, = check([item], draft)
            if not r.actual or r.error:
                raise ValueError(f"OS control did not compile for {item.id}: {r.error}")
            try:
                if pc == POST:
                    same_posts(r.actual, original)
                else:
                    run_cases(pc, r.actual, examples(pc))
                    same_accesses(pc, original[pc], r.actual)
            except ValueError as exc:
                if symptom in str(exc):
                    continue
                raise
            raise ValueError(f"OS example missed a planted mistake in {item.id}")
    return len(mistakes)
