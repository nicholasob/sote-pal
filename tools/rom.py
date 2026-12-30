"""Read the PAL ROM, unpack its main segment and prepare a local analysis image."""
from hashlib import sha256
from pathlib import Path
import os
import struct
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "toolchain/python"))
BUILD = ROOT / "build"
ROM = Path(os.environ.get("SOTE_ROM") or ROOT / "orig/baserom.pal.z64")
ROM_SIZE = 0xC00000
ROM_HASH = "e9a7566a699e2c885d3cf86eb366f9fcd36e06a68f1ca0419700bbec44e3eacb"
MAIN_HASH = "7007a544dc93b27294830b057a2796097e0076f34f4d3e8a2b3fbe77a73857ab"
BOOT = 0x80000400
BOOT_DATA = 0x80001270
DISTANCE_TABLES = 0x80001C04
DISTANCE_END = DISTANCE_TABLES + 2 * 256
MAIN = 0x80001E40
CODE_END = 0x800CEE60
MAIN_END = 0x800EFD00  # exclusive limit of the decoded PAL image
RAM_END = 0x80400000
CACHE = BUILD / "main.bin"


def dependency_error(error):
    """Give CLI users a repair command for missing or incompatible local wheels."""
    name = (error.name or "").split(".")[0]
    if name not in ("rabbitizer", "elftools", "unicorn", "ipl3checksum"):
        raise error
    return f"missing or unusable {name}. Run python tools/setup.py --tools-only"


def original():
    if not ROM.is_file():
        if os.environ.get("SOTE_ROM"):
            raise ValueError("missing PAL ROM. SOTE_ROM is set but its file is missing. "
                             "Correct the path or unset SOTE_ROM to use orig/baserom.pal.z64")
        raise ValueError("missing PAL ROM. Put your own NSWP revision 0 dump in "
                         "orig/baserom.pal.z64 or set SOTE_ROM to its path")
    if ROM.stat().st_size != ROM_SIZE:
        raise ValueError(f"wrong ROM size. Expected {ROM_SIZE} bytes (big-endian PAL revision 0)")
    data = ROM.read_bytes()
    if len(data) != ROM_SIZE or sha256(data).hexdigest() != ROM_HASH:
        raise ValueError(f"wrong ROM SHA-256. Expected {ROM_HASH} (big-endian PAL revision 0)")
    return data


def output_path(path):
    """Protect an input selected with SOTE_ROM even inside the output tree."""
    if path.resolve() == ROM.resolve() or (path.is_file() and ROM.is_file() and path.samefile(ROM)):
        raise ValueError(f"refusing to overwrite the input ROM with {path.name}")
    return path


def loader_parts(results):
    """Collect code and its linked tables for an isolated loader run."""
    parts = {}
    for r in results:
        if not r.actual or len(r.actual) > r.item.size:
            raise ValueError(f"cannot place {r.item.symbol}: {r.error or 'check its size'}")
        if not BOOT <= r.item.address < r.item.address + r.item.size <= BOOT_DATA:
            raise ValueError(f"not loader code: {r.item.symbol}")
        if r.item.address in parts:
            raise ValueError(f"duplicate loader code at {r.item.address:08X}")
        parts[r.item.address] = r.actual
        for address, blob in r.initialized:
            if not BOOT_DATA <= address < address + len(blob) <= MAIN:
                raise ValueError(f"not loader data at {address:08X}")
            if parts.setdefault(address, blob) != blob:
                raise ValueError(f"inconsistent loader data at {address:08X}")
    end = BOOT
    covered = DISTANCE_TABLES
    for address, blob in sorted(parts.items()):
        if address < end:
            raise ValueError(f"overlapping loader parts at {address:08X}")
        end = address + len(blob)
        if address <= covered < end:
            covered = end
    if covered < DISTANCE_END:
        raise ValueError("missing decoder distance tables")
    return parts


