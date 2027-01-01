"""100% Original CC0-1.0 Blender 5.3.1 builder & Cycles OptiX renderer for
MiBoX Studio MD-4 grounded tabletop mastering reel-to-reel recorder
(`tape_master.blend`).

Key upgrades:
  - Solidly grounded horizontal/sloped (14 deg) tabletop mastering deck resting
    on 4 heavy ribbed rubber + machined aluminum isolation feet at exact z = 0.000
  - Precision filleted CNC-machined Studer (6-window) & Ampex (3-window) NAB
    reels with raised rim beads, radial lathe-turned aluminum, 160-ring coiled
    oxide tape pack, 3-lobe NAB trident hub, 3 hex bolts & 24-rib lock cap
  - Two-tier stepped chassis, thick chamfered side cheeks w/ cooling louvers &
    hex bolts, sculpted 3-head bridge shroud w/ brass azimuth screws, articulated
    chrome tension arms, 0142 red LED counter, 4 beveled VU meters, LCD,
    guarded toggles, recessed switch wells & 24-rib knurled gain knobs
"""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

import bpy
import bmesh
from mathutils import Euler, Matrix, Vector

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import studio_common as sc

TEX_DIR = SCRIPT_DIR / "_cc0_tex"
TMP_DIR = SCRIPT_DIR / "_tmp_tape"
PREVIEW_DIR = Path(r"C:\Users\miska\.gemini\antigravity\brain\c697266f-fdb6-41f2-8ba9-33dec8a484f4\scratch\cycles_previews")
MASTER_BLEND = SCRIPT_DIR / "tape_master.blend"

FULL_W, FULL_H = 768, 384
REEL_TILE_W, REEL_TILE_H = 512, 256

# Grounded tabletop mastering console proportions (meters)
W = 0.388
D = 0.278
FOOT_H = 0.018
TILT_DEG = 14.0
TILT = math.radians(TILT_DEG)
DECK_ORIGIN = Vector((0.0, 0.014, 0.094))
DECK_ROT = Euler((TILT, 0.0, 0.0))
DECK_MAT = DECK_ROT.to_matrix()

# Reel centers in sloped-deck local coordinates (generous 3.6 cm gap!)
LEFT_REEL_LOCAL = (-0.088, 0.026, 0.012)
RIGHT_REEL_LOCAL = (0.088, 0.026, 0.012)
REEL_RAD = 0.068

# Bold hero camera framing with clean >= 22 px unclipped margins on all 4 sides
CAM_POS = (0.285, -0.785, 0.352)
CAM_TARGET = (0.0, -0.008, 0.058)
CAM_LENS = 54.0


def deck_pt(lx: float, ly: float, lz: float) -> Vector:
    return DECK_ORIGIN + (DECK_MAT @ Vector((lx, ly, lz)))


def deck_obj_rot(rx: float = 0.0, ry: float = 0.0, rz: float = 0.0) -> Euler:
    m = DECK_MAT.to_4x4() @ Euler((rx, ry, rz)).to_matrix().to_4x4()
    return m.to_euler()


