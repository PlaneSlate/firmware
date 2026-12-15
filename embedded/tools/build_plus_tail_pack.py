"""Copy existing tail PNGs unchanged; match only unambiguous catalog names."""
import argparse,hashlib,json,re,struct,unicodedata,zipfile
from pathlib import Path

ROOT=Path(__file__).resolve().parents[2]
def slug(name):
    return re.sub(r'[^a-z0-9]+','-',unicodedata.normalize('NFKD',name).encode('ascii','ignore').decode().lower()).strip('-')
def build(source,catalog,output):
    names={}
    for icao,entry in json.loads(catalog.read_text(encoding='utf-8'))['icao_map'].items():
        if re.fullmatch('[A-Z]{3}',icao):names.setdefault(slug(entry.get('name','')),[]).append(icao)
    files={};report={'included':[],'unmatched':[],'ambiguous':[],'invalid':[]}
    for path in sorted(source.glob('*.png')):
        matches=names.get(slug(path.stem),[])
        if not matches:report['unmatched'].append(path.name);continue
        if len(matches)!=1:report['ambiguous'].append({'source':path.name,'icaos':matches});continue
        raw=path.read_bytes()
        if len(raw)<57 or len(raw)>4*1024*1024 or raw[:8]!=b'\x89PNG\r\n\x1a\n':report['invalid'].append(path.name);continue
        width,height=struct.unpack('>II',raw[16:24])
        if not 0<width<=2048 or not 0<height<=2048:report['invalid'].append(path.name);continue
        icao=matches[0];stem='tail-logos/'+icao
        if stem+'.png' in files:raise ValueError('Duplicate tail assignment '+icao)
        meta=dict(schema=1,airline=icao,path=stem+'.png',width=width,height=height,bytes=len(raw),sha256=hashlib.sha256(raw).hexdigest())
        files[stem+'.png']=raw;files[stem+'.json']=(json.dumps(meta,separators=(',',':'))+'\n').encode()
        report['included'].append(dict(airline=icao,source=path.name,sha256=meta['sha256']))
    output.parent.mkdir(parents=True,exist_ok=True)
    if output.exists():raise FileExistsError(output)
    with zipfile.ZipFile(output,'x',compression=zipfile.ZIP_DEFLATED) as archive:
        for name,data in files.items():archive.writestr(name,data)
        archive.writestr('tail-logos/import-report.json',json.dumps(report,ensure_ascii=False,indent=2))
    output.with_suffix('.report.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
    print(f'{len(report["included"])} verified-name tail assignments; {len(report["unmatched"])} unmatched; {len(report["ambiguous"])} ambiguous. Source PNG bytes unchanged.')
    return report
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--source',type=Path,required=True);parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--catalog',type=Path,default=ROOT/'assets/mappings/airline_catalog.json');args=parser.parse_args();build(args.source,args.catalog,args.output)
