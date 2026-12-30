"""Move actor headers to their fixed addresses and verify all installed callbacks."""
import struct

from linked import CallBuffers, guarded_calls
from resources import RAM

FIND_LIST = 0x80011D70
INSTALL_LISTS = 0x80011DB4
ROUTINES = {FIND_LIST, INSTALL_LISTS}
TABLE = 0x80113E00
FIRST = 0x80113DF0
END = 0x801145D0
SKIPPED = (b"BmbC", b"CrgC", b"OutR")

# All 32 level directories use this order. A directory index does not
# determine which fixed address receives the list.
DIRECTORY_ORDER = (
    b"Dspt", b"Dfob", b"Info", b"Anim", b"Astr", b"AstF", b"Blok", b"Bmap",
    b"BmbC", b"Boxx", b"CrgC", b"Chor", b"Door", b"r2d2", b"Humn", b"Misl",
    b"OutR", b"Patr", b"Plat", b"Spdr", b"Stft", b"TTar", b"Bike", b"TxAn",
    b"TieF", b"Trai", b"HumT", b"TTrp", b"Trop", b"ATAT", b"ATST", b"PRBT",
    b"rbgn", b"Boss", b"EShd", b"TGun", b"Gun!", b"Blst", b"Expl", b"Doly",
    b"Trak",
)

# Kind, destination, update, late update, draw and message handler.
# Only the lookup and installer run. No callback gets credit here.
SPECS = (
    (b"Dfob", 0x80113E08, 0x8005B3B4, 0x8005B408, 0x8005B488, 0x8005B530),
    (b"Anim", 0x80113E68, 0x80027E90, 0x8002829C, 0x80028354, 0x8002835C),
    (b"Astr", 0x80113E98, 0x80028708, 0x80028768, 0x800288A8, 0x80028A3C),
    (b"AstF", 0x80113EC8, 0x80028F80, 0x80028FEC, 0x80029044, 0x800291F0),
    (b"Blok", 0x80113F28, 0x800345F0, 0x800346C8, 0x80034A4C, 0x80034A7C),
    (b"Bmap", 0x80113F88, 0x8003CFDC, 0x8003D6DC, 0x8003D6E4, 0x8003D720),
    (b"Boss", 0x80113FB8, 0x80051A44, 0x80051D84, 0x800528E8, 0x80052B6C),
    (b"Boxx", 0x80113FE8, 0x80054364, 0x80054564, 0x80054850, 0x800548A8),
    (b"Chor", 0x80114048, 0x800599E4, 0x80059F40, 0x8005AEF4, 0x8005B148),
    (b"Dspt", 0x80113E38, 0x8005C4C0, 0x8005FE50, 0x8005FE58, 0x8005FE60),
    (b"Door", 0x80114078, 0x800638D0, 0x800638D8, 0x80063A80, 0x80063AC8),
    (b"r2d2", 0x801140A8, 0x80063E00, 0x80064048, 0x80064498, 0x800645B0),
    (b"Bike", 0x80113EF8, 0x8002A5FC, 0x8002B818, 0x80030BDC, 0x80030D48),
    (b"Humn", 0x801140D8, 0x80070A40, 0x8007596C, 0x8007AAE0, 0x8007AC64),
    (b"Info", 0x80114108, 0x8007D0A8, 0x8007DD88, 0x8007E414, 0x8007E4DC),
    (b"Misl", 0x80114138, 0x8007EA90, 0x8007F954, 0x80080784, 0x8008092C),
    (b"Patr", 0x80114198, 0x80080D4C, 0x80081560, 0x80081D58, 0x80081EA0),
    (b"Plat", 0x801141C8, 0x800820A0, 0x800820A8, 0x800822D0, 0x80082318),
    (b"PRBT", 0x801141F8, 0x80082CC0, 0x80084860, 0x80084DC4, 0x80084EF8),
    (b"rbgn", 0x80114228, 0x80086158, 0x80086C68, 0x80086CB0, 0x80086D9C),
    (b"Spdr", 0x80114258, 0x8008DA20, 0x800901E0, 0x8009240C, 0x8009271C),
    (b"Stft", 0x80114288, 0x80098540, 0x8009BBFC, 0x8009CE44, 0x8009D33C),
    (b"TTar", 0x801142B8, 0x8009DE70, 0x8009DE78, 0x8009DE80, 0x8009DFB0),
    (b"TxAn", 0x801142E8, 0x8009E3C0, 0x8009E3C8, 0x8009E49C, 0x8009E574),
    (b"TieF", 0x80114318, 0x8009F4A8, 0x800A1CE8, 0x800A1F14, 0x800A20D4),
    (b"Trai", 0x801144F8, 0x800A3060, 0x800A30D0, 0x800A35A8, 0x800A3680),
    (b"TGun", 0x80114528, 0x800A42A4, 0x800A45CC, 0x800A4A44, 0x800A4B40),
    (b"HumT", 0x80114558, 0x800A88D0, 0x800AB63C, 0x800AE630, 0x800AE724),
    (b"TTrp", 0x80114588, 0x800AF9C0, 0x800AFE88, 0x800B08E0, 0x800B0A3C),
    (b"Trop", 0x80114348, 0x800B2B14, 0x800B3B10, 0x800B62F4, 0x800B6440),
    (b"ATAT", 0x80114378, 0x800B7E2C, 0x800B8A8C, 0x800B8F00, 0x800B9180),
    (b"ATST", 0x801143A8, 0x80056E10, 0x80057ABC, 0x80058598, 0x800586A8),
    (b"EShd", 0x80114468, 0x800673F0, 0x00000000, 0x00000000, 0x8006745C),
    (b"Gun!", 0x801143D8, 0x80068000, 0x800685E8, 0x80068A70, 0x80068B0C),
    (b"Blst", 0x80114408, 0x80034044, 0x8003404C, 0x80034390, 0x800344D4),
    (b"Expl", 0x80114438, 0x8006561C, 0x8006699C, 0x800671CC, 0x8006732C),
    (b"Doly", 0x80114498, 0x80061860, 0x80062B4C, 0x800636BC, 0x800636C4),
    (b"Trak", 0x801144C8, 0x800A23E0, 0x800A23E8, 0x800A2CA4, 0x800A2CD4),
)


