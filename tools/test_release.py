"""Release invariants: versions, complete packages and atomic branch/tag updates."""

from contextlib import contextmanager
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
import zipfile

from package_release import package
from publish_release import commit_version_and_tag, verify_assets
from release_version import next_version, parse_version


@contextmanager
def working_directory(path):
    previous = Path.cwd()
    os.chdir(path)
    try:
        yield
    finally:
        os.chdir(previous)


class VersionTests(unittest.TestCase):
    def test_initial_release_and_numeric_order(self):
        self.assertEqual(next_version('0.0.0', [], 'patch'), '0.0.1')
        self.assertEqual(next_version('0.0.0', ['v0.0.9', 'v0.0.10', 'v0.0.2'], 'patch'), '0.0.11')

    def test_current_file_and_major_minor_resets(self):
        self.assertEqual(next_version('2.3.4', ['v1.0.0'], 'patch'), '2.3.5')
        self.assertEqual(next_version('0.0.0', ['v2.3.4'], 'minor'), '2.4.0')
        self.assertEqual(next_version('0.0.0', ['v2.3.4'], 'major'), '3.0.0')

    def test_unrelated_tags_are_ignored_and_invalid_versions_rejected(self):
        self.assertEqual(next_version('0.0.0', ['v9.0.0-rc1', 'v01.0.0', 'other'], 'patch'), '0.0.1')
        for value in ('1.0', '01.0.0', 'v1.0.0', '1.0.0\n', '1.0.0; echo bad'):
            with self.subTest(value=value), self.assertRaises(ValueError):
                parse_version(value)


class PackageTests(unittest.TestCase):
    def test_packages_and_release_manifest_match_selected_targets(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            binary = root / 'bin'
            (binary / 'locales').mkdir(parents=True)
            (binary / 'locales/es.json').write_text('{}')
            (binary / 'resources/presets').mkdir(parents=True)
            (binary / 'resources/presets/example.json').write_text('{}')
            (binary / 'fnt_creator').write_bytes(b'executable')
            (binary / 'fnt_creator.exe').write_bytes(b'windows executable')
            (binary / 'libasync++.a').write_bytes(b'not for distribution')
            (binary / 'fnt_unicode_tests').write_bytes(b'test binary')
            (binary / 'runtime.dll').write_bytes(b'runtime')
            skia = root / 'skia'
            skia.mkdir()
            (skia / 'LICENSE').write_text('bundled license')
            targets = ['windows-x64', 'linux-arm64']
            for target in targets:
                archive = package(binary, root / 'dist', '1.2.3', target, 'source', skia)
                with zipfile.ZipFile(archive) as zipped:
                    prefix = archive.stem + '/'
                    self.assertIn(prefix + 'example/OFL.txt', zipped.namelist())
                    self.assertIn(prefix + 'runtime.dll', zipped.namelist())
                    self.assertNotIn(prefix + 'libasync++.a', zipped.namelist())
                    self.assertNotIn(prefix + 'fnt_unicode_tests', zipped.namelist())
                    self.assertNotIn(prefix + 'example/out.png', zipped.namelist())
                    if target.startswith('linux'):
                        self.assertEqual(zipped.getinfo(prefix + 'fnt_creator').external_attr >> 16 & 0o777, 0o755)
            matrix = {'include': [{'name': target} for target in targets]}
            assets = verify_assets(root / 'dist', '1.2.3', matrix, 'source')
            self.assertEqual(len(assets), 3)
            self.assertEqual(len(assets[-1].read_text().splitlines()), 2)
            with self.assertRaises(ValueError):
                verify_assets(root / 'dist', '1.2.3', matrix, 'different-source')
            with self.assertRaises(ValueError):
                verify_assets(root / 'dist', '1.2.3', {'include': [matrix['include'][0]]}, 'source')
            (binary / 'locales/es.json').unlink()
            with self.assertRaises(FileNotFoundError):
                package(binary, root / 'dist', '1.2.3', 'windows-x64', 'source', skia)


class PublishGitTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.remote = self.root / 'origin.git'
        self.run_git('init', '--bare', str(self.remote), cwd=self.root)
        self.checkout = self.root / 'checkout'
        self.run_git('clone', str(self.remote), str(self.checkout), cwd=self.root)
        self.run_git('config', 'user.name', 'Release test')
        self.run_git('config', 'user.email', 'release@example.invalid')
        self.run_git('checkout', '-b', 'main')
        (self.checkout / 'VERSION').write_text('0.0.0\n')
        self.run_git('add', 'VERSION')
        self.run_git('commit', '-m', 'Initial')
        self.run_git('push', 'origin', 'main')
        self.sha = self.run_git('rev-parse', 'HEAD')

    def run_git(self, *args, cwd=None):
        return subprocess.check_output(['git', *args], cwd=cwd or self.checkout,
                                       text=True, stderr=subprocess.DEVNULL).strip()

    def test_commit_tag_and_safe_resume(self):
        with working_directory(self.checkout):
            tag = commit_version_and_tag('0.0.1', self.sha, 'main', 'run-1')
            self.assertEqual(self.run_git('show', tag + ':VERSION'), '0.0.1')
            self.assertEqual(self.run_git('rev-parse', tag + '^{}^'), self.sha)
            self.assertEqual(self.run_git('ls-remote', 'origin', 'refs/heads/main').split()[0],
                             self.run_git('rev-parse', tag + '^{}'))
            self.assertEqual(commit_version_and_tag('0.0.1', self.sha, 'main', 'run-1'), tag)
            with self.assertRaises(ValueError):
                commit_version_and_tag('0.0.1', self.sha, 'main', 'another-run')

    def test_branch_advance_aborts_without_tag_or_version_change(self):
        (self.checkout / 'new-source').write_text('new work')
        self.run_git('add', 'new-source')
        self.run_git('commit', '-m', 'Concurrent work')
        self.run_git('push', 'origin', 'main')
        self.run_git('checkout', '--detach', self.sha)
        with working_directory(self.checkout), self.assertRaises(ValueError):
            commit_version_and_tag('0.0.1', self.sha, 'main', 'run-1')
        self.assertEqual((self.checkout / 'VERSION').read_text(), '0.0.0\n')
        self.assertEqual(self.run_git('tag', '--list'), '')

    def test_rejected_atomic_push_leaves_remote_branch_and_tag_unchanged(self):
        hook = self.remote / 'hooks/update'
        hook.write_text('#!/bin/sh\ncase "$1" in refs/tags/*) exit 1;; esac\n')
        hook.chmod(0o755)
        with working_directory(self.checkout), self.assertRaises(subprocess.CalledProcessError):
            commit_version_and_tag('0.0.1', self.sha, 'main', 'run-1')
        self.assertEqual(self.run_git('ls-remote', 'origin', 'refs/heads/main').split()[0], self.sha)
        self.assertEqual(self.run_git('ls-remote', 'origin', 'refs/tags/v0.0.1'), '')


if __name__ == '__main__':
    unittest.main()
