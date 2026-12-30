"""Share only IDO's unchanged inputs for a single control run."""
from contextlib import chdir
from functools import lru_cache
from hashlib import sha256
from io import BytesIO
import os
from pathlib import Path
import tempfile
from unittest.mock import patch

from elftools.elf.elffile import ELFFile
from ido_linker import linker_path, link_objects

import assembly
from rom import BUILD, ROOT


def snapshot(root):
    # Include headers even if a different C file is the only one checked again.
    return {p: (p.stat().st_mtime_ns, sha256(p.read_bytes()).digest())
            for p in (root / "src").rglob("*") if p.is_file()}


class Originals:
    """The object and listing always come from the same compiler invocation.

    Each entry holds raw compiler output. Selection, relocation, PAL comparison
    and emulation still run independently for every example.
    """
    def __init__(self, check, tool, root=ROOT):
        self.check = check
        self.root = root
        self.tool = tool[0], tool[1].copy()
        self.inputs = snapshot(root)
        self.build = lru_cache(maxsize=None)(self._build)

    def _build(self, file, flags):
        source = self.root / file
        if file.endswith(".s"):
            return assembly.assemble(self.check, source, self.tool), None
        return self.check.compile_file(source, file, self.tool, listing=True)

    def get(self, source, file, tool):
        if (tool != self.tool or source != self.root / file or source not in self.inputs
                or source.resolve() != source):
            return None
        if sha256(source.read_bytes()).digest() != self.inputs[source][1]:
            raise ValueError(f"source changed during controls: {file}")
        flags = () if file.endswith(".s") else tuple(self.check.compiler_flags(file))
        return self.build(file, flags)

    def finish(self):
        if snapshot(self.root) != self.inputs:
            raise ValueError("sources or headers changed during controls")
        stats = self.build.cache_info()
        print(f"Used {stats.misses} original objects, reused them {stats.hits} times within this run")


def tool_paths(check, tool, root):
    """Assembly must be repeatable even when the caller changes directory."""
    # The thread pools have finished before these controls change directory.
    source = ROOT / "src/os/asm/count.s"
    first = assembly.assemble(check, source, tool)
    with chdir(root):
        body = assembly.assemble(check, source, tool)
        if body != first:
            raise ValueError("assembly object changed between builds")
        linked = link_objects(check, tool, [body])
        if linked.get_section_by_name(".text").data() != ELFFile(BytesIO(body)).get_section_by_name(".text").data():
            raise ValueError("assembly changed when linked outside the repository")
    try:
        linker_path((root / tool[0].name, {}))
    except ValueError as exc:
        if "missing IDO linker" not in str(exc):
            raise
    else:
        raise ValueError("accepted a missing linker")
    if os.name != "nt":
        return 1

    # These are lookup fixtures. None is ever executed or loaded.
    driver = root / "toolchain/ido5.3/cc.exe"
    driver.parent.mkdir(parents=True)
    driver.touch()
    usr = root / "Program Files/Git/usr/bin"
    usr.mkdir(parents=True)
    dll = usr / "msys-2.0.dll"
    dll.touch()
    env = {"PROGRAMFILES": str(root / "Program Files"), "SOTE_CC": ""}
    with patch.object(check, "ROOT", root), patch("shutil.which", return_value=str(root / "shim/git.exe")):
        with patch.dict(os.environ, env, clear=True):
            cc, found = check.compiler()
        if cc != driver or found["PATH"] != str(usr):
            raise ValueError("missed the default compiler or Git with no PATH")
        env = {"PROGRAMFILES": str(root), "PATH": os.pathsep.join(map(str, (root / "shim", usr)))}
        if check.msys_bin(env) != usr:
            raise ValueError("missed the runtime after a Git launcher")
        dll.unlink()
        try:
            check.msys_bin(env)
        except ValueError as exc:
            if "msys-2.0.dll" not in str(exc):
                raise
        else:
            raise ValueError("accepted a missing MSYS runtime")
    return 2


def exercise(check, tool):
    """Prove that a changed source, header or input path cannot reuse a good result."""
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        root = Path(folder).resolve()
        errors = tool_paths(check, tool, root)
        src = root / "src"
        src.mkdir()
        h = src / "number.h"
        h.write_text("#define N 8\n")
        file = "src/number.c"
        source = root / file
        source.write_text('#include "number.h"\nint number(void) { return N; }\n')
        draft = root / "number.c"
        draft.write_text("int number(void) { return 9; }\n")
        with patch.object(check, "run_compiler", wraps=check.run_compiler) as run:
            if not check.preprocess(source, "src/audio/number.c", tool) or not run.called:
                raise ValueError("preprocessor bypassed the compiler working directory")
        objects = Originals(check, tool, root)
        first = objects.get(source, file, tool)
        if not first or not all(first) or first is not objects.get(source, file, tool):
            raise ValueError("original IDO object or listing missing")
        other = tool[0], dict(tool[1], OTHER_TOOL_ENV="yes")
        if (objects.get(draft, file, tool) is not None
                or objects.get(source, file, other) is not None
                or objects.get(source, "src/other.c", tool) is not None):
            raise ValueError("shared an object across inputs")
        h.write_text("#define N 9\n")
        try:
            objects.finish()
        except ValueError as exc:
            if "headers changed" not in str(exc):
                raise
        else:
            raise ValueError("missed a changed header")
        source.write_text(draft.read_text())
        try:
            objects.get(source, file, tool)
        except ValueError as exc:
            if "source changed" not in str(exc):
                raise
        else:
            raise ValueError("missed a changed source")
    return errors + 5
