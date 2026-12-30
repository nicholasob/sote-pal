"""Check actor strides even when a routine never visits the end of its record."""
from collections import defaultdict

from c_layout import measure
from listcalls import SPECS
from rom import ROOT

# ActorList.size at +0x0C of each registered header, across the 32 PAL slots.
# The step loop in func_80061860, for instance, also compiles with steps[1].
LAYOUTS = {
    b"Dfob": ("Prop", 0xA4),
    b"Anim": ("ClipActor", 0x40),
    b"Astr": ("Drone", 0xDC),
    b"AstF": ("Turntable", 0x38),
    b"Blok": ("Block", 0x110),
    b"Bmap": ("Picture", 0x30),
    b"Boss": ("Boss", 0x7C8),
    b"Boxx": ("Boxx", 0xE0),
    b"Chor": ("ShipTurret", 0x174),
    b"Dspt": ("Sequence", 0x10),
    b"Door": ("Door", 0x90),
    b"r2d2": ("Droid", 0x270),
    b"Bike": ("Racer", 0x148),
    b"Humn": ("Human", 0x264),
    b"Info": ("Info", 0x188),
    b"Misl": ("Missile", 0xAC),
    b"Patr": ("Patrol", 0x170),
    b"Plat": ("Platform", 0x88),
    b"PRBT": ("Probe", 0x214),
    b"rbgn": ("Gun", 0x150),
    b"Spdr": ("Speeder", 0x25C),
    b"Stft": ("Fighter", 0x254),
    b"TTar": ("ShotTarget", 0x114),
    b"TxAn": ("TextureAnim", 0x74),
    b"TieF": ("TieFighter", 0x15C),
    b"Trai": ("Train", 0x1A4),
    b"Trak": ("Chaser", 0xA4),
    b"TGun": ("TrainGun", 0x19C),
    b"HumT": ("Rider", 0x26C),
    b"TTrp": ("TrainTroop", 0x120),
    b"Trop": ("Troop", 0x120),
    b"ATAT": ("Atat", 0x248),
    b"ATST": ("Walker", 0x228),
    b"EShd": ("Shield", 0x84),
    b"Expl": ("Particle", 0x12C),
    b"Gun!": ("Turret", 0x124),
    b"Blst": ("Shot", 0xB8),
    b"Doly": ("Dolly", 0x26C),
}


def check_group(tool, file, source, kinds):
    types, sizes = zip(*(LAYOUTS[k] for k in kinds))
    actual = measure(tool, file, source, [f"sizeof({t})" for t in types])
    for k, t, want, got in zip(kinds, types, sizes, actual):
        if got != want:
            raise ValueError(f"{file} {k!r} sizeof({t}) = {got:#x}, PAL stride {want:#x}")


def check_layouts(items):
    from check import compiler

    if set(LAYOUTS) != {row[0] for row in SPECS}:
        raise ValueError("the actor installer and the size tests cover different kinds")
    groups = defaultdict(list)
    for kind, _, update, late, _, _ in SPECS:
        # The particle type is defined alongside its late update.
        address = late if kind == b"Expl" else update
        file = items[f"func_{address:08X}"].file
        groups[file].append(kind)

    tool = compiler()
    for file, kinds in groups.items():
        source = (ROOT / file).read_text(encoding="utf-8")
        check_group(tool, file, source, kinds)
    print(f"IDO actor layouts passed ({len(LAYOUTS)} registered kinds)")

    # The old one-step definition produces the same machine code.
    file = items["func_80061860"].file
    header = (ROOT / "src/level_events.h").read_text(encoding="utf-8")
    short = header.replace("steps[DOLLY_STEP_COUNT]", "steps[1]")
    draft = (ROOT / file).read_text(encoding="utf-8").replace('#include "level_events.h"', short)
    try:
        check_group(tool, file, draft, [b"Doly"])
    except ValueError as error:
        if "sizeof(Dolly) = 0xc8, PAL stride 0x26c" in str(error):
            return 1
        raise
    raise ValueError("one-step dolly was accepted")
