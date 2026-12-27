"""Run with python3 -m unittest tests.test_solo after make build/solo."""
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

from train.solo import SEED_BLOCK, TEST_SEED, selfplay_seed


class SoloTest(unittest.TestCase):
    def test_overnight_deals(self):
        self.assertEqual(selfplay_seed(89), 890_000_001)
        for r in range(500):
            first = selfplay_seed(r)
            last = first + SEED_BLOCK - 2
            self.assertLess(last, selfplay_seed(r + 1))
            self.assertTrue(last < TEST_SEED or first >= TEST_SEED + SEED_BLOCK)

    def test_check_without_full(self):
        text = subprocess.check_output(['build/solo', 'check', '--seed', '500', '--games', '2', '--threads', '1',
                                        '--limit', '2000'], text=True)
        self.assertRegex(text, r'check: [1-9]\d* searches')
        self.assertIn(' 0 missing', text)

    def test_reused_storage(self):
        # Force both completed searches and beam fallbacks. Vary the order
        # in which workers reuse board, transposition and end point storage.
        with tempfile.TemporaryDirectory() as tmp:
            def play(threads):
                out = Path(tmp) / 'deals'
                text = subprocess.check_output(['build/solo', 'eval', '--games', '24', '--full', '2000',
                                                '--width', '8', '--threads', str(threads), '--out', str(out)], text=True)
                counts = re.search(r'([\d.]+) over the limit, (\d+) positions', text)
                self.assertGreater(float(counts[1]), 0)
                self.assertGreater(int(counts[2]), 0)
                return out.read_text().splitlines()

            baseline = play(1)
            self.assertEqual(len(baseline), 24)
            self.assertEqual(baseline, play(4))
