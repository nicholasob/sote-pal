"""Check the initialized driver and the heap it allocated for a synthetic sound bank."""
import struct

from resources import RAM

SND_PLAYER = 0x800F0060
AUDIO_MGR = 0x800F00D8
AL_GLOBALS_PTR = 0x800E90D0
AL_GLOBALS = AUDIO_MGR + 0x10
DMA_STATE = 0x800F0138
DMA_BUFFERS = 0x800F0140
MIN_SAMPLES = 0x800F0504
FRAME_SAMPLES = 0x800F0508
MAX_SAMPLES = 0x800F050C
HEAP_BASE_PTR = 0x80112290
AUDIO_HEAP = 0x80112298
BANK_FILE_PTR = 0x800F00C8

HEAP_ORIGIN = 0x800F0B40
HEAP_LEN = 0x21728

FN_DMA_NEW = 0x800064E0
FN_DMA_PROC = 0x80006364
FN_SND_HANDLER = 0x800BF3DC
FN_LOAD_PULL, FN_LOAD_PARAM = 0x800C65EC, 0x800C5F40
FN_RESAMP_PULL, FN_RESAMP_PARAM = 0x800C6B7C, 0x800C6A90
FN_ENV_PULL, FN_ENV_PARAM = 0x800C749C, 0x800C6EA4
FN_FX_PULL, FN_FX_PARAM, FN_FX_PARAM_HDL = 0x800CD788, 0x800CD770, 0x800CD558
FN_AUX_PULL, FN_AUX_PARAM = 0x800C7A20, 0x800C79F0
FN_MAIN_PULL, FN_MAIN_PARAM = 0x800C5E20, 0x800C5DF0
FN_SAVE_PULL, FN_SAVE_PARAM = 0x800C7B34, 0x800C7B00

# Small room delay lines, in order of input, output, feedforward, feedback and gain.
SMALLROOM_SECTIONS = (
    (0, 2160, -9830, 9830, 0),
    (760, 1520, -3276, 3276, 16383),
    (0, 2400, 0, 5000, 0),
)


def _low_pass(fc):
    # Evaluate each power independently. These coefficients are positive
    # fractions of 2**14, with truncation at the store to a signed short.
    scale = fc / 32768
    return 0x4000 - int(0x4000 * scale), [0] * 8 + [int(0x4000 * scale**i) for i in range(1, 9)]