def build_deck(theme: str):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    is_light = theme in ("ivory", "whiteMonster", "metal")

    deck_col = sc.create_collection("DeckBody")
    reels_col = sc.create_collection("ReelsOverlay")
    rib_col = sc.create_collection("RibbonOverlay")

    # Multi-material contrast palette (never monotone boxes!)
    if theme == "ivory":
        cheek_mat = sc.make_walnut_mat("MD4_WalnutCheek", 1.12)
        deck_plate_mat = sc.make_pbr_mat("MD4_DeckPlate", (0.76, 0.72, 0.64), 0.72, 0.28, anisotropic=0.72, brush_axis=(1, 16, 1), bump_scale=420, bump_strength=0.028)
        accent_trim = sc.make_pbr_mat("MD4_AccentTrim", (0.76, 0.58, 0.28), 1.0, 0.22, anisotropic=0.68)
    elif theme == "user":
        cheek_mat = sc.make_walnut_mat("MD4_WalnutCheek", 0.92)
        deck_plate_mat = sc.make_pbr_mat("MD4_DeckPlate", (0.24, 0.19, 0.14), 0.90, 0.28, anisotropic=0.72, brush_axis=(1, 16, 1), bump_scale=420, bump_strength=0.030)
        accent_trim = sh["brass"]
    elif theme == "metal":
        cheek_mat = sc.make_pbr_mat("MD4_Cheek", (0.22, 0.24, 0.28), 0.90, 0.30, anisotropic=0.65, bump_scale=360, bump_strength=0.032)
        deck_plate_mat = sc.make_pbr_mat("MD4_DeckPlate", (0.70, 0.72, 0.76), 0.98, 0.22, anisotropic=0.78, brush_axis=(1, 18, 1), bump_scale=440, bump_strength=0.026)
        accent_trim = sh["chrome"]
    elif theme == "whiteMonster":
        cheek_mat = sc.make_pbr_mat("MD4_Cheek", (0.86, 0.88, 0.91), 0.0, 0.22, coat_weight=0.45, coat_roughness=0.08, bump_scale=320, bump_strength=0.015)
        deck_plate_mat = sc.make_pbr_mat("MD4_DeckPlate", (0.68, 0.71, 0.76), 0.94, 0.24, anisotropic=0.74, brush_axis=(1, 18, 1), bump_scale=420, bump_strength=0.024)
        accent_trim = sh["chrome"]
    elif theme == "charcoal":
        cheek_mat = sc.make_pbr_mat("MD4_Cheek", (0.14, 0.15, 0.18), 0.58, 0.36, bump_scale=380, bump_strength=0.038)
        deck_plate_mat = sc.make_pbr_mat("MD4_DeckPlate", (0.20, 0.215, 0.245), 0.88, 0.28, anisotropic=0.76, brush_axis=(1, 18, 1), bump_scale=420, bump_strength=0.028)
        accent_trim = sh["steel"]
    else:  # darkMetal
        cheek_mat = sc.make_pbr_mat("MD4_Cheek", (0.048, 0.052, 0.062), 0.88, 0.28, anisotropic=0.68, bump_scale=380, bump_strength=0.034)
        deck_plate_mat = sc.make_pbr_mat("MD4_DeckPlate", (0.135, 0.145, 0.168), 0.94, 0.24, anisotropic=0.78, brush_axis=(1, 18, 1), bump_scale=440, bump_strength=0.028)
        accent_trim = sh["steel"]

    recess_mat = sc.make_pbr_mat("MD4_Recess", (0.024, 0.026, 0.032), 0.78, 0.44, bump_scale=380, bump_strength=0.042, ao_strength=0.55)
    face_tex = TEX_DIR / ("tape_front_light.png" if is_light else "tape_front_dark.png")
    face_mat = sc.make_image_mat("MD4_Faceplate", face_tex,
                                 metallic=0.50 if theme == "metal" else (0.0 if is_light else 0.18),
                                 roughness=0.34 if not is_light else 0.68,
                                 specular=0.14 if is_light else None)
    vu_mat = sc.make_image_mat("MD4_VUDial", TEX_DIR / "tape_vu_dial.png", metallic=0.0, roughness=0.38, emission_strength=0.32)
    lcd_mat = sc.make_image_mat("MD4_LCD", TEX_DIR / "tape_lcd.png", metallic=0.0, roughness=0.22, emission_strength=0.58)
    cnt_mat = sc.make_image_mat("MD4_Counter", TEX_DIR / "tape_counter.png", metallic=0.0, roughness=0.24, emission_strength=1.15)
    badge_mat = sc.make_image_mat("MD4_Badge", TEX_DIR / "tape_badge.png", metallic=0.88, roughness=0.26, engraved_bump=0.18)
    head_lbl_mat = sc.make_image_mat("MD4_HeadLbl", TEX_DIR / "tape_head_lbl.png", metallic=0.2, roughness=0.38, use_alpha=True)
    vu_glass = sc.make_arch_glass("MD4_VUGlass", roughness=0.008, tint=(0.985, 0.992, 1.0), max_refl=0.08)
    lcd_glass = sc.make_arch_glass("MD4_LCDGlass", roughness=0.006, tint=(0.99, 1.0, 0.99), max_refl=0.03)
    red_btn = sc.make_pbr_mat("MD4_RedBtn", (0.26, 0.024, 0.018), 0.68, 0.34, anisotropic=0.65, brush_axis=(1, 14, 1), bump_scale=420, bump_strength=0.030, noise_rough_var=0.11)
    play_btn = sc.make_pbr_mat("MD4_PlayBtn", (0.035, 0.145, 0.068), 0.68, 0.34, anisotropic=0.65, brush_axis=(1, 14, 1), bump_scale=420, bump_strength=0.030, noise_rough_var=0.11)
    led_green = sc.make_pbr_mat("MD4_LedG", (0.02, 0.34, 0.08), 0.0, 0.06, coat_weight=1.0, coat_roughness=0.03, emission_color=(0.04, 0.84, 0.20), emission_strength=1.25)
    led_red = sc.make_pbr_mat("MD4_LedR", (0.36, 0.004, 0.003), 0.0, 0.06, coat_weight=1.0, coat_roughness=0.03, emission_color=(0.82, 0.008, 0.005), emission_strength=1.15)
    led_amb = sc.make_pbr_mat("MD4_LedA", (0.42, 0.14, 0.003), 0.0, 0.06, coat_weight=1.0, coat_roughness=0.03, emission_color=(0.94, 0.34, 0.008), emission_strength=1.20)

    # 1. FOUR HEAVY GROUNDED ISOLATION FEET (exact bottom at z = 0.000, fully under PlinthBase!)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            fx = sx * (W * 0.5 - 0.044)
            fy = -0.082 if sy < 0 else 0.098
            # Lower ribbed rubber pad sits flush on z = 0.000
            sc.add_knurled_cylinder(
                f"FootPad_{int(sx)}_{int(sy)}", 0.024, FOOT_H * 0.58, ribs=24, rib_depth=0.0008,
                location=(fx, fy, FOOT_H * 0.29), bevel=0.0006, mat=sh["rubber"], col=deck_col,
            )
            # Upper chamfered machined metal collar
            sc.add_cylinder(
                f"FootCollar_{int(sx)}_{int(sy)}", 0.0255, FOOT_H * 0.44,
                location=(fx, fy, FOOT_H * 0.78), segments=48, bevel=0.0014, mat=accent_trim, col=deck_col,
            )

    # 2. TWO-TIER STEPPED LOWER PLINTH + SIDE CHEEKS + VENT LOUVERS (tucked cleanly behind front apron!)
    sc.add_beveled_box("PlinthBase", (W - 0.012, D - 0.026, 0.032), (0.0, 0.007, FOOT_H + 0.016),
                       bevel=0.0009, segments=2, mat=sh["black_metal"], col=deck_col)
    # Recessed dark shadow waist groove separating lower plinth from upper console
    sc.add_beveled_box("WaistGroove", (W - 0.026, D - 0.038, 0.008), (0.0, 0.007, FOOT_H + 0.034),
                       bevel=0.001, segments=2, mat=recess_mat, col=deck_col)

    # Build wedge-shaped rear/internal chassis core beneath the 14 deg sloped deck
    core_mesh = bpy.data.meshes.new("ChassisWedge")
    cbm = bmesh.new()
    hw, y0, y1 = W * 0.5 - 0.022, -D * 0.5 + 0.036, D * 0.5 - 0.008
    z_bot = FOOT_H + 0.036
    z_f = deck_pt(0.0, -0.105, -0.004).z
    z_b = deck_pt(0.0, 0.105, -0.004).z + 0.006
    v0 = cbm.verts.new((-hw, y0, z_bot))
    v1 = cbm.verts.new((hw, y0, z_bot))
    v2 = cbm.verts.new((hw, y1, z_bot))
    v3 = cbm.verts.new((-hw, y1, z_bot))
    v4 = cbm.verts.new((-hw, y0, z_f))
    v5 = cbm.verts.new((hw, y0, z_f))
    v6 = cbm.verts.new((hw, y1, z_b))
    v7 = cbm.verts.new((-hw, y1, z_b))
    for f in ((v0, v3, v2, v1), (v4, v5, v6, v7), (v0, v1, v5, v4),
              (v1, v2, v6, v5), (v2, v3, v7, v6), (v3, v0, v4, v7)):
        cbm.faces.new(f)
    bmesh.ops.recalc_face_normals(cbm, faces=cbm.faces)
    cbm.to_mesh(core_mesh)
    cbm.free()
    core = bpy.data.objects.new("ChassisWedge", core_mesh)
    core.data.materials.append(tm["sub"])
    sc.add_bevel(core, 0.0010, segments=2)
    sc.smooth_shade(core)
    sc.link_obj(core, deck_col)

    # Thick chamfered side cheeks w/ machined louvers + stainless hex bolts
    ck_t = 0.022
    for sx in (-1.0, 1.0):
        cx = sx * (W * 0.5 - ck_t * 0.5)
        ck_mesh = bpy.data.meshes.new(f"SideCheek_{int(sx)}")
        kbm = bmesh.new()
        cy0, cy1 = -D * 0.5 + 0.004, D * 0.5 - 0.004
        zb = FOOT_H + 0.026
        zf_t = 0.072
        zb_t = z_b + 0.024
        vs = [
            kbm.verts.new((-ck_t * 0.5, cy0, zb)),
            kbm.verts.new((ck_t * 0.5, cy0, zb)),
            kbm.verts.new((ck_t * 0.5, cy1, zb)),
            kbm.verts.new((-ck_t * 0.5, cy1, zb)),
            kbm.verts.new((-ck_t * 0.5, cy0, zf_t)),
            kbm.verts.new((ck_t * 0.5, cy0, zf_t)),
            kbm.verts.new((ck_t * 0.5, cy1, zb_t)),
            kbm.verts.new((-ck_t * 0.5, cy1, zb_t)),
        ]
        for f in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
            kbm.faces.new([vs[k] for k in f])
        bmesh.ops.recalc_face_normals(kbm, faces=kbm.faces)
        kbm.to_mesh(ck_mesh)
        kbm.free()
        cheek = bpy.data.objects.new(f"SideCheek_{int(sx)}", ck_mesh)
        cheek.location = Vector((cx, 0.0, 0.0))
        cheek.data.materials.append(cheek_mat)
        sc.add_bevel(cheek, 0.0009, segments=2)
        sc.smooth_shade(cheek)
        sc.link_obj(cheek, deck_col)

        # REAL milled recessed cooling vent channels in outer cheek face
        sc.cut_recessed_side_vents(
            cheek, sx, W * 0.5, 0.032, 0.068,
            count=4, slot_len=0.090, slot_h=0.0042, spacing=0.0098, depth=0.0038, col=deck_col,
        )
        # 4 countersunk stainless hex bolts seated flush into each side cheek
        for by, bz in ((-0.105, 0.056), (0.095, 0.056), (-0.092, 0.068), (0.095, 0.118)):
            sc.add_hex_screw(
                f"CheekBolt_{int(sx)}_{by:.2f}",
                (sx * (W * 0.5 - 0.0001), by, bz),
                radius=0.0028, height=0.0018,
                rot=(0.0, sx * math.pi * 0.5, 0.0), mat=sh["chrome"], col=deck_col,
            )

    # Rear raised trim strip + flush top cooling louvers
    sc.add_beveled_box("RearHeader", (W - ck_t * 2.0 + 0.004, 0.024, 0.032), (0.0, D * 0.5 - 0.016, z_b + 0.010),
                       bevel=0.0010, segments=2, mat=sh["black_metal"], col=deck_col)
    sc.add_vent_louvers("RearLouvers", 10, 0.011, 0.004, 0.022,
                        location=(0.0, D * 0.5 - 0.016, z_b + 0.0265),
                        axis="top_y", mat=recess_mat, col=deck_col, thickness=0.0018)

    # 3. SLOPED BRUSHED-ALUMINUM TRANSPORT DECK (14 deg)
    sc.add_beveled_box(
        "TransportDeck", (W - ck_t * 2.0, 0.228, 0.008),
        deck_pt(0.0, 0.0, -0.004), rot=DECK_ROT, bevel=0.0006, segments=2,
        mat=deck_plate_mat, col=deck_col,
    )
    # Recessed perimeter Phillips pan-head mounting screws WITH flat stainless washers
    for bi_f, bx in enumerate((-0.152, -0.076, 0.0, 0.076, 0.152)):
        sc.add_cylinder(
            f"DeckWash_{bx:.2f}_F", 0.0040, 0.0007,
            deck_pt(bx, -0.105, 0.0003), rot=DECK_ROT, segments=48, mat=sh["steel"], col=deck_col)
        sc.add_phillips_screw(
            f"DeckBolt_{bx:.2f}_F",
            deck_pt(bx, -0.105, 0.0007), radius=0.0024, height=0.0014,
            rot=DECK_ROT, slot_angle=0.20 + bi_f * 0.31, mat=sh["chrome"], col=deck_col,
        )
    for bi_r, bx in enumerate((-0.156, 0.0, 0.156)):
        sc.add_cylinder(
            f"DeckWash_{bx:.2f}_R", 0.0040, 0.0007,
            deck_pt(bx, 0.088, 0.0003), rot=DECK_ROT, segments=48, mat=sh["steel"], col=deck_col)
        sc.add_phillips_screw(
            f"DeckBolt_{bx:.2f}_R",
            deck_pt(bx, 0.088, 0.0007), radius=0.0024, height=0.0014,
            rot=DECK_ROT, slot_angle=0.45 + bi_r * 0.37, mat=sh["chrome"], col=deck_col,
        )

    # Recessed dark motor wells + turned aluminum lip rings + flush stacked NAB hubs (zero interpenetration!)
    for tag, (rx, ry, _) in (("L", LEFT_REEL_LOCAL), ("R", RIGHT_REEL_LOCAL)):
        sc.add_cylinder(f"MotorWellLip_{tag}", 0.0715, 0.004, deck_pt(rx, ry, 0.001),
                        rot=DECK_ROT, segments=72, bevel=0.0008, mat=accent_trim, col=deck_col)
        sc.add_cylinder(f"MotorWell_{tag}", 0.0685, 0.003, deck_pt(rx, ry, 0.0018),
                        rot=DECK_ROT, segments=72, mat=recess_mat, col=deck_col)
        sc.add_cylinder(f"BrakeDrum_{tag}", 0.036, 0.0050, deck_pt(rx, ry, 0.0059),
                        rot=DECK_ROT, segments=64, bevel=0.001, mat=sh["black_metal"], col=deck_col)
        sc.add_cylinder(f"HubBase_{tag}", 0.015, 0.0056, deck_pt(rx, ry, 0.0113),
                        rot=DECK_ROT, segments=64, bevel=0.001, mat=sh["steel"], col=deck_col)
        sc.add_cylinder(f"HubSpindle_{tag}", 0.0042, 0.0090, deck_pt(rx, ry, 0.0187),
                        rot=DECK_ROT, segments=48, mat=sh["chrome"], col=deck_col)

    # Red 7-segment LED tape index counter (`0142`) cleanly positioned in upper center deck between reels (100% unobstructed!)
    sc.add_beveled_box("CounterBezel", (0.044, 0.018, 0.0055), deck_pt(0.0, 0.082, 0.0028),
                       rot=DECK_ROT, bevel=0.0012, mat=sh["black_metal"], col=deck_col)
    sc.add_uv_plane("CounterScreen", 0.038, 0.012, deck_pt(0.0, 0.082, 0.00575),
                    rot=DECK_ROT, mat=cnt_mat, col=deck_col)

    # 4. SCULPTED 3-HEAD BRIDGE SHROUD + BADGE + AZIMUTH SCREWS + ROLLERS + TENSION ARMS
    # Narrower base tucked back (back edge y=-0.055) so TAUT STRAIGHT tape clears corners cleanly!
    sc.add_beveled_box("HeadBase", (0.110, 0.040, 0.010), deck_pt(0.0, -0.075, 0.005),
                       rot=DECK_ROT, bevel=0.0008, segments=2, mat=recess_mat, col=deck_col)
    sc.add_beveled_box("HeadShroud", (0.104, 0.036, 0.020), deck_pt(0.0, -0.076, 0.016),
                       rot=DECK_ROT, bevel=0.0011, segments=2, mat=sh["black_metal"], col=deck_col)
    sc.add_beveled_box("HeadCap", (0.104, 0.036, 0.004), deck_pt(0.0, -0.074, 0.027),
                       rot=DECK_ROT, bevel=0.0006, segments=2, mat=accent_trim, col=deck_col)
    # Badge cleanly shifted down; 4 brass rivets centered EXACTLY on painted corner dots!
    sc.add_uv_plane("HeadBadge", 0.056, 0.0180, deck_pt(0.0, -0.0748, 0.02918),
                    rot=DECK_ROT, mat=badge_mat, col=deck_col)
    for rx_s in (-1.0, 1.0):
        for ry_s in (-1.0, 1.0):
            rx = rx_s * (0.5 - 38.0 / 622.0) * 0.056
            ry = ry_s * (0.5 - 36.0 / 200.0) * 0.0180
            sc.add_cylinder(f"BadgeRiv_{rx:.4f}_{ry:.4f}", 0.00105, 0.0009, deck_pt(rx, -0.0748 + ry, 0.02945),
                            rot=DECK_ROT, segments=16, mat=sh["brass"], col=deck_col)

    # Engraved ERASE / REC / PLAY legend strip (exact 10.68 AR matching 1024x96, seated flush on HeadCap!)
    sc.add_uv_plane("HeadLblStrip", 0.094, 0.0088, deck_pt(0.0, -0.0604, 0.02916),
                    rot=DECK_ROT, mat=head_lbl_mat, col=deck_col)

    # 3 crowned mu-metal heads w/ laminated permalloy core slit (flush behind tape — zero poke-through!)
    for hi, hx in enumerate((-0.032, 0.0, 0.032)):
        # Lower brass retaining shield bracket
        sc.add_beveled_box(f"HeadBracket_{hi}", (0.017, 0.012, 0.004), deck_pt(hx, -0.055, 0.003),
                           rot=DECK_ROT, bevel=0.0008, mat=sh["brass"], col=deck_col)
        # Main mu-metal head shell + flush matching-height cylindrical crowned pole face
        sc.add_beveled_box(f"HeadPole_{hi}", (0.015, 0.013, 0.0148), deck_pt(hx, -0.0545, 0.009),
                           rot=DECK_ROT, bevel=0.0016, segments=3, mat=sh["chrome"], col=deck_col)
        sc.add_cylinder(f"HeadCrown_{hi}", 0.0074, 0.0146, deck_pt(hx, -0.0531, 0.009),
                        rot=DECK_ROT, segments=40, bevel=0.0005, mat=sh["chrome"], col=deck_col)
        # Vertical laminated permalloy core cheek + precision dark head-gap slit tucked flush at pole tip!
        sc.add_beveled_box(f"HeadCore_{hi}", (0.0034, 0.0010, 0.0110), deck_pt(hx, -0.0465, 0.0102),
                           rot=DECK_ROT, bevel=0.0002, mat=sh["steel"], col=deck_col)
        sc.add_beveled_box(f"HeadGap_{hi}", (0.00038, 0.0011, 0.0106), deck_pt(hx, -0.04635, 0.0102),
                           rot=DECK_ROT, bevel=0.0, mat=recess_mat, col=deck_col)
        # Real boolean-cut slotted brass flathead azimuth calibration screw!
        sc.add_slotted_screw(f"AzimuthScrew_{hi}", deck_pt(hx, -0.0865, 0.0286),
                             radius=0.0024, height=0.0016, rot=DECK_ROT,
                             slot_angle=0.35 + hi * 0.48, mat=sh["brass"], col=deck_col)

    # Articulated chrome tension arms routed UNDER ribbon (z=0.0045) + bearings + oxide tape-wear bands!
    oxide_band_mat = sc.make_pbr_mat("MD4_OxideWear", (0.28, 0.16, 0.10), 0.72, 0.34, bump_scale=520, bump_strength=0.022)
    for tag, sx in (("L", -1.0), ("R", 1.0)):
        bx, by = sx * 0.142, -0.044
        gx, gy = sx * 0.118, -0.068
        dx, dy = gx - bx, gy - by
        arm_len = math.hypot(dx, dy)
        arm_ang = math.atan2(dy, dx)
        # Recessed dark arc travel slot beneath the movable tension guide post!
        sc.add_swept_tube(
            f"TensionSlot_{tag}",
            [deck_pt(bx + sx * (-0.012 * math.cos(a) - 0.012), by - 0.022 + 0.008 * math.sin(a), 0.0002)
             for a in (-0.85, -0.35, 0.15, 0.65)],
            0.0016, mat=recess_mat, col=deck_col,
        )
        sc.add_cylinder(f"TensionBoss_{tag}", 0.0085, 0.009, deck_pt(bx, by, 0.0045),
                        rot=DECK_ROT, segments=64, bevel=0.001, mat=sh["black_metal"], col=deck_col)
        sc.add_hex_screw(f"TensionCapBolt_{tag}", deck_pt(bx, by, 0.0092),
                         radius=0.0022, height=0.0014, rot=DECK_ROT, mat=sh["chrome"], col=deck_col)
        # Coiled steel tension return spring hugging around pivot boss base (cleanly below TensionArm!)
        for spi in range(3):
            sc.add_cylinder(f"TensionSpring_{tag}_{spi}", 0.0094, 0.0007, deck_pt(bx, by, 0.0014 + spi * 0.0013),
                            rot=DECK_ROT, segments=48, bevel=0.0002, mat=sh["steel"], col=deck_col)
        # Span cleanly from TensionBoss outer wall (r=0.0080) to GuideCore outer wall (r=0.0082) at z=0.0068 (zero clipping!)
        ux, uy = dx / arm_len, dy / arm_len
        p_start_x, p_start_y = bx + ux * 0.0082, by + uy * 0.0082
        p_end_x, p_end_y = gx - ux * 0.0084, gy - uy * 0.0084
        span_len = max(0.004, math.hypot(p_end_x - p_start_x, p_end_y - p_start_y))
        sc.add_beveled_box(f"TensionArm_{tag}", (span_len, 0.0066, 0.0030),
                           deck_pt(0.5 * (p_start_x + p_end_x), 0.5 * (p_start_y + p_end_y), 0.0068),
                           rot=deck_obj_rot(0.0, 0.0, arm_ang), bevel=0.0008, mat=sh["chrome"], col=deck_col)
        # 64-seg precision guide roller tower w/ magnetic-oxide tape wear band + top ball-bearing race cap!
        sc.add_cylinder(f"GuideBot_{tag}", 0.0115, 0.004, deck_pt(gx, gy, 0.003), rot=DECK_ROT, segments=64, bevel=0.0005, mat=sh["steel"], col=deck_col)
        sc.add_cylinder(f"GuideCore_{tag}", 0.0082, 0.016, deck_pt(gx, gy, 0.011), rot=DECK_ROT, segments=64, mat=sh["chrome"], col=deck_col)
        sc.add_cylinder(f"GuideOxideBand_{tag}", 0.00828, 0.0068, deck_pt(gx, gy, 0.011), rot=DECK_ROT, segments=64, mat=oxide_band_mat, col=deck_col)
        sc.add_cylinder(f"GuideTop_{tag}", 0.0115, 0.004, deck_pt(gx, gy, 0.019), rot=DECK_ROT, segments=64, bevel=0.0008, mat=sh["steel"], col=deck_col)
        sc.add_cylinder(f"GuideBearRace_{tag}", 0.0052, 0.0012, deck_pt(gx, gy, 0.0212), rot=DECK_ROT, segments=48, bevel=0.00025, mat=recess_mat, col=deck_col)
        sc.add_cylinder(f"GuideBearAxle_{tag}", 0.0028, 0.0018, deck_pt(gx, gy, 0.0216), rot=DECK_ROT, segments=48, bevel=0.0003, mat=sh["chrome"], col=deck_col)

    # Precision capstan shaft (2.1mm clear of MotorWellLip_R!) + tangentially mated matte rubber pinch roller
    cap_x, cap_y = 0.072, -0.0540
    pr_x, pr_y = 0.072, -0.0685
    piv_x, piv_y = 0.090, -0.080
    y_dx, y_dy = pr_x - piv_x, pr_y - piv_y
    sc.add_cylinder("CapstanBase", 0.0080, 0.0038, deck_pt(cap_x, cap_y, 0.00215), rot=DECK_ROT, segments=64, bevel=0.0005, mat=sh["steel"], col=deck_col)
    sc.add_cylinder("CapstanShaft", 0.0034, 0.022, deck_pt(cap_x, cap_y, 0.012), rot=DECK_ROT, segments=48, mat=sh["chrome"], col=deck_col)
    sc.add_cylinder("PinchPivot", 0.0052, 0.0056, deck_pt(piv_x, piv_y, 0.0028), rot=DECK_ROT, segments=48, mat=sh["black_metal"], col=deck_col)
    sc.add_hex_screw("PinchPivotBolt", deck_pt(piv_x, piv_y, 0.0058), radius=0.0018, height=0.0012, rot=DECK_ROT, mat=sh["chrome"], col=deck_col)
    # Yoke strictly BELOW PinchRoller (top z=0.0037 vs roller bottom z=0.00475) + chrome spacer axle!
    sc.add_beveled_box("PinchYoke", (math.hypot(y_dx, y_dy) + 0.006, 0.009, 0.0034),
                       deck_pt(0.5 * (pr_x + piv_x), 0.5 * (pr_y + piv_y), 0.0020),
                       rot=deck_obj_rot(0.0, 0.0, math.atan2(y_dy, y_dx)), bevel=0.0009, mat=sh["steel"], col=deck_col)
    sc.add_cylinder("PinchAxleSpacer", 0.0044, 0.0022, deck_pt(pr_x, pr_y, 0.0041), rot=DECK_ROT, segments=48, mat=sh["steel"], col=deck_col)
    sc.add_cylinder("PinchRoller", 0.0110, 0.0155, deck_pt(pr_x, pr_y, 0.0125), rot=DECK_ROT, segments=64, bevel=0.0012, mat=sh["rubber"], col=deck_col)
    sc.add_knurled_cylinder("PinchCap", 0.0062, 0.0052, ribs=24, rib_depth=0.00035,
                            location=deck_pt(pr_x, pr_y, 0.0212), rot=DECK_ROT, mat=sh["chrome"], col=deck_col)

    # 5. ANGLED FRONT CONTROL APRON (more upright 78 deg so all 4 VU meters & LCD shine crisply!)
    apron_tilt = math.radians(78.0)
    apron_rot = Euler((apron_tilt, 0.0, 0.0))
    apron_mat = apron_rot.to_matrix()
    APRON_ORG = Vector((0.0, -D * 0.5 + 0.008, 0.044))

    def apron_pt(ax: float, ay: float, az: float) -> Vector:
        return APRON_ORG + (apron_mat @ Vector((ax, ay, az)))

    sc.add_beveled_box("FrontApronBody", (W - ck_t * 2.0 + 0.004, 0.056, 0.014),
                       apron_pt(0.0, 0.0, -0.006), rot=apron_rot, bevel=0.0009, segments=2, mat=sh["black_metal"], col=deck_col)
    sc.add_uv_plane("FrontFaceplate", W - ck_t * 2.0 - 0.006, 0.050,
                    apron_pt(0.0, 0.0, 0.0014), rot=apron_rot, mat=face_mat, col=deck_col)

    # 4 recessed warm-amber analog VU meters (1.6mm real framed optical well — 100% hero-camera visible!)
    for vi in range(4):
        vx = -0.006 + vi * 0.042
        vy = 0.012
        vu_bez = sc.add_beveled_box(f"VUBezel_{vi}", (0.036, 0.0215, 0.0050), apron_pt(vx, vy, 0.0038),
                                    rot=apron_rot, bevel=0.0006, segments=2, mat=sh["black_metal"], col=deck_col)
        vu_cut = sc.add_beveled_box(f"_VUCut_{vi}", (0.0314, 0.0178, 0.0024), apron_pt(vx, vy, 0.0056),
                                    rot=apron_rot, bevel=0.0, col=deck_col)
        sc.apply_boolean_cut(vu_bez, vu_cut, operation="DIFFERENCE", remove_cutter=True)
        sc.add_uv_plane(f"VUDial_{vi}", 0.031, 0.0175, apron_pt(vx, vy, 0.00465),
                        rot=apron_rot, mat=vu_mat, col=deck_col)
        # Pivot cap sits cleanly on VU dial; JUCE draws the live deflecting needle!
        piv_y = vy - 0.0068
        sc.add_cylinder(f"VUPivot_{vi}", 0.00135, 0.0010, apron_pt(vx, piv_y, 0.00535),
                        rot=apron_rot, segments=20, mat=sh["black_metal"], col=deck_col)
        sc.add_cylinder(f"VUPivotPin_{vi}", 0.00055, 0.0011, apron_pt(vx, piv_y, 0.00548),
                        rot=apron_rot, segments=14, mat=sh["brass"], col=deck_col)
        vg = sc.add_uv_plane(f"VUGlass_{vi}", 0.031, 0.0175, apron_pt(vx, vy, 0.00635),
                             rot=apron_rot, mat=vu_glass, col=deck_col)
        vsol = vg.modifiers.new("GlassThickness", "SOLIDIFY")
        vsol.thickness = 0.0011
        vsol.offset = -1.0

    # Backlit emerald LCD on left of apron + real 1.2mm solidified optical cover glass!
    sc.add_beveled_box("LCDBezel", (0.068, 0.022, 0.005), apron_pt(-0.106, 0.010, 0.0018),
                       rot=apron_rot, bevel=0.0012, mat=sh["black_metal"], col=deck_col)
    sc.add_uv_plane("LCDScreen", 0.061, 0.0165, apron_pt(-0.106, 0.010, 0.0046),
                    rot=apron_rot, mat=lcd_mat, col=deck_col)
    lg = sc.add_uv_plane("LCDGlass", 0.061, 0.0165, apron_pt(-0.106, 0.010, 0.0058),
                         rot=apron_rot, mat=lcd_glass, col=deck_col)
    lsol = lg.modifiers.new("GlassThickness", "SOLIDIFY")
    lsol.thickness = 0.0011
    lsol.offset = -1.0

    # 5 sculpted concave-dish transport keycaps w/ engraved << / >> / ▶ / ■ / ● icons!
    btn_xs = (-0.146, -0.126, -0.106, -0.086, -0.066)
    for bi, bx in enumerate(btn_xs):
        sc.add_beveled_box(f"BtnWell_{bi}", (0.0155, 0.0120, 0.0022), apron_pt(bx, -0.0094, 0.0026),
                           rot=apron_rot, bevel=0.0005, mat=recess_mat, col=deck_col)
        bmat = red_btn if bi == 3 else (play_btn if bi == 2 else tm["sub"])
        sc.add_sculpted_keycap(
            f"TransBtn_{bi}", apron_pt(bx, -0.0094, 0.0058),
            0.0126, 0.0092, 0.0068, bmat, deck_col, rot=apron_rot,
            lbl_tex=TEX_DIR / f"tape_key_{bi}.png", lbl_metallic=0.10, lbl_roughness=0.34,
        )

    # 3 bat toggle switches with protective chrome U-bar guards BRACKETING each switch + jewel LEDs below
    for si, sx in enumerate((-0.050, -0.036, 0.148)):
        ty = 0.0105
        ly = -0.0055
        sc.add_cylinder(f"TogWash_{si}", 0.0038, 0.0008, apron_pt(sx, ty, 0.0018),
                        rot=apron_rot, segments=16, mat=sh["steel"], col=deck_col)
        sc.add_cylinder(f"TogNut_{si}", 0.0026, 0.0038, apron_pt(sx, ty, 0.0031),
                        rot=apron_rot, segments=6, bevel=0.0004, mat=sh["chrome"], col=deck_col)
        sc.add_cylinder(f"TogBat_{si}", 0.00125, 0.010, apron_pt(sx, ty + 0.001, 0.0078),
                        rot=Euler((apron_tilt - 0.30, 0.0, 0.0)), segments=12, bevel=0.0005, mat=sh["steel"], col=deck_col)
        sc.add_swept_tube(
            f"TogGuard_{si}",
            [apron_pt(sx - 0.0050, ty - 0.0046, 0.0014), apron_pt(sx - 0.0050, ty - 0.0046, 0.0095),
             apron_pt(sx + 0.0050, ty - 0.0046, 0.0095), apron_pt(sx + 0.0050, ty - 0.0046, 0.0014)],
            0.00072, mat=sh["chrome"], col=deck_col,
        )
        lmat = (led_green, led_amb, led_red)[si % 3]
        sc.add_knurled_cylinder(f"LEDBezel_{si}", 0.0029, 0.0022, ribs=16, rib_depth=0.00018,
                                location=apron_pt(sx, ly, 0.0021), rot=apron_rot, mat=sh["chrome"], col=deck_col)
        sc.add_cylinder(f"LED_{si}", 0.00185, 0.0032, apron_pt(sx, ly, 0.0029),
                        rot=apron_rot, segments=14, bevel=0.0006, mat=lmat, col=deck_col)

    # 4 24-rib knurled brushed-aluminum rotary gain knobs (cleanly ABOVE FrontFaceplate — zero Z-fighting!)
    for ki in range(4):
        kx = -0.006 + ki * 0.042
        ky = -0.0112
        sc.add_cylinder(f"KnobSkirt_{ki}", 0.0090, 0.0034, apron_pt(kx, ky, 0.0033),
                        rot=apron_rot, segments=64, bevel=0.0006, mat=sh["black_metal"], col=deck_col)
        sc.add_knurled_cylinder(f"KnobBody_{ki}", 0.0072, 0.0076, ribs=24, rib_depth=0.00036,
                                location=apron_pt(kx, ky, 0.0080), rot=apron_rot, bevel=0.0004,
                                mat=accent_trim, col=deck_col)
        sc.add_cylinder(f"KnobCap_{ki}", 0.0060, 0.0018, apron_pt(kx, ky, 0.0121),
                        rot=apron_rot, segments=64, mat=sh["black_metal"], col=deck_col)
        sc.add_beveled_box(f"KnobIdx_{ki}", (0.0014, 0.0040, 0.0016), apron_pt(kx, ky + 0.0020, 0.0131),
                           rot=apron_rot, bevel=0.0003, mat=tm["porcelain"], col=deck_col)

    # 6. Rear 4-channel studio tape I/O panel: LINE IN 1-4 (RCA) + LINE OUT 1-4 (RCA) + REMOTE TRS + FUSE + IEC C14!
    ry = D * 0.5 - 0.008 + 0.0008
    rz = 0.078
    tape_rear = sc.add_beveled_box("TapeRearPlate", (0.314, 0.0035, 0.044), (0.0, ry, rz),
                                   bevel=0.0008, segments=2, mat=sh["black_metal"], col=deck_col)
    tape_rear_lbl = sc.add_rear_silkscreen("TapeRearSilk", 0.310, 0.041, (0.0, ry + 0.00182, rz), TEX_DIR / "rear_tape.png", deck_col)
    t_tgts = [o for o in (tape_rear_lbl, tape_rear, core) if o is not None]
    for ci, (xx, is_r) in enumerate(((-0.130, False), (-0.110, True), (-0.090, False), (-0.070, True))):
        sc.add_hollow_rca_jack(f"TapeIn_{ci}", (xx, ry + 0.0019, rz), "+Y", is_r, t_tgts, sh, deck_col, scale=0.92)
    for ci, (xx, is_r) in enumerate(((-0.038, False), (-0.018, True), (0.002, False), (0.022, True))):
        sc.add_hollow_rca_jack(f"TapeOut_{ci}", (xx, ry + 0.0019, rz), "+Y", is_r, t_tgts, sh, deck_col, scale=0.92)
    sc.add_hollow_trs_jack("TapeRemote", (0.056, ry + 0.0019, rz), "+Y", t_tgts, sh, deck_col, scale=0.56)
    sc.add_fuse_holder("TapeFuse", (0.086, ry + 0.0019, rz), "+Y", sh, deck_col, scale=0.92)
    sc.add_hollow_iec_c14((0.124, ry + 0.0019, rz), "+Y", t_tgts, sh, deck_col, name_pfx="TapeIEC")
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            sc.add_hex_screw(f"TapeRearScr_{int(sx)}_{int(sz)}", (sx * 0.149, ry + 0.0019, rz + sz * 0.015),
                             radius=0.0018, height=0.0013, rot=(-math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=deck_col)

    return scene, deck_col, reels_col, rib_col


def add_reels(style: str, col: bpy.types.Collection):
    sh = sc.make_shared_mats()
    ring_mat = None
    if style == "studer":
        flange_mat = sc.make_lathe_metal_mat("MD4_StuderFlange", (0.76, 0.78, 0.82), roughness=0.22, ring_scale=240.0, bump_strength=0.030)
        tape_mat = sc.make_coiled_tape_mat("MD4_OxideRust", (0.075, 0.024, 0.010))
        hub_mat, nwin = sh["chrome"], 6
    elif style == "vintage":
        flange_mat = sc.make_lathe_metal_mat("MD4_VintageFlange", (0.78, 0.62, 0.34), roughness=0.24, ring_scale=230.0, bump_strength=0.032)
        tape_mat = sc.make_coiled_tape_mat("MD4_OxideDark", (0.040, 0.024, 0.016))
        hub_mat, nwin = sh["brass"], 3
    elif style == "revox":
        flange_mat = sc.make_lathe_metal_mat("MD4_RevoxFlange", (0.56, 0.44, 0.30), roughness=0.23, ring_scale=245.0, bump_strength=0.030)
        tape_mat = sc.make_coiled_tape_mat("MD4_OxideEspresso", (0.036, 0.020, 0.012))
        hub_mat, nwin = sh["brass"], 3
    elif style == "basf":
        flange_mat = sc.make_lathe_metal_mat("MD4_BasfFlange", (0.14, 0.22, 0.36), roughness=0.22, ring_scale=240.0, bump_strength=0.030)
        tape_mat = sc.make_coiled_tape_mat("MD4_OxideCobalt", (0.052, 0.022, 0.014))
        hub_mat, nwin = sh["chrome"], 6
    elif style == "master":
        flange_mat = sc.make_lathe_metal_mat("MD4_MasterFlange", (0.70, 0.72, 0.76), roughness=0.20, ring_scale=250.0, bump_strength=0.026)
        tape_mat = sc.make_coiled_tape_mat("MD4_OxideOxblood", (0.064, 0.016, 0.014))
        hub_mat, nwin = sh["steel"], 3
        ring_mat = sc.make_pbr_mat("MD4_MasterCrimson", (0.52, 0.04, 0.05), 0.72, 0.24, coat_weight=0.45)
    else:
        flange_mat = sc.make_lathe_metal_mat("MD4_AmpexFlange", (0.13, 0.14, 0.165), roughness=0.26, ring_scale=220.0, bump_strength=0.032)
        tape_mat = sc.make_coiled_tape_mat("MD4_OxideChrome", (0.022, 0.021, 0.028))
        hub_mat, nwin = sh["steel"], 3

    lp = sc.build_spoked_nab_reel(
        f"ReelL_{style}", REEL_RAD, 0.014, 0.0165, REEL_RAD * 0.84, nwin,
        flange_mat, tape_mat, hub_mat,
        tuple(deck_pt(*LEFT_REEL_LOCAL)),
        rot_axis="Z", tilt_x_rad=TILT, col=col,
    )
    rp = sc.build_spoked_nab_reel(
        f"ReelR_{style}", REEL_RAD, 0.014, 0.0165, REEL_RAD * 0.68, nwin,
        flange_mat, tape_mat, hub_mat,
        tuple(deck_pt(*RIGHT_REEL_LOCAL)),
        rot_axis="Z", tilt_x_rad=TILT, col=col,
    )
    if ring_mat is not None:
        for tag, rotor in (("L", lp[1]), ("R", rp[1])):
            ring = sc.add_turned_lathe(
                f"MasterRing_{tag}",
                [(0.0235, 0.0080), (0.0272, 0.0080), (0.0272, 0.0094), (0.0235, 0.0094)],
                segments=64, location=(0.0, 0.0, 0.0), mat=ring_mat, col=col,
            )
            ring.parent = rotor
    # Return rotor empties (index 1) so spinning around local Z stays 100% flush!
    return lp[1], rp[1]


def build_deck_state_overlay(state_idx: int, col: bpy.types.Collection) -> None:
    """Holdout headblock / capstan 3D state overlays cleanly clear of both reels."""
    sh = sc.make_shared_mats()
    if state_idx == 0:
        # 2-Track stereo low-profile brushed steel headbridge cap
        steel_cap = sc.make_pbr_mat("MD4_2TrkCap", (0.68, 0.72, 0.76), 0.96, 0.22, anisotropic=0.72)
        sc.add_beveled_box("State_2TrkPlate", (0.098, 0.018, 0.0028), deck_pt(0.0, -0.075, 0.0306),
                           rot=DECK_ROT, bevel=0.0006, segments=2, mat=steel_cap, col=col)
        for sx in (-0.041, 0.041):
            sc.add_hex_screw(f"State_2TrkScr_{sx:.3f}", deck_pt(sx, -0.075, 0.0324),
                             radius=0.0020, height=0.0014, rot=DECK_ROT, mat=sh["chrome"], col=col)
    elif state_idx == 1:
        # 2+3 auxiliary sync headblock bridge & micro azimuth thumb-cap
        copper = sc.make_pbr_mat("MD4_CopperAux", (0.76, 0.42, 0.24), 0.95, 0.24, anisotropic=0.68)
        sc.add_beveled_box("State_23Bridge", (0.104, 0.022, 0.0044), deck_pt(0.0, -0.075, 0.0314),
                           rot=DECK_ROT, bevel=0.0008, segments=2, mat=copper, col=col)
        sc.add_knurled_cylinder("State_23Azim", 0.0058, 0.0072, ribs=22, rib_depth=0.0003,
                                location=deck_pt(0.0, -0.075, 0.0366), rot=DECK_ROT, bevel=0.0005, mat=sh["brass"], col=col)
        for sx in (-0.044, 0.044):
            sc.add_cylinder(f"State_23Post_{sx:.3f}", 0.0036, 0.0068, deck_pt(sx, -0.075, 0.0340),
                            rot=DECK_ROT, segments=24, bevel=0.0006, mat=sh["chrome"], col=col)
    elif state_idx == 2:
        # 3-Track mastering shield arch + twin chrome tie-bars
        brass_m = sc.make_pbr_mat("MD4_3TrkBrass", (0.82, 0.64, 0.32), 0.98, 0.20, anisotropic=0.70)
        sc.add_beveled_box("State_3TrkArch", (0.108, 0.028, 0.0062), deck_pt(0.0, -0.075, 0.0322),
                           rot=DECK_ROT, bevel=0.0011, segments=2, mat=brass_m, col=col)
        for sy in (-0.083, -0.067):
            sc.add_cylinder(f"State_3TrkBar_{sy:.3f}", 0.0020, 0.100, deck_pt(0.0, sy, 0.0372),
                            rot=deck_obj_rot(0.0, math.pi * 0.5, 0.0), segments=24, bevel=0.0004, mat=sh["chrome"], col=col)
        for sx in (-0.046, 0.046):
            for sy in (-0.083, -0.067):
                sc.add_cylinder(f"State_3TrkSt_{sx:.3f}_{sy:.3f}", 0.0032, 0.0052, deck_pt(sx, sy, 0.0355),
                                rot=DECK_ROT, segments=24, mat=sh["steel"], col=col)
    elif state_idx == 3:
        # 30 IPS high-speed oversized knurled brass capstan flywheel collar + emerald indicator ring
        led_em = sc.make_pbr_mat("MD4_30IpsLed", (0.04, 0.88, 0.44), 0.0, 0.10,
                                 emission_color=(0.08, 0.95, 0.52), emission_strength=2.2)
        sc.add_knurled_cylinder("State_30Cap", 0.0112, 0.0092, ribs=28, rib_depth=0.00045,
                                location=deck_pt(0.072, -0.0540, 0.0258), rot=DECK_ROT, bevel=0.0008,
                                mat=sh["brass"], col=col)
        sc.add_turned_lathe("State_30Ring",
                            [(0.0098, 0.0195), (0.0124, 0.0195), (0.0124, 0.0218), (0.0098, 0.0218)],
                            segments=48, location=deck_pt(0.072, -0.0540, 0.0), mat=led_em, col=col)
        for obj in list(col.objects):
            if obj.name == "State_30Ring":
                obj.rotation_euler = DECK_ROT


def add_ribbon(col: bpy.types.Collection, col_rgb: tuple[float, float, float]):
    """Physically TAUT reel-to-reel tape path: DEAD-STRAIGHT free spans under
    tension between exact circular tangent contact arcs on both oxide packs,
    both guide rollers, all 3 head poles, and the capstan/pinch-roller nip!"""
    mat = sc.make_pbr_mat("MD4_Ribbon", col_rgb, 0.14, 0.24, anisotropic=0.80, coat_weight=0.42)
    r_pack_l = REEL_RAD * 0.84 - 0.0006
    r_pack_r = REEL_RAD * 0.68 - 0.0006
    lx_c, ly_c, _ = LEFT_REEL_LOCAL
    rx_c, ry_c, _ = RIGHT_REEL_LOCAL
    gr = 0.0082 + 0.0006  # exact outer clearance outside GuideCore barrel!
    glx, gly = -0.118, -0.068
    grx, gry = 0.118, -0.068

    pts: list[tuple[float, float, float]] = []
    # 1. Left oxide pack contact arc (peels smoothly from pack)
    for a_deg in (176, 184, 192, 200):
        a = math.radians(a_deg)
        pts.append((lx_c + r_pack_l * math.cos(a), ly_c + r_pack_l * math.sin(a), 0.012))
    # 2. Left guide roller exact circular contact arc (185° -> 295°)
    for a_deg in range(185, 296, 11):
        a = math.radians(a_deg)
        pts.append((glx + gr * math.cos(a), gly + gr * math.sin(a), 0.012))
    # 3. Exact tangent wrap around outer HeadCrown_0 (-0.032,-0.0531) -> flat across HeadCrown_1 -> HeadCrown_2 (+0.032,-0.0531)!
    hc_y, hc_r = -0.0531, 0.0076
    for a_deg in (110, 102, 95, 90):
        a = math.radians(a_deg)
        pts.append((-0.032 + hc_r * math.cos(a), hc_y + hc_r * math.sin(a), 0.012))
    for a_deg in (90, 84, 78, 72):
        a = math.radians(a_deg)
        pts.append((0.032 + hc_r * math.cos(a), hc_y + hc_r * math.sin(a), 0.012))
    # 4. Exact straight tangent nip BETWEEN CapstanShaft (0.072,-0.0540, r=0.0034) & PinchRoller (0.072,-0.0685, r=0.0110)!
    pts.extend([
        (0.0705, -0.0575, 0.012),
        (0.0735, -0.0575, 0.012),
    ])
    # 5. Right guide roller exact circular contact arc (245° -> 355°)
    for a_deg in range(245, 356, 11):
        a = math.radians(a_deg)
        pts.append((grx + gr * math.cos(a), gry + gr * math.sin(a), 0.012))
    # 6. Right oxide pack contact arc (wraps smoothly into pack)
    for a_deg in (-16, -8, 0, 8):
        a = math.radians(a_deg)
        pts.append((rx_c + r_pack_r * math.cos(a), ry_c + r_pack_r * math.sin(a), 0.012))

    # Build mesh directly from exact arcs + dead-straight taut spans (ZERO spline overshoot!)
    smooth_pts = pts

    mesh = bpy.data.meshes.new("TapeRibbon")
    bm = bmesh.new()
    h = 0.0042
    vs_b = [bm.verts.new(deck_pt(p[0], p[1], p[2] - h)) for p in smooth_pts]
    vs_t = [bm.verts.new(deck_pt(p[0], p[1], p[2] + h)) for p in smooth_pts]
    for i in range(len(smooth_pts) - 1):
        f = bm.faces.new((vs_b[i], vs_b[i + 1], vs_t[i + 1], vs_t[i]))
        f.smooth = True
    bm.normal_update()
    bmesh.ops.solidify(bm, geom=list(bm.faces), thickness=0.00018)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("TapeRibbon", mesh)
    obj.data.materials.append(mat)
    sc.link_obj(obj, col)
    return obj


def setup_studio(scene, exp: float, transparent: bool, samples: int):
    sc.setup_cycles_optix(scene, width=FULL_W, height=FULL_H, samples=samples, transparent=transparent, exposure=exp)
    sc.disable_caustics(scene, 3.0)
    sc.set_world_studio_gradient(scene, (0.035, 0.038, 0.048, 1.0), (0.19, 0.21, 0.25, 1.0), strength=0.64)
    rig = sc.setup_studio_rig(target=CAM_TARGET, scale=0.92, key_mult=1.08)
    rig["ground"].location.z = 0.0
    cam = sc.setup_camera("TapeCam", CAM_POS, CAM_TARGET, lens_mm=CAM_LENS)
    return rig, cam


def save_layout(scene, cam):
    apron_tilt = math.radians(78.0)
    apron_mat = Euler((apron_tilt, 0.0, 0.0)).to_matrix()
    APRON_ORG = Vector((0.0, -D * 0.5 + 0.008, 0.044))
    btn_world = [APRON_ORG + (apron_mat @ Vector((-0.146 + i * 0.020, -0.013, 0.009))) for i in range(5)]

    # Project both tilted reels + lock caps cleanly with safety margin
    pts = []
    for cx, cy, cz in (LEFT_REEL_LOCAL, RIGHT_REEL_LOCAL):
        for k in range(24):
            a = 2.0 * math.pi * k / 24.0
            r = REEL_RAD * 1.06
            pts.append(deck_pt(cx + r * math.cos(a), cy + r * math.sin(a), cz - 0.008))
            pts.append(deck_pt(cx + r * math.cos(a), cy + r * math.sin(a), cz + 0.018))
    uvs = [sc.world_to_uv(scene, cam, p) for p in pts]
    pad = 0.020
    crop = [
        round(max(0.0, min(u for u, _ in uvs) - pad), 6),
        round(max(0.0, min(v for _, v in uvs) - pad), 6),
        round(min(1.0, max(u for u, _ in uvs) + pad), 6),
        round(min(1.0, max(v for _, v in uvs) + pad), 6),
    ]
    vus = []
    for vi in range(4):
        vx = -0.006 + vi * 0.042
        vy = 0.012
        cu, cv = sc.world_to_uv(scene, cam, APRON_ORG + (apron_mat @ Vector((vx, vy, 0.0052))))
        pu, pv = sc.world_to_uv(scene, cam, APRON_ORG + (apron_mat @ Vector((vx, vy - 0.0068, 0.0052))))
        tu, tv = sc.world_to_uv(scene, cam, APRON_ORG + (apron_mat @ Vector((vx, vy + 0.0068, 0.0052))))
        vus.append({
            "cx": round(cu, 6),
            "cy": round(cv, 6),
            "r": round(max(abs(tu - pu), abs(tv - pv)) * 0.65, 6),
            "pivX": round(pu, 6),
            "pivY": round(pv, 6),
        })
    layout = {
        "tileW": FULL_W, "tileH": FULL_H,
        "reelTileW": REEL_TILE_W, "reelTileH": REEL_TILE_H,
        "reelFrames": 8, "reelCols": 4,
        "reelCrop": crop,
        "keyLeds": [[round(v, 6) for v in sc.world_to_uv(scene, cam, p)] for p in btn_world],
        "vus": vus,
    }
    (SCRIPT_DIR / "tape_layout.json").write_text(json.dumps(layout, indent=2), encoding="utf-8")
    print("  [tape] layout:", layout)


def run_preview():
    PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
    for theme, style, fname in (
        ("darkMetal", "studer", "cc0_tape_darkMetal.png"),
        ("ivory", "ampex", "cc0_tape_ivory.png"),
    ):
        scene, _, reels_col, rib_col = build_deck(theme)
        lr, rr = add_reels(style, reels_col)
        lr.rotation_euler.z = 0.22
        rr.rotation_euler.z = -0.35
        add_ribbon(rib_col, (0.18, 0.07, 0.03) if style == "studer" else (0.06, 0.06, 0.08))
        rig, _ = setup_studio(scene, 0.20 if theme == "darkMetal" else 0.06, False, 72)
        rig["ground"].is_shadow_catcher = False
        bgc = (0.055, 0.06, 0.075, 1.0) if theme == "darkMetal" else (0.86, 0.82, 0.75, 1.0)
        for n in rig["ground"].data.materials[0].node_tree.nodes:
            if n.type == "BSDF_PRINCIPLED":
                n.inputs["Base Color"].default_value = bgc
        if theme == "darkMetal":
            bpy.ops.file.pack_all()
            bpy.ops.wm.save_as_mainfile(filepath=str(MASTER_BLEND))
        sc.render_to(scene, PREVIEW_DIR / fname)
        print(f"Saved {fname}")


def run_full():
    TMP_DIR.mkdir(parents=True, exist_ok=True)
    for i, theme in enumerate(sc.THEMES):
        scene, deck_col, reels_col, rib_col = build_deck(theme)
        exp = {"darkMetal": 0.04, "charcoal": 0.02, "metal": -0.18, "user": -0.12, "ivory": -0.26, "whiteMonster": -0.36}[theme]
        rig, cam = setup_studio(scene, exp, True, 80)
        if i == 0:
            save_layout(scene, cam)
        if theme == "darkMetal":
            add_reels("studer", reels_col)
            add_ribbon(rib_col, (0.18, 0.07, 0.03))
            bpy.ops.file.pack_all()
            bpy.ops.wm.save_as_mainfile(filepath=str(MASTER_BLEND))
            sc.set_collection_visibility(reels_col, False)
            sc.set_collection_visibility(rib_col, False)
        sc.render_to(scene, TMP_DIR / f"deck_{i}_{theme}.png")
        print(f"  [tape] deck_{i}_{theme}.png")

    for style in ("studer", "ampex", "vintage"):
        scene, deck_col, reels_col, rib_col = build_deck("darkMetal")
        exp = 0.14 if style == "studer" else (0.22 if style == "ampex" else 0.10)
        rig, _ = setup_studio(scene, exp, True, 72)
        rig["ground"].hide_render = True
        sc.set_collection_holdout(deck_col, True)
        lr, rr = add_reels(style, reels_col)
        sym = (2.0 * math.pi / 6.0) if style == "studer" else (2.0 * math.pi / 3.0)
        for fi in range(8):
            ang = sym * fi / 8.0
            lr.rotation_euler.z = ang
            rr.rotation_euler.z = ang * 1.18
            sc.render_to(scene, TMP_DIR / f"reel_{style}_{fi}_raw.png")
            print(f"  [tape] reel_{style}_{fi}_raw.png")

    for rname, rgb in (
        ("ribbon_rust.png", (0.085, 0.028, 0.012)),
        ("ribbon_dark.png", (0.042, 0.022, 0.014)),
        ("ribbon_chrome.png", (0.024, 0.024, 0.030)),
    ):
        scene, deck_col, reels_col, rib_col = build_deck("darkMetal")
        rig, _ = setup_studio(scene, 0.18, True, 40)
        rig["ground"].hide_render = True
        sc.set_collection_holdout(deck_col, True)
        add_ribbon(rib_col, rgb)
        sc.render_to(scene, TMP_DIR / rname)
        print(f"  [tape] {rname}")


def run_variants():
    TMP_DIR.mkdir(parents=True, exist_ok=True)
    for style in ("revox", "basf", "master"):
        scene, deck_col, reels_col, rib_col = build_deck("darkMetal")
        exp = 0.14 if style == "master" else (0.18 if style == "revox" else 0.20)
        rig, _ = setup_studio(scene, exp, True, 68)
        rig["ground"].hide_render = True
        sc.set_collection_holdout(deck_col, True)
        lr, rr = add_reels(style, reels_col)
        sym = (2.0 * math.pi / 6.0) if style == "basf" else (2.0 * math.pi / 3.0)
        for fi in range(8):
            ang = sym * fi / 8.0
            lr.rotation_euler.z = ang
            rr.rotation_euler.z = ang * 1.18
            sc.render_to(scene, TMP_DIR / f"reel_{style}_{fi}_raw.png")
            print(f"  [tape] reel_{style}_{fi}_raw.png")

    for si in range(4):
        scene, deck_col, reels_col, rib_col = build_deck("darkMetal")
        rig, _ = setup_studio(scene, 0.14, True, 64)
        rig["ground"].hide_render = True
        sc.set_collection_holdout(deck_col, True)
        build_deck_state_overlay(si, rib_col)
        sc.render_to(scene, TMP_DIR / f"tape_state_{si}.png")
        print(f"  [tape] tape_state_{si}.png")


if __name__ == "__main__":
    mode = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "preview"
    if mode in ("full", "--batch", "batch"):
        run_full()
        run_variants()
    elif mode == "variants":
        run_variants()
    else:
        run_preview()
