"""
Tao bo 6 file .gif hoat anh 240x240 sieu net (2x supersampling) luu thang vao proj_6/data/
Chay: python make_gif_pack.py
"""

import math
from pathlib import Path
from PIL import Image, ImageDraw

DATA_DIR = Path(__file__).parent / "data"
DATA_DIR.mkdir(parents=True, exist_ok=True)


def save_gif(frames_rgb, out_path: Path, duration_ms: int = 45, colors: int = 96):
    pal_frames = [
        f.resize((240, 240), Image.Resampling.LANCZOS).convert(
            "P", palette=Image.Palette.ADAPTIVE, colors=colors
        )
        for f in frames_rgb
    ]
    pal_frames[0].save(
        out_path,
        save_all=True,
        append_images=pal_frames[1:],
        duration=duration_ms,
        loop=0,
        optimize=True,
    )
    print(f"[OK] {out_path.name:20s} ({len(pal_frames)} frames, {out_path.stat().st_size/1024:.1f} KB)")


def draw_anker_head(dr: ImageDraw.ImageDraw, cx, cy, s, eye_mode="normal", look_x=0, look_y=0, blink=1.0):
    rx, ry = int(88 * s), int(68 * s)
    dr.ellipse((cx - rx - 4, cy - ry - 2, cx + rx + 4, cy + ry + 6), fill=(45, 115, 165))
    dr.ellipse((cx - rx, cy - ry, cx + rx, cy + ry), fill=(215, 240, 255))
    # Gloss highlight
    dr.ellipse(
        (cx - int(rx * 0.65), cy - int(ry * 0.85), cx + int(rx * 0.45), cy - int(ry * 0.25)),
        fill=(255, 255, 255),
    )
    # Black visor
    vx, vy = int(rx * 0.78), int(ry * 0.62)
    vcy = cy + int(6 * s)
    dr.ellipse((cx - vx, vcy - vy, cx + vx, vcy + vy), fill=(10, 16, 28), outline=(55, 95, 140), width=4)

    ex = int(28 * s)
    lx, rxp = cx - ex + int(look_x * s), cx + ex + int(look_x * s)
    ey = vcy + int(look_y * s)

    if eye_mode == "happy":
        er = max(10, int(18 * s))
        dr.arc((lx - er, ey - er + 8, lx + er, ey + er + 8), 200, 340, fill=(0, 240, 255), width=max(5, int(9 * s)))
        dr.arc((rxp - er, ey - er + 8, rxp + er, ey + er + 8), 200, 340, fill=(0, 240, 255), width=max(5, int(9 * s)))
    elif eye_mode == "wink":
        ew, eh = max(10, int(22 * s)), max(6, int(32 * s * blink))
        dr.rounded_rectangle((lx - ew // 2, ey - eh // 2, lx + ew // 2, ey + eh // 2), radius=ew // 2, fill=(0, 240, 255))
        er = max(10, int(18 * s))
        dr.arc((rxp - er, ey - er + 8, rxp + er, ey + er + 8), 200, 340, fill=(0, 240, 255), width=max(5, int(9 * s)))
    else:
        ew, eh = max(10, int(22 * s)), max(6, int(32 * s * blink))
        dr.rounded_rectangle((lx - ew // 2, ey - eh // 2, lx + ew // 2, ey + eh // 2), radius=ew // 2, fill=(0, 240, 255))
        dr.rounded_rectangle((rxp - ew // 2, ey - eh // 2, rxp + ew // 2, ey + eh // 2), radius=ew // 2, fill=(0, 240, 255))
        if blink > 0.5:
            dr.ellipse((lx - 5, ey - eh // 4 - 4, lx + 3, ey - eh // 4 + 4), fill=(255, 255, 255))
            dr.ellipse((rxp - 5, ey - eh // 4 - 4, rxp + 3, ey - eh // 4 + 4), fill=(255, 255, 255))


def make_01_anker_float():
    frames = []
    n = 28
    for i in range(n):
        t = i / n
        ang = t * 2 * math.pi
        im = Image.new("RGB", (480, 480), (0, 0, 0))
        dr = ImageDraw.Draw(im)
        dr.ellipse((6, 6, 474, 474), outline=(0, 110, 95), width=6)

        # Bubbles
        for b in range(6):
            p = (t + b * 0.17) % 1.0
            bx = 100 + b * 56 + int(math.sin(ang + b) * 14)
            by = int(380 - p * 280)
            br = 5 + (b % 3) * 3
            dr.ellipse((bx - br, by - br, bx + br, by + br), outline=(0, 220, 200), width=3)

        # Progress bar
        dr.rounded_rectangle((80, 286, 400, 326), radius=20, fill=(14, 38, 32), outline=(0, 235, 165), width=4)
        fill_w = int(60 + (math.sin(ang) * 0.5 + 0.5) * 244)
        dr.rounded_rectangle((88, 294, 88 + fill_w, 318), radius=12, fill=(0, 235, 145))
        shim = 94 + int((t * 2.0 % 1.0) * max(20, fill_w - 30))
        dr.rounded_rectangle((shim, 296, min(88 + fill_w, shim + 28), 316), radius=8, fill=(185, 255, 235))

        # Floating robot
        blink = 0.2 if i in (13, 14) else 1.0
        draw_anker_head(dr, 290 + int(math.cos(ang) * 14), 210 + int(math.sin(ang) * 18), 0.95, "normal", math.sin(ang) * 8, -2, blink)
        frames.append(im)
    save_gif(frames, DATA_DIR / "01_anker_float.gif", 45, 96)


def make_02_anker_hi():
    frames = []
    n = 28
    for i in range(n):
        t = i / n
        ang = t * 2 * math.pi
        im = Image.new("RGB", (480, 480), (0, 0, 0))
        dr = ImageDraw.Draw(im)
        dr.ellipse((6, 6, 474, 474), outline=(0, 120, 200), width=6)

        # Sparkles
        for sx, sy, ph in [(105, 115, 0.0), (225, 95, 1.5), (145, 285, 3.0)]:
            r = 8 + int(abs(math.sin(ang + ph)) * 14)
            dr.line((sx - r, sy, sx + r, sy), fill=(255, 225, 70), width=4)
            dr.line((sx, sy - r, sx, sy + r), fill=(255, 225, 70), width=4)

        # "Hi" stylized block letters
        hy = 180 + int(math.sin(ang) * 10)
        # H
        dr.rounded_rectangle((90, hy - 42, 108, hy + 42), radius=8, fill=(255, 255, 255))
        dr.rounded_rectangle((146, hy - 42, 164, hy + 42), radius=8, fill=(255, 255, 255))
        dr.rounded_rectangle((96, hy - 8, 158, hy + 10), radius=6, fill=(255, 255, 255))
        # i
        dr.ellipse((182, hy - 44, 202, hy - 24), fill=(0, 230, 255))
        dr.rounded_rectangle((184, hy - 14, 200, hy + 42), radius=8, fill=(255, 255, 255))

        mode = "wink" if 14 <= i <= 21 else "happy"
        draw_anker_head(dr, 310 + int(math.sin(ang) * 10), 295 + int(math.cos(ang) * 10), 1.35, mode, -10, -4, 1.0)
        frames.append(im)
    save_gif(frames, DATA_DIR / "02_anker_hi.gif", 45, 96)


def make_03_arc_reactor():
    frames = []
    n = 24
    for i in range(n):
        ang_deg = (i / n) * 360.0
        im = Image.new("RGB", (480, 480), (4, 8, 18))
        dr = ImageDraw.Draw(im)
        # Outer rotating HUD segments
        for k in range(3):
            a0 = ang_deg + k * 120
            dr.arc((20, 20, 460, 460), a0, a0 + 75, fill=(0, 220, 255), width=14)
        for k in range(4):
            a0 = -ang_deg * 1.5 + k * 90
            dr.arc((64, 64, 416, 416), a0, a0 + 50, fill=(0, 140, 255), width=10)
        # 10 radial coils
        for k in range(10):
            rad = math.radians(k * 36 + ang_deg * 0.5)
            x1, y1 = 240 + int(math.cos(rad) * 115), 240 + int(math.sin(rad) * 115)
            x2, y2 = 240 + int(math.cos(rad) * 155), 240 + int(math.sin(rad) * 155)
            dr.line((x1, y1, x2, y2), fill=(120, 240, 255), width=8)
        # Pulsing core
        pulse = int(math.sin(math.radians(ang_deg)) * 12)
        dr.ellipse((150 - pulse, 150 - pulse, 330 + pulse, 330 + pulse), fill=(0, 120, 190))
        dr.ellipse((175 - pulse // 2, 175 - pulse // 2, 305 + pulse // 2, 305 + pulse // 2), fill=(120, 245, 255))
        dr.ellipse((202, 202, 278, 278), fill=(255, 255, 255))
        frames.append(im)
    save_gif(frames, DATA_DIR / "03_arc_reactor.gif", 40, 64)


def make_04_cute_cat():
    frames = []
    n = 26
    for i in range(n):
        ang = (i / n) * 2 * math.pi
        im = Image.new("RGB", (480, 480), (14, 8, 22))
        dr = ImageDraw.Draw(im)
        dr.ellipse((6, 6, 474, 474), outline=(255, 110, 180), width=6)

        bob = int(math.sin(ang) * 10)
        ear_w = int(math.sin(ang * 2) * 8)
        # Ears
        dr.polygon([(115, 185 + bob), (95 + ear_w, 75 + bob), (205, 130 + bob)], fill=(255, 165, 210))
        dr.polygon([(365, 185 + bob), (385 - ear_w, 75 + bob), (275, 130 + bob)], fill=(255, 165, 210))
        dr.polygon([(125, 175 + bob), (112 + ear_w, 102 + bob), (185, 138 + bob)], fill=(255, 90, 150))
        dr.polygon([(355, 175 + bob), (368 - ear_w, 102 + bob), (295, 138 + bob)], fill=(255, 90, 150))

        # Head
        dr.ellipse((90, 130 + bob, 390, 380 + bob), fill=(255, 235, 245))
        # Eyes
        if i in (12, 13):
            dr.line((150, 245 + bob, 205, 245 + bob), fill=(35, 20, 45), width=10)
            dr.line((275, 245 + bob, 330, 245 + bob), fill=(35, 20, 45), width=10)
        else:
            dr.ellipse((150, 215 + bob, 208, 278 + bob), fill=(35, 20, 45))
            dr.ellipse((272, 215 + bob, 330, 278 + bob), fill=(35, 20, 45))
            dr.ellipse((164, 226 + bob, 182, 244 + bob), fill=(255, 255, 255))
            dr.ellipse((286, 226 + bob, 304, 244 + bob), fill=(255, 255, 255))
        # Blush + nose + w mouth
        dr.ellipse((116, 275 + bob, 164, 302 + bob), fill=(255, 135, 175))
        dr.ellipse((316, 275 + bob, 364, 302 + bob), fill=(255, 135, 175))
        dr.polygon([(228, 278 + bob), (252, 278 + bob), (240, 294 + bob)], fill=(255, 95, 145))
        dr.arc((206, 286 + bob, 242, 316 + bob), 0, 180, fill=(60, 35, 65), width=6)
        dr.arc((238, 286 + bob, 274, 316 + bob), 0, 180, fill=(60, 35, 65), width=6)
        frames.append(im)
    save_gif(frames, DATA_DIR / "04_cute_cat.gif", 48, 80)


def make_05_astronaut():
    frames = []
    n = 28
    stars = [(80, 90), (160, 60), (350, 85), (410, 170), (90, 340), (390, 350), (240, 50), (310, 410)]
    for i in range(n):
        ang = (i / n) * 2 * math.pi
        im = Image.new("RGB", (480, 480), (6, 8, 24))
        dr = ImageDraw.Draw(im)
        for idx, (sx, sy) in enumerate(stars):
            r = 3 + int(abs(math.sin(ang + idx)) * 5)
            dr.ellipse((sx - r, sy - r, sx + r, sy + r), fill=(255, 245, 170))
        # Orbiting mini planet
        px = 240 + int(math.cos(ang) * 165)
        py = 240 + int(math.sin(ang) * 145)
        dr.ellipse((px - 18, py - 18, px + 18, py + 18), fill=(255, 130, 80))
        dr.arc((px - 32, py - 10, px + 32, py + 10), 0, 360, fill=(255, 210, 120), width=4)

        # Floating astronaut
        ay = int(math.sin(ang) * 18)
        ax = int(math.cos(ang) * 10)
        cx, cy = 240 + ax, 235 + ay
        # Suit body
        dr.rounded_rectangle((cx - 48, cy + 36, cx + 48, cy + 122), radius=24, fill=(235, 242, 250))
        dr.rounded_rectangle((cx - 22, cy + 58, cx + 22, cy + 92), radius=8, fill=(40, 70, 110))
        dr.ellipse((cx - 12, cy + 68, cx - 2, cy + 78), fill=(0, 235, 255))
        dr.ellipse((cx + 4, cy + 68, cx + 14, cy + 78), fill=(255, 90, 90))
        # Helmet
        dr.ellipse((cx - 64, cy - 72, cx + 64, cy + 52), fill=(245, 250, 255), outline=(140, 175, 210), width=5)
        # Golden visor
        dr.ellipse((cx - 46, cy - 48, cx + 46, cy + 32), fill=(20, 35, 75), outline=(255, 195, 40), width=5)
        dr.arc((cx - 34, cy - 36, cx + 16, cy + 10), 190, 260, fill=(255, 255, 255), width=6)
        frames.append(im)
    save_gif(frames, DATA_DIR / "05_astronaut.gif", 45, 96)


def make_06_fireworks():
    frames = []
    n = 24
    bursts = [
        (165, 165, (0, 235, 255), 0.0),
        (315, 185, (255, 70, 170), 0.33),
        (240, 305, (255, 215, 40), 0.66),
    ]
    for i in range(n):
        t = i / n
        im = Image.new("RGB", (480, 480), (4, 6, 16))
        dr = ImageDraw.Draw(im)
        dr.ellipse((6, 6, 474, 474), outline=(55, 45, 110), width=6)
        for bx, by, col, off in bursts:
            p = (t + off) % 1.0
            rad_max = p * 115.0
            fade = max(0.15, 1.0 - p * 0.85)
            c = tuple(int(v * fade) for v in col)
            for k in range(12):
                a = k * (2 * math.pi / 12) + off * 3
                x1 = bx + int(math.cos(a) * rad_max * 0.55)
                y1 = by + int(math.sin(a) * rad_max * 0.55)
                x2 = bx + int(math.cos(a) * rad_max)
                y2 = by + int(math.sin(a) * rad_max)
                dr.line((x1, y1, x2, y2), fill=c, width=5)
                dr.ellipse((x2 - 5, y2 - 5, x2 + 5, y2 + 5), fill=(255, 255, 255) if p < 0.4 else c)
        frames.append(im)
    save_gif(frames, DATA_DIR / "06_fireworks.gif", 45, 96)


if __name__ == "__main__":
    old_demo = DATA_DIR / "demo_robot.gif"
    if old_demo.exists():
        old_demo.unlink()
    make_01_anker_float()
    make_02_anker_hi()
    make_03_arc_reactor()
    make_04_cute_cat()
    make_05_astronaut()
    make_06_fireworks()
    print("=== Xong! Nap vao bo bang: pio run -t uploadfs --upload-port COM8 ===")
