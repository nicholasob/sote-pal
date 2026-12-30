"""Check shared audio types against PAL accesses and allocation sizes."""
from c_layout import measure
from rom import ROOT

SIZES = {
    "Acmd": 0x08,
    "ALHeap": 0x10,
    "Link": 0x08,
    "ALPlayer": 0x14,
    "ALFilter": 0x14,
    "ALParam": 0x1C,
    "ALWaveTable": 0x14,
    "ALLoadFilter": 0x48,
    "ALResampler": 0x34,
    "ALEnvMixer": 0x4C,
    "PVoice": 0xDC,
    "Voice": 0x1C,
    "ALLowPass": 0x30,
    "ALDelay": 0x28,
    "ALFx": 0x2C,
    "ALSave": 0x1C,
    "ALMainBus": 0x20,
    "ALAuxBus": 0x4C,
    "ALSynConfig": 0x24,
    "ALSynth": 0x4C,
    "ALGlobals": 0x4C,
    "ALEvent": 0x10,
    "ALEventListItem": 0x1C,
    "ALEventQueue": 0x14,
    "ALSndPlayer": 0x58,
    "AudioManager": 0x60,
}

OFFSETS = {
    "ALPlayer": {"clientData": 0x04, "handler": 0x08, "samplesLeft": 0x10},
    "ALFilter": {"setParam": 0x08, "inp": 0x0C, "type": 0x10},
    "ALParam": {"data": 0x0C, "moredata": 0x10, "samples": 0x14, "wave": 0x18},
    "ALLoadFilter": {"table": 0x28, "dma": 0x30, "memin": 0x44},
    "ALEnvMixer": {"ctrlList": 0x3C, "motion": 0x48},
    "PVoice": {"channelKnob": 0x0C, "decoder": 0x10, "decoder.table": 0x38, "decoder.memin": 0x54,
               "resampler": 0x58, "envmixer": 0x8C, "offset": 0xD8},
    "ALLowPass": {"fcvec.fccoef": 0x08, "fstate": 0x28, "first": 0x2C},
    "ALMainBus": {"sourceCount": 0x14, "sources": 0x1C},
    "ALAuxBus": {"sourceCount": 0x14, "fx": 0x20},
    "ALSynConfig": {"dmaproc": 0x10, "fxType": 0x1C},
    "ALSynth": {"paramList": 0x2C, "mainBus": 0x30, "auxBus": 0x34, "outputFilter": 0x38,
                "numPVoices": 0x3C, "maxAuxBusses": 0x40, "outputRate": 0x44,
                "maxOutSamples": 0x48},
    "AudioManager": {"globals": 0x10, "globals.drvr.maxOutSamples": 0x58, "index": 0x5C},
}


def check_layouts():
    from check import compiler

    tool = compiler()
    file = "src/sound_driver.c"
    header = (ROOT / "src/audio/audio.h").read_text(encoding="utf-8")
    probe = '#include "audio/mixer.h"\n#include "audio/sound.h"\n#include "sound_task.h"\n'
    expected = {f"sizeof({t})": n for t, n in SIZES.items()}
    for t, members in OFFSETS.items():
        for member, offset in members.items():
            expected[f"(unsigned int)&((({t} *)0)->{member})"] = offset
    actual = measure(tool, file, probe, expected)
    for (name, want), got in zip(expected.items(), actual):
        if got != want:
            raise ValueError(f"{name} = {got:#x}, expected {want:#x}")

    # Reversing the buses leaves sizeof(ALSynth) unchanged. Reproduce the
    # former, inconsistent field order in a private header.
    lines = header.replace('"command.h"', '"audio/command.h"').splitlines()
    main, = [i for i, line in enumerate(lines) if "*mainBus;" in line]
    aux, = [i for i, line in enumerate(lines) if "*auxBus;" in line]
    lines[main], lines[aux] = lines[aux], lines[main]
    wrong = measure(tool, file, "\n".join(lines) + "\n" + probe, expected)
    changed = {name for name, a, b in zip(expected, actual, wrong) if a != b}
    if changed != {"(unsigned int)&(((ALSynth *)0)->mainBus)", "(unsigned int)&(((ALSynth *)0)->auxBus)"}:
        raise ValueError(f"unexpected effect of swapping audio buses: {changed}")
    print(f"IDO audio layouts passed ({len(SIZES)} sizes, {len(expected) - len(SIZES)} member offsets)")
    return 1
