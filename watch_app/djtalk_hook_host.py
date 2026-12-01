"""Read-only review harness. Executes only our additive ARM hook, mocks native calls."""
import struct
from pathlib import Path
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE
from unicorn.arm_const import *
ROOT=Path(__file__).resolve().parents[1]
HOOK=b""
EPILOGUE=b""
CB=0
CAVE=0x276934
DATA,STACK,STOP=0x40000000,0x41000000,0x4000f000
APP,CHAT,MGR,TOP,WIN,DB,MSG,TEXT=[DATA+x for x in [0x1000,0x2000,0x3000,0x3100,0x3200,0x4000,0x5000,0x6000]]
R=[UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3]
SAVED=[UC_ARM_REG_R4,UC_ARM_REG_R5,UC_ARM_REG_R6,UC_ARM_REG_R7,UC_ARM_REG_R8,UC_ARM_REG_R9,UC_ARM_REG_R10,UC_ARM_REG_R11]
SYMS={'GetApp':0x27626c,'TopWindow':0x260c44,'Input':0x276af4,'NewText':0x26d3ac,'Count':0x268ef0,'Reference':0x26d264,'Timestamp':0x26d210,'Direction':0x26d254,'Text':0x26d574,'Commit':0x26e6a8,'Cleanup':0x26e820,'Redraw':0x261018}
# Obtain actual callback offset from linked ELF symbol table, no magicoffset assumption.
import subprocess
nm=r'C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.2 rel1\bin\arm-none-eabi-nm.exe'
def load_artifacts(directory):
 global HOOK,CB,EPILOGUE
 HOOK=(directory/'hook.bin').read_bytes()
 EPILOGUE=(ROOT/'backup_v7k.bin').read_bytes()[0x26e820:0x26e830]
 symbols=subprocess.check_output([nm,str(directory/'hook.elf')],text=True)
 CB=int(next(line.split()[0] for line in symbols.splitlines() if line.endswith(' text_result')),16)
 if not CAVE <= CB < CAVE+len(HOOK): raise RuntimeError('callback outside compiled hook')

def run_case(bias,case):
 u=Uc(UC_ARCH_ARM,UC_MODE_ARM);u.mem_map(0x250000+bias,0x30000);u.mem_map(DATA,0x10000);u.mem_map(STACK,0x10000);u.mem_write(CAVE+bias,HOOK)
 u.mem_write(0x26e820+bias,EPILOGUE)
 def w(p,v):u.mem_write(p,struct.pack('<I',v&0xffffffff))
 def r(p):return struct.unpack('<I',u.mem_read(p,4))[0]
 for p,v in [(APP+0x60,MGR),(APP+0x438,100001),(TOP+4,WIN),(WIN+12,CHAT),(CHAT+0x30,DB),(CHAT+0x5c,100002),(CHAT+0x80,case=='group')]:w(p,v)
 if case=='closed':w(WIN+12,CHAT+0x100)
 if case=='pending':w(CHAT+0x2c,MSG+0x100)
 sent={reg:0x12300000+i*0x111 for i,reg in enumerate(SAVED)}
 for reg,val in sent.items():u.reg_write(reg,val)
 u.mem_write(TEXT,'Salom'.encode('utf-16le')+b'\0\0')
 calls=[];committed=[]
 reverse={v+bias:k for k,v in SYMS.items()}
 def ret(value=0):
  u.reg_write(UC_ARM_REG_R0,value)
  for reg in [UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3,UC_ARM_REG_R12]:u.reg_write(reg,0xbad0)
  u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
 def hook(cpu,pc,size,user):
  if pc not in reverse:return
  name=reverse[pc];calls.append(name)
  assert cpu.reg_read(UC_ARM_REG_SP)%8==0,(name,'unaligned')
  a=[cpu.reg_read(reg) for reg in R]
  if name=='GetApp':ret(0 if case=='noapp' else APP)
  elif name=='TopWindow':assert a[0]==MGR;ret(0 if case=='notop' else TOP)
  elif name=='NewText':assert a[0]==0;ret(0 if case=='oom' else MSG)
  elif name=='Count':assert a[0]==DB;ret(37)
  elif name=='Reference':assert a[:2]==[MSG,37];w(MSG+4,a[1]);ret()
  elif name=='Timestamp':assert a[:2]==[MSG,0];ret()
  elif name=='Direction':assert a[:2]==[MSG,0];ret()
  elif name=='Text':assert a[:3]==[MSG,TEXT,5];ret()
  elif name=='Commit':
   assert cpu.reg_read(UC_ARM_REG_R4)==CHAT and cpu.reg_read(UC_ARM_REG_R8)==0
   assert [r(MSG+x) for x in [4,0x14,0x20,0x24]]==[37,100002,100001,int(case=='group')]
   assert r(CHAT+0x2c)==MSG
   committed.append(True);cpu.reg_write(UC_ARM_REG_PC,0x26e820+bias)
  elif name=='Input':
   sp=cpu.reg_read(UC_ARM_REG_SP)
   assert a[1:3]==[4,128]
   assert bytes(cpu.mem_read(a[0],10))=='Matn\0'.encode('utf-16le')
   assert r(sp)==0 and r(sp+4)==CB+bias and r(sp+8)==CHAT
   ret()
  elif name=='Cleanup':
   assert cpu.reg_read(UC_ARM_REG_R4)==CHAT and cpu.reg_read(UC_ARM_REG_R8)==0
   # Execute the actual stock clear/load/pop/tail-redraw instructions.
  elif name=='Redraw':ret()
 u.hook_add(UC_HOOK_CODE,hook)
 sp=STACK+0x8000;u.reg_write(UC_ARM_REG_LR,STOP)
 if case=='open':
  # Existing26e638 frame holds caller's savedr4-r8/LR.
  for i,reg in enumerate(SAVED[:5]):w(sp-24+i*4,sent[reg])
  w(sp-4,STOP);u.reg_write(UC_ARM_REG_SP,sp-24);u.reg_write(UC_ARM_REG_R4,CHAT);u.reg_write(UC_ARM_REG_R8,0);entry=CAVE+bias
 else:
  u.reg_write(UC_ARM_REG_SP,sp)
  args=[CHAT if case!='badctx' else 0,TEXT if case!='nulltext' else 0,0 if case=='empty' else 129 if case=='oversize' else 5]
  for reg,arg in zip(R,args):u.reg_write(reg,arg)
  entry=CB+bias
 u.emu_start(entry,STOP,count=3000)
 assert u.reg_read(UC_ARM_REG_PC)==STOP and u.reg_read(UC_ARM_REG_SP)==sp,(case,'return')
 assert all(u.reg_read(reg)==v for reg,v in sent.items()),(case,'callee-save')
 success=case in ['valid','group'];assert bool(committed)==success,(case,calls)
 if not success and case!='open':assert 'Text' not in calls and 'Commit' not in calls
 if case=='open':assert calls==['Input','Cleanup','Redraw']
 return case
def run_suite(directory):
 load_artifacts(directory)
 cases=['open','valid','group','badctx','nulltext','empty','oversize','noapp','notop','closed','pending','oom']
 for bias in [0,0x10000000,-0x150000]:
  for case in cases:run_case(bias,case)
 return len(cases)*3

if __name__=='__main__':
 print(f'PASS {run_suite(ROOT/"var/djtalk-text-patch")} actual ARM hook cases; hardware is not validated')
