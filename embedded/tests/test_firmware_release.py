import importlib.util
import json
from pathlib import Path
import struct
import tempfile
import unittest
import zipfile
spec=importlib.util.spec_from_file_location('firmware_release',Path(__file__).resolve().parents[1]/'tools/build_firmware_release.py')
release=importlib.util.module_from_spec(spec);spec.loader.exec_module(release)
NOTES={'de':'Radar verbessert.', 'en':'Improved radar.'}
class ReleaseTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup);self.root=Path(self.temp.name)
        for product,p in release.PRODUCTS.items():
            source=self.root/product;source.mkdir();header=bytearray(24);header[0]=0xE9;header[12:14]=p['chip_id'].to_bytes(2,'little')
            (source/'firmware.bin').write_bytes(header+f'PlaneSlateFirmware:{product}:1.2.3:3:'.encode())
            (source/'bootloader.bin').write_bytes(b'boot');(source/'boot_app0.bin').write_bytes(b'ota')
            records=[('nvs',1,2,0x9000,0x5000),('otadata',1,0,0xe000,0x2000),('app0',0,16,0x10000,p['capacity']),('app1',0,17,0x10000+p['capacity'],p['capacity'])]
            (source/'partitions.bin').write_bytes(b''.join(struct.pack('<HBBII16sI',0x50aa,k,s,a,n,label.encode(),0) for label,k,s,a,n in records)+b'\xff'*32)
    def test_manifest_for_both_products_and_segments(self):
        feed=release.build(self.root,self.root/'out','1.2.3',3,patch_notes=NOTES)
        self.assertEqual({p['id'] for p in feed['products']},set(release.PRODUCTS))
        for product in feed['products']:
            self.assertEqual(product['sequence'],3);self.assertEqual(len(product['flash']['segments']),4)
            self.assertEqual(product['patch_notes'],NOTES)
            self.assertTrue(product['url'].startswith('https://github.com/PlaneSlate/firmware/releases/download/'))
            with zipfile.ZipFile(self.root/'out'/f"{product['id']}-firmware-1.2.3.zip") as package:
                self.assertEqual(package.read('LICENSE.txt'),release.FIRMWARE_LICENSE.read_bytes())
                self.assertIn('THIRD_PARTY_NOTICES.md',package.namelist())
                for segment in product['flash']['segments']:
                    self.assertEqual(package.read(segment['file']),(self.root/'out'/segment['file']).read_bytes())
        self.assertEqual((self.root/'out/LICENSE.txt').read_bytes(),release.FIRMWARE_LICENSE.read_bytes())
        self.assertEqual(json.loads((self.root/'out/firmware-updates.json').read_text()),feed)
    def test_micro_only_release_retains_the_published_mini_entry(self):
        previous=release.build(self.root,self.root/'old','1.2.3',3,patch_notes=NOTES)
        micro=self.root/'micro_360/firmware.bin'
        micro.write_bytes(micro.read_bytes().replace(b':1.2.3:3:',b':1.3.0:4:'))
        feed=release.build(self.root,self.root/'out','1.3.0',4,'micro_360',previous,patch_notes=NOTES)
        mini=lambda manifest:next(p for p in manifest['products'] if p['id']=='mini_800')
        self.assertEqual(mini(feed),mini(previous))
        self.assertFalse((self.root/'out/mini_800-firmware.bin').exists())
        self.assertEqual(next(p['version'] for p in feed['products'] if p['id']=='micro_360'),'1.3.0')
    def test_wrong_identity_does_not_create_output(self):
        with self.assertRaises(ValueError):release.build(self.root,self.root/'out','1.2.4',3,patch_notes=NOTES)
        self.assertFalse((self.root/'out').exists())
    def test_wrong_chip_is_rejected(self):
        path=self.root/'mini_800/firmware.bin';raw=bytearray(path.read_bytes());raw[12]=9;path.write_bytes(raw)
        with self.assertRaises(ValueError):release.build(self.root,self.root/'out','1.2.3',3,patch_notes=NOTES)
    def test_missing_translation_rejected_before_artifacts_are_created(self):
        for notes in (None,{'en':'New features.'},{'de':'Radar verbessert.', 'en':'   '}):
            with self.assertRaisesRegex(ValueError,'patch notes'):
                release.build(self.root,self.root/'out','1.2.3',3,patch_notes=notes)
        self.assertFalse((self.root/'out').exists())
    def test_mini_v13_ota_feed_requires_pre_v3_build_identity(self):
        from shutil import copytree
        source=self.root/'mini_800_v13'
        copytree(self.root/'mini_800',source)
        app=source/'firmware.bin'
        raw=bytearray(app.read_bytes())
        raw[15:17]=(103).to_bytes(2,'little')
        raw[17:19]=(399).to_bytes(2,'little')
        app.write_bytes(raw)
        out=self.root/'v13'
        with self.assertRaisesRegex(ValueError,'Pre-v3'):
            release.build_mini_v13_ota(self.root,out,'1.2.3',3,patch_notes=NOTES)
        self.assertFalse(out.exists())
        app.write_bytes(raw+release.MINI_V13_HARDWARE_MARKER)
        feed=release.build_mini_v13_ota(self.root,out,'1.2.3',3,patch_notes=NOTES)
        entry,=feed['products']
        self.assertEqual(feed['channel'],'mini-p4-v1.3')
        self.assertEqual(entry['chip_revision'],103)
        self.assertEqual(entry['patch_notes'],NOTES)
        self.assertTrue(entry['url'].endswith('/mini-p4-v1.3-ota-1.2.3/mini_800-v1.3-firmware.bin'))
        self.assertEqual((out/'mini_800-v1.3-firmware.bin').read_bytes(),app.read_bytes())
    def test_incompatible_partitions_rejected(self):
        (self.root/'micro_360/partitions.bin').write_bytes(b'bad')
        with self.assertRaises(ValueError):release.build(self.root,self.root/'out','1.2.3',3,patch_notes=NOTES)
    def test_mini_slots_fit_sdk_mapping_and_preserve_settings(self):
        policy=release.PRODUCTS['mini_800']
        self.assertEqual(policy['flash_bytes'],32*1024**2)
        self.assertEqual(policy['capacity'],0x780000)
        self.assertLessEqual(0x10000+2*policy['capacity'],0x1000000)
        import csv
        table=Path(__file__).resolve().parents[1]/'partitions/mini_800.csv'
        rows={r[0].strip():r for r in csv.reader(line for line in table.read_text().splitlines() if line.strip() and not line.lstrip().startswith('#'))}
        self.assertEqual(tuple(int(x.strip(),0) for x in rows['nvs'][3:5]),(0x9000,0x5000))
        self.assertEqual(tuple(int(x.strip(),0) for x in rows['otadata'][3:5]),(0xe000,0x2000))
        for name,offset in [('app0',0x10000),('app1',0x790000)]:
            self.assertEqual(tuple(int(x.strip(),0) for x in rows[name][3:5]),(offset,policy['capacity']))
        self.assertEqual(int(rows['coredump'][3].strip(),0),0x1ff0000)
    def test_legacy_mini_layout_is_rejected_for_new_releases(self):
        legacy=dict(release.PRODUCTS['mini_800'],capacity=0xC80000)
        entries=[('nvs',1,2,0x9000,0x5000),('otadata',1,0,0xe000,0x2000),('app0',0,16,0x10000,legacy['capacity']),('app1',0,17,0xc90000,legacy['capacity'])]
        raw=b''.join(struct.pack('<HBBII16sI',0x50aa,k,s,a,n,label.encode(),0) for label,k,s,a,n in entries)+b'\xff'*32
        with self.assertRaisesRegex(ValueError,'A/B partition'):release.validate_partitions(raw,release.PRODUCTS['mini_800'])
if __name__=='__main__':unittest.main()
