"""High-poly 3/4 Blender 5.3.1 Cycles OptiX builder & renderer for MiBoX Valves.

Modes:
  --preview  Render 3 hero preview images (300B darkMetal, 12AX7 ivory, Off charcoal)
  --batch    Render full production atlases:
               Assets/valves_3d_chassis.png (1680x640, 3x2 of 560x320)
               Assets/valves_3d_models.png  (2800x640, 5x2 of 560x320)
               Assets/valves_3d_glow.png    (1400x320, 5x2 of 280x160)
             and write Assets/models/Cycles3D/valves_layout.json
"""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

import bpy
import bmesh
from mathutils import Vector

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import studio_common as sc

ASSETS_DIR = SCRIPT_DIR.parent.parent
PREVIEW_DIR = Path(r"C:\Users\miska\.gemini\antigravity\brain\c697266f-fdb6-41f2-8ba9-33dec8a484f4\scratch\cycles_previews")

TILE_W = 560
TILE_H = 320
GLOW_W = 280
GLOW_H = 160

# Boutique 3-tube Class-A mastering deck dimensions (meters)
CHASSIS_W = 0.276
CHASSIS_D = 0.122
FOOT_H = 0.010
BODY_H = 0.036
TOP_Z = FOOT_H + BODY_H  # 0.046 m
SOCKET_XS = (-0.076, 0.0, 0.076)
SOCKET_Y = 0.004

VALVE_SPECS = [
    # name, kind, glass_r, body_h, shoulder_style, base_h, base_style, glow_hot
    ("12AX7", "noval_box",   0.0112, 0.056, "dome",     0.006, "noval",    False),
    ("ECC82", "noval_rib",   0.0112, 0.054, "dome",     0.006, "noval",    False),
    ("EL34",  "octal_tall",  0.0175, 0.098, "dome",     0.022, "bak_brn",  False),
    ("6L6",   "octal_shld",  0.0225, 0.095, "st_slim",  0.020, "bak_blk",  False),
    ("300B",  "st_triode",   0.0275, 0.108, "st_wide",  0.022, "gold_blk", True),
    ("KT88",  "octal_kt88",  0.0255, 0.104, "st_broad", 0.020, "alu_blk",  True),
    ("EF86",  "mesh_cage",   0.0110, 0.055, "dome",     0.006, "noval",    False),
    ("6SJ7",  "metal_shell", 0.0165, 0.068, "metal_cap",0.014, "bak_blk",  False),
    ("6SN7",  "gt_dual",     0.0168, 0.076, "dome",     0.021, "bak_blk",  False),
    ("2A3",   "st_dual",     0.0245, 0.096, "st_wide",  0.020, "bak_blk",  True),
]


