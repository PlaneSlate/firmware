import json
import sys
from pathlib import Path
import zipfile
import pytest
from PIL import Image
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from build_livery_pack import build
from import_livery_artwork import convert
from sd_manager import Package


@pytest.mark.parametrize('names',[
    ['A320_REG-HBONE.png','A320_REG-HBTWO.png'],
    ['A320_ROSEN Group Switzerland.png','A320_REG-HBTWO.png'],
])
def test_registration_assets_coexist_with_master_and_other_registrations(tmp_path,names):
    Image.new('RGBA',(100,30),'white').save(tmp_path/'plane.png')
    recipe=dict(schema=1,version='base',mapping_version='test',entries=[
        dict(type='A320',airline='*',layout='compact',png='plane.png'),
        dict(type='A320',airline='SWR',layout='compact',png='plane.png')])
    (tmp_path/'recipe.json').write_text(json.dumps(recipe))
    build(tmp_path/'recipe.json',tmp_path/'base')
    with zipfile.ZipFile(tmp_path/'raw.zip','w') as z:
        for name in names:z.write(tmp_path/'plane.png',name)
    convert(tmp_path/'raw.zip',tmp_path/'base/manual-recovery.zip',tmp_path/'result','new',{}, {},
            file_pairs={name:[('A320','*')] for name in names},registration_files=names)
    with zipfile.ZipFile(tmp_path/'result/liveries.zip') as z:
        manifest=json.loads(z.read('library/manifest.json'))
        entries=[json.loads(line) for line in z.read(manifest['index']['path']).splitlines()]
    assert len(entries)==6
    assert len([e for e in entries if e.get('asset_type')=='registration_livery'])==4
    assert len([e for e in entries if e.get('asset_type','livery')=='livery'])==2
    package=Package(tmp_path/'result/liveries.zip');package.close()


def test_one_png_can_map_official_airline_and_named_operator(tmp_path):
    Image.new('RGBA',(100,30),'white').save(tmp_path/'plane.png')
    recipe=dict(schema=1,version='base',mapping_version='test',entries=[dict(type='E170',airline='*',layout='compact',png='plane.png')])
    (tmp_path/'recipe.json').write_text(json.dumps(recipe))
    build(tmp_path/'recipe.json',tmp_path/'base')
    name='E170_American Eagle.png'
    with zipfile.ZipFile(tmp_path/'raw.zip','w') as z:z.write(tmp_path/'plane.png',name)
    convert(tmp_path/'raw.zip',tmp_path/'base/manual-recovery.zip',tmp_path/'result','new',{}, {},
            file_pairs={name:[('E170','EGF'),('E170','*')]},registration_files=[name])
    package=Package(tmp_path/'result/liveries.zip')
    try:entries=[json.loads(line) for line in package.read(package.manifest['index']['path'],10000).splitlines()]
    finally:package.close()
    assert len([e for e in entries if e['airline']=='EGF' and e.get('asset_type','livery')=='livery'])==2
    assert len([e for e in entries if e.get('asset_type')=='registration_livery' and e['airline']=='*' and e['source_filename']==name])==2

