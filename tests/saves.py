"""Run the rebuilt PAL save path against a private in-memory EEPROM."""
import struct

import unicorn as uc
from unicorn import mips_const as reg
from resources import GUARD, RAM, machine, o32
from rebuild import verified_image

FILE = 0x8018D2C8
COPY = 0x80114708
PIF = 0x80197C60
QUEUE = 0x8013E360
TIMER_QUEUE = 0x80197C38
SIZE = 512
SLOT = 0x7A
BLOCK = 8

UNITS = {"src/save_and_input.c", "src/os/format.c", "src/libc/print.c", "src/libc/string.c",
         "src/libc/wide_integer.c", "src/libc/wide_float.c",
         "src/os/controller_io.c", "src/os/controller_query.c", "src/os/eeprom_probe.c", "src/os/eeprom_write.c",
         "src/os/eeprom_read.c", "src/os/eeprom_read_block.c", "src/os/eeprom_write_block.c",
         "src/os/system_init.c"}
CLOCK = {0x80013320, 0x80013424, 0x800192D0, 0x800B97D0, 0x800BAD48, 0x800C08C0}


def exercise(results, sections):
    selected = [r for r in results if r.item.file in UNITS or r.item.address in CLOCK]
    linked = verified_image(selected, sections)
    vm, call, verify = machine(linked, name="save", limit=1000000, wide=True, ull_to_f=True)
    # Keep the simulated audio queue busy during scheduler updates.
    vm.mem_map(0x04500000, 0x1000)
    vm.mem_write(0x0450000C, struct.pack(">I", 0x80000000))
    ticks = 0

    def put(address, body):
        vm.mem_write(address - RAM, bytes(body))

    def read(address, size):
        return bytes(vm.mem_read(address - RAM, size))

    # Slot resets read their four defaults from the linked save unit.
    verify(0x800D3FC4, b"\x01\x01\0\0")
    device = bytearray(SIZE)
    writes, reads, failures = [], [], []
    present = True
    locked = waiting = False
    request = None
    delays = 0

    def dma(direction, address):
        nonlocal request
        if not locked or address != PIF:
            raise ValueError("EEPROM access outside the SI lock or wrong PIF address")
        if direction == 1 and request is None:
            verify(PIF, bytes(4))
            verify(PIF + 60, struct.pack(">I", 1))
            request = bytearray(read(PIF + 4, 13))
            return
        if direction != 0 or request is None:
            raise ValueError("unpaired EEPROM DMA")
        if request[:4] == b"\xff\x01\x03\x00":
            if request[8] != 0xFE:
                raise ValueError("missing EEPROM status terminator")
            request[4:7] = bytes([0, 0x80 if present else 0, 0])
        else:
            block = request[3]
            start = block * BLOCK
            if not present or start >= SIZE or request[12] != 0xFE:
                raise ValueError(f"invalid EEPROM block transfer at {block}")
            if request[:3] == b"\x02\x08\x04":
                reads.append(block)
                request[4:12] = device[start:start+BLOCK]
                if failures and failures[0] == block:
                    failures.pop(0)
                    request[4] ^= 1
            elif request[:3] == b"\x0a\x01\x05":
                writes.append(block)
                device[start:start+BLOCK] = request[4:12]
            else:
                raise ValueError(f"unexpected EEPROM packet {request.hex()}")
        put(PIF + 4, request)
        request = None

    def service(cpu, pc, size, data):
        nonlocal locked, waiting, delays, ticks
        pc &= 0xFFFFFFFF
        a, b, c, d = (cpu.reg_read(reg.UC_MIPS_REG_A0 + i) & 0xFFFFFFFF for i in range(4))
        result = 0
        if pc == 0x800CA8D0:
            dma(a, b)
        elif pc in (0x800CA860, 0x800CA8A4):
            if (pc == 0x800CA860) == locked or request is not None:
                raise ValueError("unbalanced EEPROM access")
            locked = not locked
        elif pc == 0x800C3510:
            ticks += 312500  # Five milliseconds at 62.5 MHz per Count read.
            result = o32(ticks)
        elif pc == 0x800CA250:
            if waiting or locked or a != 0x80197C18 or (c, d) != (0, 750000):
                raise ValueError("unexpected EEPROM delay")
            waiting = True
            delays += 1
        elif pc == 0x800BE6E0:
            if a != (TIMER_QUEUE if waiting else QUEUE) or b or c != 1:
                raise ValueError("unexpected EEPROM queue receive")
            waiting = False
        cpu.reg_write(reg.UC_MIPS_REG_V0, result)
        cpu.reg_write(reg.UC_MIPS_REG_PC, cpu.reg_read(reg.UC_MIPS_REG_RA))

    for pc in (0x800CA8D0, 0x800CA860, 0x800CA8A4, 0x800CA250, 0x800BE6E0, 0x800C3510):
        vm.hook_add(uc.UC_HOOK_CODE, service, begin=o32(pc), end=o32(pc))

    # Check that a 20 ms wait samples the clock, runs the scheduler twice
    # and makes one final timestamp read after the wait.
    call(0x80013C88)
    verify(0x800D3EB0, struct.pack(">Q", 25000))
    verify(0x80190060, struct.pack(">Q", 7 * 312500))

    def expect_io(want_reads, want_writes):
        nonlocal delays
        if (waiting or locked or request is not None or failures or reads != list(want_reads)
                or writes != list(want_writes) or delays != len(reads) + len(writes)):
            raise ValueError(f"unexpected EEPROM activity, reads {reads}, writes {writes}, delays {delays}")
        for address in (FILE, COPY):
            verify(address - len(GUARD), GUARD)
            verify(address + SIZE, GUARD)
        reads.clear()
        writes.clear()
        delays = 0

    for address in (FILE, COPY):
        put(address - len(GUARD), GUARD)
        put(address + SIZE, GUARD)
    # Blank media triggers the signature check, four slot resets, and a full write.
    call(0x80014124)
    expect_io(range(64), range(64))
    default = bytearray(SIZE)
    default[:6] = b"\x73\x00Sh\x26\x00"
    default[0x1EE:0x1F2] = b"Sh\x26\x8c"
    for i in range(4):
        base = 6 + SLOT * i
        default[base] = 0x73
        default[base + 4:base + 16] = f"New Player {i+1}".encode("ascii")
        default[base + 20:base + 22] = b"\x01\x01"
        default[base + 29:base + 39] = b"\x03" * 10
        default[base + 120] = 0x8C
    verify(FILE, default)
    verify(COPY, default)
    if device != default:
        raise ValueError("blank EEPROM did not receive four reset slots")
    call(0x80014124)  # loading is latched
    call(0x80013A50)  # validation of an unchanged file
    expect_io([], [])

    # Hold a valid edit in slot 1 and a bad symbol in slot 2. Validation
    # repairs only slot 2 and writes back one changed 16-byte chunk.
    put(FILE + 10, b"Pilot 1\0")
    put(FILE + 10 + SLOT, b"!")
    call(0x80013A50)
    expect_io([0, 1, 2, 3], [0, 1, 2, 3])
    default[10:18] = b"Pilot 1\0"
    verify(FILE, default)
    verify(COPY, default)
    if device != default:
        raise ValueError("slot repair changed another slot")

    # A bad first word in the read-back triggers one retry.
    put(FILE + 10, b"R")
    failures.append(0)
    call(0x80014230)
    expect_io([0, 1, 0, 1], [0, 1, 0, 1])
    default[10] = ord("R")
    verify(COPY, default)
    if device != default:
        raise ValueError("read-back retry failed")
    # A fresh boot must load this edited name from the device without writing.
    put(0x800D4014, bytes(4))
    put(FILE, b"\xAA" * SIZE)
    put(COPY, b"\x55" * SIZE)
    call(0x80014124)
    expect_io(range(64), [])
    verify(FILE, default)
    verify(COPY, default)

    # Corrupt the stored slot itself. The write index is in eight-byte
    # blocks even though validation updates sixteen bytes at a time.
    put(0x800D4014, bytes(4))
    device[6 + 2 * SLOT + 0x78] ^= 1
    call(0x80014124)
    expect_io([*range(64), 46, 47], [46, 47])
    verify(FILE, default)
    verify(COPY, default)
    if device != default:
        raise ValueError("invalid slot check byte survived a reload")
    present = False
    put(FILE + 10, b"T")
    call(0x80014230)
    expect_io([], [])
    verify(COPY, default)
    print("MIPS save example passed with simulated EEPROM, four slots, repair, retry and absent device")
