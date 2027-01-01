"""Run the real Plat and AstF callbacks from the installed actor lists.

The installer, both update passes, the message routines, the callbacks and
the scheduler between two actors are verified C. Only the hardware counter
is supplied. All records are synthetic.

The passes set a0 alone. a1 and a2 keep whatever the previous code left, so
a callback installed as an ActorRoutine must not read them. The message
routines set a0 to the actor and both a1 and a2 to the message.
"""
import struct

import unicorn as uc
from unicorn import mips_const as reg

from clockcalls import READ_COUNT
from linked import CallBuffers, guarded_calls
from listcalls import DIRECTORY_ORDER, END, FIND_LIST, INSTALL_LISTS, SPECS, TABLE
from resources import o32

UPDATE, LATE = 0x80026150, 0x800262FC
SEND, SEND_LIST = 0x80026744, 0x800267BC
SCHEDULE = 0x800192D0       # once after each actor, also after one that is off
SPEC = {kind: rest for kind, *rest in SPECS}
PLAT, PLAT_UPDATE, PLAT_LATE, _, PLAT_MESSAGE = SPEC[b"Plat"]
FIELD, FIELD_UPDATE, FIELD_LATE, _, FIELD_MESSAGE = SPEC[b"AstF"]
CALLBACKS = {PLAT_UPDATE, PLAT_LATE, PLAT_MESSAGE, FIELD_UPDATE, FIELD_LATE, FIELD_MESSAGE}
ROUTINES = CALLBACKS | {
    UPDATE, LATE, SEND, SEND_LIST, FIND_LIST, INSTALL_LISTS, SCHEDULE,
    0x8000F2F4,                                                     # vec3AddScaled
    0x80013320, 0x80013424, 0x800BAD48, 0x800C0438, 0x800C0474, 0x800C0538,
}
CLOCK = ((0x800D3EB0, 24), (0x800E7FA8, 8))     # written by the scheduler
STEP, RATE = 0x80190068, 0x800E90F0             # seconds per frame, counts per second
PAUSED, STOPPED, OVERLAY, COUNTDOWN = 0x800DDE2C, 0x800DDE34, 0x800DDE40, 0x800DDE48
OFF, ACTOR_STOPS = 0x1000, 0x40
STALE = (0xA1A1A1A1, 0xA2A2A2A2)                # a1 and a2 when a pass is called
SCRATCH = (*range(reg.UC_MIPS_REG_V0, reg.UC_MIPS_REG_S0), reg.UC_MIPS_REG_T8, reg.UC_MIPS_REG_T9)


def platform(i, flags, step, position, velocity, row=()):
    data = bytearray([0xB0 + i]) * 0x90         # the stride, 8 bytes more than the record
    struct.pack_into(">4s2H", data, 0, b"Plat", i, flags)
    struct.pack_into(f">{len(row)}f", data, 0x50, *row)
    struct.pack_into(">3f", data, 0x68, *position)
    struct.pack_into(">3fH", data, 0x78, *velocity, step)
    return data


def field(i, flags, view, angle, sector):
    data = bytearray([0xF0 + i]) * 0x40
    struct.pack_into(">4s2H", data, 0, b"AstF", i, flags)
    struct.pack_into(">f", data, 0x0C, angle)
    struct.pack_into(">Ii", data, 0x30, view, sector)
    return data


