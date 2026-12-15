"""Offline pack correctness, determinism and invalid-input checks."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
import zipfile
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from build_map_pack import build


class MapPackTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.source = self.root / 'source'
        self.tile = self.source / '0/0/0.png'
        self.tile.parent.mkdir(parents=True)
        Image.new('P', (256, 256), 1).save(self.tile)

    def pack(self, name='pack', **kwargs):
        return build(self.source, self.root / name, kwargs.get('version', 'test-v1'),
                     kwargs.get('attribution', 'Synthetic test data'),
                     'https://example.com/license')

    def test_manifest_hash_canonical_png_and_recovery(self):
        manifest = self.pack()
        self.assertEqual((manifest['min_zoom'], manifest['max_zoom'], manifest['tiles']), (0, 0, 1))
        path = self.root / 'pack/maps/generations/test-v1/0/0/0.png'
        data = path.read_bytes()
        metadata = json.loads(path.with_suffix('.json').read_text())
        self.assertEqual(metadata, {'bytes': len(data), 'sha256': hashlib.sha256(data).hexdigest()})
        with Image.open(path) as image:
            self.assertEqual(image.mode, 'RGBA')
        with zipfile.ZipFile(self.root / 'pack/manual-map-recovery.zip') as recovery:
            self.assertEqual(recovery.read(path.relative_to(self.root / 'pack').as_posix()), data)
            self.assertIn('maps/manifest.json', recovery.namelist())
            self.assertIn('MAP_LICENSE.txt', recovery.namelist())

    def test_deterministic_and_no_overwrite(self):
        self.pack('a'); self.pack('b')
        self.assertEqual((self.root / 'a/manual-map-recovery.zip').read_bytes(),
                         (self.root / 'b/manual-map-recovery.zip').read_bytes())
        with self.assertRaises(FileExistsError):
            self.pack('a')

    def test_invalid_tile_coordinates(self):
        self.tile.rename(self.tile.with_name('1.png'))
        with self.assertRaises(ValueError):
            self.pack()
        self.assertFalse((self.root / 'pack').exists())

    def test_invalid_size_never_publishes_manifest(self):
        Image.new('RGBA', (255, 256)).save(self.tile)
        with self.assertRaises(ValueError):
            self.pack()
        self.assertFalse((self.root / 'pack/maps/manifest.json').exists())

    def test_invalid_version_and_attribution(self):
        for kwargs in [{'version': '../outside'}, {'attribution': ''}, {'attribution': '\ninvalid'}]:
            with self.subTest(kwargs=kwargs), self.assertRaises(ValueError):
                self.pack(**kwargs)


if __name__ == '__main__':
    unittest.main()
