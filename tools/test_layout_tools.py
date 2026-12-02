#!/usr/bin/env python3
"""Regression tests for incomplete or invalid BMFont validation results (stdlib only)."""
import argparse
import contextlib
import copy
import io
import pathlib
import tempfile
import unittest
from unittest.mock import patch

import cocos_layout_sim as sim
import check_glyph_edges as edges


class LayoutToolTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix='fnt_layout_test_')
        self.addCleanup(self.tmp.cleanup)
        self.path = pathlib.Path(self.tmp.name) / 'font.fnt'
        self.valid_fnt = (
            'info size=40\n'
            'common lineHeight=49 base=39 scaleW=3 scaleH=3 pages=1\n'
            'page id=0 file="font.png"\n'
            'chars count=1\n'
            'char id=65 x=0 y=0 width=3 height=3 xoffset=-2 yoffset=-4 xadvance=40 page=0\n'
        )
        self.path.write_text(self.valid_fnt)
        self.image = (3, 3, [bytearray(12) for _ in range(3)])
        self.image[2][1][4:8] = b'\xff\xff\xff\xff'
        self.args = argparse.Namespace(alpha=200, color=None, tol=55, spacing_x=0)
        self.item = {'ch': 'A', 'pen': 0, 'ink': {
            'left': -1, 'right': 0, 'rel_left': -1, 'rel_right': 0, 'top': -3, 'bottom': -41}}

    def compare(self, a, b):
        with contextlib.redirect_stdout(io.StringIO()):
            return sim.compare(a, b, 1)

    def test_matching_visible_positions(self):
        self.assertTrue(self.compare([self.item], [self.item]))
        moved = copy.deepcopy(self.item)
        moved['ink']['top'] += 1
        self.assertTrue(self.compare([self.item], [moved]))
        moved['ink']['top'] += 1
        self.assertFalse(self.compare([self.item], [moved]))

    def test_empty_and_unequal_lengths_fail(self):
        for a, b in (([], []), ([self.item], []),
                     ([self.item], [self.item, self.item])):
            with self.subTest(a=len(a), b=len(b)):
                self.assertFalse(self.compare(a, b))

    def test_character_mismatch_fails(self):
        self.assertFalse(self.compare([self.item], [dict(self.item, ch='B')]))

    def test_visible_glyph_disappearance_fails_in_both_directions(self):
        blank = dict(self.item, ink=None)
        for a, b in ((self.item, blank), (blank, self.item), (blank, blank)):
            self.assertFalse(self.compare([a], [b]))

    def test_advance_changes_are_detected(self):
        self.assertFalse(self.compare([self.item], [dict(self.item, pen=2)]))

    def test_missing_character_cannot_be_skipped(self):
        with patch.object(sim, 'read_png', return_value=self.image):
            with self.assertRaisesRegex(ValueError, 'not in fnt'):
                sim.simulate(self.path, 'A测', self.args)

    def test_disappeared_pixels_fail_simulation(self):
        blank = (3, 3, [bytearray(12) for _ in range(3)])
        with patch.object(sim, 'read_png', return_value=blank):
            with self.assertRaisesRegex(ValueError, 'no visible pixels'):
                sim.simulate(self.path, 'A', self.args)

    def test_visible_simulation_and_transparent_cell_edges(self):
        with patch.object(sim, 'read_png', return_value=self.image):
            _, result = sim.simulate(self.path, 'A', self.args)
            self.assertEqual(result, [self.item])
        with patch.object(edges, 'read_png', return_value=self.image):
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertTrue(edges.check_fnt(self.path, 0, False))
                self.image[2][0][3] = 255
                self.assertFalse(edges.check_fnt(self.path, 0, False))

    def test_invalid_fnt_metadata_is_rejected(self):
        invalid = {
            'empty': 'common lineHeight=0 base=0 pages=0\n',
            'wrong_count': self.valid_fnt.replace('count=1', 'count=2'),
            'repeated_count': self.valid_fnt + 'chars count=1\n',
            'duplicate_char': self.valid_fnt + self.valid_fnt.splitlines()[-1] + '\n',
            'wrong_page_id': self.valid_fnt.replace('page id=0', 'page id=1'),
            'wrong_char_page': self.valid_fnt.replace('page=0', 'page=1'),
            'negative_cell': self.valid_fnt.replace('width=3', 'width=-1'),
        }
        for name, content in invalid.items():
            with self.subTest(name=name):
                self.path.write_text(content)
                with self.assertRaises(ValueError):
                    sim.parse_fnt(self.path)


if __name__ == '__main__':
    unittest.main()
