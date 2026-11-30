"""Isolated asyncio TCP sniffer/server for ZPTT 2.00 (Aladeng V7K DJTalk).

Listens on port 9028 by default, logs all incoming binary packets in hex and
ASCII, and keeps the socket open for protocol reverse-engineering.
"""
import asyncio
import struct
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
            if len(data) >= 12 and data[:4] == b"ZPTT":
                pkt_len, cmd = struct.unpack_from("<II", data, 4)
                print(f"  PARSED: len={pkt_len} cmd={cmd}", flush=True)
                if cmd == 1001:
                    # 16-byte ZPTT login ACK: magic(4) + len(8) + cmd(1005 = 0x3ed) + result(1)
                    resp = b"ZPTT" + struct.pack("<III", 8, 1005, 1)
                    writer.write(resp)
                    await writer.drain()
                    print(f"  TX ACK (16B cmd=1005): {resp.hex(' ')}", flush=True)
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
