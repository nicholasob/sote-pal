"""Remove named outputs only. Keep the original, tools, inputs and user files."""
from rom import BUILD, ROM


def main():
    outputs = (
        "linked.z64", "linked.tsv", "linked.o",
        "mod.z64", "mod.tsv", "mod.o", "mod-functions.tsv",
        "rebuilt.z64", "rebuilt.tsv", "rebuilt.elf",
        "main.bin", "pal.bin", "failures.tsv", "draft-failures.tsv", "c-failures.tsv",
    )
    for name in outputs:
        path = BUILD / name
        if path.is_file() and path.resolve() != ROM.resolve():
            path.unlink()
            print(f"Removed build/{name}")


if __name__ == "__main__":
    main()
