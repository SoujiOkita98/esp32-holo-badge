"""Light the layers for one tilt. This runs on your computer only; the badge just stores the results.

Studio(layers).view(tx, ty) -> 360 x 360 x 3. A tilt of 1 means 22 degrees.
"""
import numpy as np
from scipy import ndimage as nd
from art import M, N, Q, blur
import glitter

RIM = .935                   # where the metal rim starts, as a fraction of the radius
PARALLAX = 13.0              # how far near and far parts slide apart, in screen pixels per unit of tilt
SHADOW = 34.0                # how tall the relief counts when it casts shadows, in screen pixels

ONE = np.ones(3)
p = (np.arange(M) + .5) / M * 2 - 1
px, py = np.meshgrid(p, p)
r = np.hypot(px, py)
yy, xx = np.mgrid[0:M, 0:M].astype(np.float32)
yc, xc = np.mgrid[0:N, 0:N]
CIRCLE = (2 * xc - N + 1) ** 2 + (2 * yc - N + 1) ** 2 <= (N + 1) ** 2      # visible pixels; render.c uses the same rule


def smooth(a, b, x): t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)
def rainbow(q): return np.dstack([.5 + .5 * np.cos(2 * np.pi * (q + o)) for o in (0, .33, .67)])
def unit(v): v = np.array(v, float); return v / np.linalg.norm(v)
def shine(c, amount, colour):
    """Brighten c towards colour, never darker."""
    return c + (colour - np.minimum(c, colour)) * np.clip(amount, 0, 1)[..., None]
def sample(a, x, y): return nd.map_coordinates(a.astype(np.float32), [y, x], order=1, mode="nearest")