def run_loader(data, main_entry):
    """Run the edited loader from the cartridge entry to the main handoff."""
    import unicorn as uc
    from unicorn import mips_const as reg
    if main_entry % 4 or not MAIN <= main_entry < CODE_END:
        raise ValueError("invalid main entry")
    start, end = struct.unpack_from(">II", data, 0x1E78)
    if start != 0x1000 + MAIN - BOOT or not start < end <= len(data):
        raise ValueError("invalid compressed program bounds")
    if struct.unpack_from(">I", data, start)[0] != MAIN_END - MAIN:
        raise ValueError("unexpected main image length")
    vm = uc.Uc(uc.UC_ARCH_MIPS, uc.UC_MODE_MIPS32 | uc.UC_MODE_BIG_ENDIAN)
    # loadMain clears 4 MiB *after* the output. Stop before executing main.
    vm.mem_map(0, 0x500000, uc.UC_PROT_READ | uc.UC_PROT_WRITE)
    vm.mem_protect(0, 0x2000, uc.UC_PROT_ALL)
    # Unicorn checks execute access to the stop page as well.
    vm.mem_protect((main_entry - 0x80000000) & ~4095, 4096, uc.UC_PROT_ALL)
    vm.mem_write(BOOT - 0x80000000, data[0x1000:end])
    try:
        vm.emu_start(BOOT, main_entry, timeout=30_000_000)
    except uc.UcError as error:
        raise ValueError(f"the edited loader failed ({error})") from error
    if vm.reg_read(reg.UC_MIPS_REG_PC) != main_entry:
        raise ValueError(f"the loader did not reach main at {main_entry:08X}")
    return bytes(vm.mem_read(MAIN - 0x80000000, MAIN_END - MAIN))


def run_decoder(data, routines=None):
    # Mirror the loader at 800010C0, stopping on return from its decoder.
    import unicorn as uc
    from unicorn import mips_const as reg
    start, end = struct.unpack_from(">II", data, 0x1E78)
    size, = struct.unpack_from(">I", data, start)
    if size != MAIN_END - MAIN:
        raise ValueError("unexpected main image length")
    m = uc.Uc(uc.UC_ARCH_MIPS, uc.UC_MODE_MIPS32 | uc.UC_MODE_BIG_ENDIAN)
    m.mem_map(0, 0x400000)
    if routines is None:
        m.mem_write(0x400, data[0x1000:start])
    else:
        # All lookup tables here come from the compiled loader.
        for pc, code in routines.items():
            m.mem_write(pc - 0x80000000, code)
    m.mem_write(0x300000, data[start:end])
    m.reg_write(reg.UC_MIPS_REG_A0, 0x80300000)
    m.reg_write(reg.UC_MIPS_REG_A1, MAIN)
    m.reg_write(reg.UC_MIPS_REG_SP, 0x80114A10 - 0x30)
    m.reg_write(reg.UC_MIPS_REG_RA, 0x80001198)
    try:
        m.emu_start(0x80000DA0, 0x80001198, timeout=30_000_000)
    except uc.UcError as error:
        raise ValueError(f"the loader failed during decompression ({error})") from error
    if m.reg_read(reg.UC_MIPS_REG_PC) != 0x80001198 or m.reg_read(reg.UC_MIPS_REG_V0) != MAIN + size:
        raise ValueError("the loader did not return the expected end pointer")
    return bytes(m.mem_read(MAIN - 0x80000000, size))


def decode(data, routines=None):
    main = run_decoder(data, routines)
    if sha256(main).hexdigest() != MAIN_HASH:
        raise ValueError("unpacked segment hash mismatch")
    return main


def unpack(data):
    output_path(CACHE)
    main = decode(data)
    BUILD.mkdir(exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=BUILD, delete=False) as f:
        f.write(main)
    os.replace(f.name, CACHE)
    return main


def image(refresh=False):
    data = original()
    main = CACHE.read_bytes() if not refresh and CACHE.exists() else b""
    if sha256(main).hexdigest() != MAIN_HASH:
        main = unpack(data)
    if MAIN + len(main) != MAIN_END:
        raise ValueError("unexpected main image length")
    return data[0x1000:0x2A40] + main


if __name__ == "__main__":
    try:
        data = image(refresh=True)
        output_path(BUILD / "pal.bin").write_bytes(data)
    except ImportError as error:
        sys.exit(f"rom: {dependency_error(error)}")
    except (OSError, ValueError) as error:
        sys.exit(f"rom: {error}")
    print(f"NSWP rev 0, {ROM.stat().st_size} bytes, SHA-256 {ROM_HASH}")
    print(f"Unpacked {len(data) - (MAIN - BOOT)} bytes at {MAIN:08X}, SHA-256 {MAIN_HASH}")
    print(f"build/pal.bin spans {BOOT:08X}..{BOOT + len(data):08X} (exclusive)")
