"""Exercise voice allocation, updates and recycling without submitting any samples."""
import struct

import unicorn as uc
from unicorn import mips_const as reg

from linked import CallBuffers, guarded_calls

HEAP_ALLOC = 0x800BE820
LINK_UNLINK = 0x800BE880
LINK_INSERT = 0x800BE8B0
AL_INIT = 0x800BE90C
HEAP_INIT = 0x800BE970

TIME_TO_SAMPLES = 0x800BEC58
FREE_PVOICE = 0x800BECB0
RECLAIM_PVOICES = 0x800BECE8
FREE_PARAM = 0x800BED48
ALLOC_PARAM = 0x800BED60
SYN_NEW = 0x800BF020

SAVE_NEW = 0x800C55D0
MAIN_NEW = 0x800C5614
AUX_NEW = 0x800C5668
RESAMP_NEW = 0x800C56BC
LOAD_NEW = 0x800C5744
ENV_NEW = 0x800C57EC
FILTER_NEW = 0x800CCEA0

MAIN_PARAM = 0x800C5DF0
LOAD_PARAM = 0x800C5F40
RESAMP_PARAM = 0x800C6A90
ENV_PARAM = 0x800C6EA4
AUX_PARAM = 0x800C79F0
SAVE_PARAM = 0x800C7B00

ALLOC_PVOICE = 0x800C7F50
ALLOC_VOICE = 0x800C8038
START_VOICE = 0x800C8180
SET_PAN = 0x800C8210
SET_VOL = 0x800C82A0
SET_PITCH = 0x800C8340
SET_FXMIX = 0x800C83D0
STOP_VOICE = 0x800C8470
FREE_VOICE = 0x800C84F0

DMA_NEW, DMA_PROC, DMA_STATE = 0x800064E0, 0x80006364, 0x800F0138
ROUTINES = {
    DMA_NEW, HEAP_ALLOC, LINK_UNLINK, LINK_INSERT, AL_INIT, HEAP_INIT,
    TIME_TO_SAMPLES, FREE_PVOICE, RECLAIM_PVOICES, FREE_PARAM, ALLOC_PARAM, SYN_NEW,
    SAVE_NEW, MAIN_NEW, AUX_NEW, RESAMP_NEW, LOAD_NEW, ENV_NEW, FILTER_NEW,
    MAIN_PARAM, LOAD_PARAM, RESAMP_PARAM, ENV_PARAM, AUX_PARAM, SAVE_PARAM,
    ALLOC_PVOICE, ALLOC_VOICE, START_VOICE, SET_PAN, SET_VOL, SET_PITCH,
    SET_FXMIX, STOP_VOICE, FREE_VOICE,
}

AL_GLOBALS_PTR = 0x800E90D0
SYNTH_WAVE_0 = 0x802D0100
SYNTH_WAVE_3 = 0x802D0300

U32 = 0xFFFFFFFF

# Filter parameter types from src/audio/audio.h.
TYPE_FREE_VOICE = 0
TYPE_SET_PITCH = 7
TYPE_SET_VOLUME = 11
TYPE_SET_PAN = 12
TYPE_START_VOICE = 14
TYPE_STOP_VOICE = 15
TYPE_SET_FXAMT = 16


def _f32_bits(value):
    return struct.unpack(">I", struct.pack(">f", value))[0]


