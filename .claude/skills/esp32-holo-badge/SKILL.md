---
name: esp32-holo-badge
description: Make a holographic ESP32 pin badge (电子吧唧) from a picture, or change how one looks and moves. Use when someone wants to put a new drawing on the badge, asks for more or less depth, rainbow, glitter or shake, or needs to build, preview, back up or flash this firmware. 用图片做镭射电子吧唧、换图、调光泽、烧录徽章时使用。
---

# ESP32 holographic badge

Work from the repository root (the folder with `pipeline/` and `firmware/`). Pictures are rendered on the computer and blended on the badge; `docs/how-it-works.md` explains it. Read `docs/lessons.md` before touching the firmware.

## A new picture

1. **Get the inputs.** Make `art/<name>/` with `art.png` and `parts.png`, as described in `docs/make-your-own.md`. If there is only a flat picture, cut out the figure and paint the parts yourself, then overlay `parts.png` on the drawing and look at it. Faces are "skin", or they will get glitter and slide around.
2. **Ask about relief once.** If the person has Blender, or another AI that does, hand over the brief in `docs/make-your-own.md`. Otherwise continue: the height is estimated.
3. **Render and look.**
   ```bash
   python3 pipeline/render.py art/<name> build/<name>.bin
   python3 tools/preview.py build/<name>.bin build/<name>.png
   ```
   Open the .png and check: clean face, no jagged outline, no grey patches, readable at small size. Make a .gif to show the person.
4. **Flash it** (below) with `write --pictures-only`.

## A new look or behaviour

Look: the table at the end of `docs/make-your-own.md`. Motion: `tilt.h`, `gesture.h`, `burst.h`, `glitter.h`, thresholds in `main.c`. Then run `python3 -m unittest discover tests` and the preview. Both use the badge's own C code.

## Flashing

- **Ask before the first write to a badge.** It erases the original launcher and all apps.
- Activate ESP-IDF 5.5.4 first. Order: `flash.py backup`, then `idf.py build` in `firmware/`, then `flash.py write`.
- If `flash.py` refuses, find out why. Do not work around it with esptool.
- Never write the bootloader, the partition table or eFuses.
- Backups may contain Wi-Fi passwords. Keep them out of git and off the network.

## Checking on the badge

`python3 tools/flash.py log` prints a line every five seconds. Healthy: `fps` about 60, `max_ms` below 16.6, `err=0`.

These letters, sent over USB serial, trigger effects without touching the badge: `s` shake, `p` pick up, `f` face down on/off, `d` idle, `R` restart. They test drawing and speed. Only a person can judge how real shaking and tilting feel, so ask them to try, and say what was not tested.

## Limits

- `max_ms` must stay below 16.6 or the badge drops to 30 fps. Measure on the badge after any change to drawing code; the desktop says nothing about speed.
- Program at most 458,752 bytes, pictures at most 13.1 MB, 2,400 flakes.
- Only publish drawings the person has the right to share.
