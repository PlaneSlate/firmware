"""Generate tiny PNG fixtures without binary source files or external libraries."""
import struct
import zlib

def png(width,height,rows):
    def chunk(kind,data):
        return struct.pack('>I',len(data))+kind+data+struct.pack('>I',zlib.crc32(kind+data))
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',width,height,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(rows))+chunk(b'IEND',b'')

def generate(root):
    generate_detail_catalog(root)
    generate_alliance_catalog(root)
    import sys
    from pathlib import Path
    sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
    from catalog_package import build, AIRCRAFT_FIELDS
    aircraft = dict.fromkeys(AIRCRAFT_FIELDS, '')
    aircraft.update(icao='A320', planeslate_name='A320ceo', livery_name='A320ceo', model='A320-200',radar_shape=[[0,-95],[90,30],[0,75],[-90,30]])
    registration = dict(key='HBAZA', registration='HB-AZA', type='A320', airline='named:example_brand',
                        operator='SWR', livery=dict(type='A320',filename='A320ceo_HB-AZA.png'), special=dict(categories=['special_livery'], name='Test Special',
                        short_name='Test', description='Synthetic fixture', short_description='Test paint'))
    registrations = [dict(registration,key='15+01',registration='15+01'),dict(registration,key='1501',registration='1501',special=None),dict(registration,key='NARMY',registration='NARMY',airline='MIL'),dict(registration,key='NNAMED',registration='NNAMED',airline='named:military',special=None),registration] + [dict(registration, key=f'N{i:04d}XY', registration=f'N{i:04d}XY', special=None) for i in range(1000)]
    registrations.append(dict(registration,key='HBTST',registration='HB-TST',airline='OAW',operator='OAW',livery=None,special=None))
    registrations.append(dict(registration,key='NCORP',registration='NCORP',airline='COR',special={**registration['special'],'categories':['corporate','special_livery'],'short_description':''}))
    catalog = build(dict(schema=1, component='catalog', revision=4, assets_revision=2, assets_sequence=0,
                         aircraft=[aircraft], airlines=[dict(id='SWR', icao='SWR', iata='LX', airline_name='Swiss', registered_in='Switzerland'),
                         dict(id='MIL',icao='MIL',iata='',airline_name='Military test',registered_in='',military=True),dict(id='named:military',icao='',iata='',airline_name='Named military',registered_in='',military=True),dict(id='named:example_brand', icao='', iata='', airline_name='Example Brand', registered_in=''),dict(id='OAW',icao='OAW',iata='2L',airline_name='Helvetic Airways',registered_in='Switzerland'),
                         dict(id='COR',icao='COR',iata='XC',airline_name='Corporate test',registered_in='',corporate=True,
                              special_text=dict(display_name='Fleet aircraft',short_name='Fleet',description='Shared description',short_description='Shared summary'))],
                         aliases=[dict(key='IATA:LX', ids=['SWR']),dict(key='IATA:XC',ids=['COR']),dict(key='IATA:ZZ',ids=['SWR','named:example_brand'])], registrations=registrations), 'test-catalog-2', 1, places=b'')
    for name, data in catalog.items():
        path = root / 'fixture-catalog' / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    import json,hashlib
    from airport_catalog import build as build_airports
    def airport(n,lat,lon):
        return dict(id=f'oa:{n}',name=f'Airport {n}',city='',country='CH',country_name='Switzerland',icao='',iata='',latitude=lat,longitude=lon,elevation_m=None,type='small_airport',passengers=None,passengers_year=None,runways=[])
    airports=[airport(i+1,47+i*.001,8) for i in range(40)]+[airport(100,0,179.9),airport(101,0,-179.9)]
    # A category beyond the nearest-32 cutoff verifies filtering before truncation.
    airports[39]['type']='large_airport'
    airport_png=png(2,2,b'\0\xff\0\0\xff\0\xff\0\x80'+b'\0\xff\xff\xff\0\0\0\xff\xff')
    airport_sha=hashlib.sha256(airport_png).hexdigest()
    airports[0].update(ident='LSZH',gates=42,scheduled_service=False,description='',description_de='Flughafen Zürich.',description_en='Zurich Airport.',logo=dict(key=f'admin/airports/logos/1/{airport_sha}.png',sha256=airport_sha))
    def write_airport_catalog(folder, rows):
        data=build_airports(rows,{airport_sha:airport_png})
        files=dict(catalog)
        manifest=json.loads(catalog['catalog/manifest.json'])
        path='catalog/generations/test-catalog-2/airports.bin'
        files[path]=data
        manifest['airports']=dict(path=path,bytes=len(data),sha256=hashlib.sha256(data).hexdigest())
        manifest['requires']['catalog_reader']=3
        files['catalog/manifest.json']=json.dumps(manifest).encode()
        for name, data in files.items():
            path=root/folder/name;path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(data)
        return files
    airport_files=write_airport_catalog('fixture-airports', airports)
    kord=dict(airport(102,41.97694,-87.90815),name="Chicago O'Hare",icao='KORD',iata='ORD',
              country='US',country_name='United States',type='large_airport')
    write_airport_catalog('fixture-airport-kord', [kord])
    # Valid file/row hashes, but payload longitude disagrees with its index.
    mismatched=bytearray(airport_files['catalog/generations/test-catalog-2/airports.bin'])
    for i in range(len(airports)):
        at=16+i*64
        ident,_,_,offset,count=struct.unpack_from('<IiiII',mismatched,at)
        if ident==1:
            original=bytes(mismatched[offset:offset+count]);changed=original.replace(b'"longitude":8',b'"longitude":9')
            assert changed!=original and len(changed)==count
            mismatched[offset:offset+count]=changed;mismatched[at+24:at+56]=hashlib.sha256(changed).digest();break
    bad_files=dict(airport_files);bad_files['catalog/generations/test-catalog-2/airports.bin']=bytes(mismatched)
    bad_manifest=json.loads(airport_files['catalog/manifest.json']);bad_manifest['airports']['sha256']=hashlib.sha256(mismatched).hexdigest()
    bad_files['catalog/manifest.json']=json.dumps(bad_manifest).encode()
    for name,data in bad_files.items():
        path=root/'fixture-airports-coordinate-mismatch'/name;path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(data)
    (root/'rgba.png').write_bytes(png(2,2,b'\0\xff\0\0\xff\0\xff\0\x80'+b'\0\xff\xff\xff\0\0\0\xff\xff'))
    for name,w,h in [('mini',800,800),('plus',1280,720)]:
        (root/('airport-map-'+name+'.png')).write_bytes(png(w,h,(b'\0'+bytes((6,29,37,255))*w)*h))
    import hashlib,json
    tile=png(256,256,b''.join(b'\0'+b''.join(bytes((40+(x//32)*20,80+(y//32)*15,120,255)) for x in range(256)) for y in range(256)))
    path=root/'fixture-map/maps/generations/test/0/0';path.mkdir(parents=True,exist_ok=True)
    (path/'0.png').write_bytes(tile);(path/'0.json').write_text(json.dumps({'bytes':len(tile),'sha256':hashlib.sha256(tile).hexdigest()}))
    (root/'fixture-map/maps/manifest.json').write_text(json.dumps({'schema':1,'version':'test','min_zoom':0,'max_zoom':0,'attribution':'Synthetic test map'}))

    # OSM tiles may use indexed colors; cover each PNG palette bit depth.
    def chunk(kind,data):
        return struct.pack('>I',len(data))+kind+data+struct.pack('>I',zlib.crc32(kind+data))
    for depth in (1,2,4,8):
        rows=b''.join(b'\0'+bytes([sum((i%2) << (8-depth-j*depth) for j,i in enumerate(range(8//depth)))])*(256*depth//8) for y in range(256))
        data=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',256,256,depth,3,0,0,0))
        data+=chunk(b'PLTE',bytes((10,20,30,100,110,120)))+chunk(b'tRNS',bytes((255,128)))+chunk(b'IDAT',zlib.compress(rows))+chunk(b'IEND',b'')
        (root/f'palette-{depth}.png').write_bytes(data)

def generate_alliance_catalog(root):
    from catalog_package import build, AIRCRAFT_FIELDS, sha
    aircraft = dict.fromkeys(AIRCRAFT_FIELDS, '')
    aircraft.update(icao='A320', planeslate_name='A320', livery_name='A320')
    names = [('DNE','Danube Air'),('LNA','Luna Airways'),('NJA','North Jet'),
             ('PRA','Prairie Air'),('RVA','Riviera Aviation'),('SRA','Swiss Regional'),
             ('SVA','Sun Valley Airlines'),('VIA','Vista Air'),('WTA','Westwind Airlines'),('AFR','Air France'),('KLM','KLM')]
    airlines = [dict(id=code,icao=code,iata='',airline_name=name,registered_in='') for code,name in names]
    width,height=80,60
    rows = bytearray()
    for y in range(height):
        rows.append(0)
        for x in range(width):
            outer=abs(x-39)*3+abs(y-29)*4
            rows.extend((70,173,156,255 if 68<outer<112 else 0))
    logo = png(width,height,bytes(rows))
    digest = sha(logo)
    group = dict(id='atlas',name='Atlas Alliance',description_de='',
        description_en='Atlas Alliance connects its member airlines through shared services and connecting flights. Select a member airline to open its profile.',
        wikipedia_de='https://de.wikipedia.org/wiki/Luftfahrtallianz',
        wikipedia_en='https://en.wikipedia.org/wiki/Airline_alliance',
        logo=dict(key='originals/sha256/'+digest+'.png',sha256=digest,bytes=len(logo),width=width,height=height))
    group['alliance_type']='passenger'
    skyteam=dict(group,id='skyteam',name='SkyTeam',description_en='Passenger alliance for the operating airline.',logo=None)
    skyteam_cargo=dict(group,id='skyteam-cargo',name='SkyTeam Cargo',description_en='Cargo alliance for the operating airline.',alliance_type='cargo',logo=None)
    variant=dict(aircraft,icao='A359',planeslate_name='A350-900',service_role='passenger')
    registrations=[dict(key=key,registration=registration,type=code,airline=operator,operator=operator,
                        livery=None,special=None,service_role=role)
        for key,registration,code,operator,role in [
            ('FGSPA','F-GSPA','A359','AFR','unknown'),('FGSPF','F-GSPF','A320','AFR','cargo'),
            ('FGSPU','F-GSPU','A320','AFR','unknown'),('PHABC','PH-ABC','A320','KLM','cargo')]]
    files=build(dict(schema=1,component='catalog',revision=1,assets_revision=1,assets_sequence=1,
        aircraft=[aircraft,variant],airlines=airlines,aliases=[],registrations=registrations,
        alliances=[group,skyteam,skyteam_cargo],
        alliance_memberships=[dict(airline_id=code,alliance_id='atlas',alliance_type='passenger')
                              for code,_ in names if code not in ('AFR','KLM')]+[
            dict(airline_id='AFR',alliance_id='skyteam',alliance_type='passenger'),
            dict(airline_id='AFR',alliance_id='skyteam-cargo',alliance_type='cargo')]),
        'alliance-fixture-1',1,places=b'',alliance_logos={digest:logo})
    for name,data in files.items():
        path=root/'fixture-alliances'/name
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(data)

def generate_detail_catalog(root):
    """Synthetic optional metadata and ambiguous operators; never production fallback."""
    import sys
    from pathlib import Path
    sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
    from catalog_package import build,AIRCRAFT_FIELDS
    aircraft=dict.fromkeys(AIRCRAFT_FIELDS,'')
    aircraft.update(icao='A320',manufacturer='Test maker',model='Test model',planeslate_name='Test type',livery_name='TestMaster',type_data={
        'length_m':37.57,'wingspan_m':35.8,'height_m':11.76,'typical_seating_min':150,'typical_seating_max':180,'range_km':6400,'mtow_kg':79000,
         'sources':{'range_km':{'id':'openap','url':'https://example.com/reference','license':'CC-BY-4.0','definition':'Maximum range'}},
        'wikipedia':{lang:dict(language=lang,title='Deutsche Quelle' if lang=='de' else 'English source',pageid=1,revid=123,qid='Q1',section='A320',scope='variant',url='https://'+lang+'.wikipedia.org/wiki/'+('Airbus_A320_family' if lang=='en' else 'Airbus_A320'),revision_url='https://'+lang+'.wikipedia.org/w/index.php?oldid=123',contributors='https://'+lang+'.wikipedia.org/w/index.php?title=Airbus_A320&action=history',license='CC-BY-SA-4.0',license_url='https://creativecommons.org/licenses/by-sa/4.0/',modification='Bearbeitet\r\nmit Hinweis' if lang=='de' else 'Edited excerpt',retrieved_at='2026-11-03T10:40:48Z') for lang in ('de','en')}, 'range_kind':'maximum','variant_notes':'Synthetic variant','description_de':'Beschreibung','description_en':'Description','wikipedia_url':'https://en.wikipedia.org/wiki/Airbus_A320_family'})
    airlines=[dict(id=id,icao='SWR',iata='',airline_name=id,registered_in='Test country',icao_ambiguous=True,full_name='Test full name',country_code='CH',callsign='TEST',description_de='Test description',wikipedia_url_en='https://en.wikipedia.org/wiki/Swiss_International_Air_Lines') for id in ('SWR','named:one','named:two')]
    registration=dict(key='AMATCH',registration='AMATCH',type='A320',airline='named:one',operator='SWR',livery=None,special=None)
    files=build(dict(schema=1,component='catalog',revision=1,assets_revision=1,assets_sequence=1,aircraft=[aircraft],airlines=airlines,aliases=[dict(key='IATA:T1',ids=['named:two'])],registrations=[registration]),'detail-fixture-1',1,places=b'')
    for name,data in files.items():
        path=root/'fixture-detail-catalog'/name
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(data)
    legacy=[{k:v for k,v in row.items() if k!='icao_ambiguous'} for row in airlines]
    files=build(dict(schema=1,component='catalog',revision=1,assets_revision=1,assets_sequence=1,aircraft=[aircraft],airlines=legacy,aliases=[dict(key='IATA:T1',ids=['named:two'])],registrations=[registration]),'detail-legacy-1',1,places=b'')
    for name,data in files.items():
        path=root/'fixture-detail-legacy'/name
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(data)
