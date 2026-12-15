"""Build small local Jost glyph tables; the existing OFL font remains authoritative."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import hashlib,json
ROOT=Path(__file__).resolve().parents[1]
SOURCE=ROOT.parent/'assets/fonts/Jost-Variable.ttf'
def build():
 out=ROOT/'lib/ui/include/planeslate/display_fonts.hpp';out.parent.mkdir(parents=True,exist_ok=True)
 header='#pragma once\n#include <cstdint>\nnamespace planeslate::ui::font {\nstruct Glyph { unsigned offset; unsigned short width,height,advance; };\nstruct Face { unsigned height; const Glyph* glyphs; const unsigned char* pixels; };\n'
 codes=list(range(32,127))+list(range(160,384))+[0x2013,0x2014,0x2018,0x2019,0x201c,0x201d,0x2026]
 header+='inline constexpr unsigned codepoints[] = {'+','.join(map(str,codes))+'};\n'
 for size in [16,24,36,56,12]:
  font=ImageFont.truetype(str(SOURCE),size); font.set_variation_by_name('Medium')
  pixels=[];glyphs=[]
  for code in codes:
   ch=chr(code);advance=round(font.getlength(ch));w=max(advance,font.getbbox(ch,anchor='lt')[2],1);h=size+4
   im=Image.new('L',(w,h));ImageDraw.Draw(im).text((0,round(size*0.8)),ch,font=font,fill=255,anchor='ls')
   values=[round(v/17) for v in im.getdata()];offset=len(pixels)
   if len(values)%2:values.append(0)
   pixels.extend((values[i]<<4)|values[i+1] for i in range(0,len(values),2));glyphs.append((offset,w,h,advance))
  header+=f'inline constexpr unsigned char pixels_{size}[] = {{'+','.join(map(str,pixels))+'};\n'
  header+=f'inline constexpr Glyph glyphs_{size}[] = {{'+','.join('{'+','.join(map(str,g))+'}' for g in glyphs)+'};\n'
 header+='inline constexpr Face faces[] = {'+','.join('{'+str(s+4)+f',glyphs_{s},pixels_{s}'+'}' for s in [16,24,36,56,12])+'};\n}\n'
 out.write_text(header,encoding='utf-8')
 (ROOT/'lib/ui/font-provenance.json').write_text(json.dumps({'source':'../assets/fonts/Jost-Variable.ttf','source_sha256':hashlib.sha256(SOURCE.read_bytes()).hexdigest(),'generated_sha256':hashlib.sha256(out.read_bytes()).hexdigest(),'license':'SIL Open Font License 1.1','sizes':[16,24,36,56,12], 'codepoints':codes},indent=2))
 print('Display fonts generated:',out.stat().st_size,'source bytes')
if __name__=='__main__':build()
