"""Build the independent diagnostic .app locally. Does not install or flash it."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from scripts.zmaee_app import HEADER_SIZE, inspect_app


def package(payload: bytes) -> bytes:
    if not payload or len(payload) % 4:
        raise ValueError("expected a nonempty aligned ARM payload")
    header = bytearray(HEADER_SIZE)
    struct.pack_into("<4I", header, 0, 0x9001, 1, 0x02000001, len(payload))
    header[0x14:0x14 + 9] = b"V7K Probe"
    # This field's semantics are unknown: preserve the stock V7K value.
    struct.pack_into("<5I", header, 0x174, 240, 240, 240, 240, 0x60000)
    result = bytes(header) + payload
    inspect_app(result)
    return result


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--toolchain", type=Path, default=Path(
        r"C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.2 rel1\bin"))
    args = parser.parse_args()
    out = ROOT / "var" / "probe-build"
    out.mkdir(parents=True, exist_ok=True)
    compiler = args.toolchain / "arm-none-eabi-gcc.exe"
    objcopy = args.toolchain / "arm-none-eabi-objcopy.exe"
    subprocess.run([str(compiler), "-march=armv5te", "-marm", "-nostdlib", "-nostartfiles",
                    f"-Wl,-T,{ROOT / 'watch_app/link.ld'}", "-Wl,--build-id=none",
                    str(ROOT / "watch_app/probe.S"), "-o", str(out / "probe.elf")], check=True)
    subprocess.run([str(objcopy), "-O", "binary", str(out / "probe.elf"),
                    str(out / "probe.bin")], check=True)
    app = package((out / "probe.bin").read_bytes())
    target = out / "00009001.app"
    target.write_bytes(app)
    print(json.dumps({"built": str(target), "size": len(app),
                      "sha256": hashlib.sha256(app).hexdigest(),
                      "hardware_validated": False, "installed": False}, indent=2))


if __name__ == "__main__":
    main()
