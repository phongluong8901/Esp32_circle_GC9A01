"""
Chuyen doi bat ky file .gif nao thanh chuan 240x240 toi uu cho ESP32-S3 (proj_6/data/).

Cach dung:
    pip install -r requirements.txt
    python convert_gif.py hoat_anh.gif
    python convert_gif.py --demo      (tao 1 file GIF mau san trong thu muc data/)

Sau do nap thu muc data/ vao 16MB Flash:
    pio run -t uploadfs --upload-port COM8
"""

import argparse
import math
import os
from pathlib import Path
from PIL import Image, ImageDraw, ImageSequence

DATA_DIR = Path(__file__).parent / "data"


def convert_gif(src_path: Path, out_dir: Path, size: int = 240, max_colors: int = 128):
    out_dir.mkdir(parents=True, exist_ok=True)
    out_path = out_dir / (src_path.stem[:20] + ".gif")

    img = Image.open(src_path)
    frames = []
    durations = []

    for frame in ImageSequence.Iterator(img):
        rgba = frame.convert("RGBA")
        w, h = rgba.size
        side = min(w, h)
        left = (w - side) // 2
        top = (h - side) // 2
        cropped = rgba.crop((left, top, left + side, top + side))
        resized = cropped.resize((size, size), Image.Resampling.LANCZOS)

        # Nen den sach cho man hinh tron
        bg = Image.new("RGB", (size, size), (0, 0, 0))
        bg.paste(resized, mask=resized.split()[3])
        pal = bg.convert("P", palette=Image.Palette.ADAPTIVE, colors=max_colors)
        frames.append(pal)
        durations.append(max(30, frame.info.get("duration", 50)))

    if not frames:
        raise RuntimeError(f"Khong doc duoc frame nao tu {src_path}")

    frames[0].save(
        out_path,
        save_all=True,
        append_images=frames[1:],
        duration=durations,
        loop=0,
        optimize=True,
    )
    kb = out_path.stat().st_size / 1024
    print(f"[OK] {src_path.name} -> {out_path} ({len(frames)} frames, {kb:.1f} KB)")


def generate_demo_gif(out_dir: Path):
    """Tao 1 file GIF hoat anh robot Anker mini mau (240x240) de test ngay."""
    out_dir.mkdir(parents=True, exist_ok=True)
    out_path = out_dir / "demo_robot.gif"
    frames = []
    n_frames = 24

    for i in range(n_frames):
        ang = (i / n_frames) * 2.0 * math.pi
        im = Image.new("RGB", (240, 240), (0, 0, 0))
        dr = ImageDraw.Draw(im)

        # Vien sang cyan
        dr.ellipse((4, 4, 236, 236), outline=(0, 140, 180), width=3)

        # Dau robot troi bong benh
        by = int(math.sin(ang) * 8)
        cx, cy = 120, 114 + by
        dr.ellipse((cx - 56, cy - 42, cx + 56, cy + 42), fill=(220, 242, 255), outline=(60, 140, 190), width=3)
        dr.ellipse((cx - 44, cy - 24, cx + 44, cy + 28), fill=(12, 18, 28), outline=(50, 90, 130), width=2)

        # 2 mat cyan nhap nhay
        blink = 4 if i in (11, 12) else 18
        dr.rounded_rectangle((cx - 26, cy - blink // 2, cx - 10, cy + blink // 2), radius=5, fill=(0, 235, 255))
        dr.rounded_rectangle((cx + 10, cy - blink // 2, cx + 26, cy + blink // 2), radius=5, fill=(0, 235, 255))

        # Thanh nang luong phat sang phia duoi
        prog = int(20 + (math.sin(ang) * 0.5 + 0.5) * 116)
        dr.rounded_rectangle((50, 178, 190, 196), radius=9, fill=(14, 34, 30), outline=(0, 225, 155), width=2)
        dr.rounded_rectangle((54, 182, 54 + prog, 192), radius=5, fill=(0, 235, 145))

        frames.append(im.convert("P", palette=Image.Palette.ADAPTIVE, colors=64))

    frames[0].save(
        out_path,
        save_all=True,
        append_images=frames[1:],
        duration=50,
        loop=0,
        optimize=True,
    )
    print(f"[OK] Da tao GIF mau: {out_path} ({out_path.stat().st_size / 1024:.1f} KB)")


def main():
    parser = argparse.ArgumentParser(description="Chuyen file GIF ve chuan 240x240 cho proj_6")
    parser.add_argument("files", nargs="*", help="Duong dan file .gif can chuyen")
    parser.add_argument("--demo", action="store_true", help="Tao 1 file GIF mau trong data/")
    args = parser.parse_args()

    if args.demo:
        generate_demo_gif(DATA_DIR)
    for f in args.files:
        p = Path(f)
        if p.is_file():
            convert_gif(p, DATA_DIR)
        else:
            print(f"[SKIP] Khong tim thay file: {f}")

    if not args.demo and not args.files:
        parser.print_help()


if __name__ == "__main__":
    main()
