import asyncio
from contextlib import redirect_stdout
import io
from pathlib import Path
import struct
import tempfile
import unittest

from server.zptt_protocol import Frame, ProtocolError, WatchMessage, read_frame, incoming_text
from server.zptt_server import PrivateStore, ZpttServer
from server.voice_media import validate_amr


LOGIN = bytes.fromhex("5a5054540c000000e9030000322e3030a1860100")


class FramingTests(unittest.IsolatedAsyncioTestCase):
    async def test_recording_ack_rejects_hardware_ff_payload_and_accepts_valid_amr(self):
        class Writer:
            data = b""
            def write(self, data):
                self.data += data
            async def drain(self):
                pass
            def get_extra_info(self, name):
                return "test"
        with tempfile.TemporaryDirectory() as directory, redirect_stdout(io.StringIO()):
            app = ZpttServer("v7k.softhub.uz", 9028, PrivateStore(Path(directory)))
            for audio, kind, status in ((b"\xff" * 2162, 1, 4007),
                                       (b"#!AMR\n" + b"\x3c" + b"\0" * 31, 1, 0),
                                       (b"Salom", 0, 0), (b"\xfftext", 0, 4007)):
                writer = Writer()
                body = struct.pack("<6I", 100001, 73, 100002, 0, kind, len(audio))
                await app.dispatch(Frame.application(1003, body + audio + b"20190101032445"), writer)
                self.assertEqual(writer.data, Frame.application(1004, struct.pack("<II", status, 73)).encode())

    async def test_fragmented_login_and_coalesced_following_packet(self):
        reader = asyncio.StreamReader()
        task = asyncio.create_task(read_frame(reader))
        for byte in LOGIN[:-1]:
            reader.feed_data(bytes([byte]))
            await asyncio.sleep(0)
            self.assertFalse(task.done())
        reader.feed_data(LOGIN[-1:] + LOGIN)
        reader.feed_eof()
        first = await task
        self.assertEqual(first.command, 1001)
        self.assertEqual(first.body(), struct.pack("<I", 100001))
        self.assertEqual((await read_frame(reader)).encode(), LOGIN)
        self.assertIsNone(await read_frame(reader))

    async def test_reject_invalid_magic_length_and_truncation(self):
        for data in (b"ZFWL" + LOGIN[4:], b"ZPTT" + struct.pack("<I", 3),
                     b"ZPTT" + struct.pack("<I", 2**32 - 1), LOGIN[:-1], b"ZPT"):
            with self.subTest(data=data):
                reader = asyncio.StreamReader()
                reader.feed_data(data)
                reader.feed_eof()
                with self.assertRaises(ProtocolError):
                    await read_frame(reader)

    async def test_real_tcp_redirect_reconnect_contacts_and_heartbeat(self):
        with tempfile.TemporaryDirectory() as directory, redirect_stdout(io.StringIO()):
            app = ZpttServer("v7k.softhub.uz", 9028, PrivateStore(Path(directory)))
            server = await asyncio.start_server(app.handle_client, "127.0.0.1", 0)
            port = server.sockets[0].getsockname()[1]
            try:
                reader, writer = await asyncio.open_connection("127.0.0.1", port)
                writer.write(LOGIN[:9])
                await writer.drain()
                writer.write(LOGIN[9:])
                await writer.drain()
                reply = await asyncio.wait_for(read_frame(reader), 2)
                expected = (b"ZPTT" + struct.pack("<II", 38, 1002) + b"2.00"
                            + struct.pack("<I", 14) + b"v7k.softhub.uz"
                            + struct.pack("<III", 9028, 0, 0))
                self.assertEqual(reply.encode(), expected)
                writer.close()
                await writer.wait_closed()
                # ROM second stage sends 1010 directly, with no new 1001.
                reader, writer = await asyncio.open_connection("127.0.0.1", port)
                writer.write(Frame.application(1010, struct.pack("<II", 100001, 0)).encode()
                             + Frame.application(1007, struct.pack("<I", 100001)).encode())
                await writer.drain()
                contacts = await asyncio.wait_for(read_frame(reader), 2)
                self.assertEqual(contacts.command, 1011)
                body = contacts.body()
                self.assertEqual(struct.unpack_from("<4I", body), (1, 1, 1, 100002))
                self.assertEqual(len(body), 112)
                self.assertEqual(body[40:72].split(b"\0")[0], b"Bridge")
                self.assertEqual(body[-8:], b"\0" * 8)  # no extras, no groups
                heartbeat = await asyncio.wait_for(read_frame(reader), 2)
                self.assertEqual(heartbeat.command, 1008)
                self.assertEqual(heartbeat.body(), b"\0" * 4)
                writer.close()
                await writer.wait_closed()
                await asyncio.sleep(0.01)
                self.assertEqual(app.clients, 0)
                self.assertEqual(len(list(Path(directory).glob("*.zptt"))), 3)
            finally:
                server.close()
                await server.wait_closed()


class MessageTests(unittest.TestCase):
    def test_incoming_text_uses_byte_length_and_message_type_zero(self):
        text = "Salom, do‘stim"
        data = text.encode("utf-8")
        body = incoming_text(100002, 100001, text, "20261130160000").body()
        self.assertEqual(struct.unpack_from("<5I", body), (100002, 100001, 0, 0, len(data)))
        self.assertEqual(body[20:-14], data)
        for bad in ("", "x" * 513, "bad\0text"):
            with self.assertRaises(ProtocolError):
                incoming_text(100002, 100001, bad, "20261130160000")

    def test_voice_metadata_and_malformed_length(self):
        audio = b"#!AMR\n" + b"\x3c" + b"\0" * 31
        body = struct.pack("<6I", 100001, 7, 100002, 0, 1, len(audio)) + audio + b"20261130150000"
        message = WatchMessage.parse(Frame.application(1003, body))
        self.assertEqual(message.data, audio)
        self.assertEqual(message.recipient, 100002)
        self.assertEqual(validate_amr(audio), 20)
        with self.assertRaises(ProtocolError):
            WatchMessage.parse(Frame.application(1003, body[:-1]))

    def test_amr_limits_and_invalid_storage_frames(self):
        for data in (b"", b"#!AMR\n", b"#!AMR\n\x3c", b"#!AMR\n\x4c",
                     b"#!AMR\n" + b"\x7c" * 3001):
            with self.subTest(data=data[:20]), self.assertRaises(ValueError):
                validate_amr(data)
        self.assertEqual(validate_amr(b"#!AMR\n" + b"\x7c" * 50), 1000)

    def test_storage_quota_and_idempotent_capture(self):
        with tempfile.TemporaryDirectory() as directory:
            store = PrivateStore(Path(directory))
            store.LIMIT = 4
            path = store.save("test.amr", b"1234")
            self.assertEqual(store.save("test.amr", b"1234"), path)
            with self.assertRaises(OSError):
                store.save("second.amr", b"1")
            self.assertEqual(path.read_bytes(), b"1234")

    def test_storage_file_count_limit_including_empty_files(self):
        with tempfile.TemporaryDirectory() as directory:
            store = PrivateStore(Path(directory))
            store.MAX_FILES = 2
            store.save("one.zptt", b"")
            store.save("two.zptt", b"")
            with self.assertRaises(OSError):
                store.save("three.zptt", b"")


if __name__ == "__main__":
    unittest.main()
