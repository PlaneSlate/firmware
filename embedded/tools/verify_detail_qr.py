"""Decode actual Plus framebuffer QR images; QA-only Pillow/zxing-cpp dependencies."""
import argparse
import json
from pathlib import Path
from PIL import Image
import zxingcpp

def verify(root):
    results = []
    for length in (8, 80, 300, 700):
        expected = 'https://en.wikipedia.org/wiki/' + 'A' * length
        image = Image.open(root / f'detail-qr-{length}.ppm')
        for name, box in [('inline', (28, 28, 236, 236)), ('large', (384, 110, 896, 622))]:
            actual = [code.text for code in zxingcpp.read_barcodes(image.crop(box))]
            results.append(dict(view=name, length=len(expected), passed=expected in actual))
    for name, expected in [('detail-2', 'https://de.wikipedia.org/wiki/Airbus-A320-Familie'),
                           ('detail-3', 'https://de.wikipedia.org/wiki/Swiss')]:
        actual = [code.text for code in zxingcpp.read_barcodes(Image.open(root / (name + '.ppm')))]
        results.append(dict(view=name, length=len(expected), passed=expected in actual))
    (root / 'qr-validation.json').write_text(json.dumps(results, indent=2), encoding='utf-8')
    assert all(row['passed'] for row in results), results
    print(f'{len(results)} framebuffer QR decode checks passed')

if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('directory', type=Path)
    verify(parser.parse_args().directory)
