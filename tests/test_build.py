"""Fast checks with synthetic inputs. No ROM, compiler, emulator or network needed."""
from contextlib import redirect_stderr, redirect_stdout
import csv
from dataclasses import dataclass
from io import BytesIO, StringIO
import os
from pathlib import Path
import random
import shutil
import struct
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

import cartridge
import clean
import lzh
import mod_layout
import rom
import setup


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

    def test_outdated_override_names_the_setting(self):
        with tempfile.TemporaryDirectory() as folder:
            missing = Path(folder) / "missing.z64"
            with (patch.dict(os.environ, SOTE_ROM=str(missing)), patch.object(rom, "ROM", missing),
                  self.assertRaisesRegex(ValueError, "missing PAL ROM.*SOTE_ROM is set")):
                rom.original()

    def test_incomplete_package_has_actionable_diagnostic(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            shutil.copytree(rom.ROOT / "tools", root / "tools", ignore=shutil.ignore_patterns("__pycache__"))
            packages = root / "toolchain/python"
            packages.mkdir(parents=True)
            (packages / "rabbitizer.py").write_text("raise ImportError('incompatible wheel', name='rabbitizer')")
            (root / "build").mkdir()
            (root / "build/pal-inputs.bin").touch()
            for script, option in (("build", []), ("build", ["--mod"]), ("check", ["--rom"])):
                with self.subTest(script=script, option=option):
                    cmd = [sys.executable, "-B", "-E", "-S", f"tools/{script}.py", *option]
                    run = subprocess.run(cmd, cwd=root, capture_output=True, timeout=30, text=True)
                    self.assertEqual(run.returncode, 1)
                    self.assertIn("python tools/setup.py --tools-only", run.stderr)
                    self.assertNotIn("Traceback", run.stderr)
            self.assertFalse(list((root / "build").glob("*.z64")))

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

    def test_analysis_cache_does_not_replace_the_original(self):
        with tempfile.TemporaryDirectory() as folder:
            cache = Path(folder, "main.bin")
            cache.write_bytes(b"synthetic cache")
            with (patch.object(rom, "ROM", Path(folder, "missing.z64")),
                  patch.object(rom, "CACHE", cache),
                  self.assertRaisesRegex(ValueError, "missing PAL ROM")):
                rom.image()
            self.assertEqual(cache.read_bytes(), b"synthetic cache")

    def test_preserve_original_even_if_set_to_an_output(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder, "mod.z64")
            path.write_bytes(b"untouched")
            with patch.object(rom, "ROM", path):
                with self.assertRaisesRegex(ValueError, "refusing to overwrite"):
                    cartridge.write_verified(path, b"wrong")
            self.assertEqual(path.read_bytes(), b"untouched")

    def test_analysis_cache_cannot_replace_input_dump(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder, "main.bin")
            path.write_bytes(b"untouched")
            with (patch.object(rom, "ROM", path), patch.object(rom, "CACHE", path),
                  patch.object(rom, "BUILD", Path(folder)), patch.object(rom, "decode", return_value=b"cache"),
                  self.assertRaisesRegex(ValueError, "refusing to overwrite")):
                rom.unpack(path.read_bytes())
            self.assertEqual(path.read_bytes(), b"untouched")

    def test_clean_keeps_private_inputs_and_unrelated_files(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            keep = {"pal-inputs.bin", "my-notes.txt", "mod.z64"}
            for name in keep | {"linked.o", "linked.z64", "rebuilt.elf", "mod.tsv", "mod-functions.tsv"}:
                (root / name).write_bytes(b"private")
            with patch.object(clean, "BUILD", root), patch.object(clean, "ROM", root / "mod.z64"):
                with redirect_stdout(StringIO()):
                    clean.main()
            self.assertEqual({p.name for p in root.iterdir()}, keep)


class SetupTests(unittest.TestCase):
    def test_compiler_archive_is_checked_before_extraction(self):
        with tempfile.TemporaryDirectory() as folder:
            dest = Path(folder) / "ido5.3"
            with (patch.object(setup, "TOOLS", Path(folder)), patch.object(setup, "IDO", dest),
                  patch.dict(os.environ, SOTE_CC=""), patch.object(setup, "host", return_value="windows"),
                  patch.object(setup, "urlopen", return_value=BytesIO(b"wrong archive")),
                  redirect_stdout(StringIO()), self.assertRaisesRegex(ValueError, "archive digest")):
                setup.compiler()
            self.assertFalse(dest.exists())

    def test_metadata_alone_does_not_skip_repair(self):
        with tempfile.TemporaryDirectory() as folder:
            dest = Path(folder) / "python"
            (dest / "rabbitizer").mkdir(parents=True)
            for spec in setup.REQUIREMENTS.read_text(encoding="ascii").splitlines():
                name, version = spec.split("==")
                meta = dest / f"{name}-{version}.dist-info"
                meta.mkdir()
                (meta / "METADATA").write_text(f"Metadata-Version: 2.1\nName: {name}\nVersion: {version}\n\n")

            run = subprocess.run
            installs = []

            def offline(cmd, **kwargs):
                if cmd[1:3] != ["-m", "pip"]:
                    return run(cmd, **kwargs)
                installs.append(cmd)
                # The simulated repair leaves the packages unusable.
                return subprocess.CompletedProcess(cmd, 0)

            with (patch.object(setup, "TOOLS", Path(folder)), patch.object(subprocess, "run", offline),
                  redirect_stdout(StringIO()), redirect_stderr(StringIO()) as errors,
                  self.assertRaisesRegex(ValueError, "toolchain/python")):
                setup.packages()
            self.assertEqual(len(installs), 1)
            self.assertIn(str(dest), installs[0])
            self.assertIn("rabbitizer", errors.getvalue())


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


@dataclass(frozen=True)
class Procedure:
    symbol: str
    address: int
    size: int


class ModLayoutTests(unittest.TestCase):
    def test_shorter_function_and_reordered_functions_follow_compiler(self):
        original = [Procedure("a", rom.MAIN, 16), Procedure("b", rom.MAIN + 16, 8)]
        for sizes, expected in (
            ({"a": (0, 8), "b": (8, 8)}, [("a", 0), ("b", 8)]),
            ({"a": (8, 12), "b": (0, 8)}, [("b", 0), ("a", 8)]),
        ):
            result = mod_layout._procedures("a.c", original, sizes)
            self.assertEqual([(i.symbol, i.address - rom.MAIN) for i in result], expected)
        self.assertEqual(original[1].address, rom.MAIN + 16)

    def test_invalid_symbols_offsets_and_lengths_fail(self):
        group = [Procedure("f", rom.MAIN, 8)]
        for sizes in ({}, {"x": (0, 8)}, {"f": (0, 8), "g": (8, 8)},
                      {"f": (4, 8)}, {"f": (0, 6)}, {"f": (0, 0)}):
            with self.subTest(sizes=sizes), self.assertRaises(ValueError):
                mod_layout._procedures("a.c", group, sizes)

    def fit(self, units, limit):
        groups = [(p, [Procedure(p, rom.MAIN + offset, size)]) for p, offset, size in units]
        result = mod_layout._fit(groups, rom.MAIN, rom.MAIN + limit)
        return [(p, at - rom.MAIN, n) for p, _, at, n in result]

    def test_growth_can_use_space_before_or_after(self):
        self.assertEqual(self.fit([("a.c", 0, 20), ("b.c", 16, 8)], 48),
                         [("a.c", 0, 20), ("b.c", 32, 8)])
        self.assertEqual(self.fit([("a.c", 0, 8), ("b.c", 32, 20)], 48),
                         [("a.c", 0, 8), ("b.c", 16, 20)])

    def test_compact_only_when_necessary_and_keep_assembly_aligned(self):
        units = [("a.c", 0, 20), ("b.c", 16, 12), ("c.s", 32, 8)]
        self.assertEqual(self.fit(units, 48), [("a.c", 0, 20), ("b.c", 20, 12), ("c.s", 32, 8)])
        with self.assertRaisesRegex(ValueError, "main code exceeds its 32-byte region in RAM"):
            self.fit([("a.c", 0, 20), ("b.s", 16, 8)], 32)
        with self.assertRaisesRegex(ValueError, "region in RAM by 4 bytes after alignment"):
            self.fit([("a.c", 0, 20), ("b.c", 16, 16)], 32)

    def test_code_sizes_separate_loader_from_main_and_count_gaps(self):
        files = {"first.s": [Procedure("a", rom.BOOT, 20)],
                 "second.c": [Procedure("b", rom.MAIN, 12), Procedure("c", rom.MAIN + 12, 4)]}
        with redirect_stdout(StringIO()) as output:
            mod_layout.report_space(files)
        loader, main = output.getvalue().splitlines()
        self.assertIn("Loader instructions use 20 of 3,696", loader)
        self.assertIn("Main instructions use 16 of 839,712", main)
        self.assertIn("839,696 bytes include alignment", main)


class CartridgeTests(unittest.TestCase):
    def setUp(self):
        self.slot = cartridge.NEXT_OFFSET - cartridge.MAIN_OFFSET
        self.assets = cartridge.Inputs(bytes(cartridge.HEADER_SIZE), {},
                                       bytes(cartridge.CART_SIZE - cartridge.NEXT_OFFSET))
        self.program = bytes(rom.MAIN_END - rom.BOOT)

    def build(self, block, decoded):
        with (patch.object(cartridge, "program", return_value=self.program),
              patch.object(cartridge, "compress", return_value=block),
              patch.object(rom, "run_loader", return_value=decoded),
              patch.object(cartridge, "update_checksum", side_effect=lambda data: data),
              redirect_stdout(StringIO())):
            return cartridge.assemble(None, {}, self.assets, mod=True, main_entry=rom.MAIN)

    def test_refuse_overflow_and_failed_decode(self):
        with self.assertRaisesRegex(ValueError, "exceeds the packed PAL slot by 1"):
            self.build(bytes(self.slot + 1), b"")
        with self.assertRaisesRegex(ValueError, "compiled loader"):
            self.build(b"packed", b"wrong")

    def layout(self):
        def table(name):
            with (rom.ROOT / "docs" / (name + ".tsv")).open(encoding="utf-8", newline="") as stream:
                return list(csv.DictReader(stream, delimiter="\t"))

        items = [SimpleNamespace(address=int(r["vram"], 16), size=int(r["size"])) for r in table("items")]
        sections = {(r["file"], r["section"]): (int(r["vram"], 16), int(r["size"])) for r in table("sections")}
        return cartridge.plan(items, sections, table("rom-inputs"))

    def test_right_length_alone_is_insufficient_for_cached_inputs(self):
        layout = self.layout()
        size = len(self.assets.prefix) + sum(n for _, n in layout.external) + len(self.assets.suffix)
        self.assertEqual(size, 12119027)
        with self.assertRaisesRegex(ValueError, "external inputs differ"):
            cartridge.inputs(layout, bytes(size))

    def test_each_private_range_is_required_in_both_modes(self):
        layout = self.layout()
        linked = {addr: bytes(size) for addr, size in layout.linked}
        data = {addr: bytes(size) for addr, size in layout.external}
        self.assertEqual((len(data), sum(map(len, data.values()))), (27, 73539))
        for mod in (False, True):
            for missing in data:
                remaining = {addr: content for addr, content in data.items() if addr != missing}
                inputs = cartridge.Inputs(self.assets.prefix, remaining, self.assets.suffix)
                with self.subTest(mod=mod, missing=hex(missing)):
                    with self.assertRaisesRegex(ValueError, f"external range at {missing:08X}"):
                        cartridge.assemble(layout, linked, inputs, mod=mod)
            for prefix, suffix in ((b"", self.assets.suffix), (self.assets.prefix, b"")):
                with self.assertRaisesRegex(ValueError, "incorrect external cartridge extent"):
                    cartridge.assemble(layout, linked, cartridge.Inputs(prefix, data, suffix), mod=mod)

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
