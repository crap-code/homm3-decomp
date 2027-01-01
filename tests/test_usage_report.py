#!/usr/bin/env python3
"""The sums of tools/usage_report.py."""
import pathlib
import sys
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'tools'))
import usage_report

LOG = '''0 start 1766400000
0 open 17TTownScreenWindow
1000 device pad
1000 click 17TTownScreenWindow 140
2000 step 17TTownScreenWindow
3000 click 17TTownScreenWindow 154
4000 click 17TTownScreenWindow 143
4000 open 12TSplitWindow
9000 type 12TSplitWindow
10000 split 20 0 1
10000 close 12TSplitWindow
10500 merge 19 1
900000 close 17TTownScreenWindow
900001 click 17TTow'''


class UsageReport(unittest.TestCase):
    def setUp(self):
        self.usage = usage_report.Usage()
        self.usage.read(LOG.splitlines(keepends=True))

    def test_time_belongs_to_the_window_on_top(self):
        town, split = self.usage.visits
        self.assertEqual((split.time, split.presses), (6000, 1))
        # A long pause counts as a minute.
        self.assertEqual((town.time, town.presses), (4000 + 500 + 60000, 4))

    def test_places_and_stacks(self):
        self.assertEqual(self.usage.places['TTownScreenWindow', "visitor's slot"], 2)
        self.assertEqual(self.usage.places['TTownScreenWindow', 'Split'], 1)
        self.assertEqual((self.usage.splits, self.usage.merges), ([1], 1))
        # Split, the free slot and the number.
        self.assertEqual(self.usage.jobs, [(3, 7000)])

    def test_a_report_can_be_read(self):
        self.assertIn('of them 1 with a single creature', self.usage.report())
        self.assertEqual(usage_report.Usage().report(), 'Nothing was logged.\n')


if __name__ == '__main__':
    unittest.main()
