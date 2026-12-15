"""Bundle the existing authoritative catalogs for offline WebUI search."""
import gzip,hashlib,json,re
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
WEB=ROOT/'embedded/web'
def build():
    airlines=json.loads((ROOT/'assets/mappings/airline_catalog.json').read_text(encoding='utf8'))['icao_map']
    types=json.loads((ROOT/'assets/mappings/aircraft_catalog.json').read_text(encoding='utf8'))['icao_map']
    patterns={'A220':r'BCS[13]','A320':r'A31[89]|A32[01]|A[12][019]N','A330':r'A33.', 'A340':r'A34.', 'A350':r'A35.', 'A380':r'A38.',
              'B737':r'B73.|B3[789]M|B3XM','B747':r'B74.','B757':r'B75.','B767':r'B76.','B777':r'B77.','B787':r'B78.'}
    families=[[key,('Airbus '+key if key[0]=='A' else 'Boeing '+key[1:]),[code for code in sorted(types) if re.fullmatch(pattern,code)]] for key,pattern in patterns.items()]
    catalog=dict(schema=1,airlines=[[code,v.get('name',''),v.get('iata',''),v.get('country','')] for code,v in sorted(airlines.items()) if re.fullmatch('[A-Z0-9]{3}',code)],types=[[code,v.get('display_name',''),v.get('model',''),v.get('iata_type',''),v.get('manufacturer','')] for code,v in sorted(types.items()) if re.fullmatch('[A-Z0-9]{2,4}',code)],families=families)
    category_source=ROOT/'embedded/data/look_categories.json'
    groups=json.loads(category_source.read_text(encoding='utf8'))['categories']
    catalog['categories']=groups
    catalog['radar_categories']=json.loads((ROOT/'config/radar_symbols.json').read_text())['categories']
    import ast
    core=(ROOT/'deploy/liveries/registrations-core.mjs').read_text()
    catalog['special_categories']=ast.literal_eval(re.search(r'export const specialCategories=(\[[^;]+\]);',core).group(1))
    category_header=ROOT/'embedded/lib/services/include/planeslate/look_categories.hpp'
    category_rows='\n'.join('    {"'+g['code']+'","|'+ '|'.join(g['types'])+'|"},' for g in groups)
    category_header.write_text('#pragma once\nnamespace planeslate {\nstruct LookCategory {const char* code;const char* types;};\ninline constexpr LookCategory look_category_groups[]{\n'+category_rows+'\n};\n}\n',encoding='utf8',newline='\n')
    raw=json.dumps(catalog,ensure_ascii=False,separators=(',',':')).encode()
    (WEB/'look-catalog.json.gz').write_bytes(gzip.compress(raw,compresslevel=9,mtime=0))
    header=ROOT/'embedded/lib/services/include/planeslate/look_families.hpp'
    rows='\n'.join('    {"'+key+'","|'+ '|'.join(codes)+'|"},' for key,_,codes in families)
    header.write_text('#pragma once\nnamespace planeslate {\nstruct LookFamily {const char* code;const char* types;};\ninline constexpr LookFamily look_families[]{\n'+rows+'\n};\n}\n',encoding='utf8')
    record=json.loads((WEB/'provenance.json').read_text())
    for p in [category_source,category_header,WEB/'look-catalog.json.gz',ROOT/'assets/mappings/airline_catalog.json',ROOT/'assets/mappings/aircraft_catalog.json',header]:
        record['sha256'][p.relative_to(ROOT/'embedded').as_posix() if p.is_relative_to(ROOT/'embedded') else '../'+p.relative_to(ROOT).as_posix()]=hashlib.sha256(p.read_bytes()).hexdigest()
    (WEB/'provenance.json').write_text(json.dumps(record,indent=2)+'\n')
    print('Offline Look Outside catalog:',len(catalog['airlines']),'airlines,',len(catalog['types']),'types,',len(families),'families;',len(gzip.compress(raw,mtime=0)),'compressed bytes')
if __name__=='__main__':build()
