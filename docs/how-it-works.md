# How it works

```
 your computer, once                          the badge, 60 times a second
 drawing + parts + height                     motion sensor → tilt
        ↓ pipeline/art.py                            ↓ tilt.h
 colour, slope, height, materials             pick the 3 nearest angles
        ↓ pipeline/light.py                          ↓ views.c, blend.h
 63 lit pictures + glitter table   ──USB──→   blend, add glitter, send to the screen
        ↓ pipeline/render.py                         ↓ render.c, glitter.h, lcd.c
 build/views.bin
```

The first version calculated the lighting on the chip. It took 226 ms per frame, about 4 fps. Doing that work ahead of time turned the badge into a player that mixes finished pictures, and left enough time for live glitter.

## The light

Each picture is lit as if the lamp stood still while the badge turned. From back to front (`light.py`):

1. **Foil background:** a rainbow whose colours shift with the angle, brightest along a moving line.
2. **Cast shadows:** from every pixel, walk towards the lamp and look for something taller. The hat's shadow slides across the background. This does the most for the feeling of depth.
3. **Materials:** velvet, fabric, hair and glossy paper each reflect differently. Skin stays soft and clean.
4. **Rim light:** edges facing the lamp glow, edges facing away darken.
5. **Parallax:** near parts and far parts slide in opposite directions. Skin is the anchor, so a face never swims.
6. **Clear film:** a soft reflection and a sweep of light over everything, like the plastic dome of a real badge.
7. **Metal rim:** hides the step between the picture and the black bezel.

## Blending

The angles form a 9 × 7 grid, 0.2 × 0.18 apart, where 1 means 22 degrees. The current tilt falls inside one grid cell. Cutting the cell along its diagonal means three pictures are enough instead of four, and that saving was the step from 30 to 60 fps.

A 65,536-colour pixel is spread across a 32-bit number with spare bits between the colours, so one multiplication handles red, green and blue. The loop does two pixels at a time. `tests/` checks it against plain arithmetic.

## Memory

One picture is about 200 KB. All 63 live in flash. Every second row and column of the grid (20 pictures) stays in PSRAM, and 20 more slots are filled with whatever is near the direction you are turning towards, a tenth of a second ahead. Copying one takes about 16 ms in the background. If you turn faster than that, the badge blends the 20 permanent pictures for a moment, which looks slightly softer.

## Glitter

Each flake has a direction. The tilt turns it, and it lights up only in a narrow range of angles, more easily near the moving highlight. When you shake the badge, the same flakes become particles with gravity, drag and a round wall, then fade out and return home.

## Knowing the tilt

The gyroscope is fast but drifts. The accelerometer feels gravity, which is slow but never drifts. `tilt.h` follows the gyroscope and lets gravity pull it straight. Turning around while the badge hangs upright does not change gravity, so that motion fades back to the centre in a few seconds.
