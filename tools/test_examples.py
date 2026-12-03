#!/usr/bin/env python3
"""Export repository examples unchanged from an unrelated working directory.

Usage: python3 tools/test_examples.py path/to/fnt_creator
No special fonts, display server, Pillow or other third-party Python packages
are required. The Unicode fallback example warns about unavailable non-ASCII
characters, while its ASCII characters remain mandatory.
"""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest

from cocos_layout_sim import ink_box, parse_fnt, read_png


EXAMPLES = (
    'config.json',
    '01-font-sources.json',
    '02-character-mappings.json',
    '03-text-file.json',
    '04-text-effects.json',
    '05-layout-debug.json',
    '06-unicode-fallback.json',
    '07-multiple-pages.json',
    '08-unicode-escapes.json',
    '99-all-features.json',
)
DEFAULT_TEXT = '0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ!№;%:?*()_+-=.,/|"\'@#$^&{}[] '


def read_config(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))


def page_source_ids(page, config_dir):
    """Mirror the documented input order, independently of export's resolver."""
    if page.get('text_file'):
        text = (config_dir / page['text_file']).read_text(encoding='utf-8-sig')
    else:
        text = page.get('text', DEFAULT_TEXT)
    result = []
    seen = set()
    for cp in list(page.get('chars', [])) + [ord(character) for character in text]:
        if cp in (ord('\r'), ord('\n')) or cp in seen:
            continue
        seen.add(cp)
        result.append(cp)
    return result


def expected_pages(config, config_dir):
    seen = set()
    result = []
    for page in config['pages']:
        ids = []
        for cp in page_source_ids(page, config_dir):
            if cp not in seen:
                seen.add(cp)
                ids.append(cp)
        result.append((page, ids))
    return result


def power_of_two(value):
    return value > 0 and value & (value - 1) == 0


