#!/usr/bin/env python3
"""Tritopz skin: writes the Plugin Skins folder (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

  PEDAL  the pedal (six knobs, the clock key, two footswitches with lamps) and its deck: three waves bound to the voice
         depths and three Q-Link columns of four.
  MORE   envelopes, sync, swirl type, voicing, our extras, three columns of four.
  BENT   the circuit-bent board (tools/bent_board.py + tools/bent_spec.py), two Q-Link columns.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir> [--page more]]
MIT, (c) 2026 GreasyCratez.
"""
import argparse
import json
import math
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, button_data, knob_filmstrip_data, knob_overlay_data, menu_overlay_data, overlay_component)  # noqa: E402
import bent_board  # noqa: E402
import bent_spec  # noqa: E402
import face3d as F  # noqa: E402
import params as T  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402

CH = None
FONT_SEMI = F.SEMI
VALUE_COL = (244, 236, 232)
SS = 4
PARAMS = T.NAMES
P = {n: i for i, n in enumerate(PARAMS)}
CHOICES, BOOLS = T.CHOICES, T.BOOLS
DEMO, DEMO_TEXT = dict(T.DEFAULTS), dict(T.TEXTS)
DEMO2 = dict({"Mix": .8, "Rate": .8, "Detune": .7, "Left": 1.0, "Center": 0.0, "Right": .3, "On": 0, "Swirl": 1, "Sync": 1, "Voicing": 1,
              "Swirl Type": 1, "Retrigger": 1, "Kill Dry": 1, "Tails": 1, "Bend": 1})
DEMO2_TEXT = {"Mix": "Chorale 40", "Rate": "1/8", "Detune": "28.0 ct", "Left": "100", "Center": "Off", "Right": "30"}


def H(name):
    return "Parameter %d" % P[name]


def font(size):
    return ImageFont.truetype(FONT_SEMI, size)


def pill(size, pill_w, pill_h=34, text=None, track=.4):
    """A printed choice; the chosen one sits in a cream pill (the touch area round it stays finger size)."""
    def draw(w, on):
        ink = F.PILL_INK if on else F.BONE
        im = Image.new("RGBA", (w["w"] * SS, w["h"] * SS), (F.PILL if on else ink) + (0,))
        d = ImageDraw.Draw(im)
        cx, cy = im.width / 2, im.height / 2
        if on:
            d.rounded_rectangle([cx - pill_w * SS / 2, cy - pill_h * SS / 2, cx + pill_w * SS / 2, cy + pill_h * SS / 2], radius=7 * SS, fill=F.PILL + (255,))
        f = ImageFont.truetype(FONT_SEMI, int(size * SS))
        x = cx - stomp3d.text_width(FONT_SEMI, int(size * SS), text, track * SS) / 2
        for c in text:
            d.text((x, cy + size * SS * .35), c, font=f, fill=ink + (255,), anchor="ls")
            x += f.getlength(c) + track * SS
        return im.resize((w["w"], w["h"]), Image.LANCZOS)
    return draw


def wave_film(name, param, k):
    """One voice's wave in the little screen: its height follows the voice's depth."""
    a, b = CH.at(F.WAVE[0], F.WAVE[1]), CH.at(F.WAVE[0] + F.WAVE[2], F.WAVE[1] + F.WAVE[3])
    box = [int(round(a[0])), int(round(a[1])), int(round(b[0] - a[0])), int(round(b[1] - a[1]))]
    w, h = box[2:]
    frames, sc = 26, 3
    strip = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))
    for f in range(frames):
        v = f / (frames - 1)
        im = Image.new("RGBA", (w * sc, h * sc), F.VOICE_COL[k] + (0,))
        d = ImageDraw.Draw(im)
        amp = v * (h / 2 - 3) * sc
        pts = [(w * sc * i / 160, h * sc / 2 - amp * math.sin(math.tau * (2 * i / 160 - (k - 1) / 3))) for i in range(161)]
        d.line(pts, fill=F.VOICE_COL[k] + (255 if f else 90,), width=int(3.0 * sc), joint="curve")
        strip.paste(im.resize((w, h), Image.LANCZOS), (0, f * h))
    return dict(kind="film", name=name, param=param, box=box, strip="wave_%d.png" % k, frames=frames, film=strip)


