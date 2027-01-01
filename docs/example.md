# A worked match for vec2Normalize

## Find the contract

Work from the repository root. Read the row and its two neighbouring routines. Run `python tools/export.py` for the assembly and `build/pal.bin` if they are missing. The optional [Ghidra export](verification.md#optional-analysis-files) produces the C files.

```powershell
Select-String -Path docs/items.tsv -Pattern 'vec2Length|vec2Normalize|vec2DistanceSquared'
Get-Content build/export/asm/func_8000EE98.s
Get-Content build/export/asm/func_8000EECC.s
```

The item starts at `0x8000EECC` and ends just before `0x8000EF20`, 84 bytes including the final delay slot. Its third instruction calls `0x8000EE98`. That routine sums the squares of the two floats at offsets 0 and 4 and calls the single-precision square root at `0x800BE510`.

Ghidra initially gave `func_8000EE98` a `void` return type in `build/export/c/func_8000EE98.c`. The caller uses `$f0` after the call for a comparison and two divisions. The square root returns a float in that register. Use `float vec2Length(const Vec2 v)`.

## Read the comparison and stores

The caller loads a float from `0x800F0000 - 0x5E50 = 0x800EA1B0`. Resolve the address in the combined image by subtracting `0x80000400`.

```powershell
python -c "import struct,pathlib; b=pathlib.Path('build/pal.bin').read_bytes(); p=0x800ea1b0-0x80000400; print(b[p:p+4].hex(),struct.unpack_from('>f',b,p)[0])"
```

The bits are `38d1b717`, the single-precision representation of `0.0001f`. At `0x8000EEE8` the comparison tests whether that threshold is less than or equal to the returned length. The false branch skips the divisions. Equality goes through them. Both results are written to the input array. The implementation in `src/geometry.c` is therefore

```c
void vec2Normalize(Vec2 v)
{
    float length = vec2Length(v);

    if (length >= 0.0001f) {
        v[0] /= length;
        v[1] /= length;
    }
}
```

## Check the result and a counterexample

```powershell
python tools/check.py --show vec2Normalize
python tools/check.py --draft tests/local_literal.c vec2Normalize
```

The first command compiles the entire source file, resolves the call and the literal pool, and shows all 21 matching words. It reports `1/1 functions, 84/84 listed CPU bytes match`. To experiment, copy the file to `build/NAME/geometry.c`, edit one expression there and pass `--draft build/NAME/geometry.c --show vec2Normalize`. Keep earlier literals in the same order within the file.

The second command is an intentional failure. The draft defines a different float with an address-like name. The diagnostic `unmapped definition D_800EA1B0` prevents an incorrect substitution. The test in `tests/controls.py` also changes the literal directly and checks that the original bytes are compared. Check only the items you changed. A full `python tools/check.py --write` updates the status column in `docs/items.tsv`.
