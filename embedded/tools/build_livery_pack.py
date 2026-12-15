"""Build a deterministic manual-recovery library from explicitly mapped PNG assets.

This packages existing artwork without modifying the authoritative source assets.
Network downloads and on-device installation are deliberately separate operations.
"""
from pathlib import Path
import argparse
import hashlib
import json
import re
import struct
import zipfile
import io
from PIL import Image


def build(recipe_path: Path, output: Path):
    recipe = json.loads(recipe_path.read_text(encoding='utf-8'))
    version = recipe['version']
    mapping = recipe['mapping_version']
    if recipe.get('schema') != 1 or not all(isinstance(v, str) and re.fullmatch(r'[A-Za-z0-9_-](?:[A-Za-z0-9_.-]{0,46}[A-Za-z0-9_-])?', v) for v in [version, mapping]):
        raise ValueError('Invalid recipe version/schema')
    entries = recipe['entries']
    if not isinstance(entries, list) or len(entries) > 100000:
        raise ValueError('Invalid entry count')
    source_root = recipe_path.resolve().parent
    prefix = f'library/generations/{version}'
    index, assets, keys = [], {}, set()
    for entry in entries:
        kind, airline, layout = entry['type'], entry['airline'], entry['layout']
        asset_type=entry.get('asset_type','livery')
        if asset_type not in ('livery','airline_logo','registration_livery'): raise ValueError('Unknown asset type')
        if asset_type=='airline_logo' and (kind!='LOGO' or entry.get('review_status')!='cleared' or not entry.get('review_note')): raise ValueError('Logo distribution requires documented clearance')
        if not re.fullmatch(r'[A-Z0-9]{1,4}', kind) or not (airline == '*' or re.fullmatch(r'[A-Z]{3}', airline)) or layout not in ['compact', 'large']:
            raise ValueError('Invalid type, airline or layout')
        if asset_type=='registration_livery' and (airline!='*' or not entry.get('source_filename')): raise ValueError('Registration livery requires a filename')
        key = (asset_type, kind, airline, layout, entry.get('source_filename','') if asset_type=='registration_livery' else '')
        if key in keys:
            raise ValueError(f'Duplicate livery key: {key}')
        keys.add(key)
        source = (source_root / entry['png']).resolve()
        if not source.is_relative_to(source_root):
            raise ValueError('Artwork must be inside the recipe directory')
        if source.stat().st_size > 20 * 1024 * 1024:
            raise ValueError('Source artwork exceeds preparation limit')
        try:
            with Image.open(source) as original:
                if original.format != 'PNG' or original.width*original.height > 16_000_000:
                    raise ValueError('Expected bounded PNG source artwork')
                artwork = original.convert('RGBA')
                bounds = artwork.getchannel('A').getbbox()
                if bounds is None:
                    raise ValueError('Artwork is entirely transparent')
                if asset_type in ('livery','registration_livery'):artwork = artwork.crop(bounds)
                artwork.thumbnail(((48,48) if layout=='compact' else (192,96)) if asset_type=='airline_logo' else ((300,88) if layout=='compact' else (640,180)),Image.Resampling.LANCZOS)
                output_png = io.BytesIO()
                artwork.save(output_png,format='PNG',compress_level=9)
                data=output_png.getvalue()
                width,height=artwork.size
        except (OSError, Image.DecompressionBombError) as exc:
            raise ValueError('Invalid source PNG artwork') from exc
        digest = hashlib.sha256(data).hexdigest()
        path = f'{prefix}/{digest}.png'
        assets[path] = data
        row=dict(type=kind, airline=airline, layout=layout, path=path, sha256=digest, bytes=len(data), width=width, height=height)
        if asset_type in ('livery','registration_livery'):
            filename=entry.get('source_filename',source.name)
            if not isinstance(filename,str) or len(filename)>240 or filename.startswith('.') or any(c in filename for c in '/\\:') or not filename.endswith('.png'):
                raise ValueError('Invalid source filename')
            row['source_filename']=filename
        if asset_type=='registration_livery':row['asset_type']=asset_type
        if asset_type=='airline_logo': row.update(asset_type=asset_type,review_status='cleared')
        index.append(row)
    index.sort(key=lambda e: (e['type'], e['airline'], e['layout']))
    lines = [json.dumps(e, separators=(',', ':'), ensure_ascii=True) for e in index]
    if any(len(line) > 1024 for line in lines):
        raise ValueError('Index entry exceeds firmware limit')
    data = ''.join(line + '\n' for line in lines).encode('utf-8')
    if len(data) > 64 * 1024 * 1024:
        raise ValueError('Index exceeds firmware limit')
    index_path = f'{prefix}/index.jsonl'
    assets[index_path] = data
    manifest = dict(schema=1, version=version, mapping_version=mapping, index=dict(path=index_path, sha256=hashlib.sha256(data).hexdigest(), bytes=len(data), entries=len(index)))
    assets['library/manifest.json'] = (json.dumps(manifest, indent=2) + '\n').encode('utf-8')
    # Exclusive destination: never overwrite a user's installed or source library.
    output.mkdir(parents=True, exist_ok=False)
    for path, content in assets.items():
        destination = output / path
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(content)
        if hashlib.sha256(destination.read_bytes()).digest() != hashlib.sha256(content).digest():
            raise OSError('Written pack failed checksum verification')
    archive = output / 'manual-recovery.zip'
    with zipfile.ZipFile(archive, 'x', compression=zipfile.ZIP_DEFLATED) as bundle:
        for path in sorted(assets):
            info = zipfile.ZipInfo(path, date_time=(2020, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            bundle.writestr(info, assets[path])
    return manifest


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('recipe', type=Path)
    parser.add_argument('output', type=Path, help='New directory; must not already exist')
    args = parser.parse_args()
    manifest = build(args.recipe, args.output)
    print(f"Built local library {manifest['version']}: {manifest['index']['entries']} entries")
