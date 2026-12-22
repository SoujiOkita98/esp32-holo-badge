#!/usr/bin/env python3
"""Back up the badge, then put this firmware on it. Run inside the ESP-IDF environment (it provides esptool).

  python3 tools/flash.py backup                    copy the whole 32 MB to backups/ first; reads only
  python3 tools/flash.py write build/views.bin     program + pictures, erases the original launcher and apps
  python3 tools/flash.py write --program-only      after changing code
  python3 tools/flash.py write --pictures-only build/views.bin
  python3 tools/flash.py log                       frame rate and sensor state, Ctrl+C to stop

Never written: bootloader, partition table, settings, fonts, app data. Nothing is written unless a complete backup
exists and the badge's layout matches it.
"""
import argparse, glob, hashlib, struct, subprocess, sys, tempfile, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BACKUPS = ROOT / "backups"                 # git-ignored: a backup can contain Wi-Fi passwords
SIZE = 0x2000000
PROGRAM_AT, VIEWS_AT, END = 0x10000, 0x80000, 0xd10000


def find_port(port):
    if port: return port
    found = sorted(glob.glob("/dev/cu.usbmodem*") + glob.glob("/dev/ttyACM*"))
    if len(found) != 1: sys.exit(f"Found {len(found)} USB serial devices {found}. Plug in the badge, or pass --port.")
    return found[0]


def esptool(port, *args, before="default_reset", after="hard_reset"):
    cmd = [sys.executable, "-m", "esptool", "--chip", "esp32s3", "-p", port, "-b", "921600", "--before", before, "--after", after, *map(str, args)]
    if subprocess.run(cmd).returncode: sys.exit("esptool failed. Is the ESP-IDF environment active, and is nothing else using the port?")


def digest(path):
    with open(path, "rb") as f: return hashlib.file_digest(f, "sha256").hexdigest()


def partitions(table):
    out = []
    for i in range(0, len(table) - 31, 32):
        if table[i:i + 2] != b"\xaa\x50": break
        kind, sub, at, size = struct.unpack("<BBII", table[i + 2:i + 12])
        out.append((kind, sub, at, size, table[i + 12:i + 28].split(b"\0")[0].decode(errors="replace")))
    return out


def check_layout(parts):
    """What we overwrite may hold apps or nothing at all, never data, and must end exactly where the next partition starts."""
    if not any(k == 0 and s == 0 and at == PROGRAM_AT for k, s, at, *_ in parts): sys.exit("Unknown layout: no factory app at 0x10000. Nothing written.")
    for kind, _, start, size, name in parts:
        inside = start < END and start + size > PROGRAM_AT
        if size and inside and (kind != 0 or start < PROGRAM_AT or start + size > END): sys.exit(f"Unknown layout: '{name}' at {start:#x} is in the way. Nothing written.")
    if not any(size and at == END for _, _, at, size, _ in parts): sys.exit(f"Unknown layout: no partition starts at {END:#x}. Nothing written.")


def backup(o):
    port = find_port(o.port)
    BACKUPS.mkdir(mode=0o700, exist_ok=True)
    out = BACKUPS / time.strftime("badge-%Y%m%d-%H%M%S.bin")
    part = out.with_suffix(".part")
    esptool(port, "read_flash", 0, SIZE, part)
    if part.stat().st_size != SIZE: sys.exit("Incomplete backup, try again.")
    esptool(port, "verify_flash", 0, part)
    part.chmod(0o600)
    part.rename(out)
    out.with_suffix(".sha256").write_text(digest(out) + "\n")
    print(f"\nBackup complete and identical to the badge: {out}\nKeep it private, and keep a second copy somewhere else.")


def good_backup(path):
    files = [Path(path)] if path else sorted(BACKUPS.glob("*.bin"))
    if not files or not files[0].is_file(): sys.exit("No backup found. Run: python3 tools/flash.py backup")
    f = files[0]                            # the oldest one: the badge as it came
    note = f.with_suffix(".sha256")
    if f.stat().st_size != SIZE: sys.exit(f"{f} is not a full 32 MB backup.")
    if not note.is_file() or note.read_text().split()[0] != digest(f): sys.exit(f"{f} does not match its .sha256 file.")
    print(f"Backup OK: {f}")
    return f


def write(o):
    todo = []
    if not o.pictures_only:
        app = Path(o.program)
        if not app.is_file(): sys.exit(f"{app} is missing. Build it first: cd firmware && idf.py build")
        if app.stat().st_size > VIEWS_AT - PROGRAM_AT or app.read_bytes()[:1] != b"\xe9": sys.exit(f"{app} is not a usable program.")
        todo += [hex(PROGRAM_AT), app]
    if not o.program_only:
        if not o.views: sys.exit("Which pictures? Example: python3 tools/flash.py write build/views.bin")
        v = Path(o.views)
        if not v.is_file() or v.read_bytes()[:4] != b"HBV2" or v.stat().st_size > END - VIEWS_AT: sys.exit(f"{v} is not a usable views file.")
        todo += [hex(VIEWS_AT), v]
    with open(good_backup(o.backup), "rb") as f: f.seek(0x8000); old = f.read(0x1000)
    check_layout(partitions(old))
    port = find_port(o.port)
    with tempfile.TemporaryDirectory() as d:
        now = Path(d) / "now"
        esptool(port, "read_flash", 0x8000, 0x8000, now, after="no_reset")
        now = now.read_bytes()
    if now[:0x1000] != old: sys.exit("The badge's partition table differs from the backup. Nothing written.")
    if any(now[k:k + 4] != b"\xff" * 4 for k in (0x6000, 0x7000)):
        sys.exit("The badge is set to start one of its apps. Go back to the launcher's home screen and try again. Nothing written.")
    esptool(port, "write_flash", *todo, before="no_reset", after="no_reset")
    esptool(port, "verify_flash", *todo, before="no_reset")
    print("\nWritten, verified and started.")


def log(o):
    import serial
    s = serial.Serial(); s.port, s.baudrate, s.timeout = find_port(o.port), 115200, 1
    s.dtr = s.rts = False                   # do not restart the badge
    s.open()
    try:
        while True:
            line = s.readline().decode(errors="replace").rstrip()
            if line: print(line)
    except KeyboardInterrupt: pass


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port")
    sub = ap.add_subparsers(dest="what", required=True)
    sub.add_parser("backup").set_defaults(run=backup)
    w = sub.add_parser("write"); w.set_defaults(run=write)
    w.add_argument("views", nargs="?")
    w.add_argument("--program", default=ROOT / "firmware/build/holo_badge.bin")
    w.add_argument("--backup", help="backup to check against (default: the oldest in backups/)")
    g = w.add_mutually_exclusive_group()
    g.add_argument("--program-only", action="store_true"); g.add_argument("--pictures-only", action="store_true")
    sub.add_parser("log").set_defaults(run=log)
    o = ap.parse_args()
    o.run(o)


if __name__ == "__main__": main()
