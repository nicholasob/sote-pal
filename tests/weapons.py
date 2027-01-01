"""Exercise ship firing and projectile allocation in the locally rebuilt ELF."""
import struct

import unicorn as uc
from unicorn import mips_const as reg
from linked import CallBuffers, guarded_calls
from rebuild import verified_image
from resources import GUARD, RAM, machine

FIRE, RESET = 0x80097DE8, 0x80098500
SHOT, MISSILE = 0x800324B0, 0x8007ED74
MISSILE_EXPLODE, MISSILE_LATE = 0x8007F3D8, 0x8007F954
PROXIMITY, SEND_MESSAGE, TERRAIN_HEIGHT = 0x800272C8, 0x80026744, 0x800201F4
VEC3_CROSS = 0x8000F240

KIND2_ROUTINES = {
    MISSILE, MISSILE_EXPLODE, MISSILE_LATE, PROXIMITY, SEND_MESSAGE, TERRAIN_HEIGHT,
    0x800102E0, VEC3_CROSS, 0x8000F1E0, 0x8000F0E4, 0x8000F0A4, 0x800BE510,
}
ROUTINES = {FIRE, RESET, SHOT, MISSILE, 0x80011970, 0x800102E0, 0x8000F2C8, 0x8000F2F4,
            0x8000F1E0, 0x8000F0A4, 0x8000F0E4, 0x800BE510} | KIND2_ROUTINES
SHIP, NODE, SHOTS, MISSILES, FIGHTERS = (0x80200000 + i * 0x1000 for i in range(5))
BLASTER, ROCKET = (int.from_bytes(w, "big") for w in (b"blas", b"misl"))
TAG_MISL, TAG_OUTR, TAG_PATR, TAG_PROX = (
    int.from_bytes(w, "big") for w in (b"Misl", b"OutR", b"Patr", b"prox")
)


def _f32(value):
    return struct.unpack(">I", struct.pack(">f", value))[0]


