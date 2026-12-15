import importlib.util
import json
from pathlib import Path
import zipfile
import pytest
from PIL import Image

TOOLS = Path(__file__).resolve().parents[1] / 'tools'


def module(name):
    spec = importlib.util.spec_from_file_location(name, TOOLS / (name + '.py'))
    value = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(value)
    return value


manager = module('sd_manager')


@pytest.fixture
def pack(tmp_path):
    Image.new('RGBA', (10, 3), (255, 255, 255, 255)).save(tmp_path / 'plane.png')
    recipe = dict(schema=1, version='usb-test', mapping_version='test',
                  entries=[dict(type='A320', airline='SWR', layout='large', png='plane.png')])
    (tmp_path / 'recipe.json').write_text(json.dumps(recipe))
    module('build_livery_pack').build(tmp_path / 'recipe.json', tmp_path / 'pack')
    return tmp_path / 'pack/manual-recovery.zip'


def mutate(source, dest, change):
    with zipfile.ZipFile(source) as z:
        files = {n: z.read(n) for n in z.namelist()}
    change(files)
    with zipfile.ZipFile(dest, 'w') as z:
        for n, data in files.items():
            z.writestr(n, data)
    return dest


def test_pack_and_protocol(pack):
    p = manager.Package(pack)
    assert p.kind == 'library' and len(p.files) == 2
    class Board:
        def __init__(self):
            self.calls = []
        def call(self, op, **fields):
            self.calls.append(op)
            if op == 'info':
                return dict(protocol=1, sd=True)
            if op == 'put':
                return dict(skip=False)
            if op == 'chunk':
                return dict(offset=fields['offset'] + len(fields['hex'])//2)
            return dict(ok=True)
    board = Board()
    manager.upload(board, p)
    assert board.calls[-1] == 'activate' and board.calls.count('finish') == 2
    board = Board()
    with pytest.raises(InterruptedError):
        manager.upload(board, p, cancelled=lambda: True)
    assert board.calls[-1] == 'abort' and 'activate' not in board.calls
    p.close()


@pytest.mark.parametrize('bad', ['../settings', '/absolute', 'library\\escape', 'other.txt'])
def test_unsafe_extra(pack, tmp_path, bad):
    altered = mutate(pack, tmp_path/'bad.zip', lambda f: f.update({bad: b'bad'}))
    with pytest.raises(ValueError):
        manager.Package(altered)


def test_missing_and_corrupt(pack, tmp_path):
    for action in ('missing', 'corrupt'):
        def edit(files):
            name = next(n for n in files if n.endswith('.png'))
            if action == 'missing':
                del files[name]
            else:
                files[name] = b'wrong'
        altered = mutate(pack, tmp_path/f'{action}.zip', edit)
        with pytest.raises(ValueError):
            manager.Package(altered)


def test_map_pack(tmp_path):
    tiles = tmp_path/'tiles/0/0'
    tiles.mkdir(parents=True)
    Image.new('RGBA', (256, 256), (100, 100, 100, 255)).save(tiles/'0.png')
    module('build_map_pack').build(tmp_path/'tiles', tmp_path/'maps', 'test-map',
                                   '(c) OpenStreetMap contributors', 'https://www.openstreetmap.org/copyright')
    p = manager.Package(tmp_path/'maps/manual-map-recovery.zip')
    assert p.kind == 'maps' and len(p.files) == 2
    p.close()