def exercise(results, sections):
    vm, call, verify, executed = guarded_calls(
        results, sections, ROUTINES, "platform calls", 60000, ((0x800ED670, 20),), wide=True,
        void_calls={READ_COUNT: lambda *_: vm.reg_write(reg.UC_MIPS_REG_V0, 1000)})
    mem = CallBuffers(vm)
    trace, stored, back = [], [], []

    def arrive(cpu, pc, size, data):
        pc &= 0xFFFFFFFF
        if pc == SCHEDULE:
            trace.append(pc)
            return
        trace.append((pc, *(cpu.reg_read(reg.UC_MIPS_REG_A0 + i) & 0xFFFFFFFF for i in range(3))))
        back[:] = [cpu.reg_read(reg.UC_MIPS_REG_RA) & 0xFFFFFFFF]

    def leave(cpu, pc, size, data):
        """A callback may change these registers. Its caller has to set them for each call."""
        if back == [pc & 0xFFFFFFFF]:
            back.clear()
            stored.append(mem.load(cpu.reg_read(reg.UC_MIPS_REG_SP) & 0xFFFFFFFF, "3I"))
            for r in SCRATCH:
                cpu.reg_write(r, o32(0xDEADBEEF))

    for pc in CALLBACKS | {SCHEDULE}:
        vm.hook_add(uc.UC_HOOK_CODE, arrive, begin=o32(pc), end=o32(pc))
    vm.hook_add(uc.UC_HOOK_BLOCK, leave)
    mem.store(STEP, "d", 0.5)
    mem.store(RATE, "Q", 1000000)

    # AstF precedes Plat in the level directories. The reverse shows that the
    # table alone gives the order. BmbC lies between them with two records
    # and no callbacks. The other 38 lists are empty.
    for order in (DIRECTORY_ORDER, DIRECTORY_ORDER[::-1]):
        for flag in (PAUSED, STOPPED, OVERLAY, COUNTDOWN):
            mem.store(flag, "I", 0)
        view = mem.alloc(0x38)
        mem.store(view + 0x30, "2f", -1, 2)
        old = [platform(0, 0xFFFF & ~OFF, 0, (1, -9, 2), (0, -4, 0)),
               platform(1, OFF, 0, (1, -9, 2), (0, -4, 0)),
               platform(2, 0, 2, (29, 5, 47), (4, 2, 0))]
        turned = [field(0, 0, view, 355, 9), field(1, OFF, view, 355, 9)]
        plats, fields, bombs = mem.alloc(3 * 0x90), mem.alloc(2 * 0x40), mem.alloc(16)
        mem.store(plats, "432s", b"".join(old))
        mem.store(fields, "128s", b"".join(turned))
        mem.store(bombs, "4sI4sI", b"BmbC", 0, b"BmbC", 1)
        records = {b"Plat": (3, 0x90, plats), b"AstF": (2, 0x40, fields), b"BmbC": (2, 8, bombs)}
        table = mem.alloc(4 * (len(order) + 1))
        for i, kind in enumerate(order):
            header = mem.alloc(0x28)
            mem.store(header, "4s4I", kind, 0, *records.get(kind, (0, 0, 0)))
            mem.store(table + 4 * i, "I", header)
        mem.store(TABLE, "I", table)
        call(INSTALL_LISTS, writable=((TABLE, END - TABLE), (table, 4 * len(order))))
        p0, p1, p2 = (plats + 0x90 * i for i in range(3))
        f0, f1 = fields, fields + 0x40

        def visits(plat, turn):
            """The records p1 and f1 are off."""
            found = {b"Plat": [(plat, p0), SCHEDULE, SCHEDULE, (plat, p2), SCHEDULE],
                     b"AstF": [(turn, f0), SCHEDULE, SCHEDULE]}
            return [x for kind in order for x in found.get(kind, ())]

        def frame(pc, expected):
            trace.clear()
            call(pc, 0xA0A0A0A0, *STALE, writable=(*CLOCK, (plats, 3 * 0x90), (fields, 2 * 0x40)))
            if [x if x == SCHEDULE else x[:2] for x in trace] != expected:
                raise ValueError(f"wrong actors or order in the pass {pc:08X}")
            # The first callback still sees the caller's a1 and a2, the
            # next one the zero of the scheduler's last call in a1.
            calls = [x[2:] for x in trace if x != SCHEDULE]
            if calls and (calls[0] != STALE or any(x[0] != 0 for x in calls[1:])):
                raise ValueError(f"unexpected a1 or a2 in the pass {pc:08X}")
            verify(plats, b"".join(old))
            verify(fields, b"".join(turned))

        turned[0] = field(0, 0, view, 355, 3)
        frame(UPDATE, visits(PLAT_UPDATE, FIELD_UPDATE))
        old[0] = platform(0, 0xFFFF & ~OFF, 1, (1, -11, 2), (0, -2, 2), (1, -11, 2))
        old[2] = platform(2, 0, 3, (31, 6, 47), (-31 / 5, -6 / 5, 0), (31, 6, 47))
        turned[0] = field(0, 0, view, 5, 3)
        frame(LATE, visits(PLAT_LATE, FIELD_LATE))

        # Messages reach the records that are off as well.
        to_plats = [(PLAT_MESSAGE, p) for p in (p0, p1, p2)]
        to_fields = [(FIELD_MESSAGE, f) for f in (f0, f1)]
        both = to_fields + to_plats if order is DIRECTORY_ORDER else to_plats + to_fields
        for pc, target, expected in (
                (SEND_LIST, b"Plat", to_plats), (SEND_LIST, b"AstF", to_fields), (SEND_LIST, b"All!", both),
                (SEND_LIST, b"BmbC", []), (SEND_LIST, b"Miss", []),
                (SEND, p1, to_plats[1:2]), (SEND, f1, to_fields[1:]), (SEND, bombs, []), (SEND, 0, [])):
            message = mem.alloc(16, 0x4D)
            trace.clear()
            stored.clear()
            call(pc, int.from_bytes(target, "big") if isinstance(target, bytes) else target, message, STALE[1])
            if trace != [(handler, actor, message, message) for handler, actor in expected]:
                raise ValueError(f"wrong message, actor or order from {pc:08X} for {target!r}")
            # The empty handlers store a0 to a2 in the caller's frame.
            if stored != [x[1:] for x in trace]:
                raise ValueError(f"a handler called from {pc:08X} did not store its arguments")

        # A stopped list is passed over, but the next one still runs.
        mem.store(PLAT + 4, "I", ACTOR_STOPS)
        mem.store(STOPPED, "I", 1)
        frame(UPDATE, [(FIELD_UPDATE, f0), SCHEDULE, SCHEDULE])
        turned[0] = field(0, 0, view, 15, 3)
        frame(LATE, [(FIELD_LATE, f0), SCHEDULE, SCHEDULE])
        mem.store(PAUSED, "I", 1)
        frame(UPDATE, [])
        frame(LATE, [])
        mem.store(PAUSED, "I", 0)
        mem.store(OVERLAY, "H", 1)
        frame(LATE, [])

    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"missed {sorted(map(hex, ROUTINES - executed))}")
    print("MIPS platform and asteroid callbacks passed (2 list orders, 2 passes, 9 messages each)")
