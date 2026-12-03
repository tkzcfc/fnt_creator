#!/usr/bin/env python3
"""Validate shipped effect presets, optionally exporting each one with the real renderer.

    python3 tools/test_effect_presets.py
    python3 tools/test_effect_presets.py build/Bin/Release/fnt_creator

Uses only the Python standard library. Rendering runs on the CPU, uses the bundled
Montserrat font and keeps all generated files in a temporary directory. The
executable still needs its usual shared libraries; no display is required.
"""
import argparse
import copy
import hashlib
import json
import math
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

from cocos_layout_sim import ink_box, parse_fnt, read_png


ROOT = Path(__file__).resolve().parents[1]
PRESETS = ROOT / 'resources' / 'presets'
BUILTINS = ROOT / 'apps' / 'fnt_creator' / 'BuiltinPresets.cpp'
BUILTIN_RE = re.compile(
    r'constexpr BuiltinPreset k_(\w+)\{\s*"([^"]+)"\s*,\s*"([^"]+)"\s*,\s*"([^"]+)"\s*,\s*'
    r'R"FNT_PRESET\((.*?)\)FNT_PRESET"', re.DOTALL)
COLOR = re.compile(r'#[0-9a-fA-F]{6}(?:[0-9a-fA-F]{2})?\Z')
STYLE_FIELDS = {
    'font_size', 'color', 'blend_mode', 'shadows', 'effect', 'background_color',
    'is_bold', 'is_italic', 'outline_thickness', 'outline_thickness_render_scale',
    'outline_color', 'outline_blend_mode', 'outline_effect', 'outline_shadows',
}
BLEND_MODES = set(('Clear Src Dst SrcOver DstOver SrcIn DstIn SrcOut DstOut '
                  'SrcATop DstATop Xor Plus Modulate Screen Overlay Darken Lighten '
                  'ColorDodge ColorBurn HardLight SoftLight Difference Exclusion '
                  'Multiply Hue Saturation Color Luminosity LastCoeffMode '
                  'LastSeparableMode LastMode Default').split()) | {''}
ADDED_PRESETS = (
    '王者鎏金', '冷光秘银', '赛博霓虹', '草莓软糖', '薄荷冰晶', '熔岩火焰',
    '复古像素', '漫画爆炸', '柔和奶油', '翡翠宝石', '梦幻紫晶', '海盐蓝调',
    '街机双色', '日落橙霞', '极简白字', '纸张剪影',
)


def check(condition, message):
    if not condition:
        raise ValueError(message)


def finite(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value)


def color(value, empty=False):
    check(isinstance(value, str) and (bool(COLOR.fullmatch(value)) or (empty and value == '')),
          f'invalid RGBA color: {value!r}')


def fields(value, allowed, name):
    check(isinstance(value, dict), f'{name} must be an object')
    check(not value.keys() - allowed, f'unknown {name} fields: {value.keys() - allowed}')


def effect(value):
    fields(value, {'effect_type', 'linear_gradient'}, 'effect')
    kind = value.get('effect_type', 'none')
    check(kind in ('none', 'linear_gradient'), f'unknown effect type: {kind!r}')
    if 'linear_gradient' not in value:
        check(kind == 'none', 'active gradient is missing its parameters')
        return
    gradient = value['linear_gradient']
    fields(gradient, {'begin', 'end', 'colors', 'pos'}, 'gradient')
    points = []
    for key, default in (('begin', {'x': 0.5, 'y': 1}), ('end', {'x': 0.5, 'y': 0})):
        point = gradient.get(key, default)
        fields(point, {'x', 'y'}, 'gradient point')
        check(set(point) == {'x', 'y'} and all(finite(v) for v in point.values()),
              'gradient point requires finite x/y')
        points.append(point)
    colors = gradient.get('colors', [])
    positions = gradient.get('pos', [])
    check(isinstance(colors, list) and isinstance(positions, list), 'gradient colors/pos must be arrays')
    for item in colors:
        color(item)
    check(all(finite(p) and 0 <= p <= 1 for p in positions), 'gradient position must be within 0..1')
    check(positions == sorted(positions), 'gradient positions must be sorted')
    # An empty pos means equal spacing. Old inactive gradients can have no colors.
    check(not positions or (len(positions) == len(colors) and len(positions) >= 2),
          'gradient colors and positions must match')
    if kind == 'linear_gradient':
        check(len(colors) >= 2, 'active gradient requires at least two colors')
        check(points[0] != points[1], 'gradient endpoints must differ')


