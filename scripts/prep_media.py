"""Prepare a 240x240 baseline JPEG wallpaper and a 176x144 MJPEG .avi test clip for MT6261."""
import io
import os
import struct
from PIL import Image, ImageDraw

def make_wallpaper(out_path: str) -> None:
    img = Image.new("RGB", (240, 240), (10, 14, 24))
    draw = ImageDraw.Draw(img)
    for y in range(240):
        r = int(10 + 18 * (y / 239))
        g = int(16 + 32 * (y / 239))
        b = int(34 + 58 * (y / 239))
        draw.line([(0, y), (239, y)], fill=(r, g, b))
    draw.ellipse([36, 36, 204, 204], outline=(60, 180, 255), width=6)
    draw.ellipse([58, 58, 182, 182], outline=(90, 235, 180), width=4)
    draw.ellipse([104, 104, 136, 136], fill=(255, 165, 50))
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    img.save(out_path, format="JPEG", quality=90, progressive=False, subsampling=0)
    print(f"Wallpaper written: {out_path} ({os.path.getsize(out_path)} bytes)")

def make_mjpeg_avi(out_path: str, w: int = 176, h: int = 144, fps: int = 10, frames: int = 40) -> None:
    jpegs = []
    for i in range(frames):
        im = Image.new("RGB", (w, h), (12, 16, 28))
        d = ImageDraw.Draw(im)
        cx = int(24 + (w - 48) * (0.5 + 0.45 * ((i % 20) / 19.0 if i < 20 else (39 - i) / 19.0)))
        cy = h // 2
        d.rectangle([8, 8, w - 9, h - 9], outline=(60, 160, 255), width=2)
        d.ellipse([cx - 18, cy - 18, cx + 18, cy + 18], fill=(255, 140, 40))
        buf = io.BytesIO()
        im.save(buf, format="JPEG", quality=75, progressive=False)
        jb = buf.getvalue()
        if len(jb) % 2:
            jb += b"\x00"
        jpegs.append(jb)

    movi_chunks = bytearray()
    idx_entries = bytearray()
    offset = 4  # relative to 'movi'
    for jb in jpegs:
        hdr = b"00dc" + struct.pack("<I", len(jb))
        movi_chunks += hdr + jb
        idx_entries += struct.pack("<4sIII", b"00dc", 0x10, offset, len(jb))
        offset += 8 + len(jb)

    avih = struct.pack(
        "<4sI14I",
        b"avih", 56,
        1000000 // fps,  # us per frame
        200000,          # max bytes/sec
        0,               # padding
        0x10,            # AVIF_HASINDEX
        frames, 0, 1, 65536, w, h, 0, 0, 0, 0
    )
    strh = struct.pack(
        "<4sI4s4sIHHIIIIIIIIhhhh",
        b"strh", 56,
        b"vids", b"MJPG", 0, 0, 0, 0, 1, fps, 0, frames, 65536, 0, 0,
        0, 0, w, h
    )
    strf = struct.pack(
        "<4sIIIIHH4sIIIII",
        b"strf", 40,
        40, w, h, 1, 24, b"MJPG", w * h * 3, 0, 0, 0, 0
    )
    strl_body = strh + strf
    strl = b"LIST" + struct.pack("<I", 4 + len(strl_body)) + b"strl" + strl_body
    hdrl_body = avih + strl
    hdrl = b"LIST" + struct.pack("<I", 4 + len(hdrl_body)) + b"hdrl" + hdrl_body
    movi = b"LIST" + struct.pack("<I", 4 + len(movi_chunks)) + b"movi" + bytes(movi_chunks)
    idx1 = b"idx1" + struct.pack("<I", len(idx_entries)) + bytes(idx_entries)
    riff_body = b"AVI " + hdrl + movi + idx1
    riff = b"RIFF" + struct.pack("<I", len(riff_body)) + riff_body

    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(riff)
    print(f"MJPEG AVI written: {out_path} ({len(riff)} bytes, {frames} frames)")

if __name__ == "__main__":
    target_dir = r"E:\Photos" if os.path.exists(r"E:\Photos") else r"c:\Users\Admin\Desktop\smart\os\build"
    make_wallpaper(os.path.join(target_dir, "wall_v7k.jpg"))
    vid_dir = r"E:\\" if os.path.exists(r"E:\\") else r"c:\Users\Admin\Desktop\smart\os\build"
    make_mjpeg_avi(os.path.join(vid_dir, "test_v7k.avi"))
