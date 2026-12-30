"""Verify all eight live control layouts (0x800E7C88..0x800E7F88) via compiled flight control."""
import struct

from linked import CallBuffers, guarded_calls
from resources import GUARD, RAM

CONSUMER = 0x8009AE38           # func_8009AE38 in src/ship_system.c
DATA_CARRIER = 0x80021420       # verifies the link to the control layout table
CODE_ROUTINES = {
    CONSUMER,
    0x8000EA00, 0x8000EA60, 0x8000EC58, 0x8000F0A4, 0x8000F8D4,
    0x800105F8, 0x800108D8, 0x80010AF8, 0x80010B54,
    0x800BE510, 0x800C00A0, 0x800C0210,
}
ROUTINES = CODE_ROUTINES | {DATA_CARRIER}

TABLE = 0x800E7C88
LAYOUT_STRIDE = 0x60
LAYOUT_COUNT = 8
TABLE_SIZE = LAYOUT_STRIDE * LAYOUT_COUNT
GUARD_SPAN = 8

LAYOUT_INDEX = 0x800D5B48       # D_800D5B48 (short)
ALT_MODE = 0x800DE2E0           # D_800DE2E0 (int, 0 = normal flight controls)
SPEED_FLAG = 0x800D5AB0         # D_800D5AB0 (int, 0 = 1.0x speed scale)
INPUT = 0x80114668              # D_80114668[0] (InputState)
RATES = 0x8018FF88              # D_8018FF88 roll, D_8018FF8C pitch, D_8018FF90 yaw
DT = 0x80190068                 # D_80190068 frame delta time (float)
FIGHTER_SIZE = 0x254
POSE_ANGLES = 0x14
MATRIX_OFFSET = 0x20
STATE_OFFSET = 0x230

# Hardware bit positions matching InputState.mask (src/input.h).
C_LEFT = 1 << 1
C_UP = 1 << 3
R_BTN = 1 << 4
D_RIGHT = 1 << 8
D_LEFT = 1 << 9
D_DOWN = 1 << 10
D_UP = 1 << 11
Z_BTN = 1 << 13
A_BTN = 1 << 15

# Independent behavioral contract per layout (0..7), derived from flight inputs:
# (inverted_pitch, bank_mode, dpad_flight, pure_roll_buttons, bank_button)
BEHAVIOR = (
    (False, False, False, (A_BTN, C_LEFT), 0),          # Layout 0: Pair 1 standard
    (True,  False, False, (A_BTN, C_LEFT), 0),          # Layout 1: Pair 1 inverted pitch
    (False, False, True,  (Z_BTN,),        0),          # Layout 2: Pair 2 D-pad flight
    (True,  False, True,  (Z_BTN,),        0),          # Layout 3: Pair 2 D-pad flight inverted
    (False, False, False, (Z_BTN,),        0),          # Layout 4: Pair 3 Z-roll standard
    (False, True,  False, (Z_BTN,),        C_UP),       # Layout 5: Pair 3 manual bank (C_UP)
    (False, False, False, (Z_BTN, R_BTN),  0),          # Layout 6: Pair 4 Z/R-roll standard
    (True,  False, False, (Z_BTN, R_BTN),  0),          # Layout 7: Pair 4 Z/R-roll inverted
)
ROLL_PROBES = (A_BTN, C_LEFT, Z_BTN, R_BTN)
IDENTITY = (
    1.0, 0.0, 0.0, 0.0,
    0.0, 1.0, 0.0, 0.0,
    0.0, 0.0, 1.0, 0.0,
    0.0, 0.0, 0.0, 1.0,
)


def _close(actual, expected, tol=1e-3, label=""):
    if abs(actual - expected) > tol:
        raise ValueError(f"control layouts {label}: got {actual:.6f}, expected {expected:.6f}")