def build_chassis(mats: dict[str, bpy.types.Material], theme_mats: dict[str, bpy.types.Material], col, power_on: bool = True):
    objs = []
    # 4 turned isolation feet sitting flush on Z = 0.0
    for ix, fx in enumerate((-0.110, 0.110)):
        for iy, fy in enumerate((-0.042, 0.042)):
            foot = sc.add_turned_lathe(
                f"Foot_{ix}_{iy}",
                [(0.012, 0.0), (0.0135, 0.0015), (0.0135, 0.0065), (0.011, 0.0085), (0.011, FOOT_H)],
                segments=48, location=(fx, fy, 0.0), mat=mats["black_metal"], col=col,
                cap_bottom=True, cap_top=True,
            )
            ring = sc.add_turned_lathe(
                f"FootRing_{ix}_{iy}",
                [(0.0137, 0.0028), (0.0142, 0.0032), (0.0142, 0.0052), (0.0137, 0.0056)],
                segments=48, location=(fx, fy, 0.0), mat=theme_mats["accent"], col=col,
            )
            objs.extend([foot, ring])

    # Lower recessed sub-plinth skirt
    sub = sc.add_beveled_box(
        "ChassisSub", (CHASSIS_W - 0.008, CHASSIS_D - 0.008, 0.014),
        (0.0, 0.0, FOOT_H + 0.007), bevel=0.0018, segments=3, mat=theme_mats["sub"], col=col,
    )
    objs.append(sub)

    # Main chamfered top deck housing
    deck = sc.add_beveled_box(
        "ChassisDeck", (CHASSIS_W, CHASSIS_D, BODY_H - 0.012),
        (0.0, 0.0, FOOT_H + 0.012 + (BODY_H - 0.012) * 0.5),
        bevel=0.0026, segments=4, mat=theme_mats["body"], col=col,
    )
    objs.append(deck)

    # Side trim cheeks seated flush against the top deck (walnut on ivory/user, anodized on metal/dark)
    for sx in (-1, 1):
        cheek = sc.add_beveled_box(
            f"Cheek_{sx}", (0.011, CHASSIS_D - 0.002, BODY_H - 0.0125),
            (sx * (CHASSIS_W * 0.5 + 0.0022), 0.0, FOOT_H + 0.0122 + (BODY_H - 0.0125) * 0.5),
            bevel=0.0022, segments=3, mat=theme_mats["trim"], col=col,
        )
        objs.append(cheek)

    # Front brushed accent bezel strip + jewel pilot lamp
    strip = sc.add_beveled_box(
        "FrontStrip", (CHASSIS_W - 0.022, 0.0022, 0.0036),
        (0.0, -CHASSIS_D * 0.5 - 0.0005, FOOT_H + 0.024),
        bevel=0.0008, segments=2, mat=theme_mats["accent"], col=col,
    )
    objs.append(strip)

    # 4 corner countersunk top deck screws
    for fx in (-CHASSIS_W * 0.5 + 0.012, CHASSIS_W * 0.5 - 0.012):
        for fy in (-CHASSIS_D * 0.5 + 0.011, CHASSIS_D * 0.5 - 0.011):
            objs.append(sc.add_hex_screw(
                f"DeckScrew_{fx:.3f}_{fy:.3f}", (fx, fy, TOP_Z - 0.0002),
                radius=0.0024, height=0.0014, mat=theme_mats["accent"], col=col,
            ))

    # Jewel pilot lamp assembly on front apron right (lit amber when active, dark ruby glass when Off)
    jx = 0.110
    jy = -CHASSIS_D * 0.5 - 0.0008
    jz = FOOT_H + 0.024
    bezel = sc.add_turned_lathe(
        "PilotBezel",
        [(0.0046, 0.0), (0.0052, 0.001), (0.0052, 0.0028), (0.0038, 0.0038), (0.0032, 0.0032), (0.0032, 0.0)],
        segments=36, location=(jx, jy, jz), rot=(math.pi * 0.5, 0.0, 0.0), mat=mats["chrome"], col=col,
    )
    jewel_mat = (
        sc.make_pbr_mat("PilotGlassOn", (1.0, 0.30, 0.03), 0.0, 0.08, transmission=0.85,
                        emission_color=(1.0, 0.30, 0.03), emission_strength=3.6)
        if power_on else
        sc.make_pbr_mat("PilotGlassOff", (0.14, 0.04, 0.03), 0.0, 0.10, coat_weight=0.85, coat_roughness=0.04)
    )
    jewel = sc.add_turned_lathe(
        "PilotJewel",
        [(0.0032, 0.0018), (0.0031, 0.0034), (0.0022, 0.0048), (0.0004, 0.0054)],
        segments=24, location=(jx, jy, jz), rot=(math.pi * 0.5, 0.0, 0.0),
        mat=jewel_mat, col=col, cap_top=True,
    )
    objs.extend([bezel, jewel])

    # 3 recessed porcelain sockets with machined metal collars, hex screws & brass pin holes
    for si, sx in enumerate(SOCKET_XS):
        # Outer machined collar ring
        collar = sc.add_turned_lathe(
            f"SockCollar_{si}",
            [(0.0255, 0.0), (0.0262, 0.0012), (0.0254, 0.0038), (0.0205, 0.0044), (0.0195, 0.0038), (0.0195, 0.0)],
            segments=64, location=(sx, SOCKET_Y, TOP_Z - 0.0003), mat=theme_mats["collar"], col=col,
        )
        # Mounting flange ears left/right + M2.5 screws
        for side in (-1, 1):
            objs.append(sc.add_hex_screw(
                f"SockScrew_{si}_{side}",
                (sx + side * 0.029, SOCKET_Y, TOP_Z - 0.0002),
                radius=0.0022, height=0.0018, mat=mats["steel"], col=col,
            ))
        # Ceramic porcelain insert puck
        puck = sc.add_turned_lathe(
            f"SockPorcelain_{si}",
            [(0.0194, 0.0), (0.0194, 0.0048), (0.0184, 0.0056), (0.0055, 0.0056), (0.0048, 0.0045), (0.0048, 0.001)],
            segments=64, location=(sx, SOCKET_Y, TOP_Z - 0.0002), mat=theme_mats["porcelain"], col=col,
            cap_top=False,
        )
        # Dark recessed center key hole
        hole = sc.add_cylinder(
            f"SockKeyHole_{si}", 0.0048, 0.0045, (sx, SOCKET_Y, TOP_Z + 0.0022),
            segments=32, mat=mats["black_metal"], col=col,
        )
        objs.extend([collar, puck, hole])
        # 8 recessed brass-ringed octal pin sockets visible when Off
        for pi in range(8):
            ang = pi * (2.0 * math.pi / 8.0) + math.pi * 0.125
            px = sx + math.cos(ang) * 0.0115
            py = SOCKET_Y + math.sin(ang) * 0.0115
            objs.append(sc.add_turned_lathe(
                f"SockPinRing_{si}_{pi}",
                [(0.0023, 0.0053), (0.0023, 0.0059), (0.0014, 0.0059), (0.0014, 0.0053)],
                segments=20, location=(px, py, TOP_Z - 0.0002), mat=mats["brass"], col=col,
            ))
            objs.append(sc.add_cylinder(
                f"SockPinHole_{si}_{pi}", 0.00135, 0.002, (px, py, TOP_Z + 0.0048),
                segments=16, mat=mats["black_metal"], col=col,
            ))
    return objs


