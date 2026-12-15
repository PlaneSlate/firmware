"""Package the explicitly requested Plus development target; never flash/publish."""
import argparse
import hashlib
import json
import re
from pathlib import Path
import shutil
import zipfile
from build_firmware_release import FIRMWARE_LICENSE, validate_partitions

ROOT=Path(__file__).resolve().parents[1]

def build(source:Path,output:Path,boot_app:Path):
    firmware=(source/'firmware.bin').read_bytes()
    marker=re.search(rb'PlaneSlateFirmware:plus_1280:(\d+\.\d+\.\d+-plus\.\d+):(\d+):',firmware)
    if not marker or firmware[0]!=0xE9 or int.from_bytes(firmware[12:14],'little')!=18:
        raise ValueError('Not the expected Plus development image')
    version=marker[1].decode('ascii');sequence=int(marker[2])
    capacity=0x780000
    if len(firmware)>capacity:raise ValueError('Plus application exceeds A/B slot')
    validate_partitions((source/'partitions.bin').read_bytes(),dict(capacity=capacity))
    paths=[('bootloader.bin',0x2000,source/'bootloader.bin',0x6000),
           ('partitions.bin',0x8000,source/'partitions.bin',0x1000),
           ('boot_app0.bin',0xe000,boot_app,0x2000),
           ('firmware.bin',0x10000,source/'firmware.bin',capacity)]
    prepared=[]
    for name,offset,path,limit in paths:
        data=path.read_bytes()
        if not 0<len(data)<=limit:raise ValueError('Invalid segment '+name)
        prepared.append((name,offset,path,data))
    output.mkdir(parents=True,exist_ok=False)
    segments=[]
    for name,offset,path,data in prepared:
        shutil.copyfile(path,output/name)
        segments.append(dict(file=name,offset=offset,bytes=len(data),sha256=hashlib.sha256(data).hexdigest()))
    manifest=dict(format='planeslate-plus-development-v1',product='plus_1280',version=version,sequence=sequence,
        production=False,hardware_validated=False,chip='esp32p4',min_revision=301,max_revision=399,
        flash_bytes=32*1024*1024,logical_display=[1280,720],native_display=[720,1280],
        content_product='mini_800',segments=segments)
    (output/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
    shutil.copyfile(ROOT/'tools/flash_plus_development.py',output/'flash_plus_development.py')
    shutil.copyfile(ROOT/'docs/PLUS_DISPLAY.md',output/'README.md')
    shutil.copyfile(ROOT/'lib/panels/LICENSE-APACHE-2.0.txt',output/'LICENSE-APACHE-2.0.txt')
    shutil.copyfile(FIRMWARE_LICENSE,output/'LICENSE.txt')
    hashes=''.join(hashlib.sha256(path.read_bytes()).hexdigest()+'  '+path.name+'\n' for path in sorted(output.iterdir()))
    (output/'SHA256SUMS.txt').write_text(hashes,encoding='ascii')
    archive=output.with_suffix('.zip')
    if archive.exists():raise FileExistsError(archive)
    with zipfile.ZipFile(archive,'w',compression=zipfile.ZIP_DEFLATED) as zipped:
        for path in sorted(output.iterdir()):zipped.write(path,path.name)
    return archive

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source',type=Path,default=ROOT/'.pio/build/plus_1280')
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--boot-app',type=Path,required=True)
    args=parser.parse_args();print(build(args.source,args.output,args.boot_app))