def exercise_kind2(results, sections):
    """Exercise missile kind 2 target lookup (D_80114190) and OutR collision path."""
    sound3d = []
    outr_msgs = []
    patr_msgs = []
    outr_handler = 0x802F0000
    patr_handler = 0x802F0010

    def on_sound3d(a0, a1, a2, a3):
        sound3d.append((a0, a1, a2, a3))

    def on_outr(actor, msg, same, _):
        outr_msgs.append((actor, msg, same, mem.load(msg, "IfI3f")))

    def on_patr(actor, msg, same, _):
        patr_msgs.append((actor, msg, same))

    vm, call, verify, executed = guarded_calls(
        results, sections, KIND2_ROUTINES, "missile kind 2", 60000,
        ((0x800E2B90, 20), (0x800DDCE0, 8)),
        void_calls={0x8000743C: on_sound3d, outr_handler: on_outr, patr_handler: on_patr},
    )
    mem = CallBuffers(vm)

    # Guard the entire Misl..Patr slot run [0x80114138, 0x801141D0) with distinct
    # sentinels so any read of a neighbor or Patr (0x801141C0) produces the wrong target.
    slot_base, slot_end = 0x80114138, 0x801141D0
    slot_window = bytearray()
    for addr in range(slot_base, slot_end, 4):
        slot_window.extend(struct.pack(">I", 0x80370000 | (addr & 0xFFFF)))

    missile = mem.alloc(0xAC)
    outr_actor = mem.alloc(0x198)
    outr_actor_alt = mem.alloc(0x198)
    patr_actor = mem.alloc(0x170)
    owner = mem.alloc(0x70)
    matrix = mem.alloc(0x40)
    offset = mem.alloc(0x0C)
    patr_list = mem.alloc(0x28)
    outr_list = mem.alloc(0x28)
    actor_table = mem.alloc(12)

    struct.pack_into(">I", slot_window, 0x80114140 - slot_base, 1)           # D_80114138.count
    struct.pack_into(">I", slot_window, 0x80114160 - slot_base, missile)     # D_80114160 ('Misl')
    struct.pack_into(">I", slot_window, 0x80114190 - slot_base, outr_actor)  # D_80114190 (unset slot 18 ptr)
    struct.pack_into(">I", slot_window, 0x801141C0 - slot_base, patr_actor)  # D_801141C0 ('Patr')
    vm.mem_write(slot_base - RAM, bytes(slot_window))

    # Both synthetic lists are solid.
    mem.store(patr_list, "10I", TAG_PATR, 2, 1, 0x170, patr_actor, 0, 0, 0, 0, patr_handler)
    mem.store(outr_list, "10I", TAG_OUTR, 2, 1, 0x198, outr_actor, 0, 0, 0, 0, outr_handler)
    mem.store(actor_table, "3I", patr_list, outr_list, 0)
    mem.store(0x80113E00, "I", actor_table)
    mem.store(0x80113DD0, "2f", 0.0, 0.0)   # D_80113100.camera.position x/y
    mem.store(0x80190068, "d", 0.1)         # D_80190068 frame dt

    mem.store(owner, "I", TAG_PATR)
    mem.store(patr_actor, "I", TAG_PATR)
    mem.store(outr_actor, "I", TAG_OUTR)
    mem.store(outr_actor_alt, "I", TAG_OUTR)
    # Place OutR actor matrix off-axis to confirm kind 2 still flies straight.
    mem.store(outr_actor + 0x50, "3f", 100.0, 30.0, 50.0)
    mem.store(matrix, "16f", 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 9.0, 18.0, 47.0, 1)
    mem.store(offset, "3f", 1.0, 2.0, 3.0)

    def spawn_kind2(ptr_value, expect_count):
        struct.pack_into(">I", slot_window, 0x80114190 - slot_base, ptr_value)
        mem.store(0x80114190, "I", ptr_value)
        mem.store(missile, "Ih", TAG_MISL, 1)
        mem.store(missile + 0x90, "h", -2)  # MISSILE_FREE
        res = call(MISSILE, matrix, offset, _f32(100.0), _f32(1.0), 2, owner,
                   writable=((missile, 0xAC), (0x800E2B9C, 4)))
        if res != 1:
            raise ValueError(f"kind 2 spawn returned {res}, expected 1")
        verify(slot_base, bytes(slot_window))
        verify(0x800E2B9C, struct.pack(">i", expect_count))
        verify(missile + 0x50, struct.pack(">3f", 10.0, 20.0, 50.0))
        verify(missile + 0x70, struct.pack(">7f", 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 100.0))
        want_target = (ptr_value + 0x20) & 0xFFFFFFFF
        verify(missile + 0x90, struct.pack(">hhIff", 0, 2, want_target, 0.0, 2.0))
        verify(missile + 0xA4, struct.pack(">II", owner, 0))

    # Two different pointers at D_80114190 change the selected matrix.
    # At the initial BSS value of zero the machine computes address 0x20.
    spawn_kind2(0, 1)
    spawn_kind2(outr_actor_alt, 2)
    spawn_kind2(outr_actor, 3)
    if sound3d:
        raise ValueError(f"kind 2 spawn emitted unexpected 3D sound {sound3d}")

    # The first step goes straight ahead. A Patr at distance zero and
    # an OutR on the 20-unit boundary should both miss.
    mem.store(patr_actor + 0x50, "3f", 10.0, 30.0, 50.0)
    mem.store(outr_actor + 0x50, "3f", 30.0, 30.0, 50.0)
    call(MISSILE_LATE, missile, writable=((missile, 0xAC),))
    verify(slot_base, bytes(slot_window))
    verify(missile + 0x50, struct.pack(">3f", 10.0, 30.0, 50.0))
    verify(missile + 0x70, struct.pack(">3f", 0.0, 1.0, 0.0))
    verify(missile + 0x90, struct.pack(">hhI", 0, 2, outr_actor + 0x20))
    if patr_msgs or outr_msgs or sound3d:
        raise ValueError(f"unexpected hit at boundary: patr={patr_msgs} outr={outr_msgs} sfx={sound3d}")

    # A non-solid OutR (ACTOR_SOLID clear) at distance 0 must also miss.
    mem.store(outr_list + 4, "I", 1)
    mem.store(outr_actor + 0x50, "3f", 10.0, 40.0, 50.0)
    call(MISSILE_LATE, missile, writable=((missile, 0xAC),))
    verify(missile + 0x50, struct.pack(">3f", 10.0, 40.0, 50.0))
    verify(missile + 0x90, struct.pack(">h", 0))
    if patr_msgs or outr_msgs or sound3d:
        raise ValueError("non-solid OutR list triggered kind 2 collision")

    # A solid OutR at distance 19.5 receives 'prox' with the squared
    # distance. The missile explodes and Patr stays untouched.
    mem.store(outr_list + 4, "I", 2)
    mem.store(patr_actor + 0x50, "3f", 10.0, 50.0, 50.0)
    mem.store(outr_actor + 0x50, "3f", 29.5, 50.0, 50.0)
    call(MISSILE_LATE, missile, writable=((missile, 0xAC),))
    verify(slot_base, bytes(slot_window))
    verify(missile + 0x50, struct.pack(">3f", 10.0, 50.0, 50.0))
    verify(missile + 0x60, struct.pack(">f", -1.0))
    verify(missile + 0x90, struct.pack(">hhI", -1, 2, 0))
    verify(missile + 0xA0, struct.pack(">f", 0.1))
    if patr_msgs or len(outr_msgs) != 1 or len(sound3d) != 1:
        raise ValueError(f"unexpected OutR hit state: patr={patr_msgs} outr={outr_msgs} sfx={sound3d}")
    hit_actor, hit_msg, hit_same, payload = outr_msgs[0]
    if hit_actor != outr_actor or hit_msg != hit_same or payload != (TAG_PROX, 380.25, TAG_MISL, 10.0, 50.0, 50.0):
        raise ValueError(f"unexpected OutR prox payload: {outr_msgs[0]}")
    if sound3d[0] != (0, 4, _f32(1.0), 32000):
        raise ValueError(f"unexpected explosion sound args: {sound3d[0]}")

    # Test the strict limits against the default floor and ceiling.
    mem.store(outr_actor + 0x50, "3f", 1000.0, 1000.0, 50.0)
    for z, want_state, want_sfx in ((20.0, 0, 1), (19.5, -1, 2), (9980.0, 0, 2), (9980.5, -1, 3)):
        mem.store(missile + 0x50, "3f", 10.0, 20.0, z)
        mem.store(missile + 0x70, "7f", 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 100.0)
        mem.store(missile + 0x90, "hhI", 0, 2, outr_actor + 0x20)
        call(MISSILE_LATE, missile, writable=((missile, 0xAC),))
        verify(missile + 0x90, struct.pack(">h", want_state))
        if len(sound3d) != want_sfx:
            raise ValueError(f"clearance z={z} produced {len(sound3d)} sounds, expected {want_sfx}")

    mem.check_guards(verify)
    if executed != KIND2_ROUTINES:
        raise ValueError(f"missed kind 2 routines: {sorted(map(hex, KIND2_ROUTINES - executed))}")
    print("MIPS missile kind 2 passed for D_80114190 target, OutR proximity and terrain clearance")


