"""python3 -m unittest discover tests"""
import sys, unittest
from pathlib import Path
import numpy as np
sys.path[:0] = [str(Path(__file__).parent), str(Path(__file__).resolve().parents[1] / "tools")]
import sim, flash

S = sim.build()
X, Y, Z = np.eye(3)


def turn(axis, deg):
    a = np.radians(deg); x, y, z = axis
    K = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
    return np.eye(3) + np.sin(a) * K + (1 - np.cos(a)) * K @ K


FLAT, UPRIGHT, HAND = np.eye(3), turn(X, 90), turn(X, 45)
STILL = (X, 0)


class Motion(unittest.TestCase):
    """Simulated sensors: a known rotation goes in, the tilt the badge believes comes out."""
    def run_moves(self, pose, moves, bias=(11, 33, 1), gyro_noise=.3, acc_noise=.01, tremor=0, walk=0, hz=50, seed=1):
        rng, dt, pose, out, flags, k = np.random.default_rng(seed), 1 / hz, pose.copy(), [], [], 0
        S.sim_motion_reset(); o = np.zeros(2, np.float32); ph = rng.uniform(0, 6, 3)
        for axis, deg, sec in moves:
            n = round(sec * hz)
            for _ in range(n):
                t = k * dt; k += 1
                step = walk * np.sin(2 * np.pi * 1.9 * t)
                w = np.array(axis) * deg / sec + tremor * np.sin(2 * np.pi * np.array([7.1, 5.3, 8.7]) * t + ph) + np.array([0, 30 * step, 0])
                a = np.linalg.norm(w)
                if a > 1e-9: pose = pose @ turn(w / a, a * dt)
                g = (w + bias + rng.normal(0, gyro_noise, 3)).astype(np.float32)
                acc = (pose.T @ np.array([0, 0, 1 + step]) + rng.normal(0, acc_noise, 3)).astype(np.float32)
                flags.append(S.sim_motion(g.ctypes.data, acc.ctypes.data, dt, o.ctypes.data)); out.append(o.copy())
        return np.array(out), np.array(flags)

    def near(self, got, want, tol): self.assertLess(abs(np.array(got) - want).max(), tol, f"got {got}, want {want}")

    def test_held_tilt_stays(self):
        o, _ = self.run_moves(FLAT, [(*STILL, 1), (Y, 15, .5), (*STILL, 30)])
        self.near(o[80], (15, 0), 1.7); self.near(o[-1], (15, 0), 1.5)
        o, _ = self.run_moves(HAND, [(*STILL, 1), (X, -10, .5), (*STILL, 30)]); self.near(o[-1], (0, -10), 1.5)
    def test_turning_around_while_upright_returns_to_centre(self):
        o, _ = self.run_moves(UPRIGHT, [(*STILL, 1), (Y, 15, .4), (*STILL, 15)])
        self.assertGreater(o[70, 0], 11); self.near(o[-1, 0], 0, 2.5)
    def test_reacts_at_once_after_turning_too_far(self):
        o, _ = self.run_moves(FLAT, [(*STILL, 1), (Y, 70, 1), (Y, -10, .3)])
        self.near(o[99, 0], 17.6, .6); self.near(o[-1, 0], 7.6, 2.5)
    def test_still_means_still(self):
        o, _ = self.run_moves(HAND, [(*STILL, 20)], acc_noise=.06); self.assertLess(o[100:].std(0).max(), .6)
    def test_learns_gyro_error_at_every_start(self):
        shaking = [(ax, s * 25, .35) for _ in range(5) for ax in (X, Y, Z) for s in (1, -1)]
        for bias in ((11, 33, 1), (26, 49, 1), (33, 26, 4)):
            with self.subTest(bias=bias):
                o, _ = self.run_moves(HAND, shaking + [(*STILL, 8), (Y, 8, .3), (*STILL, 5)], bias=bias, acc_noise=.015)
                self.assertLess(np.ptp(o[-150:], 0).max(), 2)
                o, _ = self.run_moves(UPRIGHT, [(*STILL, 1.5), (Y, 15, .4), (*STILL, 12)], bias=bias)
                self.assertGreater(o[90, 0], 10); self.near(o[-1, 0], 0, 1.5)
                o, _ = self.run_moves(FLAT, [(X, s * 20, .3) for _ in range(15) for s in (1, -1)], bias=bias)
                self.near(o[-60:].mean(0), 0, 9)

    CALM = dict(gyro_noise=.15, acc_noise=.003, hz=60)
    def test_pick_up(self):
        _, f = self.run_moves(FLAT, [(*STILL, 6), (X, 50, .7), (*STILL, 3)], **self.CALM); self.assertEqual((f & 1).sum(), 1)
        _, f = self.run_moves(FLAT, [(*STILL, 40)], **self.CALM); self.assertEqual((f & 1).sum(), 0)
    def test_no_false_alarms(self):
        look = [(X, 0, 10)] + [(Y, 20, .5), (Y, -20, .5), (*STILL, 4)] * 5
        _, f = self.run_moves(HAND, look, tremor=2.5, **self.CALM); self.assertEqual((f & 1).sum(), 0, "turning it in the hand")
        _, f = self.run_moves(UPRIGHT, [(*STILL, 40)], tremor=1, walk=.35, **self.CALM); self.assertEqual((f & 3).sum(), 0, "walking")
        _, f = self.run_moves(UPRIGHT, [(*STILL, 3), (X, 30, 1), (*STILL, 5)], **self.CALM); self.assertEqual((f & 2).sum(), 0, "bending over")
    def test_face_down(self):
        _, f = self.run_moves(FLAT, [(*STILL, 3), (X, 180, .8), (*STILL, 3), (X, -60, .5), (*STILL, 1)], **self.CALM)
        self.assertFalse((f[:270] & 2).any()); self.assertTrue(f[400] & 2); self.assertFalse(f[-1] & 2)
    def test_dims_after_two_minutes(self):
        _, f = self.run_moves(FLAT, [(*STILL, 125), (X, 20, .5), (*STILL, 1)], gyro_noise=.15, acc_noise=.003)
        self.assertFalse((f[:115 * 50] & 4).any()); self.assertTrue(f[123 * 50] & 4); self.assertFalse(f[-1] & 4)


