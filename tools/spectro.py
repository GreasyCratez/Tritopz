#!/usr/bin/env python3
"""Spectrograms of build/demos/*.wav in one sheet (build/demos/spectro.png), with a few numbers for each."""
import glob
import json
import os
import wave

import numpy as np
from PIL import Image, ImageDraw

D = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "demos")


def load(p):
    with wave.open(p) as w:
        x = np.frombuffer(w.readframes(w.getnframes()), np.int16).astype("float32").reshape(-1, 2) / 32768
    return x


def spec(x, W=420, H=150):
    n = 2048
    hop = max(1, (len(x) - n) // W)
    win = np.hanning(n)
    cols = []
    edges = np.geomspace(40, 20000, H + 1) * n / 44100
    for i in range(W):
        m = np.abs(np.fft.rfft(x[i * hop:i * hop + n] * win)) / (n / 4)
        cols.append([20 * np.log10(m[int(a):max(int(a) + 1, int(b))].max() + 1e-6) for a, b in zip(edges[:-1], edges[1:])])
    a = np.clip((np.array(cols).T[::-1] + 90) / 80, 0, 1)
    rgb = np.stack([a ** .8 * 255, a ** 2 * 230, np.sqrt(a) * 120 * (1 - a) + a ** 4 * 255], -1)
    return Image.fromarray(rgb.astype("uint8"))


files = sorted(glob.glob(os.path.join(D, "*.wav")))
for f in files:
    x = load(f)
    m = x.mean(1)
    s = np.abs(np.fft.rfft(m)) ** 2
    fr = np.fft.rfftfreq(len(m), 1 / 44100)
    print("%-16s rms %6.1f dB  peak %.2f  centroid %5.0f Hz  over 8 kHz %5.1f dB  L/R corr %.2f" % (
        os.path.basename(f), 10 * np.log10(np.mean(m ** 2) + 1e-12), np.abs(x).max(), (fr * s).sum() / s.sum(),
        10 * np.log10(s[fr > 8000].sum() / s.sum() + 1e-12), np.corrcoef(x[:, 0], x[:, 1])[0, 1]))
names = json.load(open(os.path.join(D, "..", "params.json")))["programs"]
names = [n if isinstance(n, str) else n["name"] for n in names]


def sheet(name, cols):
    im = Image.new("RGB", (len(cols) * 424, 4 * 168), (30, 30, 30))
    d = ImageDraw.Draw(im)
    for r, src in enumerate(["drums", "808", "chord", "bass"]):
        for c, k in enumerate(cols):
            key = "dry" if k is None else str(names.index(k))
            im.paste(spec(load(os.path.join(D, "%s_%s.wav" % (src, key))).mean(1)), (c * 424, r * 168 + 16))
            d.text((c * 424 + 4, r * 168 + 3), "%s / %s" % (src, k or "dry"), fill=(255, 255, 255))
    im.save(os.path.join(D, name))


sheet("spectro.png", [None, names[0], names[1], names[3]])
sheet("spectro_more.png", [None, "Big Chorale", "Fat Detune", "Jet Under Glass", "Swirl Pool"])
