#!/usr/bin/env python3
"""Profile production Source paths using owned, generated content (no game assets).

Build the test targets first. Results are warm-cache synthetic controls, not a
cold-disk, large-texture/VRAM, installed-game or whole-editor performance claim.
No settings, mounts, caches or original maps are modified. Outputs are retained.
"""

import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import time


def bounded_count(text, minimum, maximum):
    value = int(text)
    if not minimum <= value <= maximum:
        raise argparse.ArgumentTypeError(f"expected {minimum}..{maximum}")
    return value


def create_content(root, material_count, brush_count):
    game = root / "game"
    materials = game / "materials" / "audit"
    materials.mkdir(parents=True)
    (game / "gameinfo.txt").write_text(
        "GameInfo { FileSystem { SearchPaths { game |gameinfo_path|. } } }\n"
    )
    # Authored VTF 7.2, 128x128 RGBA8, one frame/mip. Shared image deliberately
    # isolates catalog/path overhead rather than claiming a real texture workload.
    image = bytearray(80)
    struct.pack_into("<4sIIIHHIHH", image, 0, b"VTF\0", 7, 2, 80, 128, 128, 0, 1, 0)
    struct.pack_into("<I", image, 52, 0)
    image[56] = 1
    struct.pack_into("<H", image, 63, 1)
    (materials / "image.vtf").write_bytes(image + bytes((100, 160, 200, 255)) * 128 * 128)
    for index in range(material_count):
        folder = materials / f"group{index // 100:04d}"
        folder.mkdir(exist_ok=True)
        (folder / f"material{index:05d}.vmt").write_text(
            "LightmappedGeneric { $basetexture audit/image }\n"
        )
    probe = "audit/group0000/material00000"
    vmf = game / "synthetic.vmf"
    with vmf.open("w") as stream:
        stream.write('world { "id" "1" "classname" "worldspawn"\n')
        for index in range(brush_count):
            x, y, z = (index % 32) * 96, (index // 32) * 96, 0
            a, b, c = x + 64, y + 64, z + 64
            faces = [
                (((x, y, z), (x, b, z), (x, y, c)), "0 1 0", "0 0 -1"),
                (((a, y, z), (a, y, c), (a, b, z)), "0 1 0", "0 0 -1"),
                (((x, y, z), (x, y, c), (a, y, z)), "1 0 0", "0 0 -1"),
                (((x, b, z), (a, b, z), (x, b, c)), "1 0 0", "0 0 -1"),
                (((x, y, z), (a, y, z), (x, b, z)), "1 0 0", "0 -1 0"),
                (((x, y, c), (x, b, c), (a, y, c)), "1 0 0", "0 -1 0"),
            ]
            identity = 2 + index * 7
            stream.write(f'solid {{ "id" "{identity}"\n')
            for side, (points, uaxis, vaxis) in enumerate(faces, 1):
                plane = " ".join(f"({p[0]} {p[1]} {p[2]})" for p in points)
                stream.write(
                    f'side {{ "id" "{identity + side}" "plane" "{plane}" '
                    f'"material" "{probe}" "uaxis" "[{uaxis} 0] 0.25" '
                    f'"vaxis" "[{vaxis} 0] 0.25" "rotation" "0" '
                    '"lightmapscale" "16" "smoothing_groups" "0" }\n'
                )
            stream.write("}\n")
        stream.write("}\n")
    return game, vmf, probe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=Path(__file__).resolve().parents[2] / "build")
    parser.add_argument("--output-parent", type=Path, help="owned writable filesystem to measure; default: build directory")
    parser.add_argument("--materials", type=lambda s: bounded_count(s, 1001, 100000), default=10000)
    parser.add_argument("--brushes", type=lambda s: bounded_count(s, 1, 4096), default=1024)
    parser.add_argument("--paint", action="store_true", help="also open an owned native test window; keep it active")
    parser.add_argument(
        "--load-limit", type=lambda s: bounded_count(s, 1, 64),
        help="experimental per-manager admission count for --paint only; default unlimited",
    )
    args = parser.parse_args()
    if args.load_limit and not args.paint:
        parser.error("--load-limit requires --paint")
    build = args.build_dir.resolve()
    model = build / "lib/TbMdlLib/test/TbMdlLibTest"
    ui = build / "lib/TbUiLib/test/TbUiLibTest"
    for binary in (model, ui):
        if not binary.is_file():
            parser.error(f"build the test target first: {binary}")
    parent = (args.output_parent or build).resolve()
    output = Path(tempfile.mkdtemp(prefix="source-linux-profile-", dir=parent))
    (output / "tmp").mkdir()
    game, vmf, probe = create_content(output, args.materials, args.brushes)
    env = {k: v for k, v in os.environ.items() if not k.startswith("SOURCEBROOM_PROFILE_")}
    env.pop("SOURCEBROOM_AUDIT_ALL_MATERIALS", None)
    env.update(TMPDIR=str(output / "tmp"), QT_QPA_PLATFORM="offscreen",
               SOURCEBROOM_PROFILE_GAME=str(game), SOURCEBROOM_PROFILE_VMF=str(vmf),
               SOURCEBROOM_PROFILE_MATERIAL=probe)
    report = {"workload": {"materials": args.materials, "brushes": args.brushes,
                            "vmf_bytes": vmf.stat().st_size, "image": "shared 128x128 RGBA8",
                            "paint_load_limit": args.load_limit},
              "cache": "not dropped; generated files are warm", "runs": []}
    print(f"Retaining generated fixtures and logs in {output}", flush=True)
    runs = [
        ("io", model, "VmfFile disk I/O profiling opt-in", {}),
        ("content", model, "Source content catalog profiling opt-in", {"SOURCEBROOM_AUDIT_ALL_MATERIALS": "1"}),
        ("load", ui, "Source load progress installed-content profiling opt-in", {}),
        ("cancel", ui, "Source load progress installed-content profiling opt-in", {"SOURCEBROOM_PROFILE_CANCEL": "1"}),
    ]
    if args.paint:
        qpa = os.environ.get("QT_QPA_PLATFORM") or ("wayland" if os.environ.get("WAYLAND_DISPLAY") else "xcb")
        if qpa in ("offscreen", "minimal"):
            parser.error("--paint requires a native OpenGL QPA (wayland or xcb)")
        paint_env = {"QT_QPA_PLATFORM": qpa}
        if args.load_limit:
            paint_env["SOURCEBROOM_PROFILE_LOAD_LIMIT"] = str(args.load_limit)
        runs.append(("paint", ui, "Source painted editing profiling opt-in", paint_env))
    for name, binary, case, extra in runs:
        start = time.monotonic()
        with (output / f"{name}.log").open("w") as log:
            result = subprocess.run([str(binary), case], cwd=binary.parent, env=env | extra,
                                    stdout=log, stderr=subprocess.STDOUT, timeout=240)
        text = (output / f"{name}.log").read_text(errors="replace")
        metrics = [line for line in text.splitlines() if line.startswith(
            ("VMF_IO ", "SOURCE_PROFILE ", "SOURCE_AUDIT ", "ASYNC_SOURCE ", "RESOURCE_CALLBACK ", "PAINTED_"))]
        report["runs"].append({"name": name, "exit": result.returncode,
                               "seconds": time.monotonic() - start, "metrics": metrics})
        (output / "report.json").write_text(json.dumps(report, indent=2) + "\n")
        print(f"{name}: exit={result.returncode}\n" + "\n".join(metrics), flush=True)
        if result.returncode:
            raise SystemExit(f"Stopped: inspect {output / (name + '.log')}; no retry performed")


if __name__ == "__main__":
    main()