class ExampleTests(unittest.TestCase):
    executable = None
    repository = Path(__file__).resolve().parents[1]
    example_dir = repository / 'example'

    def export(self, config_path, directory):
        config = read_config(config_path)
        output = Path(config['output_file'])
        self.assertFalse(output.is_absolute(), 'Examples must use portable relative output paths')
        stem = str(output)
        if stem.lower().endswith('.fnt'):
            stem = stem[:-4]
        fnt = (directory / (stem + '.fnt')).resolve()
        self.assertTrue(fnt.is_relative_to(directory.resolve()), 'Example output escapes temporary working directory')
        fnt.parent.mkdir(parents=True, exist_ok=True)
        # Run the actual repository configuration, not a rewritten copy. Only
        # output_file is interpreted against CWD; fonts/text_file are project-relative.
        process = subprocess.run(
            [str(self.executable), str(config_path.resolve())], cwd=directory,
            capture_output=True, encoding='utf-8', errors='replace', timeout=40)
        self.assertEqual(process.returncode, 0, config_path.name + '\n' + process.stdout + process.stderr)
        self.assertTrue(fnt.is_file(), config_path.name + ': CLI did not produce its FNT in temporary CWD')
        info, common, pages, chars = parse_fnt(fnt)
        images = [read_png(fnt.parent / page) for page in pages]
        return config, info, common, chars, images

    def verify_export(self, name, config, info, common, chars, images):
        optional_unicode = name == '06-unicode-fallback.json'
        expected = expected_pages(config, self.example_dir)
        source_ids = [cp for _, ids in expected for cp in ids]
        if optional_unicode:
            mandatory = {cp for cp in source_ids if cp < 128}
            self.assertTrue(mandatory, 'Unicode fallback example needs a portable ASCII minimum')
            self.assertTrue(mandatory.issubset(chars), 'Unicode fallback example lost mandatory ASCII characters')
            missing = [cp for cp in source_ids if cp not in chars]
            if missing:
                print('warning: optional system-font coverage unavailable for ' +
                      ', '.join(f'U+{cp:04X}' for cp in missing), flush=True)
            self.assertTrue(set(chars).issubset(source_ids), 'Fallback example introduced unexpected glyph IDs')
        else:
            self.assertEqual(set(chars), set(source_ids), name + ': source glyph coverage differs')
        actual_expected = [(page, [cp for cp in ids if cp in chars]) for page, ids in expected]
        actual_expected = [(page, ids) for page, ids in actual_expected if ids]
        self.assertEqual(list(chars), [cp for _, ids in actual_expected for cp in ids],
                         name + ': chars/text/text_file first-occurrence order or deduplication changed')
        self.assertEqual(len(images), len(actual_expected), name + ': nonempty source page count differs')
        self.assertGreater(common['lineHeight'], 0)
        self.assertGreater(common['base'], 0)
        self.assertEqual(int(info['size']), config.get('text_style', {}).get('font_size', 30))
        self.assertEqual(common['scaleW'], max(image[0] for image in images))
        self.assertEqual(common['scaleH'], max(image[1] for image in images))
        self.assertEqual(int(info['unicode']), 1)
        alpha = argparse.Namespace(alpha=1, color=None, tol=0)
        for index, ((page, ids), (width, height, pixels)) in enumerate(zip(actual_expected, images)):
            self.assertGreater(width, 0)
            self.assertGreater(height, 0)
            self.assertLessEqual(width, config.get('max_width', 4096))
            if config.get('power_of_two', True):
                self.assertTrue(power_of_two(width) and power_of_two(height),
                                name + ': power_of_two atlas dimension is not a power of two')
            glyphs = [chars[cp] for cp in ids]
            if page.get('fixed_width_alignment', False):
                self.assertEqual(len({glyph['xadvance'] for glyph in glyphs}), 1,
                                 name + ': fixed-width page has inconsistent advances')
                self.assertEqual(len({glyph['width'] for glyph in glyphs}), 1,
                                 name + ': fixed-width page has inconsistent cell widths')
            replacements = {ord(row['character']): row.get('text') or row['character']
                            for row in page.get('character_mappings', [])}
            for cp in ids:
                glyph = chars[cp]
                self.assertEqual(glyph['page'], index, name + ': wrong output page assignment')
                self.assertGreater(glyph['xadvance'], 0, name + ': glyph has no cursor advance')
                self.assertLessEqual(glyph['x'] + glyph['width'], width, name + ': glyph extends beyond atlas width')
                self.assertLessEqual(glyph['y'] + glyph['height'], height, name + ': glyph extends beyond atlas height')
                rendered = replacements.get(cp, chr(cp))
                if not rendered.isspace():
                    self.assertIsNotNone(ink_box(pixels, glyph, alpha),
                                         name + f': source U+{cp:04X} has no visible rendered pixels')

        if name == '02-character-mappings.json':
            long_mappings = [(ord(row['character']), row.get('text', ''))
                             for page in config['pages'] for row in page.get('character_mappings', [])
                             if len(row.get('text', '')) >= 5]
            self.assertTrue(long_mappings, 'Mapping example must demonstrate a replacement such as Hello')
            for source, _ in long_mappings:
                self.assertIn(source, chars, 'Mapping example lost the original source character ID')
                self.assertGreater(chars[source]['xadvance'], int(info['size']) * 1.5,
                                   'Multitext mapping advance looks like a single original character')
        if name == '08-unicode-escapes.json':
            self.assertEqual(list(chars), [0x2605, ord('A'), ord('B'), ord('C'), 0x4E2D, 0x1F60A],
                             'Unicode escapes must produce source Unicode IDs, not literal escape characters')
            self.assertNotIn(ord('\\'), chars, 'JSON escape was rendered as a literal backslash')
            self.assertNotIn(ord('u'), chars, 'JSON escape was rendered as a literal u')
        if name == '03-text-file.json':
            self.assertTrue(any(page.get('text_file') and page.get('chars') for page in config['pages']),
                            'Text file example must exercise chars before file contents')
        if name == '07-multiple-pages.json':
            self.assertGreaterEqual(len(images), 2, 'Multiple-pages example exported fewer than two pages')

    def test_original_examples_export_from_unrelated_cwd(self):
        sources = [self.example_dir / name for name in EXAMPLES]
        for path in sources:
            self.assertTrue(path.is_file(), 'Missing documented example: ' + str(path))
        source_files = set(sources)
        for path in sources:
            for page in read_config(path)['pages']:
                if page.get('text_file'):
                    source_files.add((path.parent / page['text_file']).resolve())
        original = {path: path.read_bytes() for path in source_files}
        try:
            with tempfile.TemporaryDirectory(prefix='fnt_examples_') as temporary:
                for path in sources:
                    with self.subTest(example=path.name):
                        directory = Path(temporary) / path.stem
                        directory.mkdir()
                        config, info, common, chars, images = self.export(path, directory)
                        self.verify_export(path.name, config, info, common, chars, images)
        finally:
            for path, content in original.items():
                self.assertEqual(path.read_bytes(), content, 'CLI changed an example/source file: ' + str(path))

    def test_unicode_escape_example_keeps_literal_json_notation(self):
        path = self.example_dir / '08-unicode-escapes.json'
        self.assertTrue(path.is_file(), 'Missing JSON Unicode-escape example')
        raw = path.read_text(encoding='utf-8-sig')
        self.assertIn(r'\u0041', raw, 'Example lost its literal four-digit BMP Unicode escape')
        self.assertIn(r'\u4e2d', raw.lower(), 'Example lost its literal CJK Unicode escape')
        self.assertIn(r'\ud83d\ude0a', raw.lower(), 'Example lost its literal UTF-16 surrogate-pair escape')
        self.assertNotIn('中', raw, 'Use a literal JSON escape for CJK in this example')
        self.assertNotIn('😊', raw, 'Use a literal JSON surrogate pair for Emoji in this example')
        # Source mapping and replacement values should teach the same escape
        # syntax as the page text, rather than silently switching to UTF-8.
        literals = re.findall(r'"(?:character|text)"\s*:\s*"([^"\\]*(?:\\.[^"\\]*)*)"', raw)
        self.assertTrue(literals, 'Unicode escape example has no text or mapping strings')
        for value in literals:
            self.assertRegex(value, r'^(?:\\u[0-9a-fA-F]{4})+$',
                             'Text and mapping strings must remain literal four-digit JSON escapes')
        decoded = json.loads(raw)
        self.assertEqual(decoded['pages'][0]['text'], 'ABC中😊')
        self.assertEqual(decoded['pages'][0]['chars'], [0x2605])

    def test_comprehensive_example_lists_the_complete_serialized_schema(self):
        path = self.example_dir / '99-all-features.json'
        self.assertTrue(path.is_file(), 'Missing comprehensive example')
        config = read_config(path)
        common_header = (self.repository / 'apps/fnt_creator/Common.h').read_text(encoding='utf-8-sig')

        def complete(value, typename):
            match = re.search(r'AJSON\(\s*' + re.escape(typename) + r'\s*,(.*?)\)', common_header, re.S)
            self.assertIsNotNone(match, 'Cannot locate serialized schema for ' + typename)
            fields = {item.strip() for item in match.group(1).split(',')}
            self.assertEqual(set(value), fields, 'Comprehensive example does not list every ' + typename + ' field')

        def effect(value):
            complete(value, 'TextEffect')
            complete(value['linear_gradient'], 'LinearGradient')
            complete(value['linear_gradient']['begin'], 'Position')
            complete(value['linear_gradient']['end'], 'Position')

        complete(config, 'GenerateConfig')
        self.assertFalse(config['is_draw_debug'], 'Comprehensive example should default to clean rendering')
        style = config['text_style']
        complete(style, 'TextStyle')
        effect(style['effect'])
        effect(style['outline_effect'])
        for shadow in style['shadows'] + style['outline_shadows']:
            complete(shadow, 'TextShadow')
        for page in config['pages']:
            complete(page, 'PageConfig')
            for mapping in page['character_mappings']:
                complete(mapping, 'CharacterMapping')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    ExampleTests.executable = Path(sys.argv[1]).resolve()
    unittest.main(argv=[sys.argv[0]], verbosity=2)
