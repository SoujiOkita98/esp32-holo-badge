# esp32-holo-badge

A round ESP32 screen turned into a holographic pin badge. Tilt it and the light, shadows and depth move with you. Shake it and the glitter falls like a snow globe.

![The example art tilting, then being shaken](docs/images/example.gif)

[中文说明](README.zh.md)

**The trick:** the chip never calculates lighting. Your computer renders the picture from 63 angles once. The badge finds the three closest to your current tilt, blends them, and adds live glitter on top, 60 times a second.

| | |
|---|---|
| Frame rate | 60 fps, matching the 60.3 Hz panel |
| Time per frame | 12.5 ms typical, 15.2 ms while shaking, 16.6 ms available |
| Pictures | 63 angles, 360×360, 12.9 MB in flash |
| Glitter | up to 2,400 flakes, each facing its own way |
| Code | C with ESP-IDF on the badge, Python on the computer |

Measured on a real badge lying still, with the build made just before this repository was tidied up. **The tidied version has not run on a badge yet.** On a computer, its drawing and motion code gives exactly the same results as the measured build.

## What it reacts to

| You | The badge |
|---|---|
| Tilt it | Rainbow foil, highlights, shadows and depth follow |
| Shake it | Glitter flies off, falls towards the real floor, then returns |
| Pick it up | A streak of light crosses it |
| Lay it face down for a second | Screen off, and on again when you turn it over |
| Leave it for two minutes | Dims |
| Press the button / hold it 3 s | Screen on or off / power off |

## Hardware

Written for the Sugar At / SDGOODS round badge: ESP32-S3, 8 MB PSRAM, 32 MB flash, ST77916 360×360 screen, QMI8658 motion sensor. For another board, start with `firmware/components/st77916/board_pins.h` and `firmware/main/lcd.c`.

## Try it without a badge

You need Python 3.11+ and a C compiler. The preview runs the badge's own C code, so it shows what the badge will show.

```bash
pip install -r requirements.txt
python3 pipeline/render.py art/example build/views.bin
python3 tools/preview.py build/views.bin build/preview.gif
```

## Put it on a badge

> **This erases the original launcher and every app on the badge.** Make the backup first. Restoring from it uses one standard command ([how](docs/lessons.md#going-back-to-the-original-software)), which has not been tried yet.

Install [ESP-IDF 5.5.4](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/get-started/) and activate it in your terminal. Leave the badge on its home screen, connected by a USB cable that carries data.

```bash
python3 tools/flash.py backup
cd firmware && idf.py build && cd ..
python3 tools/flash.py write build/views.bin
python3 tools/flash.py log
```

`flash.py` writes nothing unless the backup is complete and the badge's storage layout matches it. It never touches the bootloader or the partition table.

## Use your own picture

Two images are enough: the drawing with a transparent background, and a copy filled with flat colours that says what is hair, fabric, skin and so on. A height map from Blender makes it look better. See [Make your own](docs/make-your-own.md).

Working with Claude Code? Open this folder and say "make a badge from this picture". The skill in `.claude/skills` knows the steps.

## Where things are

| Folder | What it does |
|---|---|
| `pipeline/` | Picture → layers → 63 lit angles |
| `firmware/main/` | `main.c` the loop, `views.c` streaming, `render.c` drawing on both cores, `tilt.h`, `glitter.h`, `burst.h`, `gesture.h` |
| `tools/` | `preview.py`, `flash.py` |
| `tests/` | `python3 -m unittest discover tests`: tilt, gestures, blending, glitter, flash safety |
| `docs/` | [How it works](docs/how-it-works.md), [Make your own](docs/make-your-own.md), [Lessons](docs/lessons.md) |

## License

Apache-2.0. The screen and motion sensor drivers come from [SDGOODS](https://github.com/SDGOODS/SDGOODS-ESP32S3) and the [Sugarat developer kit](https://github.com/suoyousheng-bot/sugarat-sdgoods); see [NOTICE](NOTICE). This project is not affiliated with either. The cat is drawn by code in `pipeline/make_example.py` and shares the license.

Built with [Claude Code](https://claude.com/claude-code).
