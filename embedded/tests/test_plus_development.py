"""Plus packaging/flash preflight tests; never opens a serial port."""
import importlib.util
import json
import hashlib
from pathlib import Path
import struct
import sys
import tempfile
import unittest

TOOLS=Path(__file__).resolve().parents[1]/'tools'
sys.path.insert(0,str(TOOLS))
import build_plus_development as package
import flash_plus_development as flash

class PlusPackageTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup);self.root=Path(self.temp.name)
        self.source=self.root/'source';self.source.mkdir();self.output=self.root/'plus'
        header=bytearray(24);header[0]=0xE9;header[12:14]=(18).to_bytes(2,'little')
        (self.source/'firmware.bin').write_bytes(header+b'PlaneSlateFirmware:plus_1280:0.9.68-plus.1:61:')
        (self.source/'bootloader.bin').write_bytes(b'bootloader');(self.source/'boot_app0.bin').write_bytes(b'otadata')
        entries=[('nvs',1,2,0x9000,0x5000),('otadata',1,0,0xe000,0x2000),('app0',0,16,0x10000,0x780000),('app1',0,17,0x790000,0x780000)]
        raw=b''.join(struct.pack('<HBBII16sI',0x50aa,k,s,a,n,label.encode(),0) for label,k,s,a,n in entries)+b'\xff'*32
        (self.source/'partitions.bin').write_bytes(raw)
    def build(self):return package.build(self.source,self.output,self.source/'boot_app0.bin')
    def test_development_only_package_and_preflight(self):
        self.assertTrue(self.build().is_file());manifest=flash.verify_package(self.output)
        self.assertEqual(manifest['product'],'plus_1280');self.assertFalse(manifest['production']);self.assertFalse(manifest['hardware_validated'])
        self.assertEqual([p['offset'] for p in manifest['segments']],[0x2000,0x8000,0xe000,0x10000])
        self.assertEqual(manifest['content_product'],'mini_800');self.assertFalse((self.output/'firmware-updates.json').exists())
    def test_mini_executable_rejected(self):
        p=self.source/'firmware.bin';p.write_bytes(p.read_bytes().replace(b'plus_1280',b'mini_800'))
        with self.assertRaises(ValueError):self.build()
        self.assertFalse(self.output.exists())
    def test_damaged_segment_rejected(self):
        self.build();(self.output/'firmware.bin').write_bytes(b'changed')
        with self.assertRaises(ValueError):flash.verify_package(self.output)
    def test_unexpected_offset_rejected_before_device_access(self):
        self.build();p=self.output/'manifest.json';manifest=json.loads(p.read_text());manifest['segments'][0]['offset']=0
        p.write_text(json.dumps(manifest))
        with self.assertRaises(ValueError):flash.verify_package(self.output)
    def test_wrong_target_or_silicon_policy_rejected(self):
        self.build();p=self.output/'manifest.json';original=json.loads(p.read_text())
        for key,value in [('product','mini_800'),('chip','esp32s3'),('min_revision',100),('flash_bytes',16*1024*1024)]:
            with self.subTest(key=key):
                manifest=dict(original);manifest[key]=value;p.write_text(json.dumps(manifest))
                with self.assertRaises(ValueError):flash.verify_package(self.output)
    def test_existing_output_preserved(self):
        self.output.mkdir();(self.output/'keep').write_text('keep')
        with self.assertRaises(FileExistsError):self.build()
        self.assertEqual((self.output/'keep').read_text(),'keep')
    def test_nvs_wlan_sector_cannot_be_overwritten(self):
        self.build();path=self.output/'partitions.bin';data=path.read_bytes()+b'\0'*4096;path.write_bytes(data)
        manifest_path=self.output/'manifest.json';manifest=json.loads(manifest_path.read_text())
        record=manifest['segments'][1];record['bytes']=len(data);record['sha256']=hashlib.sha256(data).hexdigest()
        manifest_path.write_text(json.dumps(manifest))
        with self.assertRaises(ValueError):flash.verify_package(self.output)

if __name__=='__main__':unittest.main()