class Studio:
    def __init__(self, layer):
        self.a = a = layer
        alpha, h = a.alpha, a.height
        # Outline: a band just inside the figure's edge, and the direction it faces
        d = nd.distance_transform_edt(alpha > .5)
        gy, gx = np.gradient(blur(alpha, 5)); l = np.hypot(gx, gy) + 1e-5
        self.ex, self.ey = -gx / l, -gy / l
        self.outline = np.exp(-(d / (3.4 * Q)) ** 2) * (alpha > .02) * (1 - .8 * a.twig)
        # Ridges inside the figure: brims, petals, collars
        gy, gx = np.gradient(blur(h, 2.2)); l = np.hypot(gx, gy)
        self.rx, self.ry = -gx / (l + 1e-5), -gy / (l + 1e-5)
        self.ridge = np.clip((l - .004) / .022, 0, 1) * np.clip(1 - self.outline, 0, 1) * (1 - a.part["skin"])
        lum = a.rgb.mean(2)
        self.strand = np.clip(.5 + 5.5 * (lum - blur(lum, 5)), 0, 1.4)
        # Hair: its centre and half width place the sliding band of light
        w = a.part["hair"] > .5
        self.hair = (np.median(px[w]), py[w].mean(), max(np.ptp(np.percentile(px[w], [2, 98])) / 2 * 1.07, .1)) if w.any() else (0, 0, 1)
        self.foil = px * .55 + py * .83 + .10 * np.sin(px * 4.2 + py * 2.1) + .06 * np.sin(py * 7 - px * 3)
        self.vignette = 1 - .42 * smooth(RIM - .07, RIM, r)
        self.flakes = glitter.scatter(alpha, a.part, a.float_alpha)
        self.grain = glitter.grain(self.flakes)[..., None]

    def shadows(self, slope):
        """Walk towards the light and look for something taller. The farther the blocker, the softer the shadow."""
        h, s = self.a.height, np.zeros((M, M), np.float32)
        for d in np.linspace(.03, 1, 34):
            ox, oy = (int(round(t * d * SHADOW * Q)) for t in slope)
            q = np.zeros_like(h)
            q[max(0, -oy):M - max(0, oy), max(0, -ox):M - max(0, ox)] = h[max(0, oy):M + min(0, oy), max(0, ox):M + min(0, ox)]
            s = np.maximum(s, np.clip((q - h - d - .015) / (.03 + .30 * d), 0, 1))
        return s

    def background(self, tx, ty):
        d = self.foil + tx * .03 + ty * .04
        e = d - (tx * .95 + ty * .50)
        amount = .42 + .58 * np.exp(-e * e * 2.8)
        bg = np.array([.985, .98, .99]) * (1 + amount[..., None] * (.62 + .38 * rainbow(d * .72 + tx * .46 + ty * .22) - 1))
        return bg * .92 - (1 - bg) * .10                 # a little darker and richer, so glitter and highlights stand out

    def figure(self, tx, ty, L, H, facing, shadow):
        a, part = self.a, self.a.part
        skin, gloss = part["skin"], part["gloss"]
        diffuse = a.nx * L[0] + a.ny * L[1] + (a.nz - 1) * L[2]
        shade = np.clip(1 + diffuse * 1.35 * (1 - .62 * skin - .50 * gloss), .48, 1.45)[..., None]
        c = a.rgb * (1 - .13 * part["matte"] - .06 * part["fabric"] - .05 * part["hair"])[..., None] * shade
        k = (shadow * (1 - .5 * gloss))[..., None]
        c = c * (1 - k * (skin[..., None] * np.array([.20, .34, .30]) + (1 - skin[..., None]) * np.array([.57, .59, .46])))
        half = np.clip(a.nx * H[0] + a.ny * H[1] + a.nz * H[2], 0, 1)
        lit = 1 - .8 * shadow
        tint = 1 + .45 * (rainbow(px * .5 + py * .6 + a.nx + a.ny + tx * .5 + ty * .25) - 1)
        c = shine(c, part["matte"] * half ** 22 * .92 * lit, np.array([1, .99, 1.]))
        c = shine(c, part["fabric"] * half ** 14 * .28 * lit, np.array([1, .93, .92]))
        c = shine(c, gloss * half ** 45 * lit, tint)
        hx, hy = (px - self.hair[0]) / self.hair[2], (py - self.hair[1]) / self.hair[2]
        ring = np.exp(-((hy + .30 * hx * hx - (-.12 + ty * .50)) / .17) ** 2) * np.exp(-((hx - tx * 1.05 + .08) / .48) ** 2)
        c = shine(c, part["hair"] * ring * self.strand * 1.1 * lit, .55 * tint + .45 * np.array([1, .92, .9]))
        toward = self.ex * facing[0] + self.ey * facing[1]
        c = shine(c, self.outline * np.clip(toward, 0, 1) ** 1.1, .35 * tint + .65 * ONE)
        ridge = np.clip(self.rx * facing[0] + self.ry * facing[1], 0, 1) ** 1.5
        c = shine(c, self.ridge * ridge * .60 * lit, .3 * tint + .7 * ONE)
        return c * (1 - (self.outline * np.clip(-toward, 0, 1) * .40)[..., None])     # darker on the side away from the light

    def stack(self, tx, ty, bg, figure, soft_shadow):
        """Depth: skin stays put, nearer and farther parts slide in opposite directions."""
        a, s = self.a, PARALLAX * Q
        qx, qy = xx, yy
        for _ in range(4):
            z = sample(a.height_wide, qx, qy) - a.anchor
            qx, qy = xx + tx * s * z, yy + ty * s * z
        alpha = sample(a.alpha, qx, qy)[..., None]
        c = np.dstack([sample(figure[..., i], qx, qy) for i in range(3)])
        o = bg * (1 - sample(soft_shadow, xx - tx * s * a.anchor, yy - ty * s * a.anchor)[..., None] * np.array([.62, .64, .46]))
        o = o * (1 - alpha) + c * alpha
        fx, fy = xx + tx * s * .32, yy + ty * s * .32
        fa = sample(a.float_alpha, fx, fy)[..., None]
        return o * (1 - fa) + np.dstack([sample(a.float_rgb[..., i], fx, fy) for i in range(3)]) * fa, sample(a.part["skin"], qx, qy)

    def film(self, o, tx, ty, L, H, facing, skin):
        """The clear plastic dome on top: a soft reflection, a bright edge, and the sweep that crosses the whole badge."""
        q = np.clip((.62 * (px * H[0] + py * H[1]) + H[2]) / np.sqrt(.3844 * r * r + 1), 0, 1) ** 90 * .36 * (1 - .6 * skin)
        ax, ay = px - tx * .05, py - ty * .05
        q += (1 - smooth(.86, .90, np.hypot(ax, ay))) * smooth(.80, .86, np.hypot(ax + L[0] * .055, ay + L[1] * .055)) * .36 \
            * smooth(-.1, .9, (px * facing[0] + py * facing[1]) / (r + 1e-3))
        u = px * .86 + py * .50 - (tx * 1.05 + ty * .42) + .06            # glitter.h follows the same line
        sweep = (np.exp(-(u / .16) ** 2) * .58 + np.exp(-((u - .38) / .085) ** 2) * .36) * (1 - .55 * skin)
        o = o + (1 - o) * np.clip(q, 0, 1)[..., None]
        o = o + (1 - o * .75) * sweep[..., None] * (1 + .30 * (rainbow(u * 1.6 + .1) - 1)) * .8
        return np.clip(o, 0, 1) * self.vignette[..., None]

    def rim(self, o, L, H):
        """A dark metal ring that hides the step between the picture and the black bezel."""
        t = np.clip((r - RIM) / (1 - RIM), 0, 1)
        n = np.dstack([px / (r + 1e-3) * (t * 2.3 - 1), py / (r + 1e-3) * (t * 2.3 - 1), np.full_like(r, .62)])
        n /= np.linalg.norm(n, axis=2, keepdims=True)
        front = np.clip(n @ H, 0, 1) ** 9 * .85
        back = np.clip(n @ unit([-L[0], -L[1], 1.2]), 0, 1) ** 16 * .32
        metal = np.array([.043, .043, .055]) + front[..., None] * np.array([.80, .78, .82]) + back[..., None] * np.array([.45, .42, .62])
        metal = metal * ((1 - smooth(.62, 1, t)) * (1 - smooth(.994, 1.002, r)))[..., None]
        cover = smooth(RIM - .004, RIM + .004, r)[..., None]
        return np.clip(o * (1 - cover) + metal * cover, 0, 1)

    def view(self, tx, ty):
        L = unit([-.22 + tx * 1.55, -.48 + ty * 1.05, 1])                 # towards the light; y points down
        H = unit(L + np.array([0, 0, 1]))
        facing = L[:2] / (np.hypot(*L[:2]) + 1e-4)
        shadow = self.shadows(L[:2] / L[2])
        fig = self.figure(tx, ty, L, H, facing, blur(shadow, 1.7))
        o, skin = self.stack(tx, ty, self.background(tx, ty), fig, blur(shadow, 5.5))
        o = self.rim(self.film(o, tx, ty, L, H, facing, skin), L, H)
        o = o.reshape(N, Q, N, Q, 3).mean((1, 3)) * (1 - .07 * self.grain)
        return (o * 255 + .5).astype(np.uint8)
