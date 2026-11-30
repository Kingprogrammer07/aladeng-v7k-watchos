"""Validate captured AMR-NB storage frames before future bridge conversion."""

AMR_MAGIC = b"#!AMR\n"
MAX_SECONDS = 60
MAX_AMR_BYTES = 100_000
# Bytes per storage frame, including the one-byte frame header (3GPP AMR-NB).
FRAME_SIZES = (13, 14, 16, 18, 20, 21, 27, 32, 6)


def validate_amr(data: bytes) -> int:
    """Return duration in milliseconds, rejecting truncated/oversized AMR files."""
    if not data.startswith(AMR_MAGIC) or len(data) > MAX_AMR_BYTES:
        raise ValueError("expected bounded AMR-NB file")
    offset, frames = len(AMR_MAGIC), 0
    while offset < len(data):
        header = data[offset]
        kind = (header >> 3) & 15
        if header & 0x83 or kind in range(9, 15):
            raise ValueError("invalid AMR frame type/padding")
        offset += 1 if kind == 15 else FRAME_SIZES[kind]
        frames += 1
        if offset > len(data) or frames > MAX_SECONDS * 50:
            raise ValueError("truncated or overlong AMR recording")
    if not frames:
        raise ValueError("empty AMR recording")
    return frames * 20
