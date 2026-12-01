import hashlib
import struct
import unittest
from unittest.mock import patch

from scripts import patch_djtalk_text as p
from scripts.flash_djtalk_text import rollback_image, validate


def stock_fixture():
    data=bytearray(b"\xff"*(16*1024*1024))
    data[p.START:p.START+4]=b"MMM\x01"
    data[p.START+8:p.START+17]=b"FILE_INFO"
    data[p.CONTAINER:p.CONTAINER+16]=b"zmr2"+struct.pack("<III",16,0x33274,0)
    for i in range(16):
        struct.pack_into("<16sII",data,p.CONTAINER+16+i*24,hashlib.md5(str(i).encode()).digest(),0x33264,0)
    start,entry,end=0x253834,0x2539bc,0x279944
    data[start:entry]=b"\0"*0x188
    struct.pack_into("<4I",data,start,0x515,25,0x02000001,end-entry)
    struct.pack_into("<5I",data,start+0x174,240,240,240,240,0x60000)
    data[entry:end]=struct.pack("<I",0xe1a00000)*((end-entry)//4)
    data[entry:entry+4]=p.branch(entry,entry+8)
    data[p.HOOK_SITE:p.HOOK_SITE+4]=p.branch(p.HOOK_SITE,0x27626c,True)
    struct.pack_into("<16sII",data,p.CONTAINER+16,hashlib.md5(b"00000515.app").digest(),0x190,end-start)
    digest=hashlib.md5(data[start:end]).digest()
    struct.pack_into("<16sII",data,p.CONTAINER+16+15*24,hashlib.md5(b"checksum").digest(),0x33264,16)
    data[0x286908:0x286918]=digest
    data[0x281218:0x28121c]=struct.pack("<I",9028)
    data[0x28121c:0x28122c]=b"wad.zmapp.com\0\0\0"
    return bytes(data),digest


class PatchTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.rom,cls.digest=stock_fixture()

    def test_additive_patch_keeps_layout_voice_branch_and_updates_content_hash(self):
        with patch.object(p,"STOCK_APP_MD5",self.digest):
            candidate,report=p.prepare(self.rom,struct.pack("<I",0xe12fff1e))
            p.verify(self.rom,candidate,struct.pack("<I",0xe12fff1e))
        def part(a,b):return candidate[a-p.START:b-p.START]
        self.assertEqual(len(candidate),p.END-p.START)
        self.assertEqual(part(0x253834,0x2539bc),self.rom[0x253834:0x2539bc])
        self.assertEqual(part(0x26e658,0x26e65c),self.rom[0x26e658:0x26e65c])
        self.assertEqual(part(0x286908,0x286918),hashlib.md5(part(0x253834,0x279944)).digest())
        self.assertEqual(part(0x28121c,0x28122c),b"v7k.softhub.uz\0\0")
        self.assertFalse(report["hardware_validated"])

    def test_verifier_rejects_any_extra_firmware_or_index_edit(self):
        hook=struct.pack("<I",0xe12fff1e)
        with patch.object(p,"STOCK_APP_MD5",self.digest):
            candidate,_=p.prepare(self.rom,hook)
            for address in (p.START+16,p.CONTAINER+20,0x26e658,0x27f24c):
                modified=bytearray(candidate);modified[address-p.START]^=1
                with self.subTest(address=hex(address)),self.assertRaises(ValueError):p.verify(self.rom,modified,hook)

    def test_modified_stock_and_oversized_hook_are_refused(self):
        with patch.object(p,"STOCK_APP_MD5",self.digest):
            for hook in (b"",b"1",b"\0"*432):
                with self.assertRaises(ValueError):p.prepare(self.rom,hook)
            changed=bytearray(self.rom);changed[0x26e658]^=1
            with self.assertRaises(ValueError):p.prepare(changed,b"\0"*4)

    def test_branch_alignment_and_reach_are_checked(self):
        for source,target in ((0,1),(0,1<<28)):
            with self.assertRaises(ValueError):p.branch(source,target)

    def test_guarded_writer_accepts_only_exact_candidate_or_exact_rollback(self):
        hook=struct.pack("<I",0xe12fff1e)
        with patch.object(p,"STOCK_APP_MD5",self.digest):
            candidate,_=p.prepare(self.rom,hook)
            rollback=rollback_image(self.rom)
            validate(self.rom,candidate,hook)
            validate(self.rom,rollback,b"",rollback=True)
            self.assertEqual(rollback[0x26e658-p.START:0x26e684-p.START],
                             self.rom[0x26e658:0x26e684])
            for wrong in (candidate,rollback[:-1],rollback+b"\0"):
                with self.assertRaises(ValueError):validate(self.rom,wrong,b"",rollback=True)
            with self.assertRaises(ValueError):validate(self.rom,rollback,hook)
            invalid_gfh=bytearray(self.rom);invalid_gfh[p.START]=0
            with self.assertRaisesRegex(ValueError,"GFH"):
                validate(bytes(invalid_gfh),rollback_image(bytes(invalid_gfh)),b"",rollback=True)


if __name__=="__main__":unittest.main()
