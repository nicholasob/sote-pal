"""Continue the rebuilt loader's handoff through level setup to the first unblanked video refresh.

The real queues, exception vector, timer handler, VI and PI managers deliver
messages. The device model completes transfers when the idle loop takes over.
It supplies synthetic packets and bytes, with no cycle or cache timing model.
"""
import struct
from pathlib import Path
from tempfile import TemporaryDirectory

import unicorn as uc
from unicorn import mips_const as reg
import bootlevel as level
import bootmodels
import contexts
import firstboot as boot
import firstdraw
import firsttick
import handoff
import levelfirst
import levelsupply
import mainpad
import os_calls
import prefirst
from buscheck import verify_audio_graph
import retrace
import rspaudio
from linked import boot_image
from processor import CAUSE, COMPARE, COUNT, FLUSH, FPC, HI, MASK_TABLE, MI, STATUS, U32, Hardware
from resources import GUARD, HEADER, RAM, conversion_mode, machine, o32
from quotes import named
from rom import BUILD, ROOT
from startup import STACK

START_DMA = 0x800CB1D0
VECTOR = 0x80000180
PI = 0x04600000
RAM_CART = 0x10000000
LEVEL_ROM = 0x00220000
PICTURE_END = 0x80400000 - 3 * 320 * 240 * 2
ROUTINES = (boot.ROUTINES | mainpad.ROUTINES | prefirst.ROUTINES | levelfirst.ROUTINES |
            levelsupply.ROUTINES | level.ROUTINES | firsttick.ROUTINES | firstdraw.ROUTINES |
            rspaudio.ROUTINES | {START_DMA})
CPU = (boot.CPU | mainpad.CPU | prefirst.CPU_HELPERS | levelfirst.CPU_HELPERS |
       levelsupply.CPU_HELPERS | {contexts.EXCEPTION, contexts.POST, os_calls.MOVE})


def exercise(results, sections, items, memory, model_check, overrides, state=None):
    """Compare two complete starts with the same synthetic devices and callers."""
    models = bootmodels.Models(items, model_check, memory, overrides, CPU)
    objects = [(MASK_TABLE, models.mask_table)]
    reference = boot_image(results, sections, items, memory, ROUTINES, CPU)
    if reference[0].get(MASK_TABLE) != models.mask_table or len(reference[0].get(contexts.PRIORITY, b"")) != 68:
        raise ValueError("boot image lacks the verified interrupt tables")
    print(f"Booting with {len(CPU)} assembled OS routines and {len(ROUTINES)} compiled C routines")
    compiled = models.image(*boot_image(results, sections, items, memory, ROUTINES, set(),
                                        objects=objects))
    if state is None:
        state = handoff.capture(results)
    state.check(reference[0])
    print(f"MIPS loader handed off at {state.pc:08X}, {len(state.main)} decoded bytes, "
          f"{len(state.clear)} cleared bytes inside 4 MiB RAM")
    for test in firsttick.CASES + rspaudio.CASES:
        original = run(*reference, test, state)
        current = run(*compiled, test, state, models=models)
        for key, expected in original.items():
            value = current[key]
            if key == "OS":
                # PAL inlines the full-cache loop at 800BE5B4 and 800C206C.
                # C calls the common helper. Compare all cache events below.
                expected = expected | {FLUSH}
            if expected != value:
                where = ''
                if isinstance(expected, set):
                    delta = sorted(value ^ expected)
                    where = " at " + ", ".join(f"{pc:08X}" for pc in delta[:5])
                if key == "RAM":
                    offset = next(i for i, (a, b) in enumerate(zip(expected, value)) if a != b)
                    where = f" at {RAM + offset:08X}"
                elif isinstance(value, list):
                    step = next((i for i, (a, b) in enumerate(zip(expected, value)) if a != b),
                                min(len(expected), len(value)))
                    where = f" at step {step}"
                raise ValueError(f"{test.audio or test.pads[0]} startup models differ in {key}{where}")
        display = current["display commands"]
        draw = f", graphics tasks {len(display)}, commands {sum(display)}" if display else ""
        if test.stop == firstdraw.AFTER_SWAP:
            draw += f", frames {test.frames}, retraces {test.frames - int(test.delayed)}"
        if test.audio:
            draw += f", silent commands {current['audio commands']}, AI bytes {current['AI length']}"
        print(f"MIPS {test.audio or test.pads[0]} from 80019120 to {test.stop:08X} passed "
              f"({len(current['entries'])} exact C entries, {len(current['OS'])} OS models, "
              f"{len(current['threads'])} dispatches, {len(current['CPU'])} CPU operations, "
              f"{len(current['devices'])} device accesses{draw})")
    return reference


