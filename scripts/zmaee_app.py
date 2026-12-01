"""Inspect/extract ZMAEE applets offline. Never writes a device or input image.

The 0x188-byte layout is independently matched against the V7K DJTalk entry,
ARM scatter tables, and resource boundary. No third-party source is included.
"""
import argparse
from dataclasses import asdict, dataclass
import hashlib
import json
from pathlib import Path
import struct

HEADER_SIZE = 0x188
VIVA_START, VIVA_END = 0x020000, 0x460000
FLAGS = (0x02000001, 0x20000001)
PRIVATE_ROOT = Path(__file__).resolve().parents[1] / "var"


class AppFormatError(ValueError):
    pass


@dataclass(frozen=True)
class AppInfo:
    offset: int
    app_id: int
    version: int
    flags: int
    payload_size: int
    title: str
    icon: str
    min_width: int
    min_height: int
    max_width: int
    max_height: int
    runtime_size_field: int
    entry_offset: int
    end_offset: int
    branch_target: int | None
    sha256: str


def inspect_app(data: bytes, offset: int = 0, limit: int | None = None) -> AppInfo:
    limit = len(data) if limit is None else min(limit, len(data))
    if offset < 0 or offset + HEADER_SIZE + 4 > limit:
        raise AppFormatError("truncated applet header or entry")
    app_id, version, flags, size = struct.unpack_from("<4I", data, offset)
    if not app_id or flags not in FLAGS:
        raise AppFormatError("unsupported applet identifier/flags")
    entry, end = offset + HEADER_SIZE, offset + HEADER_SIZE + size
    if size < 4 or size % 4 or end > limit:
        raise AppFormatError("invalid applet payload length")
    dimensions = struct.unpack_from("<4I", data, offset + 0x174)
    min_w, min_h, max_w, max_h = dimensions
    if not (1 <= min_w <= max_w <= 4096 and 1 <= min_h <= max_h <= 4096):
        raise AppFormatError("invalid screen bounds")

    def string(relative: int) -> str:
        raw = data[offset + relative:offset + relative + 32].split(b"\0", 1)[0]
        # Older applets may use another encoding; do not reject their ARM image.
        return raw.decode("utf-8", errors="replace")

    instruction = struct.unpack_from("<I", data, entry)[0]
    target = None
    if instruction & 0xff000000 == 0xea000000:  # unconditional ARM B
        displacement = instruction & 0xffffff
        if displacement & 0x800000:
            displacement -= 1 << 24
        target = entry + 8 + displacement * 4
        if not entry <= target < end:
            raise AppFormatError("entry branch escapes applet payload")
    return AppInfo(offset, app_id, version, flags, size, string(0x14), string(0x34),
                   *dimensions, struct.unpack_from("<I", data, offset + 0x184)[0],
                   entry, end, target, hashlib.sha256(data[offset:end]).hexdigest())


def scan_rom(data: bytes) -> list[AppInfo]:
    """Scan aligned header candidates in VIVA only, excluding bootloader/NVRAM."""
    found = []
    stop = min(VIVA_END, len(data))
    for offset in range(VIVA_START, stop - HEADER_SIZE - 3, 4):
        if struct.unpack_from("<I", data, offset + 8)[0] not in FLAGS:
            continue
        try:
            info = inspect_app(data, offset, stop)
        except AppFormatError:
            continue
        # Embedded-image discovery requires the independently observed entry B.
        if info.branch_target is not None:
            found.append(info)
    return found


def extract_app(data: bytes, info: AppInfo, output_dir: Path) -> Path:
    directory = output_dir.resolve()
    if not directory.is_relative_to(PRIVATE_ROOT.resolve()):
        raise AppFormatError("stock extraction is restricted to the ignored project var directory")
    # Revalidate instead of trusting a stale or caller-supplied metadata object.
    if inspect_app(data, info.offset) != info:
        raise AppFormatError("applet metadata does not match source")
    directory.mkdir(parents=True, exist_ok=True)
    target = directory / f"{info.app_id:08x}-{info.offset:08x}.app"
    payload = data[info.offset:info.end_offset]
    if target.exists():
        if target.read_bytes() != payload:
            raise AppFormatError("refusing to overwrite a different extracted image")
    else:
        with target.open("xb") as stream:
            stream.write(payload)
    return target


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    choice = parser.add_mutually_exclusive_group()
    choice.add_argument("--offset", type=lambda x: int(x, 0))
    choice.add_argument("--scan-rom", action="store_true")
    parser.add_argument("--extract-dir", type=Path, help="optional private var/ output; never a device")
    args = parser.parse_args()
    try:
        data = args.input.read_bytes()
        apps = scan_rom(data) if args.scan_rom else [inspect_app(data, args.offset or 0)]
        records = []
        for app in apps:
            record = asdict(app)
            if args.extract_dir:
                record["extracted_path"] = str(extract_app(data, app, args.extract_dir))
            records.append(record)
        print(json.dumps({"applets": records}, ensure_ascii=True, indent=2))
    except (OSError, AppFormatError) as exc:
        parser.exit(1, f"ERROR: {exc}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
