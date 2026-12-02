#!/usr/bin/env python3
"""Exercise text_file through the real CLI, including project-relative paths.

Usage: python3 tools/test_text_source_cli.py path/to/fnt_creator
"""
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest


class TextSourceCliTests(unittest.TestCase):
    executable = None

    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix='fnt_text_source_cli_')
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.project = self.root / 'project'
        self.project.mkdir()
        self.other_cwd = self.root / 'unrelated'
        self.other_cwd.mkdir()
        source_dir = self.project / '文字'
        source_dir.mkdir()
        self.source = source_dir / '字符.txt'
        self.source.write_text('CABAC\n B', encoding='utf-8')
        self.output = self.project / 'font.fnt'
        self.config_path = self.project / 'project.json'
        font = Path(__file__).resolve().parents[1] / 'example' / 'montserrat_bold.ttf'
        self.page = {'text_file': '文字/字符.txt', 'fonts': [str(font)]}
        self.config = {
            'output_file': str(self.output), 'use_gpu': False,
            'text_style': {'font_size': 24, 'color': '#FFFFFFFF'},
            'pages': [self.page],
        }

    def export(self, success=True):
        self.config_path.write_text(json.dumps(self.config, ensure_ascii=False), encoding='utf-8')
        result = subprocess.run(
            [str(self.executable), str(self.config_path)], cwd=self.other_cwd,
            capture_output=True, encoding='utf-8', errors='replace', timeout=30)
        if success:
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            data = self.output.read_text(encoding='utf-8')
            return [(int(cp), int(page)) for cp, page in re.findall(
                r'^char id=(\d+).*?\bpage=(\d+)', data, re.M)]
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        return result

    def test_file_only_relative_to_project_and_source_unchanged(self):
        original = b'\xef\xbb\xbfCABAC\r\n B'
        self.source.write_bytes(original)
        self.assertEqual(self.export(), [(ord(cp), 0) for cp in 'CAB '])
        self.assertEqual(self.source.read_bytes(), original)
        self.assertFalse((self.other_cwd / 'font.fnt').exists())

    def test_latest_file_content_is_exported(self):
        self.assertEqual(self.export(), [(ord(cp), 0) for cp in 'CAB '])
        self.source.write_text('ZYZYXX', encoding='utf-8')
        self.assertEqual(self.export(), [(ord(cp), 0) for cp in 'ZYX'])

    def test_missing_file_prevents_any_partial_output(self):
        second = self.project / 'second.txt'
        second.write_text('ZYZ', encoding='utf-8')
        self.config['pages'].append(dict(self.page, text_file='second.txt'))
        self.assertEqual(self.export(), [(ord(cp), p) for p, text in enumerate(('CAB ', 'ZY')) for cp in text])
        artifacts = [self.output, self.project / 'font0.png', self.project / 'font1.png']
        before = {path: path.read_bytes() for path in artifacts}
        self.source.write_text('XYX', encoding='utf-8')
        second.unlink()
        result = self.export(success=False)
        self.assertIn('second.txt', result.stderr)
        self.assertEqual({path: path.read_bytes() for path in artifacts}, before)

    def test_legacy_inline_configuration_still_works(self):
        self.page.pop('text_file')
        self.page['text'] = 'BAABZ'
        self.page['chars'] = [ord('X'), ord('B'), ord('X')]
        self.assertEqual(self.export(), [(ord(cp), 0) for cp in 'XBAZ'])


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    TextSourceCliTests.executable = Path(sys.argv[1]).resolve()
    unittest.main(argv=[sys.argv[0]])