def controls(results, sections, items, memory, model_check, check, state):
    code, sizes = exercise(results, sections, items, memory, model_check, {}, state)
    # Each mutation has the original size. Substitute it in a private emulator
    # image only after the normal check has rejected the compiled source.
    cold, alternate, unplugged, empty, scene = firsttick.CASES
    cases = (
        (cold, 0x800C1650, "func_800C0950(EVENT_COUNTER,", "func_800C0950(EVENT_SP_TASK,", "idle thread has no interrupt"),
        (cold, 0x800C1A20, "func_800C0950(EVENT_PI,", "func_800C0950(EVENT_DP,", "idle thread has no interrupt"),
        (cold, 0x800197D8, "D_8013E490, 16);", "D_8013E490, 15);", "differs at 8013E360"),
        (cold, START_DMA, "PI_WRITE_LENGTH_REG = size - 1;", "PI_WRITE_LENGTH_REG = size - 2;",
         "invalid cartridge transfer"),
        (cold, 0x80009998, "\n    D_800D138C = 0;", "\n    D_800D138C = 1;", "differs at 800D1380"),
        (alternate, 0x80013424, "RETRY_TIME 0x5F5B", "RETRY_TIME 0x5F5C", "differs at 800D3EB0"),
        (unplugged, 0x800147C4, "if (D_800D5BAC)", "if (!D_800D5BAC)", "differs at 800D3ED4"),
        (unplugged, 0x800BBF28, "0xFFFCFFFC);", "0xFFFCFFFE);", "differs at 801170E8"),
        (alternate, 0x800C0ADC, "SP_DMEM_TASK 0x04000FC0", "SP_DMEM_TASK 0x04000FC4", "unexpected SP transfer"),
        (alternate, 0x800C0C3C, "SP_CLEAR_HALT 0x001", "SP_CLEAR_HALT 0x002", "invalid graphics register"),
        (unplugged, 0x80013788, "func_800C0950(EVENT_SP_TASK,", "func_800C0950(11,", "interrupt did not clear wait at 80013358"),
        (alternate, 0x80013788, "func_800C0950(EVENT_DP,", "func_800C0950(10,", "interrupt did not clear wait at 800133D0"),
        (empty, 0x800BBD4C, "D_8019460C = G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH | G_CULL_BACK;",
         "D_8019460C = G_SHADE | G_SHADING_SMOOTH | G_CULL_BACK;", "differs at 8019460C"),
        (scene, 0x800BC6D0, "(count) * 40)", "(count) * 39)", "differs at 801170E8"),
        (scene, 0x800BC6D0, "NODE_ENDS_PUSHED 0x40", "NODE_ENDS_PUSHED 0x20", "differs at 8019A660"),
        (empty, 0x800BB720, "func_800C19B0(1);", "func_800C19B0(0);", "differs at 800E9100"),
        (scene, 0x800BB720, "D_8013E4E8++;", "D_8013E4E8 += 3;", "graphics buffer still busy"),
        (empty, 0x8001C140, "BLACK 0x00010001", "BLACK 0x00010002", "differs at 8038F800"),
        (scene, 0x800CA980, "if (state->state & STATE_BLACK)", "if (state->state & STATE_REPEAT_LINE)",
         "unexpected VI register writes"),
        (empty, 0x800BB720, "func_800C19B0(0);", "func_800C19B0(1);", "differs at 800E9100"),
        (empty, 0x800BB720, "D_8013E4E8 >= PICTURE_COUNT", "D_8013E4E8 >= 4", "differs at 8013E4E8"),
        (empty, 0x800CA980, "hStart = mode->hStart;", "hStart = mode->currentLine;",
         "unexpected VI register writes"),
        (scene, 0x800BB720, "func_800C3560() == D_8018D008", "func_800C3520() == D_8018D008",
         "graphics buffer still busy"),
        (cold, 0x800BF020, "AL_FILTER_SET_SOURCE, drvr->mainBus", "AL_FILTER_SET_SOURCE, drvr->auxBus",
         "differs at 800FCB40"),
        (cold, 0x800C5D50, "AL_FILTER_ADD_SOURCE", "AL_FILTER_SET_SOURCE", "differs at 800FCBF0"),
        (cold, 0x800C5668, "func_800C7A20, func_800C79F0", "func_800C5E20, func_800C79F0", "differs at 800FCB60"),
        (cold, 0x800BF020, "i < config->maxUpdates;", "i < config->maxPVoices;", "ALParam[1] next link"),
        (cold, 0x800BF020, "AL_FILTER_SET_SOURCE, &pv->resampler",
         "AL_FILTER_SET_SOURCE, &pv->decoder", "differs at 800FECDC"),
        (cold, 0x800C5890, "i < 16;", "i < 15;", "differs at 800FEC10"),
    ) + rspaudio.mistakes()
    with TemporaryDirectory(dir=BUILD) as folder:
        for test, pc, before, after, reason in cases:
            before, after = named(before), named(after)
            item = items[f"func_{pc:08X}"]
            path = ROOT / item.file
            src = path.read_text()
            if src.count(before) != 1:
                raise ValueError(f"update the boot control for {item.id}")
            draft = Path(folder, path.name)
            draft.write_text(src.replace(before, after), newline="\n")
            r, = check([item], draft)
            if r.error or not r.differences or len(r.actual) != item.size:
                raise ValueError(f"expected a same-size mismatch in {item.id}: {r.error}")
            start, = [a for a, body in code.items() if a <= pc and pc + item.size <= a + len(body)]
            body = code[start]
            offset = pc - start
            changed = body[:offset] + r.actual + body[offset + item.size:]
            try:
                run({**code, start: changed}, sizes, test, state)
            except ValueError as exc:
                if reason in str(exc):
                    continue
                raise
            raise ValueError(f"startup missed a planted mistake in {item.id}")
        # Without the yielded bit, the handler posts the wrong event
        # only when the graphics task really ceded the signal processor.
        file = "src/os/exception.c"
        src = (ROOT / file).read_text()
        branch = "if (status & COPROC_STATUS_DONE_MASK)"
        if src.count(branch) != 1:
            raise ValueError("update the SP completion control")
        draft = Path(folder, "exception.c")
        draft.write_text(src.replace(branch, "if (status & 0x200)"), newline="\n")
        bad = bootmodels.Models(items, model_check, memory, {file: draft}, CPU)
        base = boot_image(results, sections, items, memory, ROUTINES, set(),
                          objects=[(MASK_TABLE, bad.mask_table)])
        try:
            run(*bad.image(*base), rspaudio.YIELD_CASE, state, models=bad)
        except ValueError as exc:
            if "interrupt did not clear wait at 80013974" not in str(exc):
                raise
        else:
            raise ValueError("missing SP yield event went undetected")
    return len(cases) + 1 + handoff.controls(state, code)


