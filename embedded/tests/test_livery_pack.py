"""Recovery pack validation, including interoperability with the real C++ resolver."""
from pathlib import Path
import argparse
import importlib.util
import json
import struct
import subprocess
import tempfile
import unittest
import zipfile
import zlib

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('build_livery_pack', ROOT/'tools/build_livery_pack.py')
pack = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pack)
NATIVE = None


def png():
    def chunk(name, content):
        return struct.pack('>I', len(content)) + name + content + struct.pack('>I', zlib.crc32(name + content))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 1, 1, 8, 6, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(b'\0\0\0\0\xff')) + chunk(b'IEND', b''))


class PackTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix='pack-', dir=ROOT/'build/native')
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        (self.root/'artwork.png').write_bytes(png())
        self.recipe = dict(schema=1, version='test-v1', mapping_version='test-mappings', entries=[
            dict(type='A20N', airline='SWR', layout=layout, png='artwork.png') for layout in ['compact', 'large']])

    def build(self, name='pack'):
        source = self.root/'recipe.json'
        source.write_text(json.dumps(self.recipe), encoding='utf-8')
        return pack.build(source, self.root/name)

    def test_deterministic_archive_and_deduplicated_artwork(self):
        manifest = self.build()
        self.build('second')
        self.assertEqual(manifest['index']['entries'], 2)
        self.assertEqual((self.root/'pack/manual-recovery.zip').read_bytes(), (self.root/'second/manual-recovery.zip').read_bytes())
        with zipfile.ZipFile(self.root/'pack/manual-recovery.zip') as archive:
            self.assertEqual(len([n for n in archive.namelist() if n.endswith('.png')]), 1)
            for name in archive.namelist():
                self.assertEqual(archive.read(name), (self.root/'pack'/name).read_bytes())
        if NATIVE:
            subprocess.run([str(NATIVE), '--pack', str(self.root/'pack')], check=True, capture_output=True, text=True)

    def test_does_not_overwrite_existing_pack(self):
        self.build()
        with self.assertRaises(FileExistsError):
            self.build()

    def test_original_filename_is_retained_and_validated(self):
        self.recipe['entries'][0]['source_filename']='A320_Swiss.png'
        manifest=self.build()
        rows=[json.loads(line) for line in (self.root/'pack'/manifest['index']['path']).read_text().splitlines()]
        self.assertEqual(rows[0]['source_filename'],'A320_Swiss.png')
        self.recipe['entries'][0]['source_filename']='../escape.png'
        with self.assertRaises(ValueError):self.build('unsafe')

    def test_duplicate_key_rejected_before_output(self):
        self.recipe['entries'].append(self.recipe['entries'][0])
        with self.assertRaises(ValueError):
            self.build()
        self.assertFalse((self.root/'pack').exists())

    def test_unsafe_paths_and_versions(self):
        self.recipe['entries'][0]['png'] = '../outside.png'
        with self.assertRaises(ValueError):
            self.build()
        self.recipe['version'] = '../escape'
        with self.assertRaises(ValueError):
            self.build()

    def test_invalid_artwork(self):
        (self.root/'artwork.png').write_bytes(b'not a png')
        with self.assertRaises(ValueError):
            self.build()


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--native', type=Path, required=True)
    args = parser.parse_args()
    NATIVE = args.native.resolve()
    unittest.main(argv=['test_livery_pack.py'])
