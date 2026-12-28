# Generates the antialiased fonts (4-bit alpha) for the firmware
from PIL import Image, ImageDraw, ImageFont
import sys
FD=__import__('os').path.join(__import__('os').path.dirname(__file__), 'fonts') + '/'
def build(name, ttf, px, chars):
    f=ImageFont.truetype(FD+ttf, px)
    asc,desc=f.getmetrics()
    glyphs=[]; data=bytearray()
    for ch in sorted(set(chars), key=ord):
        bb=f.getbbox(ch)  # relative to the origin (top = ascent)
        adv=round(f.getlength(ch))
        if bb[2]<=bb[0] or bb[3]<=bb[1]:
            glyphs.append((ord(ch),0,0,0,0,adv,len(data))); continue
        w,h=bb[2]-bb[0],bb[3]-bb[1]
        im=Image.new('L',(w,h),0); ImageDraw.Draw(im).text((-bb[0],-bb[1]),ch,font=f,fill=255)
        px4=[(v+8)>>4 for v in im.getdata()]
        px4=[min(15,v) for v in px4]
        off=len(data)
        for i in range(0,len(px4),2):
            a=px4[i]; b=px4[i+1] if i+1<len(px4) else 0
            data.append((a<<4)|b)
        # yoff: glyph top relative to the baseline (negative = above)
        glyphs.append((ord(ch),w,h,bb[0],bb[1]-asc,adv,off))
    out=[f'// fonte {name}: {ttf} {px}px, alpha 4 bits']
    out.append(f'static const uint8_t {name}_bits[] PROGMEM = {{'+','.join(str(b) for b in data)+'};')
    out.append(f'static const PGlyph {name}_glyphs[] PROGMEM = {{'+','.join('{%d,%d,%d,%d,%d,%d,%d}'%g for g in glyphs)+'};')
    out.append(f'static const PFont {name} = {{{name}_bits,{name}_glyphs,{len(glyphs)},{asc},{desc}}};')
    print(name, len(glyphs),'glyphs', len(data),'bytes', file=sys.stderr)
    return '\n'.join(out)
latin=''.join(chr(c) for c in range(32,127))+'ãáâàéêíóôõúçÃÁÉÍÓÚÇ°·'
hdr='''#pragma once
#include <Arduino.h>
struct PGlyph { uint16_t cp; uint8_t w, h; int8_t xo; int16_t yo; uint8_t adv; uint32_t off; };
struct PFont { const uint8_t *bits; const PGlyph *glyphs; uint16_t n; int16_t asc, desc; };
'''
parts=[hdr,
 build('F_BIG','DejaVuSans-Bold.ttf',118,'0123456789%-'),
 build('F_MED','DejaVuSans-Bold.ttf',34,latin),
 build('F_SMALL','DejaVuSans.ttf',23,latin),
 build('F_NUM','DejaVuSans-Bold.ttf',66,'0123456789%-:°'),
 build('F_SB','DejaVuSans-Bold.ttf',22,latin+'…!?'),
 build('F_XS','DejaVuSans-Bold.ttf',17,latin+'…!?')]
open(__import__('os').path.join(__import__('os').path.dirname(__file__), '..', 'puck_fw', 'fonts.h'),'w').write('\n'.join(parts)+'\n')