def _glass_profile(r: float, h: float, style: str, z0: float) -> list[tuple[float, float]]:
    if style == "dome":
        pts = [(r * 0.90, z0), (r, z0 + h * 0.05), (r, z0 + h * 0.78)]
        for i in range(1, 10):
            a = (i / 9.0) * (math.pi * 0.5)
            pts.append((max(0.0005, r * math.cos(a)), z0 + h * 0.78 + r * 0.85 * math.sin(a)))
        return pts
    if style == "st_wide":
        return [
            (r * 0.64, z0),
            (r * 0.68, z0 + h * 0.07),
            (r * 0.96, z0 + h * 0.24),
            (r * 1.00, z0 + h * 0.36),
            (r * 0.98, z0 + h * 0.46),
            (r * 0.74, z0 + h * 0.64),
            (r * 0.64, z0 + h * 0.74),
            (r * 0.60, z0 + h * 0.84),
            (r * 0.46, z0 + h * 0.93),
            (r * 0.24, z0 + h * 0.985),
            (0.0006,   z0 + h * 1.00),
        ]
    if style == "st_broad":
        return [
            (r * 0.72, z0),
            (r * 0.78, z0 + h * 0.08),
            (r * 0.98, z0 + h * 0.22),
            (r * 1.00, z0 + h * 0.50),
            (r * 0.95, z0 + h * 0.68),
            (r * 0.78, z0 + h * 0.80),
            (r * 0.64, z0 + h * 0.87),
            (r * 0.44, z0 + h * 0.945),
            (r * 0.20, z0 + h * 0.988),
            (0.0006,   z0 + h * 1.00),
        ]
    # st_slim (6L6 shouldered)
    return [
        (r * 0.72, z0),
        (r * 0.78, z0 + h * 0.08),
        (r * 0.98, z0 + h * 0.22),
        (r * 1.00, z0 + h * 0.58),
        (r * 0.92, z0 + h * 0.72),
        (r * 0.68, z0 + h * 0.84),
        (r * 0.42, z0 + h * 0.94),
        (0.0006,   z0 + h * 1.00),
    ]


