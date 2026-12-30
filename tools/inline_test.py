"""Supply an IDO source variant to test whether a static helper contributes code."""
import re
import struct

from rabbitizer import Instruction
from sections import written_register

# Preserve source offsets but ignore delimiters in C strings, characters and comments.
NON_CODE = re.compile(r'''//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*' ''', re.S | re.X)


def without_body(text, name, replacement=""):
    """Replace one simple function body in memory, retaining the line numbers."""
    flat = NON_CODE.sub(lambda m: " " * len(m[0]), text)
    # Storage class may follow the return type. K&R definitions declare
    # their parameters between the argument list and the opening brace.
    # The diagnostic ELF already identifies this function as static. A
    # definition can inherit linkage from an earlier static declaration.
    pattern = (r"\b" + re.escape(name)
               + r"\s*\([^;{}]*\)\s*(?:[A-Za-z_]\w*[^;{}]*;\s*)*\{")
    # A braced condition such as if (helper(n) > 9) { also matches
    # the K&R pattern. Only a file-scope declarator can define a function.
    matches = [m for m in re.finditer(pattern, flat)
               if flat.count("{", 0, m.start()) == flat.count("}", 0, m.start())]
    if len(matches) != 1:
        return None
    match, = matches
    start = match.end()
    level = 1
    for brace in re.finditer("[{}]", flat[start:]):
        level += 1 if brace[0] == "{" else -1
        if not level:
            end = start + brace.start()
            # This diagnostic is only compiled. An empty body also works
            # for a struct result or a typedef for void, unlike return 0.
            return text[:start] + replacement + "\n" * text.count("\n", start, end) + text[end:]
    return None


SP = 29
FP = 32
HI, LO = 64, 65
ARGUMENTS = {4, 5, 6, 7, FP + 12, FP + 13, FP + 14, FP + 15}
RESULTS = {2, FP}
PRESERVED = {0, *range(16, 24), 28, 29, 30, *range(FP + 20, FP + 32)}


def fixed_outputs(word, known):
    """Registers defined entirely by immediates or previously fixed inputs."""
    op, fn = word >> 26, word & 63
    rs, rt, rd = (word >> 21) & 31, (word >> 16) & 31, (word >> 11) & 31
    if 8 <= op <= 15 and rs in known:  # arithmetic, logical immediates and lui
        return (rt,)
    if op == 0:
        if fn in (16, 18) and (HI if fn == 16 else LO) in known:
            return (rd,)
        if rs in known and rt in known:
            if fn in (24, 25):  # mult, multu
                return HI, LO
            if fn in (0, 2, 3, 4, 6, 7, 32, 33, 34, 35, 36, 37, 38, 39, 42, 43):
                return (rd,)
    if op == 17:
        if rs == 4 and rt in known:  # mtc1
            return (FP + rd,)
        if rs == 0 and FP + rd in known:  # mfc1
            return (rt,)
        if rs in (16, 17) and fn < 8:  # add, sub, mul, div, sqrt, abs, mov, neg
            regs = (rd, rt) if fn < 4 else (rd,)
            width = rs - 15
            if all(FP + r + i in known for r in regs for i in range(width)):
                return tuple(FP + ((word >> 6) & 31) + i for i in range(width))
    return ()


