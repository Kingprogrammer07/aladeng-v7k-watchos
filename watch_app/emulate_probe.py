"""Execute the actual ARM entry/probe with Unicorn and a small mock native host.

This validates relocation and call ABI only. It is NOT a display, modem, flash,
filesystem or hardware emulator. No extracted stock code is redistributed.
"""
import argparse
import json
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from scripts.zmaee_app import HEADER_SIZE, inspect_app

try:
    from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE, UC_PROT_READ, UC_PROT_EXEC
    from unicorn.arm_const import (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2,
                                   UC_ARM_REG_R3, UC_ARM_REG_R4, UC_ARM_REG_R5,
                                   UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8,
                                   UC_ARM_REG_R9, UC_ARM_REG_R10, UC_ARM_REG_R11,
                                   UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC)
except ImportError:
    raise SystemExit("Unicorn is required: install watch_app/requirements-test.txt in an isolated venv")

DATA = 0x40000000
STACK = 0x41000000
STOP = DATA + 0x4000
CONTEXT = DATA + 0x1000
SIZE = DATA + 0x2000
DESCRIPTOR = DATA + 0x2100
SHELL, VTABLE = DATA + 0x400, DATA + 0x500
GET_SHELL, CLOSE = DATA + 0x3000, DATA + 0x3020
SAVED = (UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7,
         UC_ARM_REG_R8, UC_ARM_REG_R9, UC_ARM_REG_R10, UC_ARM_REG_R11)


def check(condition: bool, message: str) -> None:
    if not condition:
        raise RuntimeError(message)


def emulate(data: bytes, base: int, probe: bool, root_present: bool = True,
            shell_present: bool = True) -> dict:
    info = inspect_app(data)
    machine = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    machine.mem_map(base, (len(data) + 4095) & ~4095)
    machine.mem_write(base, data)
    machine.mem_map(DATA, 0x10000)
    machine.mem_map(STACK, 0x10000)
    entry = base + HEADER_SIZE

    def write32(address: int, value: int) -> None:
        machine.mem_write(address, struct.pack("<I", value))

    def read32(address: int) -> int:
        return struct.unpack("<I", machine.mem_read(address, 4))[0]

    # Real loader writes this header field before invoking the applet.
    write32(entry - 8, DATA if root_present else 0)
    write32(DATA, GET_SHELL)
    write32(SHELL, VTABLE)
    write32(VTABLE + 0x24, CLOSE)
    for address in (GET_SHELL, CLOSE):
        machine.mem_write(address, struct.pack("<I", 0xe12fff1e))  # BX LR
    machine.mem_protect(base, (len(data) + 4095) & ~4095, UC_PROT_READ | UC_PROT_EXEC)
    calls = []

    def hook(cpu, address, size, user):
        if address == GET_SHELL:
            check(cpu.reg_read(UC_ARM_REG_SP) % 8 == 0, "unaligned native call stack")
            calls.append("GetShell")
            cpu.reg_write(UC_ARM_REG_R0, SHELL if shell_present else 0)
        elif address == CLOSE:
            check(cpu.reg_read(UC_ARM_REG_SP) % 8 == 0, "unaligned close call stack")
            check(cpu.reg_read(UC_ARM_REG_R0) == SHELL, "wrong CloseApplet this")
            check(cpu.reg_read(UC_ARM_REG_R1) == 0, "CloseApplet must use false")
            calls.append("CloseApplet(false)")
            cpu.reg_write(UC_ARM_REG_R0, 0)

    machine.hook_add(UC_HOOK_CODE, hook)

    def run(address: int, args: tuple[int, ...]):
        sentinels = {reg: 0x12300000 + index * 0x111 for index, reg in enumerate(SAVED)}
        for reg, value in sentinels.items():
            machine.reg_write(reg, value)
        for reg, value in zip((UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3), args):
            machine.reg_write(reg, value)
        stack = STACK + 0x8000
        machine.reg_write(UC_ARM_REG_SP, stack)
        machine.reg_write(UC_ARM_REG_LR, STOP)
        machine.emu_start(address, STOP, timeout=1_000_000, count=10000)
        check(machine.reg_read(UC_ARM_REG_PC) == STOP, "execution did not return within instruction budget")
        check(machine.reg_read(UC_ARM_REG_SP) == stack, "stack pointer not restored")
        for reg, value in sentinels.items():
            check(machine.reg_read(reg) == value, "callee-saved register changed")

    machine.mem_write(DESCRIPTOR, b"\xa5" * 16)
    run(entry, (SIZE, DESCRIPTOR, 0, 0))
    context_size = read32(SIZE)
    handler = read32(DESCRIPTOR + 8)
    check(context_size == 80, f"unexpected module context size {context_size}")
    check(read32(DESCRIPTOR) == 0 and read32(DESCRIPTOR + 4) == 0, "descriptor reserved fields not zero")
    check(read32(DESCRIPTOR + 12) == 0xa5a5a5a5, "descriptor write overrun")
    check(entry <= handler < base + info.end_offset, "handler outside applet")
    if probe:
        host_prefix = b"\xa7" * 72
        machine.mem_write(CONTEXT, host_prefix + b"\0" * 8 + b"\x5a" * 16)
        run(handler, (CONTEXT, 0, 0, 0))
        check(machine.reg_read(UC_ARM_REG_R0) == 0, "handler return differs from stock convention")
        expected = ([] if not root_present else ["GetShell"]
                    + (["CloseApplet(false)"] if shell_present else []))
        check(calls == expected, f"unexpected native calls: {calls}")
        check(bytes(machine.mem_read(CONTEXT, 72)) == host_prefix, "host context overwritten")
        check(bytes(machine.mem_read(CONTEXT + 80, 16)) == b"\x5a" * 16, "context write overrun")
        check(read32(CONTEXT + 72) == (2 if root_present and shell_present else 1), "incorrect probe stage")
        for event in (1, 123):  # teardown and unknown events must not invoke host APIs
            run(handler, (CONTEXT, event, 0, 0))
            check(machine.reg_read(UC_ARM_REG_R0) == 0, "event return differs from stock convention")
        check(calls == expected, "teardown/unknown event called native API")
    return {"base": hex(base), "context_size": context_size,
            "handler_offset": hex(handler - entry), "calls": calls,
            "root_present": root_present, "shell_present": shell_present,
            "mode": "probe events" if probe else "descriptor only"}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("--stock-descriptor-only", action="store_true",
                        help="run only a known stock app entry; never execute its event handler")
    args = parser.parse_args()
    data = args.input.read_bytes()
    results = []
    for base in (0x100000, 0x510000, 0x10000000):
        results.append(emulate(data, base, not args.stock_descriptor_only))
    if not args.stock_descriptor_only:
        results += [emulate(data, 0x100000, True, False),
                    emulate(data, 0x100000, True, True, False)]
    print(json.dumps({"results": results, "hardware_validated": False}, indent=2))


if __name__ == "__main__":
    main()
