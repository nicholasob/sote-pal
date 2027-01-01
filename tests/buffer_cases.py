"""Check the common yield storage independently of its two task descriptors."""
from io import BytesIO
from pathlib import Path
import tempfile

from quotes import named
from rom import ROOT, BUILD
from variables import ELFFile


def exercise(check, tool, sections):
    file = "src/yield_buffers.c"
    # The header states the sizes too. Without it, an altered size reaches the check instead of a compiler message.
    source = (ROOT / file).read_text().replace('#include "os/task.h"\n', "")
    cases = (
        ("D_80194720[0xC00]", "D_80194720[0xBFC]", "missing or wrong-sized buffer"),
        ("D_80195320[0x400]", "D_80195320[0x3F8], D_80195718[8]", "missing or wrong-sized buffer"),
        ("D_80194720", "D_80194728", "missing or wrong-sized buffer"),
        ("unsigned char D_80194720", "static unsigned char D_80194720", "missing or wrong-sized buffer"),
        ("unsigned char D_80195320[0x400];", "", "invalid buffer object"),
        ("unsigned char D_80195320[0x400];", "unsigned char D_80195320[0x400];\nint other = 1;",
         "unexpected .data"),
        ("unsigned char D_80195320[0x400];", "unsigned char D_80195320[0x400];\nvoid other(void) {}",
         "unexpected .text"),
    )
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        draft = Path(folder, "yield_buffers.c")
        for old, new, diagnostic in cases:
            old, new = named(old), named(new)
            if source.count(old) != 1:
                raise ValueError(f"stale buffer test for {old}")
            draft.write_text(source.replace(old, new), newline="\n")
            data = check.compile_file(draft, file, tool)
            try:
                check.check_buffers(file, ELFFile(BytesIO(data)), sections)
            except ValueError as exc:
                if diagnostic not in str(exc):
                    raise
            else:
                raise ValueError(f"accepted altered yield buffer: {new}")
    return len(cases)
