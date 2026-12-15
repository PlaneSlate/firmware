"""Assemble the checked offline resources for the single PlaneSlate Setup EXE."""
from pathlib import Path
import argparse
import hashlib
import json
import shutil
import zipfile
from installer import Bundle, PRODUCTS
from sd_manager import Package


def build(checkpoint, library, maps, boot_app0, esptool, output, products=('mini_800',)):
    if not products or not set(products) <= set(PRODUCTS):
        raise ValueError('Unknown or empty product selection')
    checkpoint = Path(checkpoint)
    release = json.loads(checkpoint.read_text(encoding='utf-8'))
    output = Path(output)
    output.mkdir(parents=True, exist_ok=False)
    def copy(source, name):
        source = Path(source)
        target = output/name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)
        return dict(path=name, bytes=target.stat().st_size, sha256=hashlib.sha256(target.read_bytes()).hexdigest())
    manifest = dict(schema=1, version=release['version'], products={}, packages={})
    for product in products:
        policy = PRODUCTS[product]
        images = []
        for name, address in [('bootloader.bin', policy['boot_offset']), ('partitions.bin', 0x8000), ('firmware.bin', 0x10000)]:
            entry = copy(checkpoint.parent/product/name, f'firmware/{product}/{name}')
            if entry['sha256'] != release['firmware_hashes'][product][name]:
                raise ValueError('Firmware differs from the tested checkpoint')
            entry['offset'] = address
            images.append(entry)
        entry = copy(boot_app0, f'firmware/{product}/boot_app0.bin')
        entry['offset'] = 0xe000
        images.append(entry)
        manifest['products'][product] = dict(images=images, **policy)
    for kind, source in [('library', library), ('maps', maps)]:
        package = Package(source)
        try:
            if package.kind != kind:
                raise ValueError('Wrong package category')
            entry = copy(source, f'packages/{kind}.zip')
            entry.update(version=package.version, files=len(package.files), installed_bytes=package.total)
            manifest['packages'][kind] = entry
        finally:
            package.close()
    (output/'bundle.json').write_text(json.dumps(manifest, indent=2), encoding='utf-8')
    # Keep tool source and its licensing notice available from the same executable.
    with zipfile.ZipFile(output/'sources.zip', 'w', zipfile.ZIP_DEFLATED) as archive:
        for name in ('installer.py', 'build_installer.py', 'sd_manager.py', 'soak_monitor.py', 'INSTALLER.txt', 'SD-MANAGER.txt'):
            archive.write(Path(__file__).parent/name, f'installer/{name}')
        for file in Path(esptool).rglob('*'):
            if file.is_file() and not any(p in ('__pycache__', '.git') for p in file.parts):
                archive.write(file, 'esptool/'+file.relative_to(esptool).as_posix())
        archive.writestr('NOTICE.txt', 'Firmware flashing uses Espressif esptool 5.4.0 (GPL-2.0-or-later).\nEsptool source and licensing files are included in this archive.\nOther runtime components: Python, PyInstaller (with bootloader exception), pyserial, Pillow.\nThis archive contains installer tools; firmware source checkpoints are retained with the release build.\n')
    bundle = Bundle(output)
    for product in bundle.products:
        bundle.firmware(product)
    return manifest


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('checkpoint', 'library', 'maps', 'boot-app0', 'esptool', 'output'):
        parser.add_argument('--'+name, type=Path, required=True)
    args = parser.parse_args()
    result = build(args.checkpoint, args.library, args.maps, args.boot_app0, args.esptool, args.output)
    print(json.dumps(dict(version=result['version'], products=list(result['products']))))
