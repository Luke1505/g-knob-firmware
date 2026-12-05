import importlib.util
import os
import unittest

spec = importlib.util.spec_from_file_location("pc_helper", os.path.join(os.path.dirname(__file__), "pc-helper.py"))
pc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pc)


class PcHelperTest(unittest.TestCase):
    def test_wpctl_output(self):
        self.assertEqual(pc.parse_volume("Volume: 0.45\n"), (45, False))
        self.assertEqual(pc.parse_volume("Volume: 1.00 [MUTED]\n"), (100, True))
        self.assertEqual(pc.parse_volume(""), (None, False))

    def test_payload(self):
        out = {"playerctl": "Playing\tKünstler\tEin Titel\n", "sink": "Volume: 0.30\n", "source": "Volume: 0.50 [MUTED]\n"}
        self.assertEqual(pc.payload(out), {"state": "Playing", "artist": "Künstler", "title": "Ein Titel",
                                           "vol": "30", "mic": "1"})
        self.assertEqual(pc.payload({"playerctl": "", "sink": "", "source": ""}),
                         {"state": "", "artist": "", "title": "", "vol": "-1", "mic": "0"})


if __name__ == "__main__":
    unittest.main()
