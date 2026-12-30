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
2. [Install dependencies](../tools/setup.py) under the ignored `toolchain/` directory. The downloaded [IDO 5.3 v1.5 archive](https://github.com/decompals/ido-static-recomp/releases/tag/v1.5) must match its pinned SHA-256 before extraction. Python packages install locally from wheels. Setup reuses installed tools. To use an existing trusted IDO installation, set `SOTE_CC` to the absolute path of its `cc` or `cc.exe`, with `ld` or `ld.exe` in the same directory.
3. [Extract the inputs](../tools/build.py) with the verified PAL decoder. These are actual game files and data. A second digest covers the private bundle together with the ordered addresses, sizes and labels of the [external ranges](rom-inputs.tsv). Both source build modes verify that digest every time.

Only the first setup needs a network connection for missing tools. To prepare tools separately, run `make tools` or `python tools/setup.py --tools-only`. With the dependencies installed, `make extract` or `python tools/build.py --extract` creates the private bundle offline from the original ROM.

### Contents of the private bundle

| Input | Bytes |
|---|---:|
| Cartridge header and platform boot code | 4,096 |
| 27 external program ranges including RSP microcode | 73,539 |
| Resource files and remaining cartridge content | 12,041,392 |
| **Total** | **12,119,027** |

The bundle omits the indexed CPU instructions and the original packed main program. It is enough to reconstruct the game **together with the sources**. Do not share it. The build has no account, license server or ownership token.

## Build and inspect

`make` compiles the project, links all objects with IDO `ld -r`, [places the sections](../tools/ido_order.py) at PAL addresses and [recompresses the main program](../tools/lzh.py). It verifies the complete cartridge hash before replacing `build/linked.z64`. `build/linked.o` is the intermediate relocatable object. `build/linked.tsv` identifies the source of each output range.

`make mod` writes the corresponding `mod` files. See [Modding](modding.md) for a tested edit and the current layout limits. The two builds never share an output filename.

`make verify` uses a separate path. It reads the original ROM, checks each indexed function and the entry, generates `build/rebuilt.elf`, reads it back and compares the entire rebuilt cartridge with the original. It can run with installed tools and the original, even without `pal-inputs.bin`. See [Verification](verification.md).

In each TSV report, `ROM` gives cartridge offsets and `RAM` gives addresses after decompression. Both views include the main program. Count them separately. Uninitialized storage occupies RAM only. The build checks its layout with object symbols and compiler listings.

## Troubleshooting

| Message or symptom | Action |
|---|---|
| Missing ROM during setup or verification | Check `SOTE_ROM` and the filename. Paths containing spaces are supported. |
| Wrong ROM size or digest | Check your own dump's revision, byte order and size. Renaming a file does not convert it. |
| Missing `pal-inputs.bin` or the inputs differ from PAL | Restore the intended [input map](rom-inputs.tsv) and run `make extract` with your original. |
| Missing compiler or linker | Run `make tools`. Check whether `SOTE_CC` points to an incomplete installation. |
| Missing MSYS runtime | Install Git for Windows and open a fresh terminal. |
| Missing Python package or unavailable wheel | Use a supported 64-bit interpreter. Run `make tools` with the same Python executable that runs the build. |
| Cartridge hash differs after an edit | Use `make mod` for intentional changes. For a matching build, run `make check` to locate the first differences. |
| Build failed but a ROM is still present | The previous successful output may remain. Check the command's exit status and reported hash. |

`make clean` only removes named build products. It keeps `build/pal-inputs.bin`, tools, analysis files under `build/export/` and your original. Avoid blanket removal of ignored files in this checkout.
