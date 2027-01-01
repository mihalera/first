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
    # Soft warm incandescent lamp pools from top-left/top-right & deep optical bezel shadow vignette
    im_np = im.load()
    for py in range(h):
        ny = py / max(1, h - 1)
        for px in range(w):
            nx = px / max(1, w - 1)
            d1 = (nx - 0.24) ** 2 + (ny - 0.12) ** 2
            d2 = (nx - 0.76) ** 2 + (ny - 0.12) ** 2
            lamp = 28.0 * (math.exp(-d1 * 4.8) + math.exp(-d2 * 4.8))
            edge_x = max(0.0, abs(nx - 0.5) - 0.34) * 2.5
            edge_y = max(0.0, abs(ny - 0.5) - 0.30) * 2.5
            vig = 24.0 * ((nx - 0.5) ** 2 + (ny - 0.42) ** 2) + 46.0 * (edge_x ** 1.6 + edge_y ** 1.6)
            r0, g0, b0, a0 = im_np[px, py]
            im_np[px, py] = (
                max(0, min(255, int(r0 + lamp - vig))),
                max(0, min(255, int(g0 + lamp * 0.80 - vig * 1.06))),
                max(0, min(255, int(b0 + lamp * 0.38 - vig * 1.24))),
                a0,
            )

    im.save(OUT_DIR / "tape_vu_dial.png")

    # 5 sculpted transport keycap icon faces (256x188 matching 0.0126x0.0092 AR=1.37 -> 0% UV stretch!)
    kw, kh = 256, 188
    cxk, cyk = kw // 2, kh // 2
    for ki, bgk in enumerate((
        (36, 40, 48, 255),   # 0: REW
        (36, 40, 48, 255),   # 1: FF
        (34, 118, 66, 255),  # 2: PLAY
        (162, 34, 30, 255),  # 3: STOP
        (36, 40, 48, 255),   # 4: REC
    )):
        kim = Image.new("RGBA", (kw, kh), bgk)
        kd = ImageDraw.Draw(kim)
        fg = (242, 244, 248, 255)
        if ki == 0:  # REW <<
            kd.polygon([(cxk - 6, cyk - 34), (cxk - 58, cyk), (cxk - 6, cyk + 34)], fill=fg)
            kd.polygon([(cxk + 52, cyk - 34), (cxk, cyk), (cxk + 52, cyk + 34)], fill=fg)
        elif ki == 1:  # FF >>
            kd.polygon([(cxk - 52, cyk - 34), (cxk, cyk), (cxk - 52, cyk + 34)], fill=fg)
            kd.polygon([(cxk + 6, cyk - 34), (cxk + 58, cyk), (cxk + 6, cyk + 34)], fill=fg)
        elif ki == 2:  # PLAY >
            kd.polygon([(cxk - 32, cyk - 40), (cxk + 42, cyk), (cxk - 32, cyk + 40)], fill=fg)
        elif ki == 3:  # STOP []
            kd.rounded_rectangle((cxk - 34, cyk - 34, cxk + 34, cyk + 34), radius=6, fill=fg)
        elif ki == 4:  # REC ●
            kd.ellipse((cxk - 34, cyk - 34, cxk + 34, cyk + 34), fill=(228, 42, 34, 255))
        kim.save(OUT_DIR / f"tape_key_{ki}.png")


