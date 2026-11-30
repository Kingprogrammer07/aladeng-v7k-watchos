"""MediaTek MT6261/MT2503 BROM probe, dumper, RAM runner, and safe flasher via WinUSB (0E8D:0003)."""

import argparse
import os
import struct
import sys
import time
import libusb_package
import usb.core
import usb.util

VID = 0x0E8D
PID = 0x0003

CMD_LEGACY_READ = 0xA2
CMD_READ16 = 0xD0
CMD_READ32 = 0xD1
CMD_WRITE16 = 0xD2
CMD_WRITE32 = 0xD4
CMD_JUMP_DA = 0xD5
CMD_SEND_DA = 0xD7
CMD_GET_BL_VER = 0xFE
CMD_GET_VERSION = 0xFF

OS_REGION_START = 0x020000
OS_REGION_MAX_END = 0x460000
RESTORE_MAX_END = 0x6F6000

DEFAULT_PAYLOAD = os.path.join(
    os.path.dirname(os.path.abspath(__file__)),
    "tools",
    "mediatek_flash",
    "payload",
    "payload.bin",
)


def mtk_xor_checksum(data: bytes) -> int:
    chk = 0
    n = len(data) & ~1
    for i in range(0, n, 2):
        chk ^= data[i] | (data[i + 1] << 8)
    if len(data) & 1:
        chk ^= data[-1]
    return chk


def spd_checksum(data: bytes) -> int:
    crc = 0
    for i in range(0, len(data) - 1, 2):
        crc += data[i] | (data[i + 1] << 8)
    crc = (crc >> 16) + (crc & 0xFFFF)
    crc += crc >> 16
    return (~crc) & 0xFFFF


def wait_for_device(wait_s: int, wait_replug: bool = False) -> usb.core.Device:
    backend = libusb_package.get_libusb1_backend()
    deadline = time.time() + wait_s
    if wait_replug:
        print("Avval soatni USB dan uzing...", flush=True)
        while usb.core.find(idVendor=VID, idProduct=PID, backend=backend) is not None:
            if time.time() >= deadline:
                raise RuntimeError("Soat USB dan uzilmadi.")
            time.sleep(0.1)
    printed = False
    while True:
        dev = usb.core.find(idVendor=VID, idProduct=PID, backend=backend)
        if dev is not None:
            return dev
        if time.time() >= deadline:
            raise RuntimeError("0E8D:0003 kutish vaqti tugadi.")
        if not printed:
            print("Soat BROM ulanishini kutyapman (qayta ulang)...", flush=True)
            printed = True
        time.sleep(0.05)


