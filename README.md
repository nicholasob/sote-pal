# Star Wars: Shadows of the Empire

An unofficial matching decompilation of the **European Nintendo 64 release**. Build a byte-for-byte copy of the PAL cartridge from C, MIPS assembly and data extracted from your own cartridge dump. A separate target builds local modifications.

**You need your own original PAL ROM for setup.** This repository contains no ROM, extracted input bundle or compiler. Setup downloads build tools only. Keep the dump, the extracted data and all generated ROMs private.

## Setup

Use 64-bit Python 3.12 or newer with pip. On Windows, install [Git for Windows](https://gitforwindows.org/) for its MSYS runtime. GNU Make is optional. Run commands from the repository root.

1. Create a directory named `orig`.
2. Place your unmodified big-endian dump at `orig/baserom.pal.z64`. Alternatively, set `SOTE_ROM` to the full path of a file stored elsewhere.
3. Run `make setup` or `python tools/setup.py`.

| Required input | Value |
|---|---|
| Region and revision | Europe (PAL), `NSWP`, revision 0 |
| Format | Big-endian `.z64` |
| Size | 12,582,912 bytes |
| SHA-256 | `e9a7566a699e2c885d3cf86eb366f9fcd36e06a68f1ca0419700bbec44e3eacb` |

Setup verifies the entire dump before downloading tools. It installs [IDO 5.3](https://github.com/decompals/ido-static-recomp/releases/tag/v1.5) and [pinned Python packages](tools/requirements.txt) under `toolchain/`, then extracts `build/pal-inputs.bin`. It leaves the original unchanged. See [setup details](docs/build.md) for other hosts, offline use and troubleshooting.

## Build

After setup, both build targets work offline with the verified input bundle. You can put the original ROM away.

| Goal | GNU Make | Python | Output |
|---|---|---|---|
| Reproduce PAL exactly | `make` | `python tools/build.py` | `build/linked.z64` |
| Build local edits | `make mod` | `python tools/build.py --mod` | `build/mod.z64` |
| Compare directly with your original | `make verify` | `python tools/check.py --rom` | `build/rebuilt.z64` |
| Remove generated outputs and keep inputs | `make clean` | `python tools/clean.py` | Preserves `build/pal-inputs.bin` |

The default build writes the ROM only if its full SHA-256 matches the value above. `make verify` also checks every indexed function and compares all cartridge bytes with your original. This extra check needs the original ROM again.

**Custom builds** let existing C functions grow, shrink and move. `make mod` updates code references and lists the new addresses in `build/mod-functions.tsv`. Data and resource locations stay fixed. The edited code must fit its reserved region in RAM and the compressed program must fit its cartridge slot. See [tested examples and the two space limits](docs/modding.md).

## What comes from source

The [function index](docs/items.tsv) covers the loader and main CPU program, including libraries. Run `make check` with your original ROM to reproduce these counts.

| Matching source | Functions | CPU bytes |
|---|---:|---:|
| C | 1,156 | 838,040 |
| MIPS assembly | 23 | 4,040 |
| **Total** | **1,179** | **842,080** |

The separate [entry stub](src/os/asm/entry.s) adds 20 bytes. All [23 assembly routines](docs/assembly.tsv) belong to the OS and retain [C models](docs/os-models/) for study and tests. The counts exclude alignment, data, RSP microcode and other packed segments.

The sources also supply **63,361 bytes of initialized data and constants**. The build recompiles the indexed CPU code and recompresses the main program.

The [private bundle](docs/build.md#contents-of-the-private-bundle) supplies 73,539 bytes of [external data and microcode](docs/rom-inputs.tsv), the cartridge header, platform boot code and files after the packed program. A checkout alone lacks the game data needed to reproduce PAL. Anyone with a copy of the extracted bundle has the same build inputs, so protect it like the ROM.

## Explore the project

- [Build and troubleshooting](docs/build.md) covers setup, inputs, output maps and checks.
- [Modding](docs/modding.md) covers editing the player's full-health value and resizing a function.
- [Verification](docs/verification.md) explains the IDO link, MIPS tests and analysis tools.
- [Worked example](docs/example.md) follows one function through a matching build.
- [Research notes](docs/facts.md) record evidence, unresolved questions and alternative interpretations.
- [Contributing](CONTRIBUTING.md) explains how to check changes and keep game files out of Git.

The build interface draws on [Ocarina of Time](https://github.com/zeldaret/oot#building), [Super Mario 64](https://github.com/n64decomp/sm64#building) and [Mario Kart 64](https://github.com/n64decomp/mk64). The source is a reconstruction. Matching bytes alone cannot identify original names, types or file boundaries.

This is an independent research project, unaffiliated with the game's publishers and rights holders. Game content and trademarks belong to their respective owners.
