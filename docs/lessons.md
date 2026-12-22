# Lessons

What went wrong on the way, so you can skip it.

**Measure on the chip, early.** The first renderer looked fine on a laptop and ran at 4 fps on the badge.

**60 fps is a cliff.** The panel refreshes every 16.6 ms. A frame that takes 17 ms waits for the next refresh, so 19.8 ms per frame meant 30 fps, with nothing in between.

**Only one core may talk to the screen.** With both cores queueing SPI transfers, the badge froze after the first frame. In ESP-IDF 5.5.4, a core that asks for the bus just as the other core's transfer finishes can wait forever. Both cores draw, one task on core 0 sends.

**The gyroscope lies, differently each time.** Lying still, this badge has reported (11, 33), (26, 49) and (15, 37) degrees per second after different starts. The firmware relearns the error at every start and relies on gravity until it has.

**Leave the partition table alone.** The stock bootloader contains a guard for it, and a changed table may stop the badge from starting. The pictures are read by address instead, inside the space the table reserves for apps.

**Angles must be close together.** With too few, the rainbow fades in and out between pictures and moving edges appear twice. More angles needed more flash, which is why the original launcher had to go.

**Shift the dither pattern between pictures.** The screen has 65,536 colours, so gradients need dithering. The same pattern in every picture shows up as a fine net. Shifting it from one angle to the next cancels it out.

**Relief needs exaggerating.** Physically correct slopes from Blender almost disappeared at 360 pixels. They are multiplied by 1.8. The steep outer edge has to be removed, or it turns into jagged pixels.

**On a Mac, `idf_tools` may fail with a certificate error.** Python cannot find the system's root certificates. This fixes it for the current terminal:

```bash
export SSL_CERT_FILE=/etc/ssl/cert.pem
```

## Going back to the original software

This writes the whole backup over the badge, including its settings. **It has not been tried yet.** Use the name of your own backup file and port:

```bash
python -m esptool --chip esp32s3 -p /dev/cu.usbmodem1101 -b 921600 write_flash 0x0 backups/badge-YYYYMMDD-HHMMSS.bin
```
