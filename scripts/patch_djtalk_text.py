"""Prepare an additive DJTalk text-editor VIVA candidate. Never flashes a watch.

Preserves the stock app entry/UI/voice implementation and every archive index.
Only the short-recording branch, unused SDK stubs, app checksum and previously
authorized server hostname/port slots may differ from the golden VIVA slice.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from scripts.zmaee_app import inspect_app

START, END = 0x20000, 0x460000
CONTAINER = 0x2536a4
HOOK_SITE, CAVE, CAVE_END = 0x26e680, 0x276934, 0x276ae0
ZPTT_HOST = 0x28121c
STOCK_APP_MD5 = bytes.fromhex("95f0cc2ff2f9db238454319b476e3860")


def branch(source: int,target: int,link: bool=False) -> bytes:
    delta=target-source-8
    if delta%4 or not -(1<<25)<=delta<(1<<25):raise ValueError("ARM branch out of range/alignment")
    return struct.pack("<I",(0xeb000000 if link else 0xea000000)|((delta//4)&0xffffff))


def locate(rom: bytes):
    if len(rom)!=16*1024*1024:raise ValueError("expected full 16 MiB stock backup")
    if rom[CONTAINER:CONTAINER+4]!=b"zmr2":raise ValueError("unsupported stock container")
    count,total,reserved=struct.unpack_from("<3I",rom,CONTAINER+4)
    if count!=16 or total!=0x33274 or reserved:raise ValueError("unsupported container geometry")
    records=[]
    for i in range(count):
        key,offset,size=struct.unpack_from("<16sII",rom,CONTAINER+16+i*24)
        if offset<16+count*24 or offset+size>total:raise ValueError("archive member escapes container")
        records.append((key,CONTAINER+offset,size))
    selected=[r for r in records if r[0]==hashlib.md5(b"00000515.app").digest()]
    if len(selected)!=1:raise ValueError("stock DJTalk app not uniquely identified")
    _,app_start,app_size=selected[0]
    info=inspect_app(rom,app_start,END)
    if (app_start,app_size,info.entry_offset,info.end_offset)!=(0x253834,0x26110,0x2539bc,0x279944):
        raise ValueError("unexpected stock app layout")
    digest=hashlib.md5(rom[app_start:app_start+app_size]).digest()
    if digest!=STOCK_APP_MD5:raise ValueError("unsupported/modified stock DJTalk; refusing speculative patch")
    checksums=[r for r in records if r[2]==16 and rom[r[1]:r[1]+16]==digest]
    if len(checksums)!=1 or checksums[0][1]!=0x286908:raise ValueError("app checksum record missing")
    if rom[HOOK_SITE:HOOK_SITE+4]!=branch(HOOK_SITE,0x27626c,True):
        raise ValueError("short recording hook site differs from verified stock instruction")
    # There are no static branch callers into the selected SDK interval.
    for pos in range(info.entry_offset,info.end_offset-3,4):
        instruction=struct.unpack_from("<I",rom,pos)[0]
        if instruction&0x0e000000!=0x0a000000 or CAVE<=pos<CAVE_END:continue
        displacement=instruction&0xffffff
        if displacement&0x800000:displacement-=1<<24
        target=pos+8+displacement*4
        if CAVE<=target<CAVE_END:raise ValueError(f"SDK cave has branch caller at {pos:#x}")
    return info,checksums[0][1]


def prepare(rom:bytes,hook:bytes,host:str="v7k.softhub.uz"):
    info,checksum=locate(rom)
    if not hook or len(hook)%4 or len(hook)>CAVE_END-CAVE:raise ValueError("hook does not fit verified SDK interval")
    encoded=host.encode("ascii")
    if not 1<=len(encoded)<=15:raise ValueError("hostname must fit 15 ASCII bytes")
    result=bytearray(rom[START:END]);allowed=[]
    def replace(address,body):
        result[address-START:address-START+len(body)]=body
        allowed.append((address,address+len(body)))
    for match in re.finditer(rb"wad\.zmapp\.com\x00+",rom[START:END]):
        address=START+match.start();length=match.end()-match.start()
        if len(encoded)+1>length:raise ValueError("hostname slot too short")
        replace(address,encoded.ljust(length,b"\0"))
        old_port=struct.unpack_from("<I",rom,address-4)[0]
        if 1024<=old_port<=65535:replace(address-4,struct.pack("<I",9028 if address==ZPTT_HOST else 9022))
    replace(HOOK_SITE,branch(HOOK_SITE,CAVE))
    replace(CAVE,hook)
    new_app=bytes(result[info.offset-START:info.end_offset-START])
    replace(checksum,hashlib.md5(new_app).digest())
    verify(rom,bytes(result),hook,host)
    return bytes(result),{"allowed_ranges":[[hex(a),hex(b)] for a,b in allowed],
                           "hook_bytes":len(hook),"app_header_preserved":True,
                           "archive_index_preserved":True,"hardware_validated":False,
                           "native_ime_callback_requires_hardware_test":True}


def verify(rom:bytes,candidate:bytes,hook:bytes,host:str="v7k.softhub.uz"):
    info,checksum=locate(rom)
    if len(candidate)!=END-START:raise ValueError("VIVA size mismatch")
    expected=bytearray(rom[START:END])
    encoded=host.encode("ascii")
    for match in re.finditer(rb"wad\.zmapp\.com\x00+",rom[START:END]):
        at=match.start();size=match.end()-at
        if not encoded or len(encoded)>=size:raise ValueError("invalid hostname slot")
        expected[at:at+size]=encoded.ljust(size,b"\0")
        old=struct.unpack_from("<I",rom,START+at-4)[0]
        if 1024<=old<=65535:struct.pack_into("<I",expected,at-4,9028 if START+at==ZPTT_HOST else 9022)
    if not hook or len(hook)%4 or len(hook)>CAVE_END-CAVE:raise ValueError("invalid hook length")
    expected[HOOK_SITE-START:HOOK_SITE-START+4]=branch(HOOK_SITE,CAVE)
    expected[CAVE-START:CAVE-START+len(hook)]=hook
    digest=hashlib.md5(expected[info.offset-START:info.end_offset-START]).digest()
    expected[checksum-START:checksum-START+16]=digest
    if candidate!=expected:raise ValueError("unexpected candidate bytes outside exact requested edits")
    if candidate[:0x500]!=rom[START:START+0x500]:raise ValueError("stock GFH header changed")
    if candidate[info.offset-START:info.entry_offset-START]!=rom[info.offset:info.entry_offset]:
        raise ValueError("stock app header changed")
    if candidate[CONTAINER-START:CONTAINER-START+16+16*24]!=rom[CONTAINER:CONTAINER+16+16*24]:
        raise ValueError("archive filename index changed")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rom",type=Path,default=ROOT/"backup_v7k.bin")
    parser.add_argument("--verify",type=Path,help="Verify an existing candidate without rebuilding or writing files")
    parser.add_argument("--toolchain",type=Path,default=Path(r"C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.2 rel1\bin"))
    args=parser.parse_args()
    if args.verify:
        verify(args.rom.read_bytes(),args.verify.read_bytes(),
               (ROOT/"var/djtalk-text-patch/hook.bin").read_bytes())
        print("Exact candidate verification OK; no USB access or files changed")
        return
    output=ROOT/"var/djtalk-text-patch";output.mkdir(parents=True,exist_ok=True)
    elf=output/"hook.elf";binary=output/"hook.bin"
    subprocess.run([str(args.toolchain/"arm-none-eabi-gcc.exe"),"-march=armv5te","-marm","-nostdlib","-nostartfiles",
                    f"-Wl,-Ttext={CAVE:#x},--build-id=none,-e,djtalk_open_text",
                    str(ROOT/"watch_app/djtalk_text_hook.S"),"-o",str(elf)],check=True)
    subprocess.run([str(args.toolchain/"arm-none-eabi-objcopy.exe"),"-O","binary",str(elf),str(binary)],check=True)
    rom=args.rom.read_bytes();hook=binary.read_bytes();candidate,report=prepare(rom,hook)
    target=output/"viva_djtalk_text.bin";target.write_bytes(candidate)
    report.update({"candidate":str(target),"sha256":hashlib.sha256(candidate).hexdigest(),
                   "safe_flash_start":hex(START),"safe_flash_end_exclusive":hex(END),"flashed":False})
    (output/"verification.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
    print(json.dumps(report,indent=2))


if __name__=="__main__":main()
