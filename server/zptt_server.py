"""Isolated asyncio TCP sniffer/server for ZPTT 2.00 (Aladeng V7K DJTalk).

Listens on port 9028 by default, logs all incoming binary packets in hex and
ASCII, and keeps the socket open for protocol reverse-engineering.
"""
import asyncio
import sys
import time


async def handle_client(reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
    peer = writer.get_extra_info("peername")
    print(f"[{time.strftime('%H:%M:%S')}] CONNECT {peer}", flush=True)
    try:
        while True:
            data = await reader.read(4096)
            if not data:
                print(f"[{time.strftime('%H:%M:%S')}] EOF {peer}", flush=True)
                break
            ascii_preview = "".join(chr(b) if 32 <= b < 127 else "." for b in data)
            print(
                f"[{time.strftime('%H:%M:%S')}] RX {len(data)}B from {peer}\n"
                f"  HEX: {data.hex(' ')}\n"
                f"  ASC: {ascii_preview}",
                flush=True,
            )
    except Exception as exc:
        print(f"[{time.strftime('%H:%M:%S')}] ERR {peer}: {exc}", flush=True)
    finally:
        writer.close()
        try:
            await writer.wait_closed()
        except Exception:
            pass


async def main() -> None:
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 9028
    server = await asyncio.start_server(handle_client, "0.0.0.0", port)
    print(f"ZPTT TCP server listening on 0.0.0.0:{port}", flush=True)
    async with server:
        await server.serve_forever()


if __name__ == "__main__":
    asyncio.run(main())
