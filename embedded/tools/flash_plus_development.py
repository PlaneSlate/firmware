"""Explicit, local USB flash of the Plus development package, with factory backup.

Run from the extracted package: python flash_plus_development.py --port COM7
Requires esptool 5.x and the Waveshare LCD-5 with confirmed ESP32-P4 rev3.x.
"""
import argparse
import hashlib
import json
import sys
from pathlib import Path

def verify_package(root):
    manifest=json.loads((root/'manifest.json').read_text(encoding='utf-8'))
    if (manifest.get('format')!='planeslate-plus-development-v1' or manifest.get('product')!='plus_1280'
        or manifest.get('chip')!='esp32p4' or manifest.get('flash_bytes')!=32*1024*1024
        or manifest.get('min_revision')!=301 or manifest.get('max_revision')!=399):
        raise ValueError('Wrong Plus package')
    expected=[('bootloader.bin',0x2000),('partitions.bin',0x8000),('boot_app0.bin',0xe000),('firmware.bin',0x10000)]
    if [(s['file'],s['offset']) for s in manifest['segments']]!=expected:raise ValueError('Unexpected flash offsets')
    for segment in manifest['segments']:
        data=(root/segment['file']).read_bytes()
        limits={'bootloader.bin':0x6000,'partitions.bin':0x1000,'boot_app0.bin':0x2000,'firmware.bin':0x780000}
        if not 0<len(data)<=limits[segment['file']]:raise ValueError('Segment exceeds its reserved range')
        # esptool erases complete 4 KiB sectors. Protect saved WLAN/preferences,
        # including against an oversized file paired with a changed checksum.
        erase_start=segment['offset']&~0xfff
        erase_end=(segment['offset']+len(data)+0xfff)&~0xfff
        if erase_start<0xe000 and erase_end>0x9000:raise ValueError('Flash segment would erase saved NVS settings')
        if len(data)!=segment['bytes'] or hashlib.sha256(data).hexdigest()!=segment['sha256']:raise ValueError('Damaged segment '+segment['file'])
    return manifest

def main():
    # esptool 5 uses Unicode progress bars even when redirected on Windows.
    for output in (sys.stdout,sys.stderr):
        if hasattr(output,'reconfigure'):output.reconfigure(encoding='utf-8',errors='replace')
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port',required=True)
    parser.add_argument('--baud',type=int,default=460800)
    parser.add_argument('--backup',type=Path,help='New backup filename (never overwrites)')
    args=parser.parse_args();root=Path(__file__).resolve().parent
    manifest=verify_package(root)
    import esptool
    if int(esptool.__version__.split('.')[0])<5:
        raise RuntimeError('This package requires esptool 5.x. No device has been accessed.')
    # Probe only the explicitly chosen USB port. Do not touch the onboard C6.
    with esptool.detect_chip(port=args.port,baud=args.baud) as chip:
        if chip.CHIP_NAME!='ESP32-P4':raise ValueError('This firmware requires ESP32-P4')
        revision=chip.get_chip_revision()
        if not manifest['min_revision']<=revision<=manifest['max_revision']:
            raise ValueError(f'Unsupported silicon revision {revision}; package supports rev3.1–3.99 only')
    from datetime import datetime
    backup=args.backup or root/('plus-p4-before-'+datetime.now().strftime('%Y%m%d-%H%M%S')+'.bin')
    if backup.exists():raise FileExistsError(backup)
    # Always preserve the complete original 32 MB flash before any writes.
    esptool.main(['--chip','esp32p4','--port',args.port,'--baud',str(args.baud),'read-flash','0','0x2000000',str(backup)])
    if not backup.is_file() or backup.stat().st_size!=manifest['flash_bytes']:raise ValueError('Incomplete backup; flash cancelled')
    command=['--chip','esp32p4','--port',args.port,'--baud',str(args.baud),'write-flash','--flash-size','32MB']
    for segment in manifest['segments']:command += [hex(segment['offset']),str(root/segment['file'])]
    esptool.main(command)
    verify=['--chip','esp32p4','--port',args.port,'--baud',str(args.baud),'verify-flash']
    for segment in manifest['segments']:verify += [hex(segment['offset']),str(root/segment['file'])]
    esptool.main(verify)
    print('Plus development image written and verified. Backup:',backup)

if __name__=='__main__':main()
