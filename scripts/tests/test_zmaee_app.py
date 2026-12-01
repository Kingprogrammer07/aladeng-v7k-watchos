from pathlib import Path
import struct
import unittest

from scripts.zmaee_app import AppFormatError, HEADER_SIZE, inspect_app, scan_rom, extract_app


def fixture() -> bytearray:
    data = bytearray(HEADER_SIZE + 16)
    struct.pack_into("<4I", data, 0, 0x9001, 1, 0x02000001, 16)
    data[0x14:0x19] = b"Probe"
    struct.pack_into("<5I", data, 0x174, 240, 240, 240, 240, 0x1000)
    struct.pack_into("<4I", data, HEADER_SIZE, 0xea000000, 0, 0xe3a00000, 0xe12fff1e)
    return data


class AppTests(unittest.TestCase):
    def test_wrapper_boundary_and_relative_arm_entry(self):
        data = b"\x10\x00\x00\x00" + fixture() + b"ZMBM"
        app = inspect_app(data, 4)
        self.assertEqual(app.title, "Probe")
        self.assertEqual(app.entry_offset, 4 + HEADER_SIZE)
        self.assertEqual(app.branch_target, app.entry_offset + 8)
        self.assertEqual(data[app.end_offset:], b"ZMBM")

    def test_malformed_input_and_escaping_branch(self):
        variants = [fixture()[:-1], fixture()[:50]]
        for offset, value in ((12, 0xfffffffc), (0x174, 0), (0x17c, 239),
                              (HEADER_SIZE, 0xea7fffff)):
            data = fixture()
            struct.pack_into("<I", data, offset, value)
            variants.append(data)
        for data in variants:
            with self.subTest(size=len(data)), self.assertRaises(AppFormatError):
                inspect_app(data)

    def test_rom_scanning_excludes_bootloader_and_nvram(self):
        data = bytearray(0x460000 + HEADER_SIZE + 16)
        app = fixture()
        for offset in (0, 0x22000, 0x460000):
            data[offset:offset + len(app)] = app
        self.assertEqual([a.offset for a in scan_rom(data)], [0x22000])

    def test_stock_extraction_cannot_write_to_watch_or_workspace_source(self):
        data = fixture()
        info = inspect_app(data)
        for target in (Path("E:/zmaee"), Path("scripts"), Path("var/../server")):
            with self.subTest(target=target), self.assertRaises(AppFormatError):
                extract_app(data, info, target)


if __name__ == "__main__":
    unittest.main()