def verify_audio_graph(vm, verify, out_rate, bank_size):
    def get(addr, fmt):
        st = struct.Struct(">" + fmt)
        return st.unpack(bytes(vm.mem_read(addr - RAM, st.size)))

    verify(HEAP_BASE_PTR, struct.pack(">I", HEAP_ORIGIN))
    heap_base, heap_cur, heap_len, heap_count = get(AUDIO_HEAP, "4I")
    if (heap_base != HEAP_ORIGIN or heap_len != HEAP_LEN or heap_count != 0
            or (heap_cur - heap_base) & 15 or not (heap_base < heap_cur <= heap_base + heap_len)):
        raise ValueError(f"bad ALHeap {(hex(heap_base), hex(heap_cur), hex(heap_len), heap_count)}")
    spans = []

    def claim(addr, size, tag):
        end = addr + ((size + 15) & ~15)
        if addr & 15 or not (heap_base <= addr < end <= heap_cur):
            raise ValueError(f"{tag} outside ALHeap: {addr:08X}..{end:08X}")
        spans.append((addr, end, tag))

    def pool(name, head, count, stride, sentinel=None):
        # Creation prepends consecutive records to an empty list. Validate
        # every next pointer and, for the double lists, each back pointer.
        base = head - (count - 1) * stride
        claim(base, count * stride, name)
        for i in range(count):
            entry = base + i * stride
            expected = entry - stride if i else 0
            if get(entry, "I") != (expected,):
                raise ValueError(f"{name}[{i}] next link")
            if sentinel is not None:
                previous = entry + stride if entry != head else sentinel
                if get(entry + 4, "I") != (previous,):
                    raise ValueError(f"{name}[{i}] previous link")
        return base

    # ALSynth is 0x4C bytes. Main and auxiliary buses are at +0x30 and +0x34.
    verify(AL_GLOBALS_PTR, struct.pack(">I", AL_GLOBALS))
    (head, free_next, free_prev, alloc_next, alloc_prev, lame_next, lame_prev,
     param_samples, cur_samples, dma_new, heap_ptr, param_list,
     main_bus, aux_bus, output_filter, num_pvoices, max_aux, rate, max_out) = get(AL_GLOBALS, "19I")
    if (head != SND_PLAYER or (alloc_next, alloc_prev) != (0, 0) or (lame_next, lame_prev) != (0, 0)
            or (param_samples, cur_samples) != (0, 0) or dma_new != FN_DMA_NEW or heap_ptr != AUDIO_HEAP
            or (num_pvoices, max_aux, rate, max_out) != (16, 1, out_rate, 160)):
        raise ValueError(
            f"bad ALSynth fields head={head:08X} dma={dma_new:08X} heap={heap_ptr:08X} "
            f"counts={(num_pvoices, max_aux, rate, max_out)}"
        )

    # The save filter reads the main bus. Its sole source is the auxiliary effect.
    claim(output_filter, 0x1C, "ALSave")
    verify(output_filter, struct.pack(">3I2h3I", main_bus, FN_SAVE_PULL, FN_SAVE_PARAM, 0, 0, 3, 0, 1))

    claim(main_bus, 0x20, "ALMainBus")
    m_sources, = get(main_bus + 0x1C, "I")
    verify(main_bus, struct.pack(">3I2h4I", 0, FN_MAIN_PULL, FN_MAIN_PARAM, 0, 0, 7, 1, 16, m_sources))
    claim(m_sources, 16 * 4, "ALMainBus.sources")
    fx_addr = aux_bus + 0x20
    verify(m_sources, struct.pack(">16I", fx_addr, *([0] * 15)))

    # Each auxiliary source must point at one envelope mixer.
    claim(aux_bus, 0x4C, "ALAuxBus")
    a_sources, = get(aux_bus + 0x1C, "I")
    verify(aux_bus, struct.pack(">3I2h4I", 0, FN_AUX_PULL, FN_AUX_PARAM, 0, 0, 6, 16, 16, a_sources))
    claim(a_sources, 16 * 4, "ALAuxBus.sources")
    aux_srcs = get(a_sources, "16I")

    # Three delay lines share a cleared buffer. Only the last uses a low-pass filter.
    fx_base, fx_input, fx_len, fx_delay, fx_sec, fx_phdl = get(fx_addr + 0x14, "4IB3xI")
    verify(fx_addr, struct.pack(">3I2hI", aux_bus, FN_FX_PULL, FN_FX_PARAM, 0, 0, 5))
    if fx_base != fx_input or fx_len != 4000 or fx_sec != 3 or fx_phdl != FN_FX_PARAM_HDL:
        raise ValueError(f"bad ALFx {(hex(fx_base), hex(fx_input), fx_len, fx_sec, hex(fx_phdl))}")
    claim(fx_delay, 3 * 0x28, "ALDelay[3]")
    claim(fx_base, 4000 * 2, "ALFx.base")
    verify(fx_base, bytes(4000 * 2))
    for i, (d_in, d_out, d_ff, d_fb, d_gain) in enumerate(SMALLROOM_SECTIONS):
        d_addr = fx_delay + i * 0x28
        got_in, got_out, got_ff, got_fb, got_gain, lp_ptr, rs_ptr = get(d_addr, "2I3h18x2I")
        if (got_in, got_out, got_ff, got_fb, got_gain) != (d_in, d_out, d_ff, d_fb, d_gain) or rs_ptr != 0:
            raise ValueError(f"bad ALDelay[{i}]")
        if i < 2:
            if lp_ptr != 0:
                raise ValueError(f"unexpected ALLowPass on ALDelay[{i}]")
        else:
            claim(lp_ptr, 0x30, "ALLowPass")
            fgain, want_coefs = _low_pass(20480)
            fstate, = get(lp_ptr + 0x28, "I")
            claim(fstate, 8, "ALLowPass.fstate")
            verify(lp_ptr, struct.pack(">2h4x16h2I", 20480, fgain, *want_coefs, fstate, 1))

    if free_prev:
        raise ValueError(f"unexpected predecessor of pFreeList at {free_prev:08X}")
    pv_base = pool("PVoice", free_next, 16, 0xDC, AL_GLOBALS + 4)
    for i in range(16):
        pv = pv_base + i * 0xDC
        dec, res, env = pv + 0x10, pv + 0x58, pv + 0x8C
        if aux_srcs[i] != env:
            raise ValueError(f"ALAuxBus.sources[{i}]={aux_srcs[i]:08X}, want {env:08X}")
        verify(pv + 0x08, struct.pack(">2I", 0, env))      # vvoice=0, channelKnob=&envmixer
        verify(pv + 0xD8, struct.pack(">I", 0))            # offset=0
        # ALLoadFilter (0x48)
        d_st, d_lst = get(dec + 0x14, "2I")
        claim(d_st, 0x20, f"pv[{i}].dec.state")
        claim(d_lst, 0x20, f"pv[{i}].dec.lstate")
        verify(dec, struct.pack(">3I2hI", 0, FN_LOAD_PULL, FN_LOAD_PARAM, 0, 0, 0))
        verify(dec + 0x30, struct.pack(">2I", FN_DMA_PROC, DMA_STATE))
        verify(dec + 0x3C, struct.pack(">3I", 0, 1, 0))    # lastsam=0, first=1, memin=0
        # ALResampler (0x34)
        r_st, = get(res + 0x14, "I")
        claim(r_st, 0x20, f"pv[{i}].res.state")
        verify(res, struct.pack(">3I2h2IfIf4I", dec, FN_RESAMP_PULL, FN_RESAMP_PARAM, 0, 0, 1,
                                r_st, 1.0, 0, 0.0, 1, 0, 0, 0))
        # ALEnvMixer (0x4C)
        e_st, = get(env + 0x14, "I")
        claim(e_st, 0x50, f"pv[{i}].env.state")
        verify(env, struct.pack(">3I2h2I12h7I", res, FN_ENV_PULL, FN_ENV_PARAM, 0, 0, 4, e_st,
                                0, 1, 1, 1, 0, 0, 0, 1, 1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0))

    pool("ALParam", param_list, 64, 0x1C)
    for i in range(48):
        buf_ptr, = get(DMA_BUFFERS + i * 0x14 + 0x10, "I")
        claim(buf_ptr, 1024, f"dmaBuff[{i}]")
    acmd_ptr, info0, info1, info2 = get(AUDIO_MGR, "4I")
    claim(acmd_ptr, 3000 * 8, "ACMDList")
    min_s, frame_s, max_s = get(MIN_SAMPLES, "3i")
    # func_80005E54 allocates 3/60 second, rounded up to 16 stereo samples.
    if min_s != frame_s - 16 or max_s != frame_s + 96 or frame_s != (out_rate + 319) // 320 * 16:
        raise ValueError(f"bad sample limits {(min_s, frame_s, max_s)}")
    for i, info_p in enumerate((info0, info1, info2)):
        claim(info_p, 8, f"AudioInfo[{i}]")
        data_p, samples = get(info_p, "Ih")
        if samples != 0:
            raise ValueError(f"AudioInfo[{i}].samples={samples}, want 0")
        claim(data_p, max_s * 4, f"AudioInfoData[{i}]")
    verify(AUDIO_MGR + 0x5C, struct.pack(">h", 0))
    bank_ptr, = get(BANK_FILE_PTR, "I")
    claim(bank_ptr, bank_size, "ALBankFile")

    verify(SND_PLAYER, struct.pack(">5I", 0, SND_PLAYER, FN_SND_HANDLER, 0, 0))
    e_free, e_fprev, e_alloc, e_aprev, e_cnt = get(SND_PLAYER + 0x14, "5I")
    if (e_fprev, e_alloc, e_aprev, e_cnt) != (0, 0, 0, 0):
        raise ValueError("unexpected ALSndPlayer event queue state")
    pool("ALEventListItem", e_free, 32, 0x1C, SND_PLAYER + 0x14)
    ev_type, = get(SND_PLAYER + 0x28, "h")
    s_drvr, _, s_target, s_states, s_max, s_ft, s_nd, s_ct = get(SND_PLAYER + 0x38, "IiiI4i")
    if (ev_type, s_drvr, s_target, s_max, s_ft, s_nd, s_ct) != (5, AL_GLOBALS, -1, 16, 16000, 16000, 0):
        raise ValueError("unexpected ALSndPlayer configuration")
    claim(s_states, 16 * 0x30, "ALSoundState[16]")
    for i in range(16):
        pv_p, snd_p, st_val = get(s_states + i * 0x30 + 0x08, "I16xI8xi")
        if (pv_p, snd_p, st_val) != (0, 0, 0):
            raise ValueError(f"ALSoundState[{i}] not idle")

    # Cover every allocated byte once and check that the rest is still zero.
    spans.sort()
    cursor = heap_base
    for start, end, tag in spans:
        if start != cursor:
            raise ValueError(f"ALHeap gap/overlap before {tag}: cursor={cursor:08X}, got {start:08X}")
        cursor = end
    if cursor != heap_cur:
        raise ValueError(f"ALHeap accounted end {cursor:08X} != heap_cur {heap_cur:08X}")
    verify(heap_cur, bytes(heap_base + heap_len - heap_cur))
