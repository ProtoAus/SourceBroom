#!/usr/bin/env python3
"""Exercise owned Qt/GL windows using a trusted extracted AppImage runtime.

Build tools/linux-desktop-probe separately. This checks measured DPR/framebuffers and,
with --portal, actual FileChooser.OpenFile/Request.Close calls from ONLY the probe's
D-Bus sender. The probe explicitly closes its own request, never selects a file.
This does not test the physical Cancel button. It is not editor usability, physical
input, monitor-scale, suspend/resume or human acceptance. No tools are downloaded.
"""

import argparse
import json
import os
from pathlib import Path
import re
import selectors
import shutil
import subprocess
import tempfile
import time


def qt_library_paths(maps_text):
    paths = set()
    for line in maps_text.splitlines():
        # Five fixed /proc maps columns precede a pathname which may contain spaces.
        columns = line.split(maxsplit=5)
        if len(columns) == 6 and "/libQt6" in columns[5] and ".so" in columns[5]:
            paths.add(columns[5])
    return sorted(paths)


def read_until(process, token, timeout):
    data = b""
    deadline = time.monotonic() + timeout
    with selectors.DefaultSelector() as selector:
        selector.register(process.stdout, selectors.EVENT_READ)
        while token not in data:
            remaining = deadline - time.monotonic()
            if remaining <= 0 or not selector.select(remaining):
                raise RuntimeError(f"timeout waiting for {token!r}")
            part = os.read(process.stdout.fileno(), 65536)
            if not part:
                raise RuntimeError(f"process exited before {token!r}: {process.poll()}")
            data += part
    return data


