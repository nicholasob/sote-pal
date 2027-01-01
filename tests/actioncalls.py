"""Exercise motion action updates and relocated action tables in the rebuilt ELF."""
import struct

from linked import guarded_calls
from resources import GUARD, RAM

FIND_CLIP, RESET_CHANNEL, RESET_CLIP = 0x800185CC, 0x80018820, 0x80018834
START_CLIP = 0x80018904
START_ACTION, STEP_ACTION = 0x80018B78, 0x80018CB8
START_INDEX, STEP_INDEX = 0x80018D24, 0x80018E44
RAIL_DATA, TROOP_DATA = 0x800A6B60, 0x800AEFB4
ROUTINES = {
    FIND_CLIP, RESET_CHANNEL, RESET_CLIP, START_CLIP,
    START_ACTION, STEP_ACTION, START_INDEX, STEP_INDEX,
    RAIL_DATA, TROOP_DATA,
}

DT = 0x80190068
RAIL_ACTIONS, RAIL_STATE = 0x800E6860, 0x800E6C2C
TROOP_TABLES = 0x800E7108
TROOP_ROWS = (0x800E6D18, 0x800E6E14, 0x800E6F10, 0x800E700C)
ACTION_SIZE = 0x24

MOTION_PLAY, MOTION_BLEND, MOTION_HELD = 1, 3, 0x80000000
ACTION_AGAIN, ACTION_NEXT = 1, 2

BASE = 0x80200000
MOTION = BASE + 0x100
IDX_STATE = BASE + 0x200
CLIPS = BASE + 0x1000
INFOS = BASE + 0x2000
CHANNELS = BASE + 0x3000
CLIP_IDS = (b"Sstn", b"mosy", b"jmpF", b"diea", b"trSt", b"trTr", b"trSh", b"trDi", b"trOu", b"a2Sh")


def fourcc(tag):
    return int.from_bytes(tag, "big")


