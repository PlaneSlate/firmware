"""Validate the two-product source boundary before builds or release packaging."""
from configparser import ConfigParser
from pathlib import Path
import re
import hashlib
import json
import gzip
import runpy

ROOT = Path(__file__).resolve().parents[1]
config = ConfigParser(interpolation=None)
config.read(ROOT/'platformio.ini', encoding='utf-8')
products = {'micro_360', 'micro_480', 'micro_466', 'micro_240', 'mini_800', 'plus_1280'}
assert {s.split(':', 1)[1] for s in config.sections() if s.startswith('env:')} == products | {'plus_1280_v13','mini_800_v13','micro_466_waveshare'}
assert config['env:plus_1280_v13']['extends'] == 'env:plus_1280'
assert config['env:mini_800_v13']['extends'] == 'env:mini_800'
assert config['env:micro_466_waveshare']['extends'] == 'env:micro_466'
assert config['env:micro_466_waveshare']['board'] == 'micro_466_waveshare'
for product in products:
    assert config[f'env:{product}']['board'] == product
assert {p.stem for p in (ROOT/'boards').glob('*.json')} == products | {'micro_466_waveshare'}
forbidden = re.compile(r'(?:mini|round)[_ -]?(?:240|360|466)|waveshare(?:175)', re.IGNORECASE)
failures = []
for path in ROOT.rglob('*'):
    if not path.is_file() or any(part in {'.pio', '.dummy', 'build', 'managed_components', '__pycache__'} for part in path.relative_to(ROOT).parts):
        continue
    relative = path.relative_to(ROOT).as_posix()
    # Prepared binary search metadata is checked by asset SHA-256 provenance
    # and runtime format/source validation, not decoded as executable text.
    content = '' if path.name=='place-index.bin.gz' else gzip.decompress(path.read_bytes()).decode('utf-8') if path.suffix == '.gz' else path.read_text(encoding='utf-8')
    if forbidden.search(relative) or forbidden.search(content):
        failures.append(relative)
assert not failures, f'Unsupported product identifiers in: {failures}'
for dependencies in [ROOT/'lib/services', ROOT/'lib/setup', ROOT/'lib/panels', ROOT/'lib/png']:
    for name, record in json.loads((dependencies/'third-party.json').read_text(encoding='utf-8')).items():
        assert hashlib.sha256((dependencies/name).read_bytes()).hexdigest() == record['sha256'], f'Changed pinned dependency: {name}'
font = json.loads((ROOT/'lib/ui/font-provenance.json').read_text())
assert hashlib.sha256((ROOT/font['source']).read_bytes()).hexdigest() == font['source_sha256']
assert hashlib.sha256((ROOT/'lib/ui/include/planeslate/display_fonts.hpp').read_bytes()).hexdigest() == font['generated_sha256']
plus_panel=json.loads((ROOT/'include/plus-panel-provenance.json').read_text(encoding='utf-8-sig'))
assert hashlib.sha256((ROOT/'include/plus_init.hpp').read_bytes()).hexdigest()==plus_panel['generated_sha256'], 'Changed LCD-5 initialization; re-audit Waveshare source'
runpy.run_path(str(ROOT/'tools/build_setup_assets.py'))['build'](check=True)
print('Source boundary verified: Micro hardware variants, Mini and Plus identities.')
regional=json.loads((ROOT/'lib/domain/regional-provenance.json').read_text(encoding='utf-8'))
for path,digest in regional['sources'].items():
    assert hashlib.sha256((ROOT.parent/path).read_bytes()).hexdigest()==digest, f'Stale regional livery source: {path}'
assert hashlib.sha256((ROOT/'lib/domain/include/planeslate/regional_liveries.hpp').read_bytes()).hexdigest()==regional['generated_sha256']