def stop(process):
    if process is None or process.stdout is None or process.stdout.closed:
        return b""
    if process.poll() is None:
        process.terminate()
    try:
        return process.communicate(timeout=3)[0] or b""
    except subprocess.TimeoutExpired:
        process.kill()
        return process.communicate()[0] or b""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe", type=Path, required=True)
    parser.add_argument("--appdir", type=Path, required=True, help="trusted owned extraction, not an installed prefix")
    parser.add_argument("--qpa", choices=("wayland", "xcb"), action="append", required=True)
    parser.add_argument("--portal", action="store_true", help="one native open/cancel per backend, filtered D-Bus proof")
    parser.add_argument("--output-parent", type=Path, required=True)
    args = parser.parse_args()
    probe = args.probe.resolve()
    appdir = args.appdir.resolve()
    if not probe.is_file() or not os.access(probe, os.X_OK):
        parser.error("--probe must be the built local validation tool")
    if not (appdir / "usr/lib/libQt6Core.so.6").is_file():
        parser.error("--appdir must contain the extracted Qt runtime")
    if args.portal and not shutil.which("dbus-monitor"):
        parser.error("--portal needs dbus-monitor; no simulated-dialog fallback")
    output = Path(tempfile.mkdtemp(prefix="linux-native-check-", dir=args.output_parent.resolve()))
    fixture = output / "fixtures space \u03b2"
    fixture.mkdir()
    (fixture / "authored \u03b4.vmf").write_text('world { "id" "1" "classname" "worldspawn" }\n')
    report = {"appdir": str(appdir), "samples": [], "scope": "owned Qt probe, not human/editor acceptance"}
    print(f"Retaining native windows/portal/scaling evidence in {output}", flush=True)

    for qpa in dict.fromkeys(args.qpa):
        for scale in ("1", "1.25", "1.5", "2"):
            directory = output / f"{qpa}-{scale}"
            directory.mkdir()
            home = directory / "home"
            home.mkdir()
            env = os.environ.copy()
            for key in ("APPIMAGE", "APPDIR", "LD_PRELOAD", "QT_AUTO_SCREEN_SCALE_FACTOR",
                        "QT_SCREEN_SCALE_FACTORS", "QT_FONT_DPI", "QT_ENABLE_HIGHDPI_SCALING",
                        "QML_IMPORT_PATH", "QML2_IMPORT_PATH"):
                env.pop(key, None)
            env.update({"HOME": str(home), "XDG_CONFIG_HOME": str(home / "config"),
                        "XDG_DATA_HOME": str(home / "data"), "XDG_CACHE_HOME": str(home / "cache"),
                        "LD_LIBRARY_PATH": str(appdir / "usr/lib"),
                        "QT_PLUGIN_PATH": str(appdir / "usr/plugins"),
                        "QT_QPA_PLATFORM_PLUGIN_PATH": str(appdir / "usr/plugins/platforms"),
                        "QT_QPA_PLATFORM": qpa, "QT_QPA_PLATFORMTHEME": "xdgdesktopportal",
                        "QT_SCALE_FACTOR": scale})
            portal = args.portal and scale == "1"
            command = [str(probe), "--frame", str(directory / "frame.png"),
                       "--directory", str(fixture), "--wait-for-monitor"]
            if portal:
                command.append("--portal")
            process = monitor = None
            stdout = monitor_data = b""
            sample = {"qpa_requested": qpa, "scale_requested": scale, "portal": portal}
            try:
                with (directory / "stderr.log").open("wb") as errors, (directory / "monitor-stderr.log").open("wb") as monitor_errors:
                    process = subprocess.Popen(command, cwd=directory, env=env, stdin=subprocess.PIPE,
                                               stdout=subprocess.PIPE, stderr=errors, bufsize=0)
                    stdout = read_until(process, b"\n", 10)
                    ready = json.loads(stdout.splitlines()[0])
                    sender = ready["bus_name"]
                    if not re.fullmatch(r":[0-9]+\.[0-9]+", sender):
                        raise RuntimeError("no valid probe D-Bus sender; portal proof unavailable")
                    loaded = qt_library_paths(Path(f"/proc/{process.pid}/maps").read_text())
                    if not loaded or any(not Path(path).resolve().is_relative_to(appdir) for path in loaded):
                        raise RuntimeError("probe leaked host Qt libraries instead of using the bundle")
                    sample["loaded_qt_libraries"] = loaded
                    if portal:
                        monitor = subprocess.Popen(["dbus-monitor", "--session",
                            f"type='method_call',sender='{sender}',interface='org.freedesktop.portal.FileChooser',member='OpenFile'",
                            f"type='method_call',sender='{sender}',interface='org.freedesktop.portal.Request',member='Close'"],
                            stdout=subprocess.PIPE, stderr=monitor_errors, bufsize=0)
                        # NameLost is emitted when this connection becomes a monitor.
                        # Establish that readiness before allowing the probe to open.
                        monitor_data = read_until(monitor, b"member=NameLost", 10)
                    remaining, _ = process.communicate(input=b"go\n", timeout=15)
                    stdout += remaining
                    sample["exit"] = process.returncode
                    if process.returncode:
                        raise RuntimeError(f"native probe exit {process.returncode}")
                    events = [json.loads(line) for line in stdout.splitlines()]
                    render = next(event for event in events if event["event"] == "render")
                    if render["qpa"] != qpa or not render["paint_valid"] or not render["frame_saved"]:
                        raise RuntimeError("backend/paint/frame evidence failed")
                    if any(render[f"frame_{axis}"] != round(render[f"logical_{axis}"] * render["dpr"])
                           for axis in ("width", "height")):
                        raise RuntimeError("framebuffer size does not match measured DPR")
                    sample["render"] = render
                    if portal:
                        monitor_data += stop(monitor)
                        monitor = None
                        if b"member=OpenFile" not in monitor_data or b"member=Close" not in monitor_data:
                            raise RuntimeError("missing real portal OpenFile/Close; no widget-dialog substitution")
                        sample["portal_open_close_observed"] = True
            except (RuntimeError, OSError, ValueError, StopIteration, subprocess.TimeoutExpired) as error:
                sample["error"] = str(error)
                report["samples"].append(sample)
                (output / "report.json").write_text(json.dumps(report, indent=2) + "\n")
                raise SystemExit(f"Stopped: {error}; inspect {directory}; no retry/fallback") from error
            finally:
                monitor_data += stop(monitor)
                stop(process)
                (directory / "stdout.jsonl").write_bytes(stdout)
                (directory / "portal-monitor.log").write_bytes(monitor_data)
            report["samples"].append(sample)
            (output / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"Passed {len(report['samples'])} measured backend/scale samples; operator acceptance remains separate", flush=True)


if __name__ == "__main__":
    main()