def exercise(results, sections):
    tables = ((RAIL_ACTIONS, 27 * ACTION_SIZE), (RAIL_STATE, 12),
              (TROOP_TABLES, 16), (TROOP_ROWS[0], 28 * ACTION_SIZE))
    vm, invoke, verify, executed = guarded_calls(results, sections, ROUTINES, "action", 50000, tables)
    clip_writes = [(addr + 4, 12) for addr in range(CLIPS, CLIPS + len(CLIP_IDS) * 0x20, 0x20)]
    channel_writes = [(CHANNELS + i * 0x60 + off, 4)
                      for i in range(len(CLIP_IDS)) for off in (0x24, 0x4C)]

    def call(pc, *args):
        state = RAIL_STATE if pc in (START_ACTION, STEP_ACTION) else IDX_STATE
        return invoke(pc, *args, writable=((state, 8), (MOTION, 0x1C), *clip_writes, *channel_writes))

    def store(addr, fmt, *values):
        vm.mem_write(addr - RAM, struct.pack(">" + fmt, *values))

    def load(addr, fmt):
        return struct.unpack(">" + fmt, vm.mem_read(addr - RAM, struct.calcsize(">" + fmt)))

    def expect(addr, fmt, *values):
        verify(addr, struct.pack(">" + fmt, *values))

    def expect_ret(got, want, label):
        if got != want:
            raise ValueError(f"action example {label}: got {got}, expected {want}")

    # Verify relocated initializer pointers in rail_player.c and train_trooper.c .data.
    expect(RAIL_STATE, "fII", 0.0, RAIL_ACTIONS, RAIL_ACTIONS)
    expect(TROOP_TABLES, "4I", *TROOP_ROWS)
    rail_table_copy = bytes(vm.mem_read(RAIL_ACTIONS - RAM, 27 * ACTION_SIZE))

    # Build a synthetic clip list with ClipInfo and two Channels per clip (one null node, one non-null).
    clip_addr = {}
    chan_addr = {}
    for i, tag in enumerate(CLIP_IDS):
        c = CLIPS + i * 0x20
        info = INFOS + i * 0x20
        ch0 = CHANNELS + i * 0x60
        ch1 = ch0 + 0x28
        nxt = CLIPS + (i + 1) * 0x20 if i + 1 < len(CLIP_IDS) else 0
        partner = CLIPS if i == 1 else 0  # 'mosy' partners with 'Sstn'
        store(info, "Iifffihh", fourcc(tag), 0, 1.0, 0.0, 60.0, 60, 0, 0)
        store(ch0, "IIII6f", 0, 0, 0x80210000, ch1, 0.0, 0.0, 0.0, 1.0, 2.0, 3.0)
        store(ch1, "IIII6f", 0, 0, 0, 0, 0.0, 0.0, 0.0, 4.0, 5.0, 6.0)
        store(c, "IfffIII", info, 9.0, 1.0, 1.0, ch0, nxt, partner)
        clip_addr[tag] = c
        chan_addr[tag] = (ch0, ch1)

    guards = (
        MOTION - 16, MOTION + 0x1C,
        IDX_STATE - 16, IDX_STATE + 8,
        CLIPS - 16, CLIPS + len(CLIP_IDS) * 0x20,
        CHANNELS - 16, CHANNELS + len(CLIP_IDS) * 0x60,
    )
    for g in guards:
        vm.mem_write(g - RAM, GUARD)

    def check_guards():
        for g in guards:
            verify(g, GUARD)
        verify(RAIL_ACTIONS, rail_table_copy)
        expect(TROOP_TABLES, "4I", *TROOP_ROWS)

    # Start Motion playing 'Sstn' with MOTION_HELD set so func_80018904 must clear MOTION_HELD.
    sstn = clip_addr[b"Sstn"]
    mosy = clip_addr[b"mosy"]
    jmpf = clip_addr[b"jmpF"]
    diea = clip_addr[b"diea"]
    store(MOTION, "IfffIII", MOTION_PLAY | MOTION_HELD, 0.0, 0.0, 0.0, CLIPS, sstn, sstn)

    # --- Pointer-based ActionState (func_80018B78 / func_80018CB8) on D_800E6C2C / D_800E6860 ---
    # Missing action returns 0 and leaves state and motion untouched.
    expect_ret(call(START_ACTION, 99, 0, RAIL_STATE, MOTION), 0, "missing rail action")
    expect(RAIL_STATE, "fII", 0.0, RAIL_ACTIONS, RAIL_ACTIONS)
    expect(MOTION, "I", MOTION_PLAY | MOTION_HELD)

    # Existing action without ACTION_AGAIN|ACTION_NEXT resets state->time only without restarting motion.
    store(RAIL_STATE, "f", 0.25)
    expect_ret(call(START_ACTION, 0, 0, RAIL_STATE, MOTION), 1, "existing rail action")
    expect(RAIL_STATE, "fII", 0.0, RAIL_ACTIONS, RAIL_ACTIONS)
    expect(MOTION, "I", MOTION_PLAY | MOTION_HELD)

    # Start action 1 ('mosy', blend=0.2, rate=20, partner='Sstn' -> carries Sstn.time=9.0, clears HELD).
    expect_ret(call(START_ACTION, 1, 0, RAIL_STATE, MOTION), 1, "start rail action 1")
    expect(RAIL_STATE, "fII", 0.0, RAIL_ACTIONS + 1 * ACTION_SIZE, RAIL_ACTIONS)
    expect(MOTION, "IfffIII", MOTION_BLEND, 0.0, 0.0, 0.2, CLIPS, sstn, mosy)
    expect(mosy + 4, "ff", 9.0, 20.0)
    expect(chan_addr[b"mosy"][0] + 0x24, "f", -1000.0)
    expect(chan_addr[b"mosy"][1] + 0x24, "f", -1000.0)

    # Re-requesting target action 1: ACTION_AGAIN uses START_BLEND (no clip reset); ACTION_NEXT uses START_BLEND_AGAIN (resets).
    store(mosy + 4, "f", 7.5)
    store(chan_addr[b"mosy"][0] + 0x24, "f", 3.0)
    store(RAIL_STATE, "f", 0.125)
    expect_ret(call(START_ACTION, 1, ACTION_AGAIN, RAIL_STATE, MOTION), 1, "rail action 1 AGAIN")
    expect(RAIL_STATE, "f", 0.0)
    expect(mosy + 4, "f", 7.5)
    expect(chan_addr[b"mosy"][0] + 0x24, "f", 3.0)

    expect_ret(call(START_ACTION, 1, ACTION_NEXT, RAIL_STATE, MOTION), 1, "rail action 1 NEXT")
    expect(mosy + 4, "f", 9.0)
    expect(chan_addr[b"mosy"][0] + 0x24, "f", -1000.0)

    # Blend reversal: while blending Sstn -> mosy at t=0.05/0.2, requesting action 0 ('Sstn') swaps and sets time=0.15.
    store(MOTION + 8, "f", 0.05)
    expect_ret(call(START_ACTION, 0, 0, RAIL_STATE, MOTION), 1, "blend reversal to Sstn")
    expect(MOTION, "IfffIII", MOTION_BLEND, 0.0, 0.15, 0.2, CLIPS, mosy, sstn)

    # Priority & minimum time: start action 11 (min=0.01, prio=3), block lower (15, prio=0) and equal (12, prio=3), allow higher (14, prio=4, blend=-1).
    expect_ret(call(START_ACTION, 11, 0, RAIL_STATE, MOTION), 1, "start rail action 11")
    expect(RAIL_STATE, "fI", 0.0, RAIL_ACTIONS + 11 * ACTION_SIZE)
    store(RAIL_STATE, "f", 0.005)
    expect_ret(call(START_ACTION, 15, 0, RAIL_STATE, MOTION), 0, "block lower priority")
    expect_ret(call(START_ACTION, 12, 0, RAIL_STATE, MOTION), 0, "block equal priority")
    expect(RAIL_STATE, "fI", 0.005, RAIL_ACTIONS + 11 * ACTION_SIZE)
    expect_ret(call(START_ACTION, 14, 0, RAIL_STATE, MOTION), 1, "override higher priority with negative blend")
    expect(RAIL_STATE, "fI", 0.0, RAIL_ACTIONS + 14 * ACTION_SIZE)
    expect(MOTION, "I", MOTION_BLEND)  # action 11 already targeted 'jmpF': START_NOW_AGAIN resets clip in place
    expect(MOTION + 0x18, "I", jmpf)
    expect(jmpf + 4, "ff", 30.0, 30.0)

    # Minimum-time equality allows equal priority: action 15 (min=0.4, prio=0) at time == 0.4 allows action 1 (prio=0).
    store(RAIL_STATE + 4, "I", RAIL_ACTIONS + 15 * ACTION_SIZE)
    store(RAIL_STATE, "f", 0.4)
    expect_ret(call(START_ACTION, 1, 0, RAIL_STATE, MOTION), 1, "min-time equality allows replacement")
    expect(RAIL_STATE, "fI", 0.0, RAIL_ACTIONS + 1 * ACTION_SIZE)
    # Starting action 14 ('jmpF', blend=-1) from a different target ('mosy') switches immediately to MOTION_PLAY.
    expect_ret(call(START_ACTION, 14, 0, RAIL_STATE, MOTION), 1, "negative blend from different clip")
    expect(MOTION, "I", MOTION_PLAY)
    expect(MOTION + 0x14, "II", jmpf, jmpf)
    expect(jmpf + 4, "ff", 30.0, 30.0)
    expect_ret(call(START_ACTION, 1, 0, RAIL_STATE, MOTION), 1, "back to rail action 1")

    # Automatic transition threshold (== stays, > transitions) via func_80018CB8 on action 1 (length=0.5, next=0).
    store(RAIL_STATE, "f", 0.25)
    store(DT, "d", 0.25)
    call(STEP_ACTION, RAIL_STATE, MOTION)
    expect(RAIL_STATE, "fI", 0.5, RAIL_ACTIONS + 1 * ACTION_SIZE)  # equality: no transition
    store(DT, "d", 0.0625)
    call(STEP_ACTION, RAIL_STATE, MOTION)
    expect(RAIL_STATE, "fI", 0.0, RAIL_ACTIONS)  # greater: transitions to next=0 ('Sstn')
    expect(MOTION + 0x18, "I", sstn)

    # Negative next (-1) never auto-transitions: action 23 ('diea', length=5.0, next=-1, prio=5).
    expect_ret(call(START_ACTION, 23, 0, RAIL_STATE, MOTION), 1, "start rail action 23")
    store(RAIL_STATE, "f", 5.0)
    store(DT, "d", 1.0)
    call(STEP_ACTION, RAIL_STATE, MOTION)
    expect(RAIL_STATE, "fI", 6.0, RAIL_ACTIONS + 23 * ACTION_SIZE)
    expect(MOTION + 0x18, "I", diea)

    # --- Index-based ActionIndex (func_80018D24 / func_80018E44) on relocated D_800E7108 tables ---
    w0, _, w2, _ = load(TROOP_TABLES, "4I")
    trst = clip_addr[b"trSt"]
    trsh = clip_addr[b"trSh"]
    trou = clip_addr[b"trOu"]
    trdi = clip_addr[b"trDi"]
    a2sh = clip_addr[b"a2Sh"]
    store(MOTION, "IfffIII", MOTION_PLAY, 0.0, 0.0, 0.0, CLIPS, trst, trst)
    store(IDX_STATE, "fi", 0.0, 0)

    # Missing action returns 0 and leaves ActionIndex untouched.
    expect_ret(call(START_INDEX, 99, 0, IDX_STATE, MOTION, w0), 0, "missing troop action")
    expect(IDX_STATE, "fi", 0.0, 0)

    # In w0 (D_800E6D18), id=2 is at index 3 (swapped with id=3 at index 2). Verify index != id.
    expect_ret(call(START_INDEX, 2, 0, IDX_STATE, MOTION, w0), 1, "start troop w0 id=2")
    expect(IDX_STATE, "fi", 0.0, 3)
    expect(MOTION, "IfffIII", MOTION_BLEND, 0.0, 0.0, 0.2, CLIPS, trst, trsh)
    expect(trsh + 4, "ff", 4.0, 12.0)

    # Existing action without ACTION_AGAIN resets time even below minimum (0.2).
    store(IDX_STATE, "f", 0.1)
    expect_ret(call(START_INDEX, 2, 0, IDX_STATE, MOTION, w0), 1, "troop existing without AGAIN")
    expect(IDX_STATE, "fi", 0.0, 3)

    # Unlike func_80018B78, func_80018D24 checks minimum/priority on ACTION_AGAIN without skipping id == old->id.
    store(IDX_STATE, "f", 0.1)
    expect_ret(call(START_INDEX, 2, ACTION_AGAIN, IDX_STATE, MOTION, w0), 0, "troop AGAIN blocked below min")
    expect(IDX_STATE, "fi", 0.1, 3)
    store(IDX_STATE, "f", 0.2)
    expect_ret(call(START_INDEX, 2, ACTION_AGAIN, IDX_STATE, MOTION, w0), 1, "troop AGAIN allowed at min equality")
    expect(IDX_STATE, "fi", 0.0, 3)

    # Automatic transition on index 3 (id=2, length=0.5, next=3 -> index 2): == stays, > transitions to index 2.
    store(IDX_STATE, "f", 0.25)
    store(DT, "d", 0.25)
    call(STEP_INDEX, IDX_STATE, MOTION, w0)
    expect(IDX_STATE, "fi", 0.5, 3)  # equality: stays at index 3
    store(DT, "d", 0.0625)
    call(STEP_INDEX, IDX_STATE, MOTION, w0)
    expect(IDX_STATE, "fi", 0.0, 2)  # greater: transitions to id=3 (index 2, rate=0.5)
    expect(trsh + 8, "f", 0.5)

    # Index 2 (id=3, next=-1) does not auto-transition past length=0.0.
    store(DT, "d", 0.25)
    call(STEP_INDEX, IDX_STATE, MOTION, w0)
    expect(IDX_STATE, "fi", 0.25, 2)

    # Priority override on w0: id=2 (min=0.2, prio=0) blocks id=1 (prio=0) below min, allows id=5 (prio=5) then id=4 (prio=10).
    expect_ret(call(START_INDEX, 2, 0, IDX_STATE, MOTION, w0), 1, "restart w0 id=2")
    store(IDX_STATE, "f", 0.05)
    expect_ret(call(START_INDEX, 1, 0, IDX_STATE, MOTION, w0), 0, "w0 equal priority blocked")
    expect_ret(call(START_INDEX, 5, 0, IDX_STATE, MOTION, w0), 1, "w0 priority 5 overrides")
    expect(IDX_STATE, "fi", 0.0, 5)
    expect(MOTION + 0x18, "I", trou)
    expect_ret(call(START_INDEX, 4, 0, IDX_STATE, MOTION, w0), 1, "w0 priority 10 overrides")
    expect(IDX_STATE, "fi", 0.0, 4)
    expect(MOTION + 0x18, "I", trdi)

    # Second relocated weapon table D_800E7108[2] (w2 = 0x800E6F10): id=2 ('a2Sh', time=20, blend=0.1, rate=15).
    store(MOTION, "IfffIII", MOTION_PLAY, 0.0, 0.0, 0.0, CLIPS, trst, trst)
    store(IDX_STATE, "fi", 0.0, 0)
    expect_ret(call(START_INDEX, 2, 0, IDX_STATE, MOTION, w2), 1, "start troop w2 id=2")
    expect(IDX_STATE, "fi", 0.0, 2)
    expect(MOTION, "IfffIII", MOTION_BLEND, 0.0, 0.0, 0.1, CLIPS, trst, a2sh)
    expect(a2sh + 4, "ff", 20.0, 15.0)

    check_guards()
    if executed != ROUTINES - {RAIL_DATA, TROOP_DATA}:
        raise ValueError(f"unexpected action coverage {sorted(executed)}")
    print("MIPS action example passed for state/index updates, thresholds, priority, flags and relocated tables")