def knob(wg, p, x, y, disc=None, label=None):
    wg.append(dict(kind="knob", param=p, cx=x + F.KX, cy=y, wx=x + F.VX, wy=y + 14, size=F.DECK_KNOB, style="deck", ww=F.WIN_W, wh=F.WIN_H,
                   label=label or p.upper(), label_at=(x + F.VX, y - 20), disc=disc))


def words(wg, p, c, r, names, size, widths, gap, cols=F.COLS):
    x, y, n = cols[c], F.ROWS[r], len(names)
    left = x - sum(widths) / 2
    for i, t in enumerate(names):
        w = widths[i]
        wg.append(dict(kind="legend", param=p, idx=i, n=n, x=left + sum(widths[:i]), y=y - 12, w=w, h=50, text=t, size=size, track=.4,
                       draw_img=pill(size, w - gap, text=t), img="%s_%d" % (p.lower().replace(" ", "_"), i)))
    wg[-1].update(label=p.upper(), label_at=(x, y - 28))


def key(wg, p, cx, cy, off, on, w=128, label=None, label_at=None, lit=(232, 180, 96), sizes=(21,)):
    d = dict(kind="button", param=p, cx=cx, cy=cy, w=w, h=48, sizes=list(sizes), text=off, text_on=on, lit=lit, ink=F.BONE, ink_on=F.PILL_INK,
             off="key_%s_off.png" % p.lower().replace(" ", "_"), on="key_%s_on.png" % p.lower().replace(" ", "_"), pad=10, pad_y=10, pure=1.0, glow=.55)
    if label:
        d.update(label=label, label_at=label_at)
    wg.append(d)


def face_widgets():
    wg = []
    for p, x, y in F.TOP:
        wg.append(dict(kind="knob", id="face " + p, param=p, cx=x, cy=y, wy=None, size=F.KNOB, style="case"))
    for p, col in (("On", (255, 48, 36)), ("Swirl", (70, 190, 255))):
        x, y = F.LEDS[p]
        wg.append(dict(kind="led", param=p, id="lamp " + p, cx=x, cy=y, r=9, strip="led_%s.png" % p.lower(), frames=2, glow_box=46,
                       colors=[col], off=(104, 58, 52) if p == "On" else (52, 70, 92)))
    for p, x in (("On", F.FOOT_X[0]), ("Swirl", F.FOOT_X[1])):
        wg.append(dict(kind="stomp", id="stomp " + p, param=p, cx=x, cy=F.FOOT_Y, size=F.FOOT_D))
    key(wg, "Sync", F.SYNC[0], F.SYNC[1], "FREE", "SYNC", w=72)
    wg[-1]["id"] = "face sync key"

    for c, col in enumerate(T.COLUMNS):
        for r, p in enumerate(col):
            x = F.COLS[c]
            if p == "Swirl":
                key(wg, "Swirl", x, F.ROWS[r] + 18, "OFF", "ON", label="SWIRL", label_at=(x, F.ROWS[r] - 20))
            else:
                knob(wg, p, x, F.ROWS[r])
    return wg


