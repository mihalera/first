"""Generate 100% original CC0-1.0 high-resolution silkscreens, VU meter dials,
LCD screen, pitch fader scale, control button markings, and vintage tube labels
for MiBoX's original Blender 5.3.1 hardware masters.

Outputs into Assets/models/Cycles3D/_cc0_tex/ (later packed into .blend masters).
"""
from __future__ import annotations

import math
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

SCRIPT_DIR = Path(__file__).resolve().parent
OUT_DIR = SCRIPT_DIR / "_cc0_tex"


def font(size: int, bold: bool = False):
    candidates = (
        ["C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf"]
        if bold
        else ["C:/Windows/Fonts/segoeui.ttf", "C:/Windows/Fonts/arial.ttf"]
    )
    for p in candidates:
        if Path(p).exists():
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()


def mono(size: int, bold: bool = True):
    candidates = (
        ["C:/Windows/Fonts/consolab.ttf", "C:/Windows/Fonts/courbd.ttf"]
        if bold
        else ["C:/Windows/Fonts/consola.ttf", "C:/Windows/Fonts/cour.ttf"]
    )
    for p in candidates:
        if Path(p).exists():
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()


def make_tape_vu_dial() -> None:
    w, h = 512, 320
    im = Image.new("RGBA", (w, h), (222, 204, 166, 255))
    d = ImageDraw.Draw(im)

    # Subtle warm parchment gradient + edge vignette
    for y in range(h):
        t = y / max(1, h - 1)
        shade = int(228 - 28 * (t ** 1.6))
        d.line((0, y, w, y), fill=(shade, int(shade * 0.91), int(shade * 0.72), 255))
    d.rectangle((0, 0, w - 1, h - 1), outline=(92, 74, 48, 255), width=8)
    d.rectangle((10, 10, w - 11, h - 11), outline=(148, 126, 92, 255), width=2)

    cx, cy = w // 2, int(h * 1.12)
    r_arc = int(h * 0.84)
    # Black main scale arc (-52 deg to +18 deg) & red overload arc (+18 to +52 deg)
    bbox = (cx - r_arc, cy - r_arc, cx + r_arc, cy + r_arc)
    d.arc(bbox, start=230, end=290, fill=(28, 26, 24, 255), width=5)
    d.arc(bbox, start=290, end=316, fill=(186, 36, 30, 255), width=11)
    d.arc((cx - r_arc + 22, cy - r_arc + 22, cx + r_arc - 22, cy + r_arc - 22),
          start=232, end=314, fill=(64, 58, 48, 255), width=2)

    ticks = [
        (-44, "20", False), (-34, "10", False), (-24, "7", False),
        (-14, "5", False), (-4, "3", False), (8, "1", False),
        (20, "0", True), (32, "1", True), (44, "3", True),
    ]
    f_num = font(26, bold=True)
    for deg, lbl, is_red in ticks:
        rad = math.radians(deg - 90.0)
        x0 = cx + (r_arc - 4) * math.cos(rad)
        y0 = cy + (r_arc - 4) * math.sin(rad)
        x1 = cx + (r_arc + 22) * math.cos(rad)
        y1 = cy + (r_arc + 22) * math.sin(rad)
        col = (182, 32, 26, 255) if is_red else (26, 24, 22, 255)
        d.line((x0, y0, x1, y1), fill=col, width=4 if lbl in ("20", "0", "3") else 3)
        tx = cx + (r_arc + 48) * math.cos(rad)
        ty = cy + (r_arc + 48) * math.sin(rad)
        d.text((tx, ty), lbl, fill=col, font=f_num, anchor="mm")

    # Fine intermediate ticks
    for deg in range(-44, 45, 4):
        rad = math.radians(deg - 90.0)
        x0 = cx + (r_arc - 2) * math.cos(rad)
        y0 = cy + (r_arc - 2) * math.sin(rad)
        x1 = cx + (r_arc + 10) * math.cos(rad)
        y1 = cy + (r_arc + 10) * math.sin(rad)
        col = (176, 36, 30, 255) if deg > 20 else (48, 42, 36, 255)
        d.line((x0, y0, x1, y1), fill=col, width=2)

    d.text((cx, int(h * 0.56)), "VU", fill=(32, 28, 22, 255), font=font(56, bold=True), anchor="mm")
    d.text((cx, int(h * 0.78)), "MIBOX  dB", fill=(92, 74, 52, 255), font=font(20, bold=True), anchor="mm")
    # Soft warm incandescent lamp pools from top-left/top-right & subtle outer edge shading
    im_np = im.load()
    for py in range(h):
        ny = py / max(1, h - 1)
        for px in range(w):
            nx = px / max(1, w - 1)
            d1 = (nx - 0.22) ** 2 + (ny - 0.14) ** 2
            d2 = (nx - 0.78) ** 2 + (ny - 0.14) ** 2
            lamp = 16.0 * (math.exp(-d1 * 4.5) + math.exp(-d2 * 4.5))
            vig = 18.0 * ((nx - 0.5) ** 2 + (ny - 0.45) ** 2)
            r0, g0, b0, a0 = im_np[px, py]
            im_np[px, py] = (
                max(0, min(255, int(r0 + lamp - vig))),
                max(0, min(255, int(g0 + lamp * 0.85 - vig * 1.05))),
                max(0, min(255, int(b0 + lamp * 0.45 - vig * 1.25))),
                a0,
            )

    im.save(OUT_DIR / "tape_vu_dial.png")


