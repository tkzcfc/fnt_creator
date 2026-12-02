#!/usr/bin/env python3
"""Export real atlases and check automatic spacing using BMFont metrics and pixels.

Usage: python3 tools/test_font_spacing.py path/to/fnt_creator
The executable needs its usual runtime libraries; an OpenGL display is optional.
"""
import copy
import json
import pathlib
import subprocess
import sys
import tempfile
import unittest

from cocos_layout_sim import ink_box, parse_fnt, read_png
import argparse


class FontSpacingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.executable = pathlib.Path(sys.argv[1]).resolve()
        cls.font = pathlib.Path(__file__).resolve().parents[1] / 'example/montserrat_bold.ttf'

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix='fnt_spacing_test_')
        self.addCleanup(self.tmp.cleanup)
        self.counter = 0
        self.config = {
            'use_gpu': False, 'power_of_two': False, 'max_width': 2048,
            'text_style': {
                'font_size': 40, 'color': '#FFFFFFFF', 'background_color': '#00000000',
                'outline_thickness': 5, 'outline_color': '#204060FF',
                'shadows': [{'offsetx': 7, 'offsety': 12, 'blur_radius': 4, 'color': '#000000C0'}],
                'outline_shadows': [{'offsetx': -3, 'offsety': -5, 'blur_radius': 3, 'color': '#FF00FFFF'}],
            },
            'pages': [{'text': 'HeloW0123456789 gj', 'fonts': [str(self.font)]}],
        }

    def export(self, config):
        self.counter += 1
        base = pathlib.Path(self.tmp.name) / str(self.counter)
        config = copy.deepcopy(config)
        config['output_file'] = str(base.with_suffix('.fnt'))
        path = base.with_suffix('.json')
        path.write_text(json.dumps(config), encoding='utf-8')
        result = subprocess.run([str(self.executable), str(path)], capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        _, common, pages, chars = parse_fnt(base.with_suffix('.fnt'))
        images = [read_png(base.parent / page) for page in pages]
        return common, chars, images

    def ink(self, exported):
        _, chars, images = exported
        args = argparse.Namespace(alpha=1, color=None, tol=0)
        boxes = {}
        for cid, glyph in chars.items():
            box = ink_box(images[glyph['page']][2], glyph, args)
            if box:
                left, top, right, bottom = box
                boxes[cid] = (left + glyph['xoffset'], top + glyph['yoffset'],
                              right + glyph['xoffset'], bottom + glyph['yoffset'])
        return boxes

    def test_legacy_and_explicit_manual_mode_match(self):
        legacy = self.export(self.config)
        self.config.update(auto_spacing=False, auto_line_height=False)
        self.assertEqual(legacy, self.export(self.config))

    def test_plain_text_keeps_original_font_metrics(self):
        self.config['text_style'].update(outline_thickness=0, shadows=[], outline_shadows=[])
        manual = self.export(self.config)
        self.config.update(auto_spacing=True, auto_line_height=True)
        self.assertEqual(manual, self.export(self.config))

    def test_effects_fit_between_glyphs_and_lines(self):
        manual = self.export(self.config)
        self.config.update(auto_spacing=True, auto_line_height=True)
        auto = self.export(self.config)
        common, chars, images = auto
        self.assertEqual(images, manual[2], 'automatic layout must preserve the rendered atlas')
        self.assertGreater(common['lineHeight'], manual[0]['lineHeight'])
        boxes = self.ink(auto)
        for cid, (left, top, right, bottom) in boxes.items():
            self.assertGreater(chars[cid]['xadvance'], manual[1][cid]['xadvance'])
            self.assertGreaterEqual(top, 0, f'{chr(cid)} extends above the line')
            self.assertLessEqual(bottom, common['lineHeight'], f'{chr(cid)} extends below the line')
            for next_id, next_box in boxes.items():
                gap = chars[cid]['xadvance'] + next_box[0] - right
                self.assertGreaterEqual(gap, 0, f'{chr(cid)}{chr(next_id)} effects overlap by {-gap}px')
        self.assertEqual(chars[32]['xadvance'], manual[1][32]['xadvance'], 'spaces keep their original advance')

    def test_manual_adjustments_are_added_to_automatic_values(self):
        self.config.update(auto_spacing=True, auto_line_height=True)
        auto = self.export(self.config)
        self.config.update(glyph_padding_xadvance=7, glyph_padding_yadvance=4, line_spacing=9)
        adjusted = self.export(self.config)
        self.assertEqual(adjusted[0]['lineHeight'], auto[0]['lineHeight'] + 9)
        self.assertEqual(adjusted[0]['base'], auto[0]['base'])
        for cid, glyph in auto[1].items():
            self.assertEqual(adjusted[1][cid]['xadvance'], glyph['xadvance'] + 7)
            self.assertEqual(adjusted[1][cid]['yoffset'], glyph['yoffset'] + 4)

    def test_horizontal_and_vertical_recommendations_are_independent(self):
        manual = self.export(self.config)
        self.config['auto_spacing'] = True
        horizontal = self.export(self.config)
        self.assertEqual(horizontal[0], manual[0])
        for cid, glyph in manual[1].items():
            self.assertEqual(horizontal[1][cid]['yoffset'], glyph['yoffset'])
        self.config.update(auto_spacing=False, auto_line_height=True)
        vertical = self.export(self.config)
        for cid, glyph in manual[1].items():
            self.assertEqual(vertical[1][cid]['xadvance'], glyph['xadvance'])
            self.assertEqual(vertical[1][cid]['xoffset'], glyph['xoffset'])

    def test_fixed_width_and_all_page_line_bounds(self):
        self.config.update(auto_spacing=True, auto_line_height=True)
        self.config['pages'][0]['fixed_width_alignment'] = True
        self.config['pages'].append({'text': 'Q', 'fonts': [str(self.font)]})
        result = self.export(self.config)
        self.assertEqual(len({g['xadvance'] for g in result[1].values() if g['page'] == 0}), 1)
        for top_bottom in self.ink(result).values():
            self.assertGreaterEqual(top_bottom[1], 0)
            self.assertLessEqual(top_bottom[3], result[0]['lineHeight'])


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    unittest.main(argv=[sys.argv[0]], verbosity=2)
