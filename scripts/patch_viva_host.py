"""Create a patched VIVA image (0x020000..0x45FFFF) replacing wad.zmapp.com with a custom host.

Never modifies backup_v7k.bin. Output is written to os/build/viva_patched.bin.
"""
import argparse
import re
import struct
import sys

VIVA_START = 0x020000
VIVA_END = 0x460000
ZPTT_ROM_OFFSET = 0x28121C
DEFAULT_ROM = r"c:\Users\Admin\Desktop\smart\backup_v7k.bin"
DEFAULT_OUT = r"c:\Users\Admin\Desktop\smart\os\build\viva_patched.bin"
TARGET_RE = re.compile(rb"wad\.zmapp\.com\x00+")


def _encode_host(h: str) -> bytes:
    b = h.encode("ascii")
    if len(b) == 0 or len(b) > 15:
        sys.exit(f"ERROR: host '{h}' must be 1..15 ASCII chars (got {len(b)})")
    return b


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("new_host", help="New HTTP host/IP (<= 15 ASCII chars, e.g. 1.2.3.4)")
    ap.add_argument("--port", type=int, default=80, help="HTTP port to patch (default: 80)")
    ap.add_argument("--zptt-host", help="Optional separate host/IP for ZPTT (0x28121c)")
    ap.add_argument("--zptt-port", type=int, default=9028, help="ZPTT TCP port (default: 9028)")
    ap.add_argument("--rom", default=DEFAULT_ROM)
    ap.add_argument("--out", default=DEFAULT_OUT)
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()

    host_b = _encode_host(args.new_host)
    zptt_b = _encode_host(args.zptt_host) if args.zptt_host else host_b
    zptt_port = args.zptt_port if args.zptt_host else args.port

    with open(args.rom, "rb") as f:
        f.seek(VIVA_START)
        viva = bytearray(f.read(VIVA_END - VIVA_START))

    patched = 0
    for m in TARGET_RE.finditer(viva):
        rom_addr = VIVA_START + m.start()
        is_zptt = (rom_addr == ZPTT_ROM_OFFSET)
        use_b = zptt_b if is_zptt else host_b
        use_h = (args.zptt_host or args.new_host) if is_zptt else args.new_host
        use_p = zptt_port if is_zptt else args.port
        slot_len = m.end() - m.start()
        if len(use_b) + 1 > slot_len:
            sys.exit(f"ERROR: slot at {rom_addr:#x} is {slot_len} bytes, too small")
        viva[m.start():m.end()] = use_b + b"\x00" * (slot_len - len(use_b))
        old_port = struct.unpack_from("<I", viva, m.start() - 4)[0]
        if 1024 <= old_port <= 65535:
            struct.pack_into("<I", viva, m.start() - 4, use_p)
        patched += 1
        tag = " [ZPTT]" if is_zptt else ""
        print(f"Patched {rom_addr:#08x}{tag} ({slot_len}B, port {old_port}->{use_p}) -> {use_h}")

    if args.dry_run:
        print(f"Dry-run OK: {patched} slots would be patched.")
        return

    with open(args.out, "wb") as f:
        f.write(viva)
    print(f"Wrote {args.out} ({len(viva)} bytes, {patched} slots patched)")


if __name__ == "__main__":
    main()
