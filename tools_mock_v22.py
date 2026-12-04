# Layout mock for the v22 games (same coordinates as game_xiangqi.h / game_poker.h) on the 360x360 round screen.
from PIL import Image, ImageDraw, ImageFont
import sys
F='/usr/share/fonts/truetype/dejavu/'
def f(sz,b=False): return ImageFont.truetype(F+('DejaVuSans-Bold.ttf' if b else 'DejaVuSans.ttf'),sz)
CJK=ImageFont.truetype('/usr/share/fonts/opentype/noto/NotoSerifCJK-Bold.ttc',19,index=3)
CJK14=ImageFont.truetype('/usr/share/fonts/opentype/noto/NotoSerifCJK-Bold.ttc',14,index=3)
def canvas():
    im=Image.new('RGB',(360,360),(20,20,20)); d=ImageDraw.Draw(im); d.ellipse((0,0,359,359),fill=(255,255,255)); return im,d
def ctext(d,x,y,t,font,fill=(55,53,47)): d.text((x,y),t,font=font,fill=fill,anchor='mm')
def xq():
    im,d=canvas(); X0,Y0,CW,CH=68,57,28,27; G=(120,119,116)
    px=lambda c:X0+CW*c; py=lambda r:Y0+CH*r
    for r in range(10): d.line((px(0),py(r),px(8),py(r)),fill=G)
    for c in range(9):
        if c in(0,8): d.line((px(c),py(0),px(c),py(9)),fill=G)
        else: d.line((px(c),py(0),px(c),py(4)),fill=G); d.line((px(c),py(5),px(c),py(9)),fill=G)
    for a in [(3,0,5,2),(5,0,3,2),(3,7,5,9),(5,7,3,9)]: d.line((px(a[0]),py(a[1]),px(a[2]),py(a[3])),fill=G)
    d.rectangle((px(0),py(0),px(8),py(9)),outline=(55,53,47),width=2)
    ctext(d,px(2),178,'楚河',CJK14,G); ctext(d,px(6),178,'漢界',CJK14,G)
    back=[5,4,3,2,1,2,3,4,5]; RED=["","帥","仕","相","傌","俥","炮","兵"]; BLK=["","將","士","象","馬","車","砲","卒"]
    pieces=[]
    for c in range(9): pieces+= [(0,c,-back[c]),(9,c,back[c])]
    pieces+= [(2,1,-6),(2,7,-6),(7,1,6),(7,7,6)]+[(3,c,-7) for c in range(0,9,2)]+[(6,c,7) for c in range(0,9,2)]
    for r,c,v in pieces:
        col=(192,57,43) if v>0 else (55,53,47); x,y=px(c),py(r)
        d.ellipse((x-12,y-12,x+12,y+12),fill=(251,245,230),outline=col,width=2); ctext(d,x,y,(RED if v>0 else BLK)[abs(v)],CJK,col)
    # selected horse + marks
    x,y=px(1),py(9); d.ellipse((x-12,y-12,x+12,y+12),fill=(255,224,138),outline=(192,57,43),width=2); ctext(d,x,y,'傌',CJK,(192,57,43))
    for c,r in [(0,7),(2,7)]: d.ellipse((px(c)-5,py(r)-5,px(c)+5,py(r)+5),fill=(74,123,208))
    d.ellipse((px(1)-14,py(0)-14,px(1)+14,py(0)+14),outline=(143,177,232),width=2)
    ctext(d,180,26,'Your move',f(14)); d.rounded_rectangle((148-0,318,212,344),6,outline=(220,219,216)); d.rounded_rectangle((184,318,248,344),6,outline=(220,219,216))
    ctext(d,148+0,331,'',f(12)); ctext(d,180-36,331,'Undo',f(12)); ctext(d,180+36,331,'Menu',f(12))
    im.save('/tmp/mock_xq.png')
def card(d,x,y,w,h,rank,suit,rf,sf,ry,sy):
    red=suit in '♥♦'; col=(192,57,43) if red else (55,53,47)
    d.rounded_rectangle((x,y,x+w,y+h),4,fill=(255,255,255),outline=(120,119,116)); ctext(d,x+w/2,y+ry+rf.size/2+1,rank,rf,col); ctext(d,x+w/2,y+sy+sf.size/2,suit,sf,col)
def pk():
    im,d=canvas(); T=(55,53,47); Gy=(120,119,116)
    def seat(x,y,name,chips,act,back=True):
        d.text((x+4,y+2),name,font=f(12),fill=T); d.text((x+4,y+17),chips,font=f(14),fill=T); d.text((x+4,y+36),act,font=f(12),fill=Gy)
        for k in range(2): d.rounded_rectangle((x+58+k*12,y+8,x+78+k*12,y+36),3,fill=(201,214,236),outline=Gy)
    seat(10,118,'Penny','1,000','Call 20'); seat(134,12,'Sam','980','Raise 60'); seat(260,118,'Rex','1,120','Fold')
    for i,(r,s) in enumerate([('A','♠'),('10','♥'),('7','♦')]): card(d,104+i*31,94,28,40,r,s,f(14),f(18,True),1,17)
    for i in (3,4): d.rounded_rectangle((104+i*31,94,132+i*31,134),4,outline=(233,233,231))
    ctext(d,180,145,'Pot 160',f(14)); ctext(d,180,160,'Flop - your move',f(12),Gy)
    for k,(r,s) in enumerate([('K','♠'),('K','♥')]): card(d,139+k*44,184,38,52,r,s,f(16),f(24,True),2,23)
    ctext(d,180,248,'You  940  (bet 20)',f(14)); d.ellipse((266,241,280,255),fill=T); ctext(d,273,248,'D',f(12),(255,255,255))
    for k,t in enumerate(['Min','50%','Pot','All-in']): d.rounded_rectangle((62+k*60,262,118+k*60,286),6,outline=(220,219,216)); ctext(d,90+k*60,274,t,f(12))
    for x,w,t in [(66,70,'Fold'),(140,80,'Call 40'),(224,70,'Raise')]: d.rounded_rectangle((x,291,x+w,319),6,outline=(220,219,216)); ctext(d,x+w/2,305,t,f(14))
    d.rounded_rectangle((56,62,102,84),6,outline=(220,219,216)); ctext(d,79,73,'Menu',f(12))
    im.save('/tmp/mock_pk.png')
xq(); pk()
a=Image.open('/tmp/mock_xq.png'); b=Image.open('/tmp/mock_pk.png'); c=Image.new('RGB',(740,360),(20,20,20)); c.paste(a,(0,0)); c.paste(b,(380,0)); c.save('/workspace/esp32-puck/layout_mock_v22.png')
