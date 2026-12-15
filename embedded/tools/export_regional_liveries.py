"""Export shared registration and sole-partner rules without modifying catalog data."""
from pathlib import Path
import json,sys,argparse,hashlib
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT))
from shared.catalog.livery_assignment import REGIONAL_OPERATORS, PARTNER_IDENTITIES, _configured_registrations

def generate():
    rows=[]
    assignments=json.loads((ROOT/'assets/mappings/regional_livery_assignments.json').read_text(encoding='utf-8'))
    catalog=json.loads((ROOT/'assets/mappings/airline_catalog.json').read_text(encoding='utf-8'))
    for registration,identity in sorted(assignments.get('registration_overrides',{}).items()):
        if 'airline_id' in identity:
            identity=catalog['named_operators'][identity['airline_id']]
        rows.append(('*',registration,identity['icao'],identity['name']))
    for operator,definition in sorted(REGIONAL_OPERATORS.items()):
        for registration,partner in sorted(_configured_registrations(ROOT,operator).items()):
            if operator=='RPA' and partner=='republic':code,name='RPA','Republic Airways'
            elif partner in definition['partners']:
                identity=PARTNER_IDENTITIES[partner];code,name=identity.icao,identity.livery_name
            else:continue
            rows.append((operator,registration,code,name))
        if len(definition['partners'])==1:
            identity=PARTNER_IDENTITIES[definition['partners'][0]]
            rows.append((operator,'',identity.icao,identity.livery_name))
    lines=['// Generated from shared regional assignments; do not edit.', '#pragma once',
           'namespace planeslate::reference {',
           'struct RegionalLivery { const char* operating; const char* registration; const char* icao; const char* name; };',
           'inline constexpr RegionalLivery regional_liveries[] = {']
    lines+=['    {'+', '.join(json.dumps(v,ensure_ascii=True) for v in row)+'},' for row in rows]
    return '\n'.join(lines+['};','}'])+'\n'

if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--check',action='store_true');args=parser.parse_args()
    target=ROOT/'embedded/lib/domain/include/planeslate/regional_liveries.hpp';data=generate()
    sources=['shared/catalog/livery_assignment.py','assets/mappings/regional_livery_assignments.json','assets/mappings/skywest_livery_assignments.json','assets/mappings/airline_catalog.json']
    provenance={'sources':{p:hashlib.sha256((ROOT/p).read_bytes()).hexdigest() for p in sources},'generated_sha256':hashlib.sha256(data.encode()).hexdigest()}
    provenance_path=ROOT/'embedded/lib/domain/regional-provenance.json'
    if args.check:
        if target.read_text(encoding='utf-8')!=data:raise SystemExit('Regional livery export is stale')
        if json.loads(provenance_path.read_text())!=provenance:raise SystemExit('Regional provenance is stale')
    else:
        target.write_text(data,encoding='utf-8',newline='\n')
        provenance_path.write_text(json.dumps(provenance,indent=2),encoding='utf-8')
