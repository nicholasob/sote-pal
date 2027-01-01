"""Exercise compiled functions together in a fresh big-endian MIPS address space."""
import math
import struct
import unicorn as uc
from unicorn import mips_const as reg
from rebuild import verified_image


def bits(value):
    return int.from_bytes(struct.pack(">f", value), "big")


def exercise(results, sections):
    vm = uc.Uc(uc.UC_ARCH_MIPS, uc.UC_MODE_MIPS32 | uc.UC_MODE_BIG_ENDIAN)
    vm.mem_map(0, 0x400000)
    selected = [r for r in results if r.item.file == "src/geometry.c"
                or r.item.symbol in ("sinFloat", "cosFloat", "sqrtf")]
    entries = {r.item.symbol: r.item.address for r in selected if r.passed}
    for address, body in verified_image(selected, sections).items():
        vm.mem_write(address - 0x80000000, body)
    stack, stop = 0x803FF000, 0x803FFFF0

    def call(name, *args, after=0):
        vm.reg_write(reg.UC_MIPS_REG_SP, stack)
        vm.reg_write(reg.UC_MIPS_REG_RA, stop)
        for i, word in enumerate(args):
            if i < 4:
                vm.reg_write(reg.UC_MIPS_REG_A0 + i, word)
            else:
                vm.mem_write(stack - 0x80000000 + i * 4, struct.pack(">I", word))
        vm.emu_start(entries[name], stop + after, timeout=1_000_000, count=5000)
        if vm.reg_read(reg.UC_MIPS_REG_PC) != stop or vm.reg_read(reg.UC_MIPS_REG_SP) != stack:
            raise ValueError(f"{name} did not return normally")
        word = vm.reg_read(reg.UC_MIPS_REG_F0) & 0xFFFFFFFF
        return struct.unpack(">f", word.to_bytes(4, "big"))[0]

    # The return instruction in each NaN path loads the shared word
    # in its delay slot. Use raw bits so the host cannot quiet a NaN.
    nan = 0x800EF1A0
    reads, writes = [], []

    def watch(cpu, access, addr, size, value, data):
        addr += 0x80000000
        if access == uc.UC_MEM_WRITE:
            if not stack <= addr < addr + size <= stack + 16:
                writes.append(addr)
        elif addr < nan + 16 and addr + size > nan - 12:
            reads.append((addr, size))

    def trig(name, value, expected=None):
        reads.clear()
        writes.clear()
        vm.reg_write(reg.UC_MIPS_REG_F12, value)
        vm.reg_write(reg.UC_MIPS_REG_F0, 0xDEADBEEF)
        # Stop on the return hook. Stopping Unicorn at the return PC
        # itself can hide the delay-slot read on repeated NaN inputs.
        call(name, after=4)
        word = vm.reg_read(reg.UC_MIPS_REG_F0) & 0xFFFFFFFF
        if writes or reads != ([(nan, 4)] if expected == 0x7F810000 else []):
            raise ValueError(f"{name} touched unexpected memory for {value:08X}: {reads} {writes}")
        if expected is not None and word != expected:
            raise ValueError(f"{name}({value:08X}) returned {word:08X}, expected {expected:08X}")
        return word

    stop_hook = vm.hook_add(uc.UC_HOOK_CODE, lambda cpu, pc, n, data: cpu.emu_stop(), begin=stop, end=stop)
    handler = vm.hook_add(uc.UC_HOOK_MEM_READ | uc.UC_HOOK_MEM_WRITE, watch)
    try:
        for name, reference in (("cosFloat", math.cos), ("sinFloat", math.sin)):
            for x in (0, 0x80000000, 0x32800000, 0xB2800000):
                trig(name, x, bits(1.0) if name == "cosFloat" else x)
            # One ULP below the magnitude cutoff of 2**28.
            for x in (0x4D7FFFFF, 0xCD7FFFFF):
                val, = struct.unpack(">f", x.to_bytes(4, "big"))
                result, = struct.unpack(">f", trig(name, x).to_bytes(4, "big"))
                if not math.isclose(result, reference(val), abs_tol=1e-5):
                    raise ValueError(f"{name} failed below the cutoff for {x:08X}")
            for x in (0x4D800000, 0xCD800000, 0x7F7FFFFF, 0xFF7FFFFF, 0x7F800000, 0xFF800000):
                trig(name, x, 0)
            for x in (0x7F810000, 0xFF810000, 0x7FC00000, 0xFFC00000, 0x7F800001, 0xFFFFFFFF, 0x7FA51234):
                trig(name, x, 0x7F810000)
    finally:
        vm.hook_del(handler)
        vm.hook_del(stop_hook)

    def expect(target, *expected):
        if isinstance(target, float):
            actual = (target,)
        else:
            data = vm.mem_read(target - 0x80000000, 4 * len(expected))
            actual = struct.unpack(f">{len(expected)}f", data)
        if not all(math.isclose(x, y, abs_tol=1e-7) for x, y in zip(actual, expected)):
            raise ValueError(f"geometry example got {actual}, expected {expected}")

    a, b, t, u = 0x80200000, 0x80200010, 0x80200020, 0x80200030
    r, shift, world, inv = 0x80200100, 0x80200200, 0x80200300, 0x80200400
    vm.reg_write(reg.UC_MIPS_REG_F12, bits(1))
    expect(call("asinDegrees"), 90)
    vm.reg_write(reg.UC_MIPS_REG_F12, bits(-1))
    expect(call("acosDegrees"), 180)
    vm.reg_write(reg.UC_MIPS_REG_F12, bits(1))
    vm.reg_write(reg.UC_MIPS_REG_F14, bits(0))
    expect(call("atan2Degrees"), 90)
    for angle in (0, 30, -45, 90, 180):
        vm.reg_write(reg.UC_MIPS_REG_F12, bits(angle))
        call("sinCosDegrees", 0, t, t + 4)
        expect(t, math.sin(math.radians(angle)), math.cos(math.radians(angle)))
    call("vec3Set", a, bits(3), bits(4), 0)
    call("vec3Set", b, 0, 0, 0)
    expect(call("vec2DistanceSquared", a, b), 25)
    expect(call("vec2Distance", a, b), 5)
    expect(call("vec3DistanceSquared", a, b), 25)
    expect(call("vec3Distance", a, b), 5)
    call("vec2Scale", t, bits(2), a)
    call("vec2Normalize", t)
    expect(t, 0.6, 0.8)
    call("vec3Normalize", b)
    expect(b, 0, 0, 0)
    call("vec3Scale", b, bits(1e-6), a)
    call("vec3Normalize", b)
    expect(b, 3e-6, 4e-6, 0)
    call("vec3Normalize", a)
    expect(call("vec3Dot", a, a), 1)
    call("vec3Set", b, 0, 0, bits(1))
    call("vec3Copy", t, a)
    call("vec3Cross", t, t, b)
    expect(t, 0.8, -0.6, 0)
    call("vec3Negate", u, t)
    call("vec3Add", u, u, t)
    call("vec3Subtract", u, b, u)
    call("vec3Equal", u, b)
    if vm.reg_read(reg.UC_MIPS_REG_V0) != 1:
        raise ValueError("basis vector comparison failed")
    call("vec3AddScaled", t, b, bits(5), a)
    expect(t, 3, 4, 1)

    # Compose a quarter-turn about Z and a translation, then recover the local point.
    identity = [float(i == j) for i in range(4) for j in range(4)]
    vm.mem_write(shift - 0x80000000, struct.pack(">16f", *identity))
    call("mat4Copy", r, shift)
    call("vec4Set", r, 0, bits(1), 0, 0)
    call("vec4Set", r+16, bits(-1), 0, 0, 0)
    call("mat4SetRowVec3", shift, 3, t)
    call("mat4GetRowVec3", shift, 3, u)
    expect(u, 3, 4, 1)
    call("mat4Multiply", world, r, shift)
    call("mat4TransformDirection", u, t, world)
    expect(u, -4, 3, 1)
    call("mat4TransformPoint", u, t, world)
    expect(u, -1, 7, 2)
    call("mat4InverseRigid", inv, world)
    call("mat4TransformPoint", u, u, inv)
    expect(u, 3, 4, 1)
    call("mat4PreMultiply", shift, r)
    call("mat4PostMultiply", shift, inv)
    expect(shift, *identity)
    call("vec4Set", u, bits(3), bits(4), bits(1), bits(1))
    call("mat4Transform4", u, u, world)
    call("vec4Scale", u, bits(2), u)
    expect(u, -2, 14, 4, 2)
    print("MIPS geometry example passed, including aliasing, small vectors and inverse transforms")
