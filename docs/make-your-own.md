# Make your own

Put the images in their own folder, for example `art/mine/`. Git ignores everything in `art/` except the example, so your drawing stays on your computer.

| File | Needed | What it is |
|---|---|---|
| `art.png` | yes | The drawing. Square, at least 1440 px, transparent where the rainbow foil should show |
| `parts.png` | yes | Same size, one flat colour per material, **no anti-aliasing** |
| `height.png` | better with | Greyscale, 16-bit if possible. Black = background, white = closest to you |
| `normal.png` | optional | OpenGL normal map (green = up). Calculated from the height if missing |

The screen is round, so keep everything important inside the circle.

## Colours in parts.png

| Material | Colour | Effect |
|---|---|---|
| Background | `#000000` | Rainbow foil and the most glitter |
| Skin | `#FFFF00` | Clean, soft, no glitter. Stays still while other parts slide |
| Hair | `#0000FF` | A band of light slides over it |
| Fabric | `#FF0000` | Wide, faint shine, a little glitter |
| Matte | `#FFFFFF` | Velvet shine, for hats |
| Gloss | `#00FF00` | Bright and slightly rainbow, for wrapping paper or anything held in front |
| Floating | `#FF00FF` | Loose bits around the figure, such as petals |

These are roles, so use them freely: a robot's metal can be "gloss" and its screen "skin".

## Render and look

```bash
python3 pipeline/render.py art/mine build/mine.bin
python3 tools/preview.py build/mine.bin build/mine.gif
```

Then, with the badge connected:

```bash
python3 tools/flash.py write --pictures-only build/mine.bin
```

## Better relief with Blender

Without `height.png` the relief is guessed from the parts: each one is puffed up like a cushion. A modelled relief gives hats real brims and hair real strands. Hand this brief to a person, or to an AI that can use Blender:

> Turn the attached drawing into a shallow relief, like an embossed badge, and export its shape as images.
>
> - Orthographic camera straight from above. The output must match the drawing pixel for pixel: same size, no crop, scale or rotation. Overlay it at 50% to check; outlines may differ by 4 px at most.
> - Heights, 0 = background, 1 = nearest: floating bits 0.10–0.15, fabric 0.25–0.45, hair 0.45–0.65, skin 0.50–0.60, hat 0.65–0.80, anything held in front 0.75–1.00.
> - Model real shapes. Painted shadows and highlights are not height.
> - Keep faces very smooth. Do not carve eyes, mouth or nose.
> - Skip details smaller than 8 px. The final screen is 360 × 360.
> - Deliver `height.png` (16-bit greyscale, linear), `normal.png` (16-bit RGB, tangent space, OpenGL, flat = 0.5, 0.5, 1.0) and `parts.png` (8-bit, flat colours from the table above, anti-aliasing off).
> - Set the View Transform to Raw. No lights, shadows or textures in these images.

## Changing the look

All in `pipeline/light.py` unless noted. Render again and use the preview to judge.

| To change | Edit |
|---|---|
| Depth between parts | `PARALLAX`. Above about 13, neighbouring angles start to show double edges |
| Length of shadows | `SHADOW` |
| Strength of the rainbow | `background()` |
| Strength of the sweep of light | `sweep` in `film()`. Its direction is repeated in `glitter.h` |
| Amount of glitter | the spacing numbers in `pipeline/glitter.py` |
| How far to turn for the full effect | `FULL_TILT_DEG` in `firmware/main/main.c` |
| How hard to shake | `shake_threshold_g` in `firmware/main/main.c` |
