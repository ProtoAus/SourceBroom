#!/usr/bin/env python3
"""Owned-fixture regressions for the Linux launcher/checker/CPack handoff."""

import hashlib
import importlib.util
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

ROOT = Path(__file__).resolve().parents[1]
LINUX = ROOT / "app/TrenchBroom/resources/linux"
SPEC = importlib.util.spec_from_file_location("check_linux_install", ROOT / "tools/check_linux_install.py")
CHECKER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(CHECKER)
DESKTOP_SPEC = importlib.util.spec_from_file_location("check_linux_desktop", ROOT / "tools/check_linux_desktop.py")
DESKTOP = importlib.util.module_from_spec(DESKTOP_SPEC)
DESKTOP_SPEC.loader.exec_module(DESKTOP)


class LinuxPackagingTest(unittest.TestCase):
    def test_maps_audit_preserves_space_unicode_paths_and_deduplicates(self):
        path = "/tmp/owned space \u03b2/AppDir/usr/lib/libQt6Core.so.6"
        maps = (f"1000-2000 r--p 00000000 08:01 123 {path}\n"
                f"2000-3000 r-xp 00001000 08:01 123 {path}\n"
                "3000-4000 rw-p 00000000 00:00 0 [heap]\n"
                "4000-5000 r--p 00000000 08:01 124 /usr/lib/libGL.so.1\n")
        self.assertEqual(DESKTOP.qt_library_paths(maps), [path])
        self.assertEqual(DESKTOP.qt_library_paths(
            "5000-6000 r--p 00000000 08:01 125 /usr/lib/libQt6Gui.so.6\n"),
            ["/usr/lib/libQt6Gui.so.6"])

    def test_streamed_artifact_digest(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "artifact"
            data = b"synthetic\x00" * 300000
            path.write_bytes(data)
            self.assertEqual(CHECKER.sha256_file(path), hashlib.sha256(data).hexdigest())

    def test_appimage_needs_an_exact_backend_before_execution(self):
        with patch.object(sys, "argv", ["check_linux_install.py", "--appimage", "/not/executed"]):
            with self.assertRaises(SystemExit) as error:
                CHECKER.main()
            self.assertEqual(error.exception.code, 2)

    def test_apprun_preserves_real_executable_path_arguments_and_cwd(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            appdir = root / "space \u03b2 AppDir"
            binary = appdir / "usr/bin/trenchbroom"
            binary.parent.mkdir(parents=True)
            binary.write_text('#!/bin/sh\nprintf "%s\\0" "$0" "$@" "$PWD"\n')
            binary.chmod(0o700)
            launcher = appdir / "AppRun.wrapped"
            shutil.copy2(LINUX / "AppRun", launcher)
            elsewhere = root / "elsewhere"
            elsewhere.mkdir()
            args = ["--portable", "two words/\u03b4.vmf"]
            result = subprocess.run([str(launcher), *args], cwd=elsewhere,
                                    check=True, stdout=subprocess.PIPE, timeout=5)
            self.assertEqual(result.stdout.decode().split("\0")[:-1],
                             [str(binary), *args, str(elsewhere)])

    def test_theme_hook_preserves_override_and_selects_desktop(self):
        for desktop, override, expected in (("GNOME", "", "gtk3"), ("labwc", "", "xdgdesktopportal"),
                                            ("", "", "xdgdesktopportal"), ("GNOME", "qt6ct", "qt6ct")):
            with self.subTest(desktop=desktop, override=override):
                result = subprocess.run(["sh", "-c", '. "$1"; printf "%s" "$QT_QPA_PLATFORMTHEME"',
                                         "test", str(LINUX / "trenchbroom-platform-theme.sh")],
                                        env=os.environ | {"XDG_CURRENT_DESKTOP": desktop,
                                                          "QT_QPA_PLATFORMTHEME": override},
                                        check=True, text=True, stdout=subprocess.PIPE, timeout=5)
                self.assertEqual(result.stdout, expected)

    def test_cpack_declares_owned_outputs_in_both_modes(self):
        cmake = shutil.which("cmake")
        self.assertIsNotNone(cmake)
        source = (ROOT / "app/TrenchBroom/cmake/AppImageGenerator.cmake.in").read_text()
        self.assertIn('"OUTPUT=${CPACK_TOPLEVEL_DIRECTORY}/SourceBroom.AppImage"', source)
        footer = source[source.index("# Local acceptance needs one runnable artifact"):]
        footer = footer.replace("@CMAKE_COMMAND@", cmake).replace("@CPACK_PACKAGE_FILE_NAME@", "fixture")
        footer = footer.replace("@CPACK_PACKAGE_FILE_EXT@", "zip")
        for image_only in (True, False):
            with self.subTest(image_only=image_only), tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                top = root / "owned space \u03b2"
                top.mkdir()
                payload = b"authored text fixture, not a real executable"
                (top / "SourceBroom.AppImage").write_bytes(payload)
                (root / "footer.cmake").write_text(footer)
                script = root / "run.cmake"
                script.write_text(f'set(CPACK_TOPLEVEL_DIRECTORY "{top}")\n'
                                  f'set(CPACK_SOURCEBROOM_APPIMAGE_ONLY {"ON" if image_only else "OFF"})\n'
                                  f'include("{root / "footer.cmake"}")\n'
                                  f'file(WRITE "{root / "declared"}" "${{CPACK_EXTERNAL_BUILT_PACKAGES}}")\n')
                subprocess.run([cmake, "-P", str(script)], cwd=root, check=True,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=10)
                expected = top / ("SourceBroom.AppImage" if image_only else "fixture.zip")
                self.assertEqual((root / "declared").read_text(), str(expected))
                self.assertFalse((root / "fixture.zip").exists())
                if image_only:
                    self.assertFalse((top / "fixture.zip").exists())
                else:
                    with zipfile.ZipFile(expected) as archive:
                        self.assertEqual(archive.namelist(), ["SourceBroom.AppImage"])
                        self.assertEqual(archive.read("SourceBroom.AppImage"), payload)


if __name__ == "__main__":
    unittest.main()
