import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mikro import decide  # noqa: E402


class Pc:
    """Stellt Standardmikrofon, Softwarestumm des Wave:3 und dessen Signal nach."""
    def __init__(self, main=False, soft=False, button=False, stuck=False):
        self.main, self.soft, self.button, self.prev, self.shown = main, soft, button, (None, None), None
        self.stuck = stuck  # Tastenstumm laesst sich nicht aufheben
        self.step()

    def step(self, **change):
        self.__dict__.update(change)
        for _ in range(2):  # zweiter Durchlauf: Folgen der eigenen Aenderung
            level = self.button or self.soft
            self.main, release, kick, self.prev, self.shown = decide(self.prev, self.main, self.soft, level)
            if release:
                self.soft = False
            if kick and not self.stuck:
                self.button = False
        return self.main, self.soft, self.shown


class MikroTest(unittest.TestCase):
    def test_button_mutes_and_unmutes_pc(self):
        pc = Pc()
        self.assertEqual(pc.step(button=True), (True, False, True))
        self.assertEqual(pc.step(button=False), (False, False, False))

    def test_pc_mute_never_touches_wave(self):
        pc = Pc()
        self.assertEqual(pc.step(main=True), (True, False, True))
        self.assertEqual(pc.step(main=False), (False, False, False))

    def test_button_unmutes_after_pc_mute(self):
        pc = Pc()
        pc.step(main=True)
        pc.step(button=True)
        self.assertEqual(pc.step(button=False), (False, False, False))

    def test_pc_unmute_also_releases_the_button(self):
        pc = Pc()
        pc.step(button=True)
        self.assertEqual(pc.step(main=False), (False, False, False))
        self.assertFalse(pc.button)

    def test_stays_muted_if_the_button_cannot_be_released(self):
        pc = Pc(stuck=True)
        pc.step(button=True)
        self.assertEqual(pc.step(main=False), (True, False, True))   # lieber stumm als falsche Anzeige

    def test_start_with_muted_button_mutes_pc(self):
        self.assertEqual(Pc(button=True).step(), (True, False, True))

    def test_leftover_software_mute_is_released_when_pc_unmutes(self):
        pc = Pc(main=True, soft=True)
        self.assertEqual(pc.step(), (True, True, True))              # von selbst wird nichts laut
        self.assertEqual(pc.step(main=False), (False, False, False))

    def test_missing_signal_information_changes_nothing(self):
        self.assertEqual(decide((True, True), True, False, None)[0], True)
        self.assertEqual(decide((True, None), True, False, False)[0], True)  # nach Umstecken nicht laut schalten


if __name__ == "__main__":
    unittest.main()