class Picture(unittest.TestCase):
    def test_blend_matches_plain_arithmetic(self):
        bay = np.array([[0, 16, 4, 20], [24, 8, 28, 12], [6, 22, 2, 18], [30, 14, 26, 10]])
        rng = np.random.default_rng(3)
        for _ in range(4000):
            n, x, y = int(rng.integers(1, 181)) * 2, int(rng.integers(0, 180)), int(rng.integers(0, 360))
            a, b = sorted(rng.integers(0, 33, 2)); w = np.array([a, b - a, 32 - b], np.uint32)
            p = [rng.integers(0, 65536, n).astype("<u2") for _ in range(3)]; o = np.zeros(n + 2, np.uint16)
            S.sim_blend(*(v.ctypes.data for v in p), w.ctypes.data, n, x, y, o.ctypes.data)
            d = bay[y & 3, (x + np.arange(n)) & 3]
            c = [sum((v.astype(int) >> s & m) * int(k) for v, k in zip(p, w)) + d >> 5 for s, m in ((11, 31), (5, 63), (0, 31))]
            np.testing.assert_array_equal(o[:n].byteswap(), c[0] << 11 | c[1] << 5 | c[2]); self.assertFalse(o[n:].any())

    def flakes(self, n=2400):
        rng = np.random.default_rng(4); f = np.zeros(n, [("x", "<u2"), ("y", "<u2"), ("rest", "u1", 8)])
        a, r = rng.uniform(0, 2 * np.pi, n), 160 * np.sqrt(rng.uniform(0, 1, n))
        f["x"], f["y"], f["rest"] = 180 + r * np.cos(a), 180 + r * np.sin(a), 200
        return np.sort(f, order="y")
    def test_burst_stays_inside_and_ends(self):
        f = self.flakes(); self.assertEqual(S.sim_init(f.ctypes.data, len(f)), 0); S.sim_kick(); r, t = 1, 0
        while r == 1 and t < 9: r = S.sim_burst(.25, .95, 1 / 60); t += 1 / 60
        self.assertEqual(r, 0); self.assertLess(t, 7); self.assertEqual(S.sim_flying(), len(f))
    def test_shaking_again_and_again(self):
        f = self.flakes()
        for s in range(20):
            S.sim_init(f.ctypes.data, len(f))
            for k in range(400):
                if k % (20 + s) == 0: S.sim_kick()
                self.assertGreaterEqual(S.sim_burst(np.sin(k * .1 + s), np.cos(k * .13), (1 + s % 5) / 60), 0)


class Flash(unittest.TestCase):
    """The checks that stand between a wrong file and the badge."""
    def table(self, rows): return b"".join(b"\xaa\x50" + bytes([t, s]) + a.to_bytes(4, "little") + n.to_bytes(4, "little") + name.ljust(20, b"\0") for t, s, a, n, name in rows).ljust(0x1000, b"\xff")
    STOCK = [(1, 2, 0x9000, 0x5000, b"nvs"), (1, 0, 0xe000, 0x2000, b"otadata"), (0, 0, 0x10000, 0x300000, b"factory"), (0, 16, 0x310000, 0x260000, b"ota_0"),
             (0, 17, 0x570000, 0x210000, b"ota_1"), (0, 18, 0xd10000, 0, b"ota_2"), (1, 4, 0xd10000, 0x1000, b"nvs_keys"), (1, 0x99, 0xd32000, 0x230000, b"font_cjk")]
    def check(self, rows): flash.check_layout(flash.partitions(self.table(rows)))
    def test_accepts_the_stock_layout(self): self.check(self.STOCK)
    def test_refuses_anything_else(self):
        for name, rows in {"empty": [], "no app at 0x10000": self.STOCK[:2] + self.STOCK[3:], "data in the way": self.STOCK + [(1, 2, 0x900000, 0x1000, b"data")],
                           "app too long": self.STOCK + [(0, 19, 0xc00000, 0x200000, b"ota_3")], "ends elsewhere": self.STOCK[:6] + self.STOCK[7:]}.items():
            with self.subTest(name), self.assertRaises(SystemExit): self.check(rows)


if __name__ == "__main__": unittest.main()
