"""Synthetic IHEX tests. No device writes."""
import sys
import tempfile
from pathlib import Path
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"firmware"))
from verify_image import inspect_hex

def record(a,kind,data):
    r=bytes([len(data),a>>8,a&255,kind])+bytes(data)
    return ":"+(r+bytes([-sum(r)&255])).hex().upper()

class ImageTests(unittest.TestCase):
    def check(self,rows,ok=True):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"test.hex"
            p.write_text("\n".join(rows)+"\n",encoding="ascii")
            if ok:return inspect_hex(p)
            with self.assertRaises(ValueError):inspect_hex(p)
    def test_application(self):
        r=self.check([record(0,0,[12,148,1,0]),record(0x7E7F,0,[0]),record(0,1,[])])
        self.assertEqual(r["highest_written_address"],"0x7E7F")
    def test_bootloader_rejected(self):
        self.check([record(0,0,[12,148,1,0]),record(0x7E7F,0,[0,0]),record(0,1,[])],False)
    def test_bad_checksum(self):
        self.check([":040000000C94010000",record(0,1,[])],False)
    def test_duplicate_missing_eof_and_extended(self):
        first=record(0,0,[12,148,1,0]);end=record(0,1,[])
        for rows in ([first,first,end],[first],[first,record(0,4,[0,1]),record(0,0,[1]),end]):
            self.check(rows,False)
if __name__=="__main__":unittest.main()
