"""ZPTT 2.00 framing. Length includes command and payload, excludes first 8B."""
import asyncio
from dataclasses import dataclass
import struct

MAGIC = b"ZPTT"
MAX_FRAME = 1024 * 1024
VERSION = b"2.00"


class ProtocolError(ValueError):
    pass


@dataclass(frozen=True)
class Frame:
    command: int
    payload: bytes = b""

    def encode(self) -> bytes:
        length = 4 + len(self.payload)
        if length + 8 > MAX_FRAME:
            raise ProtocolError("frame exceeds size limit")
        return MAGIC + struct.pack("<II", length, self.command) + self.payload

    @classmethod
    def application(cls, command: int, body: bytes = b"") -> "Frame":
        return cls(command, VERSION + body)

    def body(self) -> bytes:
        if self.payload[:4] != VERSION:
            raise ProtocolError("unsupported or missing ZPTT version")
        return self.payload[4:]


def login_response(host: str, port: int) -> Frame:
    # 0x274354: host string length, host bytes, port, result=0, offline count=0.
    encoded = host.encode("ascii")
    if not 1 <= len(encoded) <= 63 or not 1 <= port <= 65535:
        raise ValueError("invalid redirect endpoint")
    return Frame.application(1002, struct.pack("<I", len(encoded)) + encoded
                             + struct.pack("<III", port, 0, 0))


def contacts_response(peer_uid: int, version: int = 1) -> Frame:
    # 0x273be0 / 0x273a78: result=1, version, count, 96B fixed record, groups.
    def string(value: str, size: int) -> bytes:
        return value.encode("ascii")[:size - 1].ljust(size, b"\0")

    contact = (struct.pack("<I", peer_uid) + string("", 16) + string("", 8)
               + string("Bridge", 32) + string("Bridge", 32) + struct.pack("<I", 0))
    return Frame.application(1011, struct.pack("<III", 1, version, 1)
                             + contact + struct.pack("<I", 0))


def incoming_text(sender: int, recipient: int, text: str, timestamp: str) -> Frame:
    """Build a direct 1005 text packet; watch rendering still needs hardware validation."""
    data = text.encode("utf-8")
    if not data or len(data) > 512 or "\0" in text:
        raise ProtocolError("text must contain 1..512 UTF-8 bytes without NUL")
    if not all(0 < uid <= 0xffffffff for uid in (sender, recipient)):
        raise ProtocolError("watch identities must fit unsigned 32 bits")
    if len(timestamp) != 14 or not timestamp.isascii() or not timestamp.isdigit():
        raise ProtocolError("expected 14-digit timestamp")
    return Frame.application(1005, struct.pack("<5I", sender, recipient, 0, 0, len(data))
                             + data + timestamp.encode("ascii"))


@dataclass(frozen=True)
class WatchMessage:
    uid: int
    conversation: int
    recipient: int
    group: int
    kind: int
    data: bytes
    timestamp: str

    @classmethod
    def parse(cls, frame: Frame) -> "WatchMessage":
        if frame.command != 1003:
            raise ProtocolError("expected watch message command")
        body = frame.body()
        if len(body) < 38:
            raise ProtocolError("truncated watch message metadata")
        uid, conversation, recipient, group, kind, length = struct.unpack_from("<6I", body)
        if length > 100_000 or len(body) != 24 + length + 14:
            raise ProtocolError("invalid watch message data length")
        stamp = body[-14:]
        if not stamp.isdigit():
            raise ProtocolError("invalid message timestamp")
        return cls(uid, conversation, recipient, group, kind, body[24:24 + length],
                   stamp.decode("ascii"))


async def read_frame(reader: asyncio.StreamReader) -> Frame | None:
    try:
        header = await reader.readexactly(8)
    except asyncio.IncompleteReadError as exc:
        if not exc.partial:
            return None
        raise ProtocolError(f"truncated header: {len(exc.partial)}/8 bytes") from exc
    if header[:4] != MAGIC:
        raise ProtocolError("invalid ZPTT magic")
    length = struct.unpack_from("<I", header, 4)[0]
    if not 4 <= length <= MAX_FRAME - 8:
        raise ProtocolError(f"invalid frame length: {length}")
    try:
        body = await reader.readexactly(length)
    except asyncio.IncompleteReadError as exc:
        raise ProtocolError(f"truncated body: {len(exc.partial)}/{length} bytes") from exc
    return Frame(struct.unpack_from("<I", body)[0], body[4:])