def more_widgets():
    wg = []
    x0, x1, x2 = F.MORE_COLS
    knob(wg, "Mix Env", x0, F.ROWS[0])
    knob(wg, "Rate Env", x0, F.ROWS[1])
    words(wg, "Sync", 0, 2, ("FREE", "SYNC"), 20.5, (92, 92), 10, cols=F.MORE_COLS)
    words(wg, "Swirl Type", 0, 3, ("PHASE", "SHIFT"), 20.5, (92, 92), 10, cols=F.MORE_COLS)
    words(wg, "Voicing", 1, 0, ("GEN", "SYNTH", "GTR", "BASS"), 18, (70, 82, 62, 70), 6, cols=F.MORE_COLS)
    for r, p in ((1, "Low Keep"), (2, "Grit"), (3, "Width")):
        knob(wg, p, x1, F.ROWS[r])
    for r, p in enumerate(T.MORE[2]):
        key(wg, p, x2, F.ROWS[r] + 13, "OFF", "ON", label=p.upper(), label_at=(x2, F.ROWS[r] - 28))
        wg[-1].update(pad_y=28)                     # the touch box reaches its printed name
    for w in wg:
        w.setdefault("id", "more %s %s" % (w["param"], w.get("idx", "")))
    return wg


def extra_widgets():
    return [wave_film("wave %s" % p, p, k) for k, p in enumerate(("Left", "Center", "Right"))]


R = "%d %d %d %d"
BGC = "ff5e4330"                                       # the desk's brown, so a late picture never flashes grey


def film_image(image, frames):
    return obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image), ("numFrames", frames), ("handleName", "Data"))


def page_children(face, extra):
    children = []
    for w in extra:
        if w["kind"] == "film":
            children.append(entry(w["name"], "Image", film_image(w["strip"], w["frames"]), R % tuple(w["box"]), "No", "Hide", "Always", remap=[("Data", H(w["param"]))]))
    order = {"led": 0, "lever": 1, "knob": 1, "legend": 2, "button": 3, "stomp": 4}
    for w in sorted(face, key=lambda w_: order[w_["kind"]]):
        remap = [("Data", H(w["param"]))]
        if w["kind"] == "legend":
            children.append(entry("%s %d" % (w.get("id", w["param"]), w["idx"]), "Button", button_data(w["img"] + "_on.png", w["img"] + "_off.png", w["idx"], w["n"]),
                                  R % (w["x"], w["y"], w["w"], w["h"]), "No", "Hide", "Always", remap=remap))
        elif w["kind"] == "lever":
            children.append(entry(w["param"] + " toggle", "Image", film_image(w["strip"], w["frames"]), R % tuple(w["box"]), "No", "Hide", "Always", remap=remap))
        else:
            children.append(skin.entry_for(w, H, remap))
    return children


def rects_of(face, columns, chassis):
    parts = [w for w in face if w.get("label") or w["kind"] == "legend" or (w["kind"] == "knob" and w["style"] == "deck")
             or (w["kind"] == "button" and not str(w.get("id", "")).startswith("face"))]
    return [skin.qrect(parts, c, pad=2, ch=chassis) for c in columns]


def build_tui(face, extra, more, chm, cell_defs):
    defs = list(cell_defs.items())
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC)))
    defs.append(("menu overlay", overlay_component("MenuOverlay", menu_overlay_data(), BGC)))
    children = page_children(face, extra)
    mchildren = page_children(more, [])
    rects = rects_of(face, T.COLUMNS, CH)
    mrects = rects_of(more, T.MORE, chm)

    def tab(name, i, kids, bg, q):
        return obj(("version", 1), ("tabName", name), ("fnKeyIndex", i), ("fnKeySubIndex", 0),
                   ("componentDefinition", component_definition([], kids, BGC, bg_image=bg)), ("qlinkBoundsData", q))
    tabs = [tab("PEDAL", 0, children, "bg_pedal.png", rects), tab("MORE", 1, mchildren, "bg_more.png", mrects)]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(tab("BENT", 2, bchildren, "bg_bent.png", brects))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    for what, got in (("definition", [k for k, _ in defs]), ("control", [dict(dict(c)["componentData"])["name"] for c in children + mchildren + bchildren])):
        twice = sorted({n for n in got if got.count(n) > 1})
        if twice:
            sys.exit("make_skin: %s name used twice: %s" % (what, ", ".join(twice)))
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))
    return obj(("pageData", page)), rects, mrects


