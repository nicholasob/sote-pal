# Checking the reconstruction

Run these commands from the repository root after [setup](../README.md#setup). The comparison tools read your original PAL ROM. For source builds from the extracted inputs, see the [build guide](../README.md#build).

## What matches

The [OS assembly index](assembly.tsv) lists the routines that use MIPS. The figures below exclude the separate 20-byte entry.

All 23 assembly routines have [C models](os-models/). Eighteen (2,792 bytes) need direct control of the processor, caches or thread state. The [event helper](os-models/func_800C51B8.md) (232 bytes) returns through `$s2` inside the exception handler. Ordinary C can express the work of the four queue and memory routines (1,016 bytes), though the C variants tested produce different instructions. The language counts describe this reconstruction. The original source languages remain uncertain.

## Source build

This compiles the C and MIPS sources, links the objects together with IDO `ld -r`, [places the sections](../tools/ido_order.py) and [recompresses the main program](../tools/lzh.py). It uses the extracted data and needs no access to the original ROM or any earlier build. A successful build writes `build/linked.z64` after checking the full PAL SHA-256. `build/linked.o` is the intermediate relocatable object. `build/linked.tsv` identifies the source of each output range. Uninitialized storage (BSS) occupies RAM only. The build checks its layout against compiler listings and object symbols separately because the cartridge hash cannot detect misplaced BSS.

## Check moving code

The [mod build](modding.md) reads procedure sizes from IDO's input objects. The matching build keeps every position and size in [the PAL index](items.tsv). Run `make controls` on unmodified sources to exercise both paths. The [relocation test](../tests/mod_cases.py) edits temporary copies of three C files and moves all 34 functions with recorded instruction sites, including the exception handler. It also swaps two stores within a function without changing its size.

The test compares direct jumps, calls, switch and interrupt tables, callback pointers and code address loads by destination. It runs the edited overlay routine and the loader in bounded MIPS emulation. It rejects a missing half of a relocation pair, a duplicate site, a changed instruction and a wrong linked address. A separate edit deletes a reset entirely. The test checks that the shorter function builds, preserves the old value and writes the new coordinates. Only the test that compares call destinations assumes that these specific edits preserve the order of direct calls in each routine. A normal mod can change those calls.

## Compare with the original

To verify each function and compare the entire cartridge directly with your ROM, run the checker.

```powershell
python tools/check.py --rom
```

This path builds and reads back `build/rebuilt.elf`. It writes `build/rebuilt.z64` only after a byte comparison and a SHA-256 check. The two build paths produce identical cartridge images. The checker uses the original ROM, so it can also run without an extracted bundle. The [packer](../tools/cartridge.py) uses the same fixed input map in both paths.

In `build/rebuilt.tsv` and `build/linked.tsv`, `RAM` describes the decompressed address space. `ROM` describes physical file offsets. Read these totals separately. Both views include the main program. The [directory map](facts.md#the-directory-behind-the-main-program) lists five header ranges, 32 resource slots and the unlisted tail. Keep all generated files local. Git ignores the build directory and all ROMs.

## Check individual parts

```powershell
python tools/check.py --show vec2Normalize
python tools/check.py --show 800C3510
python tools/check.py --assembly
python tools/check.py --entry
python tools/check.py --c-only 800C3510
python tools/check.py --controls
python tools/check.py --decode
python tools/check.py --startup
python tools/check.py --boot
python tools/check.py --stream
python tools/check.py --os
python tools/check.py --cpu
python tools/check.py --link
python tools/check.py --rebuild
```

The first invocation verifies the ROM and, if needed, decodes its main segment. The checker verifies the cached segment's digest before each use. A full run prints up to 20 open items, writes all of them to `build/failures.tsv` and exits 1 if any remain open. Checking selected functions exits 0 when they all match. The decoder example reports a functional result and leaves every item status alone.

The [assembly index](assembly.tsv) maps OS functions to their MIPS sources. Its optional label and model identify a second entry inside a function, such as the return address for a new thread. An interior label adds no bytes or functions to the totals. Each function has one status. `done` means the C code matches, `asm` means the assembly matches, and `open` means neither passed. The checker counts each function once. Use `--c-only` to compare the C models on their own. Those differences are expected and give exit status 1. A full C comparison writes `build/c-failures.tsv`. A `.c` draft checks the C file. In `--link`, the OS files `processor.c` and `exception.c` supply only their shared data. Use `--cpu` to test their C models. An `.s` draft checks the corresponding assembly unit. Use `--entry --draft build/NAME/entry.s` for the startup stub alone, or `--assembly --draft build/NAME/entry.s` to include the OS routines.

The report counts changes confined to the immediate of a stack-relative instruction. It also recognizes indexed loads and stores when both versions form the same base with `addu` from the stack pointer and an index in one basic block. The repeated-slot diagnostic uses only fixed offsets. The individual check shows the first mismatch, any changed indexed offsets and the first other difference. A function with only stack offsets left still counts as open, and none of its bytes go into the rebuilt ELF.

Use `--startup` to compare two bounded MIPS runs. One starts at the PAL entry stub. The other starts at the reassembled game entry. Each gets an invalid initial stack pointer and must set it to `0x80114A10` before reaching `loadMain`. For the rebuilt run the test masks the original code and distance tables, retaining only the compression flag and two file offsets from the header. Both runs check the decompressed bytes, the memory clearing range and the handoff to `0x80019120`. Synthetic streams also exercise all 4,096 distance codes. Execution stops before the main program starts. This test assumes linear RAM and does not model console hardware.

Use `--boot` for [startup from the rebuilt loader](../tests/bootchain.py). The [handoff](../tests/handoff.py) checks linked bytes against the loader output and transfers the registers and cleared RAM into a 4 MiB test machine. Eleven synthetic cases run twice with the same verified C callers, once with IDO-assembled OS helpers and once with C models. The first run uses the assembled interrupt tables and the C-generated MI mask table. All eleven check the [audio heap and filter connections](../tests/buscheck.py) before level loading. Two follow three frames through graphics submission, buffer reuse and video unblanking. Three stop at the first audio task request or the second render pass. Six [silent audio cases](../tests/rspaudio.py) check task scheduling, saved graphics state, interrupt order and output buffer sizes through the first video retrace. The test compares calls, device traffic, scheduling and [observable memory](facts.md#controller-and-cartridge-interrupts-during-startup). It simulates completion interrupts without executing graphics or audio microcode. The models receive no match credit. `--controls` also tests this path with deliberately broken code.

Use `--link` to test [groups of objects](../tests/ido_link.py) with IDO's linker. It can detect errors in function order, file boundaries and alignment even when individual functions match. Single final links check contiguous ranges. For groups where IDO puts the constants and writable data in a different order from PAL, [two final links](../tests/ido_pair.py) use the same inputs and put each section at its original address in turn. Both outputs are compared in full through their section headers. These test outputs are unsuitable for loading as programs. For [relocatable links](../tools/ido_order.py), each run checks a complete text section and all mapped data bytes. The summary distinguishes contiguous sections, separately placed data and wider text runs whose trailing data alignment is still unresolved. The coverage totals are cumulative and count each indexed function once, excluding alignment. External definitions supply addresses only. A missing indexed function or storage object fails the check. The report lists the [eleven files that need separate data placement](facts.md#final-links-with-two-data-placements). The command accepts `--draft` for files in these groups and leaves item status unchanged.

Some storage has a known address and a live user even though its neighbors are unknown. [The data unit table](data-units.tsv) ties each such definition to an indexed function and the instructions that form its address. Use `python tools/check.py --draft src/tie_muzzle.c` to check the firing offset and its callers. For the one unused word in `pause_state.c` the check requires two verified neighbors and the exact PAL value. These storage files add no functions to the totals.

Use `--rebuild` to produce `build/rebuilt.elf` during the full check. This big-endian ELF32 file places matching C and assembly functions, verified initialized data, literals and relocated jump tables at PAL addresses. It keeps IDO's private functions and objects local to their source files, including both interrupt tables. Uninitialized storage occupies `SHT_NOBITS` sections. Open functions and unknown ranges remain gaps. When the verified entry stub and `loadMain` are both present, the ELF entry is `0x80000400`. Use it for local inspection or bounded execution. The loader still needs the original input data. The check still exits 1 while any items remain open.

The controls also run compiled geometry, controller, arithmetic, save and resource routines in a bounded MIPS emulator. The input test simulates the serial interface. The save test loads a rebuilt ELF with the clock, scheduler, arithmetic helpers, slot names and pointer table. It exercises initialization, reload, selective repair, retries and an absent device against a 512-byte simulated EEPROM. The resource test checks the PAL directory scan, all 32 name addresses and two decompression formats with synthetic streams that cross a 4 KiB window.

Use `--stream` for the incremental reader. The test runs both PAL and compiled code against the same synthetic input and simulated transfers. It checks read buffers, skipped bytes, backward seeks, refills, and saved history after each request. The test also accepts `--draft build/NAME/resource_load.c`. Functional agreement leaves the exact-match status unchanged.

Use `--os` to compare memory clears, overlapping copies, priority queues and event delivery in simulated RAM. Each routine runs at its PAL address in isolation. The event test uses PAL's queue helpers for both runs because the compiled insertion routine is longer than its original slot. The tests check memory effects and return values. For copies, clears, thread queues and the event posting path they also compare the order, instructions and addresses of accesses outside the stack. The C clear uses byte and halfword stores for a prefix where PAL uses `swl`. The test checks both sequences explicitly. They do not model access timing, overflow traps or concurrent readers. The rebuilt ELF uses the IDO-assembled instructions for these models.

The frame clock test feeds simulated Count readings to the compiled timer routines. It checks wraparound, measured and fixed frame durations, timestamp resets and the first six random values after seeding. It does not measure the speed of a console.

The display loader test supplies a miniature cartridge with a plain sprite, a tiled sprite and six display records. It compares raw and compressed reads, checks that duplicate sprites share their first copy and verifies the patched addresses in the display lists. The test simulates cartridge transfers, word reads and the Count register.

The [frame test](../tests/framecalls.py) converts the fixed-point scale matrix, checks the graphics task's buffer pointers and decodes the display commands emitted for lighting and fog. The [surface test](../tests/surfacecalls.py) draws synthetic nodes into memory with all 56 rebuilt material lists. It checks which setup and texture each node selects, including cache hits, fallbacks and child order. These tests stop before the signal processor executes the lists.

The [DMA cache test](../tests/dmacalls.py) runs eleven compiled routines, including six for buffer selection and retirement. It exercises overlapping ranges, address translation, expiry across counter wraparound and the links of the free list. The requests use synthetic memory. No transfers or playback run on hardware.

The contact tests compare the compiled routines with a geometric projection onto a moving block or a scenery box. They cover tied faces, rotated frames, a flat panel and the extended lower bound used by scenery. The waypoint placement test runs the compiled ray tracer against two synthetic floor triangles. It checks the exact 100-unit limit, signed one-based links, unused slots and distances after the points move to floor height.

The [control build](../tests/control_build.py) shares unmodified objects only within one run. It checks for changes to source and header files. It prepares the edits to functions and storage before invoking IDO, so stale examples fail early. Two workers compile the altered files separately and report failures in the original order.

The projectile example in `--controls` links the rebuilt ship, shot, missile and geometry routines. It checks alternating cannon positions, wraparound in two shot buffers, missile allocation, speed thresholds, target choice and the reload delay. The test records the sound event numbers and skips the audio driver.

Five more examples run compiled routines with their checked data. The scene test changes the viewing distance and follows nested nodes in a synthetic tree. The route test compares the next hop on the 52-waypoint map with an independent shortest-path calculation. The action test uses the train player and trooper tables to exercise priorities, transitions and blending. The race test advances through all nine restart poses, checks the wraparound, tests the pose matrix and reads all 97 track positions. The channel test checks rotation order, keyframe sampling, clip timing and blends between channels that share a node. Each example checks writes outside its stack and designated outputs.

For static helpers reduced to a return instruction and its delay slot, the checker uses a diagnostic build to find the original calls. It checks the enclosing functions, including calls through other inline helpers, then compiles a version without the body to check its effect. A fixed result used as a literal gives insufficient evidence to count the helper. [Helper tests](../tests/inline_helpers.py) and [whole-file tests](../tests/inline_units.py) check these cases, including constants passed through two helpers and an early return. Private helpers in a finished file must have their own indexed rows.

`--cpu` compares the order, operands and results of cache, interrupt and translation buffer operations. Unicorn runs the PAL routines and the C models against the same simulated processor state. The register and cache interfaces in `src/os/machine.h` have test addresses only. The exact code check links the corresponding MIPS code without simulator addresses.

The same test runs the exception, event and thread queue routines together. It compares saved and restored registers, device acknowledgements, interrupt priorities, thread states and messages. The C routines run at separate test addresses because their lengths differ from PAL. Both images run the PAL setup for the debug I/O page. The cartridge callback, debug packet handler and thread destruction call are observed at entry. The test stops at exception return. It does not model timing, cache contents or physical devices.

## Work on a function

1. Read the [contribution guide](../CONTRIBUTING.md), then look up the ID, file, size and C symbol in [docs/items.tsv](items.tsv).
2. Run `python tools/export.py` once if the lookup files are absent. Read the original instructions in `build/export/asm/ID.s`. The callers table records direct JAL sites. The strings table contains candidates.
3. Try `python tools/check.py --draft build/NAME/geometry.c --show func_8000EECC`. Repeat `--draft` for several translation units. With no selector it checks just those files. Each basename must identify one indexed file in scope. Use `--all` for a full check with drafts. Numeric VRAM and C symbols work as selectors too.
4. Check the items you touched. A full `python tools/check.py --write` updates the status column. Keep changes to matching status separate from intentional mods.

The checker compares big-endian MIPS words after resolving ELF relocations. For [OS assembly](../src/os/asm/), the verifier preprocesses the source, checks for instructions and procedure boundaries, then uses IDO `cc -non_shared -G 0 -mips2 -Wab,-mips3` and `ld -N`. The assembler receives MIPS III while the driver keeps 32-bit objects. The checker validates function sizes and offsets on each input object and checks the words after relocation. Direct jumps and RAM references must retain their relocations. The OS check requires every indexed C model and interior entry in a file to remain externally callable, even for a single selected routine. C data still has to match. Drafts inherit the indexed source file's flags. The working recipes are listed below. The original build settings remain uncertain.

| Indexed source | IDO 5.3 flags in addition to `-non_shared -G 0 -Wab,-r4300_mul -c` |
| --- | --- |
| `src/os/pak_*.c`, `src/os/pak_id.c`, `src/os/pak_read.c` | `-O2 -mips1` |
| Other `src/os/` files and `src/libc/print*.c` | `-O1 -mips2` |
| `src/libc/wide_integer.c`, `src/libc/wide_float.c` | `-O1 -mips3 -32` |
| `src/audio/` | `-O3 -mips2` |
| All other files | `-O2 -mips2` |

Use indexed C symbols for calls and [variable names](variables.tsv) for mapped addresses in the first 4 MiB of cached N64 RAM. Keep `D_80xxxxxx` for unnamed variables. The [name module](../tools/variables.py) translates them back when a tool reads an object file, so the tables and messages show addresses. The [linker address table](addresses.tsv) records instruction pairs for absolute names. Each pair uses LUI followed by ADDIU or LW in the same indexed function. One indexed load adds the slot offset between those instructions. Both the checker and the source build verify the pairs. The unpacker's destination `gMainProgramStart` (`D_80001E40`) is a recorded segment boundary at the start of a function. A direct jump to that function must use its function symbol. The checker rejects unmapped references.

[Section maps](sections.tsv) locate literal pools, initialized data and zero-filled storage. For a complete file the checker verifies every mapped literal, even if no instruction loads it. It resolves [switch tables](switches.tsv) against the functions that own them. A table enters the rebuild only with its matching owner. In an incomplete draft, a direct load can be checked in isolation. For a named constant that check covers the entire object. A pointer or indexed read requires a verified pool. The checker also reads [task buffer bounds](buffers.tsv) from the original graphics and audio descriptors. Each named buffer must have the verified size, address and pointer relocation. See [the evidence](facts.md) for the controls.

An optional `.strings` row places the leading strings of an IDO `.rodata` section separately when adjacent source groups contributed strings to one original pool. The `.rodata` row then locates the numeric constants and switches. The checker verifies the string bytes, alignment and any `R_MIPS_32` pointers from mapped `.data` to those strings. This describes the current source split. The original translation unit boundaries remain uncertain.

IDO sometimes understates the size of an object with a zero-filled tail. The checker reads storage directives emitted in the same compiler invocation as the object to measure those objects and cross-checks their positions in the ELF. It relocates initialized pointers before comparing the data. A verified pointer to an external `D_XXXXXXXX` symbol contributes four bytes to the rebuild. The target contributes bytes only when it is defined and checked separately.

IDO rounds sections to 16 bytes, so shortening an array can leave the section size unchanged. The checker compares the last object’s end with each mapped `.data` and `.bss` boundary. It also checks [alignment between objects](alignment.tsv) and rejects gaps addressed by an adjacent `lui` and memory instruction in PAL. This scan can miss indirect references. The initialized byte count includes checked alignment inside each range and excludes trailing alignment. BSS has no ROM payload. Its section headers and symbols contribute no loadable bytes. Each BSS section starts on a 16-byte boundary. The checker verifies [four larger gaps](bss-gaps.tsv) between sections without assigning that storage to any file. See [the BSS evidence](facts.md#bss-boundaries-and-the-sound-channels) for the limits of these checks.

## Optional analysis files

`python tools/rom.py` always runs the original decoder and refreshes `build/main.bin` and `build/pal.bin`. The latter begins at VRAM `0x80000400`. `python tools/export.py` also writes the combined image and uses the committed ranges to generate disassembly and lookup tables. Neither command needs the GUI.

To reproduce the decompilation text, use a fresh, private Ghidra 12.1.2 project under `build/`. Set `GHIDRA_HOME` to the Ghidra installation directory. The import takes several minutes. Choose an unused project name on each run.

```powershell
python tools/export.py
New-Item -ItemType Directory -Force build/ghidra | Out-Null
$project = 'PAL_' + (Get-Date -Format yyyyMMdd_HHmmss)
& "$env:GHIDRA_HOME\support\analyzeHeadless.bat" "$PWD\build\ghidra" $project -import "$PWD\build\pal.bin" -loader BinaryLoader -loader-baseAddr 80000400 -processor MIPS:BE:64:64-32addr -cspec o32 -noanalysis -scriptPath "$PWD\tools" -postScript ExportSote.java "$PWD" -max-cpu 2 -analysisTimeoutPerFile 360
```

The export writes `build/export/c/ID.c`, records failed decompilations in `unavailable.txt`, and compares 40 functions against a fresh decompiler interface in `compared.txt`. Treat inferred arguments and control flow with care. Keep Ghidra databases and exported files in the ignored `build/` directory.
