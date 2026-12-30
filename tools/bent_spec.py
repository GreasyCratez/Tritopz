"""bent_spec.py - Tritopz's BENT page: what goes on its board (drawn by tools/bent_board.py, the family's shared board;
this file only says what is on this plugin's board).

The board is the chorus's workings: three bucket lines, their clock chips and the detuner. The bends:
  STUCK CLK  the left clock sticks and steps           COLLAPSE  the three phases fall together
  LEAK       the buckets leak: steps and clock whine   SLIP      the detuner slips off its pitch
  LOCK       the swirl locks up and rings              COMPANDER the compander no longer undoes itself
  FEED       each line feeds the next                  BEND      the toggle that switches all of it in
Cycad (dark sage green) solder mask, cream print, a three-horned dinosaur in the copper, REV GC-192.

Q-Links in COLUMNS; bent_board.py stays byte-identical to the family's master (layout registered at run time).
MIT, (c) 2026 GreasyCratez.
"""
import math

from PIL import Image, ImageDraw

import bent_board as bb

bb.MASKS["cycad"] = dict(sub=(14, 30, 24), pour=(44, 74, 58), hi=(56, 90, 70), hi2=(82, 118, 92), hatch=(78, 114, 88),
                         panel=(9, 20, 15), line=(232, 224, 198), dim=(196, 204, 176), edge=(6, 18, 12), bevel=(70, 108, 82))

_mascot = bb.mascot_mask


def _mascot_mask(kind, x, y, s=1.0):
    if kind != "triceratops":
        return _mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    at = lambda px, py: (bb.P(x + px * s), bb.P(y + py * s))  # noqa: E731
    oval = lambda cx, cy, rx, ry, fill=255: d.ellipse([at(cx - rx, cy - ry), at(cx + rx, cy + ry)], fill=fill)  # noqa: E731
    poly = lambda pts, fill=255: d.polygon([at(*p) for p in pts], fill=fill)  # noqa: E731
    oval(112, 62, 54, 40)                                                        # body
    poly([(140, 34), (176, 60), (212, 56), (188, 78), (150, 88)])                # tail
    for lx in (76, 100, 126, 148):
        d.rounded_rectangle([at(lx - 9, 82), at(lx + 9, 128)], radius=bb.P(5 * s), fill=255)
    oval(56, 46, 34, 40)                                                         # frill
    for px, py in ((34, 18), (50, 7), (68, 9), (82, 22), (89, 40)):
        oval(px, py, 6, 6)
    poly([(48, 40), (22, 54), (2, 82), (8, 90), (20, 84), (38, 94), (60, 84), (68, 62)])   # head
    poly([(40, 46), (22, 24), (0, 16), (24, 48)])                                # brow horns
    poly([(54, 40), (46, 16), (26, 2), (40, 44)])
    poly([(18, 62), (8, 44), (30, 56)])                                          # nose horn
    d.arc([at(30, 14), at(80, 74)], 250, 60, fill=0, width=int(bb.P(4)))
    oval(36, 62, 5, 5, 0)
    return m, [], []


bb.mascot_mask = _mascot_mask

# ---- the two-column layout -----------------------------------------------------------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    """row 0 = the left column (spec "top"), row 1 = the right column (spec "bottom"); col = place, top to bottom."""
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":                                  # the shared board's 40 px segments: finger size
            wd.update(y=wd["y"] - 4, h=48)
    return out


