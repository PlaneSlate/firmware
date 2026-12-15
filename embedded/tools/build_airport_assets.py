"""Embed the existing ADS-B.lol/VRS CC0 airport source; no runtime network lookup."""
import argparse
import csv
import gzip
import hashlib
import io
import json
import math
from pathlib import Path
import re
ROOT=Path(__file__).resolve().parents[1]
SOURCE_URL='https://vrs-standing-data.adsb.lol/airports.csv.gz'

def airport_rows(raw):
    rows=[];seen=set()
    for record in csv.DictReader(io.StringIO(gzip.decompress(raw).decode('utf-8-sig'))):
        icao=record['ICAO'].strip().upper();iata=record['IATA'].strip().upper()
        if not re.fullmatch('[A-Z]{4}',icao) and not re.fullmatch('[A-Z]{3}',iata):continue
        try:lat=float(record['Latitude']);lon=float(record['Longitude'])
        except ValueError:continue
        if not math.isfinite(lat) or not math.isfinite(lon) or not -90<=lat<=90 or not -180<=lon<=180:continue
        key=(icao,iata,lat,lon)
        if key in seen:continue
        seen.add(key)
        # Airport coordinates are exact. No timezone guessed across administrative boundaries.
        rows.append([record['Name'],record['CountryISO2'],round(lat,6),round(lon,6),'',iata,icao,record['Location']])
    return sorted(rows,key=lambda row:(row[0],row[6]))

def build(source):
    raw=Path(source).read_bytes();rows=airport_rows(raw)
    asset=ROOT/'web/airports.json.gz'
    asset.write_bytes(gzip.compress(json.dumps(rows,ensure_ascii=False,separators=(',',':')).encode(),mtime=0))
    provenance=ROOT/'web/provenance.json';record=json.loads(provenance.read_text(encoding='utf8'))
    record['airports']=dict(count=len(rows),source=SOURCE_URL,source_sha256=hashlib.sha256(raw).hexdigest(),license='CC0',timezone='Explicit user selection; no inferred airport timezone')
    record['sha256']['web/airports.json.gz']=hashlib.sha256(asset.read_bytes()).hexdigest()
    provenance.write_text(json.dumps(record,indent=2)+'\n',encoding='utf8',newline='\n')
    print('Packaged airports:',len(rows))

if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('source',type=Path);build(parser.parse_args().source)
