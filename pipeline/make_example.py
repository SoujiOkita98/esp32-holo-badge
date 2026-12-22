#!/usr/bin/env python3
"""Draw the example art: a cat in a beret holding a star. Everything is code, so it is free to use.

  python3 pipeline/make_example.py art/example
"""
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd
from art import PARTS

K = 1440
art = np.zeros((K, K, 4), np.float32)
parts = np.zeros((K, K, 3), np.uint8)


def shape(kind, xy, **kw):
    """A smooth mask. Coordinates run from -1 to 1, y down."""
    im = Image.new("L", (K * 2, K * 2)); d = ImageDraw.Draw(im); s = lambda v: (v + 1) * K
    pts = [(s(x), s(y)) for x, y in xy]
    if kind == "blob":                                          # a closed curve through the points
        t = np.linspace(0, len(pts), 400, endpoint=False); i = t.astype(int); f = t - i; P = np.array(pts); n = len(P)
        a, b, c, e = (P[(i + k) % n] for k in (-1, 0, 1, 2)); f = f[:, None]
        q = .5 * (2 * b + (c - a) * f + (2 * a - 5 * b + 4 * c - e) * f ** 2 + (3 * b - a - 3 * c + e) * f ** 3)
        d.polygon([tuple(v) for v in q], fill=255)
    elif kind == "poly": d.polygon(pts, fill=255)
    elif kind == "oval": d.ellipse([*pts[0], *pts[1]], fill=255)
    elif kind == "arc": d.arc([*pts[0], *pts[1]], kw["a"], kw["b"], fill=255, width=int(kw["w"] * K))
    return np.asarray(im.resize((K, K), Image.LANCZOS)).astype(np.float32) / 255


def paint(m, colour, part=None, line=None, shade=.16):
    """Fill with a colour, a little darker towards the lower edge. part also marks the material."""
    global art
    c = np.array(colour, np.float32) / 255
    y = np.linspace(-1, 1, K)[:, None, None]; ys = np.nonzero(m.max(1) > .5)[0]
    lo, hi = (ys[0], ys[-1]) if len(ys) else (0, K - 1)
    g = 1 - shade * np.clip((np.arange(K)[:, None, None] - lo) / max(hi - lo, 1), 0, 1) ** 1.5
    fill = np.broadcast_to(c * g, (K, K, 3)).copy()
    if line: fill = np.where((nd.distance_transform_edt(m > .5) < 5)[..., None], np.array(line, np.float32) / 255, fill)
    k = m[..., None]
    art[..., :3] = art[..., :3] * (1 - k) + fill * k
    art[..., 3] = np.maximum(art[..., 3], m)
    if part: parts[m > .5] = PARTS[part]


def star(cx, cy, r, turn=0., inner=.5):
    a = np.arange(10) * np.pi / 5 - np.pi / 2 + turn
    return [(cx + r * (1 if i % 2 == 0 else inner) * np.cos(t), cy + r * (1 if i % 2 == 0 else inner) * np.sin(t)) for i, t in enumerate(a)]


INK = (72, 52, 78)
for x, y, s, t, c in ((-.62, -.46, .075, .2, (255, 170, 205)), (.66, -.34, .06, .7, (255, 214, 120)), (.70, .22, .08, .4, (150, 200, 255)),
                      (-.74, .02, .055, .9, (190, 160, 255)), (.40, -.78, .05, .1, (150, 235, 200)), (-.36, -.80, .05, .5, (255, 200, 130))):
    paint(shape("poly", star(x, y, s, t)), c, "floating", shade=0)
paint(shape("blob", [(-.52, .72), (-.40, .42), (0, .34), (.40, .42), (.54, .74), (.50, 1.05), (-.50, 1.05)]), (92, 110, 190), "fabric", INK)
jumper = (parts == PARTS["fabric"]).all(2)
for k in range(3): paint(shape("arc", [(-.62, .30 + k * .15), (.62, .70 + k * .15)], a=20, b=160, w=.03) * jumper, (240, 240, 250), shade=0)
paint(shape("poly", [(-.56, .02), (-.66, -.50), (-.20, -.30)]), (236, 150, 92), "hair", INK)
paint(shape("poly", [(.56, .02), (.66, -.50), (.20, -.30)]), (236, 150, 92), "hair", INK)
paint(shape("blob", [(-.56, .06), (-.46, -.28), (0, -.40), (.46, -.28), (.56, .06), (.40, .36), (0, .46), (-.40, .36)]), (246, 172, 110), "hair", INK)
for x in (-.16, 0, .16): paint(shape("poly", [(x - .035, -.36), (x + .035, -.36), (x, -.14)]), (214, 122, 70), shade=0)
paint(shape("blob", [(-.44, .10), (-.30, -.10), (0, -.12), (.30, -.10), (.44, .10), (.30, .33), (0, .40), (-.30, .33)]), (255, 238, 218), "skin", shade=.05)
for s in (-1, 1):
    paint(shape("oval", [(s * .21 - .075, -.04), (s * .21 + .075, .16)]), (58, 44, 66), shade=0)
    paint(shape("oval", [(s * .21 - .045, -.015), (s * .21 + .005, .045)]), (255, 255, 255), shade=0)
    paint(shape("oval", [(s * .33 - .065, .15), (s * .33 + .065, .22)]), (255, 184, 180), shade=0)
paint(shape("poly", [(-.032, .145), (.032, .145), (0, .185)]), (226, 116, 120), shade=0)
for s in (-1, 1): paint(shape("arc", [(s * .042 - .045, .145), (s * .042 + .045, .235)], a=10, b=170, w=.014), INK, shade=0)
paint(shape("blob", [(-.34, -.32), (-.44, -.46), (-.26, -.70), (.06, -.76), (.38, -.62), (.46, -.42), (.32, -.29), (0, -.36)]), (228, 78, 96), "matte", INK)
paint(shape("oval", [(.00, -.84), (.08, -.72)]), (228, 78, 96), "matte", INK)
paint(shape("blob", star(-.40, .60, .32, -.2, .62)), (255, 206, 72), "gloss", INK, shade=.10)
paint(shape("oval", [(-.22, .62), (.02, .84)]), (255, 238, 218), "gloss", INK)

out = Path(sys.argv[1] if len(sys.argv) > 1 else "art/example")
out.mkdir(parents=True, exist_ok=True)
parts[art[..., 3] < .5] = 0
Image.fromarray((np.clip(art, 0, 1) * 255 + .5).astype(np.uint8)).save(out / "art.png", optimize=True)
Image.fromarray(parts).save(out / "parts.png", optimize=True)
print(f"{out}: art.png, parts.png")
