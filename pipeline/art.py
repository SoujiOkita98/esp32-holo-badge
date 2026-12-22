"""Load an art folder and turn it into the layers the lighting needs.

art.png     the drawing, square, 1440 px or more. Transparent where the holographic background should show.
parts.png   same size, one flat colour per material (see PARTS), no anti-aliasing.
height.png  optional, greyscale, black = background, white = closest to the viewer. Estimated from parts.png if missing.
normal.png  optional, OpenGL normal map (green = up). Computed from the height if missing.
"""
from pathlib import Path
from types import SimpleNamespace
import numpy as np
from PIL import Image
from scipy import ndimage as nd

N, Q = 360, 2                # screen size, supersampling
M = N * Q
SCALE = .965                 # the art is drawn slightly smaller, to leave room for the metal rim
W = 1440                     # working size
SLOPE_GAIN = 1.8             # exaggerate the relief a little; on a small screen subtle slopes disappear

PARTS = {                    # material: colour in parts.png
    "background": (0, 0, 0),
    "floating": (255, 0, 255),   # small things drifting around the figure, e.g. petals
    "fabric": (255, 0, 0),       # wide, faint shine
    "hair": (0, 0, 255),         # a band of light slides across it
    "skin": (255, 255, 0),       # stays clean and still: no glitter, soft light, the anchor of the depth effect
    "matte": (255, 255, 255),    # soft velvet shine, e.g. a hat
    "gloss": (0, 255, 0),        # bright, narrow, slightly rainbow, e.g. wrapping paper
}
GUESS = {"floating": .12, "fabric": .36, "hair": .56, "skin": .55, "matte": .74, "gloss": .86}   # heights if there is no height.png


def blur(a, s): return nd.gaussian_filter(np.asarray(a, np.float32), s)


def bake(a, fill=0.):
    """Resample a W x W layer to M x M, scaled down to leave room for the rim."""
    ss = 2
    c = (((np.arange(M * ss) + .5) / (M * ss) - .5) / SCALE + .5) * a.shape[0] - .5
    y, x = np.meshgrid(c, c, indexing="ij")
    return nd.map_coordinates(np.asarray(a, np.float32), [y, x], order=1, mode="constant", cval=fill).reshape(M, ss, M, ss).mean((1, 3))


def nearest(mask):
    """For every pixel, the index of the closest pixel inside mask."""
    return nd.distance_transform_edt(~mask, return_distances=False, return_indices=True)


def guess_height(part):
    """No height map: give each material a typical height and puff it up like a cushion."""
    h = np.zeros((W, W), np.float32)
    for name, base in GUESS.items():
        m = part[name]
        if m.any(): h[m] = (base - .10 + .16 * np.sqrt(np.clip(nd.distance_transform_edt(m) / (W * .07), 0, 1)))[m]
    return np.clip(blur(h, 5), 0, 1) * ~part["background"]


def load(folder):
    folder = Path(folder)
    for f in ("art.png", "parts.png"):
        if not (folder / f).is_file(): raise SystemExit(f"{folder / f} is missing")
    size = Image.open(folder / "art.png").size
    if size[0] != size[1] or size[0] < W: raise SystemExit(f"art.png is {size[0]}x{size[1]}; it must be square and at least {W} px")
    for f in ("parts.png", "height.png", "normal.png"):
        if (folder / f).is_file() and Image.open(folder / f).size != size: raise SystemExit(f"{f} must be the same size as art.png")

    ids = np.asarray(Image.open(folder / "parts.png").convert("RGB").resize((W, W), Image.NEAREST)).astype(int)
    dist = np.stack([np.abs(ids - np.array(c)).sum(2) for c in PARTS.values()])
    if (dist.min(0) < 40).mean() < .985: raise SystemExit("parts.png has colours that are not in the table (is anti-aliasing off?)")
    part = {n: dist.argmin(0) == i for i, n in enumerate(PARTS)}

    art = np.asarray(Image.open(folder / "art.png").convert("RGBA").resize((W, W), Image.LANCZOS)).astype(np.float32) / 255
    rgb, alpha = art[..., :3], art[..., 3]
    if alpha.min() > .5: alpha = blur(~part["background"], .8)            # no transparency in the drawing: use parts.png

    if (folder / "height.png").is_file():
        h = Image.open(folder / "height.png")
        h = np.asarray(h if h.mode.startswith("I") else h.convert("L")).astype(np.float32)
        h = np.asarray(Image.fromarray(h / (65535 if h.max() > 255 else 255)).resize((W, W), Image.BILINEAR))
    else: h = guess_height(part)

    floating = part["floating"] & (h < .2)                                # higher ones lie on the figure and belong to it
    solid = ~part["background"] & ~floating
    body = nd.binary_erosion(solid, iterations=2)
    if (folder / "normal.png").is_file():
        n = np.asarray(Image.open(folder / "normal.png").convert("RGB").resize((W, W), Image.BILINEAR)).astype(np.float32) / 255 * 2 - 1
        nx, ny, nz = n[..., 0], -n[..., 1], np.maximum(n[..., 2], .15)    # screen y points down
        sx, sy = nx / nz, ny / nz
    else:
        sy, sx = np.gradient(blur(h, 4)); sx, sy = -sx * W * .06, -sy * W * .06
    k = SLOPE_GAIN; nz = 1 / np.sqrt((sx * k) ** 2 + (sy * k) ** 2 + 1); nx, ny = sx * k * nz, sy * k * nz

    # The steep outline turns into jagged pixels when scaled down: drop the outer 6 px and extend the slope from inside.
    # Thin twigs have no inside to borrow from and stay flat.
    inner = nd.binary_erosion(solid, iterations=6)
    far, near = nd.distance_transform_edt(~inner, return_indices=True)
    keep = np.clip(1 - (far - 7) / 6, 0, 1)
    nx, ny = (blur(a[near[0], near[1]] * keep, 1.9) for a in (nx, ny))

    # Colours outside the figure come from its nearest pixel, so no background colour bleeds into the edge
    figure = alpha * ~nd.binary_dilation(floating, iterations=3)
    j = nearest(nd.binary_erosion(figure > .97, iterations=2))
    clean = np.where((figure > .97)[..., None], rgb, .5 * rgb + .5 * rgb[j[0], j[1]])

    layer = SimpleNamespace()
    layer.rgb = np.dstack([bake(clean[..., i], 1) for i in range(3)])
    layer.rgb = np.clip(layer.rgb + .75 * (layer.rgb - np.dstack([blur(layer.rgb[..., i], 1.5) for i in range(3)])), 0, 1)
    layer.alpha, layer.nx, layer.ny = bake(figure), bake(nx), bake(ny)
    layer.nz = np.sqrt(np.clip(1 - layer.nx ** 2 - layer.ny ** 2, .05, 1))
    layer.part = {n: blur(bake(part[n]), 1.2) for n in PARTS if n != "background"}
    i = nearest(body)
    spread = bake(h[i[0], i[1]])
    layer.height = np.where(layer.alpha > .4, spread, bake(np.where(body, h, 0)))
    layer.height_wide = blur(spread, 5)                                   # continues past the outline, so shifting never tears the edge
    layer.twig = np.clip(layer.alpha - bake(body), 0, 1)
    fl = floating & (alpha > .5) if floating.any() else floating
    layer.float_alpha = bake(blur(fl, 1.2))
    f = nearest(fl) if fl.any() else np.indices((W, W))
    layer.float_rgb = np.dstack([bake(rgb[f[0], f[1], c], 1) for c in range(3)])
    layer.anchor = float(np.median(h[part["skin"]])) if part["skin"].any() else .55
    return layer