class BromClient:
    def __init__(self, wait_s: int = 30, timeout_ms: int = 1000, wait_replug: bool = False):
        dev = wait_for_device(wait_s, wait_replug=wait_replug)
        deadline = time.time() + 5.0
        while True:
            try:
                try:
                    dev.set_configuration()
                except usb.core.USBError:
                    pass
                cfg = dev.get_active_configuration()
                ep_in = ep_out = data_intf = None
                for intf in cfg:
                    for ep in intf:
                        if usb.util.endpoint_type(ep.bmAttributes) == usb.util.ENDPOINT_TYPE_BULK:
                            if usb.util.endpoint_direction(ep.bEndpointAddress) == usb.util.ENDPOINT_IN:
                                ep_in = ep.bEndpointAddress
                            else:
                                ep_out = ep.bEndpointAddress
                            data_intf = intf.bInterfaceNumber
                if ep_in is None or ep_out is None:
                    raise RuntimeError("USB bulk endpointlar topilmadi.")
                usb.util.claim_interface(dev, data_intf)
                break
            except (NotImplementedError, usb.core.USBError):
                if time.time() >= deadline:
                    raise
                time.sleep(0.05)
                backend = libusb_package.get_libusb1_backend()
                new_dev = usb.core.find(idVendor=VID, idProduct=PID, backend=backend)
                if new_dev is not None:
                    dev = new_dev

        self.dev = dev
        self.ep_in = ep_in
        self.ep_out = ep_out
        self.timeout = timeout_ms
        self._rx_buf = bytearray()

    def drain(self) -> bytes:
        drained = bytearray(self._rx_buf)
        self._rx_buf.clear()
        while True:
            try:
                chunk = self.dev.read(self.ep_in, 1024, timeout=50)
                if not chunk:
                    break
                drained.extend(chunk)
            except usb.core.USBError:
                break
        return bytes(drained)

    def send(self, data: bytes) -> None:
        n = self.dev.write(self.ep_out, data, timeout=self.timeout)
        if n != len(data):
            raise RuntimeError(f"USB write qisqa: {n}/{len(data)}")

    def recv(self, length: int, timeout_ms: int | None = None) -> bytes:
        to = self.timeout if timeout_ms is None else timeout_ms
        while len(self._rx_buf) < length:
            chunk = self.dev.read(self.ep_in, 1024, timeout=to)
            if not chunk:
                raise RuntimeError("USB read bo'sh")
            self._rx_buf.extend(chunk)
        out = bytes(self._rx_buf[:length])
        del self._rx_buf[:length]
        return out

    def echo(self, data: bytes) -> None:
        self.send(data)
        rx = self.recv(len(data))
        if rx != data:
            raise RuntimeError(f"Echo xatosi: sent={data.hex()} recv={rx.hex()}")

    def echo8(self, v: int) -> None:
        self.echo(bytes([v & 0xFF]))

    def echo32(self, v: int) -> None:
        self.echo(struct.pack(">I", v))

    def recv8(self, timeout_ms: int | None = None) -> int:
        return self.recv(1, timeout_ms)[0]

    def recv16(self) -> int:
        return struct.unpack(">H", self.recv(2))[0]

    def recv32(self) -> int:
        return struct.unpack(">I", self.recv(4))[0]

    def status(self) -> int:
        st = self.recv16()
        if st >= 0xFF:
            raise RuntimeError(f"BROM status xato: 0x{st:04x}")
        return st

    def handshake(self, wait_s: int = 10) -> bool:
        self.drain()
        deadline = time.time() + wait_s
        while True:
            self.send(b"\xA0")
            try:
                r = self.recv8(timeout_ms=100)
            except usb.core.USBError:
                r = None
            if r == 0x5F:
                self.send(b"\x0A\x50\x05")
                tail = self.recv(3, timeout_ms=500)
                if tail != b"\xF5\xAF\xFA":
                    raise RuntimeError(f"Handshake tail xato: {tail.hex()}")
                return True
            if r == 0xA0:
                return False
            if time.time() >= deadline:
                raise RuntimeError("Handshake javob bermadi")
            time.sleep(0.02)

    def legacy_read16(self, addr: int) -> int:
        self.echo8(CMD_LEGACY_READ)
        self.echo32(addr)
        self.echo32(1)
        return self.recv16()

    def read32(self, addr: int) -> int:
        self.echo8(CMD_READ32)
        self.echo32(addr)
        self.echo32(1)
        self.status()
        val = self.recv32()
        self.status()
        return val

    def write16(self, addr: int, val: int) -> None:
        self.echo8(CMD_WRITE16)
        self.echo32(addr)
        self.echo32(1)
        self.status()
        self.echo(struct.pack(">H", val))
        self.status()

    def write32(self, addr: int, val: int) -> None:
        self.echo8(CMD_WRITE32)
        self.echo32(addr)
        self.echo32(1)
        self.status()
        self.echo32(val)
        self.status()

    def probe(self) -> dict:
        fresh = self.handshake()
        if not fresh:
            raise RuntimeError(
                "0xA0 -> 0xA0 qaytdi (BROM handshake oynasi o'tgan). Soatni o'chirib/qayta ulab darhol urinib ko'ring."
            )

        info = [self.legacy_read16(0x80000000 + i * 4) for i in range(4)]

        self.send(bytes([CMD_GET_VERSION]))
        brom_ver = self.recv8()
        self.send(bytes([CMD_GET_BL_VER]))
        bl_ver = self.recv8()

        return {
            "brom_ver": brom_ver,
            "bl_ver": bl_ver,
            "bb_hw": info[0],
            "bb_sw": info[1],
            "hw_code": info[2],
            "hw_sb": info[3],
        }

    def init_brom_safe(self) -> dict:
        info = self.probe()
        chip = info["hw_code"]
        if chip not in (0x6260, 0x6261, 0x2502, 0x2503):
            raise RuntimeError(f"Kutilmagan chip ID 0x{chip:04X}; to'xtatildi.")
        self.write16(0xA0030000, 0x2200)  # watchdog off
        return info

    def read_chunk(self, addr: int, n: int) -> bytes:
        self.echo8(CMD_READ32)
        self.echo32(addr)
        self.echo32(n >> 2)
        st = self.recv16()
        if st != 0:
            raise RuntimeError(f"read32 status xato 0x{st:04x} @ 0x{addr:08x}")
        raw = self.recv(n)
        st2 = self.recv16()
        if st2 != 0:
            raise RuntimeError(f"read32 end status xato 0x{st2:04x} @ 0x{addr:08x}")
        words = struct.unpack(f">{n // 4}I", raw)
        return struct.pack(f"<{n // 4}I", *words)

    def detect_flash_size(self) -> int:
        head = self.read_chunk(0x00000000, 64)
        for mb in (4, 8, 16):
            addr = mb * 1024 * 1024
            try:
                sample = self.read_chunk(addr, 64)
            except Exception:
                return addr
            if sample == head:
                return addr
        return 16 * 1024 * 1024

    def dump_flash(self, size: int | None, out_path: str) -> int:
        info = self.init_brom_safe()
        print(f"Chip: HW={info['hw_code']:04X} BROM=0x{info['brom_ver']:02X}", flush=True)
        val = self.read32(0xA0510000)
        if not (val & 2):
            self.write32(0xA0510000, val | 2)

        if size is None:
            size = self.detect_flash_size()

        step = 1024
        read_total = 0
        with open(out_path, "wb") as f:
            off = 0
            while off < size:
                n = min(step, size - off)
                f.write(self.read_chunk(off, n))
                off += n
                read_total += n
                if read_total % (256 * 1024) == 0 or off == size:
                    print(f"Dump: {read_total // 1024} KB / {size // 1024} KB", flush=True)
        return read_total

    def send_da(self, addr: int, data: bytes, sig_len: int = 0) -> None:
        self.echo8(CMD_SEND_DA)
        self.echo32(addr)
        self.echo32(len(data))
        self.echo32(sig_len)
        self.status()

        for i in range(0, len(data), 1024):
            self.send(data[i : i + 1024])
        chk_rx = self.recv16()
        chk_calc = mtk_xor_checksum(data)
        if chk_rx != chk_calc:
            raise RuntimeError(f"DA checksum xato: recv=0x{chk_rx:04X} calc=0x{chk_calc:04X}")
        self.status()

    def jump_da(self, addr: int) -> None:
        self.echo8(CMD_JUMP_DA)
        self.echo32(addr)
        self.status()

    def run_ram(self, bin_path: str, addr: int = 0x70008000, listen_s: float = 0.0) -> None:
        data = open(bin_path, "rb").read()
        if not data or len(data) > 48 * 1024:
            raise RuntimeError(f"RAM payload hajmi mos emas: {len(data)} bayt")
        info = self.init_brom_safe()
        print(f"Chip: HW={info['hw_code']:04X} -> SRAM 0x{addr:08X} ga yuklanmoqda ({len(data)} bayt)...", flush=True)
        self.send_da(addr, data, 0)
        self.jump_da(addr)
        print("RAM da ishga tushirildi!", flush=True)
        if listen_s > 0:
            deadline = time.time() + listen_s
            while time.time() < deadline:
                try:
                    chunk = self.dev.read(self.ep_in, 1024, timeout=200).tobytes()
                    if chunk:
                        print(f"[RAM->USB] {chunk.decode('utf-8', errors='replace')!r} ({chunk.hex()})", flush=True)
                except usb.core.USBError:
                    pass

    # --- Custom payload (0x55 SFI) methods ---
    def _sfi_cmd(self, msg: bytes, rlen: int, qpi: int = 0) -> bytes:
        mlen = len(msg)
        self.echo8(0x55)
        pad = b"\x00" if (mlen & 1) else b""
        hdr = struct.pack("<HH", mlen | (qpi << 15), rlen) + msg + pad
        pkt = hdr + struct.pack("<H", spd_checksum(hdr))
        self.send(pkt)
        rlen2 = (rlen + 3) & ~1
        rx = self.recv(rlen2, timeout_ms=3000)
        if spd_checksum(rx) != 0:
            raise RuntimeError(f"SFI rx checksum xato: {rx.hex()}")
        return rx[:rlen]

    def sfi_jedec_id(self) -> bytes:
        return self._sfi_cmd(b"\x9F", 3)

    def sfi_read_status(self) -> int:
        return self._sfi_cmd(b"\x05", 1)[0]

    def sfi_write_enable(self) -> None:
        self._sfi_cmd(b"\x06", 0)
        while not (self.sfi_read_status() & 2):
            pass

    def sfi_read(self, addr: int, size: int) -> bytes:
        out = bytearray()
        while size > 0:
            n = min(128, size)
            msg = bytes([0x03, (addr >> 16) & 0xFF, (addr >> 8) & 0xFF, addr & 0xFF])
            out.extend(self._sfi_cmd(msg, n))
            addr += n
            size -= n
        return bytes(out)

    def sfi_erase_4k(self, addr: int) -> None:
        assert (addr & 0xFFF) == 0
        self.sfi_write_enable()
        msg = bytes([0x20, (addr >> 16) & 0xFF, (addr >> 8) & 0xFF, addr & 0xFF])
        self._sfi_cmd(msg, 0)
        while self.sfi_read_status() & 1:
            time.sleep(0.002)

    def sfi_page_program(self, addr: int, chunk: bytes) -> None:
        assert 1 <= len(chunk) <= 128
        assert (addr & 0xFF) + len(chunk) <= 256
        self.sfi_write_enable()
        msg = bytes([0x02, (addr >> 16) & 0xFF, (addr >> 8) & 0xFF, addr & 0xFF]) + chunk
        self._sfi_cmd(msg, 0)
        while self.sfi_read_status() & 1:
            pass

    def sfi_write_range(self, base_addr: int, data: bytes) -> None:
        end_addr = base_addr + len(data)
        sec_start = base_addr & ~0xFFF
        sec_end = (end_addr + 0xFFF) & ~0xFFF
        total_sectors = (sec_end - sec_start) // 0x1000
        for idx, sec in enumerate(range(sec_start, sec_end, 0x1000)):
            # Preserve surrounding bytes if partial sector
            sec_buf = bytearray(self.sfi_read(sec, 0x1000))
            ov_start = max(sec, base_addr)
            ov_end = min(sec + 0x1000, end_addr)
            new_slice = data[ov_start - base_addr : ov_end - base_addr]
            if sec_buf[ov_start - sec : ov_end - sec] == new_slice:
                continue
            sec_buf[ov_start - sec : ov_end - sec] = new_slice
            self.sfi_erase_4k(sec)
            for off in range(0, 0x1000, 128):
                blk = bytes(sec_buf[off : off + 128])
                if any(b != 0xFF for b in blk):
                    self.sfi_page_program(sec + off, blk)
            if (idx + 1) % 8 == 0 or idx + 1 == total_sectors:
                print(f"Flash: {idx + 1}/{total_sectors} sektor", flush=True)

    def flash_region(self, addr: int, data: bytes, max_end: int, verify: bool = True, reboot: bool = True) -> None:
        if addr < OS_REGION_START or (addr + len(data)) > max_end:
            raise RuntimeError(
                f"XAVFSIZLIK TO'XTATUVI: 0x{addr:06X}..0x{addr+len(data):06X} "
                f"ruxsat etilgan 0x{OS_REGION_START:06X}..0x{max_end:06X} chegarasidan tashqarida!"
            )
        payload = open(DEFAULT_PAYLOAD, "rb").read()
        info = self.init_brom_safe()
        print(f"Chip: HW={info['hw_code']:04X} | SFI payload yuklanmoqda...", flush=True)
        self.send_da(0x70008000, payload, 0)
        self.jump_da(0x70008000)

        jedec = self.sfi_jedec_id()
        print(f"SPI Flash JEDEC ID: {jedec.hex()}", flush=True)

        self.sfi_write_range(addr, data)
        if verify:
            print("Readback tekshirilmoqda...", flush=True)
            rb = self.sfi_read(addr, len(data))
            if rb != data:
                raise RuntimeError("Verify xatosi: yozilgan ma'lumot mos kelmadi!")
            print("Verify OK!", flush=True)
        if reboot:
            print("Soat qayta yuklanmoqda...", flush=True)
            # Clear USBDL flag so SF_BOOT boots into flash instead of looping BROM
            try:
                self.write16(0xA0700A80, 0xC000)
                self.write16(0xA0700A28, 0x4000)
                self.write32(0xA003001C, 0x1209)
            except Exception:
                pass


