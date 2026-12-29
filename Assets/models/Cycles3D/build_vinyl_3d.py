"""High-poly 3/4 Blender 5.3.1 Cycles OptiX builder & renderer for MiBoX Vinyl.

Pure Cycles holdout architecture:
  - vinyl_3d_themes.png (2304x864, 3x2 of 768x432): 6 themes plinth + strobe platter + slipmat
  - vinyl_3d_discs.png  (3584x320, 7x1 of 512x320 cropped rect): 7 real 3D pressings
  - vinyl_3d_parts.png  (1152x768, 3x2 of 384x384 cropped rect): tonearm + spindle holdout cutouts
  - vinyl_layout.json: exact world_to_camera_view rects & LED positions
"""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

import bpy
import bmesh
from mathutils import Euler, Vector

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import studio_common as sc

ASSETS_DIR = SCRIPT_DIR.parent.parent
PREVIEW_DIR = Path(r"C:\Users\miska\.gemini\antigravity\brain\c697266f-fdb6-41f2-8ba9-33dec8a484f4\scratch\cycles_previews")

FULL_W = 768
FULL_H = 432

# Audiophile direct-drive reference turntable dimensions (meters)
PLINTH_W = 0.448
PLINTH_D = 0.348
FOOT_H = 0.016
BODY_H = 0.046
TOP_Z = FOOT_H + BODY_H  # 0.062 m
PLATTER_CX = -0.042
PLATTER_CY = 0.0
PLATTER_R = 0.164
MAT_TOP_Z = TOP_Z + 0.0195

# Cropped sub-regions in normalized [0..1] full-frame UV coordinates
DISC_CROP = (0.04, 0.12, 0.78, 0.88)   # (u0, v0, u1, v1) -> 512x320 tile
ARM_CROP = (0.34, 0.04, 0.88, 0.86)    # (u0, v0, u1, v1) -> 384x384 tile (covers spindle + arm!)

DISC_NAMES = ["LP", "Single45", "Shellac78", "Worn", "Dubplate", "HalfSpeed", "Off"]


