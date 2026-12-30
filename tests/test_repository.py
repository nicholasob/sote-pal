"""Check the staged tree, including files added with git add --force."""
from io import BytesIO
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
PRIVATE = {"orig", "toolchain", "build", "extracted", "baseroms", ".venv"}
EXTENSIONS = {
    ".z64", ".v64", ".n64", ".bin", ".rom", ".elf", ".exe", ".dll", ".o",
    ".zip", ".rar", ".7z", ".tar", ".gz", ".ips", ".bps", ".eep", ".sav",
    ".sra", ".mpk", ".fla", ".gpr", ".class", ".pdb", ".obj",
}


def private_name(name):
    path = PurePosixPath(name.lower())
    return bool(path.parts[0] in PRIVATE or EXTENSIONS.intersection(path.suffixes))


def text_source(data):
    if b"\0" in data or data.startswith(b"version https://git-lfs.github.com/spec/"):
        return False
    try:
        data.decode("utf-8")
    except UnicodeDecodeError:
        return False
    return True


def git(*args, data=b""):
    return subprocess.run(["git", *args], cwd=ROOT, input=data, capture_output=True,
                          timeout=30, check=True).stdout


class RuleTests(unittest.TestCase):
    def test_examples(self):
        for name in ("notes/dump.Z64.backup", "a.N64", "base.v64", "private.bin", "build/anything.md",
                     "orig/renamed", "toolchain/ido5.3/cc", "rom.zip", "tools/build/rom.tar.xz"):
            self.assertTrue(private_name(name), name)
        self.assertFalse(private_name("tools/build.py"))
        self.assertFalse(private_name("docs/rom-inputs.tsv"))
        self.assertFalse(text_source(b"\x80\x37\x12\x40"))
        self.assertFalse(text_source(bytes(10)))
        self.assertFalse(text_source(b"version https://git-lfs.github.com/spec/v1\n"))
        self.assertTrue(text_source(b"# Example\n"))


@unittest.skipUnless((ROOT / ".git").exists() and shutil.which("git"), "requires a Git checkout")
class RepositoryTests(unittest.TestCase):
    def test_local_files_are_ignored(self):
        names = ["orig/baserom.pal.z64", "orig/anything", "toolchain/ido5.3/cc", "build/pal-inputs.bin",
                 "build/mod.z64", "build/linked.o", "build/export/asm/test.s", "backup.Z64", "copy.v64",
                 "copy.n64", "pal-inputs.bin.old", "build/any-file", "local.rom", "assets.zip"]
        ignored = git("check-ignore", "--no-index", "--stdin", data="\n".join(names).encode()).decode()
        self.assertEqual(set(ignored.splitlines()), set(names))

    def test_staged_files_are_source_only(self):
        # Read index blobs, so editing a file after staging cannot hide it.
        entries = []
        for record in git("ls-files", "--stage", "-z").split(b"\0"):
            if not record:
                continue
            info, raw_name = record.split(b"\t", 1)
            mode, oid, stage = info.split()
            name = raw_name.decode("utf-8")
            self.assertIn(mode, (b"100644", b"100755"), name)
            self.assertEqual(stage, b"0", name)
            self.assertFalse(private_name(name), f"Private path in Git index: {name}")
            entries.append((name, oid))
        self.assertTrue(entries, "No staged files to check")
        stream = BytesIO(git("cat-file", "--batch", data=b"".join(oid + b"\n" for _, oid in entries)))
        for name, oid in entries:
            actual, kind, length = stream.readline().split()
            self.assertEqual((actual, kind), (oid, b"blob"))
            self.assertTrue(text_source(stream.read(int(length))), f"Binary or LFS file in Git index: {name}")
            self.assertEqual(stream.read(1), b"\n")
        self.assertEqual(stream.read(), b"")
