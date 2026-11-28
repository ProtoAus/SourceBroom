#!/usr/bin/env python3
"""Check a DESTDIR-staged Linux install without changing desktop defaults or profiles.

Build TrenchBroom first. All install/cache/profile writes are inside a fresh retained
scratch directory. --appimage checks a trusted local artifact instead of staging an
install. It does not build/download tools, certify other distributions, or prove
compositor/physical-input acceptance. Never use it to inspect an untrusted executable.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import xml.etree.ElementTree as ET


def sha256_file(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=Path(__file__).resolve().parents[2] / "build")
    parser.add_argument("--output-parent", type=Path)
    parser.add_argument("--appimage", type=Path, help="validate a trusted local AppImage in owned scratch")
    parser.add_argument("--qpa", choices=("offscreen", "wayland", "xcb"), help="one exact backend, no fallback; required with --appimage")
    args = parser.parse_args()
    build = args.build_dir.resolve()
    appimage = args.appimage.resolve() if args.appimage else None
    if appimage:
        if not args.qpa:
            parser.error("--appimage requires --qpa (the package need not bundle offscreen)")
        if not appimage.is_file() or not os.access(appimage, os.X_OK):
            parser.error("--appimage must name a trusted executable local file")
    elif not (build / "app/TrenchBroom/trenchbroom").is_file():
        parser.error("build the TrenchBroom target first")
    required = ("desktop-file-validate", "update-mime-database", "update-desktop-database", "gio")
    for tool in required + (() if appimage else ("cmake",)):
        if not shutil.which(tool):
            parser.error(f"required tool not found: {tool}")
    output = Path(tempfile.mkdtemp(prefix="linux-desktop-check-", dir=(args.output_parent or build).resolve()))
    stage = output / "stage"
    prefix = (stage / "squashfs-root" / "usr") if appimage else (stage / "usr")
    home = output / "home"
    elsewhere = output / "unrelated-cwd"
    for path in (home, elsewhere, stage):
        path.mkdir()
    env = os.environ | {
        "HOME": str(home), "DESTDIR": str(stage),
        "XDG_CONFIG_HOME": str(home / "config"), "XDG_DATA_HOME": str(home / "data"),
        "XDG_CACHE_HOME": str(home / "cache"), "XDG_STATE_HOME": str(home / "state"),
        "XDG_DATA_DIRS": str(prefix / "share"), "XDG_CONFIG_DIRS": str(home / "system-config"),
        "QT_QPA_PLATFORM": args.qpa or "offscreen", "QT_QPA_PLATFORMTHEME": "",
    }
    for key in ("APPIMAGE", "APPDIR", "CMAKE_INSTALL_MODE", "LD_LIBRARY_PATH", "LD_PRELOAD",
                "QT_PLUGIN_PATH", "QT_QPA_PLATFORM_PLUGIN_PATH", "QML_IMPORT_PATH", "QML2_IMPORT_PATH"):
        env.pop(key, None)
    if appimage:
        env["APPIMAGE_EXTRACT_AND_RUN"] = "1"
    report = {"mode": "appimage" if appimage else "staged-install", "qpa_requested": env["QT_QPA_PLATFORM"],
              "commands": [], "checks": []}
    if appimage:
        report["artifact"] = {"path": str(appimage), "sha256": sha256_file(appimage)}
    print(f"Retaining {report['mode']} and logs in {output}", flush=True)

    def run(name, command, cwd=elsewhere):
        result = subprocess.run(command, cwd=cwd, env=env, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
        (output / f"{name}.log").write_text(result.stdout)
        report["commands"].append({"name": name, "exit": result.returncode})
        (output / "report.json").write_text(json.dumps(report, indent=2) + "\n")
        if result.returncode:
            raise SystemExit(f"Stopped: inspect {output / (name + '.log')}; no retry performed")
        return result.stdout

    def check(condition, description):
        if not condition:
            report["failed_check"] = description
            (output / "report.json").write_text(json.dumps(report, indent=2) + "\n")
            raise SystemExit(f"Failed: {description}; retained evidence: {output}")
        report["checks"].append(description)

    if appimage:
        run("appimage-extract", [str(appimage), "--appimage-extract"], cwd=stage)
        check((prefix / f"plugins/platforms/libq{args.qpa}.so").is_file(), "requested QPA plugin bundled")
    else:
        run("install", ["cmake", "--install", str(build), "--prefix", "/usr", "--component", "TrenchBroom"])
    desktop = prefix / "share/applications/sourcebroom.desktop"
    run("desktop-validate", ["desktop-file-validate", str(desktop)])
    entry = dict(line.split("=", 1) for line in desktop.read_text().splitlines() if "=" in line)
    check(entry["Name"] == "SourceBroom", "SourceBroom display name")
    check(entry.get("StartupWMClass") == "SourceBroom", "explicit observed X11 WM_CLASS association")
    check(entry["Icon"] == "sourcebroom", "canonical desktop/icon ID")
    check(entry["Exec"] == "trenchbroom %F", "unchanged executable with multi-file dispatch")
    check(set(entry["MimeType"].split(";")) >= {"application/x-vmf", "text/x-quakemap"}, "VMF and legacy MAP associations")
    check(not (desktop.parent / "trenchbroom.desktop").exists(), "no conflicting legacy desktop entry")
    mime = prefix / "share/mime"
    xml = ET.parse(mime / "packages/sourcebroom.xml")
    ns = {"m": "http://www.freedesktop.org/standards/shared-mime-info"}
    types = {node.attrib["type"]: node for node in xml.findall("m:mime-type", ns)}
    for kind, pattern in (("application/x-vmf", "*.vmf"), ("text/x-quakemap", "*.map")):
        check(any(node.attrib.get("pattern") == pattern for node in types[kind].findall("m:glob", ns)), f"{kind} glob")
    run("mime-cache", ["update-mime-database", str(mime)])
    run("desktop-cache", ["update-desktop-database", str(desktop.parent)])
    for extension, content, expected in (
        ("vmf", 'world { "id" "1" "classname" "worldspawn" }\n', "application/x-vmf"),
        ("map", '// Game: Quake\n{\n"classname" "worldspawn"\n}\n', "text/x-quakemap"),
    ):
        fixture = output / f"synthetic.{extension}"
        fixture.write_text(content)
        info = run(f"mime-query-{extension}", ["gio", "info", "--attributes=standard::content-type", str(fixture)])
        check(f"standard::content-type: {expected}" in info, f"isolated MIME query for .{extension}")
    for size in (16, 22, 24, 32, 48, 64, 128, 192, 256, 512):
        icon = prefix / f"share/icons/hicolor/{size}x{size}/apps/sourcebroom.png"
        data = icon.read_bytes()
        check(data[:8] == b"\x89PNG\r\n\x1a\n" and struct.unpack(">II", data[16:24]) == (size, size), f"hicolor {size}px icon")
    resources = prefix / "share/TrenchBroom"
    check((resources / "images/AppIcon.png").read_bytes() == (
        prefix / "share/icons/hicolor/256x256/apps/sourcebroom.png").read_bytes(), "app and 256px desktop artwork agree")
    for game in ("Source-CSS", "Source-Momentum", "Source-Generic", "Source-HL2",
                 "Source-TF2", "Source-BMS", "Source-Portal", "Source-Portal2",
                 "Source-L4D", "Source-L4D2"):
        check((resources / f"games/{game}/GameConfig.cfg").is_file(), f"staged {game} profile")
    check(any((resources / "shader").iterdir()), "staged shaders")
    version = run("staged-version", [str(prefix / "bin/trenchbroom"), "--version"])
    check("SourceBroom" in version, "staged binary starts from unrelated CWD and private HOME")
    help_text = run("staged-help", [str(prefix / "bin/trenchbroom"), "--help"])
    check("--version" in help_text and "[maps...]" in help_text, "native command-line help and version options")
    if appimage:
        appdir = prefix.parent
        check((appdir / "AppRun").exists(), "AppImage launcher present")
        check((appdir / "sourcebroom.desktop").read_text() == desktop.read_text(), "root desktop entry matches installed identity")
        check((appdir / "sourcebroom.png").is_file(), "root SourceBroom icon")
        for relative in ("platforms/libqxcb.so", "platforms/libqwayland.so",
                         "platformthemes/libqgtk3.so", "platformthemes/libqxdgdesktopportal.so"):
            check((prefix / "plugins" / relative).is_file(), f"bundled Qt {relative}")
        for option in ("--version", "--help"):
            text = run(f"appimage-{option[2:]}", [str(appimage), option])
            check("SourceBroom" in text, f"actual AppImage launcher {option} from unrelated CWD")
        text = run("appimage-portable-help", [str(appimage), "--portable", "--help"])
        check("--portable" in text, "AppImage portable command-line smoke (not profile persistence)")
    check(not (home / "data/applications/mimeapps.list").exists(), "no per-user MIME defaults written")
    (output / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"Passed {len(report['checks'])} checks; no real install, profile or MIME defaults modified", flush=True)


if __name__ == "__main__":
    main()
