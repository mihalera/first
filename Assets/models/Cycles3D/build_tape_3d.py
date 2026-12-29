"""High-poly 3/4 Blender 5.3.1 Cycles OptiX builder & renderer for MiBoX Tape.

Pure Cycles holdout architecture (zero 2D affine distortion, zero flat lines!):
  - tape_3d_themes.png (2304x768, 3x2 of 768x384): 6 themes deck w/ headblock, rollers & empty bays
  - tape_3d_ribbon.png (1536x384, 2x1 of 768x384): ferric rust + chrome 3D wrapped tape ribbons
  - tape_3d_reels_studer.png (3072x384, 8x1 of 384x192? -> 8x1 of 512x192? Wait: use 4x2 of 512x256!)
    -> 8 true 3D perspective rotation frames of BOTH left+right 6-window Studer NAB reels
  - tape_3d_reels_ampex.png  (2048x512, 4x2 of 512x256):
    -> 8 true 3D perspective rotation frames of BOTH left+right 3-window black CNC Ampex NAB reels
  - tape_layout.json: exact world_to_camera_view coordinates for LED lenses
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
FULL_H = 384
REEL_TILE_W = 512
REEL_TILE_H = 256
REEL_CROP = (0.04, 0.02, 0.96, 0.68)  # covers both left+right 10.5" NAB reels tightly!

# Mastering reel-to-reel transport dimensions (meters)
DECK_W = 0.440
DECK_D = 0.278
FOOT_H = 0.012
BODY_H = 0.056
TOP_Z = FOOT_H + BODY_H  # 0.068 m

REEL_L = (-0.114, 0.036)
REEL_R = (0.114, 0.036)
REEL_RAD = 0.104   # ~10.5" NAB reel (scaled cleanly so pair sits tightly with proud presence)
PACK_R = 0.088
REEL_BASE_Z = TOP_Z + 0.008


def build_deck(mats, tmats, col_deck, col_occluders):
    # 4 turned isolation feet sitting flush at Z = 0.0
    for ix, fx in enumerate((-0.184, 0.184)):
        for iy, fy in enumerate((-0.108, 0.108)):
            sc.add_turned_lathe(
                f"Foot_{ix}_{iy}",
                [(0.016, 0.0), (0.018, 0.002), (0.018, 0.0085), (0.015, 0.010), (0.015, FOOT_H)],
                segments=40, location=(fx, fy, 0.0), mat=mats["rubber"], col=col_deck,
                cap_bottom=True, cap_top=True,
            )
            sc.add_turned_lathe(
                f"FootRing_{ix}_{iy}",
                [(0.0182, 0.003), (0.019, 0.0036), (0.019, 0.0062), (0.0182, 0.0068)],
                segments=40, location=(fx, fy, 0.0), mat=tmats["accent"], col=col_deck,
            )

    # Lower sub-chassis
    sc.add_beveled_box(
        "SubChassis", (DECK_W - 0.014, DECK_D - 0.012, 0.022),
        (0.0, 0.0, FOOT_H + 0.011), bevel=0.0025, segments=3, mat=tmats["sub"], col=col_deck,
    )
    # Main chamfered transport deck plate
    sc.add_beveled_box(
        "DeckPlate", (DECK_W, DECK_D, BODY_H - 0.020),
        (0.0, 0.0, FOOT_H + 0.020 + (BODY_H - 0.020) * 0.5),
        bevel=0.0032, segments=4, mat=tmats["body"], col=col_deck,
    )
    # Side trim cheeks seated flush with main deck plate
    for sx in (-1, 1):
        sc.add_beveled_box(
            f"DeckCheek_{sx}", (0.012, DECK_D - 0.002, BODY_H - 0.0205),
            (sx * (DECK_W * 0.5 + 0.003), 0.0, FOOT_H + 0.0202 + (BODY_H - 0.0205) * 0.5),
            bevel=0.0024, segments=3, mat=tmats["trim"], col=col_deck,
        )

    # 6 perimeter countersunk deck fasteners
    for fx in (-0.198, 0.0, 0.198):
        for fy in (-0.122, 0.122):
            if abs(fx) < 0.01 and fy > 0:
                continue
            sc.add_hex_screw(
                f"DeckScrew_{fx:.2f}_{fy:.2f}", (fx, fy, TOP_Z - 0.0002),
                radius=0.0028, height=0.0014, mat=mats["steel"], col=col_deck,
            )

    # Recessed machined dark motor platter beds beneath both NAB reels (crisp flat anodized face!)
    for side, (rx, ry) in (("L", REEL_L), ("R", REEL_R)):
        bed = sc.add_turned_lathe(
            f"MotorBed_{side}",
            [(REEL_RAD + 0.003, TOP_Z - 0.0005), (REEL_RAD + 0.003, TOP_Z + 0.0025),
             (REEL_RAD - 0.004, TOP_Z + 0.004), (0.036, TOP_Z + 0.004), (0.036, TOP_Z + 0.006)],
            segments=72, location=(rx, ry, 0.0), mat=mats["rubber"], col=col_deck, cap_top=True,
        )
        es_b = bed.modifiers.new("FlatBed", "EDGE_SPLIT")
        es_b.split_angle = math.radians(38.0)
        # Center spindle post visible on empty deck
        sc.add_turned_lathe(
            f"MotorHub_{side}",
            [(0.018, TOP_Z + 0.004), (0.018, TOP_Z + 0.011), (0.007, TOP_Z + 0.012), (0.0065, TOP_Z + 0.022), (0.004, TOP_Z + 0.025)],
            segments=36, location=(rx, ry, 0.0), mat=mats["steel"], col=col_deck, cap_top=True,
        )

    # Lower recessed transport well strip
    sc.add_beveled_box(
        "HeadWell", (0.296, 0.068, 0.003), (0.0, -0.072, TOP_Z + 0.0006),
        bevel=0.0012, segments=2, mat=tmats["dark_hw"], col=col_deck,
    )

    # Machined curved headblock bridge + 3 laminated mu-metal heads (placed in col_occluders so ribbon hides behind!)
    sc.add_beveled_box(
        "HeadBase", (0.146, 0.044, 0.018), (0.0, -0.068, TOP_Z + 0.009),
        bevel=0.0022, segments=3, mat=tmats["sub"], col=col_occluders,
    )
    sc.add_beveled_box(
        "HeadShield", (0.128, 0.026, 0.014), (0.0, -0.062, TOP_Z + 0.024),
        bevel=0.0035, segments=4, mat=tmats["accent"], col=col_occluders,
    )
    # 3 visible magnetic tape heads (erase, record, repro) peeking beneath curved shield
    for hi, hx in enumerate((-0.036, 0.0, 0.036)):
        sc.add_turned_lathe(
            f"Head_{hi}",
            [(0.011, 0.0), (0.011, 0.017), (0.009, 0.019), (0.004, 0.019)],
            segments=28, location=(hx, -0.080, TOP_Z + 0.006), mat=mats["chrome"], col=col_occluders, cap_top=True,
        )
        # Vertical dark mu-metal gap seam recessed cleanly behind ribbon plane
        sc.add_beveled_box(
            f"HeadGap_{hi}", (0.0012, 0.003, 0.011), (hx, -0.0885, TOP_Z + 0.016),
            bevel=0.0002, segments=1, mat=mats["black_metal"], col=col_occluders,
        )
        # Brass azimuth adjustment screw on top of bridge
        sc.add_hex_screw(
            f"AzScrew_{hi}", (hx, -0.062, TOP_Z + 0.0308),
            radius=0.0024, height=0.0016, mat=mats["brass"], col=col_occluders,
        )

    # 4 precision flanged stainless guide rollers + 2 tension rollers
    roller_specs = [
        (-0.172, -0.068, 0.012, False),
        (-0.118, -0.088, 0.011, False),
        (0.118,  -0.088, 0.011, False),
        (0.172,  -0.068, 0.012, False),
        (-0.080, -0.090, 0.0075, True),
        (0.080,  -0.090, 0.0075, True),
    ]
    for ri, (rx, ry, rr, is_pin) in enumerate(roller_specs):
        if is_pin:
            sc.add_cylinder(
                f"GuidePin_{ri}", rr, 0.022, (rx, ry, TOP_Z + 0.012),
                segments=28, bevel=0.001, mat=mats["chrome"], col=col_occluders,
            )
        else:
            sc.add_turned_lathe(
                f"Roller_{ri}",
                [(rr * 1.18, 0.001), (rr * 1.24, 0.0025), (rr * 1.24, 0.0045),
                 (rr * 0.90, 0.0052), (rr * 0.90, 0.0168),
                 (rr * 1.24, 0.0175), (rr * 1.24, 0.0195), (rr * 1.12, 0.021), (rr * 0.45, 0.021)],
                segments=40, location=(rx, ry, TOP_Z + 0.001), mat=mats["steel"], col=col_occluders, cap_top=True,
            )
            sc.add_hex_screw(
                f"RollerCap_{ri}", (rx, ry, TOP_Z + 0.0218),
                radius=rr * 0.36, height=0.002, mat=tmats["dark_hw"], col=col_occluders,
            )

    # Capstan stainless shaft + rubber pinch roller assembly cleanly clear of transport keys
    sc.add_cylinder("CapstanShaft", 0.0046, 0.026, (0.098, -0.088, TOP_Z + 0.014), segments=28, bevel=0.0008, mat=mats["chrome"], col=col_occluders)
    sc.add_turned_lathe(
        "PinchRoller",
        [(0.0125, 0.004), (0.0138, 0.005), (0.0138, 0.018), (0.0125, 0.019), (0.0055, 0.019)],
        segments=40, location=(0.105, -0.102, TOP_Z + 0.001), mat=mats["rubber"], col=col_occluders, cap_top=True,
    )
    sc.add_turned_lathe(
        "PinchCap",
        [(0.0078, 0.0185), (0.0078, 0.0225), (0.006, 0.024)],
        segments=32, location=(0.105, -0.102, TOP_Z + 0.001), mat=mats["black_metal"], col=col_occluders, cap_top=True,
    )

    # Front sculpted anodized transport key strip (5 tactile keys)
    key_xs = (-0.072, -0.036, 0.0, 0.036, 0.072)
    key_y = -0.118
    for ki, kx in enumerate(key_xs):
        sc.add_beveled_box(
            f"TKey_{ki}", (0.028, 0.018, 0.009), (kx, key_y, TOP_Z + 0.0038),
            bevel=0.0015, segments=2, mat=tmats["dark_hw"], col=col_deck,
        )
        # Tiny brushed indicator bar recess along top front of each key
        sc.add_beveled_box(
            f"TKeyLens_{ki}", (0.010, 0.0024, 0.0018), (kx, key_y - 0.0055, TOP_Z + 0.0082),
            bevel=0.0004, segments=1, mat=mats["black_metal"], col=col_deck,
        )
    return key_xs, key_y


def build_ribbon(mat, col_ribbon):
    """Build real 3D physical magnetic tape ribbon wrapped around rollers & heads."""
    pts = [
        (REEL_L[0] - PACK_R + 0.006, REEL_L[1] - 0.018),
        (-0.184, -0.068),
        (-0.122, -0.098),
        (-0.082, -0.096),
        (-0.040, -0.091),
        (0.0,    -0.091),
        (0.040,  -0.091),
        (0.082,  -0.096),
        (0.096,  -0.094),
        (0.122,  -0.098),
        (0.184,  -0.068),
        (REEL_R[0] + PACK_R - 0.006, REEL_R[1] - 0.018),
    ]
    z0 = TOP_Z + 0.0062
    z1 = TOP_Z + 0.0176  # 1/2" mastering tape width
    mesh = bpy.data.meshes.new("TapeRibbon")
    bm = bmesh.new()
    # Subdivide path smoothly via Catmull-like lerp
    dense = []
    for i in range(len(pts) - 1):
        p0, p1 = Vector(pts[i]), Vector(pts[i + 1])
        steps = 8
        for s in range(steps):
            t = s / steps
            dense.append(p0.lerp(p1, t))
    dense.append(Vector(pts[-1]))
    verts_b, verts_t = [], []
    for p in dense:
        verts_b.append(bm.verts.new((p.x, p.y, z0)))
        verts_t.append(bm.verts.new((p.x, p.y, z1)))
    for i in range(len(dense) - 1):
        bm.faces.new((verts_b[i], verts_b[i + 1], verts_t[i + 1], verts_t[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("TapeRibbon", mesh)
    sol = obj.modifiers.new("Solidify", "SOLIDIFY")
    sol.thickness = 0.0004
    for p in obj.data.polygons:
        p.use_smooth = True
    obj.data.materials.append(mat)
    return sc.link_obj(obj, col_ribbon)


def build_nab_reel(
    name: str,
    center: tuple[float, float],
    z_base: float,
    rot_z_deg: float,
    n_windows: int,
    flange_mat,
    chamfer_mat,
    oxide_mat,
    mats,
    col,
):
    cx, cy = center
    rot_rad = math.radians(rot_z_deg)

    # Bottom flange disc (thin flat metal under oxide pack)
    sc.add_turned_lathe(
        f"{name}_BotFlange",
        [(0.022, z_base), (REEL_RAD, z_base), (REEL_RAD, z_base + 0.0018), (0.022, z_base + 0.0018)],
        segments=96, location=(cx, cy, 0.0), mat=flange_mat, col=col, cap_bottom=False, cap_top=True,
    )
    # Wound concentric magnetic oxide pack visible through beveled top windows!
    sc.add_turned_lathe(
        f"{name}_OxidePack",
        [(0.036, z_base + 0.0018), (PACK_R, z_base + 0.0018), (PACK_R, z_base + 0.0138), (0.036, z_base + 0.0138)],
        segments=96, location=(cx, cy, 0.0), mat=oxide_mat, col=col, cap_top=True,
    )

    # Top spoked NAB flange built cleanly from angular segments + extruded thickness (NO boolean mess!)
    zf0 = z_base + 0.0140
    zf1 = z_base + 0.0168
    mesh = bpy.data.meshes.new(f"{name}_TopFlange")
    bm = bmesh.new()
    # Build solid annular ring with exact symmetric window cutouts!
    r_hub_in, r_hub_out = 0.024, 0.042
    r_rim_in, r_rim_out = 0.090, REEL_RAD
    # Outer rim ring
    def add_ring(r0, r1, a0, a1, n_seg, zb, zt):
        vb0, vb1, vt0, vt1 = [], [], [], []
        for i in range(n_seg + 1):
            a = a0 + (a1 - a0) * (i / n_seg)
            ca, sa = math.cos(a), math.sin(a)
            vb0.append(bm.verts.new((r0 * ca, r0 * sa, zb)))
            vb1.append(bm.verts.new((r1 * ca, r1 * sa, zb)))
            vt0.append(bm.verts.new((r0 * ca, r0 * sa, zt)))
            vt1.append(bm.verts.new((r1 * ca, r1 * sa, zt)))
        for i in range(n_seg):
            bm.faces.new((vt0[i], vt1[i], vt1[i + 1], vt0[i + 1]))
            bm.faces.new((vb1[i], vb0[i], vb0[i + 1], vb1[i + 1]))
            bm.faces.new((vb1[i], vb1[i + 1], vt1[i + 1], vt1[i]))
            bm.faces.new((vb0[i + 1], vb0[i], vt0[i], vt0[i + 1]))
        # Side caps if partial arc (spokes!)
        if abs((a1 - a0) - 2.0 * math.pi) > 1e-3:
            bm.faces.new((vb0[0], vb1[0], vt1[0], vt0[0]))
            bm.faces.new((vb1[-1], vb0[-1], vt0[-1], vt1[-1]))

    add_ring(r_rim_in, r_rim_out, 0.0, 2.0 * math.pi, 96, zf0, zf1)
    add_ring(r_hub_in, r_hub_out, 0.0, 2.0 * math.pi, 64, zf0, zf1)
    spoke_half = 0.145 if n_windows == 6 else 0.24
    for wi in range(n_windows):
        a_mid = rot_rad + wi * (2.0 * math.pi / n_windows)
        add_ring(r_hub_out - 0.002, r_rim_in + 0.002, a_mid - spoke_half, a_mid + spoke_half, 10, zf0, zf1)

    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    fobj = bpy.data.objects.new(f"{name}_TopFlange", mesh)
    fobj.location = Vector((cx, cy, 0.0))
    sc.add_bevel(fobj, 0.0008, segments=2, angle_deg=35.0)
    sc.smooth_shade(fobj)
    fobj.data.materials.append(flange_mat)
    sc.link_obj(fobj, col)

    # Bright machined outer edge chamfer ring (makes 3-window black CNC Ampex reel POP crisply!)
    sc.add_turned_lathe(
        f"{name}_EdgeChamfer",
        [(REEL_RAD - 0.0012, zf1 - 0.0003), (REEL_RAD + 0.0003, zf1 - 0.0005),
         (REEL_RAD + 0.0003, zf1 - 0.0022), (REEL_RAD - 0.0012, zf1 - 0.0024)],
        segments=96, location=(cx, cy, 0.0), mat=chamfer_mat, col=col,
    )
    # Hub accent ring & 3 NAB screws
    sc.add_turned_lathe(
        f"{name}_HubRing",
        [(0.025, zf1 - 0.0002), (0.0285, zf1 - 0.0002), (0.0285, zf1 + 0.0010), (0.025, zf1 + 0.0010)],
        segments=48, location=(cx, cy, 0.0), mat=chamfer_mat, col=col,
    )
    for si in range(3):
        sa = rot_rad + si * (2.0 * math.pi / 3.0)
        sc.add_hex_screw(
            f"{name}_HubScrew_{si}", (cx + math.cos(sa) * 0.034, cy + math.sin(sa) * 0.034, zf1),
            radius=0.0022, height=0.0016, mat=chamfer_mat, col=col,
        )

    # 3-claw NAB trident hub lock + knurled stainless center twist knob
    sc.add_turned_lathe(
        f"{name}_NabBase",
        [(0.023, zf1), (0.023, zf1 + 0.007), (0.019, zf1 + 0.009), (0.012, zf1 + 0.010),
         (0.011, zf1 + 0.018), (0.009, zf1 + 0.0195)],
        segments=48, location=(cx, cy, 0.0), mat=mats["black_metal"], col=col, cap_top=True,
    )
    sc.add_turned_lathe(
        f"{name}_NabCap",
        [(0.0122, zf1 + 0.012), (0.0128, zf1 + 0.013), (0.0128, zf1 + 0.0175), (0.011, zf1 + 0.019)],
        segments=48, location=(cx, cy, 0.0), mat=chamfer_mat, col=col,
    )


def build_tape_scene(theme: str, reel_style: str | None, reel_angle_deg: float, width: int, height: int, samples: int, ribbon_style: str | None = "rust"):
    sc.clear_scene()
    scene = bpy.context.scene
    sc.setup_cycles_optix(scene, width=width, height=height, samples=samples, transparent=True, exposure=-0.35)
    sc.set_world_studio_gradient(scene, (0.016, 0.018, 0.024, 1.0), (0.16, 0.18, 0.23, 1.0), strength=0.46)

    mats = sc.make_shared_mats()
    tmats = sc.make_theme_materials(theme)
    rig = sc.setup_studio_rig(target=(0.0, 0.0, 0.065), scale=0.92, key_mult=0.95)
    rig["key"].location = Vector((-0.30, -0.34, 0.88))
    sc.point_at(rig["key"], (0.0, 0.0, 0.06))
    cam = sc.setup_camera("HeroCam", location=(0.0, -0.82, 0.56), target=(0.0, -0.005, 0.052), lens_mm=64.0)

    col_deck = sc.create_collection("Deck")
    col_occ = sc.create_collection("HeadAndRollers")
    col_ribbon = sc.create_collection("Ribbon")
    col_reels = sc.create_collection("Reels")

    key_xs, key_y = build_deck(mats, tmats, col_deck, col_occ)
    if ribbon_style is not None:
        rmat = mats["oxide_chrome"] if ribbon_style == "chrome" else mats["oxide_rust"]
        build_ribbon(rmat, col_ribbon)

    if reel_style == "studer":
        fmat = sc.make_pbr_mat("StuderFlange", (0.76, 0.78, 0.81), 1.0, 0.21, anisotropic=0.78, bump_scale=380, bump_strength=0.025)
        build_nab_reel("ReelL", REEL_L, REEL_BASE_Z, reel_angle_deg, 6, fmat, mats["chrome"], mats["oxide_rust"], mats, col_reels)
        build_nab_reel("ReelR", REEL_R, REEL_BASE_Z, reel_angle_deg * 1.0 + 23.0, 6, fmat, mats["chrome"], mats["oxide_rust"], mats, col_reels)
    elif reel_style == "ampex":
        fmat = sc.make_pbr_mat("AmpexFlange", (0.065, 0.068, 0.078), 0.90, 0.28, anisotropic=0.72, bump_scale=360, bump_strength=0.025)
        build_nab_reel("ReelL", REEL_L, REEL_BASE_Z, reel_angle_deg, 3, fmat, mats["steel"], mats["oxide_chrome"], mats, col_reels)
        build_nab_reel("ReelR", REEL_R, REEL_BASE_Z, reel_angle_deg * 1.0 + 37.0, 3, fmat, mats["steel"], mats["oxide_chrome"], mats, col_reels)

    return scene, cam, rig, col_deck, col_occ, col_ribbon, col_reels, key_xs, key_y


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
        scene, *_ = build_tape_scene("darkMetal", "studer", 12.0, FULL_W, FULL_H, 80, "rust")
        bpy.ops.wm.save_as_mainfile(filepath=str(SCRIPT_DIR / "tape_master.blend"))
        sc.render_to(scene, PREVIEW_DIR / "tape_studer_darkMetal.png")

        scene, *_ = build_tape_scene("ivory", "ampex", 28.0, FULL_W, FULL_H, 80, "chrome")
        sc.render_to(scene, PREVIEW_DIR / "tape_ampex_ivory.png")

        scene, *_ = build_tape_scene("metal", "ampex", 0.0, FULL_W, FULL_H, 72, "chrome")
        sc.render_to(scene, PREVIEW_DIR / "tape_chrome_metal.png")

        scene, *_ = build_tape_scene("user", None, 0.0, FULL_W, FULL_H, 64, None)
        sc.render_to(scene, PREVIEW_DIR / "tape_off_user.png")
        return

    tmp = SCRIPT_DIR / "_tmp_tape"
    tmp.mkdir(parents=True, exist_ok=True)

    # 1. 6 themes empty-bay decks with headblock, rollers, capstan & transport strip
    for idx, theme in enumerate(sc.THEMES):
        print(f"Rendering Tape deck [{idx}] {theme}...")
        scene, *_ = build_tape_scene(theme, None, 0.0, FULL_W, FULL_H, 72, None)
        sc.render_to(scene, tmp / f"deck_{idx}_{theme}.png")

    # 2. 2 real 3D wrapped ribbon passes (rust ferric + chrome) with headblock/rollers holdout!
    for rstyle in ("rust", "chrome"):
        print(f"Rendering Tape ribbon [{rstyle}]...")
        scene, cam, rig, col_deck, col_occ, col_ribbon, col_reels, *_ = build_tape_scene("darkMetal", None, 0.0, FULL_W, FULL_H, 56, rstyle)
        sc.set_collection_holdout(col_deck, True)
        sc.set_collection_holdout(col_occ, True)
        rig["ground"].hide_render = True
        sc.render_to(scene, tmp / f"ribbon_{rstyle}.png")

    # 3. True 3D perspective 8-frame rotation filmstrips (6-win Studer 60° sym, 3-win Ampex 120° sym)
    for style, sym_deg in (("studer", 60.0), ("ampex", 120.0)):
        for fi in range(8):
            ang = fi * (sym_deg / 8.0)
            print(f"Rendering Tape reel [{style}] frame {fi}/8 ({ang:.1f} deg)...")
            scene, cam, rig, col_deck, col_occ, col_ribbon, col_reels, *_ = build_tape_scene("darkMetal", style, ang, FULL_W, FULL_H, 64, None)
            sc.set_collection_holdout(col_deck, True)
            sc.set_collection_holdout(col_occ, True)
            rig["ground"].hide_render = True
            sc.render_to(scene, tmp / f"reel_{style}_{fi}_raw.png")

    # Export exact camera-projected layout metadata
    scene, cam, *_, key_xs, key_y = build_tape_scene("darkMetal", None, 0.0, FULL_W, FULL_H, 8, None)
    bpy.context.view_layer.update()
    layout = {
        "tileW": FULL_W,
        "tileH": FULL_H,
        "reelTileW": REEL_TILE_W,
        "reelTileH": REEL_TILE_H,
        "reelFrames": 8,
        "reelCols": 4,
        "reelCrop": list(REEL_CROP),
        "keyLeds": [list(sc.world_to_uv(scene, cam, (kx, key_y - 0.0055, TOP_Z + 0.0085))) for kx in key_xs],
    }
    (SCRIPT_DIR / "tape_layout.json").write_text(json.dumps(layout, indent=2), encoding="utf-8")
    print("Wrote tape_layout.json")


if __name__ == "__main__":
    main()