def run(code, sizes, test, state, *, models=None):
    label, ports, pads, count, _ = test.pads
    compressed, present, selected = test.compressed, test.present, test.selected
    vm, _, verify = machine({}, name=label, wide=True)
    start = state.install(vm, code)
    convert = conversion_mode(vm)
    ops = Hardware()
    cp = ops.control
    cp.update({STATUS: 0xFF01, HI: 0x1A, FPC: 0, COUNT: count, COMPARE: 0, CAUSE: 0})
    case = level.synthetic_level(clear_color=test.color, scene=test.scene, third=test.third)
    raw = case["level"]
    payload = level.flags(raw) if compressed else raw
    payload += bytes(-len(payload) & 1)
    archive = level.flags(case["arc_rom"])
    archive += bytes(32 + (-len(archive) & 15))
    bank = prefirst._synth_bank()
    cart = {prefirst.BANK_ROM: bank, LEVEL_ROM: payload,
            level.ARC_ROM: archive.ljust(level.DIR_SIZE, b"\0")}
    starts = ai_reads = 0
    stop = test.stop
    entries = []
    audio = rspaudio.Audio(vm, verify, test, case, ops.trace) if test.audio else None
    graphics = audio
    if not audio and stop != firsttick.AUDIO_REQUEST:
        graphics = firstdraw.Graphics(vm, verify, test, case)
    video = None
    if stop == firstdraw.AFTER_SWAP:
        video = retrace.Video(vm, verify, test, waited=audio is None or audio.waited)
    tick_checked = False
    pad_checks = 0
    polled = False
    replies = {0xFF: b"".join(mainpad._status_packet(*r) for r in ports),
               1: b"".join(mainpad._pad_packet(*r) for r in pads)}
    replies[0] = bytes(0 if i % 8 == 3 else b for i, b in enumerate(replies[0xFF]))
    device, accesses = {}, []
    pending = mask = 0
    commands, dmas, events, threads = [], [], [], []
    visited = set()

    def register(number):
        return vm.reg_read(number) & U32

    def word(address):
        return struct.unpack(">I", vm.mem_read(address - RAM, 4))[0]

    def read(cpu, offset, size, base):
        nonlocal polled, ai_reads
        address = base + offset
        accesses.append(("read", address, size))
        if size == 4:
            if audio and address == prefirst.AI_BASE + 4:
                audio.ai_reads += 1
                return audio.queued
            if address == prefirst.AI_BASE + 12:
                ai_reads += 1
                return 0x80000000 if test.fifo_full else 0
            if graphics and address == firstdraw.SP_STATUS:
                return graphics.read_status()
            if address == MI:
                return mask
            if address == MI - 4:
                return pending
            if address == boot.PIF:
                return 0x12340410
            if address == boot.PI:
                polled = True
            if base in (RAM_CART + level.TEX_ROM, RAM_CART + level.SPR_ROM):
                if not polled or word(boot.ACCESS_Q + 8) != 0:
                    raise ValueError(f"{label} cartridge read without PI lock or busy check")
                polled = False
                buf = case["tex_rom" if base == RAM_CART + level.TEX_ROM else "spr_rom"]
                if offset % 4 or offset + 4 > len(buf):
                    raise ValueError(f"{label} out of range cart read {address:08X}")
                return struct.unpack_from(">I", buf, offset)[0]
            if address in (boot.PI, boot.SI, boot.CART, boot.VI + 0x10):
                return 0
        raise ValueError(f"{label} unexpected device read {address:08X}/{size}")

    def write(cpu, offset, size, value, base):
        nonlocal pending, mask
        address = base + offset
        value &= U32
        accesses.append(("write", address, size, value))
        if size != 4:
            raise ValueError(f"{label} device write width {size} at {address:08X}")
        if address == MI:
            for i in range(6):
                pair = value >> (2 * i) & 3
                if pair == 1:
                    mask &= ~(1 << i)
                elif pair == 2:
                    mask |= 1 << i
                elif pair == 3:
                    raise ValueError(f"{label} contradictory interrupt command")
        elif audio and base == prefirst.AI_BASE and offset in (0, 4):
            audio.ai_writes.append((offset, value))
        elif graphics and (base in (firstdraw.SP, firstdraw.SP_PC) or address == firstdraw.MI_MODE):
            pending = graphics.write(address, value, pending)
        elif address == boot.VI + 0x10:
            if pending != retrace.IRQ or value:
                raise ValueError(f"{label} invalid video interrupt acknowledgement")
            pending = 0
        elif address in (boot.SI, boot.PI):
            bit, ack = (2, 0) if address == boot.SI else (16, 2)
            if value != ack or pending != bit:
                raise ValueError(f"{label} invalid interrupt acknowledgement at {address:08X}")
            pending = 0
        elif address in (PI, PI + 4, mainpad.SI_MMIO):
            device[address] = value
        elif base == mainpad.SI_MMIO and offset in (4, 16):
            if pending or value != 0x1FC007C0 or device.get(base) != mainpad.PIF - RAM:
                raise ValueError(f"{label} invalid serial transfer")
            if offset == 16:
                cmd = vm.mem_read(device[base] + 3, 1)[0]
                if cmd not in replies:
                    raise ValueError(f"{label} unexpected PIF command {cmd}")
                commands.append(cmd)
            else:
                if not commands:
                    raise ValueError(f"{label} missing PIF request")
                response = replies[commands[-1]]
                if commands[-1] == 1 and starts and selected >= 0 and (video or starts == 2):
                    response = bytearray(response)
                    start = 8 * selected
                    response[start:start + 8] = mainpad._pad_packet(0, *firsttick.PADS[starts - 1])
                vm.mem_write(device[base], bytes(response))
            pending = 2
        elif address == PI + 12:
            source = device.get(PI + 4, 0) - RAM_CART
            dest = RAM + device.get(PI, U32)
            # First read a full directory buffer. The streamer then seeks
            # back and reads the compressed archive with its guard bytes.
            transfer = len(cart.get(source, b""))
            if source == level.ARC_ROM and source in dmas:
                transfer = len(archive)
            if pending or value + 1 != transfer:
                raise ValueError(f"{label} invalid cartridge transfer {source:08X}/{value + 1}")
            expected = word(0x800F00C8) if source == prefirst.BANK_ROM else staging
            if source == level.ARC_ROM:
                expected = (PICTURE_END - value - 1) & ~15
            if dest != expected or not RAM <= dest <= RAM + 0x400000 - value - 1:
                raise ValueError(f"{label} unexpected DMA destination {dest:08X}")
            dmas.append(source)
            vm.mem_write(dest - RAM, bytes(cart[source][:value + 1]))
            pending = 16
        elif not (address == boot.PIF or (base == boot.VI and offset <= 0x34) or
                  (base == prefirst.AI_BASE and offset in (8, 16, 20))):
            raise ValueError(f"{label} unexpected device write {address:08X}")

    for addr in (boot.SI, boot.PI, boot.PIF, boot.CART, MI, boot.VI, prefirst.AI_BASE,
                 firstdraw.SP, firstdraw.SP_PC, RAM_CART + level.TEX_ROM, RAM_CART + level.SPR_ROM):
        base = addr & ~4095
        vm.mmio_map(base, 4096, read, base, write, base)

    def dispatch(cpu, pc, size, _):
        cp[STATUS] &= ~2
        threads.append(word(contexts.ACTIVE))
        cpu.reg_write(reg.UC_MIPS_REG_PC, o32(cp[boot.EPC] & U32))

    if models is None:
        ops.intercept(vm, {o32(pc): code[pc] for pc in CPU}, eret=dispatch)
    model_entries = {} if models is None else {a: pc for pc, a in models.targets.items()}
    checked = set()

    handoffs = []
    interrupted = None

    def block(cpu, pc, size, _):
        nonlocal starts, tick_checked, pad_checks, interrupted
        if convert(pc):
            return
        pc &= U32
        if interrupted and pc == interrupted[0]:
            saved = interrupted[1]
            verify(boot.MAIN_T + 0x20, struct.pack(">31Q", *saved))
            verify(contexts.SCRATCH + 0x58, struct.pack(">3Q", *saved[7:10]))
            if saved != [cpu.reg_read(r) for r in contexts.INTEGER]:
                raise ValueError(f"{label} registers changed across interrupt at {pc:08X}")
            interrupted = None
        if pc == VECTOR:
            verify(VECTOR, code[contexts.EXCEPTION][:16])
            visited.add(contexts.EXCEPTION)
            if models is not None:
                pc = contexts.EXCEPTION
        if models is not None and models.enter(cpu, pc, ops, dispatch):
            return
        if video and pc in (firstdraw.AFTER_SWAP, firstdraw.NEXT_BUFFER) and video.pause(pc, models):
            cpu.emu_stop()
            return
        if pc in ROUTINES:
            entries.append(pc)
        if pc == prefirst.LEVEL_LOAD:
            # func_8001C2F0 changes the clock once, before the driver starts.
            verify(mainpad.VI_CLOCK, mainpad._words(0x02E6025C))
            writes = [op[1:] for op in accesses if op[0] == "write"
                      and prefirst.AI_BASE <= op[1] < prefirst.AI_BASE + 0x1000]
            rate = prefirst.audio_rate(label, 0x02E6025C, writes)
            verify_audio_graph(vm, verify, rate, len(bank))
        if pc == level.LOOP:
            if not starts:
                level.verify_level(case, verify)
            starts += 1
        if pc == firsttick.POST_INPUT and video:
            firsttick.verify_pad(starts, verify)
            pad_checks += 1
        if pc == firsttick.CLOCK_RETURN:
            elapsed = 6250 if audio and not audio.early and starts == 2 else test.elapsed
            cp[COUNT] = (cp[COUNT] + elapsed) & U32
        if audio and pc == 0x80013320:
            audio.places.append(register(reg.UC_MIPS_REG_A0))
        if pc == levelsupply.RELOC_ENTRY:
            verify(dest - len(GUARD), GUARD + raw + GUARD)
            if compressed:
                verify(staging - len(GUARD), GUARD + payload + GUARD)
            handoffs.append((register(reg.UC_MIPS_REG_A0), register(reg.UC_MIPS_REG_A1)))
        if pc in (firstdraw.RENDER, firsttick.AUDIO_REQUEST) and not tick_checked:
            firsttick.verify_tick(test, case, verify, starts, max(count, firsttick.FREQUENCY // 2), ai_reads)
            tick_checked = True
        if pc == firstdraw.RENDER:
            graphics.begin_frame()
        if pc == firstdraw.RENDER_RETURN:
            graphics.submitted_scene(visited, ops.trace)
        if pc == firstdraw.SCENE:
            graphics.begin_scene(visited)
        if graphics and pc in graphics.waits and graphics.pause(pc):
            cpu.emu_stop()
            return
        if pc == boot.HOLD or (pc == stop and not video):
            cpu.emu_stop()
        elif (pc, size) not in checked:
            if pc != VECTOR and not any(a <= pc and pc + size <= a + n for a, n in sizes.items()):
                raise ValueError(f"{label} escaped to {pc:08X}")
            checked.add((pc, size))
            if pc in sizes:
                visited.add(model_entries.get(pc, pc))

    vm.hook_add(uc.UC_HOOK_BLOCK, block)
    vm.mem_write(HEADER - RAM + 0x10, mainpad._words(prefirst.BANK_ROM, prefirst.BANK_ROM + len(bank),
                                                    prefirst.BANK_TABLE))
    vm.mem_write(HEADER - RAM + 0x20, mainpad._words(level.SPR_ROM))
    vm.mem_write(HEADER - RAM + 0x28, mainpad._words(level.TEX_ROM))
    vm.mem_write(HEADER - RAM + 0x30, mainpad._words(level.ARC_ROM, level.ARC_ROM + len(archive)))
    vm.mem_write(HEADER - RAM + 0x40, mainpad._words(LEVEL_ROM))
    vm.mem_write(HEADER - RAM + 0xC0, mainpad._words((int(compressed) << 24) | len(payload)))
    dest = levelsupply.LEVEL_DEST
    staging = (PICTURE_END - len(payload)) & ~15 if compressed else dest
    vm.mem_write(dest - RAM - len(GUARD), GUARD + bytes(len(raw)) + GUARD)
    if compressed:
        vm.mem_write(staging - RAM - len(GUARD), GUARD + bytes(len(payload)) + GUARD)
    # Allow for timer, SI and PI interrupts.
    timer = count < firsttick.FREQUENCY // 2
    serial = [0xFF, 1] if ports[0][2] & 1 else [0xFF]
    for _ in range(40 + 10 * test.frames):
        vm.emu_start(o32(start), o32(contexts.THREAD_RETURN), timeout=4_000_000, count=3_000_000)
        pc = register(reg.UC_MIPS_REG_PC)
        if pc == stop and (not video or video.complete):
            break
        if video and video.interrupted == pc:
            if pending or word(contexts.ACTIVE) != boot.MAIN_T:
                raise ValueError(f"{label} unexpected retrace")
            pending = retrace.IRQ
        elif graphics and pc in graphics.waits:
            if pending or word(contexts.ACTIVE) != boot.MAIN_T:
                raise ValueError(f"{label} unexpected graphics wait")
            interrupted = pc, [vm.reg_read(r) for r in contexts.INTEGER]
            pending = graphics.interrupt(pc, ops.trace)
            if pending & mask != pending:
                raise ValueError(f"{label} masked graphics interrupt")
        elif pc != boot.HOLD or word(contexts.ACTIVE) != boot.IDLE_T:
            raise ValueError(f"{label} expected idle loop, stopped at {pc:08X}")
        if pending & mask:
            cause = 0x400
        elif timer and not events and cp[COMPARE] == firsttick.FREQUENCY // 2:
            cp[COUNT] = cp[COMPARE]
            cause = 0x8000
        else:
            raise ValueError(f"{label} idle thread has no interrupt to deliver")
        if not cp[STATUS] & cause or cp[STATUS] & 7 != 1:
            raise ValueError(f"{label} blocked interrupt")
        cp[CAUSE], cp[boot.EPC] = cause, pc
        cp[STATUS] |= 2
        events.append(pending)
        start = VECTOR
    else:
        raise ValueError(f"{label} failed to reach {stop:08X}")
    if interrupted:
        raise ValueError("main thread did not resume")
    if audio and (starts != 2 or ai_reads != 2 or entries.count(firsttick.AUDIO_REQUEST) != 1):
        raise ValueError(f"unexpected audio timing {starts} ticks, {ai_reads} AI polls")
    if not tick_checked:
        raise ValueError(f"{label} skipped the first tick")
    if graphics:
        graphics.finish(visited)
    if video:
        video.finish(accesses)
        if pad_checks != test.frames + 1:
            raise ValueError(f"{label} missed a controller update")
    polls = starts if selected >= 0 else 0
    serial_total = 2 * len(serial) + 4 * polls
    startup = [0] * timer + [2] * (2 * len(serial)) + [16] * 4

    # Initial manager waits, optional timer wake, one wait per SI command phase,
    # then four requests which wake PI before and after the cartridge interrupt.
    idle, vi, pi, main = boot.IDLE_T, boot.VI_T, boot.PI_T, boot.MAIN_T
    expected = [idle, vi, idle, pi, idle, main] + [idle, vi, main] * timer
    expected += [idle, main] * (2 * len(serial)) + [pi, main, idle, pi, main] * 4
    for tick in range(starts):
        if selected >= 0:
            startup += [2] * 4
            expected += [idle, main] * 4
        if not tick and audio and audio.early:
            startup.append(firstdraw.SP_IRQ)
            expected.append(main)
        if tick and graphics:
            startup += graphics.events
            expected += [main] * len(graphics.events)
            if video and not (test.delayed and tick == 2):
                startup.append(retrace.IRQ)
                expected += [vi, main]
    if (pending or mask != 63 or events != startup or commands != serial + [0, 1] * polls
            or dmas != [prefirst.BANK_ROM, LEVEL_ROM, level.ARC_ROM, level.ARC_ROM]):
        raise ValueError(f"{label} unexpected device sequence {events}, {commands}, {dmas}")
    if threads != expected:
        raise ValueError(f"{label} wrong thread dispatch sequence")
    tail = contexts.SENTINEL
    for queue, waiting, first, capacity, store in (
        (boot.VI_Q, vi, int(timer) + (video.count if video else 0), 5, 0x801969B8),
        (boot.PI_Q, pi, 4, 8, prefirst.PI_MSG),
        (boot.DMA_Q, tail, 0, 1, 0x80197BC8),
        (mainpad.SI_Q, tail, serial_total % 16, 16, mainpad.SI_MSGS),
        (mainpad.MAIN_Q, tail, 4, 50, mainpad.MAIN_MSGS),
    ):
        verify(queue, mainpad.QUEUE_FMT.pack(waiting, tail, 0, first, capacity, store))
    for queue, store in ((boot.ACCESS_Q, 0x80197D00), (mainpad.SI_ACC_Q, mainpad.SI_ACC_MSG)):
        verify(queue, mainpad.QUEUE_FMT.pack(tail, tail, 1, 0, 1, store))
    verify(contexts.READY, mainpad._words(idle, main, main, 0))
    verify(mainpad.PRESENT, bytes([present]))
    verify(mainpad.SELECTED, mainpad._words(selected))
    verify(mainpad.CLOCK_RATE, struct.pack(">Q", firsttick.FREQUENCY))
    verify(levelsupply.PIC_LAST, mainpad._words(PICTURE_END))
    verify(word(0x800F00C8) + 0x50, struct.pack(">IiBB", prefirst.BANK_TABLE + 0x100, 0x200, 1, 1))
    if handoffs != [(dest, dest + len(raw))]:
        raise ValueError(f"{label} wrong level relocation arguments")
    # The processor models expose 32-bit control registers. A MIPS64
    # transfer may sign-extend a value in its source GPR.
    cpu_trace = [(op, *(v & U32 for v in values)) for op, *values in ops.trace]
    sp = register(reg.UC_MIPS_REG_SP)
    snapshot = vm.mem_read(0, 0x400000)
    if video:
        video.normalize(snapshot)
    normalize(snapshot, code, models, sp)
    return {"entries": visited & ROUTINES, "call order": entries,
            "OS": visited & CPU, "devices": accesses,
            "CPU": cpu_trace, "control": {k: v & U32 for k, v in cp.items()},
            "audio commands": audio.commands if audio else 0,
            "AI length": audio.ai_writes[-1][1] if audio else 0,
            "display commands": tuple(graphics.lengths) if graphics else (),
            "threads": threads, "stack pointer": sp, "RAM": snapshot}


def normalize(snapshot, code, models, sp):
    """Compare all RAM outside the two implementations and their work areas."""
    def clear(start, end):
        if not RAM <= start <= end <= RAM + len(snapshot):
            raise ValueError("invalid test memory range")
        snapshot[start - RAM:end - RAM] = bytes(end - start)

    # Verify both vector images and the unmodified model code before removing
    # their different representations from the comparison.
    for offset in (0, 0x80, 0x100, 0x180):
        if snapshot[offset:offset + 16] != code[contexts.EXCEPTION][:16]:
            raise ValueError(f"wrong vector at {offset:03X}")
        clear(RAM + offset, RAM + offset + 16)
    if models is None:
        helpers = CPU | {contexts.PRIORITY}
    else:
        helpers = set(models.bodies) | {contexts.EXCEPTION}
        clear(contexts.BANK, contexts.BANK + 0x1B0)
        clear(contexts.BANK + 0x200, bootmodels.SCHEDULER_STACK + 16)
    for pc in helpers:
        data = code[pc]
        if snapshot[pc - RAM:pc - RAM + len(data)] != data:
            raise ValueError(f"startup overwrote test code or tables at {pc:08X}")
        clear(pc, pc + len(data))

    # Dead frames below each SP, plus the first O32 argument home word
    # at the two blocked managers. Compare all remaining stack bytes.
    clear(STACK - 0x100, STACK)
    for stack, end, thread in ((0x80114BC0, boot.MAIN_T, boot.IDLE_T),
                               (0x801959A0, boot.VI_Q, boot.VI_T),
                               (0x80196BB0, boot.DMA_Q, boot.PI_T)):
        saved = struct.unpack_from(">I", snapshot, thread - RAM + 0xF4)[0]
        if not stack <= saved <= end - 16:
            raise ValueError("manager stack pointer escaped its stack")
        clear(stack, saved + (0 if thread == boot.IDLE_T else 4))
    if not 0x80114E70 <= sp < 0x80116E70:
        raise ValueError("main stack pointer escaped its stack")
    clear(0x80114E70, sp)
    # The interrupted idle loop does not use v0, a0, a1, t0 or t6.
    for offset in (0x28, 0x38, 0x40, 0x58, 0x88):
        clear(boot.IDLE_T + offset, boot.IDLE_T + offset + 8)
    clear(contexts.SCRATCH + 0x58, contexts.SCRATCH + 0x60)
