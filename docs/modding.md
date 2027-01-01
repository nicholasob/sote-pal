# Making a local modification

Run [setup](../README.md#setup) and build the unchanged game once. Save the matching build's SHA-256 for comparison. Keep your work on a separate local branch or in a separate checkout.

## Change the player's full-health value

In [src/human.c](../src/human.c) find the definition of `gHumanMaxHealth`. Change the initializer on that line only.

```diff
-float gHumanMaxHealth = 100.0f;     /* full health */
+float gHumanMaxHealth = 125.0f;     /* full health */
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

In [src/frame_time.c](../src/frame_time.c), insert one line in `randomNumber`, immediately before the sign test. This example changes the random sequence by toggling the low bit of each new seed.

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

### Why a C function has an address

The N64 executes machine instructions. IDO generates them from C and tells the linker which names they refer to. The linker assigns addresses and fills in those references. An instruction has its own address in memory and can operate on a variable at a different address.

For example, `overlayResetMessage` in [overlay.c](../src/overlay.c) contains `gOverlayMessageFlags = 0;`. IDO generates two instructions for that line. In the original, the first runs at `0x80007838` and loads the upper part of the address. The second runs at `0x8000783C` and stores zero at `0x800D12C4`. Growing an earlier function can move both instructions while the variable stays at `0x800D12C4`. No handwritten assembly is needed.

The [address table](addresses.tsv) and [data references](data-units.tsv) record 111 instruction pairs in 34 original functions. These examples verify the PAL reconstruction. `make mod` checks the references emitted for the edited code, using the compiler's relocation records. You can add or remove a use of a variable. Use the symbol in C so the linker can follow it.

Try changing `overlaySetMessagePosition(45, 75);` to `overlaySetMessagePosition(100, 90);` in that same function. The [regression test](../tests/mod_cases.py) also removes the reset above, which shrinks the function from 160 to 152 bytes. It runs both versions to check that the new coordinates take effect and the edited function leaves the variable alone.

### Two different space limits

`make mod` reports code sizes in RAM and the compressed size on the cartridge separately. Both must fit.

| What must fit | What occupies the space | What to do if it overflows |
|---|---|---|
| Main code in RAM | The original uses 838,472 of 839,712 bytes for instructions. The remaining 1,240 bytes include alignment between files. | Reduce the compiled size of one or more main functions. An edit that shrinks another main function can help. |
| Packed main program in the ROM | The loader expands up to 530,704 compressed bytes into 974,528 bytes of code and data in RAM. The first resource starts immediately after the packed slot. | Reduce the compressed size. The number of bytes saved depends on how well the new contents compress. |

The 1,240 bytes are an upper bound on net growth in the current layout. The amount of alignment needed depends on which files change size. The loader has its own code region. Free space in the packed program cannot make either RAM region larger.

### Limits

- Keep the indexed function names and their source files. Existing C functions can grow, shrink or change order within a file. Assembly files move as units, preserving internal labels and relative branches. Adding functions or files requires further build support.
- The cartridge entry stays at `0x80000400` and the main image starts at `0x80001E40`. The loader and main code have separate RAM limits. The linker first preserves 16-byte object alignment. When space is tight it can reclaim verified zero padding between C objects, keeping instructions on four-byte boundaries and assembly units on 16-byte boundaries.
- Initialized data, constant pools, uninitialized storage and resources keep their mapped locations. Some literal values and pointer fields have additional checks. References encoded as raw numbers or in external files do not acquire relocation records automatically.

For comparison, [Ocarina of Time](https://github.com/zeldaret/oot) and [Majora's Mask](https://github.com/zeldaret/mm) describe limits on which parts can move. [Mario Kart 64's linker script](https://github.com/n64decomp/mk64/blob/master/mk64.ld) checks that major memory regions fit without overlapping.

## What the mod target checks

Both build targets require the same verified private inputs. The matching build recreates the original stream exactly. The mod build uses an alternative match search in [the compressor](../tools/lzh.py) to make room for edits. It leaves the resource directory at its original offsets and fills any unused end of the packed slot with zeros.

Before saving, the builder runs the compiled loader in a bounded MIPS emulator from the entry stub until it reaches the new address of the main routine. It compares all unpacked bytes with the linked program, then uses [ipl3checksum](https://github.com/Decompollaborate/ipl3checksum) to recalculate the two cartridge header check words. The [output map](../tools/cartridge.py) marks these bytes separately.

The [relocation test](../tests/mod_cases.py) exercises the affected calls and tables with specific edits. These checks cannot establish that an arbitrary mod plays correctly or runs on real hardware. Keep your ROMs, extracted inputs and saves private.