def make_tape_head_lbl() -> None:
    """3x-supersampled engraved ERASE / REC / PLAY headblock strip (exact 1024x96 AR=10.67)."""
    S = 3
    w, h = 1024 * S, 96 * S
    im = Image.new("RGBA", (w, h), (18, 20, 24, 0))
    d = ImageDraw.Draw(im)
    f_lbl = font(34 * S, bold=True)
    # Match exact head spacing (-0.032, 0.0, +0.032) over 0.094 m strip width!
    for hx_m, txt, col in (
        (-0.032, "ERASE", (32, 24, 14, 255)),
        (0.0,    "REC",   (168, 28, 22, 255)),
        (0.032,  "PLAY",  (32, 24, 14, 255)),
    ):
        px = int((0.5 + hx_m / 0.094) * w)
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
    """Engraved brass headblock bridge nameplate for Tape MD-4 (exact 622x200 AR=3.110 matching 0.056x0.0180!)."""
    w, h = 622, 200
    im = Image.new("RGBA", (w, h), (192, 152, 68, 255))
    d = ImageDraw.Draw(im)
    for y in range(0, h, 2):
        dl = (y * 11) % 7 - 3
        d.line((0, y, w, y), fill=(max(0, min(255, 192 + dl)), max(0, min(255, 152 + dl)), max(0, min(255, 68 + dl)), 255))
    d.rectangle((12, 12, w - 13, h - 13), outline=(38, 28, 14, 255), width=6)
    d.rectangle((22, 22, w - 23, h - 23), outline=(72, 54, 26, 255), width=2)
    for rx, ry in ((38, 36), (w - 38, 36), (38, h - 36), (w - 38, h - 36)):
        d.ellipse((rx - 8, ry - 8, rx + 8, ry + 8), fill=(52, 38, 18, 255))
    d.text((w // 2, 70), "MIBOX  STUDIO  MD-4", fill=(28, 20, 10, 255), font=font(34, bold=True), anchor="mm")
    d.line((88, 106, w - 88, 106), fill=(38, 28, 14, 255), width=3)
    d.text((w // 2, 140), "15 / 30 IPS  •  MASTER", fill=(42, 30, 14, 255), font=mono(26, bold=True), anchor="mm")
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
        d.rectangle((16 * S, 8 * S, IW - 16 * S, IH - 3 * S), outline=sub, width=2 * S)

        # Clean symmetrical studio dial ticks cleanly OUTSIDE KnobSkirt (-0.006 + i*0.042, -0.0112)
        r_in = 0.0128 * px_per_m
        r_out = 0.0150 * px_per_m
        for i in range(4):
            kx_m = -0.006 + i * 0.042
            kx, ky = _plane_px(PW, PH, IW, IH, kx_m, -0.0112)
            for deg in (-112, -88, -64, 54, 78, 102):
                rad = math.radians(deg - 90.0)
                d.line((kx + r_in * math.cos(rad), ky + r_in * math.sin(rad),
                        kx + r_out * math.cos(rad), ky + r_out * math.sin(rad)),
                       fill=acc if deg >= 95 else ink, width=2 * S)
            # Centered EXACTLY at kx directly beneath each channel gain knob (0.00 mm X error & clean border gap!)
            d.text((kx, IH - 20 * S), f"CH{i + 1}", fill=ink, font=font(13 * S, bold=True), anchor="mm")

        # Transport key legends strictly centered cleanly BELOW raised transport buttons & ABOVE bottom border!
        for i, lbl in enumerate(("REW", "FF", "PLAY", "STOP", "REC")):
            bx, _ = _plane_px(PW, PH, IW, IH, -0.146 + i * 0.020, -0.0094)
            d.text((bx, IH - 20 * S), lbl, fill=acc if lbl == "STOP" else ink, font=font(13 * S, bold=True), anchor="mm")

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
            ln = (52 if i in (-8, 0, 8) else (38 if i % 2 == 0 else 26)) * S
            wth = (10 if i == 0 else (6 if i % 2 == 0 else 4)) * S
            col = accent if i == 0 else ink
            # Cleanly outside PitchCapBase width (0.0165 m / 0.045 m * 512 / 2 = 94 px -> start ticks at 128 px!)
            d.line((cx - 128 * S - ln, y, cx - 128 * S, y), fill=col, width=wth)
            d.line((cx + 128 * S, y, cx + 128 * S + ln, y), fill=col, width=wth)
            if i in (-8, -4, 0, 4, 8):
                txt = f"{i:+d}" if i != 0 else "0"
                d.text((cx + 188 * S, y), txt, fill=col, font=font(30 * S, bold=True), anchor="lm")
        im.resize((512, 1024), Image.Resampling.LANCZOS).save(OUT_DIR / fname)

    # 2. Start/Stop button cap (exact 416x256 AR=1.625 matching 0.026x0.016 3D plane -> 0% stretch!)
    im2 = Image.new("RGBA", (416 * S, 256 * S), (20, 22, 26, 255))
    d2 = ImageDraw.Draw(im2)
    d2.rectangle((18 * S, 16 * S, 398 * S, 240 * S), outline=(56, 60, 68, 255), width=3 * S)
    d2.text((208 * S, 128 * S), "START\nSTOP", fill=(236, 238, 244, 255), font=font(56 * S, bold=True), anchor="mm", align="center")
    im2.resize((416, 256), Image.Resampling.LANCZOS).save(OUT_DIR / "vinyl_start_btn.png")

    # 3. Individual 33 / 45 / 78 speed button caps (exact 228x248 AR=0.919 matching 0.0114x0.0124 -> 0% stretch!)
    for lbl in ("33", "45", "78"):
        ib = Image.new("RGBA", (228 * S, 248 * S), (20, 22, 26, 255))
        db = ImageDraw.Draw(ib)
        db.text((114 * S, 124 * S), lbl, fill=(244, 246, 250, 255), font=font(96 * S, bold=True), anchor="mm")
        ib.resize((228, 248), Image.Resampling.LANCZOS).save(OUT_DIR / f"vinyl_speed_{lbl}.png")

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

    cy = int(sz * 0.84)
    ra = int(sz * 0.49)
    d.arc((c - ra, cy - ra, c + ra, cy + ra), start=224, end=288, fill=(18, 14, 10, 255), width=9)
    d.arc((c - ra, cy - ra, c + ra, cy + ra), start=288, end=316, fill=(176, 22, 18, 255), width=15)
    for deg, lbl, is_red in ((-42, "-20", False), (-28, "-10", False), (-14, "-5", False), (0, "0", True), (18, "+3", True)):
        rad = math.radians(deg - 90.0)
        d.line((c + (ra - 8) * math.cos(rad), cy + (ra - 8) * math.sin(rad),
                c + (ra + 26) * math.cos(rad), cy + (ra + 26) * math.sin(rad)),
               fill=(176, 22, 18, 255) if is_red else (16, 12, 10, 255), width=7)
        d.text((c + (ra + 56) * math.cos(rad), cy + (ra + 56) * math.sin(rad)),
               lbl, fill=(176, 22, 18, 255) if is_red else (16, 12, 10, 255), font=font(28, bold=True), anchor="mm")
    d.text((c, int(sz * 0.62)), "VU", fill=(20, 14, 10, 255), font=font(62, bold=True), anchor="mm")
    # Warm incandescent twin top-edge lamp glow + smooth optical bezel vignette under glass
    pix = im.load()
    for py in range(sz):
        ny = py / max(1, sz - 1)
        for px in range(sz):
            nx = px / max(1, sz - 1)
            rr_n = math.hypot(nx - 0.5, ny - 0.5) * 2.0
            d_l = (nx - 0.22) ** 2 + (ny - 0.22) ** 2
            d_r = (nx - 0.78) ** 2 + (ny - 0.22) ** 2
            lamp = 38.0 * (math.exp(-d_l * 7.0) + math.exp(-d_r * 7.0))
            rim_vig = 48.0 * max(0.0, rr_n - 0.72) ** 1.5 if rr_n > 0.72 else 0.0
            r0, g0, b0, a0 = pix[px, py]
            pix[px, py] = (
                max(0, min(255, int(r0 + lamp - rim_vig))),
                max(0, min(255, int(g0 + lamp * 0.74 - rim_vig * 1.06))),
                max(0, min(255, int(b0 + lamp * 0.30 - rim_vig * 1.22))),
                a0,
            )
    im.save(OUT_DIR / "amp_vu_dial.png")

    # 2. Front faceplate engraved legends — exact 3D plane 0.338 x 0.052 (ar=6.50) -> 2048 x 316
    PW, PH, IW, IH = 0.338, 0.052, 2048, 316
    for variant, bg, ink, acc in (
        ("amp_front_dark.png",  (172, 176, 184, 255), (10, 12, 16, 255), (108, 62, 12, 255)),
        ("amp_front_light.png", (196, 191, 180, 255), (8, 8, 12, 255),   (104, 58, 10, 255)),
    ):
        im = Image.new("RGBA", (IW, IH), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, IH, 2):
            dl = (y * 13) % 7 - 3
            d.line((0, y, IW, y), fill=tuple(max(0, min(255, bg[k] + dl)) for k in range(3)) + (255,), width=1)
        d.rectangle((57, 12, IW - 57, IH - 12), outline=ink, width=4)
        px_pw, _ = _plane_px(PW, PH, IW, IH, -0.146, 0.0)
        px_tg, _ = _plane_px(PW, PH, IW, IH, -0.116, 0.0)
        px_lg, _ = _plane_px(PW, PH, IW, IH, -0.072, 0.0)
        px_vl, _ = _plane_px(PW, PH, IW, IH, 0.036, 0.0)
        px_vr, _ = _plane_px(PW, PH, IW, IH, 0.132, 0.0)
        d.text((px_pw, 40), "POWER", fill=ink, font=font(30, bold=True), anchor="mm")
        d.text((px_tg, 40), "ON", fill=ink, font=font(28, bold=True), anchor="mm")
        d.text((px_tg, IH - 36), "OFF", fill=ink, font=font(28, bold=True), anchor="mm")
        d.text((px_lg, IH // 2), "MIBOX\nCLASS-A", fill=acc, font=font(38, bold=True), anchor="mm", align="center")
        d.text((px_vl, 38), "VOL  LEFT", fill=ink, font=font(29, bold=True), anchor="mm")
        d.text((px_vr, 38), "VOL  RIGHT", fill=ink, font=font(29, bold=True), anchor="mm")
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
        ("preamp_face_dark.png",  (24, 32, 42, 255),    (242, 246, 252, 255), (220, 56, 46, 255)),
        ("preamp_face_light.png", (196, 191, 180, 255), (8, 10, 14, 255),     (142, 22, 16, 255)),
    ):
        im = Image.new("RGBA", (IW, IH), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, IH, 2 * S):
            dl = ((y // S) * 13) % 7 - 3
            d.line((0, y, IW, y), fill=tuple(max(0, min(255, bg[k] + dl)) for k in range(3)) + (255,), width=S)
        # Border cleanly INSIDE outer corner mounting washers & OUTSIDE Neutrik XLRPlate (zero overlap!)
        d.rectangle((78 * S, 16 * S, IW - 78 * S, IH - 8 * S), outline=ink, width=4 * S)
        d.text((IW // 2, 44 * S), "MIBOX  1073  CLASS-A  PREAMP", fill=ink, font=font(34 * S, bold=True), anchor="mm")

        # Stepped Neve gain ticks + dB numerals (20..80) cleanly OUTSIDE GainRed/GainTrim 3/4 Hero silhouette!
        gx, gy = _plane_px(PW, PH, IW, IH, -0.045, -0.002)
        r_in = 0.0220 * px_per_m
        r_out = 0.0246 * px_per_m
        r_num = 0.0290 * px_per_m
        gain_vals = (20, 25, 30, 35, 40, 45, 50, 55, 60, 70, 80)
        for i, val in enumerate(gain_vals):
            deg = -88 + i * 19.6
            rad = math.radians(deg - 90.0)
            is_maj = (i % 2 == 0)
            d.line((gx + r_in * math.cos(rad), gy + r_in * math.sin(rad),
                    gx + r_out * math.cos(rad), gy + r_out * math.sin(rad)),
                   fill=acc if val >= 60 else ink, width=(6 if is_maj else 4) * S)
            if is_maj:
                nx = gx + r_num * math.cos(rad)
                ny = gy + r_num * math.sin(rad)
                d.text((nx, ny), str(val), fill=acc if val >= 60 else ink, font=font(19 * S, bold=True), anchor="mm")
        d.text((gx, IH - 42 * S), "GAIN  dB", fill=ink, font=font(27 * S, bold=True), anchor="mm")

        # XLR legend centered cleanly under (-0.105, -0.002) (no scuffs touching border!)
        xx, xy = _plane_px(PW, PH, IW, IH, -0.105, -0.002)
        d.text((xx, IH - 42 * S), "MIC  IN", fill=ink, font=font(27 * S, bold=True), anchor="mm")

        # Toggle legends centered cleanly above each toggle (0.002, 0.024, 0.046) at dz=-0.001
        for tx_m, lbl in ((0.002, "48V"), (0.024, "Ø"), (0.046, "PAD")):
            tx, _ = _plane_px(PW, PH, IW, IH, tx_m, -0.001)
            d.text((tx, 138 * S), lbl, fill=ink, font=font(36 * S, bold=True), anchor="mm")
        # Thin studio bracket joining 3 LEDs above MIC / LINE legend
        lx0, _ = _plane_px(PW, PH, IW, IH, 0.002, -0.001)
        lx1, _ = _plane_px(PW, PH, IW, IH, 0.046, -0.001)
        mcx, _ = _plane_px(PW, PH, IW, IH, 0.024, -0.001)
        d.line((lx0, IH - 70 * S, lx1, IH - 70 * S), fill=ink, width=3 * S)
        d.text((mcx, IH - 42 * S), "MIC / LINE", fill=ink, font=font(29 * S, bold=True), anchor="mm")

        # VU legend centered cleanly beneath (0.092, -0.001)
        vx, _ = _plane_px(PW, PH, IW, IH, 0.092, -0.001)
        d.text((vx, IH - 42 * S), "VU  OUT", fill=ink, font=font(29 * S, bold=True), anchor="mm")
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

    # 2. DI Box angled top silkscreen (exact 1088x768 AR=1.4167 matching 0.212x0.150 3D plate -> 0% UV stretch!)
    SD = 2
    for fn, bg, ink, acc in (
        ("dibox_top_dark.png",  (18, 22, 30, 255),    (246, 249, 254, 255), (232, 172, 58, 255)),
        ("dibox_top_light.png", (182, 176, 164, 255), (6, 8, 12, 255),      (98, 38, 6, 255)),
    ):
        w, h = 1088 * SD, 768 * SD
        im = Image.new("RGBA", (w, h), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, h, 3 * SD):
            dl = ((y // SD) * 11) % 5 - 2
            d.line((0, y, w, y), fill=tuple(max(0, min(255, bg[k] + dl)) for k in range(3)) + (255,), width=SD)
        # Borders cleanly INSIDE all 4 corner Phillips screws (bolts span 25..47 px -> border at 58 px!)
        d.rectangle((58 * SD, 58 * SD, w - 58 * SD, h - 58 * SD), outline=acc, width=6 * SD)
        d.rectangle((68 * SD, 68 * SD, w - 68 * SD, h - 68 * SD), outline=ink, width=2 * SD)
        d.text((w // 2, 114 * SD), "MIBOX RN-DI", fill=ink, font=font(76 * SD, bold=True), anchor="mm")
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

        # Labels cleanly BELOW top LEDs (+4.3 mm clear of TopLedCollar!) & 100% clear of forward-tilted GND LIFT toggle!
        gnd_x, _ = _plane_px(0.212, 0.150, w, h, 0.047, 0.0)
        pwr_x, _ = _plane_px(0.212, 0.150, w, h, -0.048, 0.0)
        d.text((pwr_x, 382 * SD), "48V PHANTOM", fill=ink, font=font(28 * SD, bold=True), anchor="mm")
        d.text((gnd_x, 382 * SD), "GND LIFT", fill=ink, font=font(28 * SD, bold=True), anchor="mm")
        d.text((gnd_x + 54 * SD, 514 * SD), "LIFT", fill=acc, font=mono(16 * SD, bold=True), anchor="lm")
        d.text((gnd_x + 54 * SD, 558 * SD), "GND", fill=ink, font=mono(16 * SD, bold=True), anchor="lm")
        d.text((w // 2, 588 * SD), "↑  XLR  BALANCED  OUT  ↑", fill=ink, font=font(28 * SD, bold=True), anchor="mm")
        # Bottom top-plate legends aligned EXACTLY to 3D front controls (-0.068, 0.000, +0.066 over 0.212 m!)
        in_x, _  = _plane_px(0.212, 0.150, w, h, -0.068, 0.0)
        th_x, _  = _plane_px(0.212, 0.150, w, h,  0.000, 0.0)
        pd_x, _  = _plane_px(0.212, 0.150, w, h,  0.066, 0.0)
        d.text((in_x, 666 * SD), "IN  1/4\"", fill=ink, font=font(34 * SD, bold=True), anchor="mm")
        d.text((th_x, 666 * SD), "THRU", fill=ink, font=font(34 * SD, bold=True), anchor="mm")
        d.text((pd_x, 666 * SD), "PAD -15dB", fill=acc, font=font(31 * SD, bold=True), anchor="mm")
        im.resize((1088, 768), Image.Resampling.LANCZOS).save(OUT_DIR / fn)

    # 2b. DI Box front recessed plate: 3D plane 0.200 x 0.048 (2x supersampled -> 2048 x 492)
    SF = 2
    PW, PH, IW, IH = 0.200, 0.048, 2048 * SF, 492 * SF
    im = Image.new("RGBA", (IW, IH), (20, 22, 28, 255))
    d = ImageDraw.Draw(im)
    d.rectangle((22 * SF, 20 * SF, IW - 22 * SF, IH - 20 * SF), outline=(104, 110, 124, 255), width=5 * SF)
    for xm, lbl, col in ((-0.068, "INPUT", (240, 244, 250, 255)),
                         (0.0,    "THRU",  (240, 244, 250, 255)),
                         (0.066,  "PAD",   (232, 172, 62, 255))):
        px, _ = _plane_px(PW, PH, IW, IH, xm, 0.004)
        d.text((px, IH - 56 * SF), lbl, fill=col, font=font(44 * SF, bold=True), anchor="mm")
    ppx, _ = _plane_px(PW, PH, IW, IH, 0.066, 0.0)
    d.text((ppx, 68 * SF), "-15 dB", fill=(232, 172, 62, 255), font=mono(32 * SF, bold=True), anchor="mm")
    im.resize((2048, 492), Image.Resampling.LANCZOS).save(OUT_DIR / "dibox_front.png")

    # 3. Transformer brass nameplate (exact 632x200 AR=3.160 matching 0.048x0.0152 3D plane -> 0% stretch!)
    w, h = 632, 200
    im = Image.new("RGBA", (w, h), (186, 146, 62, 255))
    d = ImageDraw.Draw(im)
    for y in range(0, h, 2):
        dl = (y * 17) % 7 - 3
        d.line((0, y, w, y), fill=(max(0, min(255, 186 + dl)), max(0, min(255, 146 + dl)), max(0, min(255, 62 + dl)), 255))
    d.rectangle((12, 12, w - 13, h - 13), outline=(36, 26, 12, 255), width=6)
    for rx, ry in ((38, 36), (w - 38, 36), (38, h - 36), (w - 38, h - 36)):
        d.ellipse((rx - 8, ry - 8, rx + 8, ry + 8), fill=(50, 36, 16, 255))
    d.text((w // 2, 70), "MIBOX  IRON  CORE", fill=(28, 18, 8, 255), font=font(36, bold=True), anchor="mm")
    d.line((88, 106, w - 88, 106), fill=(36, 26, 12, 255), width=3)
    d.text((w // 2, 142), "PERMALLOY  /  STEEL", fill=(42, 28, 12, 255), font=mono(26, bold=True), anchor="mm")
    im.save(OUT_DIR / "xfmr_badge.png")

    # 3b. Transformer front faceplate: 3D plane 0.296 x 0.050 (ar=5.920) -> 2048 x 346
    # PERFECTLY matched aspect ratio & exact 3D control coordinates!
    PW, PH, IW, IH = 0.296, 0.050, 2048, 346
    px_per_m = IW / PW
    for fn, bg, ink, acc in (
        ("xfmr_face_dark.png",  (20, 22, 27, 255),    (238, 242, 248, 255), (224, 162, 58, 255)),
        ("xfmr_face_light.png", (194, 189, 178, 255), (8, 8, 12, 255),      (116, 62, 10, 255)),
    ):
        im = Image.new("RGBA", (IW, IH), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, IH, 2):
            dl = (y * 11) % 5 - 2
            d.line((0, y, IW, y), fill=tuple(max(0, min(255, bg[k] + dl)) for k in range(3)) + (255,), width=1)
        d.rectangle((22, 10, IW - 22, IH - 10), outline=acc, width=4)
        d.text((IW // 2, 30), "DUAL  IRON  LINE  TRANSFORMER", fill=ink, font=font(24, bold=True), anchor="mm")

        # Exact concentric circular tick arcs around raised knobs (-0.034, +0.0035) & (+0.034, +0.0035)
        r_in = 0.0144 * px_per_m
        r_out = 0.0158 * px_per_m
        for xm, lbl in ((-0.034, "PERM"), (0.034, "STEEL")):
            kx, ky = _plane_px(PW, PH, IW, IH, xm, 0.0035)
            for i in range(7):
                deg = -72 + i * 24
                rad = math.radians(deg - 90.0)
                d.line((kx + r_in * math.cos(rad), ky + r_in * math.sin(rad),
                        kx + r_out * math.cos(rad), ky + r_out * math.sin(rad)),
                       fill=acc if i >= 5 else ink, width=5 if i % 2 == 0 else 3)
            d.text((kx, IH - 34), lbl, fill=ink, font=font(24, bold=True), anchor="mm")

        # VU labels centered cleanly under VU meters & well ABOVE bottom border (IH - 10)!
        for xm, lbl in ((-0.100, "CH L  VU"), (0.100, "CH R  VU")):
            vx, _ = _plane_px(PW, PH, IW, IH, xm, 0.003)
            d.text((vx, IH - 34), lbl, fill=acc, font=font(24, bold=True), anchor="mm")
        im.save(OUT_DIR / fn)

    # 4. Transistor Class-A discrete faceplate: 3D plane 0.294 x 0.054 (3x supersampled -> 2048 x 376)
    ST = 3
    PW, PH, IW, IH = 0.294, 0.054, 2048 * ST, 376 * ST
    px_per_m = IW / PW
    for fn, bg, ink, acc in (
        ("transistor_face_dark.png",  (20, 22, 28, 255),    (244, 248, 254, 255), (242, 146, 56, 255)),
        ("transistor_face_light.png", (194, 189, 178, 255), (8, 10, 14, 255),     (132, 42, 8, 255)),
    ):
        im = Image.new("RGBA", (IW, IH), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, IH, 2 * ST):
            dl = ((y // ST) * 9) % 5 - 2
            d.line((0, y, IW, y), fill=tuple(max(0, min(255, bg[k] + dl)) for k in range(3)) + (255,), width=ST)
        # Clean border strictly outside DRIVE / BIAS / TONE labels & title well ABOVE 12-o'clock tick!
        d.rectangle((22 * ST, 10 * ST, IW - 22 * ST, IH - 8 * ST), outline=ink, width=4 * ST)
        d.text((IW // 2, 27 * ST), "MIBOX  CLASS-A  DISCRETE  STAGE", fill=ink, font=font(21 * ST, bold=True), anchor="mm")
        r_in = 0.0162 * px_per_m
        r_out = 0.0180 * px_per_m
        for xm, lbl in ((-0.068, "DRIVE"), (0.0, "BIAS"), (0.068, "TONE")):
            kx, ky = _plane_px(PW, PH, IW, IH, xm, 0.0010)
            for i in range(7):
                rad = math.radians(-72 + i * 24 - 90.0)
                d.line((kx + r_in * math.cos(rad), ky + r_in * math.sin(rad),
                        kx + r_out * math.cos(rad), ky + r_out * math.sin(rad)),
                       fill=acc if i >= 5 else ink, width=(5 if i % 2 == 0 else 3) * ST)
            d.text((kx, IH - 36 * ST), lbl, fill=ink, font=font(23 * ST, bold=True), anchor="mm")
        tx, _ = _plane_px(PW, PH, IW, IH, -0.118, -0.002)
        jx, _ = _plane_px(PW, PH, IW, IH, 0.118, -0.002)
        d.text((tx, 102 * ST), "Ge", fill=acc, font=font(27 * ST, bold=True), anchor="mm")
        d.text((tx, IH - 36 * ST), "Si", fill=ink, font=font(27 * ST, bold=True), anchor="mm")
        d.text((jx, IH - 36 * ST), "POWER", fill=ink, font=font(27 * ST, bold=True), anchor="mm")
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
    inx, iny = _plane_px(PW, PH, IW, IH, -0.092, -0.001)
    d.text((int((jx + inx) * 0.5), 58 * SA), "CUSTOM 50W", fill=(18, 12, 6, 255), font=font(30 * SA, bold=True), anchor="mm")
    d.text((jx, IH - 46 * SA), "PILOT", fill=(18, 12, 6, 255), font=font(20 * SA, bold=True), anchor="mm")
    d.text((inx, IH - 46 * SA), "INPUT", fill=(18, 12, 6, 255), font=font(20 * SA, bold=True), anchor="mm")
    # Crisp concentric Marshall tick ring cleanly outside knobs & clear of AmpKnob_0 in hero view!
    r_in = 0.0107 * px_per_m
    r_out = 0.0117 * px_per_m
    for i, lbl in enumerate(("GAIN", "BASS", "MID", "TREBLE", "PRES", "MASTER")):
        kx, ky = _plane_px(PW, PH, IW, IH, -0.068 + i * 0.027, 0.0005)
        for t in range(7):
            deg = -66.0 + t * 22.0
            rad = math.radians(deg - 90.0)
            is_maj = t in (0, 3, 6)
            r_t = r_out + (0.0003 * px_per_m if is_maj else 0.0)
            d.line((kx + r_in * math.cos(rad), ky + r_in * math.sin(rad),
                    kx + r_t * math.cos(rad), ky + r_t * math.sin(rad)),
                   fill=(18, 12, 6, 255), width=(5 if is_maj else 4) * SA)
        d.text((kx, IH - 42 * SA), lbl, fill=(18, 12, 6, 255), font=font(23 * SA, bold=True), anchor="mm")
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


def _draw_jack_scuffs(d: ImageDraw.ImageDraw, cx: float, cy: float, r_px: float, ink_rgba, scale: int, seed: int = 7) -> None:
    """Subtle studio cable-plug micro-scratches around input jacks (realistic touch wear)."""
    import random
    rng = random.Random(seed)
    scuff_col = (ink_rgba[0], ink_rgba[1], ink_rgba[2], 34)
    for _ in range(14):
        ang = rng.uniform(0.0, 2.0 * math.pi)
        r0 = r_px * rng.uniform(0.95, 1.25)
        ln = r_px * rng.uniform(0.18, 0.48)
        tang = ang + rng.uniform(-0.8, 0.8)
        x0 = cx + r0 * math.cos(ang)
        y0 = cy + r0 * math.sin(ang)
        x1 = x0 + ln * math.cos(tang)
        y1 = y0 + ln * math.sin(tang)
        d.line((x0, y0, x1, y1), fill=scuff_col, width=max(1, scale))


def make_transistor_pcb_texture() -> None:
    """High-res olive-emerald FR-4 PCB with routed copper traces under solder mask,
    white component silkscreen outlines, and reference designators (Q1-Q3, R1-R2, C1-C2)."""
    S = 2
    PW, PH = 0.141, 0.034
    IW, IH = 2048 * S, 494 * S

    def pxy(wx: float, wy: float) -> tuple[float, float]:
        # World PCB center is (0.0, -0.056)
        u = 0.5 + wx / PW
        v = 0.5 - (wy - (-0.056)) / PH
        return (u * IW, v * IH)

    im = Image.new("RGBA", (IW, IH), (16, 56, 29, 255))
    d = ImageDraw.Draw(im)
    # Subtle woven fiberglass FR-4 micro-grid under solder mask
    for x in range(0, IW, 8 * S):
        d.line((x, 0, x, IH), fill=(19, 62, 33, 255), width=S)
    for y in range(0, IH, 8 * S):
        d.line((0, y, IW, y), fill=(14, 51, 26, 255), width=S)

    # Routed copper traces visibly raised under translucent emerald solder mask (stays below white-ink threshold!)
    trace_col = (30, 90, 46, 255)
    trace_hi = (40, 108, 56, 255)
    routes = [
        # Signal bus from C1 (-0.058) -> Q1 (-0.036) -> R1 (-0.020) -> Q2 (0.0) -> R2 (+0.020) -> Q3 (+0.036) -> C2 (+0.058)
        [(-0.058, -0.0452), (-0.048, -0.0452), (-0.036, -0.0525)],
        [(-0.058, -0.0668), (-0.042, -0.0668), (-0.036, -0.0610), (-0.036, -0.0525)],
        [(-0.036, -0.0525), (-0.028, -0.0585), (-0.028, -0.0666)],
        [(-0.012, -0.0666), (-0.005, -0.0595), (0.000, -0.0525)],
        [(0.000, -0.0525), (0.006, -0.0595), (0.012, -0.0666)],
        [(0.028, -0.0666), (0.032, -0.0595), (0.036, -0.0525)],
        [(0.036, -0.0525), (0.048, -0.0452), (0.058, -0.0452)],
        [(0.036, -0.0525), (0.044, -0.0668), (0.058, -0.0668)],
        # Ground & +24V power rails along top and bottom borders
        [(-0.066, -0.0414), (0.066, -0.0414)],
        [(-0.066, -0.0706), (0.066, -0.0706)],
    ]
    for pts in routes:
        p_px = [pxy(x, y) for x, y in pts]
        d.line(p_px, fill=trace_col, width=10 * S, joint="curve")
        d.line(p_px, fill=trace_hi, width=4 * S, joint="curve")

    # Crisp white FR-4 silkscreen border, vias & component designators strictly in OPEN lanes!
    silk = (232, 236, 228, 235)
    d.rectangle((14 * S, 10 * S, IW - 14 * S, IH - 10 * S), outline=silk, width=3 * S)
    for vx in (-0.018, 0.018):
        for vy in (-0.0414, -0.0706):
            cx, cy = pxy(vx, vy)
            d.ellipse((cx - 6 * S, cy - 6 * S, cx + 6 * S, cy + 6 * S), fill=(196, 166, 92, 255), outline=silk, width=S)
            d.ellipse((cx - 2.5 * S, cy - 2.5 * S, cx + 2.5 * S, cy + 2.5 * S), fill=(12, 16, 14, 255))
    for vx in (-0.048, 0.048):
        cx, cy = pxy(vx, -0.0706)
        d.ellipse((cx - 6 * S, cy - 6 * S, cx + 6 * S, cy + 6 * S), fill=(196, 166, 92, 255), outline=silk, width=S)
        d.ellipse((cx - 2.5 * S, cy - 2.5 * S, cx + 2.5 * S, cy + 2.5 * S), fill=(12, 16, 14, 255))

    # Q1, Q2, Q3 transistor silkscreen outlines + open-lane labels 100% visible in hero camera (Q3 on LEFT of Q3 pad!)
    for lbl, qx, lx_off in (("Q1", -0.036, 0.0145), ("Q2", 0.0, 0.0145), ("Q3", 0.036, -0.0145)):
        cx, cy = pxy(qx, -0.0525)
        rr = 0.0089 * (IW / PW)
        d.ellipse((cx - rr, cy - rr, cx + rr, cy + rr), outline=silk, width=3 * S)
        tx, ty = pxy(qx + lx_off, -0.0458)
        d.text((tx, ty), lbl, fill=silk, font=mono(24 * S, bold=True), anchor="mm")

    # R1, R2 labels placed in open front-bottom lane cleanly ahead of ResBody!
    for lbl, rx in (("R1", -0.020), ("R2", 0.020)):
        tx, ty = pxy(rx, -0.0706)
        d.text((tx, ty), lbl, fill=silk, font=mono(18 * S, bold=True), anchor="mm")

    # C1, C2 labels placed cleanly on outer flanks clear of CapBody & CapSolder!
    for lbl, cx_m in (("C1", -0.058), ("C2", 0.058)):
        lx = cx_m - 0.0092 if cx_m < 0 else cx_m + 0.0092
        tx, ty = pxy(lx, -0.0560)
        d.text((tx, ty), lbl, fill=silk, font=mono(20 * S, bold=True), anchor="mm")

    # Board revision stamp cleanly in open front-center slot
    bx, by = pxy(0.0, -0.0672)
    d.text((bx, by), "REV 2.4", fill=silk, font=mono(16 * S, bold=True), anchor="mm")
    im.resize((2048, 494), Image.Resampling.LANCZOS).save(OUT_DIR / "transistor_pcb.png")


def make_rear_panel_textures() -> None:
    """Authentic 360-degree anodized black silkscreened rear service plates for ALL 8 devices.
    Every texture's (pw, ph) matches its EXACT 3D add_rear_silkscreen plane -> 0% UV stretch & 0.00 mm X alignment!
    UV mapping matches rear +Y planes (rot=(pi/2, 0, pi)): u = 0.5 - (world_x - cx)/pw."""
    S = 2
    bg = (18, 20, 25, 255)
    ink = (232, 236, 242, 255)
    acc = (224, 168, 62, 255)
    sub = (142, 148, 160, 255)

    def _build_rear(fname: str, pw: float, ph: float, title: str, labels: list[tuple[float, str, str, bool]],
                    plate_cx: float = 0.0, serial: str = "",
                    top_frac: float | None = None, bot_frac: float | None = None,
                    font_scale: float = 1.0) -> None:
        out_w = 1536
        out_h = max(128, int(round(out_w * (ph / pw))))
        iw = out_w * S
        ih = out_h * S
        im = Image.new("RGBA", (iw, ih), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, ih, 3 * S):
            dl = ((y // S) * 13) % 5 - 2
            d.line((0, y, iw, y), fill=(max(0, min(255, bg[0] + dl)), max(0, min(255, bg[1] + dl)), max(0, min(255, bg[2] + dl)), 255), width=S)
        # Keep printed rear frame cleanly INSIDE corner mounting screws across all 11 rear plates!
        pad_x = int(0.044 * iw) if pw >= 0.14 else int(0.032 * iw)
        pad_y = max(7 * S, int(0.042 * ih))
        d.rectangle((pad_x, pad_y, iw - pad_x, ih - pad_y), outline=sub, width=3 * S)

        f_top = font(max(13 * S, int(ih * 0.082 * font_scale)), bold=True)
        f_bot = mono(max(11 * S, int(ih * 0.068 * font_scale)), bold=True)
        f_hdr = font(max(13 * S, int(ih * 0.072 * font_scale)), bold=True)

        if title:
            d.text((iw // 2, pad_y + int(ih * 0.075)), title, fill=acc, font=f_hdr, anchor="mm")
        if serial:
            d.text((iw // 2, ih - pad_y - int(ih * 0.055)), serial, fill=sub, font=f_bot, anchor="mm")

        tf = top_frac if top_frac is not None else (0.12 if not title else 0.20)
        bf = bot_frac if bot_frac is not None else (0.11 if not serial else 0.16)
        top_y = pad_y + int(ih * tf)
        bot_y = ih - pad_y - int(ih * bf)
        for wx, top_txt, bot_txt, is_acc in labels:
            u = 0.5 - (wx - plate_cx) / pw
            px = u * iw
            col = acc if is_acc else ink
            if top_txt:
                d.text((px, top_y), top_txt, fill=col, font=f_top, anchor="mm")
            if bot_txt:
                d.text((px, bot_y), bot_txt, fill=col, font=f_bot, anchor="mm")

        im.resize((out_w, out_h), Image.Resampling.LANCZOS).save(OUT_DIR / fname)

    # 1. Valves rear (EXACT AmpRearSilk: 0.274 x 0.047)
    _build_rear("rear_valves.png", 0.274, 0.047, "", [
        (-0.108, "IN L", "RCA", False), (-0.088, "IN R", "RCA", False),
        (-0.064, "GND", "", True),
        (-0.032, "SPK L-", "8Ω", False), (-0.010, "SPK L+", "8Ω", True),
        (0.016,  "SPK R-", "8Ω", False), (0.038,  "SPK R+", "8Ω", True),
        (0.068,  "FUSE", "T2A", True),   (0.106,  "AC MAINS", "230V~", True),
    ], top_frac=0.11, bot_frac=0.10)

    # 2. Tape Deck rear (EXACT TapeRearSilk: 0.310 x 0.041)
    _build_rear("rear_tape.png", 0.310, 0.041, "", [
        (-0.130, "IN 1", "", False), (-0.110, "IN 2", "", False),
        (-0.090, "IN 3", "", False), (-0.070, "IN 4", "", False),
        (-0.038, "OUT 1", "", False), (-0.018, "OUT 2", "", False),
        (0.002,  "OUT 3", "", False), (0.022,  "OUT 4", "", False),
        (0.056,  "REMOTE", "TRS", False), (0.086, "FUSE", "T1.6A", True), (0.124, "AC MAINS", "230V~", True),
    ], top_frac=0.11, bot_frac=0.10)

    # 3. Vinyl rear (EXACT VinylRearSilk: 0.168 x 0.022, centered at x = -0.020; compact top strip clear of VinylIEC!)
    _build_rear("rear_vinyl.png", 0.168, 0.022, "", [
        (-0.076, "L", "", False), (-0.056, "R", "", False),
        (-0.030, "GND", "", True), (0.028, "AC 230V~", "", True),
    ], plate_cx=-0.020, top_frac=0.11, font_scale=0.86)

    # 4. Preamp rear (EXACT PreRearSilk: 0.248 x 0.068; bot_frac=0.155 keeps BAL cleanly below scale=0.78 XLR plates!)
    _build_rear("rear_preamp.png", 0.248, 0.068, "", [
        (-0.090, "LINE IN", "BAL", False), (-0.046, "LINE OUT", "BAL", False),
        (0.004,  "DIRECT", "TRS", False),  (0.044,  "FUSE", "T1A", True), (0.090, "AC MAINS", "230V~", True),
    ], serial="MIBOX 1073  •  230V~ 50/60Hz  •  CE  •  S/N 0428",
       top_frac=0.095, bot_frac=0.155, font_scale=0.92)

    # 5. DI Box rear (EXACT DIRearSilk: 0.200 x 0.048; top/bot cleanly outside scale=0.68 DIXlrOutPlate!)
    _build_rear("rear_dibox.png", 0.200, 0.048, "", [
        (-0.046, "XLR OUT", "PIN 2+", True), (0.026, "LINK", "1/4\" TRS", False), (0.072, "CHASSIS", "GND", True),
    ], top_frac=0.095, bot_frac=0.095, font_scale=0.90)

    # 6. Transformer rear (EXACT XfRearSilk: 0.236 x 0.045; top/bot cleanly outside scale=0.64 XLR plates!)
    _build_rear("rear_xfmr.png", 0.236, 0.045, "", [
        (-0.086, "IN L", "XLR", False), (-0.044, "IN R", "XLR", False),
        (0.0,    "GND", "LIFT", True),
        (0.044,  "OUT L", "XLR", True), (0.086,  "OUT R", "XLR", True),
    ], top_frac=0.095, bot_frac=0.095, font_scale=0.88)

    # 7. Transistor rear (EXACT TrRearSilk: 0.252 x 0.048; bot cleanly below TrIECHousing!)
    _build_rear("rear_transistor.png", 0.252, 0.048, "", [
        (-0.096, "IN L", "TRS", False), (-0.066, "IN R", "TRS", False),
        (-0.024, "OUT L", "TRS", False), (0.006, "OUT R", "TRS", False),
        (0.046,  "FUSE", "T1A", True),   (0.092, "AC MAINS", "230V~", True),
    ], top_frac=0.095, bot_frac=0.095, font_scale=0.92)

    # 8a. Amp & Cab Head rear (EXACT HeadRearSilk: 0.272 x 0.041)
    _build_rear("rear_ampcab_head.png", 0.272, 0.041, "", [
        (-0.088, "SPK 8Ω", "OUT 1", True), (-0.056, "SPK 16Ω", "OUT 2", True),
        (0.0,    "CUSTOM 50W", "CE • S/N 0504", False),
        (0.052,  "FUSE", "T2A", True),     (0.098,  "AC MAINS", "230V~", True),
    ], top_frac=0.105, bot_frac=0.105)

    # 8b. Amp & Cab Cabinet jack dish (EXACT CabJackSilk: 0.064 x 0.040; IN/LINK cleanly above CabJack_Wash!)
    _build_rear("rear_ampcab_cab.png", 0.064, 0.040, "4×12  •  8Ω", [
        (-0.015, "IN", "", True), (0.015, "LINK", "", False),
    ], serial="240W RMS", top_frac=0.175, font_scale=0.84)

    # 9. Wavefolder WF-259 rear (EXACT WFRearSilk: 0.244 x 0.056)
    _build_rear("rear_fold.png", 0.244, 0.056, "", [
        (-0.088, "AUDIO IN", "BAL", False), (-0.042, "FOLD OUT", "BAL", True),
        (0.006,  "CV FOLD", "TRS", False),  (0.046,  "FUSE", "T1A", True), (0.090, "AC MAINS", "230V~", True),
    ], serial="MIBOX WF-259  •  WEST-COAST  •  230V~  •  S/N 0259",
       top_frac=0.095, bot_frac=0.165, font_scale=0.90)

    # 10. Glass CR-1 rear (EXACT CRRearSilk: 0.248 x 0.048)
    _build_rear("rear_glass.png", 0.248, 0.048, "", [
        (-0.096, "IN L", "TRS", False), (-0.066, "IN R", "TRS", False),
        (-0.024, "OUT L", "TRS", True), (0.006,  "OUT R", "TRS", True),
        (0.048,  "FUSE", "T1A", True),  (0.092,  "AC MAINS", "230V~", True),
    ], top_frac=0.095, bot_frac=0.095, font_scale=0.90)

    # 11. Digital AD-12 rear (EXACT ADRearSilk: 0.248 x 0.050)
    _build_rear("rear_digital.png", 0.248, 0.050, "", [
        (-0.092, "AES/EBU", "XLR", True), (-0.046, "IN L/R", "TRS", False),
        (-0.014, "OUT L/R", "TRS", False), (0.018, "WC OUT", "75Ω", False),
        (0.052,  "FUSE", "T1A", True),    (0.094,  "AC MAINS", "230V~", True),
    ], top_frac=0.095, bot_frac=0.095, font_scale=0.88)


def make_component_markings() -> None:
    """Authentic silkscreen/laser markings directly on individual tubes, transformers & transistors."""
    # 1. All 14 individual tube glass/shield stamps (1024x320 transparent RGBA; centered at u=0.25 & u=0.75)
    tube_stamps = [
        ("12ax7",  "12AX7",   "ECC83 • DUAL TRIODE", (244, 232, 206, 238)),
        ("ecc82",  "ECC82",   "12AU7 • LOW GAIN",    (244, 232, 206, 238)),
        ("6sn7",   "6SN7-GT", "OCTAL DUAL TRIODE",   (246, 236, 212, 240)),
        ("6l6",    "6L6-GC",  "BEAM POWER TETRODE",  (248, 236, 204, 240)),
        ("el34",   "EL34",    "6CA7 • POWER PENTODE",(248, 232, 192, 242)),
        ("300b",   "300B",    "DIRECT TRIODE • 8W",  (244, 204, 110, 244)),
        ("kt88",   "KT88",    "6550 • HI-FI POWER",  (248, 236, 208, 242)),
        ("2a3",    "2A3",     "DHT POWER TRIODE",    (242, 204, 116, 242)),
        ("ef86",   "EF86",    "SHIELDED PENTODE",    (24,  26,  32,  245)),
        ("6sj7",   "6SJ7",    "METAL PENTODE",       (234, 238, 244, 245)),
        ("12by7",  "12BY7A",  "VIDEO PENTODE",       (244, 232, 206, 238)),
        ("6au6",   "6AU6",    "SHARP-CUTOFF",        (244, 232, 206, 238)),
        ("12at7",  "12AT7",   "ECC81 • DRIVER",      (244, 232, 206, 238)),
        ("12au7",  "12AU7A",  "MEDIUM-MU TRIODE",    (244, 232, 206, 238)),
    ]
    for slug, code, sub, fg in tube_stamps:
        w, h = 1024, 320
        im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        for cx in (256, 768):
            # Vintage diamond/shield crest + crisp silkscreen designation
            d.polygon([(cx, 38), (cx + 108, 66), (cx, 94), (cx - 108, 66)], outline=fg, width=4)
            d.text((cx, 66), "MiBoX", fill=fg, font=font(28, bold=True), anchor="mm")
            d.text((cx, 158), code, fill=fg, font=font(76, bold=True), anchor="mm")
            d.line((cx - 140, 212, cx + 140, 212), fill=fg, width=4)
            d.text((cx, 248), sub, fill=fg, font=mono(24, bold=True), anchor="mm")
        im.save(OUT_DIR / f"tube_glass_{slug}.png")

    def _draw_xfmr_symbol(d: ImageDraw.ImageDraw, cx: int, cy: int, sc_px: int, col: tuple[int, int, int, int]) -> None:
        # Clean schematic symbol: left coil (3 loops) | twin vertical core bars | right coil (3 loops)
        r = sc_px
        lw = max(3, sc_px // 5)
        for i in (-1, 0, 1):
            yy = cy + i * (r * 2)
            d.arc((cx - r * 3 - r, yy - r, cx - r * 3 + r, yy + r), start=-90, end=90, fill=col, width=lw)
            d.arc((cx + r * 3 - r, yy - r, cx + r * 3 + r, yy + r), start=90, end=270, fill=col, width=lw)
        d.line((cx - r // 2, cy - r * 3, cx - r // 2, cy + r * 3), fill=col, width=lw)
        d.line((cx + r // 2, cy - r * 3, cx + r // 2, cy + r * 3), fill=col, width=lw)
        # Lead lines out to pin numbers
        for sy in (-3, 3):
            d.line((cx - r * 5, cy + sy * r, cx - r * 3, cy + sy * r), fill=col, width=lw)
            d.line((cx + r * 3, cy + sy * r, cx + r * 5, cy + sy * r), fill=col, width=lw)

    # 2a. Jensen JT-11P cylindrical wrap stamp (black technical ink on spun Mu-Metal)
    im = Image.new("RGBA", (1024, 512), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    ink_j = (22, 24, 28, 242)
    for cx in (256, 768):
        d.rounded_rectangle((cx - 170, 58, cx + 170, 454), radius=18, outline=ink_j, width=6)
        d.text((cx, 114), "JENSEN", fill=ink_j, font=font(56, bold=True), anchor="mm")
        d.line((cx - 140, 152, cx + 140, 152), fill=ink_j, width=4)
        d.text((cx, 198), "JT-11P-1", fill=ink_j, font=mono(48, bold=True), anchor="mm")
        d.text((cx, 248), "1:1  LINE INPUT", fill=ink_j, font=mono(26, bold=True), anchor="mm")
        _draw_xfmr_symbol(d, cx, 344, 18, ink_j)
        d.text((cx, 424), "MU-METAL SHIELDED", fill=ink_j, font=mono(20, bold=True), anchor="mm")
    im.save(OUT_DIR / "xfmr_jensen_decal.png")

    # 2b. Cinemag CM-7510 front matte-black can stamp (crisp silver-white silkscreen)
    im = Image.new("RGBA", (1024, 1024), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    ink_c = (232, 236, 242, 236)
    acc_c = (226, 178, 78, 240)
    d.rounded_rectangle((96, 120, 928, 904), radius=28, outline=ink_c, width=10)
    d.text((512, 226), "CINEMAG", fill=acc_c, font=font(96, bold=True), anchor="mm")
    d.line((164, 300, 860, 300), fill=ink_c, width=6)
    d.text((512, 396), "CM-7510", fill=ink_c, font=mono(88, bold=True), anchor="mm")
    d.text((512, 488), "600 : 600 Ω  STUDIO LINE", fill=ink_c, font=mono(40, bold=True), anchor="mm")
    _draw_xfmr_symbol(d, 512, 668, 34, ink_c)
    d.text((512, 838), "CANOGA PARK • USA", fill=ink_c, font=mono(32, bold=True), anchor="mm")
    im.save(OUT_DIR / "xfmr_cinemag_decal.png")

    # 2c. Sowter 4381 vintage etched brass top cap stamp
    im = Image.new("RGBA", (1024, 1024), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    ink_s = (36, 26, 14, 235)
    d.rounded_rectangle((112, 112, 912, 912), radius=34, outline=ink_s, width=10)
    d.rounded_rectangle((134, 134, 890, 890), radius=24, outline=ink_s, width=4)
    d.text((512, 252), "SOWTER", fill=ink_s, font=font(104, bold=True), anchor="mm")
    d.text((512, 354), "TRANSFORMERS", fill=ink_s, font=mono(44, bold=True), anchor="mm")
    d.line((190, 412, 834, 412), fill=ink_s, width=6)
    d.text((512, 516), "TYPE  4381", fill=ink_s, font=mono(82, bold=True), anchor="mm")
    _draw_xfmr_symbol(d, 512, 682, 28, ink_s)
    d.text((512, 828), "IPSWICH • ENGLAND", fill=ink_s, font=mono(36, bold=True), anchor="mm")
    im.save(OUT_DIR / "xfmr_sowter_decal.png")

    # 3a. OC71 vintage Mullard white/cream paint stamp
    im = Image.new("RGBA", (512, 256), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    ink_o = (244, 236, 212, 240)
    for cx in (128, 384):
        d.text((cx, 92), "OC71", fill=ink_o, font=mono(58, bold=True), anchor="mm")
        d.text((cx, 162), "Ge PNP", fill=ink_o, font=mono(32, bold=True), anchor="mm")
    im.save(OUT_DIR / "tr_oc71_mark.png")

    # 3b. AF126 dark etched gold TO-3 top cap stamp
    im = Image.new("RGBA", (512, 512), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    ink_a = (32, 24, 12, 238)
    d.ellipse((28, 28, 484, 484), outline=ink_a, width=8)
    d.text((256, 178), "AF126", fill=ink_a, font=mono(86, bold=True), anchor="mm")
    d.line((100, 246, 412, 246), fill=ink_a, width=6)
    d.text((256, 314), "Ge  RF", fill=ink_a, font=mono(52, bold=True), anchor="mm")
    d.text((256, 382), "MIBOX", fill=ink_a, font=mono(36, bold=True), anchor="mm")
    im.save(OUT_DIR / "tr_af126_mark.png")

    # 3c. 2N3906 laser-etched white epoxy TO-220 marking
    im = Image.new("RGBA", (512, 512), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    ink_n = (224, 228, 236, 232)
    d.text((256, 152), "2N3906", fill=ink_n, font=mono(84, bold=True), anchor="mm")
    d.text((256, 256), "Si  PNP", fill=ink_n, font=mono(52, bold=True), anchor="mm")
    d.line((88, 320, 424, 320), fill=ink_n, width=5)
    d.text((256, 388), "E    B    C", fill=ink_n, font=mono(48, bold=True), anchor="mm")
    im.save(OUT_DIR / "tr_2n3906_mark.png")


def make_sat_trio_textures() -> None:
    """Original CC0-1.0 2048px silkscreens, CRT graticule, optical bench scale, and
    detailed DAC PCB textures for satFold (WF-259), satGlass (CR-1), and satDigital (AD-12)."""
    S = 2
    PW, PH, IW, IH = 0.266, 0.072, 2048 * S, 554 * S
    px_per_m = IW / PW

    def _base_plate(bg: tuple[int, int, int, int]) -> tuple[Image.Image, ImageDraw.ImageDraw]:
        im = Image.new("RGBA", (IW, IH), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, IH, 2 * S):
            dl = ((y // S) * 13) % 7 - 3
            d.line((0, y, IW, y), fill=tuple(max(0, min(255, bg[k] + dl)) for k in range(3)) + (255,), width=S)
        return im, d

    def _draw_ticks(d: ImageDraw.ImageDraw, cx: float, cy: float, r_in: float, r_out: float,
                    n: int, ink, acc, hot_from: int = 99) -> None:
        # Clean upper-hemisphere studio arc (-60..+60 deg) 100% visible from hero camera!
        for i in range(n):
            deg = -60.0 + i * (120.0 / max(1, n - 1))
            rad = math.radians(deg - 90.0)
            col = acc if i >= hot_from else ink
            w = (3 if i % 2 == 0 else 2) * S
            d.line((cx + r_in * math.cos(rad), cy + r_in * math.sin(rad),
                    cx + r_out * math.cos(rad), cy + r_out * math.sin(rad)), fill=col, width=w)

    # 1. WF-259 West-Coast Wavefolder (deep studio contrast on light themes!)
    for fn, bg, ink, acc, acc2 in (
        ("fold_face_dark.png",  (22, 24, 32, 255),    (242, 244, 248, 255), (234, 88, 62, 255),  (56, 189, 248, 255)),
        ("fold_face_light.png", (196, 190, 178, 255), (10, 12, 16, 255),    (142, 24, 14, 255),  (12, 68, 112, 255)),
    ):
        im, d = _base_plate(bg)
        d.rectangle((74 * S, 16 * S, IW - 74 * S, IH - 12 * S), outline=ink, width=4 * S)
        d.text((IW // 2, 46 * S), "MIBOX  WF-259  WEST-COAST  WAVEFOLDER", fill=ink, font=font(30 * S, bold=True), anchor="mm")
        for xm, lbl, col in ((-0.094, "FOLD", acc), (-0.044, "SYM", acc2), (0.006, "SHAPE", ink)):
            cx, cy = _plane_px(PW, PH, IW, IH, xm, -0.004)
            _draw_ticks(d, cx, cy, 0.0172 * px_per_m, 0.0192 * px_per_m, 7, ink, col, hot_from=5)
            d.text((cx, IH - 46 * S), lbl, fill=col if lbl != "SHAPE" else ink, font=font(24 * S, bold=True), anchor="mm")
        sx, _ = _plane_px(PW, PH, IW, IH, 0.056, -0.004)
        d.text((sx, 110 * S), "SCOPE", fill=acc2, font=mono(19 * S, bold=True), anchor="mm")
        px, _ = _plane_px(PW, PH, IW, IH, 0.104, -0.004)
        d.text((px, 110 * S), "PATCH", fill=acc, font=mono(19 * S, bold=True), anchor="mm")
        d.text((px, IH - 46 * S), "PATCH BAY", fill=ink, font=mono(17 * S, bold=True), anchor="mm")
        im.resize((2048, 554), Image.Resampling.LANCZOS).save(OUT_DIR / fn)

    # 1b. WF-259 CRT oscilloscope phosphor graticule + crisp glowing folded-sine trace (4x supersampled -> 512 x 312)
    SC_G = 2
    gw, gh = 512 * SC_G, 312 * SC_G
    gim = Image.new("RGBA", (gw, gh), (8, 32, 22, 255))
    gd = ImageDraw.Draw(gim)
    for y in range(gh):
        v_d = ((y / gh) - 0.5) * 2.0
        g_v = max(14, int(44 - 20 * v_d * v_d))
        gd.line((0, y, gw, y), fill=(6, g_v, int(g_v * 0.65), 255))
    # Subtle low-contrast internal graticule grid cleanly inset inside CRT bezel
    for xi in range(1, 8):
        x = int(xi * gw / 8)
        gd.line((x, 22 * SC_G, x, gh - 22 * SC_G), fill=(18, 66, 42, 255), width=2)
    for yi in range(1, 6):
        y = int(yi * gh / 6)
        gd.line((22 * SC_G, y, gw - 22 * SC_G, y), fill=(18, 66, 42, 255), width=2)
    # Glowing West-Coast folded sine waveform + soft phosphor halo
    wpts = []
    for i in range(160):
        t = i / 159.0
        x = int((0.08 + t * 0.84) * gw)
        s_raw = 2.6 * math.sin(t * math.pi * 2.0)
        # Triangle-fold waveshaper characteristic!
        folded = math.sin(s_raw * 1.35) * 0.72 + 0.25 * math.sin(s_raw * 2.7)
        y = int(gh * (0.5 - 0.34 * folded))
        wpts.append((x, y))
    gd.line(wpts, fill=(32, 168, 96, 255), width=14 * SC_G, joint="curve")
    gd.line(wpts, fill=(84, 245, 152, 255), width=7 * SC_G, joint="curve")
    gd.line(wpts, fill=(210, 255, 228, 255), width=3 * SC_G, joint="curve")
    gim.resize((512, 312), Image.Resampling.LANCZOS).save(OUT_DIR / "fold_crt_graticule.png")

    # 2. CR-1 Optical Crystal Saturator (crisp high-contrast ink on light ivory/whiteMonster!)
    for fn, bg, ink, acc in (
        ("glass_face_dark.png",  (18, 24, 34, 255),    (240, 246, 252, 255), (104, 212, 255, 255)),
        ("glass_face_light.png", (198, 194, 184, 255), (10, 14, 20, 255),    (12, 74, 126, 255)),
    ):
        im, d = _base_plate(bg)
        d.rectangle((74 * S, 16 * S, IW - 74 * S, IH - 12 * S), outline=acc, width=5 * S)
        d.text((IW // 2, 46 * S), "MIBOX  CR-1  OPTICAL  CRYSTAL  SATURATOR", fill=ink, font=font(30 * S, bold=True), anchor="mm")
        for xm, lbl in ((-0.088, "DRIVE"), (-0.022, "PRISM"), (0.044, "TONE")):
            cx, cy = _plane_px(PW, PH, IW, IH, xm, -0.004)
            _draw_ticks(d, cx, cy, 0.0172 * px_per_m, 0.0192 * px_per_m, 7, ink, acc, hot_from=5)
            d.text((cx, IH - 46 * S), lbl, fill=ink, font=font(24 * S, bold=True), anchor="mm")
        bx, _ = _plane_px(PW, PH, IW, IH, 0.098, -0.004)
        d.text((bx, IH - 46 * S), "OPTICAL", fill=acc, font=mono(21 * S, bold=True), anchor="mm")
        im.resize((2048, 554), Image.Resampling.LANCZOS).save(OUT_DIR / fn)

    # 2b. CR-1 Optical Bench laser-etched millimeter alignment ruler plates (silver for dark themes + dark graphite for light themes!)
    bw, bh = 1536, 742
    for bfn, b_rgb, ink_b, subtle_b, axis_b in (
        ("glass_bench.png",      (176, 184, 196), (42, 52, 66, 215),   (154, 162, 174, 180), (148, 164, 180, 170)),
        ("glass_bench_dark.png", (32, 38, 48),    (218, 228, 240, 225),(62, 72, 86, 180),   (76, 128, 166, 185)),
    ):
        bim = Image.new("RGBA", (bw, bh), b_rgb + (255,))
        bd = ImageDraw.Draw(bim)
        for y in range(0, bh, 3):
            dl = (y * 13) % 7 - 3
            bd.line((0, y, bw, y), fill=(max(0, min(255, b_rgb[0] + dl)), max(0, min(255, b_rgb[1] + dl)), max(0, min(255, b_rgb[2] + dl)), 255))
        bd.rectangle((22, 22, bw - 23, bh - 23), outline=subtle_b, width=4)
        bd.line((96, bh // 2, bw - 96, bh // 2), fill=axis_b, width=3)
        for ti in range(37):
            x = 128 + int(ti * (bw - 256) / 36)
            h_tk = 18 if ti % 4 == 0 else 10
            bd.line((x, bh - 56 - h_tk, x, bh - 56), fill=subtle_b, width=2)
        bd.text((bw // 2, bh - 118), "OPTICAL  BENCH  ·  BK7  CROWN  nD = 1.520", fill=ink_b, font=mono(26, bold=True), anchor="mm")
        bim.save(OUT_DIR / bfn)

    # 3. AD-12 Vintage Studio PCM Converter (deep forest-teal accents on light themes!)
    for fn, bg, ink, acc in (
        ("digital_face_dark.png",  (24, 26, 30, 255),    (238, 242, 246, 255), (52, 211, 153, 255)),
        ("digital_face_light.png", (194, 192, 186, 255), (10, 12, 16, 255),    (8, 86, 60, 255)),
    ):
        im, d = _base_plate(bg)
        d.rectangle((74 * S, 16 * S, IW - 74 * S, IH - 12 * S), outline=ink, width=4 * S)
        d.text((IW // 2, 46 * S), "MIBOX  AD-12  STUDIO  PCM  CONVERTER", fill=ink, font=font(30 * S, bold=True), anchor="mm")
        mx, _ = _plane_px(PW, PH, IW, IH, -0.056, -0.002)
        d.text((mx, 108 * S), "QUANTIZE METER", fill=acc, font=mono(19 * S, bold=True), anchor="mm")
        d.text((mx, IH - 46 * S), "16-12-8 BIT PCM", fill=ink, font=mono(20 * S, bold=True), anchor="mm")
        kx, _ = _plane_px(PW, PH, IW, IH, 0.044, -0.002)
        d.text((kx, IH - 46 * S), "BIT DEPTH  /  MODE", fill=ink, font=font(21 * S, bold=True), anchor="mm")
        cx, _ = _plane_px(PW, PH, IW, IH, 0.104, -0.002)
        d.text((cx, IH - 46 * S), "CLOCK", fill=acc, font=mono(21 * S, bold=True), anchor="mm")
        im.resize((2048, 554), Image.Resampling.LANCZOS).save(OUT_DIR / fn)

    # 3a. AD-12 internal quantize meter dB scale strip (1024x224 -> exact 0.110x0.024m inside meter window!)
    mw_px, mh_px = 1024, 224
    mim = Image.new("RGBA", (mw_px, mh_px), (12, 14, 18, 255))
    md = ImageDraw.Draw(mim)
    for ti, lbl in enumerate(("-48", "-36", "-24", "-18", "-12", "-6", "-3", "0dB")):
        tx = int(84 + ti * (mw_px - 168) / 7.0)
        col_m = (224, 72, 52, 240) if ti >= 6 else ((226, 178, 66, 230) if ti == 5 else (112, 212, 168, 220))
        md.text((tx, mh_px - 26), lbl, fill=col_m, font=mono(22, bold=True), anchor="mm")
    mim.save(OUT_DIR / "digital_meter_scale.png")

    # 3a2. AD-12 engraved square keycap legends (`16`, `12`, `8`, `S&H`, 256x256 exact 1:1 AR!)
    for ki, (klbl, kbg, kfg) in enumerate((
        ("16",  (196, 152, 68, 255),  (22, 16, 8, 255)),
        ("12",  (184, 188, 194, 255), (18, 20, 24, 255)),
        ("8",   (184, 188, 194, 255), (18, 20, 24, 255)),
        ("S&H", (184, 188, 194, 255), (14, 74, 54, 255)),
    )):
        kim = Image.new("RGBA", (256, 256), kbg)
        kd = ImageDraw.Draw(kim)
        kd.text((128, 128), klbl, fill=kfg, font=font(96 if len(klbl) <= 2 else 74, bold=True), anchor="mm")
        kim.save(OUT_DIR / f"digital_key_{ki}.png")

    # 3b. 5 Detailed DAC / IC Cartridge PCBs (exact 0.200 x 0.108 m -> 1024 x 554)
    # Authentic dark solder-masked copper bus traces + single crisp hero-visible silkscreen model designator!
    pcb_specs = (
        ("digital_pcb_0.png", (16, 40, 88, 255),  (22, 50, 102, 255),  "PCM63P-K"),
        ("digital_pcb_1.png", (18, 72, 34, 255),  (24, 86, 42, 255),   "AD574A-12"),
        ("digital_pcb_2.png", (38, 40, 46, 255),  (48, 52, 60, 255),   "DAC0800"),
        ("digital_pcb_3.png", (98, 56, 20, 255),  (114, 68, 28, 255),  "CRUSH-V3"),
        ("digital_pcb_4.png", (14, 66, 76, 255),  (20, 80, 92, 255),   "LF398-SH"),
    )
    pw_px, ph_px = 1024, 554
    for fn, pbg, trc, hdr in pcb_specs:
        pim = Image.new("RGBA", (pw_px, ph_px), pbg)
        pd = ImageDraw.Draw(pim)
        for x in range(0, pw_px, 12):
            pd.line((x, 0, x, ph_px), fill=(min(255, pbg[0] + 4), min(255, pbg[1] + 4), min(255, pbg[2] + 4), 255))
        # Subtle under-mask copper bus traces (low contrast so they read as solder-masked copper, never false text!)
        for gi in range(16):
            gx = 92 + gi * 56
            pd.line((gx, ph_px - 36, gx, ph_px - 102, gx + (16 if gi < 8 else -16), ph_px - 150, gx + (16 if gi < 8 else -16), 88),
                    fill=trc, width=6, joint="curve")
        for ry in (76, 132, 386, 434):
            pd.line((58, ry, pw_px - 58, ry), fill=trc, width=5)
        # Subtle border + single crisp open-lane silkscreen model designator in front-right open corner (x=+0.008, y=-0.024 -> 100% hero visible!)
        pd.rectangle((22, 22, pw_px - 23, ph_px - 23), outline=trc, width=3)
        silk_p = (228, 236, 232, 235)
        pd.text((int(pw_px * 0.56), int(ph_px * 0.72)), hdr, fill=silk_p, font=mono(24, bold=True), anchor="mm")
        pim.save(OUT_DIR / fn)


def main() -> None:
    import sys
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    if "--sat-trio" in sys.argv:
        make_sat_trio_textures()
        print(f"Generated 6 sat-trio silkscreen textures in {OUT_DIR}")
        return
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
    make_transistor_pcb_texture()
    make_rear_panel_textures()
    make_component_markings()
    make_sat_trio_textures()
    files = sorted(OUT_DIR.glob("*.png"))
    print(f"Generated {len(files)} original CC0-1.0 textures in {OUT_DIR}")


if __name__ == "__main__":
    main()
