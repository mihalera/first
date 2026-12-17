#!/usr/bin/env python3
"""Author and export all MiBoX 3D deck models using Forma/Sculta + export_model.py.

Authoring-only script (never imported by CMake or the plugin). Runs each part
through `npx forma-3d eval --strict`, computes crease-split outward normals
(consistent with Forma's watertight CCW winding), validates triangle budgets
against `Source/GUI/SceneModelSlots.h`, and writes `.j37mesh` binaries into
`Assets/models/`.

Usage:
    python Assets/models/generate_models.py [--preview-dir <dir>]
"""

from __future__ import annotations

import argparse
import math
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
MODELS_DIR = pathlib.Path(__file__).resolve().parent
EXPORT_SCRIPT = MODELS_DIR / "export_model.py"

# Exact per-slot budgets from Source/GUI/SceneModelSlots.h (excluding model_tape_pack,
# which remains procedural so its vertices carry shader wind payload).
MODELS = [
    {
        "symbol": "model_reel_flange",
        "material": "solid",
        "budget": 1200,
        "script": "\n".join([
            "_flange = cyl(1.00, 0.088, segs=28, z0=-0.044)",
            "_rim = pipe(1.00, 0.90, 0.028, segs=28, z0=0.036)",
            "_boss = cyl(0.24, 0.175, segs=24, z0=0.036)",
            "_crown = cone(0.22, 0.15, 0.042, segs=24, z0=0.200)",
            "_locknut = cyl(0.085, 0.032, segs=6, z0=0.236)",
            "_pads = cyl(0.065, 0.130, segs=10, z0=0.035, at=[(0.90 * cos(2 * pi * i / 3), 0.90 * sin(2 * pi * i / 3), 0.035) for i in range(3)])",
            "model_reel_flange = _flange | add(_rim) | add(_boss) | add(_crown) | add(_locknut) | add(_pads)",
        ] + [
            f"  | add(box(0.76, 0.105, 0.042, at=({0.56 * math.cos(2 * math.pi * i / 3):.6f}, {0.56 * math.sin(2 * math.pi * i / 3):.6f}, 0.145), rot=(0, 0, {120 * i})))"
            for i in range(3)
        ]),
    },
    {
        "symbol": "model_head_block",
        "material": "solid",
        "budget": 800,
        "script": """
_plate = box(0.150, 0.130, 0.018, z0=-0.050)
_can = box(0.124, 0.110, 0.072, z0=-0.036) | bevel(vertical, 0.014, segs=2)
_nose = box(0.086, 0.074, 0.024, z0=0.028) | bevel(vertical, 0.012, segs=2)
_gap = box(0.007, 0.070, 0.008, z0=0.044)
_ears = cyl(0.011, 0.022, segs=10, at=[(-0.060, -0.048, -0.028), (-0.060, 0.048, -0.028), (0.060, -0.048, -0.028), (0.060, 0.048, -0.028)])
model_head_block = _plate | add(_can) | add(_nose) | add(_gap) | add(_ears)
""",
    },
    {
        "symbol": "model_guide_roller",
        "material": "solid",
        "budget": 600,
        "script": """
model_guide_roller = revolve([
    (0.0, -0.045), (0.045, -0.045), (0.041, -0.032), (0.033, -0.030),
    (0.033, -0.025), (0.037, -0.022), (0.033, -0.019), (0.033, 0.019),
    (0.037, 0.022), (0.033, 0.025), (0.033, 0.030), (0.041, 0.032),
    (0.045, 0.042), (0.014, 0.044), (0.014, 0.058), (0.007, 0.064), (0.0, 0.064)
], segs=20)
""",
    },
    {
        "symbol": "model_chassis_panel",
        "material": "controlPanel",
        "budget": 2000,
        "script": """
_base = box(0.690, 0.170, 0.072, z0=-0.040)
_rail_t = box(0.690, 0.014, 0.014, at=(0.0, 0.078, 0.033))
_rail_b = box(0.690, 0.014, 0.014, at=(0.0, -0.078, 0.033))
_rail_l = box(0.016, 0.144, 0.014, at=(-0.337, 0.0, 0.033))
_rail_r = box(0.016, 0.144, 0.014, at=(0.337, 0.0, 0.033))
_bolts = cyl(0.008, 0.010, segs=6, at=[(-0.326, -0.070, 0.038), (-0.326, 0.070, 0.038), (0.326, -0.070, 0.038), (0.326, 0.070, 0.038)])
model_chassis_panel = _base | add(_rail_t) | add(_rail_b) | add(_rail_l) | add(_rail_r) | add(_bolts)
""",
    },
    {
        "symbol": "model_control_bank",
        "material": "knob",
        "budget": 1500,
        "script": "\n".join([
            "_skirt = cyl(0.96, 0.14, segs=24, z0=0.0)",
            "_barrel = cyl(0.84, 0.42, segs=24, z0=0.12)",
            "_cap = cone(0.82, 0.68, 0.12, segs=24, z0=0.52)",
            "_pointer = box(0.11, 0.62, 0.14, at=(0.0, 0.48, 0.62))",
            "model_control_bank = _skirt | add(_barrel) | add(_cap) | add(_pointer)",
        ] + [
            f"  | add(box(0.11, 0.13, 0.38, at=({0.82 * math.cos(2 * math.pi * i / 12):.6f}, {0.82 * math.sin(2 * math.pi * i / 12):.6f}, 0.33), rot=(0, 0, {30 * i})))"
            for i in range(12)
        ]),
    },
]