def build_single_tube(
    spec,
    cx: float,
    cy: float,
    z_base: float,
    mats: dict[str, bpy.types.Material],
    col,
    glow_col,
    idx: int,
):
    name, kind, r, h, style, base_h, base_style, glow_hot = spec
    fmat = mats["filament_hot"] if glow_hot else mats["filament"]
    tag = f"{name}_{idx}"

    # Base skirt resting firmly on porcelain socket at z_base
    if kind == "metal_shell":
        # Classic stamped gunmetal steel octal tube (6SJ7)
        base = sc.add_turned_lathe(
            f"{tag}_Base",
            [(r * 1.02, 0.0), (r * 1.02, base_h * 0.85), (r * 0.95, base_h)],
            segments=64, location=(cx, cy, z_base), mat=mats["bakelite_black"], col=col, cap_bottom=True,
        )
        shell = sc.add_turned_lathe(
            f"{tag}_Shell",
            [(r * 0.96, base_h), (r * 1.00, base_h + 0.004), (r * 1.00, base_h + h * 0.84),
             (r * 0.90, base_h + h * 0.93), (r * 0.36, base_h + h * 0.96), (r * 0.34, base_h + h)],
            segments=64, location=(cx, cy, z_base), mat=mats["metal_tube"], col=col, cap_top=True,
        )
        band = sc.add_turned_lathe(
            f"{tag}_Band",
            [(r * 1.01, base_h + 0.003), (r * 1.03, base_h + 0.005), (r * 1.03, base_h + 0.009), (r * 1.01, base_h + 0.011)],
            segments=64, location=(cx, cy, z_base), mat=mats["steel"], col=col,
        )
        # Subtle glow ring visible peeking out of base ventilation slit
        sc.add_turned_lathe(
            f"{tag}_Glow",
            [(r * 0.72, base_h - 0.002), (r * 0.72, base_h + 0.003)],
            segments=32, location=(cx, cy, z_base), mat=fmat, col=glow_col,
        )
        return

    bmat = mats["bakelite_brown"] if base_style == "bak_brn" else mats["bakelite_black"]
    if base_style == "noval":
        # Exposed miniature 9-pin steel base ring sitting inside porcelain socket
        for pi in range(9):
            a = pi * (2.0 * math.pi / 9.0)
            sc.add_cylinder(
                f"{tag}_Pin_{pi}", 0.00065, 0.007,
                (cx + math.cos(a) * r * 0.62, cy + math.sin(a) * r * 0.62, z_base + 0.002),
                segments=12, mat=mats["steel"], col=col,
            )
        glass_z0 = z_base + 0.0045
    else:
        sc.add_turned_lathe(
            f"{tag}_Base",
            [(r * 0.76, 0.0), (r * 0.79, 0.002), (r * 0.79, base_h * 0.88), (r * 0.73, base_h)],
            segments=64, location=(cx, cy, z_base), mat=bmat, col=col, cap_bottom=True, cap_top=True,
        )
        if base_style in ("gold_blk", "alu_blk"):
            cmat = mats["brass"] if base_style == "gold_blk" else mats["steel"]
            sc.add_turned_lathe(
                f"{tag}_Collar",
                [(r * 0.80, 0.001), (r * 0.815, 0.003), (r * 0.815, 0.0085), (r * 0.798, 0.010)],
                segments=64, location=(cx, cy, z_base), mat=cmat, col=col,
            )
        glass_z0 = z_base + base_h - 0.002

    # Inner anode plate architecture
    in_z0 = glass_z0 + h * 0.14
    in_z1 = glass_z0 + h * 0.70
    in_h = in_z1 - in_z0
    in_cz = (in_z0 + in_z1) * 0.5
    pr = r * 0.52

    if kind == "mesh_cage":
        # Perforated stacked rings simulating metallic EF86 mesh shield
        for ri in range(10):
            rz = in_z0 + (ri + 0.5) * (in_h / 10.0)
            sc.add_turned_lathe(
                f"{tag}_Ring_{ri}",
                [(pr * 0.96, rz - 0.0007), (pr * 1.04, rz - 0.0007), (pr * 1.04, rz + 0.0007), (pr * 0.96, rz + 0.0007)],
                segments=40, location=(cx, cy, 0.0), mat=mats["steel"], col=col,
            )
        for vi in range(10):
            a = vi * (2.0 * math.pi / 10.0)
            sc.add_cylinder(
                f"{tag}_CageRod_{vi}", 0.00045, in_h,
                (cx + math.cos(a) * pr, cy + math.sin(a) * pr, in_cz),
                segments=8, mat=mats["steel"], col=col,
            )
    elif kind in ("noval_box", "noval_rib", "gt_dual", "st_dual"):
        # Twin side-by-side graphite anode plates (classic dual triode)
        sep = r * 0.25
        for side in (-1, 1):
            sc.add_beveled_box(
                f"{tag}_Plate_{side}", (r * 0.44, r * 0.34, in_h),
                (cx + side * sep, cy, in_cz), bevel=0.0009, segments=2,
                mat=mats["graphite"], col=col,
            )
            # Side heat-dissipation rib fin
            sc.add_beveled_box(
                f"{tag}_Rib_{side}", (r * 0.06, r * 0.44, in_h * 0.88),
                (cx + side * (sep + r * 0.16), cy, in_cz), bevel=0.0004, segments=1,
                mat=mats["graphite"], col=col,
            )
    else:
        # Large sculpted carbonized box/cylindrical power anode (300B, EL34, 6L6, KT88)
        sc.add_beveled_box(
            f"{tag}_Plate", (r * 0.86, r * 0.56, in_h * 0.96),
            (cx, cy, in_cz), bevel=0.0022, segments=3,
            mat=mats["graphite"], col=col,
        )
        for sx in (-1, 1):
            for fy in (-1, 1):
                sc.add_beveled_box(
                    f"{tag}_Wing_{sx}_{fy}", (r * 0.08, r * 0.22, in_h * 0.84),
                    (cx + sx * r * 0.45, cy + fy * r * 0.15, in_cz), bevel=0.0005, segments=1,
                    mat=mats["graphite"], col=col,
                )

    # Top and bottom translucent mica spacer discs
    for mi, mz in enumerate((in_z0, in_z1)):
        sc.add_cylinder(
            f"{tag}_Mica_{mi}", r * 0.72, 0.0012, (cx, cy, mz),
            segments=32, mat=mats["mica"], col=col,
        )

    # Twin copper side support posts (catch gorgeous warm highlights through glass!)
    for side in (-1, 1):
        sc.add_cylinder(
            f"{tag}_Post_{side}", max(0.0005, r * 0.042), in_h + 0.012,
            (cx + side * r * 0.58, cy, in_cz), segments=12, mat=mats["copper"], col=col,
        )

    # Internal heater/filament rods (placed in BOTH main tube collection and pure-glow pass)
    fil_xs = (-r * 0.25, r * 0.25) if kind in ("noval_box", "noval_rib", "gt_dual", "st_dual") else (-r * 0.12, 0.0, r * 0.12)
    for fi, fx in enumerate(fil_xs):
        # Upper & lower glowing cathode/filament visible above & below the graphite plates!
        for tip_z, tip_h in ((in_z0 - 0.0022, 0.0072), (in_z1 + 0.0022, 0.0058)):
            sc.add_cylinder(
                f"{tag}_Fil_{fi}_{tip_z:.4f}", max(0.0007, r * 0.055), tip_h,
                (cx + fx, cy, tip_z), segments=12, mat=fmat, col=col,
            )
            sc.add_cylinder(
                f"{tag}_GlowFil_{fi}_{tip_z:.4f}", max(0.0009, r * 0.068), tip_h * 1.15,
                (cx + fx, cy, tip_z), segments=12, mat=fmat, col=glow_col,
            )
        # Central vertical glowing ribbon core visible through front plate slit
        sc.add_cylinder(
            f"{tag}_FilCore_{fi}", max(0.0006, r * 0.042), in_h * 0.78,
            (cx + fx, cy - r * 0.29, in_cz), segments=10, mat=fmat, col=col,
        )
        sc.add_cylinder(
            f"{tag}_GlowCore_{fi}", max(0.0008, r * 0.052), in_h * 0.80,
            (cx + fx, cy - r * 0.29, in_cz), segments=10, mat=fmat, col=glow_col,
        )

    # Top metallic getter halo ring
    sc.add_turned_lathe(
        f"{tag}_Getter",
        [(r * 0.28, in_z1 + 0.008), (r * 0.34, in_z1 + 0.008), (r * 0.34, in_z1 + 0.010), (r * 0.28, in_z1 + 0.010)],
        segments=28, location=(cx, cy, 0.0), mat=mats["getter_silver"], col=col,
    )

    # Outer borosilicate glass envelope (Thin Wall + real IOR 1.47 + Subdivision for silky ST curves!)
    gmat = mats["glass_smoked"] if style in ("dome", "st_broad") else mats["glass_clear"]
    glass_pts = _glass_profile(r, h, style, glass_z0)
    glass_obj = sc.add_turned_lathe(
        f"{tag}_Glass", glass_pts, segments=72, location=(cx, cy, 0.0),
        mat=gmat, col=col, cap_bottom=False, cap_top=False,
    )
    if style != "dome":
        sub = glass_obj.modifiers.new("SmoothST", "SUBSURF")
        sub.levels = 2
        sub.render_levels = 2