def fixed_arguments(text, start, end, at, relocations, entry=()):
    """Recognize constant arguments in a JAL's basic block, including its delay slot.

    The entry registers already hold fixed values in every call of this procedure.
    """
    # Only untouched inputs may cross a join. An intervening call or a
    # back edge can change them. A relocated LUI is an address.
    block = start
    inputs = set(entry)
    clobbered = set()
    for pos in range(start, end, 4):
        word, = struct.unpack_from(">I", text, pos)
        insn = Instruction(word)
        if pos < at and inputs:
            if insn.isFunctionCall():
                inputs.clear()
            else:
                clobbered.add((pos, written_register(insn)))
                if insn.modifiesFd() or insn.modifiesFs() or insn.modifiesFt():
                    clobbered.update((pos, i) for i in inputs if i >= FP)
        if insn.isBranch() or (insn.isJumpWithAddress() and not insn.isFunctionCall()):
            target = (pos + insn.getBranchOffsetGeneric() if insn.isBranch()
                      else (word & 0x3FFFFFF) << 2)
            if target <= at <= pos:
                inputs.clear()
            if block < target <= at:
                block = target
        elif insn.isJump() and not insn.isFunctionCall() and word != 0x03E00008:
            inputs.clear()
        if pos < at and (insn.isBranch() or insn.isJump()):
            block = max(block, pos + 8)
    known = {0, *inputs} - {r for p, r in clobbered if p < block}
    for pos in range(block, min(end, at + 8), 4):
        if pos == at:
            continue
        word, = struct.unpack_from(">I", text, pos)
        insn = Instruction(word)
        outputs = fixed_outputs(word, known) if pos not in relocations else ()
        if outputs:
            known.update(outputs)
        else:
            reg = written_register(insn)
            if reg:
                known.discard(reg)
            if insn.modifiesHI() or insn.modifiesLO():
                known.difference_update((HI, LO))
            if insn.modifiesFd() or insn.modifiesFs() or insn.modifiesFt():
                known.difference_update(range(FP, FP + 32))
    return known & ARGUMENTS


def constant_return(text, start, end, arguments, calls, active=()):
    """Result registers that this diagnostic helper fixes at one call site, if it has no other effect.

    The calls map each JAL to the bounds of another private helper, which has to be constant as well.
    """
    def word(pos):
        return struct.unpack_from(">I", text, pos)[0]

    if start in active or end - start < 8 or word(end - 8) != 0x03E00008:
        return set()
    known, slots = {0, *arguments}, set()
    frame = 0
    order = list(range(start, end, 4))
    # Execute each JAL's delay slot before inspecting the argument registers.
    for i, pc in enumerate(range(start, end - 4, 4)):
        if word(pc) >> 26 == 3:
            order[i], order[i + 1] = order[i + 1], order[i]
    for pos in order:
        insn = word(pos)
        op, rs, rt, offset = insn >> 26, (insn >> 21) & 31, (insn >> 16) & 31, insn & 0xFFFF
        # The frame, the saved return address and the argument home area are private.
        if insn in (0, 0x03E00008) or insn >> 16 in (0xAFBF, 0x8FBF):
            continue
        if insn >> 16 == 0x27BD:
            frame += ((offset ^ 0x8000) - 0x8000)
            continue
        if rs == SP and op in (35, 43, 49, 53, 57, 61):
            # Track individual words so a half-overwritten double is unknown.
            first = rt if op in (35, 43) else FP + rt
            width = 2 if op in (53, 61) else 1
            regs = set(range(first, first + width))
            area = {frame + offset + i * 4 for i in range(width)}
            if min(area) < frame or max(area) > 12:
                return set()
            if op in (43, 57, 61):
                slots.difference_update(area)
                if regs <= known:
                    slots.update(area)
            elif area <= slots:
                known.update(regs)
            else:
                return set()
            continue
        # Both outcomes of a test of fixed inputs must be free of side effects.
        if op == 1 and rt < 4 and rs in known:  # bltz, bgez and their likely forms
            continue
        if op in (4, 5, 6, 7, 20, 21, 22, 23) and rs in known and rt in known:
            continue
        if op == 3:
            if pos not in calls:
                return set()
            outputs = constant_return(text, *calls[pos], known & ARGUMENTS, calls, (*active, start))
            known.intersection_update(PRESERVED)
            slots.difference_update(range(frame, frame + 16, 4))
        else:
            outputs = fixed_outputs(insn, known)
        if not outputs:
            return set()
        known.update(outputs)
    return known & RESULTS