bb.control_layout = _control_layout
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    """The two Q-Link banks as columns, top to bottom (parameter names)."""
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -----------------------------------------------------------------------------------------------------
def parts(d, lyr):
    _ = lyr
    d.rounded_rectangle([bb.P(486), bb.P(556), bb.P(954), bb.P(587)], radius=bb.P(10), fill=(9, 20, 15, 255))   # a dark plate under the white rev line
    for i, (x, t) in enumerate(((482, "L"), (602, "C"), (722, "R"))):               # three bucket lines
        bb.dip(d, x + 30, 116, 8, 78, 40, ("BBD", t), socket=False, print_size=13)
    for xy, t in (((640, 162), "THREE LINES, 120 APART"), ((452, 74), "clock sticks"), ((494, 512), "leaks!"), ((800, 512), "slips"), ((862, 290), "locked")):
        bb.silk_text(d, xy, t, 17, fill=(236, 230, 206, 255), bold=True, anchor="mm")
    for k in range(3):                                                             # three waves in silk
        pts = [(450 + 2 * i, 206 + 15 * math.sin(math.tau * (i / 80 + k / 3))) for i in range(181)]
        d.line([(bb.P(a), bb.P(b)) for a, b in pts], fill=((238, 178, 96), (238, 232, 206), (126, 196, 196))[k] + (255,), width=bb.PW(2))
    bb.dip(d, 494, 470, 8, 80, 34, ("COMP",), socket=False, print_size=13)
    bb.dip(d, 800, 470, 8, 80, 34, ("DETUNE",), socket=False, print_size=13)
    bb.trimpot(d, 806, 260, 28, 65)
    bb.ceramic(d, 472, 300, 13, "1n")
    bb.glass_diode(d, 470, 380, (206, 110, 44), (30, 30, 30))
    bb.film_box(d, 788, 350, 50, 26, "FEED")


SPEC = dict(
    mask="cycad",
    title="TRITOPZ",
    rev="REV GC-192",
    mascot=("triceratops", 556, 262, 1.0),
    seed=192,
    top=[
        dict(kind="knob", param="Stuck Clk", name="Stuck Clk", pad_dx=LPAD, to=(440, 470), path=[lpad(0), (384, lpad(0)[1]), (384, 450), (404, 470), (452, 470)]),
        dict(kind="knob", param="Collapse", name="Collapse", pad_dx=LPAD, to=(473, 116), path=[lpad(1), (366, lpad(1)[1]), (366, 132), (382, 116), (473, 116)]),
        dict(kind="knob", param="Leak", name="Leak", pad_dx=LPAD, to=(459, 300), path=[lpad(2), (366, lpad(2)[1]), (402, 300), (459, 300)]),
        dict(kind="knob", param="Slip", name="Slip", pad_dx=LPAD, to=(452, 380), path=[lpad(3), (366, lpad(3)[1]), (400, 380), (452, 380)]),
    ],
    bottom=[
        dict(kind="knob", param="Lock", name="Lock", pad_dx=RPAD, to=(806, 246), path=[rpad(0), (906, rpad(0)[1]), (906, 230), (890, 246), (806, 246)]),
        dict(kind="knob", param="Compander", name="Compander", pad_dx=RPAD, to=(838, 470), path=[rpad(1), (936, rpad(1)[1]), (936, 454), (920, 470), (838, 470)]),
        dict(kind="knob", param="Feed", name="Feed", pad_dx=RPAD, to=(813, 350), path=[rpad(2), (920, rpad(2)[1]), (890, 350), (813, 350)]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(554, 116), (590, 116)], [(674, 116), (710, 116)],
        [(534, 470), (760, 470)],
        [(486, 300), (540, 300), (560, 320)],
        [(792, 260), (760, 260), (730, 290)],
        [(762, 350), (720, 350)],
    ],
    vias=[(560, 320), (730, 290)],
    parts=parts,
    tape=[],
    wires=[((494, 500), (620, 540), (720, 420), (788, 366), (170, 80, 40))],
    leads=[],
    glue=[],
    kapton=[],
    sticker=(706, 50, 5),
    notes=[],
    arrows=[],
    skulls=[(650, 514, 11)],
    stars=[(560, 52), (930, 560)],
    tag=(744, 512),
    legend=(574, 566),
)

PRODUCT = "Tritopz"
TABS = ["PEDAL", "MORE", "BENT"]
ACTIVE = 2
DEMO = {"Stuck Clk": (0.35, "35 %"), "Collapse": (0.5, "50 %"), "Leak": (0.15, "15 %"), "Slip": (0.0, "0 %"),
        "Lock": (0.6, "60 %"), "Compander": (0.45, "45 %"), "Feed": (0.2, "20 %"), "Bend": (1, "")}
