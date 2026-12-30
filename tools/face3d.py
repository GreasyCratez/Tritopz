"""Tritopz's PEDAL and MORE pages as stomp3d scenes, in flat page positions: a cycad-green pedal printed in cream and its
darker deck. make_skin.py --scene exports them, tools/stomp3d/bake.py bakes tools/chassis/ (and chassis_more/).
The pedal's layout (six knobs in two rows, the second shifted right, a small key at the top right, two footswitches with
their lamps) follows the pedal it is a study of; lettering, dinosaur and waves are our own.
MIT, (c) 2026 GreasyCratez.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import art      # noqa: E402
import gc_mark  # noqa: E402
import skin     # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
BOLD = os.path.join(HERE, "fonts", "TitilliumWeb-Bold.ttf")

GREEN, CREAM, DECK_COL = (70, 96, 72), (238, 230, 204), (40, 56, 45)
SAND, BONE, RULE = (206, 220, 180), (242, 238, 222), (100, 128, 100)
VOICE_COL = ((238, 178, 96), (238, 232, 206), (126, 196, 196))      # left, centre, right
GLASS = (8, 12, 9)
PILL, PILL_INK = (238, 230, 204), (22, 36, 26)

PEDAL = (22, 40, 508, 548)
ROW1, ROW2 = 111, 243
TOP = (("Mix", 119, ROW1), ("Rate", 246, ROW1), ("Detune", 373, ROW1), ("Left", 179, ROW2), ("Center", 306, ROW2), ("Right", 439, ROW2))
SYNC = (461, 111)
FOOT_X, FOOT_Y, FOOT_D, LED_Y = (124, 428), 506, 66, 405
LEDS = dict(On=(124, LED_Y), Swirl=(428, LED_Y))
KNOB = 60

DECK = (546, 14, 716, 600)
COLS = (662, 898, 1134)
RULES = (780, 1016)
MORE_COLS, MORE_RULES = (262, 640, 1018), (451, 829)
ROWS = (215, 321, 427, 533)
HEAD_Y = 150
DECK_KNOB = 54
KX, VX = -56, 40
WIN_W, WIN_H = 106, 29
DIAL = (566, 30, 676, 92)
WAVE = (712, 40, 500, 72)                    # where the three waves live


def styles():
    black = dict(shape="dome", skirt=(20, 21, 20), cap_color=(24, 25, 24), rough=.46, coat=.18, flutes=36)
    return {"case": dict(black, cap=.76, height=.27), "deck": dict(black, cap=.78, height=.24)}


def _pedal(sc):
    pr = sc.print
    d = pr.d
    clean = dict(track=1.0, bold=.2)
    for name, x, y in TOP:
        d.ellipse([x - 40, y - 40, x + 40, y + 40], outline=CREAM + (110,), width=2)
        pr.text((x, y + 55), name.upper(), SEMI, 21, CREAM, **clean)
    pr.text((SYNC[0], SYNC[1] + 45), "CLOCK", SEMI, 18, CREAM, **clean)
    # the wordmark between the two lamps, three waves under it
    pr.text((276, 366), "TRITOPZ", BOLD, 50, CREAM, track=2.4, wide=True)
    art.waves(d, 176, 398, 200, 24, [VOICE_COL[0] + (255,), VOICE_COL[1] + (255,), VOICE_COL[2] + (255,)], 2.4)
    art.dino(d, 180, 436, .96, CREAM + (255,), 2.7)
    # a little clock of the three phases where the original keeps its preset lamps
    cx, cy = 76, 250
    d.ellipse([cx - 24, cy - 24, cx + 24, cy + 24], outline=CREAM + (170,), width=2)
    for k, (dx, dy) in enumerate(((-20.8, 12), (0, -24), (20.8, 12))):
        d.line([(cx, cy), (cx + dx, cy + dy)], fill=CREAM + (120,), width=1)
        d.ellipse([cx + dx - 6, cy + dy - 6, cx + dx + 6, cy + dy + 6], fill=VOICE_COL[k] + (255,))
    pr.text((cx, cy + 46), "3 x 120\u00b0", SEMI, 18, CREAM, track=.4, bold=.2)
    for t, x in (("ON / OFF", FOOT_X[0]), ("SWIRL", FOOT_X[1])):
        pr.text((x, 564), t, SEMI, 20, CREAM, **clean)
    pr.mark(gc_mark, 276, 566, 76, CREAM)


def _dial(sc):
    pr = sc.print
    d = pr.d
    x, y, w, h = DIAL
    d.rounded_rectangle([x, y, x + w, y + h], radius=9, fill=GLASS + (255,))
    d.line([(WAVE[0], y + h / 2), (WAVE[0] + WAVE[2], y + h / 2)], fill=(52, 70, 56, 255), width=1)
    for k, t in enumerate(("LEFT", "CENTER", "RIGHT")):
        pr.text((640, 52 + 24 * k), t, SEMI, 18, VOICE_COL[k], track=1.4)


def _deck(sc, widgets, heads, rules=RULES, cols=COLS):
    pr = sc.print
    for x, t in zip(cols, heads):
        pr.text((x, HEAD_Y), t, BOLD, 20, SAND, track=2.6)
    for x in rules:
        pr.d.line([(x, HEAD_Y - 8), (x, 592)], fill=RULE, width=1.2)
    for c in widgets:
        if c.get("label"):
            pr.text(c["label_at"], c["label"], BOLD, 19, BONE, track=.8)


def _scene(slabs, widgets):
    return stomp3d.Scene(slabs=slabs, styles=styles(), camera=dict(zoom=.985, sy=-.010))


def build(widgets):
    sc = _scene([dict(id="pedal", rect=list(PEDAL), height=.92, radius=20, color=GREEN, finish="powder", bevel=.07, collars=()),
                 dict(id="deck", rect=list(DECK), height=.40, radius=16, color=DECK_COL, finish="powder", bevel=.07)], widgets)
    _pedal(sc)
    _deck(sc, widgets, ("CHORUS", "VOICES", "DETUNE"))
    _dial(sc)
    x, y, w, h = DIAL
    sc.screen(x + w / 2, y + h / 2, w, h, (92, 96, 90), bezel=5, height=.05, metal=.8, rough=.35, radius=9)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=(104, 132, 106), key=(46, 66, 52))
    return sc


def build_more(widgets):
    sc = _scene([dict(id="more", rect=[24, 22, 1232, 590], height=.40, radius=18, color=DECK_COL, finish="powder", bevel=.07)], widgets)
    pr = sc.print
    pr.text((150, 66), "TRITOPZ", BOLD, 40, BONE, track=2.4, wide=True)
    art.waves(pr.d, 290, 46, 700, 40, [VOICE_COL[0] + (255,), VOICE_COL[1] + (255,), VOICE_COL[2] + (255,)], 2.0, cycles=4)
    art.dino(pr.d, 1020, 36, .66, BONE + (255,), 2.6)
    pr.mark(gc_mark, 1196, 66, 78, BONE)
    _deck(sc, widgets, ("MOVES", "VOICE", "SWITCHES"), rules=MORE_RULES, cols=MORE_COLS)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=(104, 132, 106), key=(46, 66, 52))
    return sc
