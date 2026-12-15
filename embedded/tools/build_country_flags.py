"""Compile existing master SVG flags and factual ICAO country allocations."""
from pathlib import Path
import argparse,json,hashlib,io
import cairosvg
from PIL import Image
ROOT=Path(__file__).resolve().parents[1]
def build(source,ranges):
 data=json.loads(ranges.read_text(encoding='utf8'));domain=ROOT/'lib/domain/include/planeslate/country_ranges.hpp'
 domain.write_text('#pragma once\n// Factual ICAO allocations; provenance: data/aircraft-country-ranges.provenance.json.\n#include <cstdint>\nnamespace planeslate {\nstruct CountryRange {std::uint32_t start,end;const char* name;const char* code;};\ninline constexpr CountryRange country_ranges[] = {\n'+',\n'.join('{'+hex(r['start'])+','+hex(r['end'])+','+json.dumps(r['country'],ensure_ascii=False)+',"'+r['code']+'"}' for r in data)+'\n};\n}\n',encoding='utf8')
 arrays=[];entries=[];hashes={}
 for path in sorted(source.glob('*.svg')):
  if len(path.stem)!=2:continue
  raw=path.read_bytes();hashes[path.name]=hashlib.sha256(raw).hexdigest();image=Image.open(io.BytesIO(cairosvg.svg2png(bytestring=raw,output_width=46,output_height=30))).convert('RGBA');values=[]
  for r,g,b,a in image.getdata():values.append((((r>>3)<<11)|((g>>2)<<5)|(b>>3))|((a>=128)<<16))
  runs=[];old=values[0];count=0
  for value in values:
   if value!=old:runs.append((count<<17)|old);count=0;old=value
   count+=1
  runs.append((count<<17)|old);symbol='country_flag_'+path.stem;arrays.append('inline constexpr std::uint32_t '+symbol+'[] = {'+','.join(hex(r) for r in runs)+'};');entries.append('{"'+path.stem.upper()+'",'+symbol+',sizeof('+symbol+')/sizeof(std::uint32_t)}')
 header=ROOT/'lib/ui/include/planeslate/country_flags.hpp';header.write_text('#pragma once\n// Generated from existing master SVG flags. 46x30 RGB565 with alpha/run lengths.\n#include <cstdint>\n#include <cstddef>\nnamespace planeslate::ui {\n'+'\n'.join(arrays)+'\nstruct CountryFlag {const char* code;const std::uint32_t* runs;std::size_t count;};\ninline constexpr CountryFlag country_flags[] = {\n'+',\n'.join(entries)+'\n};\n}\n',encoding='utf8')
 (ROOT/'data/country-flags.provenance.json').write_text(json.dumps({'master_source':str(source),'source_sha256':hashes,'output_sha256':hashlib.sha256(header.read_bytes()).hexdigest(),'dimensions':[46,30]},indent=2),encoding='utf8');print('Compiled flags:',len(entries),'header bytes',header.stat().st_size)
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--source',type=Path,required=True);p.add_argument('--ranges',type=Path,default=ROOT/'data/aircraft-country-ranges.json');a=p.parse_args();build(a.source,a.ranges)
