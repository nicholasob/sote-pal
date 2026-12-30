"""Export original instructions, direct call sites and string candidates locally."""
import csv
from collections import defaultdict
import re
from struct import iter_unpack

from rom import BOOT, BUILD, CODE_END, MAIN, ROOT, image, output_path
import rabbitizer


def disasm(pc, word):
    return rabbitizer.Instruction(word, pc).disassemble()


def export():
    memory = image()
    output_path(BUILD / "pal.bin").write_bytes(memory)
    out = BUILD / "export"
    (out / "asm").mkdir(parents=True, exist_ok=True)
    with (ROOT / "docs/items.tsv").open() as f:
        rows = list(csv.DictReader(f, delimiter="\t"))
    starts = {int(row["vram"], 16): row["id"] for row in rows}
    callers = defaultdict(list)
    for row in rows:
        pc = int(row["vram"], 16)
        raw = memory[pc - BOOT:pc - BOOT + int(row["size"])]
        lines = []
        for word, in iter_unpack(">I", raw):
            if word >> 26 == 3:
                dest = (word & 0x03FFFFFF) << 2 | ((pc + 4) & 0xF0000000)
                callers[dest].append(f"{row['id']}+0x{pc - int(row['vram'], 16):X}")
            lines.append(f"{pc:08X}  {word:08X}  {disasm(pc, word)}\n")
            pc += 4
        output_path(out / "asm" / (row["id"] + ".s")).write_text("".join(lines))
    with output_path(out / "functions.tsv").open("w") as f:
        f.write("id\tstart\tend_exclusive\tdirect_callers\n")
        for row in rows:
            address = int(row["vram"], 16)
            end = address + int(row["size"])
            f.write(f"{row['id']}\t{address:08X}\t{end:08X}\t{','.join(callers.get(address, []))}\n")
    with output_path(out / "strings.tsv").open("w") as f:
        f.write("vram\tascii\n")
        for lo, hi in [(0x80001270, MAIN), (CODE_END, BOOT + len(memory))]:
            for hit in re.finditer(rb"[ -~]{4,}(?=\0)", memory[lo - BOOT:hi - BOOT]):
                f.write(f"{lo + hit.start():08X}\t{hit.group().decode('ascii')}\n")
    print(f"{len(rows)} ranges, {sum(map(len, callers.values()))} JAL sites, "
          f"{len(callers)} unique targets, {len(callers.keys() - starts.keys())} outside index")


if __name__ == "__main__":
    export()
