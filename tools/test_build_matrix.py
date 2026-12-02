"""Regression checks for the manually selected CI build targets."""

import unittest

from build_matrix import make_matrix


class BuildMatrixTests(unittest.TestCase):
    def names(self, platform="all", targets=""):
        return [target["name"] for target in make_matrix(platform, targets)["include"]]

    def test_all_preserves_six_targets(self):
        self.assertEqual(self.names(), [
            "linux-x64", "linux-arm64", "macos-arm64", "macos-x64",
            "windows-x64", "windows-arm64",
        ])

    def test_system_selects_both_architectures(self):
        for system in ("linux", "macos", "windows"):
            with self.subTest(system=system):
                names = self.names(system)
                self.assertEqual(len(names), 2)
                self.assertEqual(set(names), {system + "-x64", system + "-arm64"})

    def test_custom_supports_one_target(self):
        self.assertEqual(self.names("custom", "macos-arm64"), ["macos-arm64"])

    def test_custom_mixes_systems_and_architectures_without_duplicates(self):
        self.assertEqual(
            self.names("custom", " Windows-x64, macos,MACOS-ARM64 ,windows-x64 "),
            ["macos-arm64", "macos-x64", "windows-x64"],
        )

    def test_invalid_custom_targets_fail(self):
        for targets in ("", " ", "macos,", "linux,,windows", "android", "macos-arm6"):
            with self.subTest(targets=targets), self.assertRaises(ValueError):
                make_matrix("custom", targets)

    def test_all_does_not_hide_invalid_custom_target(self):
        with self.assertRaises(ValueError):
            make_matrix("custom", "all,android")

    def test_invalid_platform_fails(self):
        with self.assertRaises(ValueError):
            make_matrix("android")

    def test_cross_build_configuration_is_preserved(self):
        targets = {target["name"]: target for target in make_matrix()["include"]}
        self.assertTrue(targets["macos-x64"]["cross"])
        self.assertTrue(targets["windows-arm64"]["cross"])
        self.assertFalse(targets["macos-arm64"].get("cross", False))
        self.assertEqual(targets["macos-x64"]["cmake_args"], "-DCMAKE_OSX_ARCHITECTURES=x86_64")
        self.assertEqual(targets["windows-arm64"]["cmake_args"], "-A ARM64")


if __name__ == "__main__":
    unittest.main()
