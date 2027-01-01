# Contributing

The default build aims to reproduce the European Nintendo 64 cartridge exactly. Keep gameplay experiments in a separate branch and use the [mod build](docs/modding.md) for them.

## Keep game files local

- Use a dump from your own cartridge. Do not send ROMs, extracted data, compiler binaries, game assets, memory dumps or disassembler projects in commits, issues or comments.
- Keep `orig/`, `build/` and `toolchain/` ignored. The extracted `build/pal-inputs.bin` contains most of the cartridge contents. Never attach it to a report or cache it on a public runner.
- Contribute your own work. Do not use proprietary SDK files or leaked source. Cite public research when it informs a change.
- Review your staged files with `git diff --cached --stat` and `git diff --cached`. Run `make test` before committing and before sharing a branch.

### Before sharing

Use a full Git checkout for the [repository tests](tests/test_repository.py). They check the index and file versions in the locally available commit history, including other branches and tags. A deleted file can still be present in an earlier commit. The tests flag private paths, binary content, Git LFS pointers and some common patterns of encoded data. They cannot identify every possible representation of game data.

Check exactly what you intend to share. A source archive has no Git history to inspect. A shallow checkout can only check the history it has. Review attachments, release archives and build logs separately. If a private file entered the history, keep that history private and prepare a fresh source-only repository.

## Work on a match

1. Find the entry in [docs/items.tsv](docs/items.tsv). Its ID comes from the original address. Check the [research notes](docs/facts.md) and [worked example](docs/example.md).
2. Keep the change focused. Use clear names and label unproven choices with `guess:`. For inferred storage, document the neighboring bounds and plausible alternatives. Never insert raw instruction words, copied output or arbitrary padding to get a match.
3. Keep C, headers and MIPS assembly in LF format. Assembly is reserved for justified low-level code. Preserve the corresponding [C models](docs/os-models/) and tests.
4. Use `python tools/check.py --show ITEM` for the first difference. For changes to tables and file boundaries also run `make link`. Include a regression case for a verifier change.
5. For a matching change, run `make`, `make verify` and `make controls` with your own inputs. Include a short account of the change, tested host, command results and any remaining uncertainty.

## Names

Nobody here knows the original names. The names in the source describe what the code does. [docs/items.tsv](docs/items.tsv) holds the name of each function in its last column, and [docs/variables.tsv](docs/variables.tsv) the names of the variables. The other tables, the research notes, the tests and the messages use the address forms `func_XXXXXXXX` and `D_XXXXXXXX`, which never change.

- A function starts with its subject, for example `doorUpdate` or `soundPlayAt`. A variable shared by several functions starts with `g`, for example `gLives`. Types use PascalCase and constants UPPER_CASE.
- Say what the code shows. If it only suggests something, write `guess:` into the comment. If you cannot tell, keep the address form. That a name is ours needs no mark, all of them are.
- Choose your own words. Do not copy names from an SDK, from leaked source or from another project. The well-known short names of a few library types and graphics commands, such as `OSMesgQueue` and `G_ENDDL`, were here from the start and stay.
- What several files use is declared once, in the header of the part it belongs to. A file includes only the headers whose names it uses. [docs/source.md](docs/source.md) shows which file holds what.
- Give a number a name if it means something, for example a state, an area or a message. The same number in another role gets a name of its own. A plain amount stays a number.
- To name a variable, change every use in `src/` and add its row to `docs/variables.tsv`. To rename a function, change every use and the `symbol` column. The tests quote the source by address, so they need no change.
- Keep statements, operands and the order of local variables as they are. IDO's output depends on them. Run `make check` afterwards.

## Report a build issue

Include the operating system, Python version, command, first error and whether the input digest matched. Remove private paths and personal details. A small synthetic reproducer is ideal. See [the build guide](docs/build.md) and [verification guide](docs/verification.md) for details.
