# Making a local modification

Run [setup](../README.md#setup) and build the unchanged game once. Save the matching build's SHA-256 for comparison. Keep your work on a separate local branch or in a separate checkout.

## Change the player's full-health value

In [src/human_update.c](../src/human_update.c) find the definition of `D_800E2240`. Change the initializer on that line only.

```diff
-float D_800E2240 = 100.0f;      /* full health */
+float D_800E2240 = 125.0f;      /* full health */
```

Run either command from the root of your edited checkout.

```sh
make mod
```

```sh
python tools/build.py --mod
```

On success the output is `build/mod.z64`. The build prints the compressed size, the available space in the packed program slot and the custom SHA-256. The prior `build/linked.z64` stays untouched.

This changes the initial value at `0x800E2240` used by the on-foot player logic. The game can change it during play. To try an instruction change as well, change `+ 12345U` to `+ 12347U` in the random-number update in [src/frame_time.c](../src/frame_time.c). This changes the random sequence. The [local regression test](../tests/standalone_cases.py) compiles both edits on temporary copies, unpacks the modified game and checks the exact two changes in memory.

Revert your edits to return to a matching build. The regular `make` command deliberately fails if a change produces a different cartridge hash.

## Grow a function

In [src/frame_time.c](../src/frame_time.c), insert one line in `func_800B9750`, immediately before the sign test. This example changes the random sequence by toggling the low bit of each new seed.

```diff
     seed = (int)(seed * 1103515245U + 12345U);
+    seed ^= 1;
     if (seed < 0) {
```

Run `make mod` and open `build/mod-functions.tsv`. With this edit alone, IDO produces the following entries.

| Original ID | PAL address | Mod address | PAL bytes | Mod bytes |
|---|---|---|---:|---:|
| `func_800B9750` | `0x800B9750` | `0x800B9750` | 128 | 136 |
| `func_800B97D0` | `0x800B97D0` | `0x800B97D8` | 136 | 136 |

The second function keeps its name even though it moved eight bytes. Use its name in C and its new address for a debugger breakpoint. Leave [items.tsv](items.tsv) and the original digests unchanged.

## What can move

`make` and `make verify` use the PAL addresses and lengths to check the reconstruction. A function that changes size can move later instructions and alter calls across the program. `make mod` reads the sizes and offsets from the new compiler objects, then [places the functions](../tools/mod_layout.py) and [relocates references](../tools/ido_order.py). This includes direct calls, switch targets and function pointers emitted by IDO.

[Absolute addresses](addresses.tsv) and [references to data-only files](data-units.tsv) record 111 pairs of instructions in 34 PAL functions. Typically one instruction loads the high half of a data address and the other uses the low half. In a mod, both instructions can move within their function and the function itself can move. The builder finds each pair through IDO's relocation records and checks the address it actually computes. A `missing valid relocation pair` error names the expected symbol and function. Check whether the edit removed the reference, replaced the symbol with a numeric address or changed the way the compiler accesses it.

### Limits

- Keep the indexed function names and their source files. Existing C functions can grow, shrink or change order within a file. Assembly files move as units, preserving internal labels and relative branches. Adding functions or files requires further build support.
- The cartridge entry stays at `0x80000400` and the main image starts at `0x80001E40`. The loader and main code have separate RAM limits. The linker first preserves 16-byte object alignment. When space is tight it can reclaim verified zero padding between C objects, keeping instructions on four-byte boundaries and assembly units on 16-byte boundaries.
- The unmodified main code region has 1,240 bytes outside the indexed functions, including alignment. This is an upper bound on net growth. If an edit exceeds available RAM, reduce code size in the same region. Shrinking another function can help.
- Initialized data, constant pools, uninitialized storage and resources keep their mapped locations. Some literal values and pointer fields have additional checks. References encoded as raw numbers or in external files do not acquire relocation records automatically.
- The main image must still unpack to 974,528 bytes and fit in its 530,704-byte cartridge slot when compressed. Free space in the compressed slot cannot increase the code space in RAM.

For comparison, [Ocarina of Time](https://github.com/zeldaret/oot) and [Majora's Mask](https://github.com/zeldaret/mm) describe limits on which parts can move. [Mario Kart 64's linker script](https://github.com/n64decomp/mk64/blob/master/mk64.ld) checks that major memory regions fit without overlapping.

## What the mod target checks

Both build targets require the same verified private inputs. The matching build recreates the original stream exactly. The mod build uses an alternative match search in [the compressor](../tools/lzh.py) to make room for edits. It leaves the resource directory at its original offsets and fills any unused end of the packed slot with zeros.

Before saving, the builder runs the compiled loader in a bounded MIPS emulator from the entry stub until it reaches the new address of the main routine. It compares all unpacked bytes with the linked program, then uses [ipl3checksum](https://github.com/Decompollaborate/ipl3checksum) to recalculate the two cartridge header check words. The [output map](../tools/cartridge.py) marks these bytes separately.

The [relocation test](../tests/mod_cases.py) exercises the affected calls and tables with specific edits. These checks cannot establish that an arbitrary mod plays correctly or runs on real hardware. Keep your ROMs, extracted inputs and saves private.
