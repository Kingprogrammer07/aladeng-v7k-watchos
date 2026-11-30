#!/usr/bin/env python3
"""Pack a raw ARM image linked at 0x1002048C with V7K-compatible 0x48C GFH header."""
import argparse
import struct
from pathlib import Path


def pack_gfh(raw_bin: bytes, backup_path: Path | None = None) -> bytearray:
    hdr_size = 0x500
    total_len = hdr_size + len(raw_bin)
    if backup_path and backup_path.exists():
        with backup_path.open("rb") as f:
            f.seek(0x20000)
            hdr = bytearray(f.read(0x48C)) + bytearray(b"\x00" * (hdr_size - 0x48C))
    else:
        hdr = bytearray(b"\x00" * hdr_size)
        # GFH_FILE_INFO_v1 (56 bytes)
        struct.pack_into("<II12sIHBBIIIIIII", hdr, 0,
                         0x014D4D4D, 0x00000038, b"FILE_INFO\x00\x00\x00",
                         1, 0x0100, 7, 0,
                         0x10020000, total_len, 0xFFFFFFFF,
                         hdr_size, 0, hdr_size, 3)

    # Ensure GFH_FILE_INFO fields match our OS payload exactly (SIG_NONE = 0)
    struct.pack_into("<IHBB", hdr, 0x14, 1, 0x0100, 7, 0)
    struct.pack_into("<IIIIIII", hdr, 0x1C,
                     0x10020000, total_len, 0xFFFFFFFF,
                     hdr_size, 0, hdr_size, 3)
    return bytearray(hdr) + raw_bin


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("input", type=Path)
    ap.add_argument("output", type=Path)
    ap.add_argument("--backup", type=Path, default=Path(r"c:\Users\Admin\Desktop\smart\backup_v7k.bin"))
    args = ap.parse_args()

    raw = args.input.read_bytes()
    out = pack_gfh(raw, args.backup if args.backup.exists() else None)
    args.output.write_bytes(out)
    print(f"Packed GFH image: {args.output} ({len(out)} bytes, payload={len(raw)} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
