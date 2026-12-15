"""Prepare an offline SD map pack from existing XYZ PNG tiles; never downloads tiles."""
from pathlib import Path
import argparse
import hashlib
import io
import json
import re
import zipfile
from PIL import Image

def build(source,output,version,attribution,license_url):
    source=Path(source).resolve();output=Path(output)
    if not re.fullmatch(r'[A-Za-z0-9_-]{1,48}',version):raise ValueError('Invalid version')
    if not attribution or len(attribution)>120 or any(ord(c)<32 or ord(c)>126 for c in attribution):raise ValueError('Use printable ASCII attribution, at most 120 characters')
    if not license_url.startswith('https://') or len(license_url)>300:raise ValueError('Provide the map data license URL')
    tiles=[]
    for path in sorted(source.glob('*/*/*.png')):
        if not path.resolve().is_relative_to(source):raise ValueError('Tile escapes source directory')
        z,x,y=path.parts[-3],path.parts[-2],path.stem
        if not all(v.isdigit() for v in [z,x,y]):raise ValueError('Expected z/x/y.png')
        z,x,y=map(int,[z,x,y])
        if z>16 or x>=2**z or y>=2**z:raise ValueError('Invalid tile coordinates')
        tiles.append((path,z,x,y))
    if not tiles or len(tiles)>10000:raise ValueError('Provide between 1 and 10000 existing tiles')
    output.mkdir(parents=True,exist_ok=False)
    for path,z,x,y in tiles:
        if path.stat().st_size>512*1024:raise ValueError('Tile exceeds source byte limit')
        with Image.open(path) as original:
            if original.format!='PNG' or original.size!=(256,256):raise ValueError('Expected 256x256 PNG tile')
            image=original.convert('RGBA');stream=io.BytesIO();image.save(stream,format='PNG',compress_level=9);data=stream.getvalue()
        target=output/'maps/generations'/version/str(z)/str(x)/(str(y)+'.png');target.parent.mkdir(parents=True,exist_ok=True)
        target.write_bytes(data)
        target.with_suffix('.json').write_text(json.dumps({'bytes':len(data),'sha256':hashlib.sha256(data).hexdigest()},separators=(',',':')))
    manifest={'schema':1,'version':version,'min_zoom':min(t[1] for t in tiles),'max_zoom':max(t[1] for t in tiles),'tiles':len(tiles),'attribution':attribution,'license_url':license_url}
    (output/'maps/manifest.json').write_text(json.dumps(manifest,indent=2))
    (output/'MAP_LICENSE.txt').write_text(attribution+'\n'+license_url+'\nExisting local map tiles; no network downloads performed.\n')
    with zipfile.ZipFile(output/'manual-map-recovery.zip','x',zipfile.ZIP_DEFLATED) as archive:
        for path in sorted(output.rglob('*')):
            if path.is_file() and path.suffix!='.zip':
                info=zipfile.ZipInfo(path.relative_to(output).as_posix(),date_time=(2020,1,1,0,0,0));info.compress_type=zipfile.ZIP_DEFLATED;archive.writestr(info,path.read_bytes())
    return manifest

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('source',type=Path);p.add_argument('output',type=Path);p.add_argument('--version',required=True);p.add_argument('--attribution',required=True);p.add_argument('--license-url',required=True)
    a=p.parse_args();print(json.dumps(build(a.source,a.output,a.version,a.attribution,a.license_url),indent=2))
