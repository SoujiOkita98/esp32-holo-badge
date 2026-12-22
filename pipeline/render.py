#!/usr/bin/env python3
"""Render every tilt angle of an art folder into one file for the badge.

  python3 pipeline/render.py art/example build/views.bin
"""
import argparse, os, struct
from multiprocessing import Pool
from pathlib import Path
import numpy as np
import art, glitter
from light import CIRCLE, Studio

ROOM = 0xc90000              # flash available for views: 0x80000 to 0xd10000
HEAD = "<4sIIIIffII"         # views_head_t in views.h
DITHER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16


def pack(img, i, j):
    """To RGB565, visible pixels only. The dither pattern shifts from view to view, so blending cancels it out."""
    d = np.tile(np.roll(DITHER, (j % 4, i % 4), (0, 1)), (90, 90))
    r, g, b = (np.clip(np.floor(img[..., c] / 255 * n + d), 0, n).astype(np.uint16) for c, n in enumerate((31, 63, 31)))
    return (r << 11 | g << 5 | b)[CIRCLE].astype("<u2").tobytes()


studio = None
def start(folder):
    global studio
    studio = Studio(art.load(folder))
def job(a):
    i, j, tx, ty = a
    return pack(studio.view(tx, ty), i, j)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("art", help="folder with art.png and parts.png")
    ap.add_argument("out", help="views file to write")
    ap.add_argument("--grid", nargs=2, type=int, default=(9, 7), metavar=("X", "Y"), help="number of angles, odd (default 9 7)")
    ap.add_argument("--step", nargs=2, type=float, default=(.2, .18), metavar=("X", "Y"), help="tilt between angles, 1 = 22 degrees")
    ap.add_argument("--jobs", type=int, default=max(1, min(6, (os.cpu_count() or 2) // 2)))
    o = ap.parse_args()
    (nx, ny), (sx, sy) = o.grid, o.step
    if min(nx, ny) < 3 or not nx & 1 or not ny & 1 or nx * ny > 128: ap.error("the grid needs odd numbers from 3, 128 views at most")
    raw = int(CIRCLE.sum()) * 2
    stride = (raw + 63) // 64 * 64
    table_at = (4096 + nx * ny * stride + 4095) // 4096 * 4096
    if table_at + glitter.MAX_FLAKES * 12 > ROOM: ap.error(f"{nx} x {ny} views do not fit in flash")

    flakes = glitter.table(Studio(art.load(o.art)).flakes)
    todo = [(i, j, (i - (nx - 1) / 2) * sx, (j - (ny - 1) / 2) * sy) for j in range(ny) for i in range(nx)]
    with Pool(o.jobs, start, (o.art,)) as pool: views = pool.map(job, todo, chunksize=2)
    head = struct.pack(HEAD, b"HBV2", nx, ny, raw, stride, sx, sy, len(flakes) // 12, table_at)
    data = head.ljust(4096, b"\xff") + b"".join(v.ljust(stride, b"\xff") for v in views)
    data = data.ljust(table_at, b"\xff") + flakes
    Path(o.out).parent.mkdir(parents=True, exist_ok=True)
    Path(o.out).write_bytes(data)
    print(f"{o.out}: {len(views)} angles, {len(flakes) // 12} flakes, {len(data) / 1e6:.1f} MB")


if __name__ == "__main__": main()
