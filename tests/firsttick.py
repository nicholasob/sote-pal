"""Controller and timing scenarios after loading the synthetic level."""
from dataclasses import dataclass
import struct

import bootlevel as level
import firstdraw
import mainpad

# Additional functions needed after returning from the level loader.
ROUTINES = {
    # Sound request, periodic scheduler, tick time, SI input, menu and reset.
    0x80007008, 0x80013320, 0x80013424, 0x800192D0, 0x800C08C0, 0x80019998,
    0x800145D4, 0x800147C4, 0x800C0F90, 0x800C1014, 0x800B98DC, 0x800BADCC,
    # Actor passes and the installed Dfob callbacks.
    0x80026150, 0x800262FC, 0x8002640C, 0x800265E4, 0x8005B3B4, 0x8005B408, 0x8005B488,
    # View, area selection, floor and ground.
    0x8000A370, 0x8000CC84, 0x8000CD84, 0x8000C820, 0x8000C7F8, 0x8000C570,
    0x8000C454, 0x8000BDD4, 0x80003E40, 0x800BB588, 0x800BDE98, 0x800BC55C,
    # Pose and matrix operations.
    0x8001187C, 0x800115DC, 0x80011810, 0x800105F8, 0x80010B54, 0x800108D8,
    0x80011378, 0x8000F3C8, 0x8000F0A4, 0x8000EA00, 0x8000EA60, 0x8000EC58,
    0x800BE510,
}
CLOCK_RETURN = 0x800194F0
AUDIO_REQUEST = 0x80006198
FREQUENCY = 62_500_000 * 3 // 4
RETRY_TIME = 0x5F5B
INPUT = 0x80114668
MENU = 0x800D3ED4


@dataclass(frozen=True)
class Case:
    scenario: int
    compressed: bool
    present: int
    selected: int
    elapsed: int
    fifo_full: bool
    stop: int
    color: bool = False
    together: bool = False
    scene: bool = False
    third: bool = True
    frames: int = 1
    delayed: bool = False
    audio: str = ""

    @property
    def audio_first(self):
        return self.audio in ("idle", "partial")

    @property
    def pads(self):
        return mainpad.SCENARIOS[self.scenario]


# Advance Count by 6,250 ticks after the frame clock resets. If the AI
# FIFO is full, the scheduler defers the request and finishes the first
# iteration. With a fixed Count, equality also defers it without an AI read.
CASES = (
    Case(0, True, 5, 0, 6250, False, AUDIO_REQUEST),
    Case(3, False, 4, 2, 6250, True, firstdraw.SCENE),
    Case(4, True, 0, -1, 0, False, firstdraw.SCENE, color=True, together=True),
    Case(0, True, 5, 0, 6250, True, firstdraw.AFTER_SWAP, together=True, third=False, frames=3),
    Case(2, False, 9, 0, 0, False, firstdraw.AFTER_SWAP, scene=True, frames=3, delayed=True),
)


# Connected controller, once per tick. The first press moves right, the
# next keeps X down and introduces a new Y edge. Releasing clears both.
PADS = ((0, 0, 0), (0x8000, 40, -25), (0x4000, 50, -50), (0, 0, 0))
MENU_STATE = (
    (0, 0, 0, 0, 0.02, 0.02),
    (1, 0, 1, 0, 0.04, 0.02),
    (0, 1, 1, 1, 0.06, 0.04),
    (0, 0, 0, 0, 0.02, 0.02),
)
POST_INPUT = 0x80019518


def verify_pad(tick, verify):
    mask, x, y = PADS[tick - 1]
    buttons = [(mask >> i) & 1 for i in range(16)]
    verify(0x80114634, struct.pack(">H", mask))
    verify(INPUT, struct.pack(">hh16BI", x, y, *buttons, mask))
    verify(MENU, struct.pack(">2h2i2f", *MENU_STATE[tick - 1]))


def verify_tick(test, fixture, verify, starts, counter, ai_reads):
    """Check observable state just before audio dispatch or the first draw."""
    before_draw = test.stop == AUDIO_REQUEST or test.audio_first
    expected = 1 if before_draw else 2
    if starts != expected or ai_reads != int(test.elapsed > 0):
        raise ValueError(f"{starts} loop entries and {ai_reads} AI reads")
    before = counter * 1_000_000 // FREQUENCY
    now = (counter + test.elapsed) * 1_000_000 // FREQUENCY
    retry = before + (RETRY_TIME if test.fifo_full else 0)
    previous = before if before_draw else now
    verify(0x800D3EB0, struct.pack(">3Q", now, previous, retry))
    verify(0x800E7F98, bytes(4))
    verify(0x80190080, struct.pack(">i", 1))
    verify(0x80190068, struct.pack(">d", 0.02))
    verify(0x800D5BAC, struct.pack(">i", int(not (test.present & 1))))
    if before_draw:
        return

    # The camera uses a distinct pose. The prop's late update and draw
    # propagate its translation to the matrix and then the model node.
    verify(0x800D138C, struct.pack(">i", 1))
    verify(level.NODE_STATE + 0xCEC, struct.pack(">i", -1))
    verify(level.NODE_STATE + 0xCD0, struct.pack(">3f", 10, 20, 30))
    verify(fixture["props"][0] + 0x50, struct.pack(">3f", 3, 4, 5))
    verify(fixture["node"] + 2, struct.pack(">H", 0xFF37))
    verify(fixture["node"] + 0x38, struct.pack(">3f", 3, 4, 5))

    # When port zero was absent at boot the first menu pass clears
    # the inputs, even if a different port or the fallback supplied them.
    verify(MENU, struct.pack(">2h2i2f", *MENU_STATE[0]))
    if test.selected >= 0:
        verify(INPUT, struct.pack(">2h", 40, -25))
        verify(INPUT + 0x14, struct.pack(">I", 0x8000))
    else:
        # The second poll restores right and up, with C-left now off.
        verify(INPUT, struct.pack(">2h16BI", 0, 0, *(int(i in (8, 11)) for i in range(16)), 0))
