# Contributing

The default build aims to reproduce the European Nintendo 64 cartridge exactly. Keep gameplay experiments in a separate branch and use the [mod build](docs/modding.md) for them.

## Keep game files local

- Use a dump from your own cartridge. Do not send ROMs, extracted data, compiler binaries, game assets, memory dumps or disassembler projects in commits, issues or comments.
- Keep `orig/`, `build/` and `toolchain/` ignored. The extracted `build/pal-inputs.bin` contains most of the cartridge contents. Never attach it to a report or cache it on a public runner.
- Contribute your own work. Do not use proprietary SDK files or leaked source. Cite public research when it informs a change.
- Review your staged files with `git diff --cached --stat` and `git diff --cached`. Run `make test` before committing. The repository checks inspect the Git index when available.

## Work on a match

1. Find the entry in [docs/items.tsv](docs/items.tsv). Its ID comes from the original address. Check the [research notes](docs/facts.md) and [worked example](docs/example.md).
2. Keep the change focused. Use clear names and label unproven choices with `guess:`. For inferred storage, document the neighboring bounds and plausible alternatives. Never insert raw instruction words, copied output or arbitrary padding to get a match.
3. Keep C, headers and MIPS assembly in LF format. Assembly is reserved for justified low-level code. Preserve the corresponding [C models](docs/os-models/) and tests.
4. Use `python tools/check.py --show ITEM` for the first difference. For changes to tables and file boundaries also run `make link`. Include a regression case for a verifier change.
5. For a matching change, run `make`, `make verify` and `make controls` with your own inputs. Include a short account of the change, tested host, command results and any remaining uncertainty.

## Report a build issue

Include the operating system, Python version, command, first error and whether the input digest matched. Remove private paths and personal details. A small synthetic reproducer is ideal. See [the build guide](docs/build.md) and [verification guide](docs/verification.md) for details.
