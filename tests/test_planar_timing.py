import struct
import unittest
from planar_timing import analyze, N, SCENES


def capture(first=(250, 80, 1, 0)):
    header = struct.pack(">4H", 0x424e, 1, len(SCENES), N)
    return (header + struct.pack(">4H", *first)
            + struct.pack(">4H", 250, 80, 1, 0)*(N*len(SCENES)-1))


class Timing(unittest.TestCase):
    def test_wrap(self):
        run = analyze(capture())
        self.assertEqual(run["rects"]["mean_lines"], 142)
        self.assertEqual(run["mixed"]["missed"], 0)

    def test_overrun(self):
        run = analyze(capture((251, 250, 1, 0)))
        self.assertEqual(run["rects"]["missed"], 1)
        self.assertEqual(run["rects"]["max_lines"], 311)

    def test_invalid_captures(self):
        for body in (capture()[:-1], capture()+b"x", b"XX"+capture()[2:]):
            with self.assertRaises(ValueError):
                analyze(body)

    def test_invalid_timing_and_bad_pixels(self):
        for frame in ((249, 81, 1, 0), (250, 312, 1, 0), (250, 0, 1, 0),
                      (250, 80, 0, 0), (250, 80, 4, 0), (250, 80, 1, 1)):
            with self.subTest(frame=frame), self.assertRaises(ValueError):
                analyze(capture(frame))


if __name__ == "__main__":
    unittest.main()
