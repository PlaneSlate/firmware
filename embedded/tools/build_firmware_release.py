"""Prepare immutable OTA + future GUI-flasher assets. Never flash or publish."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct
import zipfile
ROOT=Path(__file__).resolve().parents[1]
FIRMWARE_LICENSE=ROOT.parent/'website/firmware-license.txt'
MINI_V13_HARDWARE_MARKER=b'PlaneSlateHardware:mini_800:esp32p4:103:'
PRODUCTS={
    'mini_800':dict(chip='esp32p4',chip_id=18,flash_bytes=32*1024**2,boot_offset=0x2000,capacity=0x780000,min_revision=301,max_revision=399),
    'micro_360':dict(chip='esp32s3',chip_id=9,flash_bytes=16*1024**2,boot_offset=0,capacity=0x640000,min_revision=0,max_revision=99),
}
OPTIONAL_PRODUCTS={
    'plus_1280': dict(PRODUCTS['mini_800']),
    'micro_480': dict(PRODUCTS['micro_360']),
}
RELEASE_PRODUCTS={**PRODUCTS,**OPTIONAL_PRODUCTS}
LEGACY_INSTALLER_APPLICATIONS={
    ('mini_800','1.1.0',82,'2a84348d8081fed407a1afc698ec73ccfa15d83e5ebdb5560dddf5cd4084b741'),
    ('mini_800','1.1.2',84,'f46e7da4eb224e8a5607bb6f85f7f9a934693db260ca036af5cc3dbf2eea2128'),
    ('micro_360','1.1.1',83,'1f4ef4b1d4da5ff6bc6eb432a2ba8da7173d60b1d88c09cb9ab322a2dc65ad79'),
    ('plus_1280','1.0.0',126,'c4a41ce9a1c55e713cbef828b7021858a7f1cc58da50e14e99beae6b7a14eba2'),
    ('plus_1280','1.0.1',127,'c5c7b8ece8a5a188dd9ab39c3ecfaec1f1e014b0bed81c5804ebd25e439d969c'),
    ('mini_800_v13','1.1.0',82,'184b66f1710f278b8bd61ab6ffd9e8ab10366e5358ee06686ade6db7259cc023'),
    ('mini_800_v13','1.1.2',84,'ce74c8c13dc9ea34d4d868ad69e98ab66d1df449a5f9d1f5a474ee34dbbde32c'),
}
LEGACY_BOOT_APP='f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0'
LEGACY_P4_PARTITIONS='76933f557f997e951bebb91705f05d5046794981111a7e3f6bd1903754028eb6'
LEGACY_BOOT_FILES={
    'micro_360':('84bb365666003b051f564d04380d0cf5d9d85c420ddafe9fc863071b49e49bfc',
                 'bd0f7954aca2ef7d925ee21aaa1f3dc8822d1d6ce5cbbd26a135e5886bfff6ce', LEGACY_BOOT_APP),
    'mini_800_v13':('38a6d4bc6baf3b2896285bec680024a0c261ccfa9674402014664d560edbe9ac',
                    LEGACY_P4_PARTITIONS, LEGACY_BOOT_APP),
}
LEGACY_P4_BOOT=('1846dc869f93f13a7388f29d51adc7061b02c4d3bd5e3cd7079aa828ae2c5399',
                LEGACY_P4_PARTITIONS, LEGACY_BOOT_APP)

def validate_patch_notes(notes):
    if not isinstance(notes, dict) or notes.keys() != {'de', 'en'}:
        raise ValueError('Firmware patch notes are required in German (de) and English (en)')
    for language, value in notes.items():
        if (not isinstance(value, str) or not value.strip() or len(value.encode('utf-8')) > 600 or
                any(ord(char) < 32 and char != '\n' for char in value)):
            raise ValueError(f'Invalid firmware patch notes ({language}): use 1–600 UTF-8 bytes of plain text')
    return notes

def validate_installer_firmware(product, firmware, application_sha):
    identity=(product,firmware.get('version'),firmware.get('sequence'),application_sha)
    segments=firmware.get('segments',firmware.get('flash',{}).get('segments',[]))
    legacy=identity in LEGACY_INSTALLER_APPLICATIONS and tuple(row.get('sha256') for row in segments)==(
        *LEGACY_BOOT_FILES.get(product,LEGACY_P4_BOOT),application_sha)
    if 'patch_notes' in firmware or not legacy:
        validate_patch_notes(firmware.get('patch_notes'))

def write_feed(output, feed):
    raw=(json.dumps(feed,indent=2,ensure_ascii=False)+'\n').encode('utf-8')
    if len(raw)>16384:
        raise ValueError('Firmware manifest exceeds the device download limit')
    (output/'firmware-updates.json').write_bytes(raw)
def validate_partitions(raw,policy):
    entries={}
    for offset in range(0,len(raw)-31,32):
        record=raw[offset:offset+32]
        magic,kind,subtype,address,size,label,flags=struct.unpack('<HBBII16sI',record)
        if magic==0xffff:break
        if magic==0xebeb:
            if record[16:]!=hashlib.md5(raw[:offset]).digest():raise ValueError('Partition table MD5 mismatch')
            break
        if magic!=0x50aa:raise ValueError('Invalid partition table')
        name=label.rstrip(b'\0').decode('ascii')
        if name in entries or flags:raise ValueError('Unexpected partition flags or duplicate label')
        entries[name]=(kind,subtype,address,size)
    capacity=policy['capacity']
    expected={'nvs':(1,2,0x9000,0x5000),'otadata':(1,0,0xe000,0x2000),
              'app0':(0,16,0x10000,capacity),'app1':(0,17,0x10000+capacity,capacity)}
    if any(entries.get(name)!=value for name,value in expected.items()):raise ValueError('Incompatible A/B partition layout')

def write_firmware_package(destination, files):
    entries = {path.name: path.read_bytes() for path in files}
    entries['LICENSE.txt'] = FIRMWARE_LICENSE.read_bytes()
    entries['THIRD_PARTY_NOTICES.md'] = (ROOT.parent/'THIRD_PARTY_NOTICES.md').read_bytes()
    for notice in (ROOT.parent/'third_party/licenses').iterdir():
        if notice.is_file():
            entries[f'third_party/licenses/{notice.name}'] = notice.read_bytes()
    checksums = ''.join(
        f'{hashlib.sha256(data).hexdigest()}  {name}\n'
        for name, data in sorted(entries.items())
    )
    temporary = destination.with_suffix('.zip.tmp')
    with zipfile.ZipFile(temporary, 'w', compression=zipfile.ZIP_DEFLATED) as package:
        for name, data in sorted(entries.items()):
            package.writestr(name, data)
        package.writestr('SHA256SUMS.txt', checksums)
    temporary.replace(destination)


def build_mini_v13_ota(build_root,output,version,sequence,*,patch_notes=None,web_installer=False):
    patch_notes=validate_patch_notes(patch_notes)
    if not re.fullmatch(r'\d+\.\d+\.\d+',version) or not 0<sequence<=0xffffffff:
        raise ValueError('Invalid v1.3 release identity')
    source=build_root/'mini_800_v13'
    policy=PRODUCTS['mini_800']
    data=(source/'firmware.bin').read_bytes()
    identity=f'PlaneSlateFirmware:mini_800:{version}:{sequence}:'.encode()
    if (not 24<=len(data)<=policy['capacity'] or data[0]!=0xE9 or
            int.from_bytes(data[12:14],'little')!=18 or
            not int.from_bytes(data[15:17],'little')<=103<=int.from_bytes(data[17:19],'little') or
            identity not in data or MINI_V13_HARDWARE_MARKER not in data):
        raise ValueError('Expected a verified Mini Pre-v3 OTA build')
    validate_partitions((source/'partitions.bin').read_bytes(),policy)
    name='mini_800-v1.3-firmware.bin'
    tag=f'mini-p4-v1.3-ota-{version}'
    entry=dict(id='mini_800',version=version,sequence=sequence,chip_revision=103,bytes=len(data),
               sha256=hashlib.sha256(data).hexdigest(),patch_notes=patch_notes,
               url=f'https://github.com/PlaneSlate/firmware/releases/download/{tag}/{name}')
    output.mkdir(parents=True,exist_ok=False)
    (output/name).write_bytes(data)
    if web_installer:
        folder=f'mini-p4-v1.3-{version}'
        segments=[]
        target=output/folder
        target.mkdir()
        for filename,offset,limit in [('bootloader.bin',0x2000,0x6000),('partitions.bin',0x8000,0x1000),
                                      ('boot_app0.bin',0xe000,0x2000),('firmware.bin',0x10000,policy['capacity'])]:
            raw=(source/filename).read_bytes()
            if not 0<len(raw)<=limit:
                raise ValueError(f'Invalid Mini v1.3 flash segment {filename}')
            if filename=='bootloader.bin' and (len(raw)<24 or raw[0]!=0xe9 or int.from_bytes(raw[12:14],'little')!=18 or
                    not int.from_bytes(raw[15:17],'little')<=103<=int.from_bytes(raw[17:19],'little')):
                raise ValueError('Expected a Mini Pre-v3 bootloader')
            (target/filename).write_bytes(raw)
            name_in_installer=f'{folder}/{filename}'
            segments.append(dict(file=name_in_installer,offset=offset,bytes=len(raw),sha256=hashlib.sha256(raw).hexdigest(),
                                 download_url=f'/installer/releases/{name_in_installer}'))
        descriptor=dict(tag=folder,version=version,sequence=sequence,chip='ESP32-P4',flash_bytes=policy['flash_bytes'],
                        min_revision=103,max_revision=103,patch_notes=patch_notes,segments=segments)
        (output/'mini-v13-release.json').write_text(json.dumps(descriptor,ensure_ascii=False)+'\n',encoding='utf-8')
    feed=dict(schema=1,format='planeslate-firmware-v1',channel='mini-p4-v1.3',products=[entry])
    write_feed(output,feed)
    return feed


def build(build_root,output,version,sequence,product_id=None,previous=None,*,patch_notes=None):
    patch_notes=validate_patch_notes(patch_notes)
    if not re.fullmatch(r'\d+\.\d+\.\d+',version) or not 0<sequence<=0xffffffff:raise ValueError('Invalid release identity')
    retained=[]
    if product_id is not None:
        if product_id not in RELEASE_PRODUCTS or not previous or previous.get('schema')!=1 or previous.get('format')!='planeslate-firmware-v1' or previous.get('channel')!='stable':
            raise ValueError('A single-product release requires the previous stable firmware feed')
        old=previous.get('products',[])
        ids={item['id'] for item in old}
        if len(old)!=len(ids) or not set(PRODUCTS)<=ids<=set(RELEASE_PRODUCTS):
            raise ValueError('The previous feed must cover all supported OTA products')
        if sequence<=next((item['sequence'] for item in old if item['id']==product_id),0):
            raise ValueError('Release sequence must increase for the updated product')
        retained=[item for item in old if item['id']!=product_id]
    prepared=[]
    selected={product_id:RELEASE_PRODUCTS[product_id]} if product_id is not None else PRODUCTS
    for product,policy in selected.items():
        source=build_root/product;firmware=(source/'firmware.bin').read_bytes()
        marker=f'PlaneSlateFirmware:{product}:{version}:{sequence}:'.encode()
        if marker not in firmware or not 24<=len(firmware)<=policy['capacity'] or firmware[0]!=0xE9 or int.from_bytes(firmware[12:14],'little')!=policy['chip_id']:
            raise ValueError('Firmware identity, chip or partition capacity mismatch: '+product)
        if product=='mini_800' and MINI_V13_HARDWARE_MARKER in firmware:
            raise ValueError('Use the separate Mini Pre-v3 release path')
        validate_partitions((source/'partitions.bin').read_bytes(),policy)
        segments=[]
        for filename,offset,limit in [('bootloader.bin',policy['boot_offset'],0x8000-policy['boot_offset']),('partitions.bin',0x8000,0x1000),('boot_app0.bin',0xe000,0x2000),('firmware.bin',0x10000,policy['capacity'])]:
            path=source/filename
            if filename=='boot_app0.bin' and not path.exists():
                raise ValueError('Stage framework boot_app0.bin beside build artifacts before packaging')
            data=path.read_bytes()
            if not 0<len(data)<=limit:raise ValueError('Invalid flash segment')
            name=f'{product}-{filename}';segments.append(dict(file=name,offset=offset,bytes=len(data),sha256=hashlib.sha256(data).hexdigest()))
        prepared.append((product,source,policy,segments))
    output.mkdir(parents=True,exist_ok=False)
    feed=dict(schema=1,format='planeslate-firmware-v1',channel='stable',products=retained)
    for product,source,policy,segments in prepared:
        for entry in segments:
            filename=entry['file'][len(product)+1:];shutil.copyfile(source/filename,output/entry['file'])
        write_firmware_package(
            output/f'{product}-firmware-{version}.zip',
            [output/entry['file'] for entry in segments],
        )
        app=segments[-1]
        feed['products'].append(dict(id=product,version=version,sequence=sequence,bytes=app['bytes'],sha256=app['sha256'],patch_notes=patch_notes,
            url=f"https://github.com/PlaneSlate/firmware/releases/download/firmware-{version}/{app['file']}",
            flash=dict(chip=policy['chip'],flash_bytes=policy['flash_bytes'],min_revision=policy['min_revision'],max_revision=policy['max_revision'],segments=segments)))
    write_feed(output,feed)
    shutil.copyfile(FIRMWARE_LICENSE, output/'LICENSE.txt')
    sums=''.join(hashlib.sha256(path.read_bytes()).hexdigest()+'  '+path.name+'\n' for path in sorted(output.iterdir()))
    (output/'SHA256SUMS.txt').write_text(sums,encoding='ascii',newline='\n')
    return feed

if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--build-root',type=Path,default=ROOT/'.pio/build');parser.add_argument('--output',required=True,type=Path)
    parser.add_argument('--version',required=True);parser.add_argument('--sequence',required=True,type=int)
    parser.add_argument('--product',choices=RELEASE_PRODUCTS);parser.add_argument('--previous-feed',type=Path)
    parser.add_argument('--patch-notes',required=True,type=Path,help='JSON file with de and en plain-text release notes')
    parser.add_argument('--mini-v13-ota',action='store_true')
    parser.add_argument('--stage-web-installer',action='store_true',help='Stage the full Pre-v3 USB package alongside its OTA file')
    args=parser.parse_args()
    notes=json.loads(args.patch_notes.read_text(encoding='utf-8'))
    if args.mini_v13_ota:
        if args.product or args.previous_feed:parser.error('--mini-v13-ota uses a separate release feed')
        build_mini_v13_ota(args.build_root,args.output,args.version,args.sequence,patch_notes=notes,web_installer=args.stage_web_installer)
    else:
        if args.stage_web_installer:parser.error('--stage-web-installer requires --mini-v13-ota')
        previous=json.loads(args.previous_feed.read_bytes()) if args.previous_feed else None
        build(args.build_root,args.output,args.version,args.sequence,args.product,previous,patch_notes=notes)