def validate_style(style):
    fields(style, STYLE_FIELDS, 'text_style')
    size = style.get('font_size', 30)
    check(type(size) is int and size > 0, 'font_size must be a positive integer')
    for key in ('color', 'outline_color', 'background_color'):
        if key in style:
            color(style[key], empty=key == 'background_color')
    for key in ('is_bold', 'is_italic'):
        if key in style:
            # Existing presets serialize these as either JSON booleans or 0/1.
            check(type(style[key]) in (bool, int) and style[key] in (0, 1), f'{key} must be a boolean')
    thickness = style.get('outline_thickness', 0)
    check(type(thickness) is int and thickness >= 0, 'outline_thickness must be nonnegative')
    scale = style.get('outline_thickness_render_scale', 2)
    check(finite(scale) and scale > 0, 'outline_thickness_render_scale must be positive')
    for key in ('blend_mode', 'outline_blend_mode'):
        if key in style:
            check(isinstance(style[key], str) and style[key] in BLEND_MODES, f'unknown {key}')
    for key in ('effect', 'outline_effect'):
        if key in style:
            effect(style[key])
    for key in ('shadows', 'outline_shadows'):
        shadows = style.get(key, [])
        check(isinstance(shadows, list), f'{key} must be an array')
        for shadow in shadows:
            fields(shadow, {'offsetx', 'offsety', 'blur_radius', 'color', 'blend_mode'}, 'shadow')
            for axis in ('offsetx', 'offsety'):
                check(type(shadow.get(axis, 0)) is int, 'shadow offsets must be integers')
            blur = shadow.get('blur_radius', 0)
            check(finite(blur) and blur >= 0, 'shadow blur must be finite and nonnegative')
            if 'color' in shadow:
                color(shadow['color'])
            check(isinstance(shadow.get('blend_mode', ''), str) and shadow.get('blend_mode', '') in BLEND_MODES,
                  'unknown shadow blend mode')


def load_presets():
    source = BUILTINS.read_text(encoding='utf-8')
    entries = BUILTIN_RE.findall(source)
    check(bool(entries), 'no built-in presets found in C++ source')
    result = {}
    for _symbol, preset_id, name_zh, _name_en, raw_json in entries:
        try:
            data = json.loads(raw_json)
            check(isinstance(data, dict) and 'text_style' in data, 'preset is missing text_style')
            validate_style(data['text_style'])
            check(preset_id and name_zh, 'built-in preset id and localized name must be nonempty')
            check(name_zh not in result, f'duplicate built-in preset name: {name_zh}')
            result[name_zh] = data['text_style']
        except (ValueError, TypeError) as exc:
            raise ValueError(f'{preset_id}: {exc}') from exc
    return result


class PresetValidationTests(unittest.TestCase):
    def test_all_shipped_presets(self):
        self.assertEqual(len(load_presets()), 26)

    def test_one_editable_localized_json_example_is_shipped(self):
        paths = list(PRESETS.glob('*.json'))
        self.assertEqual([path.name for path in paths], ['example.json'])
        data = json.loads(paths[0].read_text(encoding='utf-8'))
        self.assertEqual(data['name_zh'], '复古像素示例')
        self.assertEqual(data['name_en'], 'Retro Pixel Example')
        validate_style(data['text_style'])

    def test_example_uses_current_config_schema(self):
        example = json.loads((ROOT / 'example' / 'config.json').read_text(encoding='utf-8'))
        self.assertEqual(example.get('schema_version'), 1)

    def test_new_presets_have_expected_backgrounds_and_safe_blending(self):
        presets = load_presets()
        for name in ADDED_PRESETS:
            with self.subTest(preset=name):
                style = presets[name]
                self.assertTrue(40 <= style['font_size'] <= 64)
                background = '#CE626232' if name == '赛博霓虹' else '#00000000'
                self.assertEqual(style['background_color'], background)
                self.assertEqual(style['blend_mode'], 'SrcOver')
                self.assertEqual(style['outline_blend_mode'], 'SrcOver')
                for shadow in style['shadows'] + style['outline_shadows']:
                    self.assertEqual(shadow['blend_mode'], 'SrcOver')

    def test_invalid_effect_parameters_are_rejected(self):
        base = load_presets()['王者鎏金']
        mutations = (
            ('invalid color', lambda s: s.update(color='#xyzxyzff')),
            ('unknown field', lambda s: s.update(outline_thikness=2)),
            ('negative blur', lambda s: s.update(shadows=[{'blur_radius': -1}])),
            ('nan blur', lambda s: s.update(shadows=[{'blur_radius': float('nan')}])),
            ('zero font size', lambda s: s.update(font_size=0)),
            ('unknown effect', lambda s: s['effect'].update(effect_type='glow')),
            ('missing gradient colors', lambda s: s['effect']['linear_gradient'].update(colors=[])),
            ('unsorted gradient', lambda s: s['effect']['linear_gradient'].update(pos=[0, .8, .4, .5, .9, 1])),
            ('mismatched gradient', lambda s: s['effect']['linear_gradient'].update(pos=[0, 1])),
            ('nan coordinate', lambda s: s['effect']['linear_gradient']['begin'].update(x=float('nan'))),
        )
        for name, mutate in mutations:
            with self.subTest(case=name):
                style = copy.deepcopy(base)
                mutate(style)
                with self.assertRaises(ValueError):
                    validate_style(style)


