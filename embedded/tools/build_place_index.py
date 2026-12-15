"""Prepare a Mini PSRAM index from the existing bundled data; no downloads."""
from pathlib import Path
import gzip,hashlib,json,struct,unicodedata
ROOT=Path(__file__).resolve().parents[1]
def fold(value):
    return ''.join(''.join(c for c in unicodedata.normalize('NFD',ch) if not '\u0300'<=c<='\u036f').lower() for ch in value)
def build():
    assets=[(ROOT/'web'/name).read_bytes() for name in ('airports.json.gz','cities.json.gz')]
    expanded=[gzip.decompress(data) for data in assets];entries=[]
    for asset,raw in enumerate(expanded):
        # Match each canonical serialized row to its original byte offset.
        rows=json.loads(raw);offset=1
        for row in rows:
            wire=json.dumps(row,ensure_ascii=False,separators=(',',':')).encode()
            assert raw[offset:offset+len(wire)]==wire and len(wire)<=2048
            key=fold(' '.join(str(row[i]) for i in (0,1,5,6,7) if i<len(row) and isinstance(row[i],str)))
            entries.append((key,offset,len(wire),asset,0))
            if asset==0:
                for i in (5,6):
                    if i<len(row) and row[i]:entries.append((fold(row[i]),offset,len(wire),asset,1))
            offset+=len(wire)+1
        assert offset==len(raw)
    entries.sort(key=lambda row:(row[0],row[3],row[1],row[4]))
    pool=bytearray();records=bytearray()
    for key,offset,length,asset,kind in entries:
        records+=struct.pack('<IIHBB',len(pool),offset,length,asset,kind)
        pool+=key.encode()+b'\0'
    header=struct.pack('<8sIIIIII32s32s',b'PLPLACE1',len(entries),len(pool),len(expanded[0]),len(expanded[1]),12,0,*[hashlib.sha256(a).digest() for a in assets])
    packed=header+records+pool;compressed=gzip.compress(packed,compresslevel=9,mtime=0)
    (ROOT/'web/place-index.bin.gz').write_bytes(compressed)
    manifest=ROOT/'web/provenance.json';meta=json.loads(manifest.read_text())
    meta['sha256']['web/place-index.bin.gz']=hashlib.sha256(compressed).hexdigest()
    meta['place_index']={'format':'PLPLACE1','records':len(entries),'expanded_bytes':len(packed),'psram_bytes':len(packed)+sum(map(len,expanded)),'source_sha256':[hashlib.sha256(a).hexdigest() for a in assets]}
    manifest.write_text(json.dumps(meta,indent=2)+'\n')
    print(json.dumps(meta['place_index']|{'flash_bytes':len(compressed)}))
if __name__=='__main__':build()