def exercise(results, sections):
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "actor lists", 60000, ())
    mem = CallBuffers(vm)
    targets = {kind: (dest, *callbacks) for kind, dest, *callbacks in SPECS}

    def lookup(kind, slot):
        if call(FIND_LIST, int.from_bytes(kind, "big")) != slot:
            raise ValueError(f"actor list lookup for {kind!r} did not return slot {slot:08X}")

    # The lookup returns the address of the terminating word for an absent kind.
    empty = mem.alloc(4)
    mem.store(empty, "I", 0)
    mem.store(TABLE, "I", empty)
    lookup(b"Stft", empty)

    if len(DIRECTORY_ORDER) != 41 or set(DIRECTORY_ORDER) != targets.keys() | set(SKIPPED):
        raise ValueError("incomplete actor directory")
    slots = set(range(0x80113E08, 0x801145B4, 0x30))
    empty_slots = {0x80113F58, 0x80114018, 0x80114168}
    if {r[0] for r in targets.values()} != slots - empty_slots:
        raise ValueError("unexpected fixed actor list destinations")

    # Exercise the directory as stored and a permutation of all 41 entries.
    # Both orders must preserve the three unused headers, pointer 0x80114190,
    # alignment bytes and the scheduler after the last pointer at 0x801145B0.
    for step in (1, 11):
        tags = [DIRECTORY_ORDER[(i * step) % 41] for i in range(41)]
        table = mem.alloc(4 * (len(tags) + 1))
        window = bytearray(0x80 | ((i * 29 + step) & 127) for i in range(END - FIRST))
        struct.pack_into(">I", window, TABLE - FIRST, table)
        vm.mem_write(FIRST - RAM, bytes(window))

        writable = []
        pointers = []
        for i, kind in enumerate(tags):
            slot = table + 4 * i
            header = mem.alloc(0x28)
            actors = 0x80300000 + step * 0x10000 + i * 0x100
            fields = (kind, 1 + 3*i, i + 1, 0x40 + 4*i, actors)
            # Nonzero initial callbacks distinguish clearing a slot from leaving it alone.
            mem.store(header, "4s9I", *fields, *(0x80380000 + 32*i + 4*k for k in range(5)))
            mem.store(slot, "I", header)
            if kind in SKIPPED:
                pointers.append(header)
                continue
            dest, *callbacks = targets[kind]
            pointers.append(dest)
            writable.extend(((slot, 4), (dest, 0x2C)))
            struct.pack_into(">4s10I", window, dest - FIRST, *fields, 0, *callbacks, actors)
        terminator = table + 4 * len(tags)
        mem.store(terminator, "I", 0)

        lookup(b"Miss", terminator)
        for i, kind in enumerate(tags):
            lookup(kind, table + 4 * i)

        # A second installation must preserve the headers already in place.
        # No write is allowed to old headers, alignment bytes or the three gaps.
        for _ in range(2):
            call(INSTALL_LISTS, writable=writable)
            verify(FIRST, bytes(window))
            verify(table, struct.pack(f">{len(pointers)+1}I", *pointers, 0))
        for i, kind in enumerate(tags):
            lookup(kind, table + 4 * i)
        lookup(b"Miss", terminator)
    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError("missed an actor list routine")
    print(f"MIPS actor lists passed ({len(targets)} installed kinds and {len(SKIPPED)} left in place, two orders)")