def load_label_mat(name: str, out_path: Path, roughness: float = 0.62) -> bpy.types.Material:
    img = bpy.data.images.load(str(out_path), check_existing=True)
    mat = bpy.data.materials.new(name)
    nt = sc._ensure_nodes(mat)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = img
    nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    sc.set_bsdf_input(bsdf, "Roughness", float(roughness))
    sc.set_bsdf_input(bsdf, "Specular IOR Level", 0.32)
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def add_disc_with_uv(name: str, outer_r: float, inner_r: float, z_bot: float, z_top: float, cx: float, cy: float, mat, col, segs: int = 128):
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    r_in = max(0.0005, inner_r)
    rings_b, rings_t = [], []
    for i in range(segs):
        a = 2.0 * math.pi * i / segs
        ca, sa = math.cos(a), math.sin(a)
        rings_b.append((bm.verts.new((r_in * ca, r_in * sa, z_bot)),
                        bm.verts.new((outer_r * ca, outer_r * sa, z_bot))))
        rings_t.append((bm.verts.new((r_in * ca, r_in * sa, z_top)),
                        bm.verts.new((outer_r * ca, outer_r * sa, z_top))))
    for i in range(segs):
        j = (i + 1) % segs
        # Top face
        f_top = bm.faces.new((rings_t[i][0], rings_t[i][1], rings_t[j][1], rings_t[j][0]))
        for lp in f_top.loops:
            u = 0.5 + (lp.vert.co.x / (2.0 * outer_r))
            v = 0.5 + (lp.vert.co.y / (2.0 * outer_r))
            lp[uv_layer].uv = (u, v)
        # Bottom face
        bm.faces.new((rings_b[j][0], rings_b[j][1], rings_b[i][1], rings_b[i][0]))
        # Outer rim
        bm.faces.new((rings_b[i][1], rings_b[j][1], rings_t[j][1], rings_t[i][1]))
        # Inner hole rim
        bm.faces.new((rings_b[j][0], rings_b[i][0], rings_t[i][0], rings_t[j][0]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = Vector((cx, cy, 0.0))
    for p in obj.data.polygons:
        p.use_smooth = True
    # Preserve razor-sharp flat top/bottom vinyl & label faces (zero pillow shading!)
    es = obj.modifiers.new("FlatTop", "EDGE_SPLIT")
    es.split_angle = math.radians(40.0)
    if mat is not None:
        obj.data.materials.append(mat)
    return sc.link_obj(obj, col)


def build_plinth_and_platter(mats, tmats, col_plinth, col_spindle):
    # 4 damped knurled isolation feet sitting flush on Z = 0.0
    for ix, fx in enumerate((-0.184, 0.184)):
        for iy, fy in enumerate((-0.138, 0.138)):
            sc.add_turned_lathe(
                f"Foot_{ix}_{iy}",
                [(0.022, 0.0), (0.024, 0.002), (0.024, 0.011), (0.020, 0.013), (0.020, FOOT_H)],
                segments=48, location=(fx, fy, 0.0), mat=mats["rubber"], col=col_plinth,
                cap_bottom=True, cap_top=True,
            )
            sc.add_turned_lathe(
                f"FootTrim_{ix}_{iy}",
                [(0.0243, 0.0045), (0.0252, 0.0052), (0.0252, 0.0085), (0.0243, 0.0092)],
                segments=48, location=(fx, fy, 0.0), mat=tmats["accent"], col=col_plinth,
            )

    # Lower recessed sub-chassis
    sc.add_beveled_box(
        "SubPlinth", (PLINTH_W - 0.014, PLINTH_D - 0.014, 0.018),
        (0.0, 0.0, FOOT_H + 0.009), bevel=0.0028, segments=3, mat=tmats["sub"], col=col_plinth,
    )
    # Main chamfered top plinth
    sc.add_beveled_box(
        "MainPlinth", (PLINTH_W, PLINTH_D, BODY_H - 0.016),
        (0.0, 0.0, FOOT_H + 0.016 + (BODY_H - 0.016) * 0.5),
        bevel=0.0038, segments=4, mat=tmats["body"], col=col_plinth,
    )

    # Heavy die-cast stepped aluminum platter (128 radial segments)
    sc.add_turned_lathe(
        "Platter",
        [
            (0.165, TOP_Z - 0.001),
            (0.166, TOP_Z + 0.001),
            (0.162, TOP_Z + 0.015),
            (0.158, TOP_Z + 0.0175),
            (0.152, TOP_Z + 0.0175),
            (0.152, TOP_Z + 0.014),
        ],
        segments=128, location=(PLATTER_CX, PLATTER_CY, 0.0), mat=mats["black_metal"], col=col_plinth,
        cap_bottom=False, cap_top=True,
    )
    # Polished sloped silver rim bevel
    sc.add_turned_lathe(
        "PlatterLip",
        [(0.1625, TOP_Z + 0.0145), (0.160, TOP_Z + 0.0176), (0.154, TOP_Z + 0.0178)],
        segments=128, location=(PLATTER_CX, PLATTER_CY, 0.0), mat=mats["steel"], col=col_plinth,
    )
    # 3 concentric rows of REAL 3D raised strobe dots around platter bevel!
    bm = bmesh.new()
    for row_i, (rz, dr, n_dots) in enumerate(((TOP_Z + 0.0045, 0.0014, 72), (TOP_Z + 0.0092, 0.0019, 72), (TOP_Z + 0.0132, 0.0013, 72))):
        rr = 0.1642 - row_i * 0.0016
        for i in range(n_dots):
            a = 2.0 * math.pi * i / n_dots + (row_i * math.pi / n_dots)
            px = PLATTER_CX + math.cos(a) * rr
            py = PLATTER_CY + math.sin(a) * rr
            ret = bmesh.ops.create_icosphere(bm, subdivisions=1, radius=dr)
            for v in ret["verts"]:
                v.co.x *= 0.8
                v.co.y *= 1.15
                v.co.z *= 0.85
                v.co += Vector((px, py, rz))
    smesh = bpy.data.meshes.new("StrobeDots")
    bm.to_mesh(smesh)
    bm.free()
    sobj = bpy.data.objects.new("StrobeDots", smesh)
    sobj.data.materials.append(mats["chrome"])
    sc.link_obj(sobj, col_plinth)

    # Ribbed matte audiophile slipmat (flat crisp top with subtle groove rings)
    slipmat = sc.add_turned_lathe(
        "Slipmat",
        [(0.150, TOP_Z + 0.016), (0.150, MAT_TOP_Z), (0.104, MAT_TOP_Z), (0.102, MAT_TOP_Z - 0.0008),
         (0.056, MAT_TOP_Z - 0.0008), (0.054, MAT_TOP_Z), (0.0055, MAT_TOP_Z)],
        segments=128, location=(PLATTER_CX, PLATTER_CY, 0.0), mat=mats["rubber"], col=col_plinth,
        cap_bottom=False, cap_top=True,
    )
    es_sm = slipmat.modifiers.new("FlatMat", "EDGE_SPLIT")
    es_sm.split_angle = math.radians(38.0)

    # Recessed front-left START/STOP brushed rectangular button + status LED dot
    sc.add_beveled_box(
        "StartBezel", (0.046, 0.030, 0.004), (-0.172, -0.128, TOP_Z + 0.0008),
        bevel=0.001, segments=2, mat=tmats["dark_hw"], col=col_plinth,
    )
    sc.add_beveled_box(
        "StartBtn", (0.040, 0.024, 0.0055), (-0.172, -0.128, TOP_Z + 0.0022),
        bevel=0.0012, segments=2, mat=tmats["accent"], col=col_plinth,
    )
    # 33 / 45 / 78 speed buttons
    for bi, bx in enumerate((-0.118, -0.098, -0.078)):
        sc.add_beveled_box(
            f"SpeedBtn_{bi}", (0.015, 0.014, 0.0042), (bx, -0.136, TOP_Z + 0.0016),
            bevel=0.0009, segments=2, mat=tmats["dark_hw"], col=col_plinth,
        )
    # Angled strobe illuminator tower
    sc.add_beveled_box(
        "StrobeTower", (0.022, 0.020, 0.018), (-0.184, -0.096, TOP_Z + 0.0075),
        bevel=0.0018, segments=3, mat=tmats["dark_hw"], col=col_plinth,
    )
    sc.add_turned_lathe(
        "StrobeLens",
        [(0.0034, 0.0), (0.0034, 0.002), (0.001, 0.0035)],
        segments=20, location=(-0.174, -0.088, TOP_Z + 0.010), rot=(-0.3, -1.1, 0.5),
        mat=sc.make_pbr_mat("StrobeGlow", (1.0, 0.36, 0.05), 0.0, 0.1, emission_color=(1.0, 0.36, 0.05), emission_strength=4.5),
        col=col_plinth,
    )

    # Right-side recessed precision pitch fader channel + machined slider cap
    sc.add_beveled_box(
        "PitchPlate", (0.036, 0.140, 0.0022), (0.186, -0.048, TOP_Z + 0.0008),
        bevel=0.0008, segments=2, mat=tmats["dark_hw"], col=col_plinth,
    )
    sc.add_beveled_box(
        "PitchSlot", (0.004, 0.112, 0.0028), (0.186, -0.048, TOP_Z + 0.0011),
        bevel=0.0004, segments=1, mat=mats["rubber"], col=col_plinth,
    )
    sc.add_beveled_box(
        "PitchCap", (0.018, 0.022, 0.012), (0.186, -0.048, TOP_Z + 0.0075),
        bevel=0.0014, segments=2, mat=tmats["accent"], col=col_plinth,
    )

    # Real 3D lathe-turned stainless center spindle (inside col_spindle so it always renders ON TOP of records!)
    sc.add_turned_lathe(
        "CenterSpindle",
        [(0.0042, MAT_TOP_Z - 0.002), (0.0042, MAT_TOP_Z + 0.0025),
         (0.0036, MAT_TOP_Z + 0.0035), (0.0036, MAT_TOP_Z + 0.0165),
         (0.0022, MAT_TOP_Z + 0.0195), (0.0002, MAT_TOP_Z + 0.0205)],
        segments=48, location=(PLATTER_CX, PLATTER_CY, 0.0), mat=mats["chrome"], col=col_spindle,
        cap_top=True,
    )


def build_tonearm(mats, tmats, col_arm):
    gx, gy = 0.148, 0.092
    # Base mounting ring & VTA adjustment dial
    sc.add_turned_lathe(
        "ArmBase",
        [(0.046, TOP_Z - 0.001), (0.046, TOP_Z + 0.007), (0.040, TOP_Z + 0.012),
         (0.036, TOP_Z + 0.012), (0.034, TOP_Z + 0.022), (0.026, TOP_Z + 0.024)],
        segments=64, location=(gx, gy, 0.0), mat=tmats["dark_hw"], col=col_arm, cap_top=True,
    )
    sc.add_turned_lathe(
        "VtaRing",
        [(0.0405, TOP_Z + 0.0075), (0.042, TOP_Z + 0.0085), (0.042, TOP_Z + 0.0115), (0.0405, TOP_Z + 0.0125)],
        segments=64, location=(gx, gy, 0.0), mat=tmats["accent"], col=col_arm,
    )
    # Gimbal yoke tower & precision chrome pivot screws
    piv_z = TOP_Z + 0.044
    sc.add_turned_lathe(
        "GimbalRing",
        [(0.023, piv_z - 0.018), (0.025, piv_z - 0.014), (0.025, piv_z + 0.016),
         (0.022, piv_z + 0.019), (0.016, piv_z + 0.019)],
        segments=48, location=(gx, gy, 0.0), mat=mats["black_metal"], col=col_arm, cap_top=True,
    )
    sc.add_cylinder("GimbalBar", 0.0075, 0.042, (gx, gy, piv_z), rot=(0.0, math.pi * 0.5, 0.45), segments=32, mat=tmats["accent"], col=col_arm)
    # Counterweight stub + heavy stepped knurled stainless counterweight
    sc.add_cylinder("CwStub", 0.0046, 0.052, (gx + 0.024, gy + 0.018, piv_z), rot=(1.57, 0.0, -0.92), segments=28, mat=mats["chrome"], col=col_arm)
    sc.add_turned_lathe(
        "Counterweight",
        [(0.0145, 0.0), (0.0155, 0.002), (0.0155, 0.022), (0.0142, 0.024), (0.0055, 0.024)],
        segments=48, location=(gx + 0.032, gy + 0.026, piv_z), rot=(1.57, 0.0, -0.92),
        mat=mats["steel"], col=col_arm, cap_bottom=True, cap_top=True,
    )
    # Anti-skate dial
    sc.add_cylinder("AntiSkate", 0.008, 0.010, (gx + 0.036, gy - 0.018, TOP_Z + 0.014), segments=32, bevel=0.001, mat=tmats["accent"], col=col_arm)

    # Smooth swept chrome S-shaped tonearm tube riding onto the outer groove of the platter!
    arm_pts = [
        (gx, gy, piv_z),
        (gx - 0.016, gy - 0.042, piv_z - 0.004),
        (gx - 0.026, gy - 0.095, piv_z - 0.008),
        (gx - 0.052, gy - 0.145, piv_z - 0.011),
        (gx - 0.072, gy - 0.180, piv_z - 0.014),
    ]
    sc.add_swept_tube("TonearmTube", arm_pts, radius=0.0036, bevel_res=10, resolution_u=24, mat=mats["chrome"], col=col_arm)

    # SME collar nut, perforated headshell, finger lift, cartridge body & stylus
    hx, hy, hz = gx - 0.076, gy - 0.194, MAT_TOP_Z + 0.019
    sc.add_cylinder("SmeCollar", 0.0058, 0.012, (gx - 0.072, gy - 0.181, hz + 0.006), rot=(1.35, 0.0, 0.42), segments=28, mat=mats["black_metal"], col=col_arm)
    shell = sc.add_beveled_box(
        "Headshell", (0.018, 0.038, 0.0034), (hx - 0.006, hy - 0.004, hz),
        bevel=0.0008, segments=2, mat=mats["black_metal"], col=col_arm, rot=(0.0, 0.0, -0.42),
    )
    # 2 machined headshell screws
    for side in (-1, 1):
        sc.add_hex_screw(
            f"HsScrew_{side}", (hx - 0.006 + side * 0.005, hy - 0.004, hz + 0.0016),
            radius=0.0014, height=0.0012, mat=mats["chrome"], col=col_arm,
        )
    # Finger lift sweep
    sc.add_swept_tube(
        "FingerLift",
        [(hx + 0.002, hy - 0.002, hz + 0.001), (hx + 0.016, hy + 0.004, hz + 0.003), (hx + 0.022, hy + 0.008, hz + 0.006)],
        radius=0.0011, bevel_res=6, mat=mats["steel"], col=col_arm,
    )
    # Sculpted audiophile cartridge body & metallic cantilever dipping into the record groove
    sc.add_beveled_box(
        "Cartridge", (0.015, 0.024, 0.012), (hx - 0.008, hy - 0.008, hz - 0.0075),
        bevel=0.0016, segments=2, mat=tmats["accent"], col=col_arm, rot=(0.0, 0.0, -0.42),
    )
    sc.add_swept_tube(
        "Cantilever",
        [(hx - 0.010, hy - 0.014, hz - 0.013), (hx - 0.012, hy - 0.019, MAT_TOP_Z + 0.0025)],
        radius=0.0006, bevel_res=4, mat=mats["chrome"], col=col_arm,
    )


def build_pressing(disc_idx: int, mats, col_disc):
    if disc_idx == 6:
        return  # Off = bare slipmat!
    tmp_lbl = SCRIPT_DIR / "_tmp_vinyl" / "labels"
    z0 = MAT_TOP_Z + 0.0002

    if disc_idx == 0:  # Standard 12" LP
        pvc = sc.make_radial_groove_mat("LpPvc", (0.012, 0.012, 0.015), roughness=0.22, groove_scale=440, coat_weight=0.62)
        lbl = load_label_mat("LpLbl", tmp_lbl / "lp.png")
        add_disc_with_uv("Disc_LP", 0.148, 0.050, z0, z0 + 0.0020, PLATTER_CX, PLATTER_CY, pvc, col_disc)
        add_disc_with_uv("Lbl_LP", 0.0502, 0.0042, z0 + 0.0002, z0 + 0.0022, PLATTER_CX, PLATTER_CY, lbl, col_disc)
    elif disc_idx == 1:  # 7" Single 45 w/ REAL 3D yellow 3-prong spider adapter!
        pvc = sc.make_radial_groove_mat("S45Pvc", (0.010, 0.010, 0.013), roughness=0.20, groove_scale=360, coat_weight=0.68)
        lbl = load_label_mat("S45Lbl", tmp_lbl / "s45.png")
        add_disc_with_uv("Disc_45", 0.092, 0.036, z0, z0 + 0.0018, PLATTER_CX, PLATTER_CY, pvc, col_disc)
        add_disc_with_uv("Lbl_45", 0.0362, 0.0195, z0 + 0.0002, z0 + 0.0020, PLATTER_CX, PLATTER_CY, lbl, col_disc)
        # Real 3D beveled yellow 3-prong spider adapter sitting inside 45 center hole
        sc.add_turned_lathe(
            "SpiderOuter",
            [(0.0192, z0), (0.0192, z0 + 0.0038), (0.0182, z0 + 0.0045), (0.0135, z0 + 0.0045), (0.0135, z0)],
            segments=48, location=(PLATTER_CX, PLATTER_CY, 0.0), mat=mats["spider_yellow"], col=col_disc,
        )
        sc.add_turned_lathe(
            "SpiderHub",
            [(0.0072, z0), (0.0072, z0 + 0.0048), (0.0041, z0 + 0.0048), (0.0041, z0)],
            segments=32, location=(PLATTER_CX, PLATTER_CY, 0.0), mat=mats["spider_yellow"], col=col_disc,
        )
        for pi in range(3):
            a = pi * (2.0 * math.pi / 3.0) + 0.45
            sc.add_beveled_box(
                f"SpiderSpoke_{pi}", (0.0038, 0.010, 0.0042),
                (PLATTER_CX + math.cos(a) * 0.0102, PLATTER_CY + math.sin(a) * 0.0102, z0 + 0.0022),
                bevel=0.0008, segments=2, mat=mats["spider_yellow"], col=col_disc, rot=(0.0, 0.0, a - math.pi * 0.5),
            )
    elif disc_idx == 2:  # 10" Shellac 78
        sh = sc.make_radial_groove_mat("Shellac", (0.068, 0.036, 0.018), roughness=0.38, groove_scale=280, coat_weight=0.28, anisotropic=0.58)
        lbl = load_label_mat("ShLbl", tmp_lbl / "s78.png", roughness=0.72)
        add_disc_with_uv("Disc_78", 0.126, 0.044, z0, z0 + 0.0028, PLATTER_CX, PLATTER_CY, sh, col_disc)
        add_disc_with_uv("Lbl_78", 0.0442, 0.0042, z0 + 0.0002, z0 + 0.0030, PLATTER_CX, PLATTER_CY, lbl, col_disc)
    elif disc_idx == 3:  # 12" Worn Classic
        wp = sc.make_radial_groove_mat("WornPvc", (0.026, 0.024, 0.026), roughness=0.38, groove_scale=420, coat_weight=0.24, wear=0.68)
        lbl = load_label_mat("WornLbl", tmp_lbl / "worn.png", roughness=0.80)
        add_disc_with_uv("Disc_Worn", 0.148, 0.050, z0, z0 + 0.0020, PLATTER_CX, PLATTER_CY, wp, col_disc)
        add_disc_with_uv("Lbl_Worn", 0.0502, 0.0042, z0 + 0.0002, z0 + 0.0022, PLATTER_CX, PLATTER_CY, lbl, col_disc)
    elif disc_idx == 4:  # 10" Dubplate w/ exposed aluminum core bevel & drive-pin hole!
        ac = sc.make_radial_groove_mat("Acetate", (0.008, 0.006, 0.010), roughness=0.12, groove_scale=480, coat_weight=0.92, coat_roughness=0.04)
        lbl = load_label_mat("DubLbl", tmp_lbl / "dub.png", roughness=0.58)
        add_disc_with_uv("Disc_DubAlu", 0.128, 0.044, z0, z0 + 0.0022, PLATTER_CX, PLATTER_CY, mats["steel"], col_disc)
        add_disc_with_uv("Disc_Dub", 0.126, 0.044, z0 + 0.0006, z0 + 0.0029, PLATTER_CX, PLATTER_CY, ac, col_disc)
        add_disc_with_uv("Lbl_Dub", 0.0442, 0.0042, z0 + 0.0008, z0 + 0.0031, PLATTER_CX, PLATTER_CY, lbl, col_disc)
        # Off-center dark recessed drive-pin hole
        sc.add_cylinder("DubPinHole", 0.0034, 0.002, (PLATTER_CX + 0.022, PLATTER_CY - 0.006, z0 + 0.0024), segments=24, mat=mats["rubber"], col=col_disc)
    elif disc_idx == 5:  # 12" Half-Speed Master w/ real 3D CNC stainless record stabilizer puck!
        hs = sc.make_radial_groove_mat("HalfSpeedPvc", (0.006, 0.007, 0.010), roughness=0.14, groove_scale=520, coat_weight=0.95, coat_roughness=0.03)
        lbl = load_label_mat("HsLbl", tmp_lbl / "hs.png", roughness=0.45)
        add_disc_with_uv("Disc_HS", 0.148, 0.050, z0, z0 + 0.0024, PLATTER_CX, PLATTER_CY, hs, col_disc)
        add_disc_with_uv("Lbl_HS", 0.0502, 0.0042, z0 + 0.0002, z0 + 0.0026, PLATTER_CX, PLATTER_CY, lbl, col_disc)
        # Heavy CNC turned aluminum record clamp puck
        sc.add_turned_lathe(
            "RecordPuck",
            [(0.038, z0 + 0.0026), (0.038, z0 + 0.012), (0.035, z0 + 0.016),
             (0.030, z0 + 0.018), (0.028, z0 + 0.024), (0.024, z0 + 0.0265), (0.004, z0 + 0.0265)],
            segments=64, location=(PLATTER_CX, PLATTER_CY, 0.0), mat=mats["steel"], col=col_disc, cap_top=True,
        )


def build_vinyl_scene(theme: str, disc_idx: int, width: int, height: int, samples: int):
    sc.clear_scene()
    scene = bpy.context.scene
    sc.setup_cycles_optix(scene, width=width, height=height, samples=samples, transparent=True, exposure=-0.35)
    sc.set_world_studio_gradient(scene, (0.018, 0.020, 0.026, 1.0), (0.16, 0.18, 0.23, 1.0), strength=0.48)

    mats = sc.make_shared_mats()
    tmats = sc.make_theme_materials(theme)
    rig = sc.setup_studio_rig(target=(-0.01, 0.0, 0.06), scale=0.95, key_mult=0.95)
    rig["key"].location = Vector((-0.36, -0.36, 0.88))
    sc.point_at(rig["key"], (0.0, 0.0, 0.05))
    cam = sc.setup_camera("HeroCam", location=(-0.21, -0.97, 0.63), target=(0.0, -0.015, 0.048), lens_mm=64.0)

    col_plinth = sc.create_collection("Plinth")
    col_disc = sc.create_collection("Disc")
    col_arm = sc.create_collection("ArmAndSpindle")

    build_plinth_and_platter(mats, tmats, col_plinth, col_arm)
    build_tonearm(mats, tmats, col_arm)
    build_pressing(disc_idx, mats, col_disc)
    return scene, cam, rig, col_plinth, col_disc, col_arm


def crop_save(src_path: Path, norm_rect, out_size: tuple[int, int], dst_path: Path):
    from PIL import Image
    im = Image.open(src_path).convert("RGBA")
    w, h = im.size
    u0, v0, u1, v1 = norm_rect
    box = (int(round(u0 * w)), int(round(v0 * h)), int(round(u1 * w)), int(round(v1 * h)))
    cropped = im.crop(box).resize(out_size, Image.Resampling.LANCZOS)
    dst_path.parent.mkdir(parents=True, exist_ok=True)
    cropped.save(dst_path)
    return dst_path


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
        scene, _, _, _, _, _ = build_vinyl_scene("darkMetal", 0, FULL_W, FULL_H, 80)
        bpy.ops.wm.save_as_mainfile(filepath=str(SCRIPT_DIR / "vinyl_master.blend"))
        sc.render_to(scene, PREVIEW_DIR / "vinyl_LP_darkMetal.png")

        scene, _, _, _, _, _ = build_vinyl_scene("ivory", 1, FULL_W, FULL_H, 80)
        sc.render_to(scene, PREVIEW_DIR / "vinyl_45_ivory.png")

        scene, _, _, _, _, _ = build_vinyl_scene("whiteMonster", 4, FULL_W, FULL_H, 80)
        sc.render_to(scene, PREVIEW_DIR / "vinyl_dubplate_whiteMonster.png")

        scene, _, _, _, _, _ = build_vinyl_scene("metal", 6, FULL_W, FULL_H, 64)
        sc.render_to(scene, PREVIEW_DIR / "vinyl_off_metal.png")
        return

    tmp = SCRIPT_DIR / "_tmp_vinyl"
    tmp.mkdir(parents=True, exist_ok=True)

    # 1. 6 theme turntable plinths + strobe platters + bare slipmat (tonearm/spindle hidden!)
    for idx, theme in enumerate(sc.THEMES):
        print(f"Rendering Vinyl plinth [{idx}] {theme}...")
        scene, cam, rig, col_plinth, col_disc, col_arm = build_vinyl_scene(theme, 6, FULL_W, FULL_H, 72)
        sc.set_collection_visibility(col_arm, False)
        sc.render_to(scene, tmp / f"plinth_{idx}_{theme}.png")

    # 2. 7 real 3D Cycles pressings cropped cleanly to DISC_CROP (plinth holdout, arm hidden!)
    for di, dname in enumerate(DISC_NAMES):
        print(f"Rendering Vinyl disc [{di}] {dname}...")
        scene, cam, rig, col_plinth, col_disc, col_arm = build_vinyl_scene("darkMetal", di, FULL_W, FULL_H, 72)
        sc.set_collection_holdout(col_plinth, True)
        sc.set_collection_visibility(col_arm, False)
        rig["ground"].hide_render = True
        sc.render_to(scene, tmp / f"disc_raw_{di}_{dname}.png")

    # 3. 6 theme tonearm + center spindle holdout cutouts (pixel-exact Cycles occlusion!)
    for idx, theme in enumerate(sc.THEMES):
        print(f"Rendering Vinyl arm+spindle occlusion [{idx}] {theme}...")
        scene, cam, rig, col_plinth, col_disc, col_arm = build_vinyl_scene(theme, 0, FULL_W, FULL_H, 72)
        sc.set_collection_holdout(col_plinth, True)
        sc.set_collection_holdout(col_disc, True)
        rig["ground"].hide_render = True
        sc.render_to(scene, tmp / f"arm_raw_{idx}_{theme}.png")

    # Export exact layout JSON
    scene, cam, _, _, _, _ = build_vinyl_scene("darkMetal", 0, FULL_W, FULL_H, 8)
    bpy.context.view_layer.update()
    layout = {
        "tileW": FULL_W,
        "tileH": FULL_H,
        "discW": 512,
        "discH": 320,
        "discCount": len(DISC_NAMES),
        "discRect": list(DISC_CROP),
        "armW": 384,
        "armH": 384,
        "armRect": list(ARM_CROP),
        "platterCenter": list(sc.world_to_uv(scene, cam, (PLATTER_CX, PLATTER_CY, MAT_TOP_Z))),
        "speedLeds": [
            list(sc.world_to_uv(scene, cam, (-0.118, -0.136, TOP_Z + 0.004))),
            list(sc.world_to_uv(scene, cam, (-0.098, -0.136, TOP_Z + 0.004))),
            list(sc.world_to_uv(scene, cam, (-0.078, -0.136, TOP_Z + 0.004))),
        ],
        "strobePt": list(sc.world_to_uv(scene, cam, (-0.174, -0.088, TOP_Z + 0.011))),
    }
    (SCRIPT_DIR / "vinyl_layout.json").write_text(json.dumps(layout, indent=2), encoding="utf-8")
    print("Wrote vinyl_layout.json")


if __name__ == "__main__":
    main()
