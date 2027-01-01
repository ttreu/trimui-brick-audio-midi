# Makes font.h from DejaVu Sans (free font): python3 make_font.py <DejaVuSans.ttf> > font.h
import sys
from PIL import Image, ImageDraw, ImageFont
chars=[chr(c) for c in range(32,127)]+list("ÄÖÜäöüß–…‹›✓éè°")
A=1024; im=Image.new("L",(A,512),0); d=ImageDraw.Draw(im); x=y=1; rows=0; out=[]
for size in (27,33,46):
    f=ImageFont.truetype(sys.argv[1],size); g=[]
    for c in chars:
        l,t,r,b=f.getbbox(c); w,h=max(r-l,1),max(b-t,1)
        if x+w+2>A: x=1; y+=rows+2; rows=0
        d.text((x-l,y-t),c,font=f,fill=255); g.append((ord(c),x,y,w,h,l,t,f.getlength(c))); x+=w+2; rows=max(rows,h)
    out.append(g)
H=y+rows+2; H+=H%2; px=im.crop((0,0,A,H)).tobytes()
print("// made by make_font.py from DejaVu Sans\n#pragma once\n#define AW %d\n#define AH %d\n#define NGLYPH %d"%(A,H,len(chars)))
print("typedef struct { unsigned code; short x, y, w, h, ox, oy; float adv; } Glyph;\nstatic const Glyph glyphs[3][NGLYPH] = {")
for g in out: print("{"+",".join("{%d,%d,%d,%d,%d,%d,%d,%.2ff}"%t for t in g)+"},")
print("};\nstatic const unsigned char atlas4[] = {")
b=[(px[i]//17)<<4|(px[i+1]//17) for i in range(0,len(px),2)]
for i in range(0,len(b),64): print(",".join(map(str,b[i:i+64]))+",")
print("};")