def exercise(results, sections):
    vm, call, verify, visited = guarded_calls(
        results, sections, ROUTINES, "control layouts", 200000,
        [(TABLE, TABLE_SIZE)],
    )
    mem = CallBuffers(vm)
    ship = mem.alloc(FIGHTER_SIZE)
    writable = [(ship, FIGHTER_SIZE), (RATES, 12)]

    # Guard the 8-byte margins immediately before and after D_800E7C88[8].
    margin = GUARD[:GUARD_SPAN]
    vm.mem_write(TABLE - GUARD_SPAN - RAM, margin)
    vm.mem_write(TABLE + TABLE_SIZE - RAM, margin)

    mem.store(ALT_MODE, "i", 0)
    mem.store(SPEED_FLAG, "i", 0)
    mem.store(DT, "d", 0.05)

    def reset_ship():
        vm.mem_write(ship - RAM, bytes(FIGHTER_SIZE))
        mem.store(ship + MATRIX_OFFSET, "16f", *IDENTITY)
        mem.store(ship + STATE_OFFSET, "i", 0)

    def step(layout, stick_x=0, stick_y=0, mask=0, *, keep_ship=False):
        if not keep_ship:
            reset_ship()
        mem.store(LAYOUT_INDEX, "h", layout)
        mem.store(RATES, "3f", 0.0, 0.0, 0.0)
        buttons = bytes((mask >> bit) & 1 for bit in range(16))
        vm.mem_write(INPUT - RAM, struct.pack(">hh", stick_x, stick_y) + buttons + struct.pack(">I", mask))
        call(CONSUMER, ship, writable=writable)
        roll, pitch, yaw = mem.load(RATES, "3f")
        angles = mem.load(ship + POSE_ANGLES, "3f")
        return roll, pitch, yaw, angles

    # First-principles single-step filtered outputs from func_8009AE38 starting at zero rates:
    # turn = (80 / 100) * 1.2 = 0.96 -> coupled (-15.36 yaw, +15.36 roll, +1.536 pitch),
    # pure roll (0 yaw, +23.04 roll, 0 pitch), stickY=+80 -> +/-19.2 pitch,
    # D-pad turn=+/-1.0 -> (+/-16.0 yaw, +/-16.0 roll, +1.6 pitch), D-pad pitch -> +/-20.0.
    stick_turn = (80.0 / 100.0) * 1.2
    coupled_yaw = -stick_turn * 80.0 / 5.0
    coupled_roll = stick_turn * 80.0 / 5.0
    coupled_pitch = stick_turn * 80.0 * 0.1 / 5.0
    pure_roll = stick_turn * 120.0 / 5.0
    stick_pitch = (80.0 / 100.0) * 1.2 * 100.0 / 5.0
    dpad_yaw = 80.0 / 5.0
    dpad_roll = 80.0 / 5.0
    dpad_pitch_lift = 80.0 * 0.1 / 5.0
    dpad_pitch = 100.0 / 5.0

    signatures = []
    for layout, (inverted, bank_mode, dpad, roll_buttons, bank_btn) in enumerate(BEHAVIOR):
        # 1. Vertical stick Y = +80 tests reversed (and bankMode gating pitch inversion on layout 5).
        r, p, y, ang = step(layout, stick_y=80)
        want_pitch = stick_pitch if inverted else -stick_pitch
        _close(r, 0.0, label=f"L{layout} stickY roll")
        _close(y, 0.0, label=f"L{layout} stickY yaw")
        _close(p, want_pitch, label=f"L{layout} stickY pitch")
        if (ang[1] > 0.0) != inverted:
            raise ValueError(f"control layouts L{layout} pose pitch sign mismatch: {ang[1]}")

        # 2. Horizontal stick X = +80 (no buttons) separates manual bankMode (layout 5) from coupled layouts.
        r_x, p_x, y_x, _ = step(layout, stick_x=80)
        _close(y_x, coupled_yaw, label=f"L{layout} stickX yaw")
        _close(r_x, 0.0 if bank_mode else coupled_roll, label=f"L{layout} stickX roll")
        _close(p_x, 0.0 if bank_mode else coupled_pitch, label=f"L{layout} stickX pitch")

        # 3. Horizontal stick X = +80 with C_UP re-couples banking when bankMode is enabled (layout 5).
        r_b, p_b, y_b, _ = step(layout, stick_x=80, mask=C_UP)
        _close(y_b, coupled_yaw, label=f"L{layout} stickX+C_UP yaw")
        _close(r_b, coupled_roll, label=f"L{layout} stickX+C_UP roll")
        _close(p_b, coupled_pitch, label=f"L{layout} stickX+C_UP pitch")
        if bank_btn:
            # Verify another unrelated button (L) does not engage banking in bankMode.
            r_nb, p_nb, y_nb, _ = step(layout, stick_x=80, mask=1 << 5)
            _close(y_nb, coupled_yaw, label=f"L{layout} stickX+L yaw")
            _close(r_nb, 0.0, label=f"L{layout} stickX+L roll")
            _close(p_nb, 0.0, label=f"L{layout} stickX+L pitch")

        # 4. Pure roll sweep across A, C_LEFT, Z, R identifies all four layout pairs.
        roll_hits = []
        for btn in ROLL_PROBES:
            rb, pb, yb, _ = step(layout, stick_x=80, mask=btn)
            is_roll = btn in roll_buttons
            roll_hits.append(abs(yb) < 1e-3 and rb > coupled_roll)
            if is_roll:
                _close(yb, 0.0, label=f"L{layout} roll btn={btn:#x} yaw")
                _close(pb, 0.0, label=f"L{layout} roll btn={btn:#x} pitch")
                _close(rb, pure_roll, label=f"L{layout} roll btn={btn:#x} roll")
            else:
                _close(yb, coupled_yaw, label=f"L{layout} non-roll btn={btn:#x} yaw")
                _close(rb, 0.0 if bank_mode else coupled_roll, label=f"L{layout} non-roll btn={btn:#x} roll")
                _close(pb, 0.0 if bank_mode else coupled_pitch, label=f"L{layout} non-roll btn={btn:#x} pitch")

        # 5. D-pad directions with centered stick distinguish pair 2 (layouts 2 & 3) and test all four directions.
        rl, pl, yl, _ = step(layout, mask=D_LEFT)
        rr, pr, yr, _ = step(layout, mask=D_RIGHT)
        ru, pu, yu, _ = step(layout, mask=D_UP)
        rd, pd, yd, _ = step(layout, mask=D_DOWN)
        if dpad:
            _close(yl, dpad_yaw, label=f"L{layout} D_LEFT yaw")
            _close(rl, -dpad_roll, label=f"L{layout} D_LEFT roll")
            _close(pl, dpad_pitch_lift, label=f"L{layout} D_LEFT pitch")
            _close(yr, -dpad_yaw, label=f"L{layout} D_RIGHT yaw")
            _close(rr, dpad_roll, label=f"L{layout} D_RIGHT roll")
            _close(pr, dpad_pitch_lift, label=f"L{layout} D_RIGHT pitch")
            _close(pu, dpad_pitch if inverted else -dpad_pitch, label=f"L{layout} D_UP pitch")
            _close(pd, -dpad_pitch if inverted else dpad_pitch, label=f"L{layout} D_DOWN pitch")
        else:
            for tag, vals in (("D_LEFT", (rl, pl, yl)), ("D_RIGHT", (rr, pr, yr)),
                              ("D_UP", (ru, pu, yu)), ("D_DOWN", (rd, pd, yd))):
                for v in vals:
                    _close(v, 0.0, label=f"L{layout} {tag} inactive")

        # 6. Roll damping check: seed a real rolled attitude, then test centered-stick damping.
        _, _, _, rolled = step(layout, stick_x=80, mask=roll_buttons[0])
        seed_roll = abs(rolled[2])
        if seed_roll < 0.5:
            raise ValueError(f"control layouts L{layout} failed to seed roll angle: {rolled[2]}")
        _, _, _, idle_ang = step(layout, keep_ship=True)
        want_idle_damp = not bank_mode
        _close(abs(idle_ang[2]), seed_roll * (0.9 if want_idle_damp else 1.0),
               tol=1e-2, label=f"L{layout} idle dampRoll")

        _, _, _, rolled2 = step(layout, stick_x=80, mask=roll_buttons[0])
        seed_roll2 = abs(rolled2[2])
        held_mask = bank_btn if bank_mode else roll_buttons[0]
        _, _, _, held_ang = step(layout, mask=held_mask, keep_ship=True)
        want_held_damp = bank_mode
        _close(abs(held_ang[2]), seed_roll2 * (0.9 if want_held_damp else 1.0),
               tol=1e-2, label=f"L{layout} held dampRoll")

        signatures.append((
            p > 0.0,
            abs(r_x) > 1e-3,
            abs(r_b) > 1e-3,
            tuple(roll_hits),
            abs(yl) > 1e-3,
            abs(pu) > 1e-3,
            abs(idle_ang[2]) < seed_roll * 0.95,
        ))

    if len(set(signatures)) != LAYOUT_COUNT:
        raise ValueError(f"control layouts collapsed distinct behaviors: {len(set(signatures))}/{LAYOUT_COUNT}")
    if visited != CODE_ROUTINES:
        raise ValueError(f"control layouts visited {sorted(map(hex, visited))} != {sorted(map(hex, CODE_ROUTINES))}")
    verify(TABLE - GUARD_SPAN, margin)
    verify(TABLE + TABLE_SIZE, margin)
    mem.check_guards(verify)
    print(f"MIPS flight control passed for all {LAYOUT_COUNT} layouts using {CONSUMER:08X}")
