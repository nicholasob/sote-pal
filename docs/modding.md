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

## What fits

The current linker preserves PAL addresses. Start with changes to existing scalar values, arithmetic, conditions or constants. Two equivalent-looking C expressions can have different compiled sizes.

- Each indexed function must keep its symbol, position and compiled size. A smaller function also fails this check. Adding a new `.c` or `.s` file under `src/` requires an entry in the project tables.
- [Absolute addresses](addresses.tsv) and [references to data-only files](data-units.tsv) identify 111 instruction pairs in 34 functions. Even an edit that preserves a function's size can move one of those instructions and fail with `invalid linker address`. Look up the two reported addresses in the `hi` and `lo` columns to find the affected reference.
- Initialized data, constant pools and uninitialized storage must still fit their mapped locations. Some literal values and pointer fields have additional checks.
- The main program must still unpack to 974,528 bytes and fit in its 530,704-byte cartridge slot when compressed.
- Changes that require moving other functions, growing a section or adding resources need additional layout work. The tool reports a failure if the edit does not fit.

A message about function names, offsets or sizes means the generated object no longer fits the index. To inspect a particular function against the original, make your ROM available again and run `python tools/check.py --show ITEM` with the symbol or address from [items.tsv](items.tsv). Keep the original digests and input map intact.

### Why a small change can fail

The [object checks](../tools/build.py) enforce the existing positions and sizes even in mod mode. Free space in the compressed cartridge slot does not give a function more space in RAM.

For example, IDO compiled the random-number routine `func_800B9750` to 128 bytes with either increment above. Inserting `seed ^= 1;` before `if (seed < 0)` grew it to 136 bytes. In that object the next function would begin at `0x800B97D8`, eight bytes past its indexed address. The linker checks rejected the second edit before compression.

Projects that can move code and update its references often call this **shiftable**. [Ocarina of Time](https://github.com/zeldaret/oot) and [Majora's Mask](https://github.com/zeldaret/mm) describe limits on which parts can move. [Mario Kart 64's linker script](https://github.com/n64decomp/mk64/blob/master/mk64.ld) checks that major memory regions fit without overlapping. Supporting that flexibility here would require resolving moved code and data references, including references in external inputs, while preserving the original layout for matching builds.

## What the mod target checks

Both build targets read the same verified private inputs and run the same linker checks. The matching build recreates the original stream exactly. The mod build uses an alternative match search in [the compressor](../tools/lzh.py) to make room for edits. It leaves the resource directory at its original offsets and fills any unused end of the packed slot with zeros.

Before saving, the builder runs the compiled decoder in a bounded MIPS emulator and compares its result with the modified program. It uses [ipl3checksum](https://github.com/Decompollaborate/ipl3checksum) to recalculate the two cartridge header check words. The [output map](../tools/cartridge.py) marks these bytes separately.

These checks establish that the edited image fits and unpacks correctly. They cannot establish that the whole game boots, plays correctly or runs on real hardware. Keep your ROMs, extracted inputs and saves private.
