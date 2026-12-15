"""Package an offline setup page and the existing GeoNames catalog into flash assets."""
from pathlib import Path
import argparse
import gzip
import hashlib
import importlib.resources
import json
import zipfile

ROOT = Path(__file__).resolve().parents[1]
WEB = ROOT/'web'
POSTER_LOGO_SOURCE = '../website/Logo_complete_horizontal.svg'
POSTER_LOGO_ASSET = WEB/'planeslate-logo.svg.gz'


def package_poster_logo(hashes):
    source = (ROOT/POSTER_LOGO_SOURCE).read_bytes()
    POSTER_LOGO_ASSET.write_bytes(gzip.compress(source, compresslevel=9, mtime=0))
    hashes[POSTER_LOGO_SOURCE] = hashlib.sha256(source).hexdigest()
    hashes[POSTER_LOGO_ASSET.relative_to(ROOT).as_posix()] = hashlib.sha256(POSTER_LOGO_ASSET.read_bytes()).hexdigest()


def build(check=False, web_only=False):
    manifest_path = WEB/'provenance.json'
    if not check:
        (WEB/'timezone-lookup.js').write_bytes((WEB/'vendor/tz-lookup.js').read_bytes()+b'\n;globalThis.PlaneSlateTimezone=tzlookup;\n')
    if check:
        recorded = json.loads(manifest_path.read_text(encoding='utf-8'))

        for relative, expected in recorded['sha256'].items():
            path = ROOT / relative

            # cities500.zip is the historical GeoNames source dataset.
            # It is intentionally gitignored and is only required when
            # regenerating the setup assets, not for normal firmware builds.
            # Standalone firmware builds use the packaged poster logo.
            if relative in ('../assets/geodata/cities500.zip', POSTER_LOGO_SOURCE) and not path.exists():
                continue

            assert path.exists(), relative
            assert hashlib.sha256(path.read_bytes()).hexdigest() == expected, relative

        print('Offline setup assets verified.')
        if 'place_index' in recorded:
            assert recorded['place_index']['source_sha256']==[hashlib.sha256((WEB/name).read_bytes()).hexdigest() for name in ['airports.json.gz','cities.json.gz']], 'Stale prepared place index; run build_place_index.py'
        return
    if web_only:
        record=json.loads(manifest_path.read_text(encoding='utf8'))
        record['sha256']={key.replace('\\','/'):value for key,value in record['sha256'].items()}
        for name in ['index.html','app.js','style.css','place-search.js','health-ui.js','timezone-lookup.js']:
            source=WEB/name;asset=WEB/(name+'.gz')
            asset.write_bytes(gzip.compress(source.read_bytes(),compresslevel=9,mtime=0))
            for path in [source,asset]:record['sha256'][path.relative_to(ROOT).as_posix()]=hashlib.sha256(path.read_bytes()).hexdigest()
        package_poster_logo(record['sha256'])
        manifest_path.write_text(json.dumps(record,indent=2)+'\n',encoding='utf8',newline='\n')
        return
    import tzdata
    from zoneinfo._common import load_data
    archive = ROOT.parent/'assets/geodata/cities500.zip'
    with zipfile.ZipFile(archive) as bundle:
        rows = [line.split('\t') for line in bundle.read('cities500.txt').decode('utf-8').splitlines()]
    zones = sorted({row[17] for row in rows} | {'Etc/UTC'})
    timezones = []
    transitions = {}
    for name in zones:
        try:
            binary = importlib.resources.files('tzdata').joinpath('zoneinfo', *name.split('/')).read_bytes()
            rule = binary.rsplit(b'\n', 2)[-2].decode('ascii')
        except (OSError, UnicodeError, IndexError):
            continue
        if rule and len(rule) <= 96:
            timezones.append(dict(name=name, rule=rule))
            with importlib.resources.files('tzdata').joinpath('zoneinfo', *name.split('/')).open('rb') as stream:
                indices, epochs, offsets, *_ = load_data(stream)
            pairs = list(zip(epochs, (offsets[index] for index in indices)))
            future = [(epoch, offset) for epoch, offset in pairs if epoch >= 1577836800]
            past = [(epoch, offset) for epoch, offset in pairs if epoch < 1577836800]
            transitions[name] = past[-1:] + future
    cities = [[r[1], r[8], round(float(r[4]), 4), round(float(r[5]), 4), r[17]] for r in rows]
    header = '#pragma once\n#include <cstdint>\n#include <cstddef>\nnamespace planeslate {\nstruct TimezoneTransition { std::int64_t epoch; std::int32_t seconds_east; };\nstruct SetupTimezone { const char* name; const char* rule; const TimezoneTransition* transitions; std::size_t count; };\n'
    for index, zone in enumerate(timezones):
        values = transitions[zone['name']]
        if values:
            header += f'inline constexpr TimezoneTransition tz_{index}[] = {{' + ','.join('{'+str(epoch)+'LL,'+str(offset)+'}' for epoch, offset in values) + '};\n'
    header += 'inline constexpr SetupTimezone setup_timezones[] = {\n'
    for index, zone in enumerate(timezones):
        values = transitions[zone['name']]
        header += '{' + json.dumps(zone['name']) + ',' + json.dumps(zone['rule']) + ',' + (f'tz_{index}' if values else 'nullptr') + ',' + str(len(values)) + '},\n'
    header += '};\n}\n'
    (ROOT/'lib/setup/include/planeslate/timezones.hpp').write_text(header, encoding='utf-8',newline='\n')
    for name, data in [('cities', cities), ('timezones', timezones)]:
        raw = json.dumps(data, ensure_ascii=False, separators=(',', ':')).encode('utf-8')
        (WEB/f'{name}.json.gz').write_bytes(gzip.compress(raw, compresslevel=9, mtime=0))
    for name in ['index.html', 'app.js', 'style.css', 'place-search.js', 'health-ui.js', 'timezone-lookup.js']:
        (WEB/(name+'.gz')).write_bytes(gzip.compress((WEB/name).read_bytes(), compresslevel=9, mtime=0))
    paths = [archive, ROOT/'lib/setup/include/planeslate/timezones.hpp'] + [WEB/name for name in ['index.html','app.js','style.css','place-search.js']] + sorted(WEB.glob('*.gz'))
    hashes = {str(p.relative_to(ROOT)) if p.is_relative_to(ROOT) else '../assets/geodata/cities500.zip': hashlib.sha256(p.read_bytes()).hexdigest() for p in paths}
    package_poster_logo(hashes)
    record = dict(cities=len(cities), timezones=len(timezones), explicit_clock_transitions=sum(len(v) for v in transitions.values()), tzdata_version=tzdata.__version__,
                  attribution='GeoNames, CC BY 4.0; https://www.geonames.org/; existing repository dataset, not a new download', sha256=hashes)
    if manifest_path.exists():
        previous=json.loads(manifest_path.read_text(encoding='utf8'))
        if 'airports' in previous:record['airports']=previous['airports']
    manifest_path.write_text(json.dumps(record, indent=2)+'\n', encoding='utf-8',newline='\n')
    from build_timezone_offsets import build as build_offsets
    build_offsets()
    print(f'Packaged {len(cities)} offline places and {len(timezones)} timezone rules.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(); parser.add_argument('--check', action='store_true');parser.add_argument('--web-only',action='store_true')
    args=parser.parse_args();build(args.check,args.web_only)