def exercise(results, sections):
    selected = [r for r in results if r.item.address in ROUTINES]
    if {r.item.address for r in selected if r.passed} != ROUTINES:
        raise ValueError("the projectile example needs all its code")
    code = verified_image(selected, sections)
    vm, call, verify = machine(code, name="projectile")
    events = []

    def store(addr, fmt, *values):
        vm.mem_write(addr - RAM, struct.pack(">" + fmt, *values))

    def expect(addr, fmt, *values):
        verify(addr, struct.pack(">" + fmt, *values))

    def sound_request(cpu, address, size, data):
        events.append(cpu.reg_read(reg.UC_MIPS_REG_A0))
        cpu.reg_write(reg.UC_MIPS_REG_PC, cpu.reg_read(reg.UC_MIPS_REG_RA))

    # Capture the event number without calling the audio driver.
    vm.hook_add(uc.UC_HOOK_CODE, sound_request, begin=0x800072C0, end=0x800072C0)
    store(SHIP + 0xB4, "I", NODE)
    store(SHIP + 0x20, "16f", 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 32, 8, 0, 1)
    store(SHIP + 0x244, "4f", 10, 20, 30, 40)
    call(RESET, SHIP)
    expect(SHIP + 0x244, "4f", 0, 0, 0, 8000)

    # Two short shot rings with disjoint ranges [0,4) and [4,5).
    store(0x80114430, "I", SHOTS)
    # Before the scene supplies the slot ranges, all six groups are empty.
    expect(0x800DE0E0, "18h", *([-1] * 18))
    expect(0x800E2B90, "5i", 0, 0, 0, 0, -2)
    store(0x800DE0E0, "2h", 0, 4)
    store(0x800DE0EC, "2h", 0, 4)
    store(0x800DE0F8, "2h", 4, 5)
    store(0x800D5AB0, "I", NODE)
    store(0x800E2FA0, "h", 1)
    store(NODE + 2, "H", 0x0100)
    store(SHOTS + 5 * 0xB8, "16s", GUARD)
    expect(0x800E3018, "B", 0)
    for pair, height in enumerate((-5.6, 5.6)):
        call(FIRE, SHIP, BLASTER)
        expect(SHIP + 0x228, "f", 0.3)
        expect(0x800E3018, "B", pair + 1)
        expect(0x800DE0E0, "h", (2 * pair + 2) % 4)
        for side in (0, 1):
            shot = SHOTS + (pair * 2 + side) * 0xB8
            point = (20 if side else 44, 18, -height if side else height)
            expect(shot + 0x50, "3f", *point)
            expect(shot + 0x60, "II4f", 0x130040, SHIP, 1, 2, 200, 3000)
            expect(shot + 0x78, "6f", 0, 3000, 0, 0, 200, 0)
            expect(shot + 0x94, "7f", *point, 0, 1, 0, 200)
    store(NODE + 2, "H", 0)
    store(0x800E2FA0, "h", 2)
    call(FIRE, SHIP, BLASTER)
    expect(SHOTS + 4 * 0xB8 + 0x50, "3f", 47, 8, -1)
    expect(0x800DE0E2, "h", 4)
    expect(0x800E3018, "B", 2)
    call(FIRE, SHIP, ROCKET)
    expect(SHIP + 0x22C, "f", 0)
    store(0x800D5AB0, "I", 0)
    call(FIRE, SHIP, BLASTER)
    expect(SHOTS + 0x50, "3f", 48, 18, 5.6)
    expect(SHOTS + 0xB8 + 0x50, "3f", 46, 18, 5.6)
    expect(0x800E3018, "B", 3)
    verify(SHOTS + 5 * 0xB8, GUARD)

    # The first missile slot is occupied. Among the two fighters the
    # farther one is directly ahead and wins the facing comparison.
    store(0x80114140, "i", 2)
    store(0x80114160, "I", MISSILES)
    store(0x80114320, "i", 2)
    store(0x80114340, "I", FIGHTERS)
    store(FIGHTERS + 0x50, "3f", 35, 12, 0)
    store(FIGHTERS + 0x15C + 0x50, "3f", 32, 108, 0)
    store(MISSILES + 2 * 0xAC, "16s", GUARD)
    store(0x800E2FA0, "h", 1)
    store(0x800E2FD4, "h", 4)
    missile = MISSILES + 0xAC
    call(FIRE, SHIP, ROCKET)
    expect(0x800E2FD4, "h", 4)  # both slots occupied
    expect(SHIP + 0x22C, "f", 1)
    for i, (area, speed, expected) in enumerate(((0, 349, 200), (0, 350, 400),
                                                 (NODE, 329, 450), (NODE, 331, 451))):
        store(0x800D5AB0, "I", area)
        store(missile + 0x90, "h", -2)
        store(SHIP + 0x9C, "f", speed)
        call(FIRE, SHIP, ROCKET)
        expect(missile + 0x50, "3f", 32, 8, 0)
        expect(missile + 0x70, "7f", 0, 1, 0, 0, 0, 1, expected)
        expect(missile + 0x90, "hhIff", 0, 0, FIGHTERS + 0x15C + 0x20, 0, 5)
        expect(missile + 0xA4, "II", SHIP, 0)
        expect(0x800E2FD4, "h", 3 - i)
        expect(0x800DFA44, "f", 15 if i == 3 else 0)
        expect(0x800E2FD8, "f", 5)
    store(missile + 0x90, "h", -2)
    store(0x800E2FD4, "h", 1)
    call(FIRE, SHIP, ROCKET)
    expect(missile + 0x90, "h", -2)  # reload delay still active
    expect(0x800E2FD4, "h", 1)
    verify(MISSILES + 2 * 0xAC, GUARD)
    if events != [2, 2, 0x18, 0x16, 16, 16, 16, 16]:
        raise ValueError(f"unexpected firing events {events}")
    print("MIPS projectile example passed for shot rings, missile speed, targeting and reload")
    exercise_kind2(results, sections)
