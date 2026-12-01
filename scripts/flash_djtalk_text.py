"""Flash only an exactly verified additive DJTalk image or host-only rollback.

Default is verification only. --flash explicitly enables USB writes. No custom
address, raw write or readback bypass is exposed. Golden backup stays read-only.
"""
import argparse
import hashlib
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from scripts.patch_djtalk_text import START, END, verify, locate
from scripts.patch_viva_host import TARGET_RE, ZPTT_ROM_OFFSET
import struct


def rollback_image(rom):
    locate(rom)
    image = bytearray(rom[START:END])
    for match in TARGET_RE.finditer(rom[START:END]):
        start, stop = match.span()
        image[start:stop] = b"v7k.softhub.uz".ljust(stop-start, b"\0")
        old_port = struct.unpack_from("<I", rom, START+start-4)[0]
        if 1024 <= old_port <= 65535:
            struct.pack_into("<I", image, start-4,
                             9028 if START+start == ZPTT_ROM_OFFSET else 9022)
    return bytes(image)


def validate(rom, image, hook, rollback=False):
    if rollback:
        if image != rollback_image(rom):
            raise ValueError("rollback differs from exact host-only stock image")
    else:
        verify(rom, image, hook)
    if image[:4] != b"MMM\x01" or image[8:17] != b"FILE_INFO":
        raise ValueError("stock GFH FILE_INFO missing")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rollback", action="store_true")
    parser.add_argument("--flash", action="store_true")
    parser.add_argument("--wait", type=int, default=180)
    args = parser.parse_args()
    output = ROOT/"var/djtalk-text-patch"
    path = output/("viva_rollback.bin" if args.rollback else "viva_djtalk_text.bin")
    rom = (ROOT/"backup_v7k.bin").read_bytes()
    image = path.read_bytes()
    hook = b"" if args.rollback else (output/"hook.bin").read_bytes()
    validate(rom, image, hook, args.rollback)
    print(f"Verified {path.name}: {hashlib.sha256(image).hexdigest()}", flush=True)
    print(f"Only [{START:#x}, {END:#x}); full readback required", flush=True)
    if not args.flash:
        print("Verification only; no USB access")
        return
    from brom_tool import BromClient
    client = BromClient(wait_s=args.wait)
    # The immutable bytes validated above are exactly the bytes passed to flash.
    client.flash_region(START, image, END, verify=True, reboot=True)


if __name__ == "__main__":
    main()
