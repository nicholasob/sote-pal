"""Check staged files and their history on local branches, refs and tags."""
from io import BytesIO
from itertools import batched
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
PRIVATE = {"orig", "toolchain", "build", "extracted", "baseroms", ".venv", "__pycache__"}
EXTENSIONS = {
    ".z64", ".v64", ".n64", ".bin", ".rom", ".elf", ".exe", ".dll", ".o",
    ".zip", ".rar", ".7z", ".tar", ".gz", ".ips", ".bps", ".eep", ".sav",
    ".sra", ".mpk", ".fla", ".gpr", ".class", ".pdb", ".obj", ".dylib", ".so",
    ".map", ".pyc", ".i64", ".idb", ".xz", ".zst", ".bz2", ".tgz",
}
# Flag long runs of encoded data for manual review. SHA-256 values and short
# synthetic byte sequences are expected in the sources.
ENCODED = re.compile(rb"[A-Za-z0-9+/_-]{1024,}|(?:^[A-Za-z0-9+/]{64,}\r?\n){12,}"
                     rb"|(?:0[xX][a-fA-F0-9]{2}\s*,\s*){256,}", re.MULTILINE)


def private_name(name):
    path = PurePosixPath(name.lower())
    return bool(PRIVATE.intersection(path.parts[:-1]) or EXTENSIONS.intersection(path.suffixes)
                or path.name == ".env" or path.name.startswith(".env."))


def text_source(data):
    if b"\0" in data or data.startswith(b"version https://git-lfs.github.com/spec/"):
        return False
    try:
        data.decode("utf-8")
    except UnicodeDecodeError:
        return False
    return ENCODED.search(data) is None


def git(*args, data=b""):
    return subprocess.run(["git", "--no-replace-objects", *args], cwd=ROOT, input=data, capture_output=True,
                          env=dict(os.environ, GIT_NO_LAZY_FETCH="1"), timeout=60, check=True).stdout


def historical_files():
    # Include the root commit and merge resolutions. Treat a rename as an
    # addition at the new path. Check both names even if the blob is identical.
    raw = git("log", "--all", "--root", "--full-history", "-m", "--raw", "--no-abbrev", "--no-renames",
              "--diff-filter=AMT", "--no-show-signature", "--format=", "-z", "--")
    if not raw:
        return
    parts = iter(raw.removesuffix(b"\0").split(b"\0"))
    for fields, path in zip(parts, parts, strict=True):
        _, mode, _, oid, _ = fields.split()
        yield path.decode("utf-8"), mode, oid


def referenced_blobs():
    # A tag can point straight to a blob or tree, with no commit to log.
    objects = git("rev-list", "--all", "--objects", "--no-object-names")
    for header in git("cat-file", "--batch-check", data=objects).splitlines():
        oid, kind, _ = header.split()
        if kind == b"blob":
            yield oid


class RuleTests(unittest.TestCase):
    def test_examples(self):
        for name in ("notes/dump.Z64.backup", "a.N64", "base.v64", "private.bin", "build/anything.md",
                     "orig/renamed", "toolchain/ido5.3/cc", "rom.zip", "tools/build/rom.tar.xz",
                     "backup/orig/renamed", "another/.env.local"):
            self.assertTrue(private_name(name), name)
        self.assertFalse(private_name("tools/build.py"))
        self.assertFalse(private_name("docs/rom-inputs.tsv"))
        self.assertFalse(text_source(b"\x80\x37\x12\x40"))
        self.assertFalse(text_source(bytes(10)))
        self.assertFalse(text_source(b"version https://git-lfs.github.com/spec/v1\n"))
        self.assertFalse(text_source(b"ABCD" * 256))
        self.assertFalse(text_source((b"ABCD" * 19 + b"\n") * 12))
        self.assertFalse(text_source(b"0x01, " * 256))
        self.assertTrue(text_source(b"digest = " + b"a" * 64))
        self.assertTrue(text_source(b"# Example\n"))


@unittest.skipUnless((ROOT / ".git").exists() and shutil.which("git"), "requires a Git checkout")
class RepositoryTests(unittest.TestCase):
    def test_local_files_are_ignored(self):
        names = ["orig/baserom.pal.z64", "orig/anything", "toolchain/ido5.3/cc", "build/pal-inputs.bin",
                 "build/mod.z64", "build/linked.o", "build/export/asm/test.s", "backup.Z64", "copy.v64",
                 "copy.n64", "pal-inputs.bin.old", "build/any-file", "local.rom", "assets.zip"]
        ignored = git("check-ignore", "--no-index", "--stdin", data="\n".join(names).encode()).decode()
        self.assertEqual(set(ignored.splitlines()), set(names))

    def test_staged_and_historical_files_are_source_only(self):
        # Read index blobs, so editing a file after staging cannot hide it.
        blobs = {}

        def include(name, mode, oid):
            self.assertIn(mode, (b"100644", b"100755"), name)
            self.assertFalse(private_name(name), f"Private path in Git index or history: {name}")
            blobs.setdefault(oid, name)

        for record in git("ls-files", "--stage", "-z").split(b"\0"):
            if not record:
                continue
            info, raw_name = record.split(b"\t", 1)
            mode, oid, stage = info.split()
            name = raw_name.decode("utf-8")
            self.assertEqual(stage, b"0", name)
            include(name, mode, oid)
        self.assertTrue(blobs, "No staged files to check")
        for entry in historical_files():
            include(*entry)
        for oid in referenced_blobs():
            blobs.setdefault(oid, "Git object " + oid.decode("ascii"))
        for batch in batched(blobs, 128):
            stream = BytesIO(git("cat-file", "--batch", data=b"".join(oid + b"\n" for oid in batch)))
            for oid in batch:
                actual, kind, length = stream.readline().split()
                self.assertEqual((actual, kind), (oid, b"blob"))
                self.assertTrue(text_source(stream.read(int(length))),
                                f"Binary, encoded data or LFS file: {blobs[oid]}")
                self.assertEqual(stream.read(1), b"\n")
            self.assertEqual(stream.read(), b"")
