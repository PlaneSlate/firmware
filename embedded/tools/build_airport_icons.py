"""Convert the approved master icons into small built-in monochrome masks."""
from pathlib import Path
from PIL import Image
import argparse,hashlib
ROOT=Path(__file__).resolve().parents[1]
NAMES=('large-airport','medium-airport','small-airfield','heliport','seaplane-base','balloonport','closed')
def build(source):
    data=[];hashes=[]
    for name in NAMES:
        p=Path(source)/f'planeslate-{name}-filled-64.png'
        hashes.append(hashlib.sha256(p.read_bytes()).hexdigest())
        im=Image.open(p).convert('RGBA');assert im.size==(64,64)
        bits=[]
        for y in range(64):
            for x in range(0,64,8):
                b=0
                for i in range(8):
                    r,g,blue,a=im.getpixel((x+i,y))
                    if a>128 and max(r,g,blue)<90:b|=1<<i
                bits.append(b)
        data.append(bits)
    target=ROOT/'lib/ui/include/planeslate/airport_icons.hpp'
    target.write_text('// Generated from approved Airport types master PNGs.\n#pragma once\n#include <cstdint>\nnamespace planeslate::ui {\ninline constexpr std::uint8_t airport_masks[7][512]={\n'+',\n'.join('{'+','.join(map(str,row))+'}' for row in data)+'\n};\n}\n',encoding='utf-8')
    (ROOT/'data/airport-icons-provenance.json').write_text(__import__('json').dumps(dict(files=[f'planeslate-{n}-filled-64.png' for n in NAMES],sha256=hashes),indent=2)+'\n')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('source');build(p.parse_args().source)
