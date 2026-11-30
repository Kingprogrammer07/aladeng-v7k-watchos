"""Extract GC9305F LCD init, GPIO/LCD reset, PMU/Backlight, and I2C/Touch details from backup_v7k.bin."""

import struct
import subprocess

OBJDUMP = r"C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.2 rel1\bin\arm-none-eabi-objdump.exe"
BIN_PATH = r"c:\Users\Admin\Desktop\smart\backup_v7k.bin"

data = open(BIN_PATH, "rb").read()

# 1. Check 0x100608a8 literal -> 0x100CB9B8
lcd_rst_byte = data[0x0CB9B8]
print(f"LCD_RST pin byte @ 0x0CB9B8: 0x{lcd_rst_byte:02X} (raw-0x80 = {lcd_rst_byte - 0x80})")
print(f"Bytes around 0x0CB9B0: {data[0x0CB9B0:0x0CB9D0].hex()}")

# 2. Disassemble 0x0604a8..0x061600 to extract exact GC9305F CMD/DATA sequence
tmp_bin = r"c:\Users\Admin\Desktop\smart\scripts\gc9305_init.bin"
open(tmp_bin, "wb").write(data[0x060400:0x061800])
out = subprocess.check_output(
    [OBJDUMP, "-D", "-b", "binary", "-m", "arm", "-M", "force-thumb", "--adjust-vma=0x10060400", tmp_bin],
    text=True,
    encoding="utf-8",
    errors="replace",
)

# Very simple Thumb state tracker for movs rX, #imm and strh rX, [r5, #0|#16]
regs = {}
seq = []
for line in out.splitlines():
    parts = line.split("\t")
    if len(parts) < 3:
        continue
    addr_s = parts[0].strip().rstrip(":")
    try:
        addr = int(addr_s, 16)
    except ValueError:
        continue
    if addr < 0x1006050A or addr > 0x10061400:
        continue
    asm = " ".join(parts[2:]).split("@")[0].strip()
    if asm.startswith("movs "):
        toks = asm.replace(",", "").split()
        if len(toks) == 3 and toks[2].startswith("#"):
            regs[toks[1]] = int(toks[2][1:], 0)
    elif asm.startswith("adds "):
        toks = asm.replace(",", "").split()
        if len(toks) == 3 and toks[2].startswith("#") and toks[1] in regs:
            regs[toks[1]] += int(toks[2][1:], 0)
    elif asm.startswith("strh "):
        # e.g. strh r0, [r5, #0] or strh r1, [r5, #16]
        if "[r5, #0]" in asm:
            reg = asm.split(",")[0].split()[1]
            seq.append(("CMD", regs.get(reg)))
        elif "[r5, #16]" in asm:
            reg = asm.split(",")[0].split()[1]
            seq.append(("DAT", regs.get(reg)))
    elif asm.startswith("bl "):
        target = asm.split()[1]
        if target == "0x1007324c":
            seq.append(("DELAY_MS", regs.get("r0")))
        else:
            seq.append(("BL", target))

print(f"\n=== GC9305F Init Sequence ({len(seq)} ops) ===")
cur_cmd = None
cur_data = []
for kind, val in seq:
    if kind == "CMD":
        if cur_cmd is not None:
            dhex = " ".join(f"{x:02X}" if x is not None else "??" for x in cur_data)
            print(f"  CMD 0x{cur_cmd:02X} : [{dhex}]")
        cur_cmd = val
        cur_data = []
    elif kind == "DAT":
        cur_data.append(val)
    elif kind == "DELAY_MS":
        if cur_cmd is not None:
            dhex = " ".join(f"{x:02X}" if x is not None else "??" for x in cur_data)
            print(f"  CMD 0x{cur_cmd:02X} : [{dhex}]")
            cur_cmd = None
            cur_data = []
        print(f"  DELAY {val} ms")
if cur_cmd is not None:
    dhex = " ".join(f"{x:02X}" if x is not None else "??" for x in cur_data)
    print(f"  CMD 0x{cur_cmd:02X} : [{dhex}]")
