"""art.py - the print on Tritopz, drawn from code: our own three-horned dinosaur in line, and three waves a third of a
turn apart. Flat page pixels. MIT, (c) 2026 GreasyCratez."""
import math


def curve(p, n=24):
    """A cubic Bezier chain (start, then c1, c2, end per piece) as points."""
    out = [p[0]]
    for k in range(0, len(p) - 3, 3):
        a, b, c, d = p[k:k + 4]
        for i in range(1, n + 1):
            t = i / n
            u = 1 - t
            out.append(tuple(u ** 3 * a[j] + 3 * u * u * t * b[j] + 3 * u * t * t * c[j] + t ** 3 * d[j] for j in (0, 1)))
    return out


def dino(d, x, y, s, ink, width=2.6):
    """Our three-horned friend, side view, head to the left. Box about 200 x 104 at s = 1; x, y = top left."""
    P = lambda pts: [(x + u * s, y + v * s) for u, v in pts]  # noqa: E731
    w = max(1, int(round(width * s)))
    line = lambda pts, wd=w: d.line(P(pts), fill=ink, width=wd, joint="curve")  # noqa: E731
    # back, rump and tail
    line(curve([(66, 30), (88, 6), (132, 8), (152, 34), (166, 50), (182, 58), (199, 54), (186, 68), (168, 70), (154, 66)]))
    # belly and legs
    for leg in ((76, 82), (94, 84), (128, 84), (146, 80)):
        a, top = leg
        line(curve([(a - 6, top - 10), (a - 8, top), (a - 9, 94), (a - 8, 102), (a - 3, 104), (a + 5, 104), (a + 8, 101), (a + 7, 92), (a + 5, 86), (a + 7, top - 8)]))
    line(curve([(101, 76), (108, 80), (114, 80), (121, 76)]))
    line(curve([(154, 66), (153, 70), (152, 74), (150, 76)]))
    # the frill, with its little knobs
    line(curve([(42, 40), (38, 8), (62, -2), (74, 14), (84, 30), (78, 52), (64, 58)]))
    for u, v in ((45, 17), (56, 7), (69, 10), (76, 23), (79, 37)):
        d.ellipse([x + (u - 2.4) * s, y + (v - 2.4) * s, x + (u + 2.4) * s, y + (v + 2.4) * s], fill=ink)
    # head, beak and jaw
    line(curve([(42, 40), (30, 44), (16, 54), (8, 66), (4, 73), (8, 76), (15, 72), (22, 80), (38, 82), (52, 74), (58, 70), (62, 64), (64, 58)]))
    line(curve([(15, 72), (22, 71), (28, 68), (33, 70)]), max(1, int(w * .8)))
    line(curve([(52, 74), (60, 80), (66, 82), (70, 80)]))
    # two brow horns and the nose horn
    line(curve([(36, 44), (26, 30), (16, 24), (3, 22), (14, 33), (22, 42), (27, 50)]))
    line(curve([(48, 41), (44, 26), (36, 17), (25, 12), (32, 23), (37, 32), (39, 43)]))
    line([(17, 54), (11, 42), (24, 49)])
    d.ellipse([x + 36 * s, y + 50 * s, x + 41 * s, y + 55 * s], fill=ink)


def waves(d, x, y, w, h, cols, width=2.0, cycles=1.5):
    """Three sines a third of a turn apart."""
    for k, col in enumerate(cols):
        pts = [(x + w * i / 120, y + h / 2 - h / 2 * math.sin(math.tau * (cycles * i / 120 + k / 3))) for i in range(121)]
        d.line(pts, fill=col, width=max(1, int(round(width))), joint="curve")