def build_qlinks():
    def qmap(cols):
        m = {}
        for c, params in enumerate(cols):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    entries = [obj(("Tab", i + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(c)))
               for i, c in enumerate((T.COLUMNS, T.MORE, bent_spec.qlink_columns(bent_spec.SPEC)))]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))), ("Program Mode Q-Links", qmap(T.COLUMNS)))


def render_preview(bg, face, extra, assets, rects=(), demo=None, texts=None):
    norm = lambda p: float((demo or {}).get(p, DEMO.get(p, 0)))  # noqa: E731
    text = {**DEMO_TEXT, **(texts or {})}
    im = bg.convert("RGBA")
    for w in extra:
        if w["kind"] == "film":
            im.alpha_composite(stomp3d.frame(assets[w["strip"]], int(round(norm(w["param"]) * (w["frames"] - 1))), w["frames"]), tuple(w["box"][:2]))
    for w in face:
        if w["kind"] == "legend":
            on = int(round(norm(w["param"]) * (w["n"] - 1))) == w["idx"]
            im.alpha_composite(assets[w["img"] + ("_on.png" if on else "_off.png")], (w["x"], w["y"]))
        else:
            skin.preview(im, w, assets, norm, text.get(w["param"], ""), font(21), VALUE_COL)
    for q in rects:
        x, y, w_, h = map(int, q.split())
        ImageDraw.Draw(im).rounded_rectangle([x, y, x + w_, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene")
    ap.add_argument("--page")
    a = ap.parse_args()
    if a.scene:
        widgets = more_widgets() if a.page == "more" else face_widgets()
        build = F.build_more if a.page == "more" else F.build
        build([{k: v for k, v in w.items() if k != "draw_img"} for w in widgets]).export(a.scene)
        return
    global CH
    CH = stomp3d.Chassis(os.path.join(HERE, "chassis"))
    chm = stomp3d.Chassis(os.path.join(HERE, "chassis_more"))
    face = skin.place(CH, face_widgets())
    more = skin.place(chm, more_widgets())
    extra = extra_widgets()
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    line = dict(color=(246, 248, 246), edge=(2, 4, 4, 150), bar=True)
    pointers = {"case": dict(line, width=4.2, r0=.14), "deck": dict(line, width=4.4, r0=.14)}
    skin.save_parts(CH, face, save, pointers, FONT_SEMI)
    # the second page's parts: same names would overwrite the first page's, so they get their own
    for w in more:
        if w["kind"] == "knob":
            w["strip"] = "m_" + w["strip"]
        if w["kind"] == "button":
            w["on"], w["off"] = "m_" + w["on"], "m_" + w["off"]
    skin.save_parts(chm, more, save, pointers, FONT_SEMI)
    for w in extra:
        if "film" in w:
            save(w["strip"], w["film"])
    bg, bgm = CH.background(), chm.background()
    bg.convert("RGB").save(os.path.join(a.out, "bg_pedal.png"), optimize=True)
    bgm.convert("RGB").save(os.path.join(a.out, "bg_more.png"), optimize=True)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    cells = dict(skin.defs([w for w in face if w["kind"] != "lever"], VALUE_COL, height=25.0))
    cells.update(skin.defs(more, VALUE_COL, height=25.0))
    tui, rects, mrects = build_tui(face, extra, more, chm, cells)
    for name, data in (("TUI.json", tui), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")

    if a.preview:
        if os.path.isdir(a.preview):
            shutil.rmtree(a.preview)
        os.makedirs(a.preview)
        bent = bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO)
        for name, im in (("PEDAL (clean)", render_preview(bg, face, extra, assets)), ("PEDAL (Q-Links)", render_preview(bg, face, extra, assets, rects)),
                         ("PEDAL (held, bypassed)", render_preview(bg, face, extra, assets, (), DEMO2, DEMO2_TEXT)),
                         ("MORE", render_preview(bgm, more, [], assets)), ("MORE (Q-Links)", render_preview(bgm, more, [], assets, mrects)), ("BENT", bent)):
            im.convert("RGB").save(os.path.join(a.preview, "Tritopz - %s.png" % name))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
