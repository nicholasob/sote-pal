"""Install local tools and extract the user's verified PAL inputs once."""
import argparse
from hashlib import sha256
from importlib.metadata import distributions
from pathlib import Path
import os
import platform
import shutil
import subprocess
import sys
import tarfile
import tempfile
from urllib.request import urlopen

import rom

TOOLS = rom.ROOT / "toolchain"
IDO = TOOLS / "ido5.3"
REQUIREMENTS = rom.ROOT / "tools/requirements.txt"
RELEASE = "https://github.com/decompals/ido-static-recomp/releases/download/v1.5"
ARCHIVES = {
    "windows": "8da826cd5037fa4f5cab2d1b071d964bc97683c5c5be9ee7c4e04329401b288d",
    "linux": "dfe8a66686299d004cef1494454d059db7a95b2a83f3ccfcaccada2c2505a0dc",
    "linux-arm": "eb3cbf0d56807d31a9446e76eafb6f0e77e582f76e8d7abfa6adc9caa2d5c775",
    "macos": "0e862192c7d6bca7706024a7d10408417079027803f63eb0d2a2a80c56aa5474",
}


def host():
    cpu = platform.machine().lower()
    if sys.maxsize > 2**32:
        if cpu in ("amd64", "x86_64"):
            if sys.platform == "win32":
                return "windows"
            if sys.platform.startswith("linux"):
                return "linux"
        if cpu in ("arm64", "aarch64") and sys.platform.startswith("linux"):
            return "linux-arm"
        if cpu in ("arm64", "aarch64", "x86_64") and sys.platform == "darwin":
            return "macos"
    raise ValueError("no prebuilt IDO for this host. Provide your own IDO 5.3 via SOTE_CC")


def compiler():
    name = "cc.exe" if os.name == "nt" else "cc"
    override = os.environ.get("SOTE_CC")
    cc = Path(override) if override else IDO / name
    if cc.is_file() and cc.with_name("ld" + cc.suffix).is_file():
        print("Using existing IDO toolchain")
        return
    if override:
        raise ValueError("SOTE_CC must point to the IDO compiler with its linker beside it")
    if IDO.exists() and any(IDO.iterdir()):
        raise ValueError("incomplete toolchain/ido5.3. Move it aside before retrying setup")
    target = host()
    archive = f"ido-5.3-recomp-{target}.tar.gz"
    print(f"Downloading IDO 5.3 for {target} from decompals", flush=True)
    with tempfile.TemporaryDirectory(dir=TOOLS) as temp:
        path = Path(temp) / archive
        with urlopen(f"{RELEASE}/{archive}", timeout=60) as source, path.open("wb") as out:
            shutil.copyfileobj(source, out)
        if sha256(path.read_bytes()).hexdigest() != ARCHIVES[target]:
            raise ValueError("unexpected IDO archive digest")
        with tarfile.open(path, "r:gz") as tar:
            tar.extractall(Path(temp) / "checked", filter="data")
        if not all((Path(temp) / "checked" / exe).is_file() for exe in (name, "ld" + cc.suffix)):
            raise ValueError("missing compiler or linker in archive")
        if IDO.exists():
            IDO.rmdir()  # Only an empty destination is allowed.
        (Path(temp) / "checked").rename(IDO)


def usable(dest):
    # Check the APIs used by the build in a fresh interpreter. A global
    # package or a previously loaded extension could mask a broken wheel.
    probe = """import sys
sys.path.insert(0, sys.argv[1])
from rabbitizer import Instruction
from elftools.elf.elffile import ELFFile
from unicorn import Uc, mips_const
from ipl3checksum import calculateChecksumAutodetect
"""
    result = subprocess.run([sys.executable, "-I", "-S", "-B", "-c", probe, str(dest)],
                            capture_output=True, timeout=30)
    if result.returncode:
        detail = result.stderr.decode(errors="replace").strip().splitlines()
        print(detail[-1] if detail else "Python package check failed", file=sys.stderr)
        return False
    return True


def packages():
    dest = TOOLS / "python"
    installed = {f"{d.name.lower()}=={d.version}" for d in distributions(path=[str(dest)]) if d.name}
    if set(REQUIREMENTS.read_text(encoding="ascii").splitlines()) <= installed:
        if usable(dest):
            return
        print("Repairing Python packages in toolchain/python", flush=True)
    subprocess.run([sys.executable, "-m", "pip", "install", "--only-binary=:all:",
                    "--disable-pip-version-check", "--upgrade", "--target", str(dest),
                    "-r", str(REQUIREMENTS)], check=True, timeout=300)
    if not usable(dest):
        raise ValueError("cannot load packages from toolchain/python. Move that directory aside and retry setup")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tools-only", action="store_true", help="install dependencies without extraction")
    args = parser.parse_args()
    if sys.version_info < (3, 12):
        parser.error("use 64-bit Python 3.12 or newer")
    if not args.tools_only:
        # Fail before any downloads for a missing or incorrect dump. Extraction
        # validates the file again before running its decoder.
        rom.original()
        print("Verified PAL NSWP revision 0", flush=True)
    TOOLS.mkdir(exist_ok=True)
    compiler()
    packages()
    if not args.tools_only:
        subprocess.run([sys.executable, str(rom.ROOT / "tools/build.py"), "--extract"],
                       check=True, timeout=120)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, tarfile.TarError, subprocess.SubprocessError) as error:
        sys.exit(f"setup: {error}")