def exercise(results, sections):
    vm, invoke, verify, executed = guarded_calls(
        results, sections, ROUTINES, "voice graph", 200000,
        [(AL_GLOBALS_PTR, 4), (0x800EEDF0, 16)], wide=True)
    dma_calls = []

    def observe(cpu, pc, size, data):
        if pc & U32 == DMA_NEW:
            dma_calls.append(cpu.reg_read(reg.UC_MIPS_REG_A0) & U32)

    vm.hook_add(uc.UC_HOOK_BLOCK, observe)
    buf = CallBuffers(vm, start=0x80201000)
    verify(AL_GLOBALS_PTR, bytes(4))

    # Synthetic live buffers with guard bands around every object.
    arena_raw = buf.alloc(0x1000, 0)
    heap = buf.alloc(0x10, 0xCC)
    globals_buf = buf.alloc(0x4C, 0xCC)
    globals_dup = buf.alloc(0x4C, 0xEE)
    config = buf.alloc(0x24, 0)
    voices = [buf.alloc(0x1C, 0xDD) for _ in range(4)]
    unbound = buf.alloc(0x1C, 0)
    vcfg = buf.alloc(0x08, 0)

    def walk_dlist(head_addr, max_nodes=8):
        """Walk a Link doubly linked list and check forward/back pointer integrity."""
        nodes = []
        prev_addr = head_addr
        cur, head_prev = buf.load(head_addr, "2I")
        if head_prev != 0:
            raise ValueError(f"list head {head_addr:08X} has nonzero prev {head_prev:08X}")
        while cur:
            if len(nodes) >= max_nodes or cur in nodes:
                raise ValueError(f"corrupt/cyclic doubly linked list at {head_addr:08X}")
            nxt, prv = buf.load(cur, "2I")
            if prv != prev_addr:
                raise ValueError(f"broken prev link at {cur:08X}: got {prv:08X}, want {prev_addr:08X}")
            nodes.append(cur)
            prev_addr = cur
            cur = nxt
        return nodes

    def walk_slist(first_addr, max_nodes=16):
        """Walk a singly linked ALParam list (paramList or envmixer.ctrlList)."""
        nodes = []
        cur = first_addr
        while cur:
            if len(nodes) >= max_nodes or cur in nodes:
                raise ValueError(f"corrupt/cyclic ALParam list at {first_addr:08X}")
            nxt, = buf.load(cur, "I")
            nodes.append(cur)
            cur = nxt
        return nodes

    def read_param(addr):
        return buf.load(addr, "Ii2h3Ii")

    # 1. Initialize heap (unaligned +3 exercises 16-byte alignment) and ALGlobals via alInit -> alSynNew.
    invoke(HEAP_INIT, heap, arena_raw + 3, 0xF00, writable=((heap, 0x10),))
    aligned_base = (arena_raw + 3 + 15) & ~15
    verify(heap, struct.pack(">4I", aligned_base, aligned_base, 0xF00, 0))

    max_pvoices, max_updates, out_rate = 3, 8, 22050
    buf.store(config, "7IB3xI", 4, max_pvoices, max_updates, 1, DMA_NEW, heap, out_rate, 0, 0)
    invoke(AL_INIT, globals_buf, config,
           writable=((AL_GLOBALS_PTR, 4), (globals_buf, 0x4C), (heap, 0x10), (aligned_base, 0xF00)))
    verify(AL_GLOBALS_PTR, struct.pack(">I", globals_buf))
    # Idempotence: second alInit while D_800E90D0 != 0 does nothing.
    invoke(AL_INIT, globals_dup, config, writable=())
    verify(AL_GLOBALS_PTR, struct.pack(">I", globals_buf))
    verify(globals_dup, b"\xEE" * 0x4C)

    # Verify compiled ALSynth graph, heap bounds, bus links, PVoice pool and ALParam pool.
    (head, free_next, free_prev, alloc_next, alloc_prev, lame_next, lame_prev,
     param_s, cur_s, dma_fn, hp_ptr, param_head, main_bus, aux_bus, out_filter,
     num_pv, max_aux, rate, max_out) = buf.load(globals_buf, "19I")
    if ((head, alloc_next, alloc_prev, lame_next, lame_prev, param_s, cur_s, dma_fn, hp_ptr,
         num_pv, max_aux, rate, max_out)
            != (0, 0, 0, 0, 0, 0, 0, DMA_NEW, heap, max_pvoices, 1, out_rate, 160)):
        raise ValueError("unexpected ALSynth initial fields")

    heap_base, heap_cur, heap_len, heap_cnt = buf.load(heap, "4I")
    if heap_base != aligned_base or heap_cnt != 0 or not (heap_base < heap_cur <= heap_base + heap_len):
        raise ValueError(f"bad ALHeap bounds {(hex(heap_base), hex(heap_cur), heap_len)}")
    verify(heap_cur, bytes(heap_base + heap_len - heap_cur))

    # Save -> MainBus -> AuxBus (fxType=0) -> PVoice[0..2].envmixer -> resampler -> decoder.
    verify(out_filter, struct.pack(">3I2h3I", main_bus, 0x800C7B34, SAVE_PARAM, 0, 0, 3, 0, 1))
    m_sources, = buf.load(main_bus + 0x1C, "I")
    verify(main_bus, struct.pack(">3I2h4I", 0, 0x800C5E20, MAIN_PARAM, 0, 0, 7, 1, max_pvoices, m_sources))
    verify(m_sources, struct.pack(">3I", aux_bus, 0, 0))
    a_sources, = buf.load(aux_bus + 0x1C, "I")
    verify(aux_bus, struct.pack(">3I2h4I", 0, 0x800C7A20, AUX_PARAM, 0, 0, 6, max_pvoices, max_pvoices, a_sources))
    aux_srcs = buf.load(a_sources, "3I")

    free_pvs = walk_dlist(globals_buf + 4)
    if len(free_pvs) != max_pvoices or walk_dlist(globals_buf + 12) or walk_dlist(globals_buf + 20):
        raise ValueError("bad initial PVoice lists")
    pv_base = free_pvs[-1]
    pvs = [pv_base + i * 0xDC for i in range(max_pvoices)]
    if free_pvs != pvs[::-1] or len(dma_calls) != max_pvoices:
        raise ValueError("unexpected PVoice free-list order or DMA init count")
    for i, pv in enumerate(pvs):
        dec, res, env = pv + 0x10, pv + 0x58, pv + 0x8C
        if aux_srcs[i] != env or dma_calls[i] != dec + 0x34:
            raise ValueError(f"PVoice[{i}] graph wiring mismatch")
        verify(pv + 0x08, struct.pack(">2I", 0, env))
        verify(pv + 0xD8, bytes(4))
        verify(dec, struct.pack(">3I2hI", 0, 0x800C65EC, LOAD_PARAM, 0, 0, 0))
        verify(dec + 0x30, struct.pack(">2I", DMA_PROC, DMA_STATE))
        verify(res, struct.pack(">3I2hI", dec, 0x800C6B7C, RESAMP_PARAM, 0, 0, 1))
        verify(env, struct.pack(">3I2hI", res, 0x800C749C, ENV_PARAM, 0, 0, 4))
        verify(env + 0x3C, bytes(8))  # ctrlList=0, ctrlTail=0

    all_params = walk_slist(param_head)
    if len(all_params) != max_updates or any(not (heap_base <= p and p + 0x1C <= heap_cur) for p in all_params):
        raise ValueError("bad initial ALParam pool")
    param_set = set(all_params)

    # 2. Allocate voice 0, start via func_800C8180, schedule non-start updates (volume/pan/pitch/fx/stop).
    writable_graph = ((globals_buf, 0x4C), (heap_base, heap_cur - heap_base), *((v, 0x1C) for v in voices))
    buf.store(globals_buf + 0x1C, "I", 160)  # paramSamples = 160
    buf.store(vcfg, "2hB3x", 5, 0, 1)        # priority=5, fxBus=0, unityPitch=1
    if invoke(ALLOC_VOICE, globals_buf, voices[0], vcfg, writable=writable_graph) != 1:
        raise ValueError("failed to allocate voice 0")
    pv0 = pvs[2]  # head of pFreeList
    verify(voices[0] + 0x08, struct.pack(">3I4h", pv0, 0, 0xDDDDDDDD, 0, 5, 0, 1))
    verify(pv0 + 0x08, struct.pack(">2I", voices[0], pv0 + 0x8C))
    verify(pv0 + 0xD8, bytes(4))
    if walk_dlist(globals_buf + 4) != [pvs[1], pvs[0]] or walk_dlist(globals_buf + 12) != [pv0]:
        raise ValueError("wrong pFreeList/pAllocList after voice 0 alloc")

    invoke(START_VOICE, globals_buf, voices[0], SYNTH_WAVE_0, writable=writable_graph)
    env0 = pv0 + 0x8C
    c_head, c_tail = buf.load(env0 + 0x3C, "2I")
    if c_head != c_tail or c_head != all_params[0]:
        raise ValueError("func_800C8180 did not link first param onto pv0.envmixer")
    if read_param(c_head) != (0, 160, TYPE_START_VOICE, 1, SYNTH_WAVE_0, 0, 0, 0):
        raise ValueError(f"bad START_VOICE param: {read_param(c_head)}")
    for other in (pvs[0], pvs[1]):
        verify(other + 0x8C + 0x3C, bytes(8))  # untouched filters

    # Non-start updates at paramSamples = 320.
    # t = 50775 us at 22050 Hz -> 1119.58875 + 0.5 = 1120.08875 -> & ~15 = 1120 (0x460).
    # Under broken FR=1 (dropped mtc1 $at,$f7), +0.0 gives 1119 & ~15 = 1104 (0x450)!
    buf.store(globals_buf + 0x1C, "I", 320)
    invoke(SET_VOL, globals_buf, voices[0], 0x4321, 50775, writable=writable_graph)
    invoke(SET_PAN, globals_buf, voices[0], 96, writable=writable_graph)
    pitch_bits = _f32_bits(1.25)
    invoke(SET_PITCH, globals_buf, voices[0], pitch_bits, writable=writable_graph)
    invoke(SET_FXMIX, globals_buf, voices[0], 42, writable=writable_graph)
    invoke(STOP_VOICE, globals_buf, voices[0], writable=writable_graph)

    c_head, c_tail = buf.load(env0 + 0x3C, "2I")
    queued = walk_slist(c_head)
    if queued != all_params[:6] or c_tail != all_params[5]:
        raise ValueError("unexpected envmixer.ctrlList/ctrlTail order after 6 updates")
    want_rows = (
        (all_params[1], 160, TYPE_START_VOICE, 1, SYNTH_WAVE_0, 0),
        (all_params[2], 320, TYPE_SET_VOLUME, 0, 0x4321, 1120),
        (all_params[3], 320, TYPE_SET_PAN, 0, 96, 0),
        (all_params[4], 320, TYPE_SET_PITCH, 0, pitch_bits, 0),
        (all_params[5], 320, TYPE_SET_FXAMT, 0, 42, 0),
        (0, 320, TYPE_STOP_VOICE, 0, 0, 0),
    )
    for addr, want in zip(queued, want_rows):
        got = read_param(addr)[:6]
        if got != want:
            raise ValueError(f"param mismatch at {addr:08X}: got {got}, want {want}")

    # 3. Exhaust remaining 2 ALParams, verify graceful no-ops when paramList == 0, then return all 8.
    invoke(SET_PAN, globals_buf, voices[0], 10, writable=writable_graph)
    invoke(SET_PAN, globals_buf, voices[0], 20, writable=writable_graph)
    verify(globals_buf + 0x2C, bytes(4))  # paramList == 0
    snap_ctrl = buf.load(env0 + 0x3C, "2I")
    for fn, extra in ((START_VOICE, (SYNTH_WAVE_3,)), (SET_VOL, (100, 1000)),
                      (SET_PAN, (64,)), (SET_PITCH, (pitch_bits,)), (SET_FXMIX, (12,)), (STOP_VOICE, ())):
        invoke(fn, globals_buf, voices[0], *extra, writable=())
    if buf.load(env0 + 0x3C, "2I") != snap_ctrl:
        raise ValueError("param exhaustion modified envmixer ctrlList")
    # Unbound voice (pvoice == 0) is also a clean no-op.
    invoke(START_VOICE, globals_buf, unbound, SYNTH_WAVE_0, writable=())
    invoke(SET_VOL, globals_buf, unbound, 100, 1000, writable=())
    invoke(FREE_VOICE, globals_buf, unbound, writable=())

    # Detach consumed updates and recycle all 8 via compiled func_800BED48.
    buf.store(env0 + 0x3C, "2I", 0, 0)
    for p in all_params:
        invoke(FREE_PARAM, p, writable=writable_graph)
    reclaimed_params = walk_slist(buf.load(globals_buf + 0x2C, "I")[0])
    if set(reclaimed_params) != param_set or len(reclaimed_params) != max_updates:
        raise ValueError("ALParam pool not fully restored by func_800BED48")

    # 4. Immediate free (offset == 0 -> pLameList), pLameList reuse priority, and pLameList -> pFreeList reclaim.
    invoke(FREE_VOICE, globals_buf, voices[0], writable=writable_graph)
    verify(voices[0] + 0x08, bytes(4))
    if (walk_dlist(globals_buf + 12) != [] or walk_dlist(globals_buf + 20) != [pv0]
            or walk_dlist(globals_buf + 4) != [pvs[1], pvs[0]]):
        raise ValueError("immediate free did not move pv0 from pAllocList to pLameList")

    buf.store(vcfg, "2hB3x", 4, 0, 0)
    if invoke(ALLOC_VOICE, globals_buf, voices[1], vcfg, writable=writable_graph) != 1:
        raise ValueError("failed to allocate voice 1 from pLameList")
    if buf.load(voices[1] + 0x08, "I")[0] != pv0 or walk_dlist(globals_buf + 20) != []:
        raise ValueError("func_800C7F50 did not reuse pLameList before pFreeList")

    invoke(FREE_VOICE, globals_buf, voices[1], writable=writable_graph)
    if walk_dlist(globals_buf + 20) != [pv0]:
        raise ValueError("voice 1 free did not return pv0 to pLameList")
    invoke(RECLAIM_PVOICES, globals_buf, writable=writable_graph)
    if (walk_dlist(globals_buf + 20) != [] or walk_dlist(globals_buf + 12) != []
            or walk_dlist(globals_buf + 4) != [pv0, pvs[1], pvs[0]]):
        raise ValueError("func_800BECE8 did not sweep pLameList back to pFreeList")

    # 5. Exhaust all 3 PVoices, reject lower priority, steal lowest-priority voice (offset=512),
    #    block double-stealing (offset != 0), schedule stolen START_VOICE, and deferred FREE_VOICE.
    for v_idx, prio in ((0, 10), (1, 3), (2, 7)):
        buf.store(vcfg, "2hB3x", prio, 0, 0)
        if invoke(ALLOC_VOICE, globals_buf, voices[v_idx], vcfg, writable=writable_graph) != 1:
            raise ValueError(f"failed to allocate pool voice {v_idx}")
    if walk_dlist(globals_buf + 4) != [] or len(walk_dlist(globals_buf + 12)) != 3:
        raise ValueError("expected all 3 PVoices allocated")
    pv_v1 = buf.load(voices[1] + 0x08, "I")[0]

    # Priority 2 < min active priority 3 -> allocation must fail cleanly.
    buf.store(vcfg, "2hB3x", 2, 0, 0)
    if invoke(ALLOC_VOICE, globals_buf, voices[3], vcfg, writable=writable_graph) != 0:
        raise ValueError("low-priority voice unexpectedly stole higher-priority voice")
    verify(voices[3] + 0x08, bytes(4))

    # Priority 5 steals voice 1 (priority 3), sets offset=512, schedules SET_VOLUME(0,448) + STOP_VOICE.
    buf.store(globals_buf + 0x1C, "I", 480)
    buf.store(vcfg, "2hB3x", 5, 0, 1)
    if invoke(ALLOC_VOICE, globals_buf, voices[3], vcfg, writable=writable_graph) != 1:
        raise ValueError("priority-5 voice failed to steal priority-3 voice 1")
    verify(voices[1] + 0x08, bytes(4))
    verify(voices[3] + 0x08, struct.pack(">I", pv_v1))
    verify(pv_v1 + 0x08, struct.pack(">I", voices[3]))
    verify(pv_v1 + 0xD8, struct.pack(">I", 512))
    env_stolen = pv_v1 + 0x8C
    s_head, s_tail = buf.load(env_stolen + 0x3C, "2I")
    steal_nodes = walk_slist(s_head)
    if len(steal_nodes) != 2 or s_tail != steal_nodes[-1]:
        raise ValueError("voice steal did not enqueue SET_VOLUME + STOP_VOICE")
    if read_param(steal_nodes[0])[1:6] != (480, TYPE_SET_VOLUME, 0, 0, 448):
        raise ValueError(f"bad steal fade param: {read_param(steal_nodes[0])}")
    if read_param(steal_nodes[1])[1:3] != (992, TYPE_STOP_VOICE):
        raise ValueError(f"bad steal stop param: {read_param(steal_nodes[1])}")

    # Double-steal guard: priority 6 > v3's 5, but pv_v1.offset==512 blocks stealing it (and v2=7, v0=10).
    buf.store(vcfg, "2hB3x", 6, 0, 0)
    if invoke(ALLOC_VOICE, globals_buf, voices[1], vcfg, writable=writable_graph) != 0:
        raise ValueError("voice with nonzero offset was double-stolen")

    # START_VOICE on stolen voice uses delta = paramSamples + 512 = 992.
    invoke(START_VOICE, globals_buf, voices[3], SYNTH_WAVE_3, writable=writable_graph)
    s_head, s_tail = buf.load(env_stolen + 0x3C, "2I")
    steal_nodes = walk_slist(s_head)
    if len(steal_nodes) != 3 or s_tail != steal_nodes[-1]:
        raise ValueError("stolen START_VOICE did not append cleanly")
    if read_param(steal_nodes[2])[:5] != (0, 992, TYPE_START_VOICE, 1, SYNTH_WAVE_3):
        raise ValueError(f"bad stolen START_VOICE param: {read_param(steal_nodes[2])}")

    # Deferred FREE_VOICE with exhausted params returns without clearing voice->pvoice.
    saved_param_head = buf.load(globals_buf + 0x2C, "I")[0]
    buf.store(globals_buf + 0x2C, "I", 0)
    invoke(FREE_VOICE, globals_buf, voices[3], writable=())
    verify(voices[3] + 0x08, struct.pack(">I", pv_v1))
    buf.store(globals_buf + 0x2C, "I", saved_param_head)

    # Deferred FREE_VOICE with available param schedules AL_FILTER_FREE_VOICE (0) at delta=992.
    invoke(FREE_VOICE, globals_buf, voices[3], writable=writable_graph)
    verify(voices[3] + 0x08, bytes(4))
    if pv_v1 not in walk_dlist(globals_buf + 12) or walk_dlist(globals_buf + 20) != []:
        raise ValueError("deferred free unexpectedly moved pv_v1 off pAllocList")
    s_head, s_tail = buf.load(env_stolen + 0x3C, "2I")
    steal_nodes = walk_slist(s_head)
    if len(steal_nodes) != 4 or s_tail != steal_nodes[-1]:
        raise ValueError("deferred FREE_VOICE did not append to envmixer.ctrlList")
    if read_param(steal_nodes[3])[:5] != (0, 992, TYPE_FREE_VOICE, 0, pv_v1):
        raise ValueError(f"bad deferred FREE_VOICE param: {read_param(steal_nodes[3])}")

    buf.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"voice graph missed routines: {sorted(hex(a) for a in ROUTINES - executed)}")
    print(f"MIPS voice graph passed with {len(executed)} compiled routines, parameter exhaustion, "
          "voice stealing, deferred release and recycling")
