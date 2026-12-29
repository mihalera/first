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
    face_mat = sc.make_image_mat("MD4_Faceplate", face_tex, metallic=0.50 if theme == "metal" else 0.18, roughness=0.34)
    vu_mat = sc.make_image_mat("MD4_VUDial", TEX_DIR / "tape_vu_dial.png", metallic=0.0, roughness=0.36, emission_strength=0.52)
    lcd_mat = sc.make_image_mat("MD4_LCD", TEX_DIR / "tape_lcd.png", metallic=0.0, roughness=0.22, emission_strength=1.05)
    cnt_mat = sc.make_image_mat("MD4_Counter", TEX_DIR / "tape_counter.png", metallic=0.0, roughness=0.24, emission_strength=1.45)
    badge_mat = sc.make_image_mat("MD4_Badge", TEX_DIR / "tape_badge.png", metallic=0.88, roughness=0.26)
    vu_glass = sc.make_arch_glass("MD4_VUGlass", roughness=0.02, tint=(0.98, 0.99, 1.0), max_refl=0.14)
    red_btn = sc.make_pbr_mat("MD4_RedBtn", (0.64, 0.08, 0.06), 0.0, 0.26, coat_weight=0.32)
    play_btn = sc.make_pbr_mat("MD4_PlayBtn", (0.14, 0.50, 0.24), 0.0, 0.28, coat_weight=0.28)
    led_green = sc.make_pbr_mat("MD4_LedG", (0.1, 0.95, 0.3), emission_color=(0.1, 0.95, 0.3), emission_strength=3.8)
    led_red = sc.make_pbr_mat("MD4_LedR", (0.98, 0.14, 0.08), emission_color=(0.98, 0.14, 0.08), emission_strength=3.8)
    led_amb = sc.make_pbr_mat("MD4_LedA", (1.0, 0.65, 0.08), emission_color=(1.0, 0.65, 0.08), emission_strength=3.4)

    # 1. FOUR HEAVY GROUNDED ISOLATION FEET (exact bottom at z = 0.000!)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            fx, fy = sx * (W * 0.5 - 0.044), sy * (D * 0.5 - 0.042)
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

    # 2. TWO-TIER STEPPED LOWER PLINTH + SIDE CHEEKS + VENT LOUVERS
    sc.add_beveled_box("PlinthBase", (W - 0.012, D - 0.012, 0.032), (0.0, 0.0, FOOT_H + 0.016),
                       bevel=0.0035, segments=3, mat=sh["black_metal"], col=deck_col)
    # Recessed dark shadow waist groove separating lower plinth from upper console
    sc.add_beveled_box("WaistGroove", (W - 0.026, D - 0.024, 0.008), (0.0, 0.0, FOOT_H + 0.034),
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
    sc.add_bevel(core, 0.003, segments=2)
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
        sc.add_bevel(cheek, 0.0035, segments=3)
        sc.smooth_shade(cheek)
        sc.link_obj(cheek, deck_col)

        # Flush machined vent louver grille on outer cheek face
        sc.add_vent_louvers(
            f"CheekLouvers_{int(sx)}", 5, 0.092, 0.0040, 0.0095,
            location=(sx * (W * 0.5 + 0.0003), 0.032, 0.068),
            axis="side", mat=recess_mat, col=deck_col, thickness=0.0018,
        )
        # 4 countersunk stainless hex bolts per cheek
        for by, bz in ((-0.105, 0.056), (0.095, 0.056), (-0.092, 0.068), (0.095, 0.118)):
            sc.add_hex_screw(
                f"CheekBolt_{int(sx)}_{by:.2f}",
                (sx * (W * 0.5 + 0.0008), by, bz),
                radius=0.0028, height=0.0018,
                rot=(0.0, sx * math.pi * 0.5, 0.0), mat=sh["chrome"], col=deck_col,
            )

    # Rear raised trim strip + flush top cooling louvers
    sc.add_beveled_box("RearHeader", (W - ck_t * 2.0 + 0.004, 0.024, 0.032), (0.0, D * 0.5 - 0.016, z_b + 0.010),
                       bevel=0.003, mat=sh["black_metal"], col=deck_col)
    sc.add_vent_louvers("RearLouvers", 10, 0.011, 0.004, 0.022,
                        location=(0.0, D * 0.5 - 0.016, z_b + 0.0265),
                        axis="top_y", mat=recess_mat, col=deck_col, thickness=0.0018)

    # 3. SLOPED BRUSHED-ALUMINUM TRANSPORT DECK (14 deg)
    sc.add_beveled_box(
        "TransportDeck", (W - ck_t * 2.0, 0.228, 0.008),
        deck_pt(0.0, 0.0, -0.004), rot=DECK_ROT, bevel=0.002, segments=2,
        mat=deck_plate_mat, col=deck_col,
    )
    # Recessed perimeter mounting bolts on the aluminum transport deck
    for bx in (-0.152, -0.076, 0.0, 0.076, 0.152):
        for by in (-0.098, 0.098):
            sc.add_hex_screw(
                f"DeckBolt_{bx:.2f}_{by:.2f}",
                deck_pt(bx, by, 0.0005), radius=0.0025, height=0.0016,
                rot=DECK_ROT, mat=sh["chrome"], col=deck_col,
            )

    # Recessed dark motor wells + turned aluminum lip rings + empty NAB hubs
    for tag, (rx, ry, _) in (("L", LEFT_REEL_LOCAL), ("R", RIGHT_REEL_LOCAL)):
        sc.add_cylinder(f"MotorWellLip_{tag}", 0.0715, 0.004, deck_pt(rx, ry, 0.001),
                        rot=DECK_ROT, segments=72, bevel=0.0008, mat=accent_trim, col=deck_col)
        sc.add_cylinder(f"MotorWell_{tag}", 0.0685, 0.003, deck_pt(rx, ry, 0.0018),
                        rot=DECK_ROT, segments=72, mat=recess_mat, col=deck_col)
        sc.add_cylinder(f"BrakeDrum_{tag}", 0.036, 0.007, deck_pt(rx, ry, 0.005),
                        rot=DECK_ROT, segments=48, bevel=0.001, mat=sh["black_metal"], col=deck_col)
        sc.add_cylinder(f"HubBase_{tag}", 0.015, 0.012, deck_pt(rx, ry, 0.008),
                        rot=DECK_ROT, segments=36, bevel=0.001, mat=sh["steel"], col=deck_col)
        sc.add_cylinder(f"HubSpindle_{tag}", 0.0042, 0.022, deck_pt(rx, ry, 0.012),
                        rot=DECK_ROT, segments=20, mat=sh["chrome"], col=deck_col)

    # Red 7-segment LED tape index counter (`0142`) between the reels
    sc.add_beveled_box("CounterBezel", (0.044, 0.018, 0.006), deck_pt(0.0, -0.026, 0.002),
                       rot=DECK_ROT, bevel=0.0012, mat=sh["black_metal"], col=deck_col)
    sc.add_uv_plane("CounterScreen", 0.038, 0.012, deck_pt(0.0, -0.026, 0.0054),
                    rot=DECK_ROT, mat=cnt_mat, col=deck_col)

    # 4. SCULPTED 3-HEAD BRIDGE SHROUD + BADGE + AZIMUTH SCREWS + ROLLERS + TENSION ARMS
    # Main dark anodized base + stepped brushed top shroud
    sc.add_beveled_box("HeadBase", (0.118, 0.044, 0.010), deck_pt(0.0, -0.072, 0.005),
                       rot=DECK_ROT, bevel=0.002, mat=recess_mat, col=deck_col)
    sc.add_beveled_box("HeadShroud", (0.106, 0.034, 0.020), deck_pt(0.0, -0.074, 0.016),
                       rot=DECK_ROT, bevel=0.003, segments=3, mat=sh["black_metal"], col=deck_col)
    sc.add_beveled_box("HeadCap", (0.098, 0.028, 0.004), deck_pt(0.0, -0.074, 0.027),
                       rot=DECK_ROT, bevel=0.0012, mat=accent_trim, col=deck_col)
    sc.add_uv_plane("HeadBadge", 0.056, 0.020, deck_pt(0.0, -0.074, 0.0294),
                    rot=DECK_ROT, mat=badge_mat, col=deck_col)

    # 3 visible mu-metal heads peeking below the bridge front lip + 3 brass azimuth screws
    for hi, hx in enumerate((-0.032, 0.0, 0.032)):
        sc.add_beveled_box(f"HeadPole_{hi}", (0.015, 0.014, 0.015), deck_pt(hx, -0.056, 0.009),
                           rot=DECK_ROT, bevel=0.0015, mat=sh["chrome"], col=deck_col)
        sc.add_hex_screw(f"AzimuthScrew_{hi}", deck_pt(hx, -0.082, 0.0292),
                         radius=0.0024, height=0.0018, rot=DECK_ROT, mat=sh["brass"], col=deck_col)

    # Articulated chrome tension arms + grooved stainless guide rollers
    for tag, sx in (("L", -1.0), ("R", 1.0)):
        # Pivot boss near upper outer corner
        sc.add_cylinder(f"TensionBoss_{tag}", 0.009, 0.012, deck_pt(sx * 0.140, -0.044, 0.006),
                        rot=DECK_ROT, segments=28, bevel=0.001, mat=sh["black_metal"], col=deck_col)
        sc.add_beveled_box(f"TensionArm_{tag}", (0.038, 0.008, 0.0045),
                           deck_pt(sx * 0.128, -0.058, 0.012),
                           rot=deck_obj_rot(0.0, 0.0, -sx * 0.65), bevel=0.0012, mat=sh["chrome"], col=deck_col)
        # Grooved tall guide roller tower
        gx, gy = sx * 0.118, -0.068
        sc.add_cylinder(f"GuideBot_{tag}", 0.012, 0.004, deck_pt(gx, gy, 0.003), rot=DECK_ROT, segments=32, mat=sh["steel"], col=deck_col)
        sc.add_cylinder(f"GuideCore_{tag}", 0.0085, 0.016, deck_pt(gx, gy, 0.011), rot=DECK_ROT, segments=32, mat=sh["chrome"], col=deck_col)
        sc.add_cylinder(f"GuideTop_{tag}", 0.012, 0.004, deck_pt(gx, gy, 0.019), rot=DECK_ROT, segments=32, bevel=0.0008, mat=sh["steel"], col=deck_col)

    # Precision capstan shaft + hinged pinch-roller yoke & matte rubber roller
    sc.add_cylinder("CapstanBase", 0.014, 0.005, deck_pt(0.072, -0.060, 0.0025), rot=DECK_ROT, segments=32, mat=sh["steel"], col=deck_col)
    sc.add_cylinder("CapstanShaft", 0.0036, 0.022, deck_pt(0.072, -0.060, 0.012), rot=DECK_ROT, segments=24, mat=sh["chrome"], col=deck_col)
    sc.add_beveled_box("PinchYoke", (0.026, 0.012, 0.006), deck_pt(0.086, -0.072, 0.004),
                       rot=deck_obj_rot(0.0, 0.0, -0.45), bevel=0.0012, mat=sh["steel"], col=deck_col)
    sc.add_cylinder("PinchRoller", 0.0125, 0.016, deck_pt(0.086, -0.056, 0.012), rot=DECK_ROT, segments=36, bevel=0.0012, mat=sh["rubber"], col=deck_col)
    sc.add_knurled_cylinder("PinchCap", 0.0068, 0.006, ribs=18, rib_depth=0.0004,
                            location=deck_pt(0.086, -0.056, 0.021), rot=DECK_ROT, mat=sh["chrome"], col=deck_col)

    # 5. ANGLED FRONT CONTROL APRON (more upright 78 deg so all 4 VU meters & LCD shine crisply!)
    apron_tilt = math.radians(78.0)
    apron_rot = Euler((apron_tilt, 0.0, 0.0))
    apron_mat = apron_rot.to_matrix()
    APRON_ORG = Vector((0.0, -D * 0.5 + 0.008, 0.044))

    def apron_pt(ax: float, ay: float, az: float) -> Vector:
        return APRON_ORG + (apron_mat @ Vector((ax, ay, az)))

    sc.add_beveled_box("FrontApronBody", (W - ck_t * 2.0 + 0.004, 0.056, 0.014),
                       apron_pt(0.0, 0.0, -0.006), rot=apron_rot, bevel=0.0025, mat=sh["black_metal"], col=deck_col)
    sc.add_uv_plane("FrontFaceplate", W - ck_t * 2.0 - 0.006, 0.050,
                    apron_pt(0.0, 0.0, 0.0014), rot=apron_rot, mat=face_mat, col=deck_col)

    # 4 recessed warm-amber analog VU meters (right side of apron — full crisp dial visibility!)
    for vi in range(4):
        vx = -0.006 + vi * 0.042
        vy = 0.010
        sc.add_beveled_box(f"VUBezel_{vi}", (0.036, 0.024, 0.005), apron_pt(vx, vy, 0.0018),
                           rot=apron_rot, bevel=0.0012, mat=sh["black_metal"], col=deck_col)
        sc.add_uv_plane(f"VUDial_{vi}", 0.031, 0.0195, apron_pt(vx, vy, 0.0046),
                        rot=apron_rot, mat=vu_mat, col=deck_col)
        n_ang = (-0.26, -0.08, -0.18, -0.32)[vi]
        sc.add_beveled_box(f"VUNeedle_{vi}", (0.0008, 0.013, 0.0008),
                           apron_pt(vx + math.sin(n_ang) * 0.004, vy - 0.001, 0.0052),
                           rot=Euler((apron_tilt, 0.0, n_ang)), bevel=0.0, mat=sh["black_metal"], col=deck_col)
        sc.add_uv_plane(f"VUGlass_{vi}", 0.031, 0.0195, apron_pt(vx, vy, 0.0058),
                        rot=apron_rot, mat=vu_glass, col=deck_col)

    # Backlit emerald LCD on left of apron
    sc.add_beveled_box("LCDBezel", (0.068, 0.022, 0.005), apron_pt(-0.106, 0.010, 0.0018),
                       rot=apron_rot, bevel=0.0012, mat=sh["black_metal"], col=deck_col)
    sc.add_uv_plane("LCDScreen", 0.061, 0.0165, apron_pt(-0.106, 0.010, 0.0048),
                    rot=apron_rot, mat=lcd_mat, col=deck_col)

    # 5 concave transport keycaps seated in dark switch wells (bottom-left)
    btn_xs = (-0.146, -0.126, -0.106, -0.086, -0.066)
    for bi, bx in enumerate(btn_xs):
        sc.add_beveled_box(f"BtnWell_{bi}", (0.016, 0.014, 0.003), apron_pt(bx, -0.013, 0.0012),
                           rot=apron_rot, bevel=0.0006, mat=recess_mat, col=deck_col)
        bmat = red_btn if bi == 3 else (play_btn if bi == 2 else tm["sub"])
        sc.add_beveled_box(f"TransBtn_{bi}", (0.013, 0.011, 0.008), apron_pt(bx, -0.013, 0.005),
                           rot=apron_rot, bevel=0.0016, mat=bmat, col=deck_col)

    # 3 bat toggle switches with protective chrome U-bar guards + jewel LEDs
    for si, sx in enumerate((-0.050, -0.036, 0.148)):
        sc.add_cylinder(f"TogNut_{si}", 0.0028, 0.004, apron_pt(sx, 0.008, 0.003),
                        rot=apron_rot, segments=12, mat=sh["chrome"], col=deck_col)
        sc.add_cylinder(f"TogBat_{si}", 0.0013, 0.010, apron_pt(sx, 0.009, 0.008),
                        rot=Euler((apron_tilt - 0.30, 0.0, 0.0)), segments=10, mat=sh["steel"], col=deck_col)
        sc.add_swept_tube(
            f"TogGuard_{si}",
            [apron_pt(sx - 0.0045, 0.001, 0.002), apron_pt(sx - 0.0045, 0.001, 0.011),
             apron_pt(sx + 0.0045, 0.001, 0.011), apron_pt(sx + 0.0045, 0.001, 0.002)],
            0.0008, mat=sh["chrome"], col=deck_col,
        )
        lmat = (led_green, led_amb, led_red)[si % 3]
        sc.add_cylinder(f"LED_{si}", 0.0019, 0.003, apron_pt(sx, -0.004, 0.0028),
                        rot=apron_rot, segments=12, mat=lmat, col=deck_col)

    # 4 24-rib knurled brushed-aluminum rotary gain knobs (bottom-right)
    for ki in range(4):
        kx = -0.006 + ki * 0.042
        ky = -0.013
        sc.add_cylinder(f"KnobSkirt_{ki}", 0.0115, 0.004, apron_pt(kx, ky, 0.003),
                        rot=apron_rot, segments=32, bevel=0.0006, mat=sh["black_metal"], col=deck_col)
        sc.add_knurled_cylinder(f"KnobBody_{ki}", 0.0088, 0.011, ribs=24, rib_depth=0.00045,
                                location=apron_pt(kx, ky, 0.0095), rot=apron_rot, bevel=0.0004,
                                mat=accent_trim, col=deck_col)
        sc.add_cylinder(f"KnobCap_{ki}", 0.0074, 0.002, apron_pt(kx, ky, 0.015),
                        rot=apron_rot, segments=28, mat=sh["black_metal"], col=deck_col)
        sc.add_beveled_box(f"KnobIdx_{ki}", (0.0015, 0.0055, 0.0018), apron_pt(kx, ky + 0.003, 0.0162),
                           rot=apron_rot, bevel=0.0003, mat=tm["porcelain"], col=deck_col)

    return scene, deck_col, reels_col, rib_col


def add_reels(style: str, col: bpy.types.Collection):
    sh = sc.make_shared_mats()
    if style == "studer":
        flange_mat = sc.make_lathe_metal_mat("MD4_StuderFlange", (0.82, 0.84, 0.87), roughness=0.20, ring_scale=240.0, bump_strength=0.030)
        tape_mat = sc.make_coiled_tape_mat("MD4_OxideRust", (0.16, 0.062, 0.028))
        hub_mat, nwin = sh["chrome"], 6
    else:
        flange_mat = sc.make_lathe_metal_mat("MD4_AmpexFlange", (0.13, 0.14, 0.165), roughness=0.26, ring_scale=220.0, bump_strength=0.032)
        tape_mat = sc.make_coiled_tape_mat("MD4_OxideChrome", (0.052, 0.048, 0.066))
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
    # Return rotor empties (index 1) so spinning around local Z stays 100% flush!
    return lp[1], rp[1]


def add_ribbon(col: bpy.types.Collection, col_rgb: tuple[float, float, float]):
    mat = sc.make_pbr_mat("MD4_Ribbon", col_rgb, 0.24, 0.30, anisotropic=0.78, coat_weight=0.28)
    local_pts = [
        (-0.144, 0.014, 0.012),
        (-0.126, -0.062, 0.012),
        (-0.118, -0.075, 0.012),
        (-0.032, -0.050, 0.012),
        (0.0, -0.048, 0.012),
        (0.032, -0.050, 0.012),
        (0.072, -0.056, 0.012),
        (0.118, -0.075, 0.012),
        (0.126, -0.062, 0.012),
        (0.144, 0.014, 0.012),
    ]
    mesh = bpy.data.meshes.new("TapeRibbon")
    bm = bmesh.new()
    h = 0.0042
    vs_b = [bm.verts.new(deck_pt(p[0], p[1], p[2] - h)) for p in local_pts]
    vs_t = [bm.verts.new(deck_pt(p[0], p[1], p[2] + h)) for p in local_pts]
    for i in range(len(local_pts) - 1):
        bm.faces.new((vs_b[i], vs_b[i + 1], vs_t[i + 1], vs_t[i]))
    bmesh.ops.solidify(bm, geom=list(bm.faces), thickness=0.0005)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("TapeRibbon", mesh)
    obj.data.materials.append(mat)
    sc.link_obj(obj, col)
    return obj


def setup_studio(scene, exp: float, transparent: bool, samples: int):
    sc.setup_cycles_optix(scene, width=FULL_W, height=FULL_H, samples=samples, transparent=transparent, exposure=exp)
    sc.disable_caustics(scene, 3.0)
    sc.set_world_studio_gradient(scene, (0.06, 0.065, 0.08, 1.0), (0.30, 0.32, 0.38, 1.0), strength=1.08)
    rig = sc.setup_studio_rig(target=CAM_TARGET, scale=0.92, key_mult=1.35)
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
    layout = {
        "tileW": FULL_W, "tileH": FULL_H,
        "reelTileW": REEL_TILE_W, "reelTileH": REEL_TILE_H,
        "reelFrames": 8, "reelCols": 4,
        "reelCrop": crop,
        "keyLeds": [[round(v, 6) for v in sc.world_to_uv(scene, cam, p)] for p in btn_world],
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
        exp = 0.20 if theme in ("darkMetal", "charcoal") else (0.00 if theme == "whiteMonster" else 0.08)
        rig, cam = setup_studio(scene, exp, True, 88)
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

    for style in ("studer", "ampex"):
        scene, deck_col, reels_col, rib_col = build_deck("darkMetal")
        rig, _ = setup_studio(scene, 0.22, True, 72)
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

    for rname, rgb in (("ribbon_rust.png", (0.18, 0.07, 0.03)), ("ribbon_chrome.png", (0.06, 0.06, 0.08))):
        scene, deck_col, reels_col, rib_col = build_deck("darkMetal")
        rig, _ = setup_studio(scene, 0.18, True, 40)
        rig["ground"].hide_render = True
        sc.set_collection_holdout(deck_col, True)
        add_ribbon(rib_col, rgb)
        sc.render_to(scene, TMP_DIR / rname)
        print(f"  [tape] {rname}")


if __name__ == "__main__":
    mode = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "preview"
    if mode in ("full", "--batch", "batch"):
        run_full()
    else:
        run_preview()
