# Evidence for the PAL build

Run commands from the repository root after [setup](../README.md#setup). Some observations come from one-off local experiments. The reproducible checks and their limits are described in [Verification](verification.md).

## Input and address map

`python tools/rom.py` checks the entire big-endian European ROM and decodes the main image into `build/main.bin`. It also writes `build/pal.bin`, a contiguous view of the loader followed by that image. The end of each range below is exclusive.

| What | ROM offsets | CPU addresses |
|---|---|---|
| Startup code, tables and state | `0x1000..0x2A40` | `0x80000400..0x80001E40` |
| Packed main program | `0x2A40..0x84350` | copied to `0x80300000` |
| Unpacked main program | no direct file offset | `0x80001E40..0x800EFD00` |

Read the title, game code, revision and size word directly. The second command shows the entry instructions, loader header and first words after the last CPU range.

```powershell
python -c "import sys; sys.path.insert(0,'tools'); import rom; b=rom.original(); print(b[32:52],b[59:63],b[63],b[0x2a40:0x2a44].hex())"
python -c "from pathlib import Path; b=Path('build/pal.bin').read_bytes(); print(b[:20].hex(' ',4),b[0xe70:0xe80].hex(' ',4),b[0xcea60:0xcea70].hex(' ',4))"
```

* Header title `Shadow of the Empire`, code `NSWP`, revision 0. See the [README](../README.md) for the size and SHA-256 of the ROM.
* The entry stub jumps to `0x800010C0` with stack pointer `0x80114A10`. At ROM `0x1E70` the `Ogre` header has a nonzero halfword at +6 and the two file offsets at +8 and +12. See `build/export/asm/func_800010C0.s` after `python tools/export.py`.
* The loader subtracts `0xC00` and sets bit 31 to locate the packed input in RAM. The JAL at `0x80001190` calls `0x80000DA0`. Its return address is `0x80001198`. Later, `0x80001250` calls `0x80019120`.
* The packed stream starts with `0x000EDEC0`. The decoder returns the address after 974,528 bytes, SHA-256 `7007a544dc93b27294830b057a2796097e0076f34f4d3e8a2b3fbe77a73857ab`. See `tools/rom.py` for the bounded emulator setup. It stops at the return address.
* `python tools/check.py --decode` runs an independent copy of the experiment with four rebuilt functions, both compiled distance tables and the original packed stream. It validates the returned pointer and full output digest. It does not execute `loadMain`, the game, or the separate `decodeLzss` routine. This one input cannot establish behaviour on all streams.

### Loader distance codes

The eight workspace pointers at `0x80001BE4..0x80001C03` start at zero.
The stores from `0x80000DB0` to `0x80000E28` set them from the packed input address.
The decoder prepares the prefix lengths at `0x80000E88` and the high bits at
`0x80000EAC`. The two unsigned byte tables start at `0x80001D04` and
`0x80001C04`, respectively. The 564-byte map ends just before `0x80001E04`.
**guess:** the split at `0x80000630` separates the Huffman routines and main
loader from the earlier LZSS routine. Their original source files are unknown.

The first eight input bits select a prefix. For high values 0, 1–3, 4–11, 12–23,
24–47 and 48–63, the respective lengths are 3, 4, 5, 6, 7 and 8 bits. Each prefix
occupies `2^(8-length)` consecutive entries. The decoder takes another
`length - 2` bits to complete the low six bits of the distance. See
`READ_DISTANCE` in `src/boot_main.c` and the masks at `0x8000104C` and
`0x8000105C`.

`python tools/check.py --startup` uses the compiled tables in the C run.
It masks the loader region of a private input copy except for the ten header
bytes at ROM `0x1E76..0x1E7F`. The synthetic test generates a single match
per fresh tree and checks all 4,096 distance codes on both implementations.
At distances 0 through 4,035 the source begins `distance + 1` bytes before
the current output. At 4,036 through 4,095 it starts `4095 - distance` bytes
ahead, including the output address itself. These are instruction-level
results with prefilled memory. They do not establish which codes shipped
streams use.

## Which bytes count

**These notes use address forms.** Look up `func_XXXXXXXX` in `docs/items.tsv` and `D_XXXXXXXX` in `docs/variables.tsv` for the names in the source.

**`docs/items.tsv` is the only source of function boundaries.** The range is `[vram, vram + size)`. IDs remain the same when a C symbol changes. The exports and Ghidra ranges follow this table. Corrections need evidence at the affected addresses.

The initial table has seven loader routines from `0x80000450` through the delay slot at `0x80001264`. Their starts follow entry points and call targets in the loader. There are 1,172 main-image candidates. The last routine starts at `0x800CEDD0` and returns at `0x800CEE4C`, with a delay slot at `0x800CEE50`. Inspect the last lines of the corresponding assembly exports. At `0x800CEE60` the words include a jump outside the CPU image. **guess:** this begins RSP microcode.

The original main-image pass used spimdisasm 1.43.0 and Rabbitizer 1.16.2. These are provenance details for the initial split. Only Rabbitizer is needed by the checker. To investigate a proposed boundary with spimdisasm installed, use a scratch directory.

```powershell
python -m spimdisasm singleFileDisasm build/main.bin build/review/asm --end 0xcd020 --vram 0x80001e40 --compiler IDO --function-info build/review/functions.csv
```

We counted the consecutive words between `glabel` and its `endlabel`. The CSV sizes can include padding. All gaps between those ranges and up to `0x800CEE60` contained only zeros, totalling 1,240 bytes. Check the gaps against the decoded image from the repository root.

```powershell
python -c "import csv,pathlib; b=pathlib.Path('build/main.bin').read_bytes(); r=[(int(x['vram'],16)-0x80001e40,int(x['size'])) for x in csv.DictReader(open('docs/items.tsv'),delimiter='\t') if int(x['vram'],16)>=0x80001e40]; gaps=[b[a+n:z] for (a,n),(z,_) in zip(r,r[1:]+[(0xcd020,0)])]; print(len(r),sum(map(len,gaps)),any(map(any,gaps)))"
```

`python tools/export.py` finds 9,423 direct JAL sites, 914 distinct targets and zero targets outside the initial list. Indirect calls can reach other entries. `build/export/strings.tsv` reports printable ASCII runs of at least four characters followed by NUL in the two searched data ranges. These include coincidental matches.

The 842,080 indexed CPU bytes include possible libraries. They exclude the entry stub, alignment, data, RSP code and any separately loaded segments. Percentages based on this list describe that list alone. **guess:** semantic names, source files, types, and some function boundaries. Treat the raw address and instructions as evidence. Ghidra's inferred C can miss return values, as in [the worked example](example.md).

## Recompilation

The [Windows IDO 5.3 recompilation v1.5](https://github.com/decompals/ido-static-recomp/releases/tag/v1.5) reproduces the first set of matches with `-non_shared -G 0 -mips2 -O2 -Wab,-r4300_mul -c`. See `FLAGS` in `tools/check.py`. **guess:** the original compiler build and project-wide settings. One working command cannot identify every historical flag.

The [compiler profiles](../README.md) are selected once per indexed file before comparison. Most OS files use `-O1`. The Controller Pak file and block routines require MIPS I load delays. Audio uses `-O3` for interprocedural optimization. The original source boundaries remain a guess.

| Unit | Evidence from the two builds |
|---|---|
| `src/os/queue.c` | `0x800BE940` forms the same address twice. IDO at `-O1` produces the original 44 bytes. At `-O2` the common address is computed once and the result is 36 bytes. |
| `src/os/vi_swap_buffer.c` | The three functions match at `-O1`. At `-O2` each loses one word. See the stack slots in `func_800C3520.s` and `func_800C3560.s`. |
| `src/os/events.c` | 104 bytes match at `-O1`. At `-O2` IDO emits 84 bytes. See the local pointer stored at `0x800C0984`. |
| `src/os/si_access.c` | Both optimization levels reproduce all six functions. The paired groups start at `0x800CA810` and `0x800CB110`. Each creates a one-element message queue. |
| `src/audio/heap.c`, `globals.c`, `heap_init.c` | Six exact matches at `-O2`. All six differ at `-O1`. `func_800BE880` and `func_800BE8B0` remove and insert doubly linked nodes. |

Use `python tools/check.py --show func_800BE940` or the other IDs to inspect the selected builds. For comparison, compile the same translation unit under `build/` with each set of flags and examine its ELF symbols and text. Do not select the better of two outputs during checking.

The loader recovered in `src/boot.c` and `src/boot_main.c` benefits from putting the two initializers of the shift loop in a single `for` statement (`0x80000948`), scoping the refill byte inside the macro (`0x80000EE8`), and forming the source address in a single expression (`0x800010D8`). The direct call list also shows a caller of `decodeHuffmanLzss` at `func_8001B2E8+0x5C`.

* `python tools/check.py --show vec2Length` shows a NOP at `0x8000EEAC` between two single-precision multiplies. Removing `-Wab,-r4300_mul` in the initial comparison produced 48 bytes instead of 52.
* `python tools/check.py --show vec3Cross` shows 136 bytes. Using arrays for the temporary vector in `src/geometry.c` preserved the stack accesses. A struct version promoted components and emitted 116 bytes.
* `python tools/check.py --show sqrtf` shows the two instructions obtained by declaring `sqrtf` intrinsic in `src/math/sqrt.c`.
* `docs/sections.tsv` records the literal ranges. The first loads in `func_8000EA00.s` use `0x800F0000 - 0x5EC0` and `0x800F0000 - 0x5EB8`. The first load in `func_8000EECC.s` after JAL uses `0x800F0000 - 0x5E50`. The signed low half matters when resolving HI16 and LO16. The checker validates the bytes of mapped literals referenced by each function.
* Indexed calls resolve through the symbol column or address IDs. An undefined `D_80xxxxxx` data symbol gives an address in the supported RAM range. A declaration alone cannot prove the object's type or contents. The compiler's instruction order, registers, delay slots and function sizes all count. Unsupported relocations leave an item open.
* IDO can omit a static function from the ELF symbol table. The checker uses each file descriptor in `.mdebug`, including for declarations in headers. See `tests/static_call.c` for a nonzero section offset and `tests/header_call.c` for a second file descriptor. IDO can discard an unused static body and emit an empty return. A reference from unmapped data or an extra function cannot verify an empty helper. See `tests/dead_static.c`, `tests/static_pointer.c` and `tests/unused_holder.c`.
* A mapped literal must be defined in its own object. See `tests/named_literal.c` for valid definitions and `tests/extern_literal.c` for a declaration that omits the literal.
* For `src/geometry.c`, the double loads at `0x80010698`, `0x80010730` and `0x80010808` read three copies of 0.001 from `0x800EA1B8` onward. The single loads at `0x80010CB0` and `0x80010D14` read 0.999f and -0.999f at `0x800EA1D0` and `0x800EA1D4` in the range assigned to `src/geometry.c`. In `func_800BEC58.s` the double load at `0x800BEC6C` addresses 1000000.0 at `0x800EEDF0`. Verify with the following command.

```powershell
python -c "from pathlib import Path; import struct; b=Path('build/pal.bin').read_bytes(); print(struct.unpack_from('>3d2f',b,0xea1b8-0x400),struct.unpack_from('>d',b,0xeedf0-0x400))"
```

Use `python tools/check.py --controls` to exercise the known good and bad inputs in `tests/`. The geometry exercise loads the compiled routines into simulated MIPS memory and tests them together, including in-place operations. No hardware timing, game integration or complete ROM layout is inferred from this.

## Object layout

* `func_80011304.s` passes the address at +0x14 to `func_800109E8` and sets bits 0 and 1 in the halfword at +2. `func_8001134C.s` writes translation at +0x38 through +0x40 and sets the same bits. `func_80011378.s` stores three floats per row. See `src/object.h` for the partial layout. **guess:** the flag meanings.
* `func_80003D5C.s` tests the type for 0x3064 and masks with 0x4000 before the child loop. `func_80011508.s` checks for a null node before indexing the pointer at +0x10. The count comes from +0x0C. The suggested node and mesh names are reconstructions.
* `func_80004340.s` calls `func_80011574` and performs float comparisons. `func_800039A8.s` calls the count, type, strip and array accessors. The load at `0x80011550` reads a pointer at `0x8013E500`. **guess:** the pointed-to array contains vertex data.
* `func_80011990.s` loads -6000.0f at `0x800119A8`. `func_80011CC0.s` loads 0.3 and 1.2f at `0x80011CF8` and `0x80011D30`. Verify the respective pools from the image with the command below.

```powershell
python -c "from pathlib import Path; import struct; b=Path('build/pal.bin').read_bytes(); print(struct.unpack_from('>f',b,0xea1e0-0x400),struct.unpack_from('>df',b,0xea1f0-0x400))"
```

## File profiles and storage

* `func_800C2A20.s` has a load at `0x800C2B24`, a delay at `0x800C2B28` and the dependent branch at `0x800C2B2C`. `func_800CC33C.s` has the same gap at `0x800CC3F4`. With `-O2 -mips1` the Pak files and the PFS block operations retain the delays. The small routines `800CC670` and `800CC720` use stack slots and match at `-O1 -mips2`. On `-O2 -mips1` those two yield 372 and 156 bytes instead of 176 and 208. See `tools/check.py` and `tests/controls.py`.
* `func_800C97BC.s` and `func_800CECD0.s` use branch-likely at `0x800C97D4` and `0x800CED50`. All five functions in `src/libc/string.c` and `src/libc/divide.c` match under either `-O2 -mips2` or `-O3 -mips2`. The earlier optimization level is sufficient.
* The IDO audio bank object contains three eight-byte local returns. To distinguish inlining from unused code, the checker uses a second compilation at `-O2` to look for real static bodies and direct calls. For `func_800BFA60` the chain leads through `func_800BFA68` to `func_800BFA70`. `func_800BFB5C` leads to `func_800BFB64`. Only `-O3` supplies the bytes for matching. All enclosing callers must match, even for an individual check. Run `python tools/check.py --controls` to exercise missing and perturbed calls. **guess:** this reconstructs the original inlining decisions. A matching return cannot establish the helper's original source.
* The scheduler at `0x80013788` computes microseconds using the 64-bit counter rate at `0x800E90F0`. The helpers `__ll_mul` and `__ull_div` contain `dmultu` at `0x800C0550` and `ddivu` at `0x800C0450`. `__ll_div` uses `ddiv` at `0x800C04F4`. The `.data` map of `src/scheduler.c` covers 72 bytes from `0x800D3E80`. The first, eighth and ninth words are one. The queue and message array start at `0x801145C0` and `0x801145D8`.
* `func_800C1650.s` and `func_800C1A20.s` use the VI and PI managers at `0x800E91C0` and `0x800E91E0`. Each 24-byte manager starts at zero. Eight bytes of alignment follow each one. The VI thread begins at `0x801957F0`, its stack at `0x801959A0` and its queue at `0x801969A0`. The halfword store at `0x800C1804` targets `0x801969FC`. `func_800CACE0.s` stores the two halves of the counter starting at `0x80197CE0` using one high half.
* `func_80014124.s` loads and sets a word at `0x800D4014`. A function-local initialized static reproduces the separate address calculations. Only that word is mapped here. The original boundary of the full section is unknown. The checker compares mapped initialized bytes, confirms emitted end padding is zero and validates the virtual addresses of named definitions. For `.bss` it checks section kind, extent and object addresses. The ROM has no BSS payload to compare.
* `func_800C00A0.s` and `func_800C0210.s` use `addiu` to take coefficient addresses at `0x800C015C` and `0x800C0244`. The checker verifies all 68 bytes of each indirectly addressed table and its following constants. The NaN at `0x800EF1A0` is defined in `src/math/nan.c`. Reproduce the values with the command below.

```powershell
python -c "from pathlib import Path; import struct; b=Path('build/pal.bin').read_bytes(); print(struct.unpack_from('>Q',b,0xe90f0-0x400),struct.unpack_from('>20I',b,0xd3e80-0x400)); print(b[0xe91c0-0x400:0xe9200-0x400].hex()); print([struct.unpack_from('>8df',b,p-0x400) for p in (0xeee40,0xeee90)],b[0xef1a0-0x400:0xef1a4-0x400].hex())"
```

## Startup and dispatch tests

* `python tools/check.py --startup` checks the PAL entry at `0x80000400` and the recompiled loader at `0x800010C0` separately. Both start with stack pointer `0x80114A10`. The test compares the temporary copy at `0x80300000`, checks the digest of all 974,528 output bytes and verifies the next 4,194,304 bytes are zero. The following 64 bytes must stay untouched. At the handoff the PC is `0x80019120`, RA is `0x80001258` and SP is `0x801149E0`. The clear extends beyond the first 4 MiB of linear memory. This is a property of the addresses used in the test, with no inference about hardware mirroring. The same command checks a raw copy and an overlapping LZSS back-reference with synthetic input.
* `docs/switches.tsv` lists 101 bounded switches in 76 functions, with 1,246 table entries. For example, `func_800BF3DC.s` bounds the index at `0x800BF454` and loads from `0x800EEE08` at `0x800BF46C`. `func_800C6A90.s` uses `0x800C6A98`, `0x800C6AB4` and table `0x800EEF80`. Both have nine entries. The checker validates the recorded bounds, loads and local targets. It relocates each compiled target relative to the owning function. Tables can be adjacent, as at `0x800EA0A0` and `0x800EA110` in `func_8000E054.s`. The indirect jump at `0x800C4EFC` lacks that bound and is outside this count.
* For an inferred inlined body the checker also replaces its body in a temporary variant. This must change the code or size of each enclosing matched caller. A helper returning an ignored value can leave a call at `-O2` and disappear at `-O3`. See the negative controls in `tests/controls.py`. These tests establish a contribution to code generation, without proving an original C spelling.
* `func_800268AC.s` stores the message kind at stack offset `0x20` and forms a pointer there in `$a1` at `0x800268EC`. It passes that pointer to `func_80026744` at `0x80026928`. The matching pointer declaration and the shared actor layout in `src/actor.h` are guesses. The generated stack store at `0x80018920` in `func_80018904.s` is present in the original, even though no read of that word follows. IDO retains it with a single-element array.

```powershell
python -c "import csv; a=list(csv.DictReader(open('docs/switches.tsv'),delimiter=chr(9)));print(len(a),len(set(r['id'] for r in a)),sum(int(t['words']) for t in a))"
```

## Shared records used during play

* `func_80006618.s` reads the bank endpoints at `0x80001280` and `0x80001284` and passes the word at `0x80001288` to `func_800BFB64` at `0x800066AC`. These words follow the main segment endpoints. `src/boot.h` holds this known prefix. Inspect the header with `python -c "import struct; print(struct.unpack_from('>4sHH5I',open('build/pal.bin','rb').read(),0x1270-0x400))"`.
* `func_800070A8.s` tests a word at offset eight in the requests at `0x801125A8`. `func_80006898.s` uses the same word at `0x800068E4` when deciding to fade a request. Its second channel array begins at `0x801124A8`. **guess:** this is a continuous sound refreshed by subsequent requests. IDO emits a leading double `0.01` in `src/sound_play.c` even though the first retained reference uses the second copy at `0x800E9FD8`.
* `func_80018EFC.s` scans the child array at `+0xBC` with a bound of `0x7F` and writes the next null pointer at `+0xC0` using the same index. `func_80019108.s` returns a pointer from `+0xBC`. The 128-entry declaration in `src/area.h` accounts for the terminator. `func_80019038.s` uses byte keys at `+0x18` and pointers at `+0x38`.
* Both direct callers of `func_8000C820` supply a position. The call at 0x8000C834 passes both the area and position through to `func_800BDE98`. At 0x800BDED8 that routine tests the area, then reads X and Y from the position at 0x800BDEE0 and 0x800BDEFC. Only the area needs to survive the call, hence the single save at 0x8000C838. In `func_800BD9B0` the loads at 0x800BD9C4 and 0x800BD9CC and stores at 0x800BDA5C and 0x800BDA6C establish a pair of writable signed halfwords. Also note the read of an uninitialized local at 0x8000C650 in `func_8000C570`.

## Level startup and controller input

* `docs/addresses.tsv` lists the instruction pair that supplies each absolute address. Nine addresses fall in the first 4 MiB of cached RAM and five fall outside it. At 0x800198E8 and 0x800198F8 the words form `0x007E75D0`. At 0x80019908 and 0x80019918 they form `0x007BD4E0`. `python tools/check.py 800197D8` checks all 448 bytes of the caller. The pairs for the other three bases outside that RAM range occur in `func_80019CF0.s`, `func_8001A0CC.s` and `func_8001A20C.s`. **guess:** these are segment origins used by the original linker.
* The four stores at 0x80019668..0x80019674 in `func_80019664.s` require no local variables. An empty variadic function matches all 28 bytes. `func_8001C2F0.s` reads the word at 0x800D5C1C at 0x8001C330 and rewrites it at 0x8001C3A4. The file-local mapping in `src/screen_size.c` reproduces both instructions. The counter at 0x800DDE70 in `src/asteroid.c` has loads at 0x800288AC and 0x80028960.
* `func_800145D4.s` expands a controller mask into 16 bytes at offset four of 0x80114668. The signed stick coordinates occupy the first two halfwords and the mask is also stored at +0x14. The no-controller branch clears another pair of coordinates at +0x18 and +0x1A. It reads a byte at 0x80114908 at 0x80014724 and writes it back at 0x80014778. IDO emits a 16-byte BSS section for that static byte, including alignment. Its surrounding padding is unproven. `func_80017B50.s` reads +5 and +0x11, both in the first record. These select mask bits 1 and 13.
* `python tools/check.py --controls` runs the compiled reader, controller command packers, reply parsers, access locks and message queues with simulated serial transfers and interrupt masking. `tests/controller.py` checks all single-bit masks, signed stick limits, controller selection, holding the previous state on read error, and the alternating input with no controller. Timing, contention and physical devices are outside the test.
* The stride in `func_80020080.s` is 0x11C80. `src/terrain.h` accounts for it with a 0x20-byte header and a 260 by 70 array of floats. The terrain count and pointer come from +0x1C and +0x20 of the loaded state in `func_800199E4.s`. In `func_80009A18.s` the frame is 0x50 bytes. Naming the inverse length, pitch and two double comparison limits reproduces the layout in `src/camera.c`. The source variable names and declaration order are guesses.
* `python tools/check.py 800C64C0 800C65EC` verifies both audio routines in one compilation of `src/audio/load_filter.c`. At `-O3` the local helper uses registers shared with its caller. Treating the two routines as separate units failed to reproduce this call.
* A pointer or indexed load can reach later constants in a pool. `tests/mixed_pool.c` returns a string next to a switch table owned by another function. `tests/pools.py` places the functions at separate addresses, then checks the string and all six relocated targets. Changing the string, omitting the mapping and changing a target must all be rejected.

## Sprites and resource streams

* The header at 0x80001270 has 32 ROM addresses from +0x40, 32 tagged sizes from +0xC0 and 64-byte names from +0x140. The high byte of a size selects the reader. The count loop at 0x80019950–0x80019984 reads until a zero word, including four words of the first name on this cartridge. It stores 36 at 0x8013E510. `tests/resources.py` checks the name addresses and both paths of this scan using the reconstructed `func_800197D8` and simulated event and video calls.
* `func_8001AF38` reads a leading flag bit for each token, most significant bit first. `func_8001B1B4` reads flag bytes, least significant bit first. Both read 12-bit window slots and four-bit lengths plus two. A zero slot ends the stream. `python tools/check.py --controls` exercises both rebuilt readers on empty, literal, overlapping and wrapping inputs. The 4,257-byte wrapping case is synthetic.
* The level field at +0x30 is the base of 16-byte display records in `func_80019DE4` and `func_8001A2F4`. The latter passes two further words to `func_8001A20C` at 0x8001A6E8 and 0x8001A6F0. The callee reads only the first four arguments. The sprite structure shared with drawing has a palette at +0x18 and a tile array at +0x24.

* In `func_800088A0.s`, 0x800088B0 copies the incoming `$a0` to `$s6`. It is still in `$a0` for the call at 0x800088D0. The sprite setup in `src/sprite_draw.h` takes that display list pointer. At 0x800090CC–0x800090DC the same caller sign extends the green and alpha arguments to `func_8000D914`. The stores at 0x8000D92C–0x8000D93C keep just the low byte of each of the four arguments.
* 0x80009024 in `func_800088A0.s` addresses the string at 0x800E9FF4. Compiling it with `func_80007870` puts the latter's float at the correct offset without padding. `python tools/check.py 80007870 800088A0` checks the combined 88-byte pool.
* The stores at 0x8001AEF8, 0x8001AF00 and 0x8001ADA8 address the first three words at 0x8018BD70 in `src/resource_load.c`. The history pointer at 0x8001AF74 in `func_8001AF38.s` is the source pointer minus 4096. The incremental reader at 0x8001B2E8 has its own persistent window. It reloads the start offset from 0x20(sp) at 0x8001B5B0, 0x8001B680, 0x8001B6DC, 0x8001B9CC, 0x8001BAA4 and 0x8001BAF4. A reference to the request start for these six end tests and a recursive seek with null output reproduce its 2,664 bytes. The local names and original expression remain guesses. Run `python tools/check.py --stream` for transfer, seek and window examples.

## Actor tables and rendering

* `func_80011DB4` copies an actor list and installs its routines. The later indirect calls in `func_80026090`, `func_80026150`, `func_800262FC` and `func_8002640C` use fields at +0x14, +0x18, +0x1C and +0x20. The common type in `src/actor.h` also holds the handler at +0x24.
* The two stores at 0x80025FF4 and 0x80025FF8 share one upper address for the counter at 0x8018D168. A different word at 0x8018D170 appears in `func_800276B0` at 0x800279C0. IDO rounds the section size to 16. For a shorter BSS map the checker requires a named symbol ending exactly at its boundary. `tests/controls.py` tries both a truncated counter and a definition past that boundary.
* The frame clock data in `src/frame_time.c` spans 0x80190060 through 0x8019008F. The game seeds the word at 0x80190084 on first use. A static local and an explicit negative return path reproduce the two stores at 0x800B97B0 and 0x800B97BC. The product at 0x800B9794 uses its low word. Using unsigned arithmetic for wrap and negation gives the same instructions.
* 0x800BB690/0x800BB694 and 0x800BB6D0/0x800BB6D4 form the same address twice. The former feeds a size calculation and the latter a code pointer. **guess:** the end of one microcode segment is also the start of the next. The two names in `docs/addresses.tsv` require separate instruction evidence.
* `python tools/check.py --controls` compiles a translation unit larger than 32 KiB. On Windows IDO 5.3, the temporary file needed by CFE at that size can fail under a read-only MSYS root. `run_compiler` provides a separate writable MSYS root per compiling thread and keeps objects and listings in fresh directories. This avoids launching the compiler twice for large inputs.

## Library formatting and relocation checks

* `python tools/check.py 800C8600 800C8E2C 800CDB50 800CDE50 800CE450 800CE530` checks the six formatting routines at `-O1 -mips2`. At `-O2` the integer conversion shrinks from 768 to 664 bytes, and the 224-byte function at 0x800CE450 shrinks to 184. The strings at 0x800E9DE0 and 0x800E9E04 are the two formatting pads. The digit alphabets start at 0x800E9EE0 and 0x800E9EF4. The checker verifies both sections and the 52 switch entries at 0x800EF0C4.
* The unsigned remainder at 0x800C03FC uses `ddivu` and `mfhi` at 0x800C0414 and 0x800C0424. IDO emits `__ull_rem` for unsigned long long remainder in `src/libc/print_int.c`.
* In `src/os/pi_manager.c` the IDO object reports a size of five for `D_800E91E0`. Stores access six consecutive words through +0x14 in `func_800C1A20`. The checker therefore bounds relocated offsets by the mapped section. `tests/relocations.py` checks the carry at a low half of 0x8000 and the full contents of a one-based table. `tests/inline_helpers.py` exercises inlining with K&R declarations, typedefs, a struct return, a local static and a header definition.

## Navigation, actors and the system clock

* `python tools/check.py 8003DB00 80040018 80049B5C 800324B0 8003284C 8003404C` compares the heading, waypoint, height and shot calculations. Local variable choices are guesses. The output rows in `func_8003DB00` and the lower and upper bounds in `func_80049B5C` can be named without changing the instructions. IDO still reserves stack space for those values. In `func_8003284C` the low angle and range are saved at stack offsets 0x48 and 0x44 and reused for the second random turn (0x800328E8 through 0x80032930).
* `func_80035214` loads a pointer at offset 0x60 and its area at another 0x60 (0x80035284 and 0x80035288). `func_80035910` follows both pointers at 0x80035984 and 0x8003598C and advances 0x110 bytes at 0x800359B4. Both functions and `func_80034B7C` use the same `Block` layout.
* `src/os/system_init.c` defines the counter rate. Its initial value at 0x800E90F0 is 62,500,000 and the two pairs of stores at 0x800C0844 and 0x800C0890 use one upper half per pair. `src/os/timer.h` declares this variable for the timer and scheduler conversions.

* The branches at 0x80051D00 and 0x80051D0C distinguish `load` (0x6C6F6164) from `slav` (0x736C6176). The former calls `func_80049DC4` and the latter calls `func_80049B5C`.
* In `func_80054070` the address pair at 0x80054074 and 0x8005408C points to three floats at 0x800DF840. `python tools/check.py 80054070` checks the initializer as well as the instructions.

## Camera and frame matrices

* `func_800BB4E0` writes four 16.16 matrices through the frame pointer at 0x800D5B8C. The projection is at +0, the view at +0x40, identity at +0x80 and the view times the projection at +0xC0. Follow the calls to `func_800BB1F0` at 0x800BB500, 0x800BB51C, 0x800BB538 and 0x800BB55C. `func_800BB848` loads the product and identity into the display list.
* `python tools/check.py 800199E4 8001F740 800BAA8C 800BB4E0 800BB588` checks the common layout in `src/view_setup.h`. The stars and point projection use the same parent and local transforms. The star field omits the camera translation.

## Menus and player controls

* `python tools/check.py 80036FFC 8003B95C` compares the page display and menu controls. The latter uses two strings of 14 spaces at 0x800EB984 and 0x800EB994. They lie between the other routine's strings and floating constants. Both functions compile in `src/menu.c` with one 640-byte pool and four static words at 0x800DE30C. The table loads at 0x8003A4C4 and 0x8003CA90 address 12 and 7 entries respectively.
* `func_800492F0` passes its local vector at 0x58(sp) and saves a probability at 0x54(sp) before calling the random number generator. Compare 0x80049440 and 0x80049A98. The three distance limits in the C are guesses. They let IDO account for the original frame without dummy storage.
* `src/bike.c` maps eleven floats at 0x800DE0B4, immediately after the HUD's static word. The velocity vectors start at zero and the outside pairs start at 1.0 and 0.1. **guess:** the two velocities belong to the front and rear of a bike.

## Particle and impact messages

* `func_80064ED4` copies its last three arguments to +0x68, +0x6C and +0x88 at 0x80064F90, 0x80064FD8 and 0x80064FE4. The call at 0x8004D158 passes 0x10, zero and the actor. The calls in `func_800666DC` pass on the option bits and owner. See `src/particle_spawn.h` for the common declarations. **guess:** the optional pointer at +0x6C is the area.
* `func_800586A8` reads the shot flags at +8 (0x800586FC), replaces the sender at +4 (0x80058748), and reads the part and strength at +0x18 and +0x14 (0x8005876C and 0x80058778). The senders in `func_800335C0` and `func_800470A8` also supply a direction pointer at +0x1C. **guess:** `src/actor_message.h` models this as a common prefix and a longer message.
* `func_800666DC` uses a local zero vector from 0x800E21F0. See the address at 0x800666E0 and 0x80066710 and the copy beginning at 0x80066714. Its 16-way table starts at 0x800EC9F0.

## Bosses, turrets and scenery

* At 0x8004677C the boss initialization writes 100.0f to the first health value at +0x4E0. The part pointers start at +0x514 (0x8005318C). Indices 6, 7 and 8 are loaded at 0x8004B304, 0x8004B34C and 0x8004A290. The step and time of the next shot are reset at 0x800538BC and 0x800538CC. **guess:** these fields in `src/boss.h` describe a common record for all six kinds.
* Mapping the vector at 0x8018EB28 in `src/boss.c` makes the loads at 0x8004AF30 and 0x8004AF34 share one high half. The stores at 0x8004E284 and 0x8004E28C do the same for the camera. The 0.04f load at 0x8004F9A0 uses 0x800EC09C, immediately following the constants for the preceding attack.
* The waypoint search takes its work arrays at 0x8018EB70 and 0x8018F278. The space between them is exactly 150 records of type `Step` from `src/waypoint.h`. The second array, `Nearest`, occupies 64 bytes up to the camera pointer at 0x8018F2B8. This array length and the grouping of the translation unit are guesses. The load at 0x8004F960 and stores at 0x8004F99C and 0x8004F9AC use the initially zero float at 0x800DF81C. Check the combined layout with `python tools/check.py 8004BAFC 8004CDC0 8004E2DC 8004F084 8004F858`.
* The turret checks the result of `func_8007ED74` at 0x8005AE24. Its callee reads a signed halfword at 0x8007EF84 and returns 1 at 0x8007F394. `python tools/check.py 80059F40 8005B148` also checks 60 initialized bytes starting at 0x800DFA20. The initial height at 0x800DFA34 is -30.0f.
* `src/prop.h` separates the flags of the actor (+6) from the prop flags (+0x68). Compare `func_8005B684` and `func_8000C820`. The level step code and its message handler share the dolly layout in `src/dolly.h`. The calls at offsets 0x4C and 0xB8 in `func_80061704` both reach `func_8005FEE8`.

## Save files and literal ordering

* The four pointers at 0x800D4004 point to default names 16 bytes apart, starting at 0x800EA498. IDO emits four `R_MIPS_32` relocations from `.data` to `.rodata` for the initializer in `src/save_and_input.c`. The name lookup in `func_80013F84` leads to the formatting call at 0x8001400C. The two 0.02 doubles in `func_80013C88` start at 0x800EA650. The intervening strings belong to `func_800147C4`. See the mapped ranges in `docs/sections.tsv` and the split-pool example in `tests/pools.py`.
* `python tools/check.py --controls` runs `tests/saves.py`. The active 512-byte record is at 0x8018D2C8, the last saved copy at 0x80114708. The first slot starts at +6, each slot spans 0x7A bytes. With only slot 3's inverse check byte damaged, the rebuilt load reads 64 blocks of eight bytes and rewrites blocks 46 and 47. The test simulates the SI transfers, timer, queue receives, lock, hardware counter and audio status. The four default option bytes 1, 1, 0, 0 at 0x800D3FC4 come from the compiled save unit.
* At 0x8007F348 through 0x8007F350 the missile routine loads a halfword at +6, compares it to zero and masks the Boolean result with 4. The condition in `src/missile.c` keeps that order.

## Player movement and camera

* `func_8006A494` uses two static floats in `src/human.c`. The references at 0x8006A7D0 and 0x8006A4F8 resolve to 0x800E28A4 and 0x800E28A8. Both start at zero. `python tools/check.py 8006A494` checks the eight bytes and the 1,528 bytes of code.
* `func_80069F98` may write through its second argument. At 0x8006A06C it reloads that pointer as the destination of `vec3Copy` at 0x8006A070. The definition and boss movement caller share the declaration in `src/human_camera.h`.
* In `src/boss.c` the two bounds in `func_8003DB00` and `func_8003E990` are followed by the steering constants and two jump tables in `func_8003EDD0`. The last literal word is at 0x800EBBB8. The next table starts at 0x800EBBBC and belongs to `func_80040478`. That function also references four copies of the same string at 0x800EBAD0, 0x800EBAD8, 0x800EBAE0 and 0x800EBAE8. See the ADDIU instructions at 0x80040F28, 0x80042F08, 0x80045424 and 0x80046380. **guess:** these routines formed one translation unit.

## Wide arithmetic, camera flags and particle effects

* `python tools/check.py 800C03D0 800C0568 800C3338 800C33D8 800C34D8` shows IDO's `-mips3 -32 -O1` output. The mask for conversion to an unsigned 64-bit integer occurs twice, at 0x800EEEF0 and 0x800EEEF8. The `ld` instructions at 0x800C339C and 0x800C3438 load eight bytes each. `tests/relocations.py` changes the last byte of each copy independently.
* Some of the generated arithmetic has surprising edge cases. `func_800C0568` uses `lh` at 0x800C0568 to load the divisor even with an unsigned short parameter. In `__ull_to_f`, the addend for negative signed inputs is the float with bits 0x4F800000 at 0x800C34F0. A match does not establish mathematical correctness for every input.
* The camera saves a word at offset 0x274 (0x8007C804) and passes the entire word back at 0x8007C9E8. `func_8001193C` saves that argument at stack offset 8, forms its address plus two and reads a signed halfword at 0x80011958. See `src/object.h` and `src/geometry.c`.
* In `func_8006699C`, 0x80067044 and 0x80067124 form the addresses 0x800E21FC and 0x800E2208. Both initializers are the vector (0, 0, 1). The two vectors occupy 24 bytes immediately after the spark vector at 0x800E21F0 in `src/particles.c`.

## Rebuilding the verified ranges

* `python tools/check.py --rebuild` links accepted C and MIPS code with data verified during relocation. `tools/rebuild.py` takes compiled results and section mappings. It has no cartridge input. Identical overlapping literal reads contribute their common bytes once. `tests/linked.py` checks that an open function between two matches produces a gap, detects conflicting bytes and tests all ten integer helpers.
* Named objects in the rebuild come from IDO's symbol table and the private definitions in `.mdebug`. The latter include function-local statics. For example, renaming every `D_800DE0B4` in a draft of `src/bike.c` to `D_800DE0B0` preserves both functions and all their data bytes. The name now contradicts its mapped address. `tests/controls.py` requires the checker to reject it.
* The private `coefficients` definitions at `0x800EEE40` in `src/math/cosine.c` and `0x800EEE90` in `src/math/sine.c` stay separate under their respective `STT_FILE` symbols. The four arrays at `0x800DE5CC`, `0x800DE730`, `0x800DF1B8` and `0x800DF4E8` in `src/boss.c` occupy 144, 288, 540 and 432 bytes. In each case IDO understates the length by 31 bytes. `tools/ido_storage.py` measures the full initializers from the compiler listing before the rebuild uses these sizes.
* Only accepted functions carry their file's verified storage into the rebuild. `tests/linked.py` checks private name reuse and rejects damaged addresses, sizes, bindings, section indices, local symbol counts and BSS layouts. A BSS section describes a range of uninitialized RAM. It has no program header, initialized bytes or contribution to the matched CPU total.
* The save test reads the segments of an ELF built from the C routines it uses. It runs the actual 20 ms wait, `func_80013424` and the clock conversion with the counter advancing 312,500 cycles per read. The first wait leaves 25,000 microseconds at 0x800D3EB0 and 2,187,500 ticks at 0x80190060. This uses Unicorn 2.1.4's generic MIPS64 core with 64-bit floating point registers. Its R4000 profile raised a processor exception at `cvt.s.l` (0x800C34EC) during testing. The test makes no hardware timing claim.

## Aiming, train guns and the player

* The addresses passed to the matrix row reader at 0x80082344 and 0x8008235C are stack offsets 0x3C and 0x24. The gun uses the same offsets at 0x800858B0 and 0x800858C4. The probe also computes a start point at 0x30 (0x80082360 and 0x80082390). The shared layout in `src/aim_work.h` is a reconstruction.
* `python tools/check.py 800A3F80 800A43A8 800A45CC` checks the train gun literals. A zero word at 0x800EE28C separates the earlier 108 bytes at 0x800EE220 from the 96 bytes at 0x800EE290. The separate compilation unit reproduces these offsets.
* The halfword at 0x800E28AC is read and written at 0x8006D38C and 0x8006D39C. The next two words are floats, stored at 0x8006DAE4 and loaded at 0x8006DC78 respectively. See `src/human.c`.
* The only direct caller of `func_8000D778` stores 3 at stack offset 0x10 at 0x8007966C, calls at 0x80079678 and clears the fourth argument in the delay slot. The function ignores the fifth argument and saves the fourth without reading it back. See `build/export/asm/func_8007596C.s` and `build/export/asm/func_8000D778.s`.

## PAL timers and literal order

* In `src/human.c`, the held view button updates two floats. The loads at 0x800724D4 and 0x800724E4 use 0x800E28D8 and 0x800E28DC. On release the stores at 0x800726A8 and 0x800726B0 reset both.
* Two equal doubles can have separate register lifetimes in IDO. At 0x80072928 and 0x80072948 the PAL code loads 0.1 at 0x800ECE20 and 0x800ECE28, then loads 18.2f at 0x800ECE30. In a draft of `src/human.c`, changing the three durations spelled `0.10` to `0.1` moves 18.2f ahead of both doubles. That also shifts the last two floats past their mapped range. Test with `python tools/check.py --draft FILE 80073888`. The original source spelling remains a guess.
* The ship control function reads a byte at 0x800E3018 at 0x80097EFC and 0x80098184. The delay slots at 0x80097F14 and 0x8009819C store the incremented byte. The branch tests the previous low bit. The two firing paths share one counter.
* `python tools/check.py 800147C4` checks three switch tables within the debug menu's literals. The rotation and scale operations at 0x80014E88 and 0x80014EB0 pass stack offsets 0x13C and 0xBC. A 64-byte interval between the two matrices has no observed access.

## PAL ship weapons and boss transitions

* Both missile speed tests in `func_80097DE8` use double precision (`c.lt.d` at 0x8009843C and 0x80098480). Below 400.0 in the first path, the single-precision result becomes 200.0f. Below 450.0 in the second, it becomes 450.0f. The assignments at 0x8009844C and 0x80098490 use `mtc1`. See `python tools/check.py --show 80097DE8`.
* In `src/tie_flight.c` the local up vector starts with 0, 1, 0. The instruction at 0x8009F22C addresses its 12-byte initializer at 0x800E3204. Compare `python tools/check.py 8009F218`.
* The entry sequence at 0x8004047C through 0x800404C8 copies 17 labels of 15 bytes from 0x800DF718. The six switch tables for this function start at 0x800EBBBC, 0x800EBBFC, 0x800EBC3C, 0x800EBC98, 0x800EBCE0 and 0x800EBD28. Their bounds are in `docs/switches.tsv`. See `python tools/check.py --show 80040478`.

## Fighter steering

* Both `func_800A0998` and `func_800A1CE8` reserve 0xA8 bytes. The side vector, new position and turn axis use offsets 0x9C, 0x90 and 0x6C. See 0x800A1168, 0x800A14F0 and 0x800A1160 in the first function and 0x800A1D28, 0x800A1D70 and 0x800A1EFC in the second. The caller passes the axis to `func_800A0804`, which saves two arguments and returns. **guess:** both routines use the same local group of vectors. `python tools/check.py 800A0998 800A1CE8 800A0804` checks all three.

## Lighting, near cameras and vehicles

* In `func_8006DA24`, subtract 0x138 from the stack offsets. In `func_80093780` subtract 0xE0. The near value is at -0x1C in both routines (0x8006EB30 and 0x800939C0). The addresses of the three vectors sent to `func_800BBBE4` are at -0x60, -0x6C and -0x78 (0x8006EC48, 0x8006EC64, 0x8006ECB0 and 0x80093920 through 0x80093928). **guess:** the routines have a common lighting layout. On foot the four groups in `lighting.h` are separate locals. Combining them makes IDO reload scalar values after calls and produces 4,976 bytes instead of 4,768.
* `func_80069D54` and `func_800A50D0` each allocate 0x98 bytes and use a camera position at 0x8C. The former passes the eyes and position directly to the trace. The train routine takes the addresses of copies at 0x74 and 0x68 (0x800A512C and 0x800A5204). **guess:** the temporary line vectors are related. In the following checks, `func_80069F1C` and `func_800A5358`, the eyes and place are 0x20 and 0x2C below the entry stack pointer. See 0x80069F4C, 0x80069F64, 0x800A5388 and 0x800A53A4. The on-foot version still makes the copies even though it never reads them.
* The train player's two car indices are distinct. See the accesses at +0xFC in 0x800AAEE4 and 0x800AAF00, and the loads of the current car at +0x100 in 0x800A6A30 and 0x800A9728.
* The two vectors addressed at 0x8008C8FC and 0x8008DA30 occupy 0x800E2F54 through 0x800E2F6B. The loads at 0x8008F758 and 0x8008F768 address the two following floats. The three stores at 0x8008F84C, 0x8008F854 and 0x8008F864 write a vector at 0x8018F9B8. The next reference at 0x80088FBC uses 0x8018F9C8.
* `tests/relocations.py` checks a constant subscript into a named four-element array with a wrong fourth element. A single load from two independent scalar literals also exercises the ELF build. A completely verified pool contributes both values. If the second value differs, only the separately checked first value is retained.

## Area lookups and vehicle state

* At 0x8000C800 and 0x8000C804, the two outputs are 0x24 and 0x20 above the base of a 0x40-byte frame. At 0x8000CD98 and 0x8000CDCC the caller uses a point 0x28 above the base of a 0x38-byte frame. **guess:** both wrappers reserve the same three fields under their area pointer. `AreaSearch` in `area.h` gives the observed offsets for all three fields.
* The copies at 0x80087130, 0x80087150 and 0x80087168 put the position, forward direction and walker position at 0x28, 0x1C and 0x34. The same copies at 0x800874BC, 0x800874F0 and 0x80087518 put them at 0x94, 0x88 and 0xA0. **guess:** the two cable operations share the five vectors in `CablePath`. The search uses the corner and direction as well.
* The HUD reads radius at 0x80089648 and health at 0x80089A3C. The setup writes health at 0x80088D04 and speed at 0x80088C58. The separate `'Trak'` actor receives its angles, position and a second copy of the position at offsets 0x14, 8 and 0x74 (0x8008948C, 0x80089498, 0x800894A4).
* At 0x800B28AC through 0x800B28C8 a `'nois'` message to `'Trop'` has integer 8100 at +8. The `'TTrp'` handler reads the same offset as a float at 0x800B0B7C. The actor kinds differ.

## Values across calls

* The stores and loads at 0x800C63C8 and 0x800C63E0 keep the shortened DMA size at 0x48 in the frame. Updating `nbytes` in place in `src/audio/load_filter.c` keeps that slot. Keeping the original and a separate difference gave different registers.
* In `src/audio/envelope_mixer.c` the old and new offsets use 0x94 (0x800C750C, 0x800C7528), and their difference goes to 0x60 (0x800C7520, 0x800C7664). Saving the old value before replacing the current offset reproduces all three accesses. Check both cases with `python tools/check.py 800C6114 800C749C`.

## Player records and train actions

* The three angle inputs at +0xA4, +0xA8 and +0xAC in the on-foot record are read and written in the sequence from 0x800781F8 to 0x8007823C. See `Human` in `human.h`. The rider's two sets of head and body angles at +0x104 and +0x110 are clamped at 0x800AC2D4 and 0x800AC364 in the late update. The fields of `Rider` and `Human` past the weapon slots differ.
* On foot, the loads from the weapon table take 12-byte steps (0x8006B588 through 0x8006B590 and 0x800743D8 through 0x800743E8). On the train, the HUD and shooting code take 16-byte steps (0x800A5784, 0x800A59EC, 0x800AA904). Both look up the picture at 0x800E27BE and cost at 0x800E27C0 plus the respective offset. Six 12-byte records starting at 0x800E27B8 give picture indices 0 through 5 and costs 20, 1, 4, 1, 1, 1. `RAIL_WEAPON` in `rail_player.h` keeps the train's observed byte arithmetic.
* The loads at 0x800AA0B8 and 0x800AB614 refer to the floats at 0x800EE4A8 and 0x800EE600, just before the next routines' constants. Building the player, actions and late update together keeps the absolute alignment of their doubles. The initialization at 0x800AA63C through 0x800AA664 uses three words at 0x800E6CF0. See `python tools/check.py 800AA348 800AA638 800AAAE0 800AB5D4 800AB63C 800AE724`.

## Links, pause points and display state

* At 0x800C4C3C the removal routine gets the following thread from the first word of the thread being removed. It stores that pointer through the previous link at 0x800C4C44. A pointer to a link works for both the queue head and a thread's first field. See `python tools/check.py 800C4C20`.
* In the pause path at 0x800265A0 through 0x800265D0 the second point's height 200 crosses the call that sets the first point. IDO saves it to 0x30 and reloads it before narrowing to a short. See `func_800264D0` and `func_800093DC`. The coordinate names are guesses.
* The counter at 0x800DDDFC is read at 0x80024398 and 0x80025F50 and written at 0x80025F8C. The next four words get floating-point stores at 0x800242F8 through 0x80024310. The five initial values are zero. With these five statics in `src/status_draw.c` and a separate height for the last line of keys, `python tools/check.py 80022E6C 80024208` verifies the switch targets for the latter and the full text of the former.

## Trooper motion and trace distances

* The three floats of the room center start at 0x800E7368. The loads at 0x800B545C and 0x800B5460 share a high half. The load at 0x800B5468 uses a new one. The 2,060 initialized bytes at 0x800E7320 in `src/trooper.c` agree with the image. The source boundary and the meaning of the first short are guesses.
* In `func_80065738` the distance of an intersection in local coordinates and the scaled distance serve different comparisons. Keeping separate names for those results, the other candidate distances and the node pointers reproduces the 0x180-byte frame. See `python tools/check.py 80065738`. The match does not establish the original local declarations.

## Checking private storage

* With a 12-byte string prefix, the first word of `static const int tab[4] = {0, 1, 2, 3}` occupies offset 12. A double array begins at 16. The IDO ECOFF records in `.mdebug` locate both objects. The two examples in `tests/relocations.py` also check the variant in which the first zero would be discarded and a trailing alignment word taken in its place.
* IDO rounds both a three-float and a four-float private array to a 16-byte `.bss`. When the mapped extent ends inside that alignment, the checker uses the object's ECOFF offset and the compiler's `.lcomm` size to establish the end. See the `clear` cases in `tests/relocations.py`.

## Interrupt delivery and memory operations

* `func_800C51B8` receives the byte offset of an event record. See 0x800C4E84, 0x800C4F10 and 0x800C51AC. The first 180 bytes include its return through `$s2` and delay slot. The final 52 indexed bytes are the coprocessor handler reached from 0x800C4EB4. It rejoins exception handling at 0x800C5188 or 0x800C5170. The assembler checks all 232 bytes as one item.
* `func_800C5330` tests signed priorities at 0x800C5340 and 0x800C5358. It inserts behind existing threads of the same priority. `func_800C9B30` takes the source first, compares the destination with the end of the source at 0x800C9B4C and copies backwards for an overlap on the right. Run `python tools/check.py --os` to compare these effects in RAM. The PAL unaligned clear at 0x800C9A98 and trapping addition at 0x800C9B48 use different instructions from the C drafts.

## Control flow and register allocation

* In `func_800B76F4` an explicit `default: break;` in the switch gives the spill at offset 0x78 and the 0x88-byte frame. In `func_8005B684` skipping an already placed prop with `continue` keeps the addresses of both globals out of saved registers. A one-line vector copy in `func_8003FB4C` reproduces the order of the loads at 0x8003FE34. These spellings are guesses. Compare the functions with `python tools/check.py --show ITEM` and an alternate `--draft`.

## Processor instructions

* The two data-cache routines at 0x800BE520 and 0x800C2010 compare the byte count against 0x2000 and use 16-byte lines. The instruction cache routine at 0x800C9900 uses 0x4000 and 32-byte lines. Unaligned ends of a data invalidation use operation 0x15 before the interior operation 0x11. See `tests/processor.py` and `python tools/check.py --cpu` for ordered examples.
* The table of 64 halfwords at 0x800EF020 starts with 0x555, 0x556, 0x559 and 0x55A and ends with 0xAAA. In each of six two-bit fields, 1 clears a mask bit and 2 sets it. The loads at 0x800C85CC and 0x800C54A4 both select that table. The status mask at 0x800C85E4 preserves the current interrupt enable bit.
* The indexed TLB write at 0x800C99B8 sets up the even page at 0xC0000000. The debug path at 0x800C4E38 writes to that page. The TLB probe at 0x800C5534 returns the page frame plus offset for a valid translation, or 0xFFFFFFFF on a miss. `--cpu` uses synthetic page pairs and logs the reads and writes of the control registers.
* The C models depend on named processor operations. The exact build has no mappings for them. The scoped simulation binds them in `tests/processor.py`. The control examples alter a partial-line operation, bit 0 of Status and the choice of odd or even page.

## Exceptions and thread switches

* `func_800C0690` installs the 16-byte stub at 0x800C4C60 at four vector addresses. `func_800C4C60` branches to the coprocessor path at 0x800C526C, after the return of `func_800C51B8`. The two debug paths skip the ready queue by jumping to 0x800C53A8. See the branches at 0x800C4E4C and 0x800C4E98.
* A voluntary switch stores f20 through f30 in pairs at 0x800C52F4 through 0x800C5308 if the flag at thread offset 0x18 is set. The exception path also saves the volatile pairs. The instruction after `eret` is the thread return label stored by `func_800C13B0`.
* `python tools/check.py --cpu` runs the compiler output of the handler, event helper, queue insertion and removal, yield and dispatch together. `tests/contexts.py` keeps the test addresses separate from the PAL symbol table. It checks all 64 device interrupt combinations, status masking, queue contents, device accesses and resumed registers. Voluntary suspension and dispatch preserve the order of the thread record accesses relative to control and device operations. The test treats two adjacent word accesses to opposite halves of a saved register as one register access. The PAL code that installs the debug TLB entry runs before each image.

## Train player

* The train player squares a noise range, stores a float at 0x800AE438, then copies the word into a message at 0x800AE43C and 0x800AE444. The receiver in `func_800B0A3C` compares the range as a float. Both use the same declaration in `src/train.h`. The two additional routines matched in `src/rail_player.c` use a common actor pointer in `func_800A6CC4` and separate random values for direction and duration in `func_800A88D0`. Those local names are guesses.

* `src/rail_player.c` emits the 1,260 bytes from 0x800E6810 including the action table at 0x800E6860, its sentinel and the action state at 0x800E6C2C. Both initial pointers in that state refer to the first record. The stores at 0x800A9F68 and 0x800A9FA4 change the rate of record 24, and 0x800A9FF8 changes its length. `tests/relocations.py` checks the table reference and two wrong targets.
* The arrays read by `func_800A4CDC` end at 0x800E6804. IDO rounds their section up to 0x800E6810. The words there and at 0x800E6814 both encode 100.0. The load at 0x800A9134 takes the second as full health. **guess:** the first is full fuel, by analogy with the pair at 0x800E223C and 0x800E2240. No direct reference to the first word was found. A different resource limit is possible. Separate scalars and a two-float array using element 1 for full health both reproduced all 32 HUD and rail routines in private checks.

## Action labels

* In `func_80021420`, IDO saves a float at 0x84(sp) at 0x800215C4 and 0x80021634, then a pointer at the same offset at 0x80022B54. A local for the lower edge calculation inside the loop reproduces this sharing. Its name is a guess. This example does not establish that IDO shares named locals between disjoint blocks. In `func_80040478`, separate names for the same path index get different offsets, as detailed under stack storage below.

## Trooper messages and boss movement

* `func_800B6440` loads the sender's options into a0 at 0x800B66D8 and 0x800B67C0. IDO chooses that register when the local also supplies the first argument of `func_80026744` in a different case. A local union lets those cases use an integer and a pointer respectively. The reuse is a guess. Keeping separate locals changes six words.
* `func_80051D84` copies a zero vector from 0x800DF828 into its frame. Spelling out the floor comparison over several source lines recovers the order at 0x80052590. The remaining differences in the routine are all stack offsets.

## Train starts and guns

* `func_800A2E70` loads an entry of the pointer table at 0x800E5E84 at 0x800A2E80. `rail_player.c` wraps `D_800E685C` at nine. Sorting those nine pointer values gives eight lists of 23 cars and one of 24, each followed by a 52-byte record with index -1. Start 8 lists car 0 twice. `train.c` keeps both entries. The last terminator ends at the pointer table. The first index is read into a1 at 0x800A2EC4. Reusing the parameter for that index reproduces the register assignment.
* `func_800A3F80` masks the skill with 3. It reads a turn rate at 0x800A4168 and a spread angle at 0x800A420C from two four-element tables. `func_800A4CDC` reads four arrays by gun id. The bases 0x800E5ED0, 0x800E6044, 0x800E632C and 0x800E64A0 are visible at 0x800A4D18, 0x800A4DF0, 0x800A5000 and 0x800A4F64. The strides of 12, 24, 12 and 28 give 31 rows each. Every path ends with a length of -1. The meanings of the last two fields of `GunTrigger` are guesses.
* `python tools/check.py --draft src/train.c --draft src/train_gun.c` checks those definitions, their relocated pointers and the users.
* `func_800A4B40` calls `func_800A4CDC`. The latter starts off a 16-byte boundary and ends at 0x800A50C4. The next entry follows 12 zero bytes at 0x800A50D0. **guess:** all seven gun functions belong together. A cut at 0x800A4B40 also fits. `python tools/check.py --link` places `chaser.c`, `train.c` and `train_gun.c` together from 0x800A23E0 through 0x800A50CF.
* `rail_hud.c` and `rail_player.c` come from one object. The string of `func_800A88D0` at 0x800EE314 precedes constants of `func_800A50D0` at 0x800EE324, and IDO writes all strings of a file in front of its numbers. **guess:** the division at 0x800A6B60. There each file has one range of strings and one of numbers, and the text comparison of `python tools/check.py --link` has all 32 functions in place. For this the empty `func_800A6B54` stands in `rail_hud.c`. As the first function of the second object it would begin at 0x800A6B60, 12 bytes late. A second object from 0x800A87F0 fits as well. At each of the other seven multiples of 16 where a function starts, one of the files would need two ranges of numbers.
* A single C file for these 32 functions needs all variables defined in front of the first function, otherwise IDO puts `D_8018FFB8` first in BSS. Apart from the addresses of its constants the file then agrees with PAL. With only the strings in use, the float 0.3 of `func_800A50D0` falls 12 bytes before 0x800EE324 and every later number 8 bytes before its place. PAL has a string at 0x800EE318 that nothing refers to, and it stays out of the source. `docs/sections.tsv` allows one range of numbers for each file, so the single file cannot be mapped.
* No instruction pair in the listed functions and no aligned word of the image refers to 0x80190018 through 0x8019002F. The BSS of `rail_player.c` ends at 0x80190018, which IDO rounds up to 0x80190020, and `trooper.c` starts at 0x80190030. The bytes between can belong to either file or to `train_trooper.c`. Nothing is declared for them.

## Trooper actions and shot settings

* `func_80018D24` searches action lists by id until -1. The four pointers at 0x800E7108 and seven at 0x800E7A64 address lists of seven 36-byte records including this terminator. In the first table the lists are consecutive. In the second the indices in memory order are 0, 1, 3, 4, 5, 6, 2. In `func_800B1018`, the stores at offsets 0x10 in the third action of the lists starting at 0x800E747C, 0x800E7578 and 0x800E7674 set the rate.
* The shot arrays end at 0x800E7168 and 0x800E7B0C. Both have the same following sequence of two integer -1 values and the floats 30 and -1. The two integers are unexplained. Both are mapped as pairs of integers. **guess:** this interpretation of their types. The lists of scene distances at 0x800E7B14, 0x800E7B1C and 0x800E7B24 start at 30, 60 and 200 respectively. Each ends with -1. `python tools/check.py --draft src/train_trooper.c --draft src/trooper.c` checks both mapped ranges.
* At 0x800AA64C the last rail vector starts at 0x800E6CF0 and spans three words. Alignment takes the next object to 0x800E6D00. The pointer at 0x800E7108 places the first action list at 0x800E6D18. The six words between those bounds encode 3.0, 2.0, 2.0, 0.5 and two zeros. **guess:** these are floats in `train_trooper.c`, with the first four grouped together. No direct reader identifies the types. Four separate floats and two integers also matched all ten routines and the IDO link. The first four could instead end the preceding object if another zero word occupied 0x800E6CFC.
* `func_80004E28` stops at a zero target key. The nine firing times at 0x800E2BB0 and 0x800E2C10 precede target lists at 0x800E2BD4 and 0x800E2C34. The last three zero words of each list have no known use. Their grouping with the lists is a guess. `func_800823B4` copies a zero vector at 0x800E2BF4. The distances at 0x800E2C00 are 200 and -1, also found at 0x800E324C in `tie_flight.c`. See `func_800BA5C8` for the negative terminator.

## Player and effect tables

* `python tools/check.py --draft src/human.c` verifies 1,520 bytes from 0x800E22BC up to 0x800E28AC. The 29 actions starting at 0x800E2394 include the end marker. The state at 0x800E27A8 points to the first record twice. The late update alternates the next word between 15 and 16. The weapon records start at 0x800E27B8. The 30 hint addresses at 0x800E280C point to separate text, and `func_8007AC64` tests the hint index against 30. The HUD reads the positions at 0x800E2884 with x equal to 25 and y stepping down by 40 from 132.
* `func_8000E054` in the overlay receives the pointer stored at 0x800DFA7C. The four timing tables used in `sequence.c` end in a duration of -1 and a null pointer. The first table has 11 rows including the terminator and the others have nine. The 12 bytes of playback state at 0x800DFA7C end the 40-byte mapping. The subsequent texts and timing tables remain outside it.
* `python tools/check.py --draft src/particles.c` verifies 43 particle types of 60 bytes each from 0x800E17D0 and the gravity vector at 0x800E21E4. The velocity calculation in `func_8006699C` multiplies this vector by the frame duration. In entry 19, alpha is 1319.0 and flags are zero. **guess:** a missing initializer at offset 0x24 would explain that alignment of the fields.
* In `func_8001F270`, an unsigned short intermediate for the edge color recovers the move at 0x8001F610. In `func_800BC260` the final entries of both display lists are inspected and cleared through two local pointers. `python tools/check.py 8001F270 800BC260` verifies both forms.

## IDO object sizes and addresses

* For a six-word object initialized with one explicit word, IDO can report an ELF size of five. Its compiler listing accounts for 20 repeated zero bytes. `tools/ido_storage.py` checks the lengths against the object placement in the ELF. `tests/relocations.py` changes a trailing byte of an otherwise correct constant and checks that the object is refused. The controls include both a static and an exported object.
* A split string prefix can end where the first numeric object starts. Object offsets, loads and relocation width distinguish a leading zero entry from double alignment. Arguments in general registers can use two consecutive word loads. MIPS I can use a pair of floating-point loads with the odd register first. The mixed-pool controls also corrupt a jump target in a separately placed numeric range.
* Initialized pointers are compared after relocation. An external `D_XXXXXXXX` initializer must have a zero addend and point into initialized memory outside the unit's own mapped ranges. The rebuilt image includes the verified pointer. Its target needs a separate definition and comparison to contribute bytes.

* A missing zero initializer can be hidden by section alignment. An earlier isolated object held only the six floats from 0x800E28B8 through 0x800E28CC. Removing the last definition left the same bytes after alignment. In the combined player object, removing it moves later definitions. `tests/relocations.py` checks that an external reference inside the unit's own data or BSS is refused. The timer at 0x80197CE0 uses 20 bytes, including the word at 0x80197CF0 read and written in `src/os/timer.c`.

## Bosses, navigation and scene detail

* The loads at 0x80048370 and 0x80048374 share the upper address of the vector at 0x8018EB28, as do the loads at 0x8004AF30 and 0x8004AF34. Compiling these routines with the definition in `boss.c` reproduces both pairs. `python tools/check.py 80048060` now matches the complete frame. The 924 bytes at 0x800EBDA0 belong to the same constant pool as the boss updates. The smoke time at 0x800DF81C precedes the distance list 200, -1.
* `python tools/check.py --draft src/boss.c` checks 5,367 bytes starting at 0x800DE320. `func_8003EDD0` wraps the arm selection at 19 at 0x8003F260 and indexes 0x800DE6E0 at 0x8003F27C. Index 18 addresses 0x800DE728. `func_80040478` clears the float at this address at 0x80045568 and 0x800456E4. `func_8004F858` takes its address at 0x800516C0. The union in `boss.c` models this shared word. The original source layout is unknown.
* The positions at 0x800DE8C8 and links at 0x800DEB38 run up to the action records at 0x800DF1B8. The instruction at 0x800456C4 supplies 52 positions to the call at 0x800456C8. `func_800055D8` reads eight links per position and skips 9999. `tests/routecalls.py` checks all 110 directed links, the lengths and the choice of next hop. The synthetic cases include signed links and an isolated start.
* `func_800BA5C8` stops at a negative distance. `tests/scene_detail.py` checks equality at the threshold, the children and nested-object flags, and the selector stored by `func_8001193C`. The TIE list at 0x800E324C is 200, -1. The speeder list at 0x800E2F74 is 120, 200, -1.
* `atst.c` and `atat.c` have nine shot times, two gun matrices, a shot origin, an action list and distances 300, -1 ending at 0x800DFA20 and 0x800E7C78 respectively. The target list at 0x800DF878 lies between the first set of times and matrices. `func_80055BE0` in `atst.c` reads it at 0x80055C74.

## Flight, vehicle and camera tables

* `func_800199E4` initializes three groups of six shorts at 0x800DE0E0, 0x800DE0EC and 0x800DE0F8. The last group ends at 0x800DE104. The initial value of every entry in `shot.c` is -1.
* `func_8007CA98` uses the same index for two arrays of twelve paths, starting at 0x800E2948 and 0x800E2A68. `func_8007CA0C` fills index 11 at run time. The missile count and return camera at 0x800E2B9C start at 0 and -2. The last path ends just before 0x800E2B88. IDO rounds that section up to 0x800E2B90. **guess:** three zero integers precede the missile count. Three independent floats also reproduced the code and data. There is no identified reader for these 12 bytes.
* `speeder.c` covers 784 contiguous bytes from 0x800E2C70. The 16 poses at 0x800E2D38 precede four goals at 0x800E2EB8. The four corners at 0x800E2F1C have coordinates of magnitude 34 and 14.5 in the first two axes. `ship.c` covers the 176 bytes starting at 0x800E2F80. The three guessed distance values at 0x800E3024 end just before 0x800E3030.
* The two floats at 0x800E301C start at zero. `target.c` maps eleven integers at 0x800E3030. The following zero could be another element or alignment. `func_8009E72C` takes eight point addresses from 0x800E31A4 through 0x800E31F8. The two words before the points and the up vector after them complete the 116 bytes at the start of the data in `tie_flight.c`.
* `tests/actioncalls.py` uses the action records and relocated pointers at 0x800E6860, 0x800E6C2C and 0x800E7108. The cases distinguish action IDs from positions in a list and check the effects of blending and action priority.

* `func_80029630` reads a byte at 0x800DE040 plus the area index and divides by 0.96. The last nonzero byte is 96 at index 96. The three following zero bytes could be alignment or additional entries. The first local initializer starts at 0x800DE0A4.

* `func_80021420` traverses twelve four-byte controller labels from 0x800DDDCC. Each entry holds x, y, alignment and the button bit. The last entry has bit 100 and selects a fixed caption. The loop compares the next address with 0x800DDDFC at 0x80022E24. This is also the address of the frame counter. For external tables terminating at a local data boundary, `tests/relocations.py` distinguishes forming a pointer one past the declared extent from loading a word there.
* The menu state block in `menu.c` starts at 0x800DE2C0 with a short set to -1. Its table at 0x800DE2EC maps 32 level indices to entries 0 through 9. The 16 bytes at 0x800DE30C are the local initializers.

## Player updates, restarts and actor lists

* At 0x800726B4 through 0x800726E0 the demo in `func_80070A40` clears four words and the four local button states in one chain. The IDO `-S` listing for `human.c` still contains loads into registers 12, 13 and 14 between stores. The assembled instructions use `$zero` for all four stores. The temporary register sequence moves from `$t3` at 0x80072698 to `$t7` at 0x80072D0C. Splitting the assignment changes the generated code.
* At 0x80072F54 and 0x80073090 the crouch toggle and fly argument use logical negation. Replacing it with an equality test against zero changes register allocation. The same choice matters in `func_8007596C` at 0x80077868. The difficulty at 0x80113DFA is 0xCFA bytes into the record starting at 0x80113100. Its base also appears in the late player update.
* `DISABLE_HITS`, `ENABLE_HITS`, `BRIGHTEN_SCREEN` and `ON_PRESS` in `human.c` group actual operations in single-statement macros. The loops affect which addresses receive registers even though the loops themselves emit no instructions. **guess:** the original grouping. More than one placement around the button actions gives the same instructions. The symbols at 0x800E2704 and 0x800E270C coincide with `rate` and `length` of action 24 at 0x800E2394. Writing these two accesses as array fields changes the generated code. Compare `python tools/check.py 80070A40 80073888`.
* `func_80029044` chooses among eight sectors with the permutation at 0x800DDE80. The mapped data in `bike_state.c` starts at 0x800DDEA8. Nine restart poses and a sentinel at the end of the array at 0x800DDF10 precede a short index at 0x800DE000. `func_80029570` advances this index and resets it at the sentinel. `tests/racecalls.py` exercises the distance boundary, all nine positions, wraparound, a synthetic rotation around three axes, a null area and all 97 progress entries through the compiled code.
* At 0x8007F2A4 the missile routine reads an actor pointer at 0x80114190. The 22 list headers that follow start at 0x80114198 and end with `TTrp` at 0x80114588. `func_80011DB4` uses a 40-byte `ActorList` and a four-byte pointer per kind. IDO aligns each list to eight bytes, giving a 48-byte stride. The last pointer ends at 0x801145B4, before the scheduler at 0x801145C0. The 1,060-byte run is the tail of the 1,972-byte BSS of `actor_init.c`. These bytes are excluded from the initialized ELF data total.

## Checking optimized static helpers

* In `src/audio/bank.c` a replacement for `func_800BFA60` can appear to contribute code merely by supplying a fixed result to the loop in `func_800BFC68`. IDO may save an unused float or double argument at its ABI home slot. Removing an unused body that returned an immediate can also change the caller by making a condition undefined. The `-O2` diagnostic now follows immediate register definitions in the block up to each direct call, including its delay slot, and recognizes these spills. Unknown loads and stores remain significant.
* In `tests/inline_helpers.py` an indexed leaf can reach its real caller through one or two static functions that have no separate index entry. The caller must match and change when the leaf is removed. The controls include unverified and cyclic call chains, fixed arithmetic, dynamic inputs and a helper that updates memory while returning a constant. These tests cover known patterns, and the diagnostic does not establish a unique original body.

## Atst matrices

`func_80056AAC` constructs two gun matrices at stack offsets 0xB0 and 0x70 in its 0xF0-byte frame. See 0x80056AC4, 0x80056BF4 and 0x80056BFC. `func_80056E10` uses a matrix at 0xD0 in a 0x110-byte frame at 0x80057A54. **guess:** both use the same pair of matrices, with the highest matrix 0x40 below the incoming stack pointer. The firing routine uses both matrices and the update uses one. `python tools/check.py 80056AAC 80056E10` checks both.

## Shared aiming vectors and trooper tables

* The three aiming routines in `src/aim_work.h` store the direction, heading, firing point and target at the same offsets from the incoming stack pointer. `func_800829C0` uses a position at -0x18 (0x800829EC). `func_80056684` writes its center at -0x48 (0x800569E0, 0x800569F0 and 0x80056A04). `func_800B7938` constructs the local direction at -0x54 (0x800B7D1C through 0x800B7D68). **guess:** these vectors form two shared groups.
* `src/trooper.c` now covers the contiguous 14 functions from 0x800B0E80 to just before 0x800B7064. Its eight-byte string region at 0x800EE950 precedes 792 bytes of literals and switch tables. The distances after the shot records and the state before the action tables form a single writable section ending at 0x800E7B2C. **guess:** one source file originally contained this group. All fourteen functions compare exactly.
* `D_800E7374` is read as a pointer to a trooper in the motion routine. The same pointer selects a matrix in `camera.c` and `dolly.c`. The player and resource routines clear it. All now use the declaration in `trooper.h`.

## Velocity when leaving a train

* The takeoff and airborne paths in `func_800AB63C` save the address of `player->velocity` at 0x800ACAF4 and 0x800ACB40 respectively. The second path computes it from the rider's address plus 0x9C. The speed test reloads it at 0x800ACC88. A pointer assigned on each path reproduces the separate block at 0x800ACB34. The vertical component is accessed through the player at 0x800ACC6C. Run `python tools/check.py --show 800AB63C` for the branch and both pairs of instructions.

## Cockpit, camera and two vehicle updates

* Run `python tools/check.py --show 80093A1C`. At 0x80095DD0 the HUD reads `D_800D5AB0`. The branch at 0x80095DD8 skips a store of the value just loaded from 0x280(sp). The test survives even though the body has no observable effect. The arrow code shares `DRAW_ARROW` on the two sides. Removing the first call's semicolon in a draft changes register allocation from 0x80096764. Extending `LOCATE_TARGET` over the whole radar loop body changes scheduling at 0x80095930. The original source boundaries are guesses.
* The vehicle HUDs read the low byte of a color at the same offset from the incoming stack pointer. The loads at 0x8008A2C4 and 0x800957C8 use 0x193 in a 0x1B0 frame and 0x2DB in a 0x2F8 frame. Both are 0x1D below entry. The shared `HudHeader` layout is a guess. No load or store identifies the proposed counter at -0x08. Both vehicle routines do count radar blips.
* In `func_80098540` the two timers at 0x800E301C and 0x800E3020 are local statics. The branch at 0x8009A2B8 jumps over a second copy of the load in its delay slot. The non-player path in `func_8008DA20` has code in this position. The fighter's brake test feeds two subtractions. The boost test at 0x8009ABD0 ends in a branch to the instruction after the delay slot. The chase camera then takes its distance from the speed calculation. The preceding boost increment and scale are inferred from the speeder and the two other `'dist'` messages in `human.c` and `rail_player.c`. The machine code leaves their values undecidable. In `func_8009AE38` three scalar rotation rates reproduce the operand order of `add.s` at 0x8009B578, 0x8009B594 and 0x8009B5AC. The same expressions with array elements change it.
* In the train ray test, 0x800A3C10 and 0x800A3C1C put the two scale factors in $f22 and $f20. The address formed at 0x800A3C50 feeds both transforms, at 0x800A3C58 and 0x800A3C68. The ground test `func_800A383C` uses every field of the proposed `TrainHitWork`.
* In the walker update, 0x800B8114 and 0x800B8130 take matrix addresses at 0xC8 and 0x108 of a 0x160 frame. These lie one pair of vectors below the corresponding matrices in `BossStep`. The third matrix is inferred from `func_8004E2DC`, where 0x8004EEF0 supplies 0x140 of a 0x200 frame to `func_80010BBC`. The walker's two random aim adjustments spill a difficulty value at 0x50 at 0x800B81F0 and 0x800B8274. Naming that value as a local changes the spills.

## Node transforms and animation

* In `func_800147C4` the node matrix starts at 0x17C(sp). The arguments at 0x80014E88 and 0x80014EB0 put rotation 0x40 below it and scale 0xC0 below it. The calls at 0x80014EA4 and 0x80014ECC multiply on the right. In `func_800183E8` the node matrix starts at 0xF0(sp) and the rotation at 0x70(sp), a difference of 0x80. The call at 0x80018498 multiplies on the left. Both paths finish by calling `func_80011378`. **guess:** these routines share the three matrices of `NodeEdit` in `node_matrices.h`. Grouping the result matrix with them changes the address at 0x80018414.
* In `func_8004E2DC` the three matrices begin at 0x140, 0x180 and 0x1C0(sp). See 0x8004EEF0, 0x8004E9E4 and 0x8004EDE0. The turret routines `func_80056684` and `func_8003FB4C` both use 0x6C and 0xAC in a frame of 0x170. Compare 0x80056A44 and 0x80056A84 with 0x8003FE6C and 0x8003FEA8. **guess:** as in `func_800B7E2C`, these are the two upper matrices of `StepMatrices`. Neither turret routine accesses the 0x40 bytes below them.
* The stores at 0x80019A1C and 0x80019A2C address two initially zero words at 0x800D4040 and 0x800D4044. The next float is the time step used by `func_80017CAC`. The signed halfwords at 0x800D404C hold 2, 0, 1. The loads at 0x800184A8, 0x80018500 and 0x80018558 read entries 0, 2 and 1 in that order. The three separate rotations apply Z, Y and X to the left of the current transform.
* `python tools/check.py --controls` runs `tests/channelcalls.py` on synthetic channels and the linked rotation table. It checks both rotation paths with a scaled and translated transform, writes to node flags, a missing node, interpolation across 180 degrees, a three-channel list, forward and reverse time limits and loops of zero duration. It does not use a game clip.
* At 0x800B28B4 the trooper writes the message kind at 0x5C(sp). It passes that address at 0x800B28C8. Using the same `TroopMessage` as `func_800B2B14` accounts for the 0x118-byte frame of `func_800B20C0`. Both firing paths reload the trooper kind at 0x800B2758.

## Waypoint flags and player globals

* The graph builders at 0x800055D8 and 0x8004011C both mark a negative link before saving the positive index. The former uses zero-based links. The latter starts at element 1 and subtracts one when saving each index. A link of 9999 is absent in both. **guess:** both used a statement macro to set the flag, and the second used one to reject null pointers. In `func_8004011C` putting the two null tests directly in the function changes 15 words. Putting the flag update directly in it changes 28. With both changes 28 words differ. All four versions are 432 bytes. Compare with `python tools/check.py --draft FILE --show 8004011C`.
* In the first graph builder the length can be stored in a temporary as in the second. `tests/routecalls.py` exercises the first one with the 52 actual positions and 110 directed links plus synthetic negative links. The conversion from one-based indices occurs in `func_8004011C`.
* The 96 bytes from 0x800E2248 include the timers and sound state used by `func_8007AC64`. The five words before 0x800E22BC are discussed under the player object below. At 0x8007A600 and 0x8007A610 the player reads the index at 0x800E2314 and addresses the vertical speed history at 0x800E22C4. The divide and remainder at 0x8007A704 to 0x8007A718 confirm the count of 20 floats. The 20 bytes preceding 0x800E22BC remain outside both mappings.
* `D_800E2380` is cleared at 0x80070FD8, 0x8007115C and 0x800714A8. At 0x8009369C and 0x8009CE20, the ship and fighter code pass its address to `func_80009834` as an `Area **`. This identifies the pointer more closely than the three zero stores.

## Level requests, boss actions and sequence input

* At 0x8001942C the level request is loaded into `v0`. A negative request selects zero. The nonnegative path sign-extends the request at 0x80019440, then the common path sign-extends the selected value at 0x8001944C before calling `func_8001AB1C`. **guess:** the request and the save-slot override use a common temporary.
* In `func_8001A768` the texture end address goes through 0x24(sp) at 0x8001A794 and 0x8001A798. The level state goes through 0x28(sp) at 0x8001A7F0 and 0x8001A800 across the call of `func_8001A2F4`. The halfword store to 0x800D1390 occupies the delay slot of the next call. **guess:** a local record holds these two pointers.
* At 0x800471A8 the target comparison survives even though the branch at 0x800471B0 has a nop in its delay slot and falls through to its own destination. `func_800470A8` retains the result in `reached`. **guess:** the test body was empty after optimization. The code cannot establish its original contents.
* The two products in `func_8004736C` and `func_8004A1B0` use the same vector as the left operand. Compare the loads at 0x8004780C, 0x8004A24C and 0x8004A3DC. Reversing the second pair of factors can leave the multiply instruction intact and change just the offsets in its two loads.
* In `func_8004C418`, `before` begins at 0x98(sp) and `angle` occupies 0x68(sp). The placement of `BossStep` and the three values above `before` follows `func_8004CDC0`. **guess:** the names of the intermediate values and constants in this interval. Their uses account for the frame. The instructions alone cannot recover their names or order.
* At 0x8005C5B4 the skip timer is decremented. The code loads its address into `t1` at 0x8005C5B8. Both paths of the button test address the next word at 0x8005C5CC and 0x8005C660. **guess:** the countdown and held-button latch form a pair at 0x800DFA70. Advancing a pointer from the countdown to the latch on each path reproduces all three address loads. The output of `func_80017B50` is one word, as shown by the stores at 0x80017B58, 0x80017B6C and 0x80017B88. The switch targets share a section with the literal used by `func_8005C024`. Compare both with `python tools/check.py --draft src/sequence.c`.

## Stack operands and player displays

* `python tools/check.py 80057ABC` reports two instructions if a stack offset repeated on one side corresponds to two offsets on the other. The comparison includes identical words, excludes changes of the stack pointer itself and requires equal code length. It assumes corresponding instructions at the same address. This diagnostic can reveal an exchanged pair of operands, as in the two products above, or legitimate slot reuse. For example, 0x80057B1C saves the turret matrix address and 0x80057D3C puts the body matrix address in the same slot. The diagnostic has no part in acceptance.
* At 0x8005201C and 0x80057C00 the position update loads from the rotated movement vector first and the saved pose second. Writing `old.position[0] + move[0]` in both files makes IDO emit that order. At 0x80057EC8 and 0x80057ECC the loads for the second product of the horizontal cross product are from 0x90(sp) and 0x104(sp) respectively. The multiply at 0x80057EDC takes the latter as its left operand.
* The on-foot and train HUDs share 0x18 bytes between the meter and ammunition. **guess:** `HudReadout` groups the rounded quantities and opacity values used for health, fuel, air, lives, warnings and shields. Only the on-foot HUD needs all the fields. Its key coordinates share a base at 0x8006B158 and 0x8006B15C. Both HUDs sign-extend the flash strength from a halfword at 0x8006D424 and 0x800A6788. The on-foot routine squares the shake in single precision at 0x8006D488 and converts the double angle to a float at 0x8006D4D0. **guess:** `HudFlash` groups these values. The code fixes the frame sizes and arithmetic but leaves the order of the unaddressed fields uncertain.

## Rider input and impacts

* In `func_8002B818` the countdown addresses at 0x8002BE88 and 0x8002BEA0 use `a2` and `v1`. Keeping pointers to the acceleration counter and the bank used by seven collision responses restores this pair. Taking the address of the ray flag on the wall-hit path produces a direct clear at 0x8002F94C. The six zero stores at 0x8002DA3C through 0x8002DA50 fit a chained assignment of the contact and crash flags. **guess:** the local names, shared limits and choice of chained assignment.
* The state copy at 0x8002FF30 precedes two branches to the same wheelie test. The first targets 0x8002FF5C, a load from 0x318(sp). The branch-likely at 0x8002FF44 targets 0x8002FF60 and performs the identical load in its delay slot. **guess:** the shared code was reached by a jump to the second case. Compare with `python tools/check.py --show 8002B818`.
* In `func_800741A0` the horizontal components of two vectors are cleared in pairs. PAL reloads the second hand component at 0x8007438C but keeps the corresponding offset in a register. The weapon-time stores at 0x800743C0, 0x800749B0 and 0x80074F9C use the same field. **guess:** a statement macro at these three sites accounts for the different register lifetimes. Both calls to `func_80075750` in `human.c` pass the player's velocity. The routine compares squared length, combines pushes and removes the opposing component. The separate intermediate names are inferred.
* In `func_800901E0` the goal state tested at 0x80090430 is read through the goal pointer. A separate local for this pointer retains the register used for the path point. Three statements write one zero register to the three translation components in ascending address order at 0x80091B9C through 0x80091BA4. **guess:** the named speed, flap, steering and altitude limits. In `func_8009BBFC` the six stores at 0x8009C094 through 0x8009C0A8 initialize two vectors that the speeder obtains from the ground query.
* `func_8007F954` sends the proximity and directed shot records from 0x84(sp) at 0x800801C4 and 0x800805C4. The shot direction at 0x800806D4 occupies 0xA0(sp), establishing a 32-byte buffer. The drone in `func_80028A3C` handles these two messages and vehicle contact together. **guess:** `ImpactMessage` in `impact.h` is their common storage. The vehicle sends its kind at +4, its address at +8 and a strength at +0xC. See the senders in `speeder.c` and `ship.c` and the receivers in `atst.c` and `atat.c`.

## Contact, clip blending and movement

* `func_80004174` reserves 0x60 bytes. It stores a halfword at 0x2E(sp) at 0x80004228 and passes 0x48(sp) as the push vector at 0x80004264. Both calls whose return values are used in `func_8000CDF4` distinguish 1, 2 and 3. The first bit controls the solid collision and the second reports proximity. **guess:** the names of the search radius, distance limits, two bits and penetration calculation.
* The comparisons at 0x80018180 and 0x8001818C and the subtraction at 0x800181A8 in `func_80018088` use double precision. The sampled channel components and stored endpoint weights are floats. The two samples at 0x80018238 and 0x8001824C take the time and frame count from their respective clips. **guess:** the sample macro, separate list heads and destination pointers. The comparison leaves several such choices possible.
* In `func_8003E990` both turn paths read the pose (0x8003EA08 and 0x8003EAF8), then apply it and refresh the aim (0x8003EADC, 0x8003EAE8 and 0x8003EB18, 0x8003EB24). **guess:** macros for these two operations and separate names for the heading bounds, sine and cosine.
* In `func_8007596C` a pointer to the contact flags gives the load into `t8` at 0x80078488. Saving the previous height through a pointer to position Z leaves the comparison at 0x80078B2C using `f4` and the next load at 0x80078B90 using `f10`. Actions 13 and 14 need no extra conditions. **guess:** the pointer lifetimes and groups of movement, clearance and landing limits in the 0x478-byte frame.
* In `func_80082CC0` the random scale of the beam is evaluated once per coordinate. See the calls at 0x80083370, 0x800833C8 and 0x80083420. **guess:** the three assignments formed one comma expression, also used to put the start of the beam 60 units back. This accounts for the locations of the temporary values without a separate timer local.

## Movement settings and clip playback

* In `func_8002966C` the lives display keeps X at 0x164(sp), 12 bytes below the incoming stack pointer (0x80029814). **guess:** this is the same header and readout used in both player HUDs. In `func_8002A5FC` the camera subject and view matrix come from two separate bike lookups at 0x8002A6DC and 0x8002A6F8. Both crash paths multiply the random size in single precision at 0x8002B2D8 and 0x8002B7C4. **guess:** both use a shared update macro.
* In `func_80063E00` the player lookup at 0x80063EB0 precedes the distance test at 0x80063EEC, with the player position at 0x34(sp). In `func_80064048` the saved pose starts at 0xE8(sp) and the forward vector at 0xDC(sp). The three stores ending at 0x80064200 save the new position. The rotation step at 0x800642E8 is a float at 0x48(sp). **guess:** the copy macros, part names and grouping of rotation settings. The step and yaw rate belong to the moving kind in this reconstruction.
* In `func_8009BBFC` the 0x328-byte frame starts at 0x8009BC04 and the impact record at 0x84(sp). The speed addition and comparison at 0x8009BDD0 and 0x8009BE84 use doubles. The boost at 0x8009BE18 uses a float. The front and rear collision tests call the same routine at 0x8009C198 and 0x8009C1B8 with different radii. **guess:** the names and grouping of flight and impact settings.
* In `func_800AA638` the trace at 0x800AA8B8 takes the end at 0xEC(sp) and the start at 0xF8(sp). In `func_800AB63C` the constants loaded at 0x800ACCCC and 0x800ACCEC correspond to the on-foot squared speed limit and push, scaled for train coordinates. Both updates compare the same landing speeds. **guess:** related local tuning groups and the camera and stick records in `stick.h`.
* In `func_8006F008` the branch at 0x8006FC84 skips the downward pitch adjustment. Exiting the inner block here gives the branch and delay slot at 0x8006FCA8. The address of the matrix uses 0x58(sp) at 0x8007006C and 0x800706B0. In `func_80024208` the stores of the narrowed row coordinate at 0x80024DC4 and 0x8002526C use 0x6C(sp). The load at 0x80025A20 reads the low halfword. This slot later holds a color component at 0x80025C8C.
* `tests/channelcalls.py` exercises `func_80018088` through the rebuilt channel, curve and matrix functions. Matching follows the node pointer. With a single active clip its time advances twice. With two active clips each advances once. A no-blend flag on either side selects the target pose even at zero weight, while the separate clip value still uses the clamped weight. The test uses synthetic nodes, both channel orders and a deliberately unmatched pair.

## Boss timers, path cameras and fighters

* `func_80051A44` compares each timer as a float, then widens it at 0x80051AD4 and 0x80051B04 before subtracting the frame time. At 0x80051B78 it writes the `LEnd` message kind to 0x24(sp) and passes that address at 0x80051B80. The handlers in `human.c` and `speeder.c` use the kind alone. **guess:** both updates use a countdown macro. The local tuning values in `func_8004736C`, `func_80048060` and `func_8004A1B0` account for their frames without an unused matrix.
* `func_80061B18` tests the squared horizontal distance against two limits before taking the square root. **guess:** a single distance variable holds both values and the vertical component of the forward vector has its own name. Compare the loads at 0x80061EA0, 0x80061F40 and 0x80061FE8. In `func_80062B4C`, the sum of squares ending at 0x80063278 is in single precision. The comparisons at 0x800630CC and 0x8006352C are in double precision.
* `func_80092F30` uses the same double product from 0x80093550 at 0x80093570 and 0x80093594 for the two camera axes. `func_8009F4A8` queries the hull at 0x8009F9B8, then calls the segment test four times from 0x8009FA18 to 0x8009FA6C. **guess:** the coordinate wrap uses a common macro for all three axes.
* `func_800A1F14` widens a random fraction at 0x800A1FC0, multiplies in double precision, then narrows the result for the rotation call. The node receives the matrix at 0x58(sp) at 0x800A1FE0. **guess:** it belongs to a temporary `Placement` like the fighter's own. Only the matrix is used.

## Bike shots, train troops and guided missiles

* `func_800335C0` passes the same message address for `shot`, `nois` and `Stds`. The directed shot starts at 0x180(sp) and its direction pointer goes to 0x19C(sp) at 0x80033D34. The sequence at 0x80033E10 reads flags, combines them and takes the low four bits. **guess:** the door and platform checks share a macro, as do the two sends to individual actors. Compare `func_80065738` for the separate trace results.
* In `func_8009D33C` the `KChk` comparison reads the word at message +8 and a flight record field at +0x6C (0x8009DBD8 through 0x8009DBE4). On equality the actor at message +4 receives `KKil` (0x8009DBF4). The receiver identifies these two fields independently of the size of the stack frame in the sender `func_80028708`.
* In `func_800AF9C0` the call at 0x800AFAB8 saves the alert flag at 0x54(sp) in its delay slot. The next branch checks the returned visibility. Both train troop routines pass action at +0xD4 and motion at +0xB8 (0x800AFCE0 and 0x800AFF20). `func_800AFE88` loads the area separately at 0x800B0228 and 0x800B04A8. **guess:** local names for the matrix axes and separate probe, rotation and fade settings.
* In `func_8007F954` the two steering calculations use a double addition at 0x8007FCB4 and a double multiplication at 0x8007FD24. In `func_800823B4` the duration scale at 0x80082534 uses a float and the sound pitch scale at 0x800828F0 uses a double. **guess:** grouping the timing and steering settings by their use.

## Late actor updates

* `actor_init.c` registers `func_80051D84`, `func_800528E8` and `func_80052B6C` as the boss late update, draw and message callbacks. The movement step divides in single precision at 0x800523D4, multiplies in double precision at 0x800523F0 and narrows at 0x800523F4. Damage scaling also changes precision. Compare the double products at 0x800533EC and 0x8005340C with the loader body product at 0x80053424.
* The draw callback has seven node visibility operations and two transform operations. **guess:** each operation names the node and second argument in its own scope. IDO gives the locals separate slots even when it keeps their values in registers. Together with three state names, two masks and the switch value these account for 24 words in the 0xA0 frame. Check with `python tools/check.py 800528E8`.
* In the late update `func_80057ABC` the turret and body matrix addresses both occupy 0x34(sp), at 0x80057B1C and 0x80057D3C. The pose uses 0x30(sp) at 0x80057B24 and the forward row uses 0x2C(sp) at 0x80058300. **guess:** the state is named before the tests at 0x800582E0. This lets the matrix and turret addresses reuse the slot.

## Sphere contacts and the train

* The box routines `func_80034B7C` and `func_800553E8` first select a Z face, then compare the high Y, low Y, high X and low X distances in order with strict less-than tests. Ties keep the earlier choice. The squared distance stores at 0x80034F0C and 0x80055734 go to 0xC8(sp) and 0xA8(sp). Each is 17 words above the end of a three-float vector (0x78 to 0x83 and 0x58 to 0x63). **guess:** both name the four side distances and the same squared tests.
* `func_800A23E8` compares doubles at 0x800A25A8 and 0x800A2800 and multiplies doubles at 0x800A288C. The two paths at 0x800A2B68 and 0x800A2B74 multiply the same two single-precision registers. The two car coupling paths divide by 300 at 0x800A3344 and 0x800A3468. The carrier gun uses the same divisor at 0x800A47C8, with offsets +0xD0 and +0xC4 passed separately at 0x800A46F0 and 0x800A47DC.
* In `func_800A383C` the flag at 0x20(sp) and the matrix at 0x24(sp) are adjacent (0x800A3884 and 0x800A3988). **guess:** this ground test and the sphere test `func_800A3DA8` share a `TrainContact`. The sphere test only uses the flag at 0x30(sp). Its mesh calls use the two car matrices at +0xA8 and +0x20 (0x800A3E04 and 0x800A3EBC). The frame fits the shared layout but cannot establish it on its own.

* The patrol late update calls its aiming routine at 0x80081B14. Both compute turn speeds in single precision (0x80081808, 0x80080CE0) and multiply by the frame interval in double precision (0x8008181C, 0x80080CF8).
* The walker passes two matrices at 0x120(sp) and 0xE0(sp) at 0x800B8EB0 and 0x800B8EC8. **guess:** this uses `StepMatrices` as in `func_8004BAFC` and uses the forward element of `AimPositions` as in `func_800B7938`. The placement of other members in this routine alone cannot be inferred from those calls.
* The floor lookup selects two different node kinds at 0x8000C358 and 0x8000C3A0 (0x1B and 0x1A). The local view setter copies sixteen floats in row order from 0x80011888 to 0x80011914. The scenery routine makes two calls to `func_800543F8` at 0x8005460C and 0x80054630.

* In `func_8006F008` the view and body matrices use separate pointer slots at 0x5C(sp) and 0x58(sp). Compare 0x80070074 and 0x8007006C with 0x800700E4 and 0x800706B0. **guess:** both pointers are taken before smoothing the angles. Removing the saved aim test and naming these pointers keeps the frame size while placing the body pointer in its PAL slot.
* In `func_800A6EE4`, direct angle indexing in `FOLLOW` and the two near-view limits at function scope reproduce the double store at 0x800A787C and single stores at 0x800A7984, 0x800A79B0 and 0x800A79D0. Their stack offsets are 0x60, 0x7C, 0x5C and 0x84. Local names and scopes are inferred.

## Controller layouts and frame times

* The layout menu uses a 0x60 stride and reads an unsigned halfword at 0x800E7C88 plus the row offset (0x800229B8 to 0x800229C8). After three options it searches the masks up to index 47 (0x80022CD0 and 0x80022D54). In `func_80021420`, indices 3 to 11 are common, 12 to 23 apply on foot, 24 to 30 to the speeder, 31 to 35 to the bike, 36 to 38 to the turret and 39 to 47 to the fighter.
* Eight rows at 0x800E7C88 form four pairs of identical button masks. The first two options differ within each pair. The third option differs within the third pair only. See `control_layouts.c`. **guess:** the names in `control_layout.h` describe its fields. The speeder reads offset 0x38 at 0x8008DD30 before the call to `func_80087934`. Some roles share bits or use another group's masks.
* The double at 0x800E7F90 starts at -1 (0x800B985C). The reset word at 0x800E7F98 (0x800B98E0) and the seed flag byte at 0x800E7F9C (0x800B9754 and 0x800B9778) start at zero. The low Count sample is at 0x800E7FAC (0x800BAD5C). The high word at 0x800E7FA8 increments when the sample drops (0x800BAD7C and 0x800BAD90).
* `tests/clockcalls.py` supplies Count values to the linked MIPS code. In measured mode the first previous timestamp starts 0.05f seconds behind the initial sample. A gap of 0.01 seconds therefore gives about 0.06 for the first step, then the next 0.01 gap clamps to 0.02. Reset takes precedence over a fixed step for one frame. It resets all three scheduler timestamps from one reading, then samples time again.

## Display directory and patches

* The archive offsets at 0x800012A0 and 0x800012A4 are 0x4E9D20 and 0x61A370 in the PAL cartridge. Decoding 24,000 bytes by the rules of `func_8001B2E8` yields four big-endian words of 1,259 and 1,259 twelve-byte records of the form `list, start, end`. Entries 430 and 431 (zero based) contain only zeros. All 1,257 other records have `start <= list < end` and an eight-byte aligned list.
* `func_8001A2F4` opens and reads the directory at 0x8001A4DC and 0x8001A4F0. The loop tests for a list using the display slot, then records three patch destinations using the requested file index. It reopens the archive for compressed input at 0x8001A698 and calls `func_8001A20C` at 0x8001A704. **guess:** the local read request and the three patch tables are grouped in records.
* The load at 0x8001A314 reads 0xCC(sp) in a 0x100-byte frame. This word is uninitialized here. The earlier `func_80019DE4` call at 0x8001A7B0 puts the second word of a texture header at the same address relative to the caller. The product at 0x8001A380 is overwritten at 0x8001A59C before a read of LO. The reconstruction preserves the uninitialized read and assumes the original compiler.

## Keyboard label positions

* `python tools/check.py --show 80024208` shows the letter coordinates narrowed once at 0x80024D3C through 0x80024D54. At 0x80024DC4 and 0x8002526C the digit and control rows use 0x6C(sp). The lower strokes of the arrows use 0x60(sp). **guess:** the letter and digit macros compute the signed baseline after the horizontal distance and put it in a `Point` for drawing. Taking the short directly at the draw call moves nine operands to 0x64 and 0x66. Passing a separately narrowed int directly to that call removes the move at 0x80024D54.
* In `func_80021190` the frame uses columns of width 32 and rows of height 16. The terminator at 0x800212C4 is an indexed byte store with displacement 0x260. The index varies with the frame width even though the same start is passed for both horizontal edges. See `build/export/asm/func_80021190.s`.

## Display lists and graphics task

* In `build/pal.bin`, subtract 0x80000400 from a RAM address to find its file offset. The 56 big-endian words at 0x800E8E30 point in order to distinct lists from 0x800E7FB0 up to the table. Each list starts with pipe sync and ends with the end-list command. Their lengths by row are 5, 8, 8, 9, 9, 9, 8, 8, 8, 8, 8, 10, 10 and 8 commands per column. `func_800BC6D0` selects a row by texture kind and a column by the fog bit and the test of `D_800D5BFC`. Identical lists still have different addresses. `tests/surfacecalls.py` checks all 56 pointers and draws synthetic nodes with the rebuilt table.
* `func_800BB848` transfers 16 bytes at 0x800E8F18 into the first directional light. The next word at 0x800E8F28 controls frame setup. The diffuse color has three known shorts at 0x800E8F34. Two alignment bytes and four inferred shorts precede the directions. See "Time and drawing". At 0x800E8F44 the renderer reads three shorts. In `src/save_and_input.c` case 32 the calls to the vector functions use three floats starting at the same address. `LightDirection` gives both views of the twelve bytes. Only the first direction is sent to the light.
* `func_800BBDD8` selects the viewport (0x800E8F60), geometry settings (0x800E8F70) and rasterizer settings (0x800E8F90). 0x800E9010 disables texturing. `func_800CB5E8` converts the split halves at 0x800E9078 to a matrix with diagonal 1/8, 1/8, 1/8, 1. `python tools/check.py --controls` runs the conversion, checks the viewport and tests the light and fog commands in `tests/framecalls.py`.
* In the graphics task at 0x800E9038 the 1,024-byte stack begins at 0x801900E0, followed by the 16,384-byte FIFO. 0x800BB6A8 and 0x800BB6C0 restore its bounds. Its end at 0x801944E0 is also the address of the view. The load at 0x800BBB70 reads `view.far` at offset 0x110. `func_800BD740` tests the area count against 31 at 0x800BD75C. The code uses 31 records of eight bytes from 0x80194618. The word at 0x801945FC and a 32nd area record at 0x80194710 are guesses. The yield buffer starts at 0x80194720 and the task gives its length as 0xC00.
* The task exposed a false rejection in `tools/sections.py`. Its data pointers to uninitialized buffers gave `invalid initializer relocation in .data`. The checker now accepts direct pointers to a named, checked local BSS object and an external reference to the start of another mapped BSS region. Both require zero addends. `tests/controls.py` includes offsets, an interior symbol and an incorrect FIFO end. BSS contributes no bytes to the sparse ELF. **guess:** boundaries between the rendering source files, buffer names and names for the material formulas.

## Sound driver and event storage

* The pointer at 0x800D11B8 is 0x800F0060. The dispatch code stores the frame interval at +0x4C at 0x800BF944. It stores the next interval at +0x50 at 0x800BF8E0 and updates the time at +0x54 at 0x800BF8E4 and 0x800BF8EC. This accounts for a player of 0x58 bytes, ending at the configuration passed to `func_800BF924`. That record takes 12 bytes and the two bank pointers follow at 0x800F00C4 and 0x800F00C8. See `src/audio/sound.h` and `func_80006618`.
* In `src/sound_driver.c` the 48 DMA buffers start at 0x800F0140. Each has two links, a device address, a frame number and a data pointer. The last buffer ends at 0x800F0500. `func_80006038` clears the heap storage and aligns its working pointer to 64 bytes. **guess:** the 0x500 bytes from 0x800F0510 to 0x800F0A10 hold 64 I/O records of 20 bytes, one per queue slot. The 108 bytes from 0x800F0060 end at 0x800F00CC. IDO rounds to 0x800F00D0. **guess:** eight unused bytes precede the audio manager at 0x800F00D8. A single double at 0x800F00D0 gives the same addresses. The heap header at 0x80112298 follows four bytes of alignment.
* `tests/dmacalls.py` invokes the callback returned by `func_800064E0`. A request ending exactly at the buffer end hits the cache, including a zero-length request there. `func_800064F8` frees entries when `lastUsed + 1` is below the frame counter `D_800F0500`, with unsigned arithmetic. New free entries follow the head. These examples skip hardware I/O.
* The 64-byte task at 0x800D11D0 begins with type 2 and flags 2. Its final two words name 0x400 bytes at 0x80195320, immediately after the graphics yield buffer. `func_80006268` sets the input length and pointer before submitting the task. The audio and graphics task code and data pointers do not establish the contents of the microcode. For the source boundaries of the sound files see "PAL intersection, aim and sound objects".
* `src/os/exception.c` posts event 15 and `func_800C0950` registers each queue and message in eight bytes. The 16 entries starting at 0x80195730 end at the task copy in `func_800C09C0` at 0x801957B0. The next 64 bytes lead to the VI manager at 0x801957F0.
* A 15-entry event table produced the same rounded section length as 16. The checker now verifies the end of the last object even in a section of length divisible by 16. `tests/controls.py` includes the short table and a short yield buffer. `tests/relocations.py` checks a three-float local against a 16-byte map. The map now excludes 45 bytes of trailing alignment across six files, among them `speeder.c`, `scheduler.c` and `os/vi_manager.c`.
* IDO finds a quoted header beside its source before searching include flags. Inlining probes write a temporary copy of the draft, which used to put the installed header first. `tests/inline_helpers.py` checks that an inline caller still resolves the type supplied by the draft header.

## Object boundaries and alignment

* `python tools/check.py --controls` rejects an eight-byte pair mapped as 16, nine camera flags in place of ten, and an invented word in the alignment before `D_80112D20`. IDO gives the same rounded section size in each case. The checker reads the sizes of initialized objects from the IDO listing, including anonymous copies of automatic initializers. It checks the gaps between objects against `docs/alignment.tsv`. A direct load at 0x800246D0 also catches an omitted `D_8018D0A4` even though IDO still puts the frames at 0x8018D0A8. Adjacent upper-immediate and memory instructions expose some cross-file references. This scan cannot rule out indirect uses.
* The compiler listings for `speeder.c`, `human.c`, `libc/print.c`, `libc/print_int.c`, `boss.c`, `scheduler.c`, `os/vi_manager.c` and `os/pi_manager.c` leave 2, 2, 11, 11, 1, 8, 8 and 8 bytes respectively at the ends of the former ranges. The map excludes those 51 bytes. `python tools/check.py --rebuild` reports the initialized byte count separately from BSS.
* `func_800210EC` stops at 15 frames. The frame and color arrays start at 0x8018D0A8 and 0x8018D128, so 16 frames fit. **guess:** there are also 16 colors. The last one is never written by this routine. `tests/framequeue.py` checks the limit and the adjacent render counters.
* The update at 0x80026050 through 0x80026078 uses the two words at 0x800DDE10. The actor settings from 0x800DDE20 through 0x800DDE4B include a halfword at 0x800DDE40. Instructions at 0x80027644, 0x8002764C, 0x80027654 and 0x80027670 access four halfwords spaced four bytes apart from 0x800DDE4C. The pitch and volume at 0x800DDE60 and 0x800DDE64 both start at 0.01f. **guess:** the original file boundaries.
* `func_800088A0` uses a limit of 80 at 0x80008BC8. The position, color and flag arrays start at 0x801126D0, 0x80112810 and 0x80112950. Their end at 0x801129A0 also appears at 0x80019A88. The three glyph ranges at 0x800D13A0 are byte pairs (11, 26), (1, 10) and (37, 14).
* `func_8000AFAC` saves ten active flags through 0x80112DCC, ten matrices from 0x80112DD0 and a 136-byte camera move at 0x80113050. `func_8000B160` adds the offset to the saved matrices on every restore. `tests/snapcalls.py` checks two successive offsets, equal and unequal targets and the pointer formed for index −1. `tests/os_calls.py` covers all 16 event registrations, delivery and receipt with the initial interrupt enable bit alternating by event number.

## Shared level state

* At 0x80019BC8 the destination is 0x80113100. At 0x80019BDC the copy loop sets its end 0xCFC bytes past its starting cursor. It reads from level offset 0x2F0 at 0x80019C20 and the next field, the near plane, is at 0xFEC. This accounts for all 3,324 bytes through 0x80113DFB. `func_80011990` writes the Z components of five rows 0x258 bytes apart at 0x800119B0 through 0x800119C0. **guess:** each row holds 50 positions. The 200 bytes at offset 0xBB8 are part of the copy. Their internal layout is unknown.
* The camera position at 0x80113DD0 and the six fields at 0x80113DE8, 0x80113DEC, 0x80113DF0, 0x80113DF4, 0x80113DF8 and 0x80113DFA all belong to this record. The halfword store at 0x80011A48 sets difficulty to 2. The menu also assigns that field. `level_state.h` holds the three-way selection, while the train and TIE code retain their own arithmetic for a fixed step per difficulty level.
* `func_800276B0` stores the player's answer at 0x8018D170 in the delay slot at 0x800279C0. The bike update forms the address of the last good pose at 0x8002A808 and 0x8002B534. It clears 0x8018D180 at 0x8002A844. IDO aligns the pose at 0x8018D188, leaving four bytes between the flag and the pose. **guess:** these two objects were in the same file.

* `tests/nodecalls.py` loads a synthetic level into rebuilt code, checks the entire copied record, then changes difficulty and option bits independently. It checks which fields reset, whether ceiling clamping runs and whether a second projection at the same time preserves the cached matrix.

## Bike, menu and boss storage

* The bike takes the addresses of thirteen three-float vectors from 0x8018D1F0 through 0x8018D2B0. For example, 0x80030328 forms the first address and 0x800302AC forms the last. IDO aligns each vector to eight bytes. The mapped run includes twelve four-byte gaps and ends before 0x8018D2BC. There is no identified object at 0x8018D1E0 through 0x8018D1EF.
* The fade at 0x8018D2C0 precedes the 512-byte save at 0x8018D2C8. `func_80036188` takes the name buffer at 0x8018D4E8 with a limit of 15. The edit path also copies a slot name into this buffer. **guess:** the buffer has the same 16-byte capacity as the slot name, followed by an unused short at 0x8018D4F8. An 18-byte buffer gave the same link. A 17-byte buffer required a different alignment row. Dropping just the short moved the next variable, read at 0x8003BC1C, from 0x8018D4FA to 0x8018D4F8. The stores at 0x800361A4 and 0x8003BC14 show the length at 0x8018D4FC and a flag at 0x8018D500. Their storage ends at 0x8018D504, followed by `boss.c` at 0x8018D510 after alignment.
* The load at 0x8003E0E8 uses 0x8018EB08, the height of the point passed to the ground query in `func_80051D84`. The 52 points whose address is formed at 0x800456A4 and 0x800456A8 use 108 bytes each. The call at 0x800456C8 gives `func_800055D8` that count and the two tables at 0x800DE8C8 and 0x800DEB38. The last point ends just before 0x8018EB00, the start of the floor point. **guess:** the floor point and the previous boss position belong in the same file as the values between them.
* The loads at 0x800AA0EC, 0x800AA5F0 and 0x800AA66C are of `D_80114558.count` at offset 8. The train player array follows this actor list. The hint pointers loaded at 0x80071960 and 0x80071988 are entries 9 and 2 of `D_800E280C`. The idle rate stores at 0x80073714 and 0x80073750 and the duration at 0x80073790 address the fields at offsets 0x10 and 0x18 of action 24. A pointer to that action preserves all 11,848 bytes of `func_80070A40`. Spelling out the indexed field in each statement adds one instruction.
* The descent value at 0x800DE728 has its own symbol in `boss.c`. A field at offset 0x48 in a single large union changes 16 words of `func_8004F858`, beginning at 0x800516C0. Both forms refer to the same storage. See the arm sequence below.

## Shot and particle rings, player and boss storage

* The two loops in `func_800199E4` copy six signed halfwords per array. The arrays at level offsets 0x2A8, 0x2B4 and 0x2C0 feed the shot cursor, first and end indices in that order. The three arrays at 0x2CC, 0x2D8 and 0x2E4 feed the particle first, cursor and last indices. The stores at 0x80019B3C, 0x80019B4C and 0x80019B5C show the order for the first particle group. `func_800324B0` wraps on equality with the end. `func_800645C0` wraps only after passing the last index. See `level_rings.h`.
* In `docs/sections.tsv` the boss storage through 0x8018F327 precedes the four floats at 0x8018F330. Each of the three 12-byte particle arrays starts on an eight-byte boundary. IDO leaves four bytes after each of the first two. The position vectors at 0x8018F3B8 and 0x8018F3D0 and the camera matrix at 0x8018F3F8 also require alignment. `docs/alignment.tsv` lists the internal gaps. The boss health, timer and kind at 0x8018F4BC through 0x8018F4C7 are shared by `func_8007AC64` and the HUD. `python tools/check.py --draft src/human.c` verifies this storage.

## Controller input and startup queues

* `python tools/check.py --show 80014550` shows a mask at 0x80114648, four-byte controller results at 0x80114638 and a byte cleared at 0x800D3EE8 if the scan finds no controller. The initialized byte is 1. `func_800145D4` writes the stick and button fields of the second input as well as the first on the fallback path. The reconstructed pair begins at 0x80114668. Its ownership by `save_and_input.c` is a guess. The last field of the first input starts at 0x8011467C.
* For IDO, choosing `D_80114668->mask` instead of `D_80114668[0].mask` can change the register for the same load. Replace the former with the latter in a draft of `src/bike.c` and run `python tools/check.py --draft FILE --show 8002A5FC`. At 0x8002B02C the draft uses $v0 while PAL uses $v1. The first difference is at 0x8002B00C. Seven units now access the input directly through `input.h`.
* In `src/os/thread_queue_remove.c`, the pointers at 0x800E9AD8 and 0x800E9ADC initially point to the two words 0 and −1 at 0x800E9AD0. `func_800BE940` puts this same end marker in both queue heads. The timer head at 0x800E9E90 points to 0x80197CC0. `tests/coldpad.py` checks the initial words in the linked image and exercises the PAL reset below and at 500 ms, repeated initialization and a busy serial interface. CP0, cache calls, yield and the device replies are simulated. `tests/ringcalls.py` checks allocation and wrap in all six groups from `level_rings.h`. Both run in `python tools/check.py --controls`.

## Startup memory and node matrices

* `func_80019120` and `func_800191BC` supply the idle and main stacks to `func_800C13B0`. The top addresses are 0x80114CC0 and 0x80116E70. The three addresses passed to `func_8001C2C0` from startup are spaced 80 bytes apart. The logging stubs leave their type and exact length uncertain. The 20-word records are marked `guess:`. The loader's initial stack below 0x80114A10 is outside the mapping.
* `python tools/check.py --show 800197D8` shows the four message counts, 50, 1, 1 and 16. The queues at 0x8013E330, 0x8013E348 and 0x8013E360 precede a 48-byte gap. The reset queue starts at 0x8013E3A8 followed by the four message arrays. The 48 bytes and the 20 bytes following the last message array are guesses. See "Main I/O layout".
* At 0x800BC330 through 0x800BC340 the cache call covers 0x27390 bytes starting at 0x80116FA0. This agrees with the two `Dynamic` banks selected in `func_800BB5F8`. The separate moving matrix banks start at 0x8013E518. `python tools/check.py --show 80019680` and `--show 800196A4` show the shifts by 6 for the matrix and 16 for the bank. At 0x8015E518 the static lookup has only the shift by 6. Address spacing to 0x80166518 allows up to 512 entries. The capacity of 512 is a guess. Only 117 slots have been observed in the level nodes.
* `tests/matrixcalls.py` calls the linked lookup and draw functions with synthetic nodes. It checks bank selection, conversion of signed values into high and low halfwords, dirty bits, nesting and the depth limit. The test probes static slot 511 as a boundary case. It cannot establish how many slots a level uses.

## Video modes and device queues

* In `build/pal.bin` take 28 records of 80 bytes from 0x800E9210, using 0x80000400 as the image base. The first bytes form the sequence 0 through 27. Entries 2 and 16 agree in full with the separate modes at 0x800E9E40 and 0x800E9170. `tests/vicalls.py` checks the same relationships in the rebuilt ELF. The 14-mode families and the macro boundaries in `src/os/vi_control.c` are guesses.
* `func_800C12A0` starts with two 48-byte contexts at 0x800E9100. The words at 0x800E9160 and 0x800E9164 point to the first and second. `func_80019120` selects PAL and sets both fields of the writable mode to yScale 0x35C and vStart 0x002F0260. `func_8001C2C8` restores 0x400 and 0x005F0239. The mode table stays intact. The audio rate calculation in `func_800BE9B0` uses signed division on the clock at 0x800E916C.
* `src/os/pi_manager.c` supplies the thread at 0x80196A00 and the top of a 0x1000-byte stack to `func_800C13B0`. Its manager queue has a one-message buffer at 0x80197BC8. The access queue at 0x80197D08 has its own one-message buffer at 0x80197D00. `src/os/pi_access.c` holds the PI lock separately from the SI lock. File boundaries are guesses.
* The controller pak code uses the 64 bytes at 0x80197D20. The debug thread at 0x80197E60 ends at 0x80198010. **guess:** The debug input buffer occupies the intervening 256 bytes. The exact length cannot be inferred from its users. See `src/os/debug_io.c`.

## Paths, display state and radar

* `func_8001C548` reads the matrices at 0x800D5C24, 0x800D5C64 and 0x800D5CA4. The rows multiply the descending powers of the segment parameter. Differentiating the first matrix once and twice gives the others with leading zero rows. `tests/splinecalls.py` computes the uniform cubic basis independently by the Cox–de Boor recursion and exercises the compiled path followers at forks, endpoints and zero tangents.
* The two float defaults at 0x800D12B8 and 0x800D12BC are 10 and 100. `func_800BBB48` writes the bounds used by `src/sound_play.c`. The five display words at 0x800D12E4 start with values 0, 1, 0, 0, 0. See `src/overlay_state.c`, `src/overlay.c` and the fade switches in `src/sequence.c`. The preceding zero at 0x800D12E0 is discussed under the overlay split. The display mode, rounded rate and frame count are halfwords at 0x800DDCF0, 0x800DDCF4 and 0x800DDCF8. The initial rate is 30. The original source file boundaries are guesses.
* `func_8009271C` collects up to 16 radar reports at 0x8018F7B8. `func_8009D33C` keeps up to 32 at 0x8018FB38. The latter computes the squared distance at offset 0x14 and replaces the first farthest entry only when the incoming distance is smaller. `tests/radarcalls.py` checks both limits and the behavior on ties and NaNs, including the consumer at 0x8008729C. It also runs the sender `func_80028708` through both callbacks.
* The cable test at 0x8008713C compares against nine. It does not confirm a tenth vector before 0x8018FAF0. See "The speeder object". The two trooper group arrays at 0x80190030 and 0x80190040 use the same index to associate a troop ID with its delay in `src/trooper.c`.

## Screen sizes and depth storage

* The four 10-byte records at 0x800D5BD4 start with width, height and pixel depth. Two entries give 320 by 240 and two give 640 by 480. The halfword at +6 selects both Bayer dithering in `func_800BB848` and the VI dither filter in `func_8001C2F0`. The role of the halfword at +8 remains uncertain. See `src/screen_size.c` and `src/screen.h`.
* `func_8001C244` compares the product against the word at 0x800D5C08, initially 76,800. `tests/vicalls.py` checks the equal-area request 384 by 200, rejects 321 by 240, and checks all three frame buffer addresses. At the two-tick countdown `func_8001C140` takes the positive-count branch and clears the pictures. The later comparison with two stays in the source.
* `func_8001C2F0` subtracts three successive image sizes from 0x80400000. At 320 by 240 by 16 bits, the three pointers are 0x803DA800, 0x803B5000 and 0x8038F800. The last pointer at 0x8018D010 is also the stream limit read by `func_8001AE78`. There is one array at 0x8018D008.
* `func_8001A2F4` rounds 0x80166518 up to 0x80166540 for the directory and depth image. `func_800BBF28` emits a 16-bit fill of the entire rectangle. At 320 by 240 the exclusive end is 0x8018BD40. The required extent includes the 40-byte skip and 153,600 bytes of image, leaving 24 bytes before the next object at 0x8018BD58. The extra space in `resource_load.c` and the file boundary before `screen_size.c` are guesses. `tests/displaycalls.py` verifies the directory address and `tests/vicalls.py` checks the generated clear commands.

## Tow cable points and the walker message

`func_80087464` writes the first point at 0x8018FA78. At 0x8008713C
`func_800870E8` compares the current count with nine before appending
a point. One initial contact and eight corner changes occupy 108 bytes.
The measured extent ends at 0x8018FAE4. No access establishes a tenth
point before the stores to `fallingEnd` at 0x800885B4, 0x800885B8 and
0x800885CC. The 12 bytes between them belong to the same object.
**guess:** a tenth point would fit here. See "The speeder object".

`python tools/check.py --controls` runs `tests/cablecalls.py`. It checks
attachment at altitude 54, the strict distance cutoffs of 170 and 250
on two difficulty settings, both directions around the four corners,
and release after a reversal. With nine points present the next advance
delivers `Trip` through `func_80026744` to `func_800B9180`. The walker’s
health becomes −1, the fall timer becomes 6 and the number of fallen
walkers increases. The synthetic actor list has one walker and volume
is zero. This test omits the frame update and the audio thread.

## Actor lists and level records

* In `func_8001AA0C` the loads at 0x8001AA88 and 0x8001AA78 select the directory entries at +0x40 and +0xC0 of 0x80001270. The load address is 0x80198010. The pointer map at +0x3C is used by `func_80019DE4`. At 0x80019A7C the actor list table comes from +0x2A4 of the relocated state. The count, stride and first record are at +8, +0xC and +0x10 of each header. See 0x800266F4, 0x80026704 and 0x800266F8.
* A local metadata audit found 41 headers in each of 32 directory slots, covering 4,838 records in total. `func_80011DB4` installs 38 kinds. The remaining three, `BmbC`, `CrgC` and `OutR`, have count zero throughout. `tests/listcalls.py` changes the table order, runs the compiled lookup and installation twice, and checks all the callback values without invoking them. The 48-byte gaps are discussed under the actor list layout below.
* `python tools/check.py --controls` also measures the 38 actor types with IDO in their own source files. A one-element array at +0xAC of `Doly` gives size 0xC8 and still reproduces all 696 bytes of `func_80061860`. The actual stride is 0x26C. The interpreter loads the index at 0x800618C8, multiplies by 0x1C at 0x800618CC and reads the kind at +0xAC at 0x800618D8. **guess:** the tail holds 16 steps. Of 35 records, two have the script flag set at load time and both have `STEP_END` at index 8. In `tests/stepcalls.py` a synthetic jump to 14 advances to 15, and a jump to −1 restarts at zero. The test checks strict time and distance thresholds, a camera move, and directed and broadcast messages with two adjacent records.
* A local audit followed the marked pointers in the initialized records. In directory slot 6 all ten `Astr` records (stride 0xDC) point from +0xD8 to one `Stft` (stride 0x254). In slots 6 and 29, `Stft` +0x220 points to `Chor` (stride 0x174). In slot 30 the same field is a marked null. These are initial values. Gameplay can change them.
* `Chor` +0x60 holds a path. The path index at +0x6C is used at 0x8005A500, and 0x8005A758 and 0x8005A7D8 advance by ten modulo 80. The `SDKt` request at 0x8005A87C supplies the number narrowed at 0x80028F40. `KChk` reaches the fighter through 0x80028750. At 0x8009DBD8 the fighter loads the turret, compares the full path point and may send `KKil` at 0x8009DBF8. This clears the drone's active word at 0x80028F38. `tests/radarcalls.py` checks both widths and the reply. The message occupies three words beginning at sp+0x38 in the sender.

## Matrix indices in the levels

A local audit followed the marked node links through all 32 directory slots. The 8,232 moving nodes (0xD065) use indices 0 through 925, with the largest in slot 4. The 748 static nodes (0xD064) use indices 0 through 116, with the largest in slot 17. The calls at 0x800BC90C and 0x800BCAA8 load the index from +0x44 in their delay slots. The bank stride establishes 1,024 moving matrices per bank. For the static matrices 7,488 bytes suffice. The remaining 25,280 bytes up to 0x80166518 have no established owner. `tests/matrixcalls.py` guards the byte after the last observed static matrix at 0x80160258 and checks the address calculation at 117 and 511 separately.

## Initial values and the Controller Pak list

* The stores at 0x8001ACD0, 0x8001AD2C and 0x8001AD34 address a halfword at 0x800D5B84, a byte at 0x800D5B74 and a halfword at 0x800D5B78. Their starting values are 1, 0 and -1. The pointer at 0x800D5B8C initially names the first dynamic bank, 0x80116FA0. The store at 0x800BB638 changes it. See `src/resource_load.c`. **guess:** ownership of the small data groups between 0x800D5AB0 and 0x800D5B90 follows their users. Gaps between the mapped groups remain unassigned.
* `func_8001BD50` checks the row against 16 at 0x8001BD5C. For a file row, the loads starting at 0x8001BD90 use a word per status at 0x8018CFC0, and 0x8001BDD0 addresses 32-byte records starting at 0x8018CDC0. Sixteen records and sixteen status words occupy 576 bytes ending just before 0x8018D000. The file names contain up to 16 encoded characters.
* The table reads at 0x8001BE9C, 0x8001BEC8 and 0x8001BECC use signed pixel offsets, unsigned lengths and text pointers. The pointers address 0x800EAA80, 0x800EAA88 and 0x800EAA94. The lengths are 7, 8 and 6. The offsets are 8 pixels right on the same line, ten lines above, or ten below at 640 pixels per line. See the narrow space in `func_8000B6FC` and the alphabet mapping in `func_8000B84C`. `python tools/check.py --controls` runs `tests/pakcalls.py` with a synthetic font and checks both the label lengths and the resulting pixels. An extra count at a string terminator can leave the pixels unchanged.
* The store at 0x8001C0F0 sets 0x800D5BAC when port 0 is absent. **guess:** the port check belongs with the adjacent Pak menu functions. `tests/mainpad.py` exercises the selection path through the linked controller startup. The list and free-space tests call only the exact drawing and text routines. They do not model a controller or establish whether the game can enter the file menu.

## Whole-stream reads and the adaptive tree

At 0x8001B344, `func_8001B2E8` calls `func_80000DA0`. The whole-stream path uses the same workspace and distance tables as startup. `python tools/check.py --controls` exercises both formats in `tests/wholecalls.py`. A synthetic stream takes the initial root weight of 314 to 0x8000. Token 32,455 triggers the rebuild. The check compares the decoded bytes and final root weight after additional symbols, overlapping copies and all six distance prefix lengths. A separate flag stream checks the 4,096-byte history window wrapping. These calls use the linked C tables and synthetic buffers in place of level files.

## The stage 1 handoff in slot 27

An inspection of the original directory found seven Boss records in five of the 32 directory slots, with a stride of 0x7C8. The slot 27 `glad` record and `Dfob[41]` (ID 42) initially point to one another. The target and lock are `Humn[0]`. The pointer at +0x9C of the home object leads to `Info[24]`. In two bounded PAL runs, the startup request reached state 10 and the handoff sent `Mort` to that Info record. In a separate test, state 0 chose state 5 at distance 40 with sight and no cooldown. At 41 it re-entered state 0, sent `Glad` and checked sight again. The synthetic inputs and substituted helpers establish conditional behavior only. Both sight outcomes join at 0x8004AD9C.

## Option rows, pause and text

The level and requirement lists at 0x800DE118 and 0x800DE128 have ten bytes
each. The intro list at 0x800DE13C has seven. The label tables at 0x800DE158,
0x800DE178 and 0x800DE18C hold 8, 5 and 22 pointers respectively.
`func_80021420` gets the first and third bases at 0x800222F4 and 0x8002232C.
The first table ends in an empty string after seven nonempty entries.
The short directive and the two empty strings at 0x800EB840, 0x800EB844 and
0x800EB848 come from `menu_tables.c`. The other targets are external.
`func_800359F0` sets the short at 0x800DE280 to 2. When picture zero takes
this selection it resets the short to its initial -1. See `func_8003CFDC`
in `menu.c`. The four intervening pointers at 0x800DE284 are outside both
mappings. Where the boundaries below allow it, the split into files is a
guess.

`D_800DE1E4` holds seven rows of nine shorts. The value 125 marks the
end of the choices in each row. Two alignment bytes precede the seven
coordinate pairs at 0x800DE264. The main menu uses rows 0 through 5.
The pause code in `func_800147C4` can also select row 6. The code at
0x800222F8 sets up the coordinate pointer. `tests/optioncalls.py`
observes the last pair (90, 150) at 0x800DE27C and the last choice
20 at 0x800DE25E during drawing. The bike cycles through 0, 2 and 4
without a table lookup.

On a backward step from zero, the four-bit selection becomes 15.
Both handlers read the resulting short before testing the limit.
See 0x8003CB78 and 0x8003CB84, and the pause path from 0x800177F4.
The first six reads fall in later rows. On the last row this goes outside
the array and reads 0x800DE26E, the third coordinate pair's Y value of 90.
Setting this to 125 in the linked example changes the wrap from 7 to 0.
This is specific to the PAL layout. The C subscripts are out of bounds.
The test records the actual read sequence through both handlers and the
drawing calls with a synthetic font.

`D_800DDCFC` and `D_800DDD0C` hold four secret labels and 48 control
labels. The 52 pointers have 35 different targets, all nonempty. The first
points to 0x800D40B4. At 0x80022ADC and 0x80022B20 the word at 0x800DDD10
is entry 1. See also 0x800229F4, 0x80022A98 and 0x80022CD8 for entries 0,
2 and the indexed read. Keeping one pointer for all four forms and using
the same alpha local after the fade subtraction preserves all 6,732 bytes
of `func_80021420`. The original local names are a guess.

Each font starts with an image pointer and a short line height. The 95
records of 14 bytes from offset 6 end exactly at the next object. Reading
the verified image with `tools/rom.py` at 0x800D33D0 and 0x800D3908 gives
image addresses 0x800D13C8 and 0x800D23D0, line heights 13 and 16 and
maximum right and bottom coordinates (64, 128) and (60, 120). The font
records and images stay external. `func_8000D830` selects the second font
for index 3 and the first otherwise. Both font pointers at 0x800D3E70
and 0x800D3E74 start on the first font. `func_8000D820` sets line spacing.

`tests/glyphcalls.py` exercises both fonts with synthetic records, the
ten RGB triples at 0x800D3E44, alpha, outlines, shadows, wrapping at 300
and the emitted texture rectangles at two screen sizes. The shorts at
The last bitmap variable ends before 0x801130E8. After rounding to
0x801130F0, four bytes precede the first glyph bound. **guess:** a
four-byte array starts the object. An integer gave the same link.
The halfwords at 0x801130F4 through 0x801130FA hold top, bottom, left and right for the
clipping call to `func_800BD740`. Run `python tools/check.py --controls`.

## Menu object boundaries

The string at 0x800EB894, used at 0x80037FC4, precedes the double at
0x800EB9A8, used at 0x80035D3C. The remaining starts through 0x8003D6E4
fall between 16-byte boundaries. IDO would move an object beginning at
0x8003CFDC to 0x8003CFE0. Grouping 15 functions in `menu.c` reproduces
0x80035A00 through 0x8003D71F in the relocatable link.

**guess:** `func_8003D720` and `func_8003D7E0` stay in `menu_picture.c`.
Both are aligned. The link leaves their original grouping uncertain.
The pointers at 0x800DE284, 0x800DE288 and 0x800DE28C target 0x800D46FC,
0x800D4638 and 0x800D4518. The fourth points to an empty literal at
0x800EB84C. No direct use of this table was found. It stays outside
the map.

The ten values from 0x800DE294 through 0x800DE2B9 are in
`menu_state.c`. `menu.c` uses all ten, `func_800147C4` uses 0x800DE2AC
and `func_80024208` uses 0x800DE294. The two functions of
`menu_picture.c` use none. `docs/data-units.tsv` names the instructions.
**guess:** a separate file. IDO would round its start up to 0x800DE2A0.
In PAL at least the three words before that address share an object
with the pointer at 0x800DE290. Directly in front of the data of
`menu.c` the values would pull its first short from 0x800DE2C0 to
0x800DE2BC. The physical join with `menu_tables.c` remains open.

## Sequence and camera state

The first 28 bytes at 0x800DFA60 include the credits flag (1 at 0x800DFA68),
the next sprite slot (initially 0 at 0x800DFA6C) and the two skip counters
at 0x800DFA70. `sequence.c` resets the sprite slot to 28 and
increments it per entry. After the 12 bytes of playback state at 0x800DFA7C the map ends.
The separate float at 0x800E17CC starts at
100000.0 and receives the camera distance at 0x80062508 and 0x80062B18.
The text between these ranges is outside both mappings.

## Kinds of pickups in the levels

After each of the 32 directory slots was loaded in a bounded run, the list
'Dfob' held 909 records of stride 0xA4 in 13 of them. The word at +0x88
selects the pickup. Its values were 0, 1, 2, 3, 5, 8, 11, 13 through 17 and
21. The code of the player on foot also handles 4, 6, 9, 10, 19 and 20, which
no level has. Both keys (8 and 11) lie in slot 25. `func_8005B684` hides
records by difficulty and leaves the word unchanged.

## Troop subtype and shot selection

The low four bits at Trop +0x74 select the subtype. Reading the initial
relocations in the original directory yielded 212 rows
of stride 0x120 in ten of the 32 directory slots, with mutual links at
Trop +0x70 and Dfob +0x98. The counts for kinds 0 through 6 are
171, 9, 10, 14, 8, 0 and 0. The projectile ring numbers in that order
are 0, 3, 3, 0, 0, 3 and 3. Only kind 2 bypasses the trace at 0x800B273C.

The bounded test calls covered 13 launches,
two motion exits, five caller stops and two impacts. Both impacts on
a kind 2 receiver did damage. Only sender 1 updated 0x800E7328 and
requested the hit sound. These synthetic paths do not establish that
kinds 5 and 6 occur in play.

## Pause controls and save defaults

The pause and input fields at 0x800D3ED0 through 0x800D3EF7 include
two signed steps, two hold flags, two timers and a cursor at 0x800D3EEC.
See `src/pause.h`, `func_80014550` and `func_800147C4`. The placement
of these fields in `pause_state.c` and the following tables in
`save_and_input.c` is a guess. The gap after the diagram slide value at
0x800D3EFC (0x800D3F00..0x800D3F07) remains outside the mappings;
0x800D3EF8 and 0x800D3EFC are mapped in `pause_state.c`
(see "Controller selection, save slots and debug display").

The word at 0x800D3F08 points to a three-character string at 0x800EA200.
Its role is unknown. The arrays at 0x800D3F0C and 0x800D3F20 have five
and four pointers. `func_80021420` stops at the two empty strings at
0x800EA204 and 0x800EA208. The next 34 strings start at 0x800EA20C
through 0x800EA480, in the order of the pointers at 0x800D3F3C.
They all end before the next start, including the first slot name at
0x800EA498. These are writable labels. For example, `func_800147C4`
formats the label at index 4 in place and stores its flag at 0x80015760.

`tests/pausecalls.py` runs 25 linked routines. The cases include a missing
controller, resetting a save slot, the cursor and repeat delay through
quit cancellation, three or four visible pause labels and wrapping
the debug cursor from 0 to 33 and back. The slider flag remains clear
at 0.5 and is set at 1.0. The test checks the label at both limits
and at 0.5. It supplies synthetic external labels and a blank font.

## Reading level pointers through the peripheral interface

`tests/levelpi.py` checks 11 compiled routines and the two assembled interrupt
helpers at 0x800C4BE0 and 0x800C4C00. Both helpers come from the linked ELF.
The simulated processor intercepts only their hardware operations.
The test simulates the processor status register, PI registers and a
cartridge holding synthetic texture records. Run
`python tools/check.py --controls`. This checks register accesses
and results, with no claim about hardware timing.

The first `func_800C1C80` read initializes the single-message queue
at 0x80197D08. During a protected read the queue is empty. On return
its valid count is one. `func_800C99E0` waits for the low two busy bits
to clear before reading the word. `func_8001972C` copies the high bytes
of a partial last word. Two texture indices with the same offset occupy
different cache slots in `func_80019CF0`. The word between the offsets
and the sizes is skipped.

`func_80019DE4` clears 4,000 pointers and reads a four-word header even
when the level state is null. Each 128 bytes of state or fraction thereof
needs a 32-bit mask, most significant bit first. Only complete words are
relocated. A size of 129 needs two masks and processes 32 words. Tags 1
through 8 address level arrays, tag 9 selects a texture, and other marked
nonzero words are relative to the data after the masks. The texture heap
ends on a 16-byte boundary.

## Push history

The three stores in `func_800756F8` write a vector at 0x800E28F0 plus
12 times the index at 0x800E2934. The index wraps after slot 4.
`func_80075750` clamps the upward component to zero before it drops
short vectors and normalizes the others. It projects away opposing
velocity only when the dot product is negative. `tests/pushcalls.py`
exercises wraparound, cancellation and unequal lengths in the linked C.
The preceding pointer at 0x800E28EC is the start passed to `func_8007547C`
by `func_800756A4`. The two floats at 0x800E292C and 0x800E2930 are both
1.0 in the unpacked image. The test verifies both initial values, replaces them with a guard and checks that the fifth slot is the last one written.

## Delay settings and envelope rates

The switch in `func_800C5930` selects delay settings beginning at
0x800E9B10. Each preset starts with the section count and the length
in samples. Each section consumes eight signed words. The default at
0x800E9C78 supplies two zeros, so the loop consumes no rows. The
following 32 bytes are unmapped. In `tests/fxcalls.py` the built-in
settings and one synthetic preset exercise the allocator, resampler
state setup and low-pass coefficient calculation.

The 128 gain halfwords at 0x800E9CA0 agree with
`round(32767 * cos(i * pi / 254))`. The eight doubles at 0x800E9DA0
agree with `log2((i + 8.5) / 16)` rounded to six decimal places.
The private rate helper `func_800C6F84` takes its initial and target
levels in $f16 and $f14, its duration in $a0 and the fraction pointer
in $s1. See 0x800C6F88, 0x800C6F90 and 0x800C6FA4. The linked test
covers each logarithm interval and both zero-duration results.
It generates no audio.

The pending read and write flags at 0x800E9B04 and 0x800E9B08 are
zero on entry to the main image. See `func_800C4C60`. The checker
compares these two initializers in the C model. Both enter the
sparse ELF alongside the assembled exception routines.
The address of the cartridge callback alone does not establish a table size.

### Shared shot position and overlay geometry

The shot offset at 0x800E3078 starts at (0, 0, -1). See
`func_8009FD98` at 0x8009FEF8, 0x800A0610 and 0x800A0790.
The group 4 path sets it to (±12, 10, ±5.6). A later fighter
can use that offset relative to its own position. The copy at
0x800A0580 takes the matrix from the fighter at +0x20 and puts it
on the stack at +0x74 for a forward shot. The caller does not turn
the fighter there. See `mat4Copy` and `tests/tiefirecalls.py`.

In `func_800088A0` the fade at 0x800D1328 and the bars at
0x800D1350 point to one tile at 0x800D1320. The 16 by 1 image
it references at 0x800D1300 stays external. In the linked test the
lower bar starts at y = 155 in both screen modes. Its bottom edge
moves from 239 to 325 and the top bar's bottom edge from 16 to 32.
The fade extends to (319, 239) or (639, 479). `tests/overlaycalls.py`
checks the display list commands with a placeholder image. It does
not draw pixels. Run `python tools/check.py --controls` for both tests.

### Contact recording and heap bounds

The words at 0x800D1180 and 0x800D1184 start at 0 and 1. The checks
at 0x80002838 and 0x800022AC therefore allow a back-face contact
for a sphere and skip it for a ray. At 0x80002560, a separate flag
controls recording. The signed count at 0x800D1188 must be below
63 (0x80002588). Entry 62 at 0x800F0048 ends just before 0x800F0054.
The last 12 bytes before the sound player are outside the map.
The limit applies to recording. A closer hit still updates the result
when the record is full. See `tests/contacts.py`.

`func_80006038` aligns the buffer beginning at 0x800F0B28 up to
0x800F0B40 and passes 0x21728 bytes to `func_800BE970`. IDO aligns
the 16-byte heap descriptor at 0x80112298 after the base pointer
at 0x80112290. `func_800BE820` rounds allocations to multiples of
16. See `tests/dmacalls.py` for an exact fit, a request with only
eight bytes left and an initially unaligned buffer. Both checks run
in `python tools/check.py --controls`.

## From the loader handoff to the main thread

* `tests/startup.py` checks the stack pointer (`0x801149E0`) and return address (`0x80001258`) at `0x80019120`. `tests/firstboot.py` starts a separate run there with the same registers. In `python tools/check.py --controls` the test links 30 matched C entries and supplies 14 PAL helper routines only to the emulator. It also reads the exception vector prefix from the verified image. IDO supplies the interrupt mask table. No helper gains a C match from this test.
* `func_800C0690` waits for the serial interface before setting bit 3 of the PIF word. It copies 16 bytes to each vector at RAM offsets 0, 0x80, 0x100 and 0x180. The test observes 25 data cache operations and 13 instruction cache operations over 0x190 bytes. Clock selection clears the low four bits before testing for zero. If zero, the initial 62,500,000 applies. The selected clock is multiplied by three and divided by four. A warm reset preserves the 64 bytes at `0x8000031C`.
* In the synthetic runs, thread 1 starts at `0x800191BC` with priority 10. The VI and PI managers start at priorities 254 and 150, then wait on the queues at `0x801969A0` and `0x80116F80` respectively. Each time the idle thread resumes at `0x800C1C64`. After the priority drop, `D_800D5B60 == 0` lets thread 3 reach `0x80019308`. With the flag set it remains stopped and idle reaches `0x800192A4`. The test stops at those boundaries. Device replies and scanlines are simulated, and it makes no timing claim.

## Task dispatch and the arm sequence

* At 0x80051BE4 and 0x80051CA8, `func_80051A44` passes the boss's task list at +0x5F8 to `func_8000547C`. At 0x800054D0..0x800054DC the dispatcher selects the table at 0x800D1190, uses a 0x2C task stride and reads the order at +0xB0. The table has a null entry and five functions. `func_8003EBE0` is absent. The limit at 0x80005538 is 6. A due task of kind 6 can acquire a new timestamp without a call. A priority change affects the order on the next update. `tests/taskcalls.py` exercises the table linked from C, including the five indirect calls. The original sort can read the halfword before the order array when the index reaches zero.
* The 19-entry arm sequence starting at 0x800DE6E0 belongs to `load`. The tag 0x6C6F6164 at 0x80052714..0x8005271C selects the call of `func_8004F084` at 0x80052778. Its calls at 0x8004F660 and 0x8004F754 are the only indexed direct calls of `func_8003EDD0`. That routine checks 19 at 0x8003F260. See also the overlap at 0x800DE728.

## Empty conditional bodies in the PAL build

The binary establishes which instructions the compiler emitted. It cannot identify a discarded
comparison or tell us whether somebody removed an action during development. For example, the
empty arrival check in `func_800470A8` and the empty visibility check in `func_800B2B14`
affect the code that IDO generates. Removing just those checks shortens their functions by 36 and
56 bytes respectively. A separate compilation experiment removed eight
empty checks individually in seven previously matching functions. Each edit changed the length.

The six conditions below are **guess:** reconstructions. Each refers to a value the surrounding
code already checks. `python tools/check.py --controls` removes each predicate in a private draft,
leaving an empty compound statement. This tests that each one matters to the compiler. Several
source expressions give identical instructions, so these checks cannot recover the spelling of
the original condition. The examples below share no additional run-time action.

* In `func_8004A1B0` the branch at 0x8004AD94 jumps over its own delay slot to the next
  branch at 0x8004AD9C. The stage 1 movement code in `func_8004F858` compares the goal distance
  with `tasks->unkEC`. Stage 2 already uses the complementary test in the decision code.
  This makes a lost-sight arrival check plausible. A test of clip completion also fits. Neither
  version implies that the fallback requests a state change.
* In `func_80086C68` the load at 0x80086C84 places 1 in `$a1` for the branch at 0x80086C88.
  The main gun update distinguishes search from fire, and the late update turns in either state.
  A separate search check using the cached state accounts for the register choice. A test of
  `gun->timer == 1` can give the same bytes. `tests/gunturns.py` compares both turn paths.
* In `func_8003E168` the low and high rays share one actor output. The low result gates the
  actor check and both distances gate the final decision. Testing the high ray before the low
  ray accounts for the zero in `$f2` at 0x8003E490 and the two later zero loads. Reversing the
  discarded test also matches. `tests/sightboard.py` exercises both rays and the case where a
  short second ray leaves the first actor in the output.
* In `func_800B20C0` the trace writes `hitActor`, which the firing decision compares with
  the target. Kind 2 skips the trace. An empty actor check after the call puts the common
  kind reload at 0x800B2758. A distance check also works. The live decision still allows
  a nonpositive distance independently of the actor.
* All six callers of `func_800BBBE4` pass one light. Only the first direction is updated.
  A count check explains why no incoming count is saved and why the three pointer saves occur
  only when updates are enabled. Clamping a subsequently unused count also fits. In
  `tests/lightcalls.py` the compiled update accepts several counts, writes the direction before
  reading aliased colors, and leaves all four argument slots untouched when frozen.

* In `func_800620C4` the close-camera path already sets `isClose`. It clears a second word at
  0x80062594 before a possible upward trace. Both traces use the same zero actor mode. A flag for
  whether the second trace ran explains the clear with no later load. Setting a height-adjusted
  flag after handling the hit or miss gives identical bytes. In a local test, 19 of
  30 synthetic PAL and compiled runs reached the square root, 16 made the upward query and none
  read the cleared slot. The 3 skipped queries demonstrate why the clear alone cannot prove
  that an upward trace occurred.

## Probe waypoint lifetime

`python tools/check.py --show 80084860` shows an index in `$a1`, its product with 12 in `$v1`
and the indexed base in `$v0`. The code at 0x80084BC4 and 0x80084BD8 saves and restores the
product around `vec3Length`. A later arrival writes the newly chosen index at 0x80084C2C.
No instruction there needs the old product. In nine local waypoint runs,
the reloads yielded 0, 12 and 24. Changing the reloaded register left all observed results unchanged.

* **guess:** the first empty condition distinguished `PROBE_MOVE` after reading the index.
  The main update in `func_80082CC0` has a separate timer and transition for that state.
  A stopped-speed or nonpositive-reach test also gives the PAL bytes.
* **guess:** the second checked exact horizontal arrival before choosing a new waypoint.
  The wake handler in `func_80084EF8` gives all three places the same height and varies X and Y.
  The hover step changes Z. Comparing against the old position also matches. Testing waypoint
  height against ground and position matches with `waypoint = probe->places + place`. Using
  the cached `places` instead for that height test changes four instructions.
* Without the first condition, eight register choices differ. Without the second, the save
  and reload disappear. An IDO trace for the isolated function
  puts the index in blocks 28 and 30 with priority 1, below
  the product in 30 and 32 with priority 1.5. Without the first check the index stays
  in one block with priority 2. Thus the product can win `$v1` even with just one waypoint
  array. The earlier hypothesis that three arrays were necessary was too strong.

`tests/probecalls.py` checks arrival, movement exactly at the reach boundary, all three choices
of next waypoint, head angle wrap, terrain height and state gates. `tests/shotedges.py` covers
the trooper firing decision with real collision, shot allocation and sound request routines.
These tests use synthetic game state and the compiled C code.

## Cable direction and release

`python tools/check.py --show 80087B00` shows the two `vec3Length` calls at 0x80087D1C
and 0x80088054 using the same vector at 0xD0(sp). The first scale loads all three
components through `$f6`. The second uses `$f16`, `$f18` and `$f14`. At 0x80088280 the
branch tests the direction toward the midpoint. The stores of normalized Z are at
0x80088294 and 0x800882DC on the two paths.

**guess:** a local pointer advanced over the original direction, then moved back for an
empty facing check after constructing the bend. The release code uses a three-component
projection. The attachment search also uses a planar projection. The full and horizontal
versions of the earlier check both compile identically. Removing it changes 395 words.
The check does not imply a straight-line release rule.

`tests/towbend.py` exercises both signs of disagreement between the two projections and
the exactly perpendicular midpoint case. It also checks the length and height limits,
corner changes and beam subdivision with compiled routines. A separate bounded comparison
covered 93 synthetic cases with sound muted and PAL callees.
The straight-line dot was positive on 22 continuations. The second projection released
on three paths. The trace reached 37 of 47 vector stores.

`tests/gladview.py` records calls to `func_80040478` at entry, without applying the requested
transition. No compiled function can be replaced by this observer. In its stage 1 lost-sight
cases the decision routine requests no transition and reads neither distance field from the
task list. `tests/closecamera.py` counts entries to the real trace routine. With a direction
of (0, 0.8, -0.6) and ordinary distance bits 0x3FF5C296 the camera height exactly equals the
proposed height. Changing `<` to `<=` causes a second trace with no visible position change.
The test distinguishes the two by counting calls.

## Stack storage with unidentified contents

Storage inferred from verified gaps is marked `guess:`. The offsets alone cannot establish the original declarations.
`python tools/check.py --show ITEM` on each of `80028708`, `8001C0A4`,
`80021190`, `800AF074`, `800B1EE4` and `80040478` shows the instructions.
Offsets below are hexadecimal relative to the adjusted
stack pointer. Each range excludes its end. These are bounds from the machine
code. Array types, grouping and the division between locals and alignment are
guesses. The 12 deletion cases in `tests/controls.py` each omit one declaration
and require a binary difference.

| Function | Frame | Locations used by PAL | Regions without an identified use |
| --- | ---: | --- | --- |
| `80028708` | 78 | Saved return address at 14 and KChk at 38, 3C and 40 | [18,38), [44,78) |
| `8001C0A4` | E8 | Return address at 14, four six-byte pads at BC, message at E4 | [18,BC), [D4,E4) |
| `80021190` | 378 | The horizontal edge starts at 260. At 800212B8 the index is added to sp for the terminator at 800212C4. | [60,260) |
| `800AF074` | D8 | Return address at 14, ray at A8 and goal at C4 | [18,A8) |
| `800B1EE4` | E0 | Return address at 14, kind at 8C, ray at B0 and goal at CC | [18,8C), [90,B0) |
| `80040478` | 318 | The same path index is used at 2A4 across the searches. The output flag is at 2A0. | [264,268), [280,2A0), [2B8,2BC), [2C8,2CC) |

**guess:** Each marked declaration accounts for the remaining space after
the live C expressions and IDO's own allocations. In separate trials we changed
byte arrays to word arrays of equal size without changing the instructions. We also verified
the following alternatives with IDO.

* Two 256-byte character buffers give the same frame drawer. `func_80021420`
  uses two buffers of that size, but the drawer only passes one string to the
  renderer for both horizontal edges. `tests/glyphcalls.py` gives the two edge
  characters distinct synthetic texture origins and checks the rectangle positions,
  terminator, untouched space and empty second draw.
* Four controller status records fit at D4. The initialization call actually points
  at global status storage. `tests/mainpad.py` starts the main thread with synthetic
  serial replies and stops at 80019350. The controller test and subsequent selection
  can disagree when port 0 is absent and another port responds. It uses six PAL
  processor helpers in the emulator and delivers pending interrupts at blocking waits.
  `tests/radarcalls.py` checks the other message path. A path point of -1 suppresses
  KChk while -32768 is sent as a sign-extended word.
* The sight routines place their rays 0x30 bytes below the incoming stack pointer.
  The length first holds squared distance. The checks compare it with twice the
  sight field. The on-foot version skips the facing test for kinds 1 and 6.
  With the current declarations, reducing the 0x88-byte train array to 0x84 or
  the 0x6C-byte foot array to 0x68 still matches. IDO rounds both frame sizes.
  `tests/raypair.py` verifies the branches and guards the unaccessed ranges.

### Shared locals in the boss transition routine

Of 1,272 direct stack instructions in `func_80040478`, none addresses the four
marked regions. At 800457F8 and 800404FC the used offsets are 260 and 268.
At 800435C8 and 800434EC they are 27C and 2A0. At 8004243C and 80041864
they are 2B4 and 2BC. At 80042B70 and 80041E38 they are 2C4 and 2CC.
The second word at 2C0 is part of `command` by analogy with `func_8004A1B0`.
That grouping is also a guess. Two vectors and two floats give identical code
in place of the 32-byte array at 280.

The separate names in the previous source gave eleven displaced accesses.
PAL uses `next` at 2A4 (80043D00, 80043F74 and 800446DC), `point` at 2FC
(80044614 and 80044674), `ground` at 2F0 (800453C4 and 800453EC), `node`
at 260 (80045850 and 800458A8) and `player` at 26C (80045E64 and 80045EE4).
`func_80005724` can return before writing the flag and `func_80040018` can
return without a target. An old value at 2A0 can therefore reach `linkFlag`
in the compiled program. This does not establish a defined initial value in C.

`tests/bossentry.py` runs the compiled entry code in `func_80040478` eleven times.
It checks the four gaps and the flag that survives across calls. Its synthetic
paths show what IDO does with the old stack word. They cannot establish
the original declarations or make an uninitialized read portable.

## Controller and cartridge interrupts during startup

`python tools/check.py --boot` carries the [loader handoff](#passing-loader-state-to-main) into five synthetic cases at
`0x80019120`. Each keeps the same machine and threads until the stop.
The idle loop, graphics waits and frame boundaries allow simulated
devices to raise interrupts. The code at `0x80000180` and the VI and PI
managers deliver the messages.

| Controller and level | Timer | Serial | Cartridge | Graphics | Retrace | Thread dispatches | Selected port | Stop |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| Pak on port 0, cold, compressed | 1 | 8 | 4 | 0 | 0 | 45 | 0 | `0x80006198` |
| Port 0 absent, warm, raw | 0 | 10 | 4 | 2 | 0 | 48 | 2 | `0x800BBD4C` |
| No controller, warm, compressed | 0 | 2 | 4 | 1 | 0 | 31 | None | `0x800BBD4C` |
| Pak on port 0, cold, compressed, empty scene | 1 | 20 | 4 | 6 | 3 | 81 | 0 | `0x80019598` |
| No Pak on port 0, warm, raw, visible node | 0 | 18 | 4 | 18 | 2 | 84 | 0 | `0x80019598` |

The first five counts are interrupts. The clock runs at 46,875,000 ticks
per second. Cold cases start at 1,250,000 and reach the half-second
deadline at 23,437,500. Warm cases start at 31,250,000. Each SI command
takes a write and a read. Each cartridge transfer wakes the PI manager
twice. Simultaneous SP and DP completions require one interrupt per task.
Separate completions require two.

The transfers supply a synthetic 96-byte bank header, a 10,000-byte
level and two reads of the same archive for the directory and display
lists. The compressed level occupies 4,014 bytes with even padding,
or 4,012 in the two-pass case. It is staged at `0x8038E850` below
the pictures at `0x8038F800`. All cases place the level at `0x80198010`
with `0x8019A720` as the first address after it. `tests/bootlevel.py`
checks the pointer bitmap, shared resources, actor lists, difficulty
filter and camera. It reserves all 80 name slots. In the visible case
the root at `0x8019A660` gains a pointer to eight corners at `0x8019A6A0`
through the level's actual relocation pass.

`tests/firsttick.py` exercises both an advance of 6,250 ticks after
reset and a fixed Count. With room in the audio FIFO, `func_80013424`
calls `func_80006198`. A full FIFO adds `0x5F5B` to the retry time.
At equality the scheduler skips the status read. For an absent port 0,
`func_800147C4` clears the input on the first menu pass because
`func_8001C0A4` set `D_800D5BAC`. The next poll can still supply the
selected stick or the fallback buttons. For three frames, four polls
of port 0 cover a right edge, holding right while adding a downward
edge, and release. The test checks the buttons and repeat timers too.

`tests/firstdraw.py` follows four cases through `func_800BC3D0`.
The depth clear has 23 graphics commands. Enabling the additional color
clear with bit 1 of `LevelState` at +0xCF8 gives 26. The synthetic input
leaves bit 0 clear so these cases require no star data. The test checks
four packed matrices, light data, task descriptors, command words, buffer
guards and DMA requests. The signal processor receives a task at
`0x04000FC0` and a request for boot code at `0x04001000`.

With separate completions the CPU waits at `0x80013358` and `0x800133D0`.
With both pending at once, `func_800135D0` processes both messages during
the first wait. The test delivers bits 1 and 32 through the exception
vector, checks acknowledgements of 8 to SP status and 0x800 to MI mode,
and verifies messages 1 and 2 at `0x801145D8`. By `0x800BBD4C` the CPU
has reused the first 13 commands of the list and left the rest untouched.

The two longer runs submit the second pass asynchronously. The empty
scene takes 58 commands after the 23-command clear. The visible node
takes 65 and enables a third pass of 15 commands via bit 2 of the same
16-bit field. Over three frames the totals are 243 and 309 commands.
The tests follow `func_800BC4B0` into `func_800BB720`. On the first
swap the CPU clears 460,800 bytes to repeated 16-bit values of 1.
The three picture indices wrap while the two display-list banks alternate.
The simulation checks CPU submissions and signalling. It executes no
microcode and cannot check rasterized pixels.

`tests/retrace.py` drives interrupt bit 8 and checks the VI acknowledgement,
all 13 mode writes, message 3 and the resumed thread. Normally the origins
are `0x003DAA80`, `0x003B5280` and `0x0038FA80`. The horizontal start
register is zero for two presentations, then `0x00800300`. Skipping
the second retrace leaves the first picture busy. The test checks two
full polls before delivering an interrupt at `0x800C3520`. The next
origin is then `0x0038FA80` and the third frame finishes.

Each case compares the linked callers with two sets of OS helpers.
One uses the linked OS assembly and its relocated interrupt table.
The other redirects the calls to compiled C models at test addresses. It
models processor operations, interrupt entry and return, including
register capture and a separate scheduler stack. The comparison covers
caller order, processor operations, device accesses, thread dispatches,
final stack pointer and 4 MiB of RAM subject to `bootchain.normalize`.
That function verifies the vector copies and helper images separately
and excludes those representations, test scratch, unused stack space,
two manager argument words and unused caller-saved slots of the interrupted
idle loop. For VI interrupts, the test first checks every saved integer
register, LO and HI against the interrupted state and again on return.
`Video.normalize` then excludes caller scratch registers a0, a1, t0 and
t6, plus t1 and its scratch copy for the delayed poll. It also checks
and excludes a return-address spill in the VI manager's stack padding.
The PAL cache loops at `0x800BE5B4` and `0x800C206C`
correspond to calls to `func_800BF320` in C. Both runs must issue the
same cache operations. Unicorn uses O32 paired floating-point registers
except during `__ull_to_f`, where it requires FR=1 for `cvt.s.l`.
The compiled conversion runs to its return before the test restores FR.

`tests/levelsupply.py` checks the other decoder with a nonzero level
index, and `tests/levelfirst.py` includes the empty-directory case.
`tests/mainpad.py` and `tests/prefirst.py` isolate individual stages
with simplified interrupt delivery. These bounded simulations do not
measure interrupt latency, cache coherence or display timing.

`src/os/processor.c` generates the 64 halfwords at `0x800EF020` from
the six pairs of MI interrupt bits. `python tools/check.py --cpu` tests
the compiled table separately from the PAL reference. The controller,
timer and cartridge runs use the same compiled table. The rebuilt ELF
includes those 128 bytes alongside the assembled processor routines.

## Checking complete object files

In `src/bike_gang.c`, changing the assignment `dust = 0.6f` to `0.7f`
preserves the 5,988 instruction bytes of both functions. IDO still changes
a literal at `0x800EB790`. The first different byte is `0x800EB791`
(`19` becomes `33` in hex). `python tools/check.py --controls` rejects
this edit even though no direct load uses that copy. The same check
applies to a table read only from another file. An incomplete draft can
still establish a narrow load independently of an unfinished neighbour.

`tests/relocations.py` checks the distinction between an exclusive end
and a string that begins just outside the map. It also checks local
callback addresses, pointers into static BSS and two scaled indices
such as `tab[i + j - 1].b`. Two inputs scaled by 16 retain the 16-byte
step, so a displacement of -12 can address field +4. A displacement of
-28 fails the one-element bound.

`tests/static_callback.c` emits both `func_800C55D0` (68 bytes) and
`func_800C7B00` (52 bytes) exactly when the test assigns both to one
file. In the actual index the callback belongs to `src/audio/save.c`.
The checker rejects a second definition in `src/audio/filters.c`.
A local inline helper can leave a bare return. The diagnostic build
must connect it to a verified caller, including through other helpers.

## Calls across C files

`python tools/check.py --controls` changes the matrix call in
`func_8009AE38` to its old item ID. The address and instructions would
still agree, but IDO defines the callee as `mat4PreMultiply`. With the
old call the symbol remains unresolved when both objects are linked.
IDs still select items in the command line. Cross-file references use
the current C names. Linking 11 related objects with IDO `ld -r` in
A local link experiment found seven such obsolete names before the header
changes and none afterwards. That is a partial link. In particular
The later boss layout gives `D_800DE728` its own symbol. The address
of this last word is also used when the arm index reaches 18.


## Memory access order in the OS models

`python tools/check.py --os` observes the non-stack instructions in
1,832 copies and 100 clears in addition to checking results and guard
bytes without tracing. The copy reads each block before writing it,
in the direction chosen by the signed address comparison. The C follows
the same access order and widths for those copies. In 48 clears the
unaligned PAL prefix uses `swl`. The C uses a byte, a halfword or both.
The comparison checks the separate prefix and every subsequent access.
The recorded instructions give no bus timing. The copy needs a stack
frame in C. The assembly in `bcopy.s` and `bzero.s` preserves the PAL instructions.

The same run observes 19 queue operations. `func_800C5330` loads the
queue head, the new thread's priority once at 0x800C5334, then the
priority of each entry it passes. It loads the last link again at
0x800C5364 before the three stores. `func_800C5378` loads the head and
the first link, then stores the head. The C makes the same accesses in
the same order. The C models are in `thread_queue_insert.c` and the assembly is in `exception.s`.

It also observes 72 event deliveries. The posting path of `func_800C51B8`
loads each count once, at 0x800C51D4 and 0x800C51D8. It stores the message,
then the first loaded count plus one, and only then loads the waiting list
at 0x800C5238. The C makes the same accesses in the same order. This covers
the first 180 bytes. The coprocessor path at 0x800C526C is separate and the
assembler checks both paths together.

## Area, player, train and OS data

* `func_8000C820` tests the first two words at 0x800D13B0 and 0x800D13B4
  before changing the current area. The other two words hold area pointers.
  `python tools/check.py --draft src/area_collision.c` verifies four initial zeros.
* The halfword at 0x800E28D4 records held buttons. `src/human.c`
  tests it before starting the jet pack and changing weapons. The first
  view float is at 0x800E28D8. IDO aligns it past a two-byte gap.
  The range at 0x800E2220 includes the two initial multipliers, a double
  at 0x800E2230, then the starting fuel and health at 0x800E223C and
  0x800E2240. **guess:** the next word, 0xBF800000, is another float.
  It represents -1.0 and could instead be an integer with the same bits.
  No direct read has been identified. `python tools/check.py --draft src/human.c`
  checks the complete group. The controls change the sign of the unused word
  to verify that its bytes still count.
* **guess:** the four functions starting at 0x800A23E0 form a separate
  source file. `func_800A23E8` compares distance against the float at
  0x800E3260 and `func_800A2CD4` can replace it. The initial value is 50.
  With `src/chaser.c` before `src/train.c`, IDO `ld -r` places the next
  function 0xA90 bytes from the start, the next constants 0x30 bytes on
  and `D_800E3270` 16 bytes after the float. One file with three unused
  zero words would also fit the data. The split leaves them unmapped.
* Between the last instruction ending at 0x800CCC64 and `func_800CCC70`
  lie 12 zero bytes. IDO links `src/os/debug_io.c` and `src/os/debug_send.c`
  at the observed distance of 0x480 bytes. Keeping both in one object gave
  0x474. The second data group starts at 0x800E9EC0 with the values 0 and 1.
  The exception handler reads the former. It also checks the reset flag
  at 0x800E90F8 just after the counter rate. `python tools/check.py --draft
  src/os/debug_io.c --draft src/os/debug_send.c --draft src/os/system_init.c`
  checks the three units. The handler has its own check in
  `python tools/check.py --assembly`.

## Linking whole IDO objects

`python tools/check.py --link` runs the IDO linker on complete C objects in the orders listed in `tests/ido_link.py`. It supplies addresses for imports outside each group through an absolute symbol table that contributes no instructions or data. The linker takes `-non_shared -N -G 0`, the first text address with `-T` and the first initialized and uninitialized data addresses where needed with `-D` and `-B`. IDO sets the output global procedure sizes to zero, so the check reads sizes in the inputs and addresses in the linked image. It compares all of the resulting text, read-only and writable data including trailing alignment. BSS is checked for its extent and `SHT_NOBITS`. This check is independent of the sparse rebuild, which places verified functions individually. Alignment earns no function credit.

- `800C55D0..800C592F` contains the seven filter procedures. Reversing their definitions gives the PAL order at `-O3`. At `800C5D50..800C6D8F` the auxiliary bus ends at `800C5DE8` exclusive with eight zero bytes before the main bus. The two main bus functions at `800C5DF0` and `800C5E20` end exactly at `800C5F40`. The next four use the same load filter. The parameter handler assigns either `800C6114` or `800C65EC`, and the static helper at `800C64C0` stays with its caller. The resampler follows.
- guess: the split at `800C5F40` reflects the original units. There is no padding there. A combined reversed definition order puts the handlers before the main bus pull in this build. With a separate load filter, simply reversing all four definitions puts `800C6114` last. The chosen order places all nine procedures and the 64-byte read-only range starting at `800EEF80`. Other source organizations could give the same order.
- guess: `800CCDA0` belongs to a separate thread removal unit. The end of debug I/O at `800CCD94` exclusive leaves 12 zero bytes before it, and there are eight more at `800CCE98` before filter initialization. Keeping it with `800C4910` in `message_send_front.c` links the wrong procedure at `800CCDA0`. The linked group starts at `800CC7F0` and checks the debug data and BSS as well.
- The next group starts at `800CCEC0`. With the earlier `fx_bus.c` order all eight routines matched separately, but the definition intended for `800CCEC0` landed at `800CD28C`. Reordering those definitions places the bus and copy code with the switch table at `800EF1B0`. The integer and floating print groups start at `800CDB50` and `800CDE50`. These four independent links together cover every text byte through `800CEC1F`.

## Passing loader state to main

`python tools/check.py --boot` runs the seven compiled loader procedures with the supplied compressed program and the linked distance tables. The ROM header at `0x1E70` gives the halfwords `0x1000` and `1` at +4 and +6, then the input limits `0x2A40` and `0x84350`. The earlier synthetic header had zero at +4. The value is known, but its meaning is a guess. `tests/handoff.py` passes the first 16 bytes into the main test. The directory used after that is synthetic.

At `800010C4` the loader saves the return address at stack offset `0x14`. Its own zeroing loop covers this word at `801149F4`. At `80001250` the call and its delay slot give `PC=80019120`, `SP=801149E0` and `RA=80001258`. See `build/export/asm/func_800010C0.s` after `python tools/export.py`. The emulator transfers the integer registers and HI and LO. The hardware model supplies the initial CP0 and FPU controls.

The complete decoded 974,528 bytes start at `80001E40` and end just before `800EFD00`. `tests/startup.py` checks the hash, the full 4 MiB linear clear starting there, and the guard at `804EFD00` in a 5 MiB address space. The second machine takes the 3,212,032 cleared bytes below `80400000`. There is no assumption about mirroring above that limit. The directory gap and unselected main ranges receive no ROM contents. The linked test code, data and required PAL helpers are checked against the loader before placing the selected ranges. The decoder's eight live workspace pointers supersede their zero initializers. The C models occupy private simulator addresses only after the clear.

`--controls` runs both reset values and the startup hold case. It starts another transfer on nonzero memory to expose missing writes, checks the preserved directory gap, and rejects altered headers, registers, decoded bytes, pointers and cleared storage. Warm controller timing in the five longer cases is independent of the reset word at `8000030C`.

## The two audio frame returns

`python tools/check.py --link` places the AI length read at `800BEC40`, then all nine frame functions at `800BEC50..800BF31F`, with 16 read-only bytes at `800EEDF0`. The 1,760 text bytes include the four zeros before the frame object. `func_800BEC50` and `func_800BED90` each consist of a return and an empty delay slot. `800BED98` would be eight bytes off the alignment of a new object.

guess: `800BEC50` is the sample conversion shared by `800BEC58` and the loop in `800BED98`. `800BED90` finds the next player in that loop. Both disappear into their callers at `-O3`. The older layout placed two empty global functions in `output_left.c` and two private functions with the actual logic in `synth.c`. Repeating the conversion expression in `800BEC58` instead of calling the helper also matches all nine bodies individually, but puts a load at `800BEC50` in the IDO link. Exchanging the two helpers and their positions in the source can give the same linked bytes with different symbol locations. The private-function identities and names are inferences from the callers and file layout.

`python tools/check.py --controls` checks an ignored helper in `filter_init.c` and a pair of invented helpers in `dispatch.c` that would reduce the mask argument to the literal 1. In `tests/inline_units.py` an early return depending on a different argument leaves another fixed value untouched. Overwriting the argument, crossing a call or reentering the call block through a loop invalidates that inference. These diagnostics cover the tested propagation patterns. They cannot establish the exact source of every constant. The same test checks an extra function with and without a call from the event handler model. Selecting only the finished row must give the same result as selecting both rows.

## Longer links across the audio and Controller Pak units

`python tools/check.py --link` runs three additional links with IDO `ld -r`.
The linker joins complete objects and determines the relative addresses of functions.
`tools/ido_order.py` places the resulting text as a single piece and each input's
data and BSS at its listed address. It resolves MIPS word, jump and paired high
and low relocations before comparing all initialized bytes. These spans overlap
the final links above. Their lengths include alignment and do not add to the
function totals.

- `800C55D0..800C859F` covers 43 functions in 18 objects and 12,240 text bytes,
  including 112 alignment bytes. At `-O3` reversing the definitions of the three
  event functions puts `800C7BC0` first. The two auxiliary mixer routines end
  at `800C7AF8` exclusive, eight bytes before the save filter. Each voice command
  from `800C8180` through `800C84F0` follows a gap. The new file names are guesses.
  The definitions in `voice.c` illustrate one of several possible orders. The 32
  bytes at `800E9C80` lack a proven owner and remain outside the data map.
- `800C8600..800C982F` links the print and string routines. The five functions
  occupy 4,632 bytes and alignment accounts for another 24.
- `800C9E40..800CEC4F` covers 64 functions in 30 objects and 19,984 text bytes,
  including 176 alignment bytes. The status query at `800CC1A0` uses the same
  buffer as the routine at `800CC33C`, which cannot start an aligned object.
  The file boundary at the query is a guess. In `func_800CC33C` the limit at
  `800CC354` is `D_80197D20 + 64` in bytes. Its value is `80197D60`. Resolving
  the symbol before adding the offset matters. With the debug input buffer
  still external, applying the offset first selected the next BSS piece
  at `80197E60`. The Pak buffer ends at `80197D60` in both layouts.

`--controls` moves the last initialized data range in each link by 16 bytes.
The two inputs stay valid in isolation, but each changed placement fails the
merged comparison.

## Audio scheduling and graphics yield

`python tools/check.py --boot` and `tests/rspaudio.py` add six silent submissions
to the loader and frame tests. All six finish after a buffer swap and a VI
retrace. The same compiled callers run against either PAL's OS helpers or
22 C models. The graphics and audio devices signal completion. The test
supplies no microcode or samples, leaves the output buffer at zero and
checks the addresses and lengths sent to AI.

- In the first two cases a Count advance of 6,250 causes `80006198` to
  submit before rendering starts. With zero or 256 bytes already queued,
  `80006268` requests 1,200 or 1,136 stereo samples. AI receives 4,800 or
  4,544 bytes at `001069E0`. Each list has 501 commands in these examples.
  The test checks each opcode, the eight output groups, both channels,
  the final short buffer and the absence of sample DMA.
- In the other four cases Count stays fixed until the second iteration.
  The scene task is still active when `8001391C` requests a yield. At
  `80013974` a status of `1C3` sends the yielded flag through `800C08D0`.
  `800139B8` resumes the scene after audio. The SP receives the saved data
  address `00194720` and size `C00`. The source task retains its original
  data pointer. Status `2C3` indicates completion and skips the restart.
- Delivering the DP interrupt with SP at `80013974` or `800138F0` tests
  both possible queue orders. The CPU drains both messages before the
  frame end wait in those two cases. `8018D0A4` stays zero. When DP arrives
  later, that flag becomes one.

For each SP or DP interrupt the test compares 29 general registers, LO, HI
and the three scratch values with the interrupted CPU, then checks the
resumed registers. Stopping at the next draw call in the two early cases
would leave seven caller-saved slots from the audio wait differing between
models. Following the frame through retrace lets the next interrupt refresh
the slots. The test excludes no additional RAM for the audio cases.

## SP, EEPROM and timer object boundaries

The SP status read at `800C9B20` precedes the assembly copy routine. The status
write, PC setter, DMA request and busy test at `800C9E40` through `800C9F20`
each have alignment gaps. The EEPROM reader and the routines that follow
`func_800CA250` share a command format. The intervening delay routine has
alignment on both sides. Either EEPROM unit could own the command buffer.
The late time reader at `800CB6A0` uses the earlier timer state.

guess: The file names and boundaries without intervening padding are inferred.
`800C9860` and `800C98B0` separate the two raw device interfaces. `800CA810`
and `800CA8D0` separate SI locking and DMA. `800CB0E0` could end the timer file.
`800CB1D0` and `800CB2B0` share a transfer file, though either could begin
a separate unit. These choices leave the tested text order unchanged.

Two details matter for reproducing the links. The stores at `800CACEC` and
`800CACF0` address the two words of `D_80197CE0` through one `lui` at
`800CACE0`. Both low relocations have to be resolved. The branch at `800CAFFC`
occupies the last word of a page. Omitting `-allow_jump_at_eop` from the IDO
final link starting at `800C9E40` moves 25 definitions. The first moves from
`800CACE0` to `800CACE4`. The option preserves the branch in its PAL position.

## Audio driver layout at the first level load

`func_800BF020` stores three different pointers into the driver. `800BF0B8`
sets the output filter at `+0x38`. `800BF0D4` sets the 0x4C-byte auxiliary bus
at `+0x34`. `800BF124` sets the 0x20-byte main bus at `+0x30`. The save
filter takes the latter as its source at `800BF294`. `func_800C5D50` accesses
the effect inside the auxiliary bus and adds it to the main bus. The former
local driver declaration in `synth.c` named the buses backwards. The driver
ends after `maxOutSamples` at `+0x48`, written at `800BF06C`. The enclosing
audio manager's index is at `+0x5C`.

`python tools/check.py --controls` asks IDO to measure 26 sizes and 42 field
offsets in `tests/audio_sizes.py`. Exchanging the bus fields changes two offsets
and leaves the sizes unchanged. `tests/buscheck.py` checks the live pointers at
entry to `func_8001AB1C`. In the synthetic bank cases the heap spans cover
105,952 bytes in 133 aligned allocations. Each of the 16 voices links its
envelope mixer to its resampler and decoder. There are 64 parameter records,
32 event records and 16 idle sound states. The three free lists start at the
last allocated record of their respective arrays.

`func_8001C2F0` loads `0x02E6025C` at `8001C384` and `8001C390` and writes
the VI clock at `8001C398`. Thus `func_800BE9B0(22050)` receives 48,628,316 Hz
on this path. Its DAC and bit-rate writes are 2,204 and 15, with AI control
set to 1. Integer division by 2,205 gives 22,053 Hz. `tests/prefirst.py`
also exercises the library clocks in isolation. For the last delay line,
`func_800C5890` uses paired registers for doubles. Keeping Unicorn's wide
integer mode but clearing the FR bit gives coefficients 10,240, 6,400, 4,000,
2,500, 1,562, 976, 610 and 381 after eight zeros. Leaving FR set changes
seven shorts starting at `800FEC2A` in this fixture. The boot test already
used paired registers. Neither test runs audio microcode or uses recorded sounds.

## Switching threads and the debug counter

`python tools/check.py --cpu` compares 560 synthetic context cases. Three
voluntary suspensions begin with EXL clear, as after `eret`. The saved status
must have EXL set. PAL reads the floating-point flag at `800C52AC`, saves
the return address as both `ra` and PC and stores FPCSR after the saved
floating-point registers. The resume sequence starts at `800C53A8` with LO,
at, v0 and HI. `tests/contexts.py` checks access order as well as end state.
Moving one load past the EPC write fails even when the resumed values agree.

Eight cases exercise `D_800E9EC4` on debug writes with event posting enabled
and disabled. The `addi` at `800C4E94` raises signed overflow if the counter
starts at `0x7FFFFFFF`. The handler then neither stores a new value at
`800C4E9C` nor resumes the thread. `cpuOverflow` marks this boundary for the
C model. Both runs stop there. A counter of `0xFFFFFFFF` advances to zero.
These cases do not show whether a real debug transfer reaches the overflow
boundary or what a nested handler would do.

### Floating-point register pairs in the MIPS tests

The frame clock clears the high word of a double at `800B9860` (`mtc1` to
`f5`) and `800B99AC` (`mtc1` to `f7`). See `build/export/asm/func_800B9858.s`
and `func_800B98DC.s`. With separate 64-bit registers, stale values in `f4`
or `f6` can make a positive fixed step select the counter. In
`tests/clockcalls.py` the 0.02 step and the 0.125 restart after an advance
both run without reading Count. `tests/prefirst.py` checks all 16 projection
elements to one 16.16 unit and a perspective scale of 26 for planes 1 and 5000.

`tests/resources.py` uses paired registers (FR clear) even with 64-bit integer
instructions. Unicorn 2.1 requires FR set for `cvt.s.l` at `800C34EC`.
The clock, save and boot tests switch on entry to `800C34D8` and restore
pairs on return, within the same instruction and time limits. This is an
emulator workaround. It does not imply a PAL status write. The separate
context test selects full-width registers to check both halves of each
saved even register.

### PAL intersection, aim and sound objects

he 61 functions from `80001E40` through `8000774F` occupy 22,800 bytes
with alignment. A trial of IDO `ld -r` with `intersection`, `aim`, `sound_task`,
`sound_driver`, `music` and `sound_play` in that order places all 61
names correctly. Relocating their text against the individual data mappings
reproduces all 22,800 bytes. The data sections do not all fit together.
In particular, their trailing alignment bytes conflict with PAL at
`800D11D3`, `800D1238` and `800D12C0`. The stricter `--link` check includes
the first two objects together and the sound driver separately.

Zero padding precedes `800049E0`, `80005D80` and `80006C30`. The old cuts at
`80002A0C`, `800039A8`, `80004BD4`, `8000511C`, `80006268`, `8000635C` and
`80007008` all violate IDO's 16-byte object alignment. **guess:** each of
`intersection.c` and `aim.c` represents one object. Aligned cuts at
`80004340`, `800046F0` or `80004B40` remain possible.

**guess:** the sound code also has boundaries at `800064E0` and `800072C0`.
The settings end at `800D11CC` and the task record starts at `800D11D0`.
IDO would put the record directly behind the settings in a single object.
The four bytes could be alignment, a word of unknown purpose or part of
a type aligned to eight. The 128 bytes at `800D1238` have no known reader.
They separate settings used at `80006C30` from distances at `800D12B8`.
The map leaves these bytes and the unreferenced eight at `800D11B0` out.

The last two words of the graphics task at `800E9038` give `80194720` and
`0xC00`. The corresponding fields of the audio task at `800D11D0` give
`80195320` and `0x400`. The buffers are contiguous and end at `80195720`,
where the mapped OS state starts. **guess:** they belong together in
`yield_buffers.c`, a storage unit without instructions. Two separate
storage files would give the same bounds. The table in
`docs/buffers.tsv` names the pointer fields, including the graphics DRAM
stack. The checker reads each pointer and byte count from PAL and requires
the relocation and a global BSS object of exactly that extent. A planted
literal pointer formerly passed all five frame submission functions.

### Other PAL object boundaries

The old cuts at `8001CFC4`, `8001E44C`, `800203C4`, `8006561C`,
`8009E07C` and `800BDBC4` split functions into files at unaligned addresses.
In `sprite.c` the state declarations precede the first function. When they
follow it IDO emits `D_8018D078` at `8018D070`. The same problem can occur
when a declaration is first seen as an extern. **guess:** the aligned
starts at `8001CF50` and `8001CFA0` belong to this unit too. The checked
`path`, `sprite`, `stars`, `terrain` link places 27 functions in 19,168 bytes.
The trace routines stay with the particle routines, the target initialization
with the target handlers, and the screen rectangle with its object renderer.
These file names and boundaries are reconstructions. The link proves the
layout, while aligned cuts within the objects may remain possible.

### PAL audio, OS initialization and Pak object order

`python tools/check.py --link` runs the IDO linker on complete C objects.
`tests/ido_link.py` compares each final link at its PAL origins. It splits a
run when IDO would place read-only data next to writable data at the wrong
address. The first three runs below also have one relocatable link each.
`tools/ido_order.py` places the pieces of each section at the recorded
addresses, allowing gaps while checking that they stay in object order.
The fourth run has one final link and no data sections.

| PAL code, end exclusive | Objects | Functions | Instruction bytes | Alignment bytes |
|---|---:|---:|---:|---:|
| `800BE5D0..800BF320` | 11 | 22 | 3,344 | 64 |
| `800BF350..800C2010` | 35 | 64 | 11,280 | 176 |
| `800C2090..800C3510` | 9 | 21 | 5,184 | 64 |
| `800C3520..800C4BE0` | 7 | 17 | 5,800 | 24 |

The starts at `800C0C3C`, `800C22FC` and `800C23CC` are unaligned and
immediately follow code. The first belongs with SP task setup and the last
two with controller initialization. Eight zero bytes precede `800C4580`.
The block writer and its helper at `800C47A4` then link at the right addresses.
Where both a join and a split work, the file boundary is a guess. Examples
include `800C2640` adjoining `pak_probe.c`, `800C4180` adjoining `pak_id.c`
and `800C4A60` adjoining `message_send_front.c`. The index records one choice.

`queue.c` sits between objects with data at `800E90D0` and `800E90E0`.
It cannot contribute the 24 bytes at `800E9AD0` in that order. **guess:**
the initial thread lists belong with `800C4C20` in `thread_queue_remove.c`.
They follow the 2,240 bytes of video modes at `800E9210`. Another unit
between those modes and the exception handler could own the lists. The
event registration unit contributes `800C0950` and the 16 slots at
`80195730`. The separate `event_post.c` models the unaligned call target
`800C51B8` inside the exception code. The exact instructions are in `exception.s`.

## Wide conversions and voice scheduling

Run `python tools/check.py --controls`. In `tests/widefloatcalls.py` all eight
helpers in `src/libc/wide_float.c` execute on a 64-bit MIPS CPU with paired
O32 floating-point registers. The emulator needs FR set during ten long
conversions. The test transfers each affected pair, executes the original
instruction and restores paired mode at the next instruction, including
returns. Integer rounding with ties to even distinguishes single rounding
from a conversion through a host double. The unsigned helpers at `800C34A4`
and `800C34D8` add 2^32 after signed conversion if the input high bit is set.
That constant matters for inputs such as all ones. The test checks the PAL
result and restoration of FCSR by both floating-to-unsigned helpers.

`tests/voicegraph.py` follows three physical voices and eight parameter
records through allocation, priority changes, exhaustion, a steal, deferred
release and reuse. At 22,050 Hz, `800BEC58` rounds 50,775 microseconds to
1,120 samples before clearing the low four bits. Losing the half-sample
rounding term in an incorrectly paired register gives 1,104 instead.
These cases exercise CPU scheduling without any samples or audio output.

The IDO driver passes `-Wc,-l,FILE` to the code generator in the same run
that creates the object. `tools/ido_storage.py` uses this listing to measure
storage. Each draft gets its own fresh compiler directory.

## PAL entry and OS assembly

Run `python tools/check.py --assembly` for the separate assembly count.
`docs/assembly.tsv` ties each procedure to its indexed C model. IDO
preprocesses, assembles and links the MIPS sources with O32 objects
and MIPS III instructions. The checker verifies procedure sizes,
linked addresses, delay slots and every instruction word. A rejected
C model or mismatched C storage invalidates the combined result.
`--c-only` compares the C instructions alone. The tests for these
models are listed in [the OS notes](os-models/).

The 20-byte `__start` before the indexed functions constructs the
addresses of `loadMain` and `D_80114A10` and sets the stack pointer
in the jump delay slot. `--startup` starts with an invalid stack
pointer and checks the value on reaching the loader. Neither this
entry nor the 60 bytes from `80000414` to `80000450` count towards
the index. Only the entry has its own ELF load range.

At `800C4EEC` and `800C4EF8`, `func_800C4C60` selects an interrupt
by a byte offset and a local jump target. The two tables in
`src/os/asm/exception.s` give 32 priority offsets and nine relocated
addresses at `800EEF00`. IP5 and IP6 share the fault path. IDO
places 12 alignment bytes after this 68-byte range. The assembly
check compares the alignment too. The ELF keeps the 68 data bytes.
It uses the assembler's local labels `.Lirq_priority` at `800EEF00`
and `.Lirq_targets` at `800EEF20`. The first `R_MIPS_32` relocation
marks the boundary between the two arrays. `tests/os_assembly.py`
checks their file, addresses and sizes, walks all 256 pending masks
and changes both tables independently.

`threadReturned` in `src/os/thread.c`, 0x800C54C8, is the return PC of a new thread.
It labels the last eight bytes of `func_800C5388`. The checker verifies
the global interior label and requires the `threadReturn` model.
The reconstructed ELF preserves the zero-size label and gives the
eight bytes to the dispatcher once.

`python tools/check.py --link` also assembles the OS files for IDO.
The relocatable links include `80000450..80001270`, `800AEC60..800C9A40`
and `800C9A80..800CEE60`, with exclusive ends. The link beginning with
`train_trooper.c` covers 298 functions in 110,048 bytes. IDO keeps the
name `sqrtf` in an object even where it replaces the call by the instruction.
Only references present in the relocatable output require an address.
After `pi_io.c`, 76 zero bytes precede `bzero`. Normal 16-byte alignment
accounts for 12. No word, direct jump or identified address pair in the
unpacked program points into the remaining 64. Their purpose is unknown.

The ELF reader requires the same section map used to write the file.
It checks each load range, including unnamed literals, against the
verified results. The regression cases in `tests/linked.py` and
`tests/os_assembly.py` change the stack instruction, extend the entry
over the gap, remove an unnamed literal, overlap code, truncate the
file and change symbol and segment metadata.

## Fighter object and unreferenced storage

The 15 functions from `80092EA0` to `8009DE67` fit one IDO object. PAL has
12 zero bytes in front of the first and 8 behind the last. With all 15 in
one file, IDO's `ld -r` gives every word of the 45,008 bytes of code and
padding, and of the 1,328 bytes from `800EDB20` with the strings, constants
and switch tables. With the list below, its 176 bytes of data from
`800E2F80` are equal too.

The storage leaves `80092F30` as the only other place where an object could
begin. The strings of `func_80093A1C` at `800EDB20` lie in front of the
constants of `func_80092F30` at `800EDB70`, which excludes `80093780`. The
statics of `func_80098540` at `800E301C` exclude `80098500` and `80098540`,
although code and constants alone would allow both. The constant of
`func_8009B7F0` at `800EDF78` excludes `8009B7F0`. All other functions
start off a multiple of 16. **guess:** `func_80092EA0` belongs to the same
file. It uses no constants or statics and could be an object of its own.

Neither the indexed instructions nor the pointer scan identified direct
references to the following two ranges.

* The floats 120.0, 200.0 and -1.0 at `800E3024` follow the statics of
  `func_80098540`. The next object cannot begin before `800E3030`.
  `D_800E2F74` in `src/speeder.c` has the same three values, and the
  speeder's drawing function passes them to `func_800BA5C8` as distances.
  **guess:** they are such a list for the fighter, whose drawing function
  `func_8009CE44` does not call that routine. Defined in front of it, IDO
  puts the list at this address. Three independent scalars would also fit.
  This is a separate inference from the identical, live speeder list.
* The 16 bytes of BSS from `8018FF68` to `8018FF77` lie between
  `D_8018FF64` and the first static of `func_80093A1C`. IDO reserves unused
  variables too, in the order of the definitions. Drafts with the bytes as
  statics of `func_80093A1C`, as statics of `func_80092F30` or as a
  variable of the file behind `D_8018FF64` all match, and nothing decides
  between them. The HUD of the speeder, `func_800894C4`, keeps four floats
  from `8018FAFC` on beside its own `lastTarget`, which is the same size.

**guess:** four floats in `func_80093A1C`. A single array of 16 bytes
and a file static of the same size both give identical links. Only the
bounds are established. Shortening this storage to 12 bytes moves
`D_8018FF88` to 8018FF84. Removing it moves that symbol to 8018FF78.
`python tools/check.py --controls` rejects both changes and a wrong
address in the private symbol name. The 16 BSS bytes are absent from
the loaded file image.

`python tools/check.py --link` links `ship.c` with `target.c`
and `texture_anim.c`. The 80-byte string prefix and the numeric constants
form one contiguous read-only section. The writable data precedes it in
PAL, so a final `-N` link cannot place both.

`D_8018FF88` and the two floats behind it are defined after
`func_80093A1C`. Declaring the first before that function places it
at `8018FF68`, ahead of the four inferred floats. As statics of `func_8009AE38` they
change its code. `python tools/check.py --draft src/ship.c` checks
the place.

## Geometry object and interrupt order

The 75 functions from `8000EA00` to `80011988` occupy 12,168 bytes
without internal gaps. See `docs/items.tsv`. Their constants span 152
bytes at `800EA140`. IDO rounds both sections to multiples of 16 for
linking. The former boundaries at `8000EE78`, `8000F338`, `800105F8`,
`800108D8`, `8001134C` and `800115DC` all require unaligned starts.
Rounding the seven individual code sizes gives 12,192 bytes where PAL
has 12,176 including final alignment.

Even a cut at `mat4Copy` on `8000F380` would move the next constant
from `800EA1B8` to `800EA1C0`. **guess:** the related functions form
one source unit, `geometry.c`. Cuts at `8000EC80` and `80010EC0` are
also consistent with alignment of both code and literals.
`python tools/check.py --link` links the whole group with `level_state.c`.
`tests/geometry.py` takes both code and constants from the verified ELF.

`python tools/check.py --cpu` varies all 256 pending interrupt masks,
then introduces each mask after the first Cause read, then varies all
256 enable masks with all sources pending. `tests/contexts.py` checks
the handler order alongside the differential comparison. In particular
IP5 and IP6 that arrive between reads go to the fault path. The
[handler notes](os-models/func_800C4C60.md) explain the cartridge
callback assumption.

## Camera, motion and actor object boundaries

The addresses below come from `docs/items.tsv`. Read the end as exclusive.
`python tools/check.py --link` runs IDO on the objects in `tests/ido_link.py`
and compares their relocated instructions, including the zeroes between units.

| Range | Functions | Evidence for the boundaries |
|---|---:|---|
| 800095D0..8000C820 | 33 | The camera entries at 80009A18, 80009B88 and 8000A204 cannot start separate aligned objects. The camera constants also cross 800EA068. |
| 8000EA00..80013A50 | 93 | Eight zero bytes follow the node update at 80011CC0. The list lookup at 80011D70 and its caller at 80011DB4 follow in the next object. |
| 80017B50..80019120 | 28 | Twelve zero bytes separate the input flag test from interpolation. The clip lookup at 800185CC shares the motion unit. |
| 8001C4D0..80029200 | 70 | The two scrolling routines end at 800210D4. Twelve zero bytes precede the frame counter. The timer at 80025F98 ends at 80026084 and another twelve zero bytes precede the next update. |
| 800324B0..800359F0 | 24 | Four zero bytes follow the shot handler at 800344D4. The contact tests begin at 800345F0. |
| 80035A00..8003D720 | 15 | The entries at 8003CFDC, 8003D6DC and 8003D6E4 cannot start separate aligned objects. The constants of 80035A00 lie behind the strings of 80036FFC. |

guess: each of the camera operations, motion functions and actor messages
formed one unit. A possible cut on a 16-byte boundary such as 800096C0,
80018600 or 80026940 cannot be resolved from the instruction addresses
alone. Compare also the statics and constants. In `status_draw.c` the pointer
table following the frame count aligns over 800DDCFA and 800DDCFB.
Shortening the color array leaves unexpected alignment at 8018D164.
The empty entries at 8001C2B4 and 8001C2C0 share `screen_size.c`.
The latter address would also permit a cut in the text, but the VI setup
function reads its own `called` flag at 800D5C1C, inside the last 16-byte
block of the preceding data. **guess:** the words at 800D5C14 and
800D5C18 form a second width and height pair. The preceding two words
are 320 and 240, and `build/pal.bin` gives the same values a second time.
Two independent integers or one two-element array fit the same bytes.
The flag follows immediately. IDO links all six functions as one object.
The test rejects a changed width or an omitted height.

### Main I/O layout

`python tools/check.py --link` places the objects from 80017B50 to
8001BD50 in 16,896 bytes, 59 functions. **guess:** the cut at 80019680
leaves two complete units after `area.c`. The five entries from 80019120
end at the same place that the first matrix lookup starts. The first
unit's BSS ends at 80116F98 and IDO rounds that to 80116FA0. A pointer
in 800D5B8C makes this the first bank in the next unit. The loader's
projection constant at 800EA9F0 and switch table at 800EA9F4 share one
alignment block. All 26 routines and 9,936 text bytes of `resource_load.c`
link together. The separate Pak labels leave unresolved literal bytes at
800EAAA4. The next tested run starts at 8001C140 and covers 87 functions
and 85,680 bytes up to 80030FF0.

The following sizes are checked against the PAL addresses, the IDO
symbol table and the named alignment gaps in `docs/alignment.tsv`.
The actual origins come from the address pairs in `--show 800197D8`,
`--show 800196A4` and `--show 8001A2F4` and the users of the globals in
the same files. No direct read or pointer to the intervening fields was
found in the unpacked image. This does not exclude indexed accesses.

* **guess:** the two zero words written at 80019A1C and 80019A2C are in
  the motion object. The first word at 800D4040 starts on a 16-byte
  boundary and the time step at 800D4048 would be an unaligned start.
* **guess:** 800D5B5C, 800D5B68 and 800D5B7C repeat the preceding zero
  byte or halfword type. The initial bytes in `build/pal.bin` are all
  zero. Each following short or word starts four bytes later. Three
  32-bit zero integers give the same data with less alignment. Two
  halfwords fit the first field too. The verifier rejects omission of
  any one of the declarations.
* **guess:** the spaces 8013E378..8013E3A8 and 8013E4D0..8013E4E4 are
  opaque. The two gaps fit two more queues and five message slots
  respectively. IDO also matches those types. The observed message
  counts are unchanged.
* **guess:** 512 static matrices fill 8015E518..80166518. Keeping 117
  and a separate 25,280-byte reservation matches all 26 routines too.
  Counts of 511 and 513 move the next buffer in opposite directions by
  64 bytes.
* **guess:** the depth allocation reserves 64 bytes so the alignment
  works at any starting address. A separate 24-byte reserve after the
  actual clear matches too. Omitting both moves the decoder state to
  8018BD40. `tests/displaycalls.py` checks the object against the first
  decoder word and the independently aligned directory address.

### Time and drawing

The 27 entries of `frame_time.c` occupy 800B9750..800BAE60, 5,904 bytes
including alignment. The constants for the view calculations at 800EEDA8
and 800EEDB0 start inside the 16-byte alignment of the preceding pool.
A separate scene object would move these constants and round its data
past 800E7FB0. **guess:** both groups share this file. The 16 BSS bytes
after the double at 80190088 and before the matrix at 801900A0 could also
be four floats or two doubles. Both alternatives match. Shortening the
reservation to eight bytes moves the matrix to 80190098.

Between the byte at 800E7F9C and `viewTime` at 800E7FA4, IDO aligns by
three bytes. Read the next word in `build/pal.bin` at 800E7FA0 minus
80000400. It names 80190060, where the clock stores its sample.
**guess:** a pointer to that sample. A `void *` gives the same relocation.
Omitting the pointer displaces 800E7FA8. The control that advances the
pointer by one sample also fails.

`render_frame.c` covers 800BAE60..800BE010. All 39 functions and 12,720
bytes of text link with IDO. Cuts at 800BB5F8, 800BB648, 800BBB48,
800BBDD8 and 800BC55C are off a 16-byte boundary. The setups used at
800BC6D0 precede the light at 800E8F10 in data, and the last functions
need constants at 800EEDD8 and area storage at 80194618. Neither address
can start a separate IDO section. **guess:** these tables and functions
belong together. Moving data definitions among files would allow more
text cuts. Two dynamic banks at 80116FA0 and the bank pointer at 800D5B8C
belong with the other main I/O storage in `resource_load.c`. The banks end at the first queue, 8013E330.

**guess:** the four zero shorts at 800E8F3C resemble a second color beside
the two directions. IDO aligns by two bytes after the third diffuse
channel, then these four values end exactly at the first direction,
800E8F44. Two zero words also work. Changing a short or omitting the
declaration fails `tests/controls.py`. Between the display list cursor
at 801945F8 and fog at 80194600 a word and two shorts also give the same
layout as the four unnamed bytes. The elementary access search in
`tools/sections.py` and a word scan of the initialized data give no
direct use for these inferred fields. Indirect accesses can escape both.

The four pointers in `D_800E9038` occur in the IDO listing before the
BSS declarations. When all the buffers share the drawing object, IDO
puts the graphics yield buffer at 801945F8 instead of 80194720 and
moves the first float after the view to 801951F8. Putting the declaration
after the descriptor or making it private does not recover the layout.

**guess:** `D_80194618` has 32 screen areas. The 31 used records end at
0x80194710. One more record followed by eight bytes of IDO alignment
places the yield buffer at the address in the graphics task, 0x80194720.
Declaring 33 records, or 31 followed by two unused words with eight bytes
of alignment, also reproduces all 39 functions with the corresponding
BSS bounds. See `python tools/check.py --draft src/render_frame.c`.

`tests/glyphcalls.py` calls `func_800BD740` with 31 valid rectangles and
checks the count and all four coordinates after each call. The next valid
rectangle changes no byte. `func_800BD864` emits 31 fill commands and
five state or sync commands, clears the count and leaves the next call
idle. The test watches the space after the live records, including the
first 16 bytes of the yield buffer. It establishes how many records
the code uses. The declared capacity remains a guess.

`tests/buffer_cases.py` tests the two yield buffers as a separate unit,
including a shortened graphics buffer and a split audio buffer with the
same total length. Only the exact exported objects enter the ELF.

## Scenery and walker boundaries

`python tools/check.py --link` links `box.c`, `atst.c` and `ship_turret.c`
from 80053F30 through 8005B23F. The walker setup at 80055BE0 takes a
`Atst *` and reads the list at 800DF878. Its switch starts at 800EC240.
Combining it with the preceding scenery functions would put that switch
at 800EC238 and the first walker data four bytes early at 800DF84C.
Only one entry inside the walker code, 80056E10, starts on a multiple
of 16. The constants for that split would start at 800EC28C and would
overlap the preceding object's alignment. The double after 800EC2DC
accounts for four internal zero bytes. The last walker entry ends at
80058C3C, four bytes before the hazards.

guess: the 20 scenery functions originally shared one file. A split
after the first 2,336 bytes at 80054850 also fits. Placing the switch
at 800EC240 and retaining the known data offsets does distinguish the
following nine walker functions from the preceding group.

## Troop and walker object order

The last troop entry ends at 800B6FD4. PAL leaves twelve zero bytes
before `func_800B6FE0`. Its node at offset 178 and aim record at 198
are the turret and aiming fields of the `Atat` that its callers pass.
This function and the following walker entry at 800B7064 cannot begin
two separately aligned objects. The last handler at 800B9180 could
be separate. **guess:** it stays with the walker, as in `atst.c`.

`python tools/check.py --link` places the 32 functions from 800AEC60
to 800B974F in three units. The eight bytes of strings at 800EE950
are followed immediately by 792 bytes of numeric constants. The
relocatable link must reproduce them together and the item check
keeps their two bounds distinct. In an IDO object several loads or
stores can use one upper half of a section address. For those later
low halves `tools/ido_order.py` requires the earlier upper half for
that section symbol and register, with the same carry after relocation.

## Boss arm sequence and shared word

The 44 functions from 8003DB00 through 80053F2F fit a single IDO
object. `python tools/check.py --link` compares its 91,184 bytes of
text including 12 trailing zeroes. The early movement code and later
updates share the variables at 8018EB00 and the constant pool contains
a double aligned after 800EC13C. The entry at 8004736C cannot be a new
object on a 16-byte boundary. **guess:** this code was one file.
Another grouping with different declarations might also work.

`func_8003EDD0` increments the index at 800DF714. The test at 8003F260
wraps at 19, and the word load at 8003F27C uses a stride of four.
For index 18, 800DE6E0 + 18 × 4 is 800DE728. At 800516C0 the descent
calculation forms that second address directly and loads at offset zero.
The program needs both the integer and float views of the last word.

**guess:** 18 arm choices followed by a separate word. Declaring a
single union with a 19-element array keeps the lookup in bounds but
moves the field displacement to the loads and stores. Declaring an
18-element array and using an ordinary subscript of 18 reads beyond
it. `LOAD_ARM_WORD` instead computes a target address in unsigned
32-bit arithmetic before converting it to a pointer to a union. This
depends on the PAL address layout, the MIPS data model and IDO's union
representation. It is not portable host C.

`tests/bossarms.py` steps through all 19 positions, observes the
addresses and tests the wrap. It then writes the shared word via both
descent stages and tests the arm read with a nonzero value. This
deliberate sequence does not establish that the game makes this
transition. Removing the wrap, moving it one step early or displacing
the read by one word changes the observed address.

The 17 labels copied from 800DF718 occupy 255 bytes. IDO aligns the
next word over 800DF817. The smoke timer read by `func_8004F858` is at
800DF81C. **guess:** an integer initialized to zero at 800DF818.
A zero float and two zero shorts give the same four bytes. Omitting
the word puts the distance list at 800DF81C instead of 800DF820.
The 12-byte automatic vector at 800DF828 is followed by 200.0 and
−1.0 at 800DF834 and 800DF838. **guess:** another distance list like
the live one at 800DF820. Separate scalars also fit. The next data
object starts at 800DF840 after normal IDO alignment. No direct
reader of the additional word or pair is known. The checker verifies
every value and the neighboring addresses.

## Bike vectors and the surrounding BSS

The pose at 8018D188 occupies 24 bytes. In `func_8002B818` the next
identified vector at 8018D1C0 is set to (0, 0, 1). The cross product
with the heading goes to 8018D1D0, which is normalized and used in the
lateral projection. The next 13 scratch vectors start at 8018D1F0.
Compare the position and stride of the stores in
`build/export/asm/func_8002B818.s`. IDO aligns each vector to eight.

**guess:** one array from 8018D1A0 to 8018D1BF and another from
8018D1E0 to 8018D1EF. The latter follows four bytes of vector alignment.
Neither array has an identified reader. Eight and four floats, or
four and two doubles, give the same 11 functions and 32,240-byte
link. Removing eight bytes from either array displaces the next
vector, which `python tools/check.py --controls` rejects. Of the 80
additional BSS bytes, 24 are the two referenced vectors, eight are
alignment and 48 are inferred storage. None is loaded from the ELF.

The HUD strings at 0x800EB160 precede the constant at 0x800EB178 used
by the first function. The group starts at 0x80029200. **guess:** the
cut at 0x80030FF0 is a reconstruction. An earlier start for the last
bike routine's file would move the code. `python tools/check.py --link`
checks the 36 functions from 0x80029200 through 0x800359EF in two
placements and the complete 112-function text starting at 0x8001C140
with separate data origins.

The state of the race occupies 346 bytes from 0x800DDEA8 through
0x800DE001, including nine restart poses and their sentinel. See the 27
symbols in `docs/data-units.tsv` and the readers in `bike.c` and
`bike_gang.c`. The code at 0x80029648 also indexes the table at
0x800DE040. Putting the earlier values in `bike_gang.c` would place
them after this table in IDO's output. **guess:** `bike_state.c`
separates the shared state of a single original object. A 16-byte
aligned section cannot start at 0x800DDEA8. The eight preceding zero
bytes and the 60 bytes from 0x800DE004 to 0x800DE03F stay unassigned.
Neither the source split nor the location of the first variable
establishes the original object's beginning.

## The speeder object

`python tools/check.py --link` checks the 26 functions of `speeder.c`
between `gun_actor.c` and `ship.c`. The nine objects from 0x8007EA90
through 0x8009E62F span 129,952 text bytes with alignment. The former
boundary within the initialized data accounts for two bytes of internal
alignment at 0x800E2F52.

**guess:** the 26 functions from 0x80087030 through 0x80092E93 form one
object. The strings of `func_800894C4` at 0x800ED7D0 precede the constants
of `func_80087464` at 0x800ED800. This rules against cuts at 0x80087B00 and
0x800888D0. Neither 0x800ED898 nor 0x800ED8DC is a 16-byte section start.
Cuts at 0x80087060 and 0x800901E0 remain possible. The latter leaves the
distances at 0x800E2F74 before their reader in `func_8009240C`.

The nine cable points end immediately before 0x8018FAE4. With only these
points IDO places `fallingEnd` at 0x8018FAE8. PAL stores it at 0x8018FAF0.
**guess:** the array has a tenth point. Three separate floats at
0x8018FAE4, 0x8018FAE8 and 0x8018FAEC also reproduced all 26 functions
and linked at the same addresses. A separate three-float array starts
four bytes late because IDO aligns it to eight bytes.

## Particle objects

The final instruction of `func_8006732C` ends just before 0x800673EC.
Four zero bytes precede `func_800673F0`. The third shield function ends
just before 0x800676C4 and twelve zero bytes precede `func_800676D0`.
**guess:** group the explosion and spark code with the allocator, keep
the three shield functions together and put the ten turret functions
in the following object. The three objects link in order at 0x800645C0
through 0x80068C6F. The shield and turret objects also pass a final
IDO link at their PAL addresses.

## The player object

The 45 routines in `human.c` start at 0x80068C70. The last one ends
four bytes before 0x8007CD30. The literals of `func_8006AD14` and
`func_8007AC64` at 0x800ECB20 and 0x800ECB64 precede even the constants of
`func_80068C70` at 0x800ECB70. IDO places an object's strings before its
numeric constants. The resulting section spans 80 bytes of strings and
2,224 bytes of numeric constants. The initialized data start at 0x800E2220
and occupy 2,408 bytes. The BSS starts at 0x8018F370 and occupies 1,064 bytes.
**guess:** one object for the player, followed by one for the 13 routines in
`mover.c`. The addresses also admit cuts at 0x8007CBD0, 0x8007CFD0 and
0x8007D0B0. `python tools/check.py --link` compares the linked code,
including alignment, from 0x800645C0 through 0x8007EA8F.

Three groups of initialized values lack identified readers. These are the
bounds and the alternatives that reproduced the same 45 routines.

* The stores at 0x80070F98 and 0x80070FA0 clear 0x800E22A4 and 0x800E22BC.
  The same pair occurs at 0x8007132C and 0x80071334. The former flag
  controls the seeker hint. **guess:** the five zero words after it
  are integers. Five separate integers and an array of six flags with the
  first element used for that hint also matched. No other flag use follows
  from this layout.
* `func_80070A40` stores a float at 0x800E28CC at 0x800710CC and reads
  the halfword at 0x800E28D4 at 0x80072158. **guess:** the intervening
  zero word is another float like the six before it. An integer also
  matches. Two separate shorts moved the button field by four bytes.
* `func_80075750` computes 0x800E292C at 0x80075794. It compares that
  address against the advancing pointer at 0x8007585C, after the fifth
  vector. `func_800756F8` takes the address of the cursor at 0x800E2934
  at 0x800756FC. **guess:** two floats initialized to 1.0 occupy the
  interval. Independent scalars also match. `tests/pushcalls.py`
  checks the values and guards their addresses during wraparound.

The controls remove each declaration and change a value in each group.
Each omission shifts the next named variable. No byte comparison is waived.

### The fixed camera argument

`func_80070934` saves its incoming player pointer at 0x8007093C, then
checks its area and the fixed-camera flag. Nothing changes `a0` before
the call at 0x8007095C. The delay slot is empty. The callee uses the area
at offset 0x70 from `a0` at 0x8006AAA4. The C call passes the player,
as the other caller `func_8006AB64` does. IDO finds it still in `a0`.

With a chain of `if` tests for the near view and the player passed
explicitly, IDO saves `s0` and emits 276 bytes. A `switch` with a guard
for the near view produces the 268 bytes in PAL. The two forms make the
same calls in the same order. **guess:** the switch and its guard.
`func_80070A40` switches on the same variable at the tables at
0x800ECDB4 and 0x800ECDD8. A second switch on the requested view
also fits. Omitting the argument with an old-style declaration gave
the same instructions, but C leaves the behavior of that call undefined.

## Loader storage and the final link

`python tools/check.py --link` now links both loader objects at 0x80000450
with IDO's final linker. The seven routines span 3,616 bytes including
alignment. At 0x80000E2C the loader takes the address of 0x80001BCC.
The stores at 0x80000834 and 0x80000840 clear the bit count at
0x80001BD8 and the bit buffer at 0x80001BD4. The workspace pointers
start at 0x80001BE4. **guess:** the zero words at 0x80001BD0,
0x80001BDC and 0x80001BE0 are unused integers. No direct reference
identifies their types. A float and two signed integers linked at the
same addresses. The three bytes after the bit count are compiler alignment.

**guess:** 0x80001BD0 is a usable aligned start. The earlier words
at 0x80001BC8 and 0x80001BCC could share the original object. An earlier
start at 0x80001BC0 would also include two unresolved pointers. The
handoff test keeps this prefix outside the linked data range.

## Actor list layout

The active destinations in `func_80011DB4` follow a 48-byte stride from
0x80113E08. For each of the 38 installations the pointer follows the
40-byte list. The array of list pointers is itself addressed through
0x80113E00. Four bytes of alignment separate that pointer from the
first list. `python tools/check.py --controls` runs the installer and
checks the selected and skipped addresses.

The starts 0x80113F58, 0x80114018 and 0x80114168 have no installation.
The next active headers at 0x80113F88 and 0x80114048 bound the first
two gaps. The read at 0x8007F2A4 of 0x80114190 bounds the third.
**guess:** the same header and pointer layout continues through those
intervals. Two 48-byte objects and one 40-byte object before the
referenced pointer also matched. Treating the directory order as the
memory order predicts only five of the 38 verified destinations in
each of the 32 directories. The address of each skipped kind is uncertain.

## Level objects and a continuous IDO link

The 44 routines from 0x8005B240 through 0x800645BF fit four files.
The entries at 0x8005BD80, 0x800638D0 and 0x800645C0 follow zero
alignment words. The switch table of `func_8005FEE8` ends just before
0x800EC88C. The table for `func_80061860` starts at 0x800EC890.
Putting both routines together moves the latter table four bytes early.
**guess:** `prop.c`, `sequence.c`, `dolly.c` and
`door_droid.c` follow the original divisions. A further cut at
0x80063C10 between the door and helper actor callbacks also fits.
The unused tail of the `sequence.c` object would overlap unmapped
text at 0x800DFA88. This object remains outside the whole-section link.

The last string before the next aligned data origin ends at 0x800E17BE.
The stores at 0x80062508 and 0x80062B18 use 0x800E17CC.
**guess:** three zero floats start at 0x800E17C0. Separate integer
definitions at offsets 0, 4 and 8 give the same link. The zero words
have no identified direct readers.

With `python tools/check.py --link`, the 16 objects from `dolly.c`
through `texture_anim.c` give one relocatable link spanning 203
routines, including the 13 in `mover.c`. The following limits are
exclusive. IDO rounds each input before placing the next one.

| Section | Start | Limit | Bytes with alignment |
|---|---|---|---:|
| Code | 0x80061860 | 0x8009E630 | 249,296 |
| Read-only data | 0x800EC890 | 0x800EE070 | 6,112 |
| Initialized data | 0x800E17C0 | 0x800E3060 | 6,304 |
| BSS | 0x8018F340 | 0x8018FFA0 | 3,168 |

The BSS figure counts addresses. It contributes no initialized bytes to
the rebuilt ELF. The test compares the linked sections at their PAL
origins. A single final IDO executable for all these objects remains open.

### Actor list order and the kind 2 missile

The actor lists have 41 places at a stride of 0x30. Only 38 headers move.
The order shared by the 32 level directories agrees with just five of
the 38 addresses. `tests/listcalls.py` runs the installer twice on the
directory order and twice on a permutation, checking headers, callback
pointers, alignment and the bytes on both sides. The final pointer
occupies 0x801145B0..0x801145B3. The next byte is outside the run.

In `src/missile.c` the branch for kind 2 in `func_8007ED74` reads
0x80114190 at 0x8007F2A4. The installed `Patr` pointer is 0x801141C0
(`MOVE_LIST` in `src/actor_init.c`). The kind 2 collision in
`func_8007F954` checks `OutR`. **guess:** the header at 0x80114168
belongs to that kind. A separate target and collision kind could give
the same behavior. The two other uninstalled headers have no confirmed
assignment. The original slot order alone cannot distinguish them.

`tests/weapons.py` changes the first pointer while keeping its neighbors
fixed. A zero value makes the machine compute 0x20 for the target matrix.
With two synthetic actor lists a solid `Patr` at distance zero does
nothing. A solid `OutR` triggers at 19.5 units and misses at 20. The
test records the sound request and the two synthetic message handlers.
It establishes the branch behavior only. None of the six direct calls
passes kind 2 and none of the 32 directories has a nonzero `OutR` count.

### The fixed camera call

`tests/camerafixed.py` runs `func_80070934` with three players and checks
the incoming player in `a0` and return address 0x80070964 on all eight
fixed-area calls of `func_8006AA8C`. It also checks five frames outside
those areas. Death, the level end and the random search for a camera
position are outside these examples.

### What the IDO link comparisons cover

Run `python tools/check.py --link`. The totals are cumulative. A function
is counted once in each total that covers it. The lengths in the totals
exclude alignment. Within a run the linker must reproduce every byte of
the text including alignment, the defined routine addresses and the
lengths from the input objects. External symbols supply addresses.

* Final links come directly from IDO. For a contiguous relocatable run
  each merged section gets its own origin. All of its pieces must be
  adjacent at their aligned lengths.
* Aligned pieces can have gaps between them. The separately placed
  comparison also covers `stars.c`. Its data start at 0x800DDC5C, inside
  a 16-byte block. All rounded bytes are checked at the mapped addresses.
* The text comparison across missing data covers
  0x80001E40..0x800C9A3F. It requires one
  unbroken IDO text section and exact initialized bytes for every mapped
  range in its inputs. The assembler or compiler must emit only zeros
  beyond the mapped data to the next alignment. These trailing zeros
  sometimes disagree with PAL and receive no storage credit. The
  separate shorter comparisons still check their complete sections.

For example, `sequence.c` has 40 mapped data bytes at 0x800DFA60. The
eight subsequent bytes of IDO alignment would reach into unrelated
data at 0x800DFA88. This prevents a single contiguous data comparison
for the 1,100 functions in this text run. No bytes from that gap
are supplied to the linker or added to the rebuilt ELF.

### Overlay split and the text comparison at the start of main

`python tools/check.py --link` checks all 15 functions of `overlay.c`
from 0x80007750 through 0x800095CF. The object has 7,808 text bytes
including alignment. Its two four-byte strings at 0x800E9FF0 precede
all 80 bytes of numeric constants at 0x800E9FF8. Both final placements
and the contiguous relocatable link reproduce the complete section.

**guess:** one original object. A cut at 0x80007870 preserves the
instructions. With all initial state in the first file, however, IDO
writes eight zeros at 0x800D12F8 where PAL has a display list command.
A split at 0x800079A0 needs separate placement of strings and numbers.
A new file at 0x800091FC would start off the linker's alignment.

`overlay_state.c` holds the initial values before the unmapped command
and image. `docs/data-units.tsv` lists instruction pairs for all twelve
referenced symbols. The two sprites in `overlay.c` follow the image.
`tests/bootlevel.py` includes the update routine to verify the button
latch at 0x800D12F0 even on a level load that never calls it.

The 56 bytes of initialized state at 0x800D12C0 end just after the
five display words. The second point's y coordinate at 0x800D12DE
ends at 0x800D12E0. The flag at 0x800D12E4 enables the bars. **guess:**
the intervening zero word is an integer. A float, an unsigned integer
or another point could give the same bytes. Removing the word moves
the flag to 0x800D12E0. The end command at 0x800D12F8 and the image
at 0x800D1300 remain external. `tests/overlaycalls.py` reads the six
words and checks both video modes with a synthetic image.

### The head of the area list

The only direct store to `D_800D5AB0` found in the indexed code is at
0x80019A3C in `func_800199E4`. The pointer and 12 bytes of alignment
fit at 0x800D5AB0 between nonzero words at 0x800D5AA4 and 0x800D5AC0.
The nearest mapped writable sections are in `motion.c` at 0x800D4040
and `resource_load.c` at 0x800D5B30. In between, `area.c` and
`main_init.c` both fit the section order. **guess:** `area.c`
defined the pointer because all eight of its functions operate on area
records. None reads the head directly. Its former definition in
`area_floor.c` would place the pointer before data at 0x800D13B0.
`python tools/check.py --link` checks both the single placement of
`area.c` and the new range from `camera.c` through `area_collision.c`.

### Controller selection, save slots and debug display

The reads and writes in `src/status_draw.c` identify the fade value
at 0x800D3EFC. It starts as zero. The debug flag at 0x800D3EF4 ends
at 0x800D3EF8. The four intervening bytes are zero. The byte at
0x800D4018 is a repeat delay. Three alignment bytes and a zero word
at 0x800D401C precede the start-button latch at 0x800D4020. **guess:**
Both zero words were unused integers. Separate IDO drafts using zero
floats or unsigned integers give the same values. Omitting either
word moves the next symbol four bytes early.

The save menu and debug display share a 440-byte string prefix from
0x800EA498 and 796 numeric bytes from 0x800EA650. This accounts for
the shift of the debug strings when the four slot names change.
`tests/controls.py` checks both an incorrect pointer within the larger
prefix and one beyond the pool. The unidentified halfwords beginning
at 0x800D3F00, earlier text and physically separate control layouts
keep the combined input and save code out of the full section links.

### Sparse ELF bounds

`tests/linked.py` checks zero file alignment before another load, before
the symbols and after the names. It also checks the initial empty string,
reserved symbol bits and both ends of a BSS range. A partial set of
routines may end below the actual end of the unpacked program. BSS
must still lie within 0x800EFD00..0x803FFFFF and carries no load bytes.
The independent address bounds are the verified decoded length and
the four MiB RAM size used in `tests/handoff.py`.

### Actor callbacks and texture scrolling

At 0x80026294 the actor loop selects the update routine at list offset
0x18. It passes the actor in `a0` at 0x80026298. For `Plat`, the target
at 0x800820A0 is just a return with an empty delay slot. **guess:** this
function originally took no arguments. With an unused actor pointer,
even a `register` one, IDO stores it on the stack at 0x800820A4.
The declaration agrees with the definition and the registration shows
the pointer conversion. Calling through the incompatible type is
undefined in ISO C. The empty PAL routine ignores the argument.

The `AstF` message handler at 0x800291F0 saves three arguments. Both
`func_80026744` and `func_800267BC` pass an actor and the same message
twice. The stores alone do not identify their types. **guess:** the
unused second argument of `func_8002109C` is a source texture pointer.
The `Info` update loads it from offset 0x14 at 0x8007E3D8 while the
speeder passes zero at 0x80091AC0. A 32-bit integer also fits the
instructions. Both callers use the declaration in `texture_scroll.h`.

### Library storage at the end of BSS

The 64 bytes of `D_80197D20` end at 0x80197D60. The debug thread
`D_80197E60` starts 256 bytes later. `func_800CCA10` uses bytes 1..4 and
5..8 of the input and `func_800CCA88` writes at a variable offset. These
accesses establish the base, without a unique length.

**guess:** One byte array spans the interval. Splitting it at 0x80197D70
or 0x80197DA0 into a shorter buffer and unused storage gives the same
addresses and 1,140 bytes of code. `python tools/check.py --draft
src/os/debug_io.c` checks those seven routines. `--controls` rejects
lengths of 248 and 257 for the single array. The resulting single
`ld -N` link spans 0x800C9A80..0x800CCEBF, with 53 functions in 28 objects.

## Final links with two data placements

`python tools/check.py --link` runs the single final IDO links even where a
longer group also has [two placements](../tests/ido_pair.py). The loader
has a single final link. For several other groups PAL puts writable data
before constants. IDO `ld -N` puts the writable data immediately after the
constants. One invocation can set only three independent origins. The
two invocations use identical objects and imports, with text and BSS in
place both times and each of the other sections in place once.

The comparison reads the section headers, sizes and contents. In each
link all words except references into the moved section must still equal
PAL. For those references the check predicts the new address from PAL
and the section displacement, including the carry for a signed low half.
Each relocation site has one target at most, so each word must also match
its unadjusted PAL value in at least one output. Neither output is patched.
These are section checks. The segment headers from IDO `-N` can describe
the initialized sections in the wrong file order, so the test never uses
these outputs as loadable programs.

The `--link` summary counts 477 functions with a single placement.
Paired placements cover 1,058 functions and add 601 distinct ones. In
total these checks cover 1,078 functions and 739,288 indexed bytes. For
example, 78 objects from `frame_time.c` through `audio/filters.c` give
49,632 bytes of text including alignment at 0x800B9750..0x800C592F.
The two final links and the contiguous `ld -r` comparison all cover
these 216 functions. The wider relocatable tests also check the other
101 functions. The table below accounts for all eleven files that still
need separate data placement. Counts exclude alignment and the entry.

| Functions | Files | Obstacle to a final link |
|---:|---|---|
| 50 | `sound_task.c`, `music.c`, `sound_play.c`, `save_and_input.c`, `stars.c`, `tie_flight.c` | Each mapped `.data` start falls inside a 16-byte block. IDO rounds the start up. |
| 19 | `pak_screen.c`, `menu_tables.c`, `sequence.c` | Zero alignment at the end of a section would replace nonzero PAL bytes. |
| 32 | `rail_hud.c`, `rail_player.c` | Both string prefixes precede both numeric pools in PAL. IDO emits each file's strings and numbers together. |

For the middle row, add the sizes in [the section map](sections.tsv) to
the starts. In file order above, the first unmapped addresses are
0x800EAAA1 in `.rodata`, 0x800DE282 in `.data` and 0x800DFA88 in `.data`.
Inspect `build/pal.bin` at each address minus 0x80000400 up to the next
16-byte boundary. The first nonzero bytes lie at 0x800EAAA4, 0x800DE284
and 0x800DFA88 respectively. Ignoring those bytes would let these objects
pass a stricter test than their actual layout warrants.

`--link` now requires all 1,179 IDs with their indexed sizes and all
228 input objects for those routines and their storage. The separate
entry check accounts for the 229th object. A run restricted to `area.c`
alone can pass all eight of its functions. The coverage check rejects
that run for omitting `func_80000450`. It also checks storage-only
objects, including the C data shared with the assembled OS routines.

The check also compares the functions and their lengths in each input,
the exported names and their addresses, and refuses a missing definition
inside a group that could otherwise be resolved through a fixed address.
[Small examples](../tests/link_cases.py) cover misleading names, private
references, string alignment, duplicate relocations and signed carries.

**guess:** `sqrtf` is the name of the eight bytes at 0x800BE510.
`block.c` calls that address to get the square root of the squared
contact distance. The corresponding calculation in `box.c` uses the
instruction directly under `#pragma intrinsic (sqrtf)`. IDO keeps that
undefined name even when it emits no reference. The earlier `sqrtFloat`
name gave identical instructions but left the intrinsic name unresolved
in a final link. The definition requires the IDO pragma to turn the call
into `sqrt.s`.

## Platform and asteroid callbacks

[The callback test](../tests/platformcalls.py) runs two list orders through
0x80026150 and 0x800262FC and the message routines at 0x80026744 and
0x800267BC. The passes set a0 alone. The message calls set a0 to the
actor and a1 and a2 to the same message. The test supplies Count values
and overwrites volatile registers after a callback to detect reliance on
leftover arguments. These calls are specific to the PAL ABI. Calling a
function through an incompatible C function type is undefined in ISO C.

## Rebuilding the PAL cartridge

`python tools/check.py --rom` checks every indexed function and the separate
entry, writes and verifies the ELF, then packages `build/rebuilt.z64`.
The loader starts at ROM offset 0x1000. Its header at 0x1E70 gives flag 1
at +6 and the half-open main block interval [0x2A40, 0x84350) at +8.
`Get-FileHash -Algorithm SHA256 build/rebuilt.z64` gives the PAL SHA-256
in the setup instructions. The build also compares the two files directly.

The [range plan](../tools/cartridge.py) combines `items.tsv` and
`sections.tsv` with [fixed input ranges](rom-inputs.tsv). No byte of CPU code can be supplied as external data.
The plan checks the ELF against the declared spans before placing it in
a fresh buffer. Entries marked `zero` in `build/rebuilt.tsv` are gaps
between CPU code or data ranges. They include 60 bytes after the entry and 76
bytes after the last PI I/O instruction, of which 64 go beyond ordinary
alignment. Their original ownership remains open. The ranges marked `external-*` in RAM
are outside both CPU spans. These are local input bytes, with
no credit for source reconstruction. BSS occupies no cartridge space.

The two address spaces in `build/rebuilt.tsv` can be checked independently.
In RAM, the loader and decoded main program together span 981,248 bytes.
The ELF supplies 905,461 bytes. There are 1,308 zero bytes between
CPU code ranges and 940 between data ranges. The 27 external input
ranges contain 61,795 bytes of other data plus
8,992 bytes of RSP microcode and 2,752 bytes of RSP data. `zero`
entries in the fixed map account for intervals left after 16-byte
alignment, or where alignment alone cannot explain a gap. In ROM, the
4,096 bytes before the loader and the 12,041,392 bytes starting at
0x84350 remain external. The loader is 6,720 bytes. Each rebuild encodes
the full 974,528-byte main program into the 530,704-byte block. These
counts say nothing about the original source for the other segments.

The [encoder](../tools/lzh.py) reverses `decodeHuffmanLzss` in `boot_main.c`.
A length symbol of 256..313 encodes 3..60 bytes and a coded distance of
zero selects the preceding byte. History reaches 4,036 bytes back. A
weight-ordered Huffman tree updates after every literal or length. The
first 8 bits of a distance determine its prefix length, as in the two
tables built at 0x80001C04.

**guess:** a search tree per hash of the first three bytes, with a choice
of the closest equal-length prefix on the insertion path. The decoder
does not determine the search. An exhaustive closest match gives the
same lengths but first chooses differently at main offset 0x82. A tree
keyed on the first byte first differs at 0x11F9. Folding the four nibbles
of the next two bytes by XOR and replacing expired nodes with their
predecessors reproduces the entire stream. This does not identify a
unique algorithm. **guess:** the compressor wrote over its input in place.
The compressed bytes end at 0x84343, after four unused low bits of the
last byte. The remaining 13 bytes up to 16-byte alignment agree with the
uncompressed main program at the same relative positions. They come
from that newly built program.

[The controls](../tests/cartridge_cases.py) poison the input code, the
original packed stream and the original mapped bytes before extracting the
external ranges. They also remove and truncate linked ranges, supply a
spurious external code range and corrupt the loader boundaries. The
[whole-stream example](../tests/wholecalls.py) sends synthetic output from
the compressor through the compiled MIPS decoder.

### A firing offset between two unmapped intervals

`python tools/check.py --draft src/tie_muzzle.c` checks a three-float
offset at 0x800E3078. Its initialized value is (0, 0, -1).
`func_8009FD98` forms its address five times, with the high halves
at 0x8009FEF4, 0x8009FF40, 0x8009FF90, 0x800A0608 and 0x800A0788.
`docs/data-units.tsv` names both instructions of each pair. The check
requires the PAL address and both compiler relocations to the same
external symbol. The IDO listing, object bounds and bytes must agree.
Only an image containing a verified user gets the definition.
`tests/tiefirecalls.py` also follows the effect of one shot on the next.

**guess:** one source file for the 18 fighter routines from 0x8009E630
through 0x800A23DF. The previous cut at 0x8009F4A8 would shift the next
instructions to a 16-byte boundary. A cut at 0x800A0810 would leave
the last function apart from data it uses. The live path data run from
0x800E319C through 0x800E3253. The 24 bytes at 0x800E3060 and the
280 bytes at 0x800E3084 around the firing offset stay outside the ELF.
`tie_muzzle.c` describes the known object alone. Its location does not
establish an original file boundary.

### Linking the controller and save routines

`python tools/check.py --link` places the 13 routines between
0x80013A50 and 0x80017B50 in one IDO text section. **guess:** they
shared an original source file. The controller read at 0x800145D4 and
the pause loop at 0x800147C4 cannot start separate IDO objects. The
scan at 0x80014550 could begin another object by alignment alone.
The pause state at 0x800D3ED0 and the control layouts at 0x800E7C88
each have their own storage file in this build. The compiled caller
at 0x80021420 uses 0x80022A24 and 0x80022A5C to form the layout
address. The 8 bytes at 0x800D3F00 stay outside the ELF.

In `docs/data-units.tsv` each live symbol has at least one pair of
instructions. A `word` entry instead records an unused scalar between
two such symbols. The checker compares its value to PAL and requires
the previous object to end at its address and the next one to start
four bytes later. See 0x800D3EF8 above. Omitting either bounding
reference must fail. `tests/data_cases.py` checks both omissions.

The two 24-byte inputs at 0x80114668 end at 0x80114698. The 512-byte
EEPROM copy starts at 0x80114708, followed at 0x80114908 by the
alternating fallback bit in `func_800145D4`. **guess:** the intervening
112 bytes were a byte array. A draft with 28 unsigned words gives
the same objects and instructions. Reducing the array by four bytes
adds an alignment gap before the copy. Enlarging it by four pushes
the copy outside the checked section. `tests/controller.py` checks
the interval with two fill patterns, the second input's mask and the
bounds of each write. `tests/keylayouts.py` exercises all eight layouts
in flight control. Neither test establishes the original type.

### A shared NaN in two return delay slots

`python tools/check.py --draft src/math/nan.c` checks both users of the
word at 0x800EF1A0. The loads at 0x800C01F8 and 0x800C03C0 each follow
`jr ra`, so they execute before returning. A load one instruction later
would be outside that path. The result has bits 0x7F810000. IDO puts a
const union with these bits in read-only storage. A scalar unsigned int
lands in writable data and evaluating 0.0f / 0.0f produces 0xFFC00000.
**guess:** one file for the shared word. The initialized data in
`libc/print.c` end at 0x800EF194 and the switch table for the effects bus
begins at 0x800EF1B0. IDO alignment accounts for all 12 bytes on each
side. The ROM build no longer takes any of these 28 bytes as input.

`tests/geometry.py` reads the raw return registers for signed zeros,
tiny inputs, finite values on either side of the magnitude cutoff,
infinities and seven NaN encodings. It checks a single four-byte read
from 0x800EF1A0 for each NaN and no such read for the other inputs.
The emulator uses its default floating-point trap settings.

### Whole-program link from source

`python tools/build.py --extract` creates a private input bundle from the
verified PAL cartridge. The bundle contains the first 4,096 cartridge
bytes, 73,539 bytes from the 27 external program ranges in ascending
address order and 12,041,392 bytes from 0x84350 to the end of the
cartridge. The total is 12,119,027 bytes. Changing a destination, length,
range type or input byte changes the checked digest. The extractor reads
the original main block to unpack the external ranges. It retains neither
that block nor any instructions from the indexed CPU regions.

`python tools/build.py` runs without `orig/`. In a clean build directory
it needs only `pal-inputs.bin`. It uses the same compiler profiles,
`src/`, `tools/` and nine tables under `docs/` (`items`, `assembly`,
`addresses`, `sections`, `alignment`, `bss-gaps`, `buffers`, `data-units` and
`rom-inputs`). The independent comparison with the original and its
diagnostic files have no role in selecting bytes. In particular,
a function's `status` never determines what is compiled.

Of the 229 objects, 202 have C routines, 17 have MIPS routines including
the entry, and ten supply only storage. Two of those ten are built
from `src/os/processor.c` and `src/os/exception.c` with `SOTE_OS_ASM`
defined. Their C models are compiled normally for the behavioral tests.
The target build needs their storage alongside the handwritten procedures.

The compiler inputs follow the function index. `ordered_files` in
`tools/build.py` inserts each storage-only object behind the last preceding
piece of its section. **guess:** its exact position among files without
that section. In the complete link each of the 82 writable data ranges,
80 numeric pools, seven string prefixes and 45 BSS ranges keeps its order
within that category. `tests/link_cases.py` reverses equal-valued pairs
in all four categories. A byte comparison alone accepts each reversal.
The rail objects still need separate origins for their two string prefixes
and numeric tails. The rest of the address map also retains unmapped
intervals and excludes unverified trailing alignment.

To measure the difference, walk `build.inventory()` in link order.
For each ELF section, subtract the offset in `build/linked.o` from the
corresponding PAL address. Count a new run at each change of this
difference. Include IDO's alignment in the input offsets and treat a
string prefix and the following numbers as parts of the same `.rodata`
section. This gives four runs for code, seven for constants, 30 for
initialized writable data and five for BSS. The only reversal within a
physical ELF section is the numeric pool of `rail_hud.c` at 0x800EE324
before the last four string bytes of `rail_player.c` at 0x800EE314.
PAL has 12 unmapped bytes at 0x800EE318 before the first number.
Matching the output leaves the exact original object boundaries open.

IDO keeps assembly input paths in the `.mdebug` section of `linked.o`.
Giving it a temporary directory name made the object change on every
build. [The assembler wrapper](../tools/assembly.py) preprocesses the
source, validates the instructions and assembles the checked text from a
private directory under the same relative `src/os/asm/` name. The
[tool path test](../tests/control_build.py) builds `count.s` twice with
different caller directories and compares the entire objects. With the
same Windows toolchain two clean builds agreed on `linked.o`, `linked.tsv`
and `linked.z64`. Only the cartridge digest is a property of the original.

One IDO `ld -r` invocation produces `build/linked.o`. IDO clears the
sizes of global functions and objects in this step. Read `.symtab` in
`build/linked.o` with pyelftools to see the zero `st_size` fields. The
build checks names, offsets and sizes in the individual input objects. The relocatable object
supplies 843,296 text bytes including alignment. The layout preserves
the linked order across four runs.

| First address | End, exclusive | Bytes including alignment |
|---|---|---:|
| 0x80000400 | 0x80000420 | 32 |
| 0x80000450 | 0x80001270 | 3,616 |
| 0x80001E40 | 0x800C9A40 | 818,176 |
| 0x800C9A80 | 0x800CEE60 | 21,472 |

The gaps after 0x80000420 and 0x800C9A40 take 48 and 64 bytes.
The space between the loader and the main program holds loader data.
The [placement code](../tools/ido_order.py) assigns each mapped storage
range its recorded address. It applies the `R_MIPS_32`, `R_MIPS_26`,
`R_MIPS_HI16` and `R_MIPS_LO16` relocations from IDO. Outside names
supply addresses only. A missing function definition stops the build.
This is a relocatable link followed by explicit placement. The original
link command and the exact historical file boundaries remain unknown.

`python tools/check.py --controls` runs this whole link and independently
compares the uncompressed program and the recompressed cartridge with PAL.
It tests the input digest, function names and extents, omitted objects,
duplicate placements, alignment and the separation between linked and
external data. The per-function checks and the separate final link tests
still run. See [the standalone tests](../tests/standalone_cases.py).

`python tools/check.py --show loadMain` shows `lui a1, 0x8000` at
0x80001188 and `addiu a1, a1, 0x1E40` at 0x8000118C. This is the
destination passed to the unpacker. Its name `D_80001E40` describes
the main program's start and is recorded in [the linker address
table](addresses.tsv). It shares an address with the first function.
Jump relocations still need a function name. The linker checks reject
unlisted data names inside a linked function.

`tests/standalone_cases.py` covers three edits that left the program
image unchanged. One replaced both symbolic references in the entry
with immediate values. Another used a data name for `loadMain`. The
third did the same to the call at 0x800C4E44. The source build inspects
the input assembly objects before IDO clears the function sizes. The
same symbolic references and interior labels are required by the
per-function comparison and the whole-program build.

The source build also checks that every C and assembly file has a table
entry or a model role. IDO can warn about a duplicate definition while
returning success. `tests/standalone_cases.py` links two copies of the
entry to test this case. Each exported name must have the offset set by
its input object and lie within the mapped part of its section, including
names with no callers. Omitting `yield_buffers.c` used to leave the same
ROM bytes because its users could still get addresses from their names.

The cartridge hash cannot detect a change to an unused BSS variable.
The build checks the `.lcomm` lengths from IDO's listing and the
private offsets in `.mdebug`. For public BSS variables the ELF sizes
must agree too. The task buffer addresses and lengths come from the
newly linked descriptors. `python tools/check.py --link` runs the same
size checks against the reference descriptors. The linker must preserve
the private names and offsets from the input objects, even for variables
that have no readers.

For example, `src/save_and_input.c` has a private byte called `alternating`
at 0x80114908. IDO gives the BSS section the same rounded size whether
the map assigns 728, 729 or 736 bytes at 0x80114630. Only 729 includes
the last byte and excludes the alignment. [The standalone tests](../tests/standalone_cases.py)
try both wrong extents. [The link tests](../tests/link_cases.py) also
move and rename private symbols without changing any instructions.

An import must now refer to an external input or an address in
[the table](addresses.tsv). Both paths check the cited instructions. The
source build reads them back from the new link. LUI and LW at 0x800C9A0C
and 0x800C9A10 read 0x80000308. The pair at 0x800C0884 and 0x800C0888
reads 0x8000030C. The next LUI and ADDIU at 0x800C089C and 0x800C08A0
form 0x8000031C. These addresses precede the game entry. The pairs ending
at 0x800198C8 and 0x80014C30 give the level base 0x80198010 and
0x8019BE38 inside the level.

At 0x800C4F24 the exception handler puts 4 in `$t2`. At 0x800C4F28..0x800C4F30
the LUI and LW form 0x800E9AF0 with an intervening ADDU of `$t2`. Thus
the actual load reads the word at 0x800E9AF4. The table base is known.
The number of entries is unknown and the surrounding zeros at
0x800E9AE8..0x800E9B03 stay unassigned.

### Which program the link covers

`python tools/check.py --controls` runs [a scan of the linked
instructions](../tests/standalone_cases.py). All 9,427 fixed jumps
and calls (4 J and 9,423 JAL) go to indexed entries. All 18,616
relative branches stay in the code. Five cross function boundaries
inside `src/os/asm/exception.s`, at 0x800C4E4C, 0x800C4E98,
0x800C4EB4, 0x800C527C and 0x800C5298.

Of 105 JR instructions through registers other than `ra`, 101
immediately follow the [switch loads](switches.tsv) and use the
register just loaded. The four others are the entry jump at
0x8000040C, the exception vector at 0x800C4C68, interrupt dispatch
at 0x800C4EFC and a return through `s2` at 0x800C5264.

There are also 58 register calls (JALR). Counting them does not
resolve all their possible targets. These checks cover the CPU
instructions in the game loader and main program. They cannot rule
out more code in other cartridge ranges. The platform boot code
and the RSP microcode still come from the supplied image.

### The directory behind the main program

The two range reports decode the same [boot header](../src/boot.h).
The five pairs at offsets 0x10 through 0x37 give starts and exclusive
ends. The physical order differs from the field order. The pair at
+0x30 precedes the ones at +0x20 and +0x28 on the cartridge.
**guess:** the labels follow the calls in `src/sound_driver.c` and
`src/resource_load.c`. The bytes remain private external inputs.

| First offset | End, exclusive | Contents | Bytes |
|---|---|---|---:|
| 0x084350 | 0x67EDA0 | Five ranges for bank, table, archive, sprites and textures | 6,269,520 |
| 0x67EDA0 | 0xBFDDF0 | 32 resource slots | 5,763,152 |
| 0xBFDDF0 | 0xC00000 | Unlisted tail | 8,720 |

The code calling `func_8001A9AC` reads the offset of slot `i` at
`+0x40 + 4*i` and the descriptor at `+0xC0 + 4*i`. Its high byte selects
the reader and its low 24 bits give the byte count. All 32 use type 1
in this release. `python tools/check.py --controls` verifies that the 37
ranges meet on 16-byte boundaries. It checks every slot against the report
and refuses shifted starts, overlap, broken alignment and unexpected types.

The last listed byte is at 0xBFDDEF. The remaining 8,720 bytes contain 41
different values. Their purpose is unknown. Both builds retain them as
`external-tail`. This PowerShell command shows the ROM ranges after a build.

```powershell
Import-Csv build/linked.tsv -Delimiter "`t" | Where-Object space -eq ROM
```

## BSS boundaries and the sound channels

The first BSS address is 0x800EFD00, just beyond the decoded main image.
The level loader forms 0x80198010 at 0x800198C0 and 0x800198C8.
The 45 BSS rows in `docs/sections.tsv` occupy 687,511 bytes between
those addresses. Another 210 bytes separate rows followed immediately
by a section at the next 16-byte boundary. The four longer intervals
in `docs/bss-gaps.tsv` total 1,191 bytes, including any alignment inside
them. The counts sum to 688,912 bytes. BSS contributes no cartridge bytes.

| Unassigned interval, end exclusive | Bytes | Evidence |
|---|---:|---|
| 0x801126A8 to 0x801126D0 | 40 | Channel loop limit and first overlay position. The last four bytes receive the writes described below. |
| 0x801129A0 to 0x80112D00 | 864 | The position flags end at the limit formed at 0x80019A88. The first camera vector starts at 0x80112D00. |
| 0x80114909 to 0x80114A10 | 263 | After the save selector, including the live loader stack checked in `tests/startup.py`. The entry sets SP to the top of this interval. |
| 0x80190018 to 0x80190030 | 24 | The end of `rail_player.c` storage and the start of `trooper.c`. |

Unassigned means the source files have no declaration for the address.
`tools/sections.py` checks the four intervals and the level boundary in
both builds. Every BSS section must start on a multiple of 16, including
when `--link` places the other sections independently. A change to the
last few bytes of a row can still have the same aligned end. Check each
object against the compiler listing too. In the 24 private BSS objects
a relocation points into 23. The exception is the unused `D_8018FF68`
in `ship.c`. An unused private object needs an address in its name
so the checker can verify its location. For example, shrinking the last
screen area array and adding an unrelated private variable left the
section size and every instruction unchanged. `tests/controls.py` checks
that case. The checks cannot establish the types of same-size objects.

The 16-byte heap descriptor at 0x80112298 ends at 0x801122A8. The first
channel array starts at 0x801124A8, which cannot begin its own IDO
section. Only `func_80006618` and `func_80006898` in `sound_driver.c`
use that array. The second array starts at 0x801125A8. The two share a
16-byte alignment block at 0x801125A0. The limits at 0x800065F0,
0x800066DC and 0x800070E0 point to 0x801126A8. The counts at 0x800071E4
and 0x80007204 and the shift at 0x80007278 give eight 32-byte channels.
`tests/dmacalls.py` checks that `func_800065E8` clears exactly eight
volume words and leaves the neighboring bytes alone.

**guess:** Both arrays follow the heap descriptor in `sound_driver.c`.
The 512 bytes between them and the descriptor have no identified type.
Two more sets of eight channels give the same code and bounds. Starting
a separate section at 0x801122B0 with 504 bytes or at 0x801124A0 with
eight bytes before the arrays also matches the instructions. The latter
leaves most of the interval unassigned. Shortening or extending the
driver declaration by eight bytes misplaces both arrays.

### Overlay position before the first entry

`tests/overlaycalls.py` calls the compiled reset at 0x800077D0, opens
a synthetic one-page overlay at 0x800079A0 and runs the actor update
at 0x80026150. With the initial game state, no buttons and a 0.125
second step the timer goes from 12 to 11.875. The call at 0x800261C0
passes indices 32 and 33. Reset left 0x800D12C8 at -1 and the icon
timer at zero. The call at 0x80008868 passes that -1 as a position
index. Both PAL and the rebuilt code store -1000 and 0 with the
halfword stores at 0x8000947C and 0x80009480. These touch the last
four bytes before 0x801126D0, at 0x801126CC through 0x801126CF.

`func_800093DC` uses the target's 32-bit address arithmetic for this
case. The integer-to-pointer conversion depends on the N64 memory map.
A separate call with index 31 leaves the whole 40-byte gap unchanged.
This example establishes the effect for the tested state. It does not
identify a separate variable there or tell us how often it happens
during play.
