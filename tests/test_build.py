"""Fast checks with synthetic inputs. No ROM, compiler, emulator or network needed."""
from contextlib import redirect_stdout
from io import StringIO
import os
from pathlib import Path
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

import cartridge
import clean
import lzh
import rom


class InputTests(unittest.TestCase):
    def test_first_run_without_packages_or_inputs(self):
        # Isolate the CLI from both site-packages and this checkout's tools.
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / "tools").mkdir()
            for path in (rom.ROOT / "tools").glob("*.py"):
                shutil.copyfile(path, root / "tools" / path.name)
            env = dict(os.environ, SOTE_ROM=str(root / "absent.z64"))
            for script, option, status, message in (
                ("setup", "", 1, "missing PAL ROM"),
                ("build", "--help", 0, "--mod"),
                ("check", "--help", 0, "--rom"),
                ("build", "", 1, "missing build/pal-inputs.bin"),
                ("build", "--mod", 1, "missing build/pal-inputs.bin"),
                ("build", "--extract", 1, "python tools/setup.py"),
                ("check", "--rom", 1, "python tools/setup.py"),
            ):
                with self.subTest(script=script, option=option):
                    command = [sys.executable, "-B", "-E", "-S", f"tools/{script}.py", *option.split()]
                    run = subprocess.run(command, cwd=root, env=env, capture_output=True, timeout=30, text=True)
                    self.assertEqual(run.returncode, status, run.stderr)
                    self.assertIn(message, run.stdout + run.stderr)
                    self.assertNotIn("Traceback", run.stderr)
            self.assertFalse((root / "toolchain").exists())
            self.assertFalse((root / "build").exists())

    def test_require_exact_revision(self):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder, "input.z64")
            with patch.object(rom, "ROM", source):
                with self.assertRaisesRegex(ValueError, "missing PAL ROM"):
                    rom.original()
                source.write_bytes(b"short")
                with self.assertRaisesRegex(ValueError, "wrong ROM size"):
                    rom.original()
                with source.open("wb") as stream:
                    stream.truncate(rom.ROM_SIZE)
                with self.assertRaisesRegex(ValueError, "wrong ROM SHA-256"):
                    rom.original()

    def test_preserve_original_even_if_set_to_an_output(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder, "mod.z64")
            path.write_bytes(b"untouched")
            with patch.object(rom, "ROM", path):
                with self.assertRaisesRegex(ValueError, "refusing to overwrite"):
                    cartridge.write_verified(path, b"wrong")
            self.assertEqual(path.read_bytes(), b"untouched")

    def test_clean_keeps_private_inputs_and_unrelated_files(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            keep = {"pal-inputs.bin", "my-notes.txt", "mod.z64"}
            for name in keep | {"linked.o", "linked.z64", "rebuilt.elf", "mod.tsv"}:
                (root / name).write_bytes(b"private")
            with patch.object(clean, "BUILD", root), patch.object(clean, "ROM", root / "mod.z64"):
                with redirect_stdout(StringIO()):
                    clean.main()
            self.assertEqual({p.name for p in root.iterdir()}, keep)


class CompressionTests(unittest.TestCase):
    def test_compact_tokens_round_trip(self):
        rng = random.Random(64)
        for size in (0, 1, 2, 3, 60, 61, 62, 4036, 4096, 8193, 16384):
            for raw in (rng.randbytes(size), (b"abzabxabc" * (size // 9 + 1))[:size]):
                with self.subTest(size=size, prefix=raw[:4]):
                    rebuilt = bytearray()
                    for value, distance in lzh.compact_tokens(raw):
                        if distance is None:
                            rebuilt.append(value)
                        else:
                            self.assertTrue(0 <= distance < min(len(rebuilt), lzh.HISTORY))
                            self.assertTrue(3 <= value - 253 <= lzh.MAX_LENGTH)
                            for _ in range(value - 253):
                                rebuilt.append(rebuilt[-distance - 1])
                    self.assertEqual(bytes(rebuilt), raw)
                    packed = lzh.compress(raw, compact=True)
                    self.assertEqual(struct.unpack_from(">I", packed)[0], size)

    def test_oldest_match_and_overlapping_copy(self):
        for back in (lzh.HISTORY, lzh.HISTORY + 1):
            raw = b"abc" + bytes(back - 3) + b"abc"
            last = list(lzh.compact_tokens(raw))[-1]
            self.assertEqual(last, (256, back - 1) if back == lzh.HISTORY else (ord("c"), None))
        raw = b"A" * (lzh.MAX_LENGTH + 1)
        self.assertEqual(list(lzh.compact_tokens(raw)), [(ord("A"), None), (lzh.MAX_LENGTH + 253, 0)])


class CartridgeTests(unittest.TestCase):
    def setUp(self):
        self.slot = cartridge.NEXT_OFFSET - cartridge.MAIN_OFFSET
        self.assets = cartridge.Inputs(bytes(cartridge.HEADER_SIZE), {},
                                       bytes(cartridge.CART_SIZE - cartridge.NEXT_OFFSET))
        self.program = bytes(rom.MAIN_END - rom.BOOT)

    def build(self, block, decoded):
        with (patch.object(cartridge, "program", return_value=self.program),
              patch.object(cartridge, "compress", return_value=block),
              patch.object(cartridge, "run_decoder", return_value=decoded),
              patch.object(cartridge, "update_checksum", side_effect=lambda data: data),
              redirect_stdout(StringIO())):
            return cartridge.assemble(None, {}, self.assets, mod=True)

    def test_refuse_overflow_and_failed_decode(self):
        with self.assertRaisesRegex(ValueError, "exceeds the packed PAL slot by 1"):
            self.build(bytes(self.slot + 1), b"")
        with self.assertRaisesRegex(ValueError, "compiled loader"):
            self.build(b"packed", b"wrong")

    def test_room_is_zero_filled_without_moving_resources(self):
        decoded = self.program[rom.MAIN - rom.BOOT:]
        for free in (0, 1, 15, 16, 100):
            block = b"X" * (self.slot - free)
            result = self.build(block, decoded)
            self.assertEqual(len(result), cartridge.CART_SIZE)
            self.assertEqual(result[cartridge.MAIN_OFFSET:cartridge.NEXT_OFFSET], block + bytes(free))
            self.assertEqual(result[cartridge.NEXT_OFFSET:], self.assets.suffix)

    def test_matching_build_requires_exact_packed_extent(self):
        with (patch.object(cartridge, "program", return_value=self.program),
              patch.object(cartridge, "main_block", return_value=bytes(self.slot - 1))):
            with self.assertRaisesRegex(ValueError, "unexpected size"):
                cartridge.assemble(None, {}, self.assets)

    def test_mod_map_identifies_both_checksum_words(self):
        layout = cartridge.Plan(
            ((rom.BOOT, rom.BOOT_DATA - rom.BOOT), (rom.BOOT_DATA, rom.MAIN - rom.BOOT_DATA),
             (rom.MAIN, rom.CODE_END - rom.MAIN), (rom.CODE_END, rom.MAIN_END - rom.CODE_END)), (), (), ())
        with patch.object(cartridge, "file_ranges", return_value=[]):
            matching = cartridge.manifest(layout, b"", "IDO")
            custom = cartridge.manifest(layout, b"", "IDO", mod=True)
        self.assertNotIn("computed-checksum", matching)
        self.assertIn("ROM\t0x00000010\t8\tcomputed-checksum\n", custom)
        self.assertIn("ROM\t0x00000018\t40\texternal-header\n", custom)