def build_valves_scene(theme: str, valve_idx: int | None, width: int, height: int, samples: int):
    sc.clear_scene()
    scene = bpy.context.scene
    sc.setup_cycles_optix(scene, width=width, height=height, samples=samples, transparent=True, exposure=-0.35)
    sc.set_world_studio_gradient(scene, (0.015, 0.018, 0.024, 1.0), (0.14, 0.16, 0.21, 1.0), strength=0.45)

    mats = sc.make_shared_mats()
    tmats = sc.make_theme_materials(theme)
    rig = sc.setup_studio_rig(target=(0.0, 0.0, 0.072), scale=0.65, key_mult=0.95)
    # Tight overhead key keeps contact shadow tucked cleanly beneath the chassis
    rig["key"].location = Vector((-0.24, -0.32, 0.58))
    sc.point_at(rig["key"], (0.0, 0.0, 0.05))
    cam = sc.setup_camera("HeroCam", location=(-0.165, -0.775, 0.242), target=(0.0, 0.0, 0.076), lens_mm=70.0)

    col_chassis = sc.create_collection("Chassis")
    col_tubes = sc.create_collection("Tubes")
    col_glow = sc.create_collection("Glow")

    build_chassis(mats, tmats, col_chassis, power_on=(valve_idx is not None))
    if valve_idx is not None:
        spec = VALVE_SPECS[valve_idx]
        for ti, sx in enumerate(SOCKET_XS):
            build_single_tube(spec, sx, SOCKET_Y, TOP_Z + 0.0028, mats, col_tubes, col_glow, ti)

    sc.set_collection_visibility(col_glow, False)
    return scene, cam, rig, col_chassis, col_tubes, col_glow


