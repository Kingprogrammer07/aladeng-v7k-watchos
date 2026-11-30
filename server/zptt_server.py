"""Isolated DJTalk ZPTT application server and private voice capture.

DJTalk uses 1002 for login redirect; 1005 is an incoming message. Telegram
configuration is postponed. See README_VPS.md for ROM evidence and live checks.
"""
import asyncio
from datetime import datetime, timezone
import hashlib
import os
from pathlib import Path
import struct
import sys
import uuid

try:
    from .zptt_protocol import (Frame, ProtocolError, WatchMessage, contacts_response,
                                login_response, read_frame)
    from .voice_media import validate_amr
except ImportError:
    from zptt_protocol import (Frame, ProtocolError, WatchMessage, contacts_response,
                               login_response, read_frame)
    from voice_media import validate_amr


def log(message: str) -> None:
    print(f"[{datetime.now(timezone.utc).isoformat(timespec='seconds')}] {message}", flush=True)


class PrivateStore:
    """Bounded captures, never committed or exposed by the HTTP service."""
    LIMIT = 32 * 1024 * 1024
    MAX_FILES = 2048

    def __init__(self, root: Path):
        self.root = root
        root.mkdir(parents=True, exist_ok=True, mode=0o700)
        root.chmod(0o700)

    def save(self, filename: str, data: bytes) -> Path:
        path = self.root / filename
        if path.exists():
            return path
        files = [p for p in self.root.iterdir() if p.is_file()]
        if len(files) >= self.MAX_FILES:
            raise OSError("private capture file count limit reached")
        used = sum(p.stat().st_size for p in files)
        if used + len(data) > self.LIMIT:
            raise OSError("private capture storage limit reached")
        with path.open("xb") as stream:
            path.chmod(0o600)
            stream.write(data)
        return path


class ZpttServer:
    def __init__(self, host: str, port: int, store: PrivateStore,
                 watch_uid: int = 100001, peer_uid: int = 100002):
        self.host, self.port, self.store = host, port, store
        self.watch_uid, self.peer_uid = watch_uid, peer_uid
        self.clients = 0

    async def send(self, writer: asyncio.StreamWriter, frame: Frame) -> None:
        encoded = frame.encode()
        writer.write(encoded)
        await writer.drain()
        log(f"TX cmd={frame.command} bytes={len(encoded)} to={writer.get_extra_info('peername')}")

    def validate_request(self, frame: Frame) -> bytes:
        body = frame.body()
        if frame.command in (1000, 1001, 1007, 1010, 1014):
            if len(body) < 4 or struct.unpack_from("<I", body)[0] != self.watch_uid:
                raise ProtocolError("unexpected watch uid")
        return body

    async def dispatch(self, frame: Frame, writer: asyncio.StreamWriter) -> None:
        body = self.validate_request(frame)
        if frame.command == 1001:
            if len(body) != 4:
                raise ProtocolError("invalid login body")
            await self.send(writer, login_response(self.host, self.port))
            log("LOGIN redirect sent; expect reconnect and cmd=1010, without another login")
        elif frame.command == 1007:
            await self.send(writer, Frame.application(1008, struct.pack("<I", 0)))
        elif frame.command == 1010:
            if len(body) != 8:
                raise ProtocolError("invalid contacts request")
            await self.send(writer, contacts_response(self.peer_uid))
        elif frame.command == 1003:
            message = WatchMessage.parse(frame)
            if message.uid != self.watch_uid or message.recipient != self.peer_uid or message.group:
                raise ProtocolError("message is outside configured direct conversation")
            digest = hashlib.sha256(frame.encode()).hexdigest()[:24]
            suffix = "payload"
            result = None
            if message.kind == 0:
                try:
                    text = message.data.decode("utf-8")
                    if not text or len(message.data) > 512 or "\0" in text:
                        raise ValueError("invalid text")
                    suffix = "txt"
                    result = 0
                    log(f"TEXT uid={message.uid} bytes={len(message.data)}; local acceptance only")
                except (UnicodeError, ValueError):
                    result = 4007
                    log("TEXT_INVALID encoding or length")
            if message.kind and message.data and message.data == b"\xff" * len(message.data):
                log(f"VOICE_INVALID all_ff bytes={len(message.data)}; recording contains no valid audio")
                result = 4007
            if message.kind and message.data.startswith(b"#!AMR\n"):
                try:
                    duration = validate_amr(message.data)
                    suffix = "amr"
                    result = 0
                    log(f"VOICE uid={message.uid} duration_ms={duration} bytes={len(message.data)}")
                except ValueError:
                    result = 4007
                    log("VOICE_INVALID malformed AMR recording")
            else:
                log(f"MESSAGE kind={message.kind} bytes={len(message.data)} (captured for analysis)")
            path = self.store.save(f"message-{message.uid}-{message.timestamp}-{digest}.{suffix}", message.data)
            log(f"SAVED {path.name}; Telegram bridge is not configured")
            if result is not None:
                # 0x26f32c matches reference against message object+4. Result 0
                # marks server acceptance; 4007 takes the explicit failure path.
                await self.send(writer, Frame.application(1004, struct.pack("<II", result, message.conversation)))
        else:
            log(f"UNHANDLED cmd={frame.command}; captured without a guessed response")

    async def handle_client(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
        peer = writer.get_extra_info("peername")
        if self.clients >= 32:
            writer.close()
            await writer.wait_closed()
            return
        self.clients += 1
        session = uuid.uuid4().hex[:16]
        sequence = 0
        log(f"CONNECT {peer} session={session}")
        try:
            # Redirected sockets send 1010/1007 directly, without a new 1001.
            while True:
                frame = await asyncio.wait_for(read_frame(reader), timeout=900)
                if frame is None:
                    break
                sequence += 1
                log(f"RX cmd={frame.command} bytes={len(frame.encode())} from={peer} session={session}")
                self.validate_request(frame)
                try:
                    self.store.save(f"frame-{session}-{sequence:05d}-{frame.command}.zptt", frame.encode())
                except OSError as exc:
                    log(f"CAPTURE unavailable: {exc.__class__.__name__}")
                if frame.command != 1003:
                    log(f"PAYLOAD hex={frame.payload[:128].hex(' ')}")
                await self.dispatch(frame, writer)
        except (ProtocolError, asyncio.TimeoutError, ConnectionError, OSError, ValueError) as exc:
            log(f"CLOSE {peer} reason={exc.__class__.__name__}: {exc}")
        finally:
            self.clients -= 1
            writer.close()
            try:
                await writer.wait_closed()
            except ConnectionError:
                pass
            log(f"EOF {peer} session={session}")


async def main() -> None:
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 9028
    host = os.environ.get("V7K_PUBLIC_HOST", "v7k.softhub.uz")
    login_response(host, port)
    state = PrivateStore(Path(os.environ.get("V7K_DATA_DIR", "var/v7k")))
    app = ZpttServer(host, port, state)
    server = await asyncio.start_server(app.handle_client, "0.0.0.0", port)
    log(f"ZPTT application server listening on 0.0.0.0:{port}; redirect={host}:{port}")
    async with server:
        await server.serve_forever()


if __name__ == "__main__":
    asyncio.run(main())