def make_tape_head_lbl() -> None:
    """3x-supersampled engraved ERASE / REC / PLAY headblock strip."""
    S = 3
    w, h = 1024 * S, 96 * S
    im = Image.new("RGBA", (w, h), (18, 20, 24, 0))
    d = ImageDraw.Draw(im)
    f_lbl = font(42 * S, bold=True)
    # Match exact head spacing (-0.032, 0.0, +0.032) over 0.096 m strip width!
    # Deep engraved dark ink matching MIBOX STUDIO MD-4 badge (high contrast on brass/chrome!)
    for hx_m, txt, col in (
        (-0.032, "ERASE", (32, 24, 14, 255)),
        (0.0,    "REC",   (168, 28, 22, 255)),
        (0.032,  "PLAY",  (32, 24, 14, 255)),
    ):
        px = int((0.5 + hx_m / 0.096) * w)
        d.text((px, h // 2), txt, fill=col, font=f_lbl, anchor="mm")
    im = im.resize((1024, 96), Image.Resampling.LANCZOS)
    im.save(OUT_DIR / "tape_head_lbl.png")


def make_tape_lcd() -> None:
    w, h = 512, 192
    im = Image.new("RGBA", (w, h), (38, 86, 34, 255))
    d = ImageDraw.Draw(im)
    # Soft backlit center gradient + crisp recessed border
    for y in range(h):
        for_t = abs((y / h) - 0.5) * 2.0
        g = int(148 - 32 * for_t)
        r = int(68 - 16 * for_t)
        b = int(42 - 12 * for_t)
        d.line((0, y, w, y), fill=(r, g, b, 255))
    # Subtle dot-matrix grid
    for x in range(0, w, 6):
        d.line((x, 0, x, h), fill=(26, 62, 22, 42), width=1)
    for y in range(0, h, 6):
        d.line((0, y, w, y), fill=(26, 62, 22, 42), width=1)
    d.rectangle((0, 0, w - 1, h - 1), outline=(22, 36, 18, 255), width=10)
    d.text((28, 54), "MIBOX  15 IPS", fill=(18, 36, 14, 255), font=mono(38, bold=True), anchor="lm")
    d.text((28, 128), "01:24:08  2-TRK  NAB", fill=(20, 42, 16, 255), font=mono(30, bold=True), anchor="lm")
    im.save(OUT_DIR / "tape_lcd.png")


def make_tape_counter() -> None:
    """Classic red 7-segment LED tape index counter readout (`0142`)."""
    w, h = 512, 160
    im = Image.new("RGBA", (w, h), (16, 8, 8, 255))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, w - 1, h - 1), outline=(42, 24, 24, 255), width=8)
    # Subtle ghosted dim background segments + glowing red `0142`
    f_seg = mono(108, bold=True)
    d.text((w // 2, h // 2 + 4), "8888", fill=(48, 12, 12, 255), font=f_seg, anchor="mm")
    d.text((w // 2, h // 2 + 4), "0142", fill=(255, 58, 34, 255), font=f_seg, anchor="mm")
    im.save(OUT_DIR / "tape_counter.png")


def make_amp_badge() -> None:
    """Engraved antique-brass transformer serial nameplate."""
    w, h = 512, 192
    im = Image.new("RGBA", (w, h), (186, 144, 62, 255))
    d = ImageDraw.Draw(im)
    for y in range(0, h, 2):
        dl = (y * 11) % 7 - 3
        d.line((0, y, w, y), fill=(max(0, min(255, 186 + dl)), max(0, min(255, 144 + dl)), max(0, min(255, 62 + dl)), 255))
    d.rectangle((12, 12, w - 13, h - 13), outline=(38, 28, 14, 255), width=6)
    d.rectangle((22, 22, w - 23, h - 23), outline=(72, 54, 26, 255), width=2)
    # Corner rivet dots
    for rx, ry in ((34, 34), (w - 34, 34), (34, h - 34), (w - 34, h - 34)):
        d.ellipse((rx - 8, ry - 8, rx + 8, ry + 8), fill=(52, 38, 18, 255))
    d.text((w // 2, 68), "MIBOX  AUDIO  OPT-18", fill=(28, 20, 10, 255), font=font(30, bold=True), anchor="mm")
    d.line((76, 102, w - 76, 102), fill=(38, 28, 14, 255), width=3)
    d.text((w // 2, 134), "CLASS-A  •  S/N 0428", fill=(42, 30, 14, 255), font=mono(26, bold=True), anchor="mm")
    im.save(OUT_DIR / "amp_badge.png")


def make_tape_badge() -> None:
    """Engraved brass headblock bridge nameplate for Tape MD-4."""
    w, h = 512, 192
    im = Image.new("RGBA", (w, h), (192, 152, 68, 255))
    d = ImageDraw.Draw(im)
    for y in range(0, h, 2):
        dl = (y * 11) % 7 - 3
        d.line((0, y, w, y), fill=(max(0, min(255, 192 + dl)), max(0, min(255, 152 + dl)), max(0, min(255, 68 + dl)), 255))
    d.rectangle((12, 12, w - 13, h - 13), outline=(38, 28, 14, 255), width=6)
    d.rectangle((22, 22, w - 23, h - 23), outline=(72, 54, 26, 255), width=2)
    for rx, ry in ((34, 34), (w - 34, 34), (34, h - 34), (w - 34, h - 34)):
        d.ellipse((rx - 8, ry - 8, rx + 8, ry + 8), fill=(52, 38, 18, 255))
    d.text((w // 2, 68), "MIBOX  STUDIO  MD-4", fill=(28, 20, 10, 255), font=font(30, bold=True), anchor="mm")
    d.line((76, 102, w - 76, 102), fill=(38, 28, 14, 255), width=3)
    d.text((w // 2, 134), "15 / 30 IPS  •  MASTER", fill=(42, 30, 14, 255), font=mono(24, bold=True), anchor="mm")
    im.save(OUT_DIR / "tape_badge.png")


def make_tape_front_panels() -> None:
    # Exact 3D apron plane: 0.338 x 0.050 (ar=6.76) -> 3x supersampled & LANCZOS to 2048 x 304
    S = 3
    PW, PH, IW, IH = 0.338, 0.050, 2048 * S, 304 * S
    px_per_m = IW / PW
    for variant, bg, ink, acc, sub in (
        ("tape_front_dark.png",  (24, 26, 32, 255),    (226, 230, 236, 255), (218, 86, 56, 255), (146, 152, 164, 255)),
        ("tape_front_light.png", (166, 160, 148, 255), (10, 12, 16, 255),    (146, 28, 18, 255), (38, 36, 32, 255)),
    ):
        im = Image.new("RGBA", (IW, IH), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, IH, 2 * S):
            delta = ((y // S) * 17) % 7 - 3
            c = tuple(max(0, min(255, bg[k] + delta)) for k in range(3)) + (255,)
            d.line((0, y, IW, y), fill=c, width=S)
        d.rectangle((16 * S, 8 * S, IW - 16 * S, IH - 6 * S), outline=sub, width=2 * S)

        # Clean symmetrical studio dial ticks around raised KnobSkirt (-0.006 + i*0.042, -0.0117)
        r_in = 0.0108 * px_per_m
        r_out = 0.0132 * px_per_m
        for i in range(4):
            kx_m = -0.006 + i * 0.042
            kx, ky = _plane_px(PW, PH, IW, IH, kx_m, -0.0117)
            for deg in (-130, -108, -86, -64, 64, 86, 108, 130):
                rad = math.radians(deg - 90.0)
                d.line((kx + r_in * math.cos(rad), ky + r_in * math.sin(rad),
                        kx + r_out * math.cos(rad), ky + r_out * math.sin(rad)),
                       fill=acc if deg >= 108 else ink, width=2 * S)
            d.text((kx + 0.0175 * px_per_m, IH - 24 * S), f"CH{i + 1}", fill=sub, font=font(18 * S, bold=True), anchor="mm")

        # Transport key legends strictly centered below each button well (-0.146.. -0.066)
        for i, lbl in enumerate(("REW", "FF", "PLAY", "STOP", "REC")):
            bx, _ = _plane_px(PW, PH, IW, IH, -0.146 + i * 0.020, -0.013)
            d.text((bx, IH - 24 * S), lbl, fill=acc if lbl == "STOP" else ink, font=font(18 * S, bold=True), anchor="mm")

        # Compact deck legend cleanly above the two center toggles
        tx, _ = _plane_px(PW, PH, IW, IH, -0.043, 0.010)
        d.text((tx, 26 * S), "MD-4", fill=sub, font=font(19 * S, bold=True), anchor="mm")
        im = im.resize((2048, 304), Image.Resampling.LANCZOS)
        im.save(OUT_DIR / variant)


def make_vinyl_textures() -> None:
    S = 3
    # 1. Pitch scale graphic (3x supersampled, high-contrast for both dark & light decks!)
    for fname, ink, accent in (("vinyl_pitch_scale.png",      (242, 244, 248, 255), (255, 88, 62, 255)),
                               ("vinyl_pitch_scale_dark.png", (18, 20, 24, 255),    (184, 38, 28, 255))):
        w, h = 512 * S, 1024 * S
        im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        f_lg = font(44 * S, bold=True)
        f_sm = font(34 * S, bold=True)
        cx = w // 2
        d.text((cx, 56 * S), "PITCH  %", fill=ink, font=f_lg, anchor="mm")
        d.text((cx, 964 * S), "QUARTZ LOCK", fill=ink, font=f_sm, anchor="mm")
        for i in range(-8, 9):
            y = int((150 + (i + 8) * 44.0) * S)
            ln = (96 if i in (-8, 0, 8) else (68 if i % 2 == 0 else 44)) * S
            wth = (10 if i == 0 else (6 if i % 2 == 0 else 4)) * S
            col = accent if i == 0 else ink
            d.line((cx - 72 * S - ln, y, cx - 72 * S, y), fill=col, width=wth)
            d.line((cx + 72 * S, y, cx + 72 * S + ln, y), fill=col, width=wth)
            if i in (-8, -4, 0, 4, 8):
                txt = f"{i:+d}" if i != 0 else "0"
                d.text((cx + 190 * S, y), txt, fill=col, font=f_sm, anchor="lm")
        im.resize((512, 1024), Image.Resampling.LANCZOS).save(OUT_DIR / fname)

    # 2. Start/Stop button cap (3x supersampled)
    im2 = Image.new("RGBA", (256 * S, 256 * S), (20, 22, 26, 255))
    d2 = ImageDraw.Draw(im2)
    d2.rectangle((10 * S, 10 * S, 246 * S, 246 * S), outline=(108, 114, 126, 255), width=4 * S)
    d2.text((128 * S, 128 * S), "START\nSTOP", fill=(242, 244, 248, 255), font=font(44 * S, bold=True), anchor="mm", align="center")
    im2.resize((256, 256), Image.Resampling.LANCZOS).save(OUT_DIR / "vinyl_start_btn.png")

    # 3. Individual 33 / 45 / 78 speed button caps (3x supersampled)
    for lbl in ("33", "45", "78"):
        ib = Image.new("RGBA", (192 * S, 192 * S), (20, 22, 26, 255))
        db = ImageDraw.Draw(ib)
        db.rectangle((10 * S, 10 * S, 182 * S, 182 * S), outline=(116, 122, 134, 255), width=4 * S)
        db.text((96 * S, 96 * S), lbl, fill=(244, 246, 250, 255), font=font(76 * S, bold=True), anchor="mm")
        ib.resize((192, 192), Image.Resampling.LANCZOS).save(OUT_DIR / f"vinyl_speed_{lbl}.png")

    # 4. Power rotary top cap (3x supersampled)
    im4 = Image.new("RGBA", (256 * S, 256 * S), (20, 22, 26, 255))
    d4 = ImageDraw.Draw(im4)
    d4.ellipse((16 * S, 16 * S, 240 * S, 240 * S), outline=(224, 228, 234, 255), width=4 * S)
    for deg in range(0, 360, 45):
        r = math.radians(deg)
        d4.line((128 * S + 86 * S * math.cos(r), 128 * S + 86 * S * math.sin(r),
                 128 * S + 108 * S * math.cos(r), 128 * S + 108 * S * math.sin(r)),
                fill=(238, 240, 244, 255), width=4 * S)
    d4.text((128 * S, 128 * S), "OFF·ON", fill=(238, 240, 244, 255), font=font(30 * S, bold=True), anchor="mm")
    im4.resize((256, 256), Image.Resampling.LANCZOS).save(OUT_DIR / "vinyl_power_dial.png")

    # 5. Counterweight tracking-force scale band (`0 .. 3.0 g`)
    ww, wh = 1024 * 2, 160 * 2
    iw = Image.new("RGBA", (ww, wh), (20, 22, 26, 255))
    dw = ImageDraw.Draw(iw)
    f_w = mono(44 * 2, bold=True)
    # 30 fine subdivisions around full circumference (0.0 .. 3.0 g by 0.1)
    for step in range(30):
        px = int((step + 0.5) / 30.0 * ww)
        is_major = (step % 5 == 0)
        is_int = (step % 10 == 0)
        tick_h = (52 if is_major else 28) * 2
        dw.line((px, wh - 10, px, wh - tick_h), fill=(242, 244, 248, 255), width=(6 if is_major else 3) * 2)
        if is_major:
            val = (step // 5) * 0.5
            lbl = f"{int(val)}" if is_int else f"{val:.1f}"
            dw.text((px, 52 * 2), lbl, fill=(242, 244, 248, 255), font=f_w, anchor="mm")
    iw.resize((1024, 160), Image.Resampling.LANCZOS).save(OUT_DIR / "vinyl_weight_scale.png")

    # 6. Anti-skate graduated radial dial face (`0 · 1 · 2 · 3`, bold crisp engraving!)
    asz = 512 * 2
    ia = Image.new("RGBA", (asz, asz), (0, 0, 0, 0))
    da = ImageDraw.Draw(ia)
    ca = asz // 2
    da.ellipse((24, 24, asz - 24, asz - 24), outline=(14, 10, 6, 255), width=12)
    for step in range(13):
        deg = -135 + step * 22.5
        rad = math.radians(deg - 90.0)
        is_maj = (step % 4 == 0)
        r0 = int(asz * (0.35 if is_maj else 0.39))
        r1 = int(asz * 0.46)
        da.line((ca + r0 * math.cos(rad), ca + r0 * math.sin(rad),
                 ca + r1 * math.cos(rad), ca + r1 * math.sin(rad)),
                fill=(12, 8, 4, 255), width=16 if is_maj else 8)
        if is_maj:
            rt = int(asz * 0.25)
            da.text((ca + rt * math.cos(rad), ca + rt * math.sin(rad)),
                    str(step // 4), fill=(12, 8, 4, 255), font=font(88, bold=True), anchor="mm")
    ia.resize((512, 512), Image.Resampling.LANCZOS).save(OUT_DIR / "vinyl_antiskate_dial.png")

    # 7. Brushed plinth silkscreen nameplate (`MiBoX TT-120 · QUARTZ DIRECT DRIVE`)
    bw, bh = 1024 * 2, 224 * 2
    ibd = Image.new("RGBA", (bw, bh), (20, 22, 26, 255))
    dbd = ImageDraw.Draw(ibd)
    for y in range(0, bh, 4):
        dl = ((y // 2) * 13) % 7 - 3
        dbd.line((0, y, bw, y), fill=(max(0, min(255, 22 + dl)), max(0, min(255, 24 + dl)), max(0, min(255, 28 + dl)), 255), width=2)
    dbd.rectangle((14, 14, bw - 15, bh - 15), outline=(168, 174, 186, 255), width=8)
    dbd.text((bw // 2, int(bh * 0.39)), "MiBoX   TT-120", fill=(240, 242, 246, 255), font=font(96, bold=True), anchor="mm")
    dbd.text((bw // 2, int(bh * 0.74)), "QUARTZ  DIRECT  DRIVE", fill=(182, 188, 198, 255), font=mono(50, bold=True), anchor="mm")
    ibd.resize((1024, 224), Image.Resampling.LANCZOS).save(OUT_DIR / "vinyl_plinth_badge.png")


def make_valve_textures() -> None:
    # 1. Warm amber round analog VU meter dial (high-contrast ticks so AgX stays crisp)
    sz = 512
    im = Image.new("RGBA", (sz, sz), (218, 166, 98, 255))
    d = ImageDraw.Draw(im)
    c = sz // 2
    for r in range(c, 0, -2):
        t = r / c
        rr = int(236 - 78 * (t ** 1.55))
        gg = int(188 - 88 * (t ** 1.55))
        bb = int(124 - 82 * (t ** 1.55))
        d.ellipse((c - r, c - r, c + r, c + r), fill=(rr, gg, bb, 255))
    d.ellipse((8, 8, sz - 8, sz - 8), outline=(56, 40, 22, 255), width=10)

    cy = int(sz * 0.86)
    ra = int(sz * 0.54)
    d.arc((c - ra, cy - ra, c + ra, cy + ra), start=224, end=288, fill=(18, 14, 10, 255), width=9)
    d.arc((c - ra, cy - ra, c + ra, cy + ra), start=288, end=316, fill=(176, 22, 18, 255), width=15)
    for deg, lbl, is_red in ((-42, "-20", False), (-28, "-10", False), (-14, "-5", False), (0, "0", True), (18, "+3", True)):
        rad = math.radians(deg - 90.0)
        d.line((c + (ra - 8) * math.cos(rad), cy + (ra - 8) * math.sin(rad),
                c + (ra + 28) * math.cos(rad), cy + (ra + 28) * math.sin(rad)),
               fill=(176, 22, 18, 255) if is_red else (16, 12, 10, 255), width=7)
        d.text((c + (ra + 62) * math.cos(rad), cy + (ra + 62) * math.sin(rad)),
               lbl, fill=(176, 22, 18, 255) if is_red else (16, 12, 10, 255), font=font(30, bold=True), anchor="mm")
    d.text((c, int(sz * 0.62)), "VU", fill=(20, 14, 10, 255), font=font(64, bold=True), anchor="mm")
    im.save(OUT_DIR / "amp_vu_dial.png")

    # 2. Front faceplate engraved legends — exact 3D plane 0.338 x 0.052 (ar=6.50) -> 2048 x 316
    PW, PH, IW, IH = 0.338, 0.052, 2048, 316
    for variant, bg, ink, acc in (
        ("amp_front_dark.png",  (148, 152, 160, 255), (14, 16, 20, 255), (118, 76, 18, 255)),
        ("amp_front_light.png", (168, 162, 150, 255), (10, 10, 14, 255), (104, 66, 14, 255)),
    ):
        im = Image.new("RGBA", (IW, IH), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, IH, 2):
            dl = (y * 13) % 7 - 3
            d.line((0, y, IW, y), fill=tuple(max(0, min(255, bg[k] + dl)) for k in range(3)) + (255,), width=1)
        d.rectangle((20, 12, IW - 20, IH - 12), outline=ink, width=4)
        px_pw, _ = _plane_px(PW, PH, IW, IH, -0.146, 0.0)
        px_tg, _ = _plane_px(PW, PH, IW, IH, -0.116, 0.0)
        px_lg, _ = _plane_px(PW, PH, IW, IH, -0.072, 0.0)
        px_vl, _ = _plane_px(PW, PH, IW, IH, 0.036, 0.0)
        px_vr, _ = _plane_px(PW, PH, IW, IH, 0.132, 0.0)
        d.text((px_pw, 40), "POWER", fill=ink, font=font(26, bold=True), anchor="mm")
        d.text((px_tg, 40), "ON", fill=ink, font=font(24, bold=True), anchor="mm")
        d.text((px_tg, IH - 36), "OFF", fill=ink, font=font(24, bold=True), anchor="mm")
        d.text((px_lg, IH // 2), "MIBOX\nCLASS-A", fill=acc, font=font(32, bold=True), anchor="mm", align="center")
        d.text((px_vl, 38), "VOL  LEFT", fill=ink, font=font(24, bold=True), anchor="mm")
        d.text((px_vr, 38), "VOL  RIGHT", fill=ink, font=font(24, bold=True), anchor="mm")
        im.save(OUT_DIR / variant)

    # 3. Vintage tube silkscreen label bands
    specs = [
        ("tube_band_300b.png",  (18, 16, 14, 255),  (228, 186, 84, 255),  "MIBOX AUDIO", "300B  TRIODE"),
        ("tube_band_6l6.png",   (86, 42, 22, 255),  (238, 222, 182, 255), "MIBOX POWER", "6L6-GC"),
        ("tube_band_6sn7.png",  (78, 38, 20, 255),  (242, 232, 212, 255), "MIBOX GT",    "6SN7-GTA"),
        ("tube_band_12ax7.png", (0, 0, 0, 0),       (218, 46, 36, 255),   "MIBOX",       "12AX7 / ECC83"),
        ("tube_band_2a3.png",   (72, 34, 18, 255),  (224, 188, 96, 255),  "MIBOX",       "2A3  DIRECT"),
    ]
    for fn, bg, fg, top, bot in specs:
        w, h = 1024, 256
        im = Image.new("RGBA", (w, h), bg)
        d = ImageDraw.Draw(im)
        for ox in (256, 768):
            d.text((ox, 88), top, fill=fg, font=font(36, bold=True), anchor="mm")
            d.line((ox - 130, 128, ox + 130, 128), fill=fg, width=4)
            d.text((ox, 174), bot, fill=fg, font=font(46, bold=True), anchor="mm")
        im.save(OUT_DIR / fn)


def _plane_px(pw: float, ph: float, iw: int, ih: int, x: float, dz: float) -> tuple[float, float]:
    """Exact UV mapping from 3D faceplate meters (x right, dz up from center) to Pillow px."""
    return ((0.5 + x / pw) * iw, (0.5 - dz / ph) * ih)


def make_extra_hardware_textures() -> None:
    """Original CC0-1.0 2048px silkscreens & brass badges matched EXACTLY to each
    3D faceplate's aspect ratio and control coordinates (zero skew/clipping)."""
    # 1. Preamp 1073-style faceplate: 3D plane 0.266 x 0.072 (3x supersampled -> 2048 x 554)
    S = 3
    PW, PH, IW, IH = 0.266, 0.072, 2048 * S, 554 * S
    px_per_m = IW / PW
    for fn, bg, ink, acc in (
        ("preamp_face_dark.png",  (24, 32, 42, 255),    (238, 242, 248, 255), (214, 54, 44, 255)),
        ("preamp_face_light.png", (166, 160, 148, 255), (8, 10, 14, 255),     (128, 18, 14, 255)),
    ):
        im = Image.new("RGBA", (IW, IH), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, IH, 2 * S):
            dl = ((y // S) * 13) % 7 - 3
            d.line((0, y, IW, y), fill=tuple(max(0, min(255, bg[k] + dl)) for k in range(3)) + (255,), width=S)
        # Border cleanly INSIDE outer corner mounting washers (washers at x=38.5px, r=31px -> x=86px clear!)
        d.rectangle((86 * S, 18 * S, IW - 86 * S, IH - 16 * S), outline=ink, width=4 * S)
        d.text((IW // 2, 44 * S), "MIBOX  1073  CLASS-A  PREAMP", fill=ink, font=font(34 * S, bold=True), anchor="mm")

        # Stepped Neve gain ticks + dB numerals (20..80) concentric around Gain knob (-0.048, -0.002)
        gx, gy = _plane_px(PW, PH, IW, IH, -0.048, -0.002)
        r_in = 0.0218 * px_per_m
        r_out = 0.0252 * px_per_m
        r_num = 0.0294 * px_per_m
        gain_vals = (20, 25, 30, 35, 40, 45, 50, 55, 60, 70, 80)
        for i, val in enumerate(gain_vals):
            deg = -135 + i * 27
            rad = math.radians(deg - 90.0)
            is_maj = (i % 2 == 0)
            d.line((gx + r_in * math.cos(rad), gy + r_in * math.sin(rad),
                    gx + r_out * math.cos(rad), gy + r_out * math.sin(rad)),
                   fill=acc if val >= 60 else ink, width=(6 if is_maj else 4) * S)
            if is_maj:
                nx = gx + r_num * math.cos(rad)
                ny = gy + r_num * math.sin(rad)
                d.text((nx, ny), str(val), fill=acc if val >= 60 else ink, font=font(20 * S, bold=True), anchor="mm")
        d.text((gx, IH - 38 * S), "GAIN  dB", fill=ink, font=font(27 * S, bold=True), anchor="mm")

        # XLR legend centered cleanly under (-0.102, -0.002)
        xx, _ = _plane_px(PW, PH, IW, IH, -0.102, -0.002)
        d.text((xx, IH - 38 * S), "MIC  IN", fill=ink, font=font(27 * S, bold=True), anchor="mm")

        # Toggle legends centered cleanly above each toggle (0.002, 0.024, 0.046) at dz=-0.001
        for tx_m, lbl in ((0.002, "48V"), (0.024, "Ø"), (0.046, "PAD")):
            tx, _ = _plane_px(PW, PH, IW, IH, tx_m, -0.001)
            d.text((tx, 138 * S), lbl, fill=ink, font=font(32 * S, bold=True), anchor="mm")
        # Thin studio bracket joining 3 LEDs above MIC / LINE legend
        lx0, _ = _plane_px(PW, PH, IW, IH, 0.002, -0.001)
        lx1, _ = _plane_px(PW, PH, IW, IH, 0.046, -0.001)
        mcx, _ = _plane_px(PW, PH, IW, IH, 0.024, -0.001)
        d.line((lx0, IH - 64 * S, lx1, IH - 64 * S), fill=ink, width=2 * S)
        d.text((mcx, IH - 38 * S), "MIC / LINE", fill=ink, font=font(26 * S, bold=True), anchor="mm")

        # VU legend centered cleanly beneath (0.092, -0.001)
        vx, _ = _plane_px(PW, PH, IW, IH, 0.092, -0.001)
        d.text((vx, IH - 38 * S), "VU  OUT", fill=ink, font=font(26 * S, bold=True), anchor="mm")
        im.resize((2048, 554), Image.Resampling.LANCZOS).save(OUT_DIR / fn)

    # 1b. Neutrik XLR female insert markings (`1 · 2 · 3`) + `PUSH` latch legend
    ix = Image.new("RGBA", (512, 512), (16, 18, 22, 255))
    di = ImageDraw.Draw(ix)
    f_pin = font(48, bold=True)
    di.text((168, 92),  "2", fill=(216, 220, 228, 255), font=f_pin, anchor="mm")
    di.text((344, 92),  "1", fill=(216, 220, 228, 255), font=f_pin, anchor="mm")
    di.text((256, 424), "3", fill=(216, 220, 228, 255), font=f_pin, anchor="mm")
    ix.save(OUT_DIR / "preamp_xlr_insert.png")

    ip = Image.new("RGBA", (256, 96), (192, 196, 204, 255))
    dp = ImageDraw.Draw(ip)
    dp.text((128, 48), "PUSH", fill=(24, 26, 32, 255), font=font(44, bold=True), anchor="mm")
    ip.save(OUT_DIR / "preamp_xlr_push.png")

    # 2. DI Box angled top silkscreen (2x supersampled, high-contrast light ink, rear arrow & transformer schematic!)
    SD = 2
    for fn, bg, ink, acc in (
        ("dibox_top_dark.png",  (18, 22, 30, 255),    (242, 246, 250, 255), (228, 168, 56, 255)),
        ("dibox_top_light.png", (148, 144, 134, 255), (6, 8, 10, 255),      (88, 38, 4, 255)),
    ):
        w, h = 1024 * SD, 768 * SD
        im = Image.new("RGBA", (w, h), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, h, 3 * SD):
            dl = ((y // SD) * 11) % 5 - 2
            d.line((0, y, w, y), fill=tuple(max(0, min(255, bg[k] + dl)) for k in range(3)) + (255,), width=SD)
        d.rectangle((36 * SD, 36 * SD, w - 36 * SD, h - 36 * SD), outline=acc, width=7 * SD)
        d.rectangle((48 * SD, 48 * SD, w - 48 * SD, h - 48 * SD), outline=ink, width=2 * SD)
        d.text((w // 2, 114 * SD), "MIBOX  RN-DI", fill=ink, font=font(76 * SD, bold=True), anchor="mm")
        d.text((w // 2, 188 * SD), "ACTIVE TRANSFORMER DIRECT BOX", fill=acc, font=font(30 * SD, bold=True), anchor="mm")
        d.line((116 * SD, 234 * SD, w - 116 * SD, 234 * SD), fill=ink, width=4 * SD)

        # Mini audio transformer vector schematic in open center area between LEDs
        sx, sy = w // 2, 382 * SD
        for side_x in (-1, 1):
            cx_c = sx + side_x * 24 * SD
            for ci in range(3):
                cy_c = sy + (ci - 1) * 20 * SD
                d.arc((cx_c - 12 * SD, cy_c - 10 * SD, cx_c + 12 * SD, cy_c + 10 * SD),
                      start=270 if side_x < 0 else 90, end=90 if side_x < 0 else 270,
                      fill=acc, width=4 * SD)
            # Leads outward
            d.line((sx + side_x * 24 * SD, sy - 30 * SD, sx + side_x * 64 * SD, sy - 30 * SD), fill=ink, width=3 * SD)
            d.line((sx + side_x * 24 * SD, sy + 30 * SD, sx + side_x * 64 * SD, sy + 30 * SD), fill=ink, width=3 * SD)
        d.line((sx - 6 * SD, sy - 34 * SD, sx - 6 * SD, sy + 34 * SD), fill=ink, width=4 * SD)
        d.line((sx + 6 * SD, sy - 34 * SD, sx + 6 * SD, sy + 34 * SD), fill=ink, width=4 * SD)
        d.text((sx, sy + 56 * SD), "1:1  PERMALLOY", fill=acc, font=mono(18 * SD, bold=True), anchor="mm")

        # Labels cleanly BELOW top LEDs (+0.0135 m -> ~314 px!) & clear of GND LIFT toggle
        d.text((280 * SD, 412 * SD), "48V PHANTOM", fill=ink, font=font(30 * SD, bold=True), anchor="mm")
        d.text((740 * SD, 412 * SD), "GND LIFT", fill=ink, font=font(30 * SD, bold=True), anchor="mm")
        d.text((836 * SD, 466 * SD), "LIFT", fill=acc, font=mono(18 * SD, bold=True), anchor="lm")
        d.text((836 * SD, 514 * SD), "GND", fill=ink, font=mono(18 * SD, bold=True), anchor="lm")
        d.text((w // 2, 578 * SD), "↑  XLR  BALANCED  OUT  ↑", fill=ink, font=font(28 * SD, bold=True), anchor="mm")
        # Bottom top-plate legends aligned EXACTLY to 3D front controls (-0.068, 0.000, +0.066 over 0.212 m!)
        in_x, _  = _plane_px(0.212, 0.150, w, h, -0.068, 0.0)
        th_x, _  = _plane_px(0.212, 0.150, w, h,  0.000, 0.0)
        pd_x, _  = _plane_px(0.212, 0.150, w, h,  0.066, 0.0)
        d.text((in_x, 666 * SD), "IN  1/4\"", fill=ink, font=font(34 * SD, bold=True), anchor="mm")
        d.text((th_x, 666 * SD), "THRU", fill=ink, font=font(34 * SD, bold=True), anchor="mm")
        d.text((pd_x, 666 * SD), "PAD -15dB", fill=acc, font=font(31 * SD, bold=True), anchor="mm")
        im.resize((1024, 768), Image.Resampling.LANCZOS).save(OUT_DIR / fn)

    # 2b. DI Box front recessed plate: 3D plane 0.200 x 0.048 (2x supersampled -> 2048 x 492)
    SF = 2
    PW, PH, IW, IH = 0.200, 0.048, 2048 * SF, 492 * SF
    im = Image.new("RGBA", (IW, IH), (20, 22, 28, 255))
    d = ImageDraw.Draw(im)
    d.rectangle((22 * SF, 20 * SF, IW - 22 * SF, IH - 20 * SF), outline=(104, 110, 124, 255), width=5 * SF)
    for xm, lbl, col in ((-0.068, "INPUT", (240, 244, 250, 255)),
                         (0.0,    "THRU",  (240, 244, 250, 255)),
                         (0.066,  "PAD",   (232, 172, 62, 255))):
        px, _ = _plane_px(PW, PH, IW, IH, xm, 0.0)
        d.text((px, IH - 56 * SF), lbl, fill=col, font=font(44 * SF, bold=True), anchor="mm")
    ppx, _ = _plane_px(PW, PH, IW, IH, 0.066, 0.0)
    d.text((ppx, 68 * SF), "-15 dB", fill=(232, 172, 62, 255), font=mono(32 * SF, bold=True), anchor="mm")
    im.resize((2048, 492), Image.Resampling.LANCZOS).save(OUT_DIR / "dibox_front.png")

    # 3. Transformer brass nameplate
    w, h = 512, 192
    im = Image.new("RGBA", (w, h), (186, 146, 62, 255))
    d = ImageDraw.Draw(im)
    for y in range(0, h, 2):
        dl = (y * 17) % 7 - 3
        d.line((0, y, w, y), fill=(max(0, min(255, 186 + dl)), max(0, min(255, 146 + dl)), max(0, min(255, 62 + dl)), 255))
    d.rectangle((12, 12, w - 13, h - 13), outline=(36, 26, 12, 255), width=6)
    for rx, ry in ((34, 34), (w - 34, 34), (34, h - 34), (w - 34, h - 34)):
        d.ellipse((rx - 8, ry - 8, rx + 8, ry + 8), fill=(50, 36, 16, 255))
    d.text((w // 2, 68), "MIBOX  IRON  CORE", fill=(28, 18, 8, 255), font=font(32, bold=True), anchor="mm")
    d.line((72, 102, w - 72, 102), fill=(36, 26, 12, 255), width=3)
    d.text((w // 2, 136), "PERMALLOY  /  STEEL", fill=(42, 28, 12, 255), font=mono(24, bold=True), anchor="mm")
    im.save(OUT_DIR / "xfmr_badge.png")

    # 3b. Transformer front faceplate: 3D plane 0.296 x 0.050 (ar=5.920) -> 2048 x 346
    # PERFECTLY matched aspect ratio & exact 3D control coordinates!
    PW, PH, IW, IH = 0.296, 0.050, 2048, 346
    px_per_m = IW / PW
    for fn, bg, ink, acc in (
        ("xfmr_face_dark.png",  (20, 22, 27, 255),    (234, 238, 244, 255), (218, 158, 56, 255)),
        ("xfmr_face_light.png", (164, 158, 146, 255), (8, 8, 12, 255),      (104, 58, 10, 255)),
    ):
        im = Image.new("RGBA", (IW, IH), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, IH, 2):
            dl = (y * 11) % 5 - 2
            d.line((0, y, IW, y), fill=tuple(max(0, min(255, bg[k] + dl)) for k in range(3)) + (255,), width=1)
        d.rectangle((22, 16, IW - 22, IH - 16), outline=acc, width=5)
        d.text((IW // 2, 40), "DUAL  IRON  LINE  TRANSFORMER", fill=ink, font=font(24, bold=True), anchor="mm")

        # Exact concentric circular tick arcs around knobs (-0.034, -0.002) & (+0.034, -0.002)
        # Generous gap between ALL ticks and BOTH header text above & label below!
        r_in = 0.0144 * px_per_m
        r_out = 0.0168 * px_per_m
        for xm, lbl in ((-0.034, "PERM"), (0.034, "STEEL")):
            kx, ky = _plane_px(PW, PH, IW, IH, xm, -0.002)
            for i in range(9):
                deg = -132 + i * 33
                rad = math.radians(deg - 90.0)
                d.line((kx + r_in * math.cos(rad), ky + r_in * math.sin(rad),
                        kx + r_out * math.cos(rad), ky + r_out * math.sin(rad)),
                       fill=acc if i >= 6 else ink, width=5 if i % 2 == 0 else 3)
            d.text((kx, IH - 38), lbl, fill=ink, font=font(24, bold=True), anchor="mm")

        # VU labels centered cleanly in wide clear space beside/under smaller VU meters (-0.100, +0.003) & (+0.100, +0.003)
        for xm, lbl in ((-0.100, "CH L  VU"), (0.100, "CH R  VU")):
            vx, _ = _plane_px(PW, PH, IW, IH, xm, 0.003)
            d.text((vx, IH - 38), lbl, fill=acc, font=font(26, bold=True), anchor="mm")
        im.save(OUT_DIR / fn)

    # 4. Transistor Class-A discrete faceplate: 3D plane 0.294 x 0.054 (3x supersampled -> 2048 x 376)
    ST = 3
    PW, PH, IW, IH = 0.294, 0.054, 2048 * ST, 376 * ST
    px_per_m = IW / PW
    for fn, bg, ink, acc in (
        ("transistor_face_dark.png",  (20, 22, 28, 255),    (240, 244, 250, 255), (238, 142, 54, 255)),
        ("transistor_face_light.png", (164, 158, 146, 255), (8, 10, 14, 255),     (124, 38, 6, 255)),
    ):
        im = Image.new("RGBA", (IW, IH), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, IH, 2 * ST):
            dl = ((y // ST) * 9) % 5 - 2
            d.line((0, y, IW, y), fill=tuple(max(0, min(255, bg[k] + dl)) for k in range(3)) + (255,), width=ST)
        d.rectangle((24 * ST, 14 * ST, IW - 24 * ST, IH - 12 * ST), outline=ink, width=5 * ST)
        d.text((IW // 2, 38 * ST), "MIBOX  CLASS-A  DISCRETE  STAGE", fill=ink, font=font(24 * ST, bold=True), anchor="mm")
        r_in = 0.0156 * px_per_m
        r_out = 0.0184 * px_per_m
        for xm, lbl in ((-0.068, "DRIVE"), (0.0, "BIAS"), (0.068, "TONE")):
            kx, ky = _plane_px(PW, PH, IW, IH, xm, -0.0020)
            for i in range(9):
                rad = math.radians(-132 + i * 33 - 90.0)
                d.line((kx + r_in * math.cos(rad), ky + r_in * math.sin(rad),
                        kx + r_out * math.cos(rad), ky + r_out * math.sin(rad)),
                       fill=acc if i >= 6 else ink, width=(5 if i % 2 == 0 else 3) * ST)
            d.text((kx, IH - 44 * ST), lbl, fill=ink, font=font(23 * ST, bold=True), anchor="mm")
        tx, _ = _plane_px(PW, PH, IW, IH, -0.118, -0.002)
        jx, _ = _plane_px(PW, PH, IW, IH, 0.118, -0.002)
        d.text((tx, 102 * ST), "Ge", fill=acc, font=font(24 * ST, bold=True), anchor="mm")
        d.text((tx, IH - 44 * ST), "Si", fill=ink, font=font(24 * ST, bold=True), anchor="mm")
        d.text((jx, IH - 44 * ST), "POWER", fill=ink, font=font(25 * ST, bold=True), anchor="mm")
        im.resize((2048, 376), Image.Resampling.LANCZOS).save(OUT_DIR / fn)

    # 4b. Laser-etched TO-3 transistor cap markings (2N3055 & MJ15003)
    for fn, model_lbl in (("to3_2n3055.png", "2N3055"), ("to3_mj15003.png", "MJ15003")):
        ti = Image.new("RGBA", (512, 512), (0, 0, 0, 0))
        td = ImageDraw.Draw(ti)
        td.text((256, 178), "MiBoX", fill=(20, 22, 26, 235), font=font(56, bold=True), anchor="mm")
        td.text((256, 266), model_lbl, fill=(14, 16, 20, 245), font=mono(68, bold=True), anchor="mm")
        td.text((256, 344), "CLASS-A  USA", fill=(36, 38, 44, 220), font=mono(34, bold=True), anchor="mm")
        ti.save(OUT_DIR / fn)

    # 5. Amp & Cab Custom 50W brass/gold head faceplate: 3D plane 0.286 x 0.052 (2x supersampled -> 2048 x 372)
    SA = 2
    PW, PH, IW, IH = 0.286, 0.052, 2048 * SA, 372 * SA
    px_per_m = IW / PW
    im = Image.new("RGBA", (IW, IH), (178, 138, 64, 255))
    d = ImageDraw.Draw(im)
    for y in range(0, IH, 2 * SA):
        dl = ((y // SA) * 13) % 7 - 3
        d.line((0, y, IW, y), fill=(max(0, min(255, 178 + dl)), max(0, min(255, 138 + dl)), max(0, min(255, 64 + dl)), 255), width=SA)
    # Outer pinstripe cleanly outside corner mounting screws (screws at +-0.136, +-0.020 -> ~48px from edge!)
    d.rectangle((14 * SA, 14 * SA, IW - 14 * SA, IH - 14 * SA), outline=(22, 16, 8, 255), width=5 * SA)
    jx, _ = _plane_px(PW, PH, IW, IH, -0.114, -0.001)
    inx, _ = _plane_px(PW, PH, IW, IH, -0.092, -0.001)
    d.text((int((jx + inx) * 0.5), 58 * SA), "CUSTOM 50W", fill=(18, 12, 6, 255), font=font(30 * SA, bold=True), anchor="mm")
    d.text((jx, IH - 46 * SA), "PILOT", fill=(18, 12, 6, 255), font=font(20 * SA, bold=True), anchor="mm")
    d.text((inx, IH - 46 * SA), "INPUT", fill=(18, 12, 6, 255), font=font(20 * SA, bold=True), anchor="mm")
    # Tight concentric tick ring (r_out = 0.0114 m -> 4.2 mm clean brass gap between adjacent knobs!)
    r_in = 0.0094 * px_per_m
    r_out = 0.0114 * px_per_m
    for i, lbl in enumerate(("GAIN", "BASS", "MID", "TREBLE", "PRES", "MASTER")):
        kx, ky = _plane_px(PW, PH, IW, IH, -0.068 + i * 0.027, -0.001)
        for t in range(9):
            deg = -135.0 + t * 33.75
            rad = math.radians(deg - 90.0)
            is_maj = t in (0, 4, 8)
            r_t = r_out + (0.0005 * px_per_m if is_maj else 0.0)
            d.line((kx + r_in * math.cos(rad), ky + r_in * math.sin(rad),
                    kx + r_t * math.cos(rad), ky + r_t * math.sin(rad)),
                   fill=(18, 12, 6, 255), width=(5 if is_maj else 4) * SA)
        d.text((kx, IH - 46 * SA), lbl, fill=(18, 12, 6, 255), font=font(23 * SA, bold=True), anchor="mm")
    px_p, _ = _plane_px(PW, PH, IW, IH, 0.104, 0.0)
    px_s, _ = _plane_px(PW, PH, IW, IH, 0.124, 0.0)
    d.text((px_p, IH - 46 * SA), "PWR", fill=(18, 12, 6, 255), font=font(20 * SA, bold=True), anchor="mm")
    d.text((px_s, IH - 46 * SA), "STBY", fill=(18, 12, 6, 255), font=font(20 * SA, bold=True), anchor="mm")
    im.resize((2048, 372), Image.Resampling.LANCZOS).save(OUT_DIR / "ampcab_face.png")

    # 5b. Dedicated Amp & Cab brass cabinet emblem (matches head panel; NO painted rivet dots!)
    bw, bh = 1024, 384
    bm = Image.new("RGBA", (bw, bh), (188, 148, 66, 255))
    bd = ImageDraw.Draw(bm)
    for y in range(0, bh, 2):
        dl = (y * 11) % 7 - 3
        bd.line((0, y, bw, y), fill=(max(0, min(255, 188 + dl)), max(0, min(255, 148 + dl)), max(0, min(255, 66 + dl)), 255), width=2)
    bd.rectangle((22, 22, bw - 23, bh - 23), outline=(28, 20, 10, 255), width=10)
    bd.rectangle((40, 40, bw - 41, bh - 41), outline=(66, 48, 22, 255), width=4)
    bd.text((bw // 2, 134), "MIBOX  CUSTOM  50W", fill=(22, 15, 7, 255), font=font(64, bold=True), anchor="mm")
    bd.line((150, 202, bw - 150, 202), fill=(32, 22, 10, 255), width=6)
    bd.text((bw // 2, 266), "4×12  •  BRITISH  STACK", fill=(36, 26, 12, 255), font=mono(46, bold=True), anchor="mm")
    bm.save(OUT_DIR / "ampcab_badge.png")


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    make_tape_vu_dial()
    make_tape_lcd()
    make_tape_counter()
    make_tape_badge()
    make_tape_head_lbl()
    make_tape_front_panels()
    make_vinyl_textures()
    make_valve_textures()
    make_amp_badge()
    make_extra_hardware_textures()
    files = sorted(OUT_DIR.glob("*.png"))
    print(f"Generated {len(files)} original CC0-1.0 textures in {OUT_DIR}")


if __name__ == "__main__":
    main()