def compose_sheet(tiles: list[Path], cols: int, rows: int, tw: int, th: int, out_path: Path) -> None:
    from PIL import Image
    sheet = Image.new("RGBA", (cols * tw, rows * th), (0, 0, 0, 0))
    for i, p in enumerate(tiles):
        im = Image.open(p).convert("RGBA")
        if im.size != (tw, th):
            im = im.resize((tw, th), Image.Resampling.LANCZOS)
        sheet.paste(im, ((i % cols) * tw, (i // cols) * th))
    out_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_path, optimize=True)
    print(f"Saved {out_path} ({sheet.width}x{sheet.height}, {out_path.stat().st_size / 1024:.1f} KB)")


def main() -> None:
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    mode = argv[0] if argv else "--preview"
    PREVIEW_DIR.mkdir(parents=True, exist_ok=True)

    if mode == "--preview":
        # Save master blend for inspection + render 3 hero previews
        scene, cam, rig, _, _, _ = build_valves_scene("darkMetal", 4, TILE_W, TILE_H, 80)
        bpy.ops.wm.save_as_mainfile(filepath=str(SCRIPT_DIR / "valves_master.blend"))
        sc.render_to(scene, PREVIEW_DIR / "valve_300B_darkMetal.png")

        scene, _, _, _, _, _ = build_valves_scene("ivory", 0, TILE_W, TILE_H, 80)
        sc.render_to(scene, PREVIEW_DIR / "valve_12AX7_ivory.png")

        scene, _, _, _, _, _ = build_valves_scene("charcoal", None, TILE_W, TILE_H, 64)
        sc.render_to(scene, PREVIEW_DIR / "valve_off_charcoal.png")
        return

    # Full production batch
    tmp = SCRIPT_DIR / "_tmp_valves"
    tmp.mkdir(parents=True, exist_ok=True)

    for idx, theme in enumerate(sc.THEMES):
        print(f"Rendering Valve chassis [{idx}] {theme}...")
        scene, cam, _, _, _, _ = build_valves_scene(theme, None, TILE_W, TILE_H, 72)
        sc.render_to(scene, tmp / f"chassis_{idx}_{theme}.png")

    for vi, spec in enumerate(VALVE_SPECS):
        print(f"Rendering Valve model [{vi}] {spec[0]} (3 tubes in perspective + glow pass)...")
        scene, cam, rig, col_chassis, col_tubes, col_glow = build_valves_scene("darkMetal", vi, TILE_W, TILE_H, 80)
        for obj in col_chassis.objects:
            if obj.type == "MESH":
                if "SockPorcelain" in obj.name or "SockCollar" in obj.name or "ChassisDeck" in obj.name:
                    obj.is_holdout = True
                else:
                    obj.is_shadow_catcher = True
        rig["ground"].hide_render = True
        sc.render_to(scene, tmp / f"model_{vi}_{spec[0]}.png")

        sc.set_collection_visibility(col_glow, True)
        sc.set_collection_visibility(col_tubes, False)
        sc.set_collection_visibility(col_chassis, False)
        for obj in rig.values():
            obj.hide_render = True
        scene.world.node_tree.nodes.clear()
        scene.render.film_transparent = False
        scene.render.image_settings.color_mode = "RGB"
        scene.render.resolution_x = GLOW_W
        scene.render.resolution_y = GLOW_H
        scene.cycles.samples = 32
        sc.render_to(scene, tmp / f"glow_{vi}_{spec[0]}.png")

    # Export exact camera-projected layout metadata
    scene, cam, _, _, _, _ = build_valves_scene("darkMetal", None, TILE_W, TILE_H, 8)
    bpy.context.view_layer.update()
    layout = {
        "tileW": TILE_W,
        "tileH": TILE_H,
        "glowW": GLOW_W,
        "glowH": GLOW_H,
        "cols": 5,
        "count": len(VALVE_SPECS),
        "sockets": [list(sc.world_to_uv(scene, cam, (sx, SOCKET_Y, TOP_Z + 0.005))) for sx in SOCKET_XS],
        "pilot": list(sc.world_to_uv(scene, cam, (0.110, -CHASSIS_D * 0.5 - 0.004, FOOT_H + 0.024))),
        "models": [spec[0] for spec in VALVE_SPECS],
    }
    (SCRIPT_DIR / "valves_layout.json").write_text(json.dumps(layout, indent=2), encoding="utf-8")
    print("Wrote valves_layout.json")


if __name__ == "__main__":
    main()
