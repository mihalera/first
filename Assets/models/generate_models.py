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
        "budget": 2400,
        "script": """
_rim = pipe(1.00, 0.86, 0.058, segs=40, z0=-0.029)
_lip = pipe(1.01, 0.94, 0.018, segs=40, z0=0.024)
_hub = pipe(0.34, 0.14, 0.076, segs=32, z0=-0.038)
_web = cyl(0.16, 0.082, segs=24, z0=-0.041)
_s0 = box(0.60, 0.135, 0.052, at=(0.59, 0.0, 0.0), rot=(0, 0, 0))
_s1 = box(0.60, 0.135, 0.052, at=(-0.295, 0.510955, 0.0), rot=(0, 0, 120))
_s2 = box(0.60, 0.135, 0.052, at=(-0.295, -0.510955, 0.0), rot=(0, 0, 240))
_cone = cone(0.24, 0.155, 0.095, segs=24, z0=0.030)
_cap = cyl(0.082, 0.036, segs=6, z0=0.118)
_lugs = cyl(0.042, 0.048, segs=8, at=[(0.195 * cos(2 * pi * i / 3 + pi / 3), 0.195 * sin(2 * pi * i / 3 + pi / 3), 0.048) for i in range(3)])
_pins = cyl(0.036, 0.024, segs=8, at=[(0.925 * cos(2 * pi * i / 3), 0.925 * sin(2 * pi * i / 3), 0.030) for i in range(3)])
model_reel_flange = _rim | add(_lip) | add(_hub) | add(_web) | add(_s0) | add(_s1) | add(_s2) | add(_cone) | add(_cap) | add(_lugs) | add(_pins)
""",
    },
    {
        "symbol": "model_head_block",
        "material": "solid",
        "budget": 1200,
        "script": """
_plate = box(0.28, 0.14, 0.022, z0=-0.048) | bevel(vertical, 0.014, segs=2)
_bridge = box(0.25, 0.115, 0.072, z0=-0.032) | bevel(vertical, 0.016, segs=2)
_cap = box(0.244, 0.105, 0.018, z0=0.032) | bevel(vertical, 0.012, segs=2)
_p0 = box(0.056, 0.074, 0.036, at=(-0.076, -0.022, 0.004)) | bevel(vertical, 0.008, segs=2)
_p1 = box(0.056, 0.074, 0.036, at=(0.0, -0.022, 0.004)) | bevel(vertical, 0.008, segs=2)
_p2 = box(0.056, 0.074, 0.036, at=(0.076, -0.022, 0.004)) | bevel(vertical, 0.008, segs=2)
_screws = cyl(0.009, 0.014, segs=8, at=[(-0.102, -0.038, 0.048), (0.102, -0.038, 0.048), (-0.102, 0.038, 0.048), (0.102, 0.038, 0.048)])
model_head_block = _plate | add(_bridge) | add(_cap) | add(_p0) | add(_p1) | add(_p2) | add(_screws)
""",
    },
    {
        "symbol": "model_guide_roller",
        "material": "solid",
        "budget": 800,
        "script": """
model_guide_roller = revolve([
    (0.0, -0.048), (0.048, -0.048), (0.044, -0.033), (0.034, -0.030),
    (0.034, -0.025), (0.038, -0.022), (0.034, -0.019), (0.034, 0.019),
    (0.038, 0.022), (0.034, 0.025), (0.034, 0.030), (0.044, 0.033),
    (0.048, 0.044), (0.016, 0.046), (0.016, 0.060), (0.008, 0.066), (0.0, 0.066)
], segs=24)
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
    {
        "symbol": "model_vinyl_plinth",
        "material": "solid",
        "budget": 3200,
        "script": """
_body = box(1.56, 1.16, 0.16, z0=-0.08) | bevel(vertical, 0.045, segs=3)
_well = cyl(0.515, 0.045, segs=40, at=(-0.14, 0.02, 0.068))
_feet = cyl(0.085, 0.042, segs=20, at=[(-0.62, -0.44, -0.095), (0.62, -0.44, -0.095), (-0.62, 0.44, -0.095), (0.62, 0.44, -0.095)])
_btn_start = cyl(0.042, 0.024, segs=20, at=(-0.62, -0.38, 0.088))
_btn_stop = cyl(0.042, 0.024, segs=20, at=(-0.49, -0.38, 0.088))
_fader_slot = box(0.028, 0.28, 0.022, at=(0.58, -0.22, 0.075))
_fader_cap = box(0.056, 0.040, 0.036, at=(0.58, -0.22, 0.096)) | bevel(vertical, 0.008, segs=2)
_antiskate = cyl(0.046, 0.036, segs=20, at=(0.58, 0.06, 0.094))
_ped_base = cyl(0.115, 0.042, segs=28, at=(0.52, 0.28, 0.095))
_ped_ring = cyl(0.086, 0.032, segs=24, at=(0.52, 0.28, 0.125))
model_vinyl_plinth = _body | cut(_well) | cut(_fader_slot) | add(_feet) | add(_btn_start) | add(_btn_stop) | add(_fader_cap) | add(_antiskate) | add(_ped_base) | add(_ped_ring)
""",
    },
    {
        "symbol": "model_vinyl_platter",
        "material": "solid",
        "budget": 2400,
        "script": """
model_vinyl_platter = revolve([
    (0.0, 0.0), (0.495, 0.0), (0.502, 0.008), (0.496, 0.044),
    (0.474, 0.072), (0.468, 0.076), (0.022, 0.076),
    (0.022, 0.132), (0.012, 0.146), (0.0, 0.146)
], segs=44)
""",
    },
    {
        "symbol": "model_vinyl_disc",
        "material": "solid",
        "budget": 2000,
        "script": """
model_vinyl_disc = revolve([
    (0.025, 0.0), (0.485, 0.0), (0.485, 0.015), (0.478, 0.020),
    (0.468, 0.020), (0.462, 0.016), (0.172, 0.016), (0.165, 0.021),
    (0.028, 0.021), (0.025, 0.018), (0.025, 0.0)
], segs=44)
""",
    },
    {
        "symbol": "model_vinyl_tonearm",
        "material": "solid",
        "budget": 2400,
        "script": """
_gimbal = cyl(0.068, 0.088, segs=24, z0=0.0)
_yoke = box(0.115, 0.072, 0.082, at=(0.0, 0.0, 0.068)) | bevel(vertical, 0.018, segs=2)
_cw_shaft = cyl(0.016, 0.19, segs=16, axis=y, at=(0.0, 0.09, 0.078))
_cw = cyl(0.048, 0.068, segs=24, axis=y, at=(0.0, 0.145, 0.078))
_wand = tube([(0.0, -0.02, 0.078), (0.025, -0.16, 0.078), (-0.015, -0.34, 0.074), (-0.055, -0.49, 0.066), (-0.078, -0.56, 0.060)], r=0.013)
_headshell = box(0.046, 0.108, 0.022, at=(-0.096, -0.612, 0.056), rot=(0, 0, -24)) | bevel(vertical, 0.008, segs=2)
_cart = box(0.032, 0.060, 0.028, at=(-0.098, -0.616, 0.036), rot=(0, 0, -24))
_lift = box(0.048, 0.012, 0.009, at=(-0.058, -0.628, 0.058), rot=(0, 0, -24))
model_vinyl_tonearm = _gimbal | add(_yoke) | add(_cw_shaft) | add(_cw) | add(_wand) | add(_headshell) | add(_cart) | add(_lift)
""",
    },
    {
        "symbol": "model_valve_socket",
        "material": "solid",
        "budget": 1800,
        "script": """
_base = cyl(0.205, 0.145, segs=32, z0=0.052)
_collar = cyl(0.232, 0.036, segs=32, z0=0.180)
_flange = pipe(0.265, 0.195, 0.022, segs=32, z0=0.052)
_bosses = cyl(0.036, 0.024, segs=12, at=[(-0.245, 0.0, 0.064), (0.245, 0.0, 0.064)])
_pins = cyl(0.013, 0.072, segs=8, at=[(0.125 * cos(2 * pi * i / 9), 0.125 * sin(2 * pi * i / 9), 0.036) for i in range(9)])
model_valve_socket = _base | add(_collar) | add(_flange) | add(_bosses) | add(_pins)
""",
    },
    {
        "symbol": "model_valve_internals",
        "material": "solid",
        "budget": 2400,
        "script": """
_a0 = cyl(0.058, 0.44, segs=20, at=(-0.068, 0.0, 0.50))
_a1 = cyl(0.058, 0.44, segs=20, at=(0.068, 0.0, 0.50))
_r0 = box(0.024, 0.145, 0.42, at=(-0.068, 0.0, 0.50))
_r1 = box(0.024, 0.145, 0.42, at=(0.068, 0.0, 0.50))
_mica_lo = cyl(0.165, 0.020, segs=28, z0=0.268)
_mica_hi = cyl(0.165, 0.020, segs=28, z0=0.712)
_rod0 = cyl(0.011, 0.64, segs=8, at=(-0.128, 0.0, 0.50))
_rod1 = cyl(0.011, 0.64, segs=8, at=(0.128, 0.0, 0.50))
_post = cyl(0.011, 0.14, segs=8, at=(0.0, 0.0, 0.78))
_getter = torus(0.072, 0.012, segs=20) | move(0.0, 0.0, 0.84)
_gstrut = box(0.016, 0.144, 0.016, at=(0.0, 0.0, 0.84))
model_valve_internals = _a0 | add(_a1) | add(_r0) | add(_r1) | add(_mica_lo) | add(_mica_hi) | add(_rod0) | add(_rod1) | add(_post) | add(_getter) | add(_gstrut)
""",
    },
    {
        "symbol": "model_valve_heater",
        "material": "solid",
        "budget": 1000,
        "script": """
_f0_lo = cyl(0.022, 0.092, segs=12, at=(-0.068, 0.0, 0.242))
_f1_lo = cyl(0.022, 0.092, segs=12, at=(0.068, 0.0, 0.242))
_f0_hi = cyl(0.020, 0.072, segs=12, at=(-0.068, 0.0, 0.752))
_f1_hi = cyl(0.020, 0.072, segs=12, at=(0.068, 0.0, 0.752))
_core = box(0.028, 0.095, 0.56, at=(0.0, 0.0, 0.50))
_tie_lo = box(0.16, 0.044, 0.024, at=(0.0, 0.0, 0.24))
_tie_hi = box(0.16, 0.040, 0.022, at=(0.0, 0.0, 0.752))
model_valve_heater = _f0_lo | add(_f1_lo) | add(_f0_hi) | add(_f1_hi) | add(_core) | add(_tie_lo) | add(_tie_hi)
""",
    },
    {
        "symbol": "model_valve_glass",
        "material": "solid",
        "budget": 2400,
        "script": """
model_valve_glass = revolve([
    (0.0, 0.205), (0.205, 0.205), (0.212, 0.235), (0.212, 0.785),
    (0.206, 0.835), (0.190, 0.885), (0.158, 0.930), (0.112, 0.968),
    (0.064, 0.996), (0.036, 1.018), (0.028, 1.050), (0.012, 1.064),
    (0.0, 1.066)
], segs=40)
""",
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