def test_import_preserves_base_and_reports_unknown(tmp_path, monkeypatch):
    Image.new('RGBA',(100,30),'white').save(tmp_path/'plane.png')
    recipe=dict(schema=1,version='base',mapping_version='test',entries=[dict(type='A320',airline='SWR',layout='large',png='plane.png')])
    (tmp_path/'recipe.json').write_text(json.dumps(recipe))
    build(tmp_path/'recipe.json',tmp_path/'base')
    with zipfile.ZipFile(tmp_path/'raw.zip','w') as z:
        z.write(tmp_path/'plane.png','1900D_Central Mountain Air.png')
        z.write(tmp_path/'plane.png','Unknown_Unknown Operator.png')
    report=convert(tmp_path/'raw.zip',tmp_path/'base/manual-recovery.zip',tmp_path/'result','new',
                   {'1900d':['B190']},{'central mountain air':['CMA']},
                   conversion_cache=tmp_path/'cache')
    assert report['new_keys']==2 and report['index_entries']==3
    assert report['unmapped']==['Unknown_Unknown Operator.png']
    assert report['conversion_cache_misses'] == 2
    real_save = Image.Image.save
    def no_encode(*args, **kwargs):
        raise AssertionError('Warm conversion must not encode PNGs')
    monkeypatch.setattr(Image.Image, 'save', no_encode)
    repeated = convert(tmp_path/'raw.zip',tmp_path/'base/manual-recovery.zip',
                       tmp_path/'repeated','new',{'1900d':['B190']},
                       {'central mountain air':['CMA']},conversion_cache=tmp_path/'cache')
    assert repeated['conversion_cache_hits'] == 2
    assert repeated['conversion_cache_misses'] == 0
    with zipfile.ZipFile(tmp_path/'result/liveries.zip') as first, zipfile.ZipFile(tmp_path/'repeated/liveries.zip') as second:
        assert {name:first.read(name) for name in first.namelist()} == {name:second.read(name) for name in second.namelist()}
    monkeypatch.setattr(Image.Image, 'save', real_save)
    Image.new('RGBA',(100,30),'red').save(tmp_path/'new.png')
    with zipfile.ZipFile(tmp_path/'raw.zip','a') as z:
        z.write(tmp_path/'new.png','A320_New.png')
    added = convert(tmp_path/'raw.zip',tmp_path/'base/manual-recovery.zip',
                    tmp_path/'added','new',{}, {},
                    file_pairs={'1900D_Central Mountain Air.png':[('B190','CMA')],
                                'A320_New.png':[('A320','NEW')]},
                    conversion_cache=tmp_path/'cache')
    assert added['conversion_cache_hits'] == 2
    assert added['conversion_cache_misses'] == 2
    package=Package(tmp_path/'result/liveries.zip')
    entries=[json.loads(line) for line in package.read(package.manifest['index']['path'],10000).splitlines()]
    assert all(e['source_filename']=='1900D_Central Mountain Air.png' for e in entries if e['type']=='B190')
    assert ('A320','SWR','large') in [(e['type'],e['airline'],e['layout']) for e in entries]
    package.close()
    with zipfile.ZipFile(tmp_path/'bad.zip','w') as z:z.writestr('../escape.png',b'bad')
    with pytest.raises(ValueError,match='unsafe paths'):
        convert(tmp_path/'bad.zip',tmp_path/'base/manual-recovery.zip',tmp_path/'bad-result','bad',{}, {})



def test_conversion_cache_reuses_only_matching_pixels(tmp_path, monkeypatch):
    import import_livery_artwork as converter
    image = Image.new('RGBA', (30, 10), 'white')
    cache = tmp_path/'cache'
    cache.mkdir()
    audit = dict(conversion_cache_hits=0, conversion_cache_misses=0)
    def encode(source='a'*64, size=(300, 88)):
        return converter.encoded_image(image, source, 'compact', size, cache, audit)
    expected = encode()
    real_save = Image.Image.save
    def no_encode(*args, **kwargs):
        raise AssertionError('Unchanged image must not be encoded')
    monkeypatch.setattr(Image.Image, 'save', no_encode)
    assert encode() == expected
    assert audit == dict(conversion_cache_hits=1, conversion_cache_misses=1)
    monkeypatch.setattr(Image.Image, 'save', real_save)
    encode(source='b'*64)
    encode(size=(301, 88))
    monkeypatch.setattr(converter, 'CONVERSION_VERSION', 'next')
    encode()
    monkeypatch.setattr(converter, 'PILLOW_VERSION', 'next')
    encode()
    assert audit['conversion_cache_misses'] == 5
    # Even a valid PNG with incorrect pixels cannot be substituted by the cache.
    for path in cache.glob('*.png'):
        Image.new('RGBA', image.size, 'black').save(path)
    assert encode() == expected
    assert audit['conversion_cache_misses'] == 6
    for path in cache.glob('*.png'):
        path.write_bytes(b'broken')
    assert encode() == expected
    assert audit['conversion_cache_misses'] == 7
