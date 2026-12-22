"""Scatter the glitter: where each flake sits, which way it faces, its colour. The badge animates it live (glitter.h)."""
import numpy as np
from scipy import ndimage as nd

N = 360
MAX_FLAKES = 2400            # same limit as glitter.h
FLAKE = np.dtype([("x", "<u2"), ("y", "<u2"), ("phase", "<u2"), ("u", "<i2"), ("gx", "i1"), ("gy", "i1"), ("hue", "u1"), ("amp", "u1")])


def scatter(alpha, part, floating, seed=20261221):
    """Masks are 720 x 720. Returns [(x, y, strength)] sorted by row. Skin and hair get none."""
    rng = np.random.default_rng(seed)
    down = lambda a: a.reshape(N, 2, N, 2).mean((1, 3))
    y, x = np.mgrid[0:N, 0:N]
    inside = np.hypot(x - 179.5, y - 179.5) < 160
    a = down(alpha)
    clear = nd.distance_transform_edt(a < .05) > 7       # keep away from the outline: the figure moves, flakes do not
    deep = nd.distance_transform_edt(a > .95) > 6
    zones = [(inside & clear & (down(floating) < .1), 2.2, 1.0),          # where, spacing in pixels, strength
             (inside & deep & (down(part["matte"]) > .9), 10, .75),
             (inside & deep & (down(part["fabric"]) > .9), 11, .70),
             (inside & (down(part["gloss"]) > .9), 8, .85)]
    out, used = [], np.zeros((N, N), bool)
    for mask, gap, amp in zones:
        ys, xs = np.nonzero(mask)
        g = int(np.ceil(gap))
        oy, ox = np.mgrid[-g:g + 1, -g:g + 1]
        near = np.hypot(ox, oy) < gap
        oy, ox = oy[near], ox[near]
        for i in rng.permutation(len(xs)):
            if used[ys[i], xs[i]] or rng.random() < .35: continue         # skip some, or the pattern looks too regular
            used[np.clip(ys[i] + oy, 0, N - 1), np.clip(xs[i] + ox, 0, N - 1)] = True
            out.append((int(xs[i]), int(ys[i]), amp * rng.uniform(.55, 1)))
    if len(out) > MAX_FLAKES: out = [out[i] for i in rng.permutation(len(out))[:MAX_FLAKES]]
    return sorted(out, key=lambda f: (f[1], f[0]))


def grain(flakes, seed=7):
    """Flakes stay faintly visible even when they are not lit."""
    m, rng = np.zeros((N, N), np.float32), np.random.default_rng(seed)
    for x, y, a in flakes: m[y, x] = a * rng.uniform() ** 2
    return m


def table(flakes, seed=1221):
    """The flakes as bytes, in the layout of flake_t."""
    rng, t = np.random.default_rng(seed), np.zeros(len(flakes), FLAKE)
    for i, (x, y, a) in enumerate(flakes):
        px, py = (x + .5) / 180 - 1, (y + .5) / 180 - 1
        angle, speed = rng.uniform(0, 2 * np.pi), rng.uniform(1.3, 2.3) * 32         # 1.3 to 2.3 flashes per 22 degrees
        star = rng.random() < .07 and np.hypot(px, py) < .84
        t[i] = (x, y, rng.integers(65536), round((px * .86 + py * .50 + .06) * 4096), round(speed * np.cos(angle)),
                round(speed * np.sin(angle)), rng.integers(6) + 8 * star, min(int(a * 255) + 60, 255))
    return t.tobytes()