class PresetRenderTests(unittest.TestCase):
    executable = None

    def test_every_preset_exports_visible_unclipped_glyphs(self):
        if self.executable is None:
            self.skipTest('pass the fnt_creator executable to test real FNT/PNG exports')
        font = ROOT / 'example' / 'montserrat_bold.ttf'
        self.assertTrue(font.is_file(), 'the bundled test font is missing')
        sample = 'Fg09 j'
        signatures = set()
        presets = load_presets()
        with tempfile.TemporaryDirectory(prefix='fnt_effect_presets_') as tmp:
            for index, (name, style) in enumerate(presets.items()):
                with self.subTest(preset=name):
                    base = Path(tmp) / str(index)
                    config = {
                        'schema_version': 1,
                        'use_gpu': False, 'power_of_two': False, 'max_width': 2048,
                        'auto_spacing': True, 'auto_line_height': True,
                        'output_file': str(base.with_suffix('.fnt')),
                        'text_style': style,
                        'pages': [{'text': sample, 'fonts': [str(font)]}],
                    }
                    path = base.with_suffix('.json')
                    path.write_text(json.dumps(config, ensure_ascii=False), encoding='utf-8')
                    run = subprocess.run([str(self.executable), str(path)], capture_output=True,
                                         text=True, encoding='utf-8', errors='replace', timeout=30)
                    self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                    _, common, pages, chars = parse_fnt(base.with_suffix('.fnt'))
                    self.assertEqual(len(pages), 1)
                    self.assertEqual(set(chars), set(map(ord, sample)))
                    self.assertGreater(common['lineHeight'], 0)
                    self.assertGreater(common['base'], 0)
                    width, height, rows = read_png(base.parent / pages[0])
                    self.assertEqual((width, height), (common['scaleW'], common['scaleH']))
                    self.assertGreater(width * height, 0)
                    # Ignore the atlas background when measuring glyph ink.
                    background = style.get('background_color') or '#00000000'
                    background_alpha = int(background[7:9], 16) if len(background) == 9 else 255
                    selector = argparse.Namespace(alpha=background_alpha, color=None, tol=0)
                    for char_id, glyph in chars.items():
                        self.assertLessEqual(glyph['x'] + glyph['width'], width)
                        self.assertLessEqual(glyph['y'] + glyph['height'], height)
                        box = ink_box(rows, glyph, selector)
                        if char_id == 32:
                            self.assertIsNone(box, 'space must have no visible ink')
                            continue
                        self.assertIsNotNone(box, f'{name}: {chr(char_id)} has no visible pixels')
                        left, top, right, bottom = box
                        # Every glyph needs a background-only margin so texture sampling cannot clip it.
                        self.assertGreater(left, 0)
                        self.assertGreater(top, 0)
                        self.assertLess(right, glyph['width'])
                        self.assertLess(bottom, glyph['height'])
                    # Normalize F to a small color grid: font-size changes alone should not make
                    # otherwise identical effects count as a diverse preset library.
                    glyph = chars[ord('F')]
                    left, top, right, bottom = ink_box(rows, glyph, selector)
                    pixels = bytearray()
                    for y in range(16):
                        py = glyph['y'] + top + min(bottom - top - 1, (2*y + 1)*(bottom - top)//32)
                        for x in range(16):
                            px = glyph['x'] + left + min(right - left - 1, (2*x + 1)*(right - left)//32)
                            pixels.extend(value // 8 for value in rows[py][px*4:px*4 + 4])
                    signatures.add(hashlib.sha256(pixels).digest())
        self.assertGreaterEqual(len(signatures), len(presets) - 2,
                                'most presets should produce visually distinct effects')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('executable', nargs='?', type=Path, help='optional path to fnt_creator')
    args = parser.parse_args()
    if args.executable is not None:
        PresetRenderTests.executable = args.executable.resolve(strict=True)
    suite = unittest.TestSuite((
        unittest.defaultTestLoader.loadTestsFromTestCase(PresetValidationTests),
        unittest.defaultTestLoader.loadTestsFromTestCase(PresetRenderTests),
    ))
    return 0 if unittest.TextTestRunner(verbosity=2).run(suite).wasSuccessful() else 1


if __name__ == '__main__':
    raise SystemExit(main())
