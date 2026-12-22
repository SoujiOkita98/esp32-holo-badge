#!/usr/bin/env python3
"""See a views file move before it goes on the badge. Draws with the badge's own C code, so what you see is what you get.

  python3 tools/preview.py build/views.bin build/preview.gif
"""
import argparse, sys
from pathlib import Path
import numpy as np
from PIL import Image
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tests"))
import sim


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("views")
    ap.add_argument("out", help=".gif = animation, .png = six still frames")
    ap.add_argument("--size", type=int, default=280, help="width of the .gif (default 280)")
    o = ap.parse_args()
    s = sim.build()
    v = sim.Views(s, o.views)
    fps, frames = 15, []
    def shake(seconds):
        for _ in range(round(seconds * 60)): s.sim_burst(0., 1., 1 / 60)
    if o.out.endswith(".png"):
        stills = [v.frame(-.6, .1), v.frame(0, 0), v.frame(.6, -.2), v.frame(.1, 0, .15)]
        s.sim_kick(); shake(.4); stills.append(v.frame()); shake(1.6); stills.append(v.frame())
        Image.fromarray(np.vstack([np.hstack(stills[:3]), np.hstack(stills[3:])])).save(o.out)
    else:
        circle = lambda k: (.62 * np.sin(k * 2 * np.pi), .40 * np.sin(k * 4 * np.pi))
        frames += [v.frame(*circle(k / 60)) for k in range(60)]
        s.sim_kick()
        for k in range(66): shake(1 / fps); frames.append(v.frame(.12 * np.sin(k / 66 * 2 * np.pi), 0))
        size = (o.size, o.size)
        im = [Image.fromarray(f).resize(size, Image.LANCZOS).quantize(96, dither=Image.Dither.NONE) for f in frames]
        im[0].save(o.out, save_all=True, append_images=im[1:], duration=1000 // fps, loop=0, optimize=True)
    print(o.out)


if __name__ == "__main__": main()
