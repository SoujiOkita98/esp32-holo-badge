"""Compile the badge's C headers for this computer and call them from Python."""
import ctypes, os, struct, subprocess, tempfile
from pathlib import Path
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
F, I, P = ctypes.c_float, ctypes.c_int, ctypes.c_void_p


def build():
    d = tempfile.mkdtemp()
    lib = os.path.join(d, "sim.so")
    subprocess.run([os.environ.get("CC", "cc"), "-O2", "-Wall", "-fsanitize=undefined", "-fno-sanitize=alignment", "-fno-sanitize-recover=all", "-shared", "-fPIC",
                    "-I", ROOT / "firmware/main", ROOT / "tests/sim.c", "-o", lib, "-lm"], check=True)
    s = ctypes.CDLL(lib)
    s.sim_init.argtypes = [P, I]
    s.sim_burst.argtypes = [F, F, F]
    s.sim_blend.argtypes = [P, P, P, P, I, I, I, P]
    s.sim_frame.argtypes = [P, I, I, I, F, F, F, F, F, P]
    s.sim_motion.argtypes = [P, P, F, P]
    return s


class Views:
    """A views file, drawn by the badge's own code."""
    def __init__(self, sim, path):
        self.data = np.fromfile(path, np.uint8)
        magic, self.nx, self.ny, self.raw, self.stride, self.sx, self.sy, self.n, self.at = struct.unpack("<4sIIIIffII", self.data[:36].tobytes())
        if magic != b"HBV2": raise SystemExit(f"{path} is not a views file")
        self.sim, self.pixels = sim, self.data[4096:self.at].copy()
        self.flakes = self.data[self.at:].copy()
        if len(self.flakes) != self.n * 12 or sim.sim_init(self.flakes.ctypes.data, self.n): raise SystemExit("bad glitter table")

    def frame(self, tx=0., ty=0., band=9.):
        gx, gy = (np.clip(t / s + (n - 1) / 2, 0, n - 1) for t, s, n in ((tx, self.sx, self.nx), (ty, self.sy, self.ny)))
        o = np.zeros(360 * 360, np.uint16)
        self.sim.sim_frame(self.pixels.ctypes.data, self.nx, self.ny, self.stride, self.sx, self.sy, gx, gy, band, o.ctypes.data)
        p = o.byteswap().reshape(360, 360).astype(int)
        return np.dstack([(p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31]).astype(np.uint8)