def parse_raw_obj(path: pathlib.Path):
    positions = []
    faces = []
    for line in path.read_text(encoding="utf-8").splitlines():
        fields = line.split()
        if not fields or fields[0].startswith("#"):
            continue
        if fields[0] == "v":
            positions.append(tuple(float(x) for x in fields[1:4]))
        elif fields[0] == "f":
            idx = [int(tok.split("/")[0]) - 1 for tok in fields[1:]]
            for i in range(1, len(idx) - 1):
                faces.append((idx[0], idx[i], idx[i + 1]))
    return positions, faces


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross(a, b):
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def norm(v):
    length = math.sqrt(dot(v, v))
    if length < 1.0e-12:
        return (0.0, 0.0, 1.0), 0.0
    return (v[0] / length, v[1] / length, v[2] / length), length


def author_crease_normals_obj(src_obj: pathlib.Path, dst_obj: pathlib.Path, crease_deg: float = 35.0):
    """Compute crease-split area-weighted vertex normals for an outward-wound OBJ."""
    positions, faces = parse_raw_obj(src_obj)
    cos_threshold = math.cos(math.radians(crease_deg))

    face_normals = []
    face_areas = []
    vert_to_faces: list[list[int]] = [[] for _ in range(len(positions))]

    for fi, (a, b, c) in enumerate(faces):
        pa, pb, pc = positions[a], positions[b], positions[c]
        n, area2 = norm(cross(sub(pb, pa), sub(pc, pa)))
        face_normals.append(n)
        face_areas.append(area2)
        for v in (a, b, c):
            vert_to_faces[v].append(fi)

    normals = []
    face_corners = []

    for fi, tri in enumerate(faces):
        fn = face_normals[fi]
        corner_n = []
        for vi in tri:
            acc = [0.0, 0.0, 0.0]
            for adj in vert_to_faces[vi]:
                an = face_normals[adj]
                if dot(fn, an) >= cos_threshold:
                    w = face_areas[adj]
                    acc[0] += an[0] * w
                    acc[1] += an[1] * w
                    acc[2] += an[2] * w
            vn, _ = norm(tuple(acc))
            normals.append(vn)
            corner_n.append((vi + 1, len(normals)))
        face_corners.append(corner_n)

    lines = ["# Authored with Forma + crease normals\n"]
    for p in positions:
        lines.append(f"v {p[0]:.6f} {p[1]:.6f} {p[2]:.6f}\n")
    for n in normals:
        lines.append(f"vn {n[0]:.6f} {n[1]:.6f} {n[2]:.6f}\n")
    for corner_n in face_corners:
        toks = " ".join(f"{vi}//{ni}" for vi, ni in corner_n)
        lines.append(f"f {toks}\n")

    dst_obj.write_text("".join(lines), encoding="utf-8")
    return len(faces)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description="Generate and export MiBoX 3D deck models via Forma.")
    parser.add_argument("--preview-dir", type=pathlib.Path, default=None,
                        help="Optional directory to write 4-view PNG previews for visual check")
    args = parser.parse_args(argv)

    npx_cmd = "npx.cmd" if sys.platform == "win32" else "npx"

    with tempfile.TemporaryDirectory(prefix="mibox-forma-") as tmp:
        tmp_dir = pathlib.Path(tmp)
        if args.preview_dir is not None:
            args.preview_dir.mkdir(parents=True, exist_ok=True)

        for spec in MODELS:
            symbol = spec["symbol"]
            raw_obj = tmp_dir / f"{symbol}.raw.obj"
            authored_obj = tmp_dir / f"{symbol}.obj"
            out_mesh = MODELS_DIR / f"{symbol}.j37mesh"

            cmd = [npx_cmd, "-y", "forma-3d", "eval", "--strict", "--out", str(raw_obj)]
            if args.preview_dir is not None:
                cmd += ["--render", str(args.preview_dir / f"{symbol}.png")]

            res = subprocess.run(
                cmd,
                input=spec["script"].strip() + "\n",
                text=True,
                capture_output=True,
                check=False,
            )
            if res.returncode != 0:
                print(res.stdout)
                print(res.stderr, file=sys.stderr)
                raise SystemExit(f"{symbol}: Forma eval failed")

            if "WT=ok" not in res.stdout or "NM=0" not in res.stdout:
                print(res.stdout)
                raise SystemExit(f"{symbol}: failed strict watertightness check")

            tris = author_crease_normals_obj(raw_obj, authored_obj)
            if tris > spec["budget"]:
                raise SystemExit(f"{symbol}: {tris} triangles exceeds budget {spec['budget']}")

            exp = subprocess.run(
                [sys.executable, str(EXPORT_SCRIPT), str(authored_obj), str(out_mesh),
                 "--material", spec["material"]],
                text=True,
                capture_output=True,
                check=False,
            )
            if exp.returncode != 0:
                print(exp.stderr, file=sys.stderr)
                raise SystemExit(f"{symbol}: export_model.py failed")

            print(f"[{symbol}] {exp.stdout.strip()} (budget {tris}/{spec['budget']})")

    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
