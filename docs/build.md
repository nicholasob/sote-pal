# Building the PAL cartridge

Use commands from the repository root. Start with the [required dump and SHA-256](../README.md#setup). The setup script accepts exactly one revision and byte order. It reads your file locally and never downloads game content.

## Windows

Use 64-bit Python 3.13 with pip and [Git for Windows](https://gitforwindows.org/). This is the tested environment. PowerShell can run the Python commands directly. GNU Make is a convenience.

If you store your dump outside the checkout, set the path for this PowerShell session. Substitute the actual location on your computer.

```powershell
$env:SOTE_ROM = 'D:\My dumps\baserom.pal.z64'
python tools/setup.py
python tools/build.py
```

With the default `orig/baserom.pal.z64` path, omit the first line. An existing `SOTE_ROM` setting takes precedence over that file. IDO needs `msys-2.0.dll` from Git for Windows. The driver searches beside the Git installation and on `PATH`. It uses private temporary directories for compiler jobs.

## Linux and macOS

The installer selects an IDO release for x86-64 Linux, Arm64 Linux or macOS where available. The full build was tested on Windows. These hosts also need Python 3.12 or newer, pip and compatible wheels for the [pinned packages](../tools/requirements.txt).

```sh
export SOTE_ROM="$HOME/dumps/baserom.pal.z64"
make setup
make
```

The [Makefile](../Makefile) uses `python3` on these hosts. To select a different interpreter, use e.g. `make PYTHON=python3.13 setup` or run the Python commands directly with that interpreter.

## What setup does

1. [Validate the dump](../tools/rom.py) against the full file size and SHA-256. A digest identifies the bytes. It cannot establish where someone obtained the file.
2. [Install dependencies](../tools/setup.py) under the ignored `toolchain/` directory. The downloaded [IDO 5.3 v1.5 archive](https://github.com/decompals/ido-static-recomp/releases/tag/v1.5) must match its pinned SHA-256 before extraction. Setup checks the Python package versions and imports the required APIs in an isolated interpreter. It reinstalls missing or unusable packages from wheels. To use an existing trusted IDO installation, set `SOTE_CC` to the absolute path of its `cc` or `cc.exe`, with `ld` or `ld.exe` in the same directory.
3. [Extract the inputs](../tools/build.py) with the verified PAL decoder. These are actual game files and data. A [second digest](../tools/cartridge.py) covers the private bundle together with the ordered addresses, sizes and labels of the [external ranges](rom-inputs.tsv). Both source build modes verify that digest every time.

Installing or repairing tools may require a network connection. To prepare tools separately, run `make tools` or `python tools/setup.py --tools-only`. With the dependencies installed, `make extract` or `python tools/build.py --extract` creates the private bundle offline from the original ROM.

### Contents of the private bundle

| Input | Bytes |
|---|---:|
| Cartridge header and platform boot code | 4,096 |
| 27 external program ranges including RSP microcode | 73,539 |
| Resource files and remaining cartridge content | 12,041,392 |
| **Total** | **12,119,027** |

The bundle omits the indexed CPU instructions, the 63,361 bytes of initialized data and constants that the sources supply, and the original packed main program. It is enough to reconstruct the game **together with the sources**. Do not share it. The build has no account, license server or ownership token.

### What a fresh checkout can build

A checkout with tools alone lacks the game-specific data in all three rows above. The published SHA-256 values let the tools compare local files with the expected inputs. Neither the digests nor the address tables provide those bytes.

| Command | Required game input |
|---|---|
| `make tools` or `make test` | None. Neither produces a cartridge. |
| `make setup` or `make extract` | The complete unmodified PAL dump. |
| `make` or `make mod` | The exact private bundle, verified before compilation. |
| `make verify` | The complete PAL dump, even when a decoded image is cached. |

This is a local data requirement. A shared bundle would also work on another computer. A successful build establishes that the required data was available, without identifying who supplied it.

## Build and inspect

`make` compiles the project, links all objects with IDO `ld -r`, [places the sections](../tools/ido_order.py) at PAL addresses and [recompresses the main program](../tools/lzh.py). It verifies the complete cartridge hash before replacing `build/linked.z64`. `build/linked.o` is the intermediate relocatable object. `build/linked.tsv` identifies the source of each output range.

`make mod` writes `build/mod.z64`, `build/mod.o` and `build/mod.tsv`. It also writes `build/mod-functions.tsv` with the original and new RAM addresses and byte counts of each function. Look up a function by its original ID, even after it moves. See [Modding](modding.md) for examples and layout limits.

`make verify` uses a separate path. It reads the original ROM, checks each indexed function and the entry, generates `build/rebuilt.elf`, reads it back and compares the entire rebuilt cartridge with the original. It can run with installed tools and the original, even without `pal-inputs.bin`. See [Verification](verification.md).

In each range report (`linked.tsv`, `mod.tsv` or `rebuilt.tsv`), `ROM` gives cartridge offsets and `RAM` gives addresses after decompression. Both views include the main program. Count them separately. Uninitialized storage occupies RAM only. The build checks its layout with object symbols and compiler listings.

## Troubleshooting

| Message or symptom | Action |
|---|---|
| Missing ROM during setup or verification | Check `SOTE_ROM` and the filename. If the dump is in `orig/` and an old override is set, use `Remove-Item Env:SOTE_ROM` in PowerShell or `unset SOTE_ROM` in a POSIX shell. |
| Wrong ROM size or digest | Check your own dump's revision, byte order and size. Renaming a file does not convert it. |
| Missing `pal-inputs.bin` or the inputs differ from PAL | Restore the intended [input map](rom-inputs.tsv) and run `make extract` with your original. |
| Missing compiler or linker | Run `make tools`. Check whether `SOTE_CC` points to an incomplete installation. |
| Missing MSYS runtime | Install Git for Windows and open a fresh terminal. |
| Missing or unusable Python package | Use a supported 64-bit interpreter. Run `make tools` with the same Python executable that runs the build. If the import still fails, move `toolchain/python` aside and retry. |
| Cartridge hash differs after an edit | Use `make mod` for intentional changes. For a matching build, run `make check` to locate the first differences. |
| Build failed but a ROM is still present | The previous successful output may remain. Check the command's exit status and reported hash. |

`make clean` only removes named build products. It keeps `build/pal-inputs.bin`, tools, analysis files under `build/export/` and your original. Avoid blanket removal of ignored files in this checkout.
