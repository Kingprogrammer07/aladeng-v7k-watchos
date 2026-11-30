#!/usr/bin/env python3
"""Verify compiled WatchOS ELF/GFH image before flashing."""
import struct
import subprocess
from pathlib import Path

BIN_PATH = Path(r"c:\Users\Admin\Desktop\smart\os\build\watchos_gfh.bin")
ELF_PATH = Path(r"c:\Users\Admin\Desktop\smart\os\build\watchos_flash.elf")
SIZE_EXE = r"C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.2 rel1\bin\arm-none-eabi-size.exe"
NM_EXE = r"C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.2 rel1\bin\arm-none-eabi-nm.exe"

data = BIN_PATH.read_bytes()
assert len(data) > 0x500 + 64, f"Image too short: {len(data)}"
assert len(data) <= (0x460000 - 0x020000), f"Image exceeds OS region: {len(data)}"

magic, sz_type = struct.unpack_from("<II", data, 0)
assert (magic & 0xFFFFFF) == 0x4D4D4D, f"Bad GFH magic: {magic:#x}"
assert (sz_type & 0xFFFF) == 0x38 and (sz_type >> 16) == 0, f"Bad FILE_INFO hdr: {sz_type:#x}"
assert data[8:17] == b"FILE_INFO", f"Bad FILE_INFO name: {data[8:20]}"

file_ver, file_type, flash_dev, sig_type = struct.unpack_from("<IHBB", data, 0x14)
load_addr, file_len, max_size, content_off, sig_len, jump_off, attr = struct.unpack_from("<7I", data, 0x1C)
assert file_type == 0x0100, f"Unexpected file_type: {file_type:#x}"
assert flash_dev == 7, f"Unexpected flash_dev: {flash_dev}"
assert sig_type == 0 and sig_len == 0, f"Signature must be SIG_NONE: {sig_type}, {sig_len}"
assert load_addr == 0x10020000, f"Bad load_addr: {load_addr:#x}"
assert file_len == len(data), f"file_len mismatch: {file_len} != {len(data)}"
assert content_off == 0x500 and jump_off == 0x500, f"Bad offsets: {content_off:#x}, {jump_off:#x}"

first_word = struct.unpack_from("<I", data, 0x500)[0]
assert first_word == 0xE10F0000, f"Bad ARM entry instruction at +0x500: {first_word:#010x}"

nm_out = subprocess.check_output([NM_EXE, str(ELF_PATH)], text=True)
assert "10020500 T _start" in nm_out, "_start symbol must be linked at exact 0x10020500!"

out = subprocess.check_output([SIZE_EXE, str(ELF_PATH)], text=True)
print(out.strip())
print(f"VERIFY OK: {BIN_PATH.name} = {len(data)} bytes (5 sectors), _start=0x10020500 entry={first_word:#010x}")