def main() -> int:
    p = argparse.ArgumentParser()
    p.add_argument("--wait", type=int, default=60, help="USB ulanishini kutish (soniya)")
    p.add_argument("--replug", action="store_true", help="Avval uzilib keyin qayta ulanishini kutish")
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("probe")

    dp = sub.add_parser("dump")
    dp.add_argument("--size", default="auto", help="Flash hajmi baytda yoki 'auto'")
    dp.add_argument("--out", default="backup_v7k.bin")

    rp = sub.add_parser("run_ram")
    rp.add_argument("bin_path")
    rp.add_argument("--addr", default="0x70008000")
    rp.add_argument("--listen", type=float, default=0.0)

    fp = sub.add_parser("flash_os")
    fp.add_argument("bin_path")
    fp.add_argument("--addr", default="0x020000")
    fp.add_argument("--no-verify", action="store_true")
    fp.add_argument("--no-reboot", action="store_true")
    fp.add_argument("--raw", action="store_true")

    rs = sub.add_parser("restore")
    rs.add_argument("backup_path")
    rs.add_argument("--size", default="0x6D6000", help="0x020000 dan tiklanadigan hajm (default VIVA oxirigacha)")
    rs.add_argument("--no-reboot", action="store_true")

    args = p.parse_args()
    client = BromClient(wait_s=args.wait, wait_replug=args.replug)

    if args.cmd == "probe":
        info = client.probe()
        print(
            f"OK! HW={info['hw_code']:04X} SB={info['hw_sb']:04X} "
            f"BB_HW={info['bb_hw']:04X} BB_SW={info['bb_sw']:04X} "
            f"BROM=0x{info['brom_ver']:02X} BL=0x{info['bl_ver']:02X}"
        )
    elif args.cmd == "dump":
        size = None if args.size == "auto" else int(args.size, 0)
        total = client.dump_flash(size, args.out)
        print(f"Saqlandi: {args.out} ({total} bayt)")
    elif args.cmd == "run_ram":
        client.run_ram(args.bin_path, int(args.addr, 0), args.listen)
    elif args.cmd == "flash_os":
        data = open(args.bin_path, "rb").read()
        if not args.raw and (data[:4] != b"MMM\x01" or data[8:17] != b"FILE_INFO"):
            raise RuntimeError("GFH FILE_INFO sarlavhasi topilmadi (--raw bilan majburlash mumkin).")
        client.flash_region(
            int(args.addr, 0),
            data,
            OS_REGION_MAX_END,
            verify=not args.no_verify,
            reboot=not args.no_reboot,
        )
    elif args.cmd == "restore":
        raw = open(args.backup_path, "rb").read()
        sz = int(args.size, 0)
        chunk = raw[OS_REGION_START : OS_REGION_START + sz]
        client.flash_region(
            OS_REGION_START,
            chunk,
            RESTORE_MAX_END,
            verify=True,
            reboot=not args.no_reboot,
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
