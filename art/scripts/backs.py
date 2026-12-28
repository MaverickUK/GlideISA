# Ideas for the back of the card, white silkscreen only. Units mm, y down, drawn as read from the back.
import math,io
from PIL import Image,ImageDraw,ImageFont
from fontTools.ttLib import TTFont
from fontTools.pens.recordingPen import DecomposingRecordingPen
from shapely.geometry import Polygon,box,LineString,Point,MultiPolygon
from shapely.ops import unary_union as UU
from shapely import affinity as A
F='/tmp/f/node_modules/@fontsource/'; 
def ttf(src,dst):
    f=TTFont(src); f.flavor=None; f.save(dst); return dst
import os
if not os.path.exists('/tmp/f/ps.ttf'): ttf(F+'press-start-2p/files/press-start-2p-latin-400-normal.woff2','/tmp/f/ps.ttf'); ttf(F+'poppins/files/poppins-latin-700-normal.woff2','/tmp/f/pop.ttf')
import subprocess
MONO=subprocess.run(['fc-match','-f','%{file}','DejaVu Sans Mono:bold'],capture_output=True,text=True).stdout
PS=ImageFont.truetype('/tmp/f/ps.ttf',8)
def text(s,font,cap,x,y,anchor='l'):             # baseline y, capital height cap
    f=TTFont(font); gs=f.getGlyphSet(); cm=f.getBestCmap(); u=cap/f['OS/2'].sCapHeight if getattr(f['OS/2'],'sCapHeight',0) else cap/f['head'].unitsPerEm/.73; X=0; out=[]
    for ch in s:
        n=cm[ord(ch)]; p=DecomposingRecordingPen(gs); gs[n].draw(p); cur=[];rings=[]
        for op,a in p.value:
            if op=='moveTo': cur=[a[0]]
            elif op=='lineTo': cur.append(a[0])
            elif op=='qCurveTo':
                pts=list(a); 
                for i in range(len(pts)-1):
                    c=pts[i]; e=pts[i+1] if i==len(pts)-2 else ((pts[i][0]+pts[i+1][0])/2,(pts[i][1]+pts[i+1][1])/2); s0=cur[-1]
                    for k in range(1,7): t=k/6; cur.append(((1-t)**2*s0[0]+2*t*(1-t)*c[0]+t*t*e[0],(1-t)**2*s0[1]+2*t*(1-t)*c[1]+t*t*e[1]))
            elif op=='curveTo':
                s0=cur[-1];c,d,e=a
                for k in range(1,9): t=k/8; cur.append(tuple((1-t)**3*s0[i]+3*t*(1-t)**2*c[i]+3*t*t*(1-t)*d[i]+t**3*e[i] for i in(0,1)))
            elif op in('closePath','endPath'):
                if len(cur)>2: rings.append(cur)
        g=Polygon()
        for r in rings: g=g.symmetric_difference(Polygon(r).buffer(0))
        out.append(A.translate(g,X)); X+=gs[n].width
    g=A.scale(UU(out),u,-u,origin=(0,0)); w=X*u; return A.translate(g,x-(w/2 if anchor=='m' else w if anchor=='r' else 0),y)
def frame(x0,y0,x1,y1,t,r=0): o=box(x0,y0,x1,y1); o=o.buffer(-r).buffer(r) if r else o; return o.difference(o.buffer(-t))
PX=.25
def px(im):                                      # white pixels to geometry
    w,h=im.size; p=im.load(); R=[]
    for y in range(h):
        x=0
        while x<w:
            if p[x,y]:
                a=x
                while x<w and p[x,y]: x+=1
                R.append(box(a*PX,y*PX,x*PX,(y+1)*PX))
            else: x+=1
    return UU(R)
B4=[[0,8,2,10],[12,4,14,6],[3,11,1,9],[15,7,13,5]]
def ptext(d,s,x,y,fill=1,anchor='l'):
    w=8*len(s)-1; m=Image.new('1',(w+9,8),0); ImageDraw.Draw(m).text((0,0),s,1,font=PS); d.bitmap((x-(w//2 if anchor=='m' else 0),y),m,fill=fill)
def solderer():
    W,H=188,124; im=Image.new('1',(W,H),0); d=ImageDraw.Draw(im); vw,vh=182,82; ox,oy=3,3
    # a real ray-cast corridor with doors, dithered to one bit
    M=["##########","#........#","#.##..##.#","#.#....#.#","#........#","##.#..#.##","#........#","#.##..##.#","#...PP...#","##########"]
    for sx in range(vw):
        cx=2*sx/vw-1; px_,py_=5.0,8.55; dx,dy=cx*.72,-1.0; t=0; hit=None
        while t<14:
            t+=.004; x,y=px_+dx*t,py_+dy*t
            if M[int(y)][int(x)]=='#': hit=(x,y); break
        fx,fy=hit[0]%1,hit[1]%1; side=min(fx,1-fx)<min(fy,1-fy); u=fy if side else fx; hh=vh*.62/t
        for sy in range(vh):
            v=(sy-vh/2+hh)/(2*hh); th=(B4[sy%4][sx%4]+.5)/16
            if 0<=v<1:
                row=int(v*6); uu=(u*3+(row%2)*.5)%1; mort=((v*6)%1<.16) or uu<.10
                l=.05 if mort and t<5 else (.80 if not side else .46)*max(.25,1-t/11)
            elif v>=1: l=.30*max(0,(sy-vh/2)/(vh/2))
            else: l=.10*max(0,(vh/2-sy)/(vh/2))
            if l>th: im.putpixel((ox+sx,oy+sy),1)
    # the soldering iron, centre stage: outline in black, filled in white with shading
    def P(pts,f): d.polygon([(ox+x,oy+y) for x,y in pts],fill=f)
    # drawn along its own axis: u runs from the tip back to the hand, v across
    tx,ty,an=84,27,math.radians(50); ca,sa=math.cos(an),math.sin(an)
    Q=lambda pts,f,g=0: d.polygon([(round(ox+tx+u*ca-v*sa),round(oy+ty+u*sa+v*ca)) for u,v in pts],fill=f)
    def ring(pts): S=Polygon(pts).buffer(2.4,join_style=2,mitre_limit=2); Q(list(S.exterior.coords),0)
    parts=[[(0,-.8),(9,-2.6),(9,2.6),(0,.8)],[(9,-2.6),(27,-3.2),(27,3.2),(9,2.6)],[(28.5,-6.5),(32,-6.5),(32,6.5),(28.5,6.5)],[(33.5,-5),(40,-7),(90,-8.5),(90,8.5),(40,7),(33.5,5)]]
    for p in parts: ring(p)
    for p in parts: Q(p,1)
    for u in (12,15,18,21,24): Q([(u,.4),(u+1.3,.4),(u+1.3,3.0),(u,3.0)],0)
    Q([(36,2.6),(90,4.4),(90,5.6),(36,3.8)],0)
    # a fist round the handle: three fingers and a thumb (see FINGERS)
    fist=[Polygon([(u,-11.5),(u+7.6,-11.5),(u+7.6,8.8),(u,8.8)]).buffer(-2.4).buffer(2.4) for u in(46,55,64)]
    arm=Polygon([(47,-10),(74,-12),(120,-22),(120,30),(70,17),(52,12)]); ring(list(arm.exterior.coords)); Q(list(arm.exterior.coords),1)
    for f in fist: Q(list(f.buffer(1.4).exterior.coords),0); 
    for f in fist: Q(list(f.exterior.coords),1)
    for u in(47.5,56.5,65.5): Q([(u+1.6,-9.6),(u+4.6,-9.6),(u+4.6,-7.6),(u+1.6,-7.6)],0)
    Q([(76,-14),(78,-14),(78,22),(76,22)],0)
    for k in range(79,120,3): Q([(k,-22),(k+1.1,-22),(k+1.1,30),(k,30)],0)
    for y in range(13,25):                       # smoke
        x=82+2.6*math.sin(y*.6); d.rectangle([ox+int(x)-2,oy+y,ox+int(x)+3,oy+y],fill=0); d.rectangle([ox+int(x),oy+y,ox+int(x)+1,oy+y],fill=1)
    d.rectangle([ox,oy,ox+145,oy+11],fill=0); ptext(d,'YOU GOT THE FLUX!',ox+3,oy+2)
    d.rectangle([0,oy+vh,W,H+20],fill=0); y=oy+vh+2; d.rectangle([0,0,W-1,oy+vh+27],outline=1,width=2); d.rectangle([2,y-1,W-3,y],fill=1)
    for i,(a,b) in enumerate((('FLUX','42%'),('FINGERS','9'),('TEMP','350'))):
        x=ox+31+[0,60,120][i]; ptext(d,b,x,y+4,anchor='m'); ptext(d,a,x,y+14,anchor='m')
        if i: d.rectangle([x-31,y,x-30,y+23],fill=1)
    ptext(d,'FIRST PERSON SOLDERER',W//2,oy+vh+31,anchor='m'); return px(im)
def missing():
    n,m,s=12,7,3.6; g=UU([box(i*s,j*s,(i+1)*s,(j+1)*s) for i in range(n) for j in range(m) if (i+j)%2==0]); g=UU([g.buffer(0),frame(-.6,-.6,n*s+.6,m*s+.6,.6)])
    lab=box(s*1.5,s*2.1,s*10.5,s*4.9); g=g.difference(lab.buffer(.5,join_style=2)); cx=n*s/2
    return UU([g,frame(*lab.bounds,.45),text('MISSING TEXTURE',MONO,2.25,cx,s*3.4,'m'),text('board_back.pcx',MONO,2.0,cx,s*4.42,'m')])
def caution():
    W,H=46,24; o=box(0,0,W,H).buffer(-2.2).buffer(2.2); inn=box(1.2,8.2,W-1.2,H-1.2); g=o.difference(UU([inn.buffer(-.9).buffer(.9),box(1.2,8.2,W-1.2,12)]))
    tri=Polygon([(4.4,7.2),(11,7.2),(7.7,1.5)]).difference(UU([box(7.35,3.3,8.05,5.4),box(7.35,5.9,8.05,6.6)])); T=text('CAUTION',"/tmp/f/pop.ttf",4.0,13.4,6.4); g=g.difference(UU([tri,T]))
    hexa=lambda r,a,x,y,n=6: Polygon([(x+r*math.cos(a+k*2*math.pi/n),y+r*math.sin(a+k*2*math.pi/n)) for k in range(n)])
    cx,cy=8.4,15.0; w=[hexa(4.3,.2,cx,cy).difference(hexa(3.3,.2,cx,cy)),hexa(1.0,.2,cx,cy)]
    w+=[LineString([(cx+1.3*math.cos(a),cy+1.3*math.sin(a)),(cx+3.2*math.cos(a),cy+3.2*math.sin(a))]).buffer(.2,cap_style=2) for a in[.2+k*math.pi/3 for k in range(6)]]
    w+=[box(3,20.0,14.2,20.5)]+[LineString([(cx+5.2*math.cos(a),cy+5.2*math.sin(a)) for a in[math.radians(t) for t in range(s,s+34,4)]]).buffer(.25) for s in(-62,-14)]
    P="/tmp/f/pop.ttf"; return UU([g,*w,text('LOW POLYGON AREA',P,1.8,16.2,13.4),text('ROUND OBJECTS',P,1.7,16.2,17.2),text('MAY HAVE CORNERS',P,1.7,16.2,20.4)])
def bench():
    W=46; g=[frame(0,0,W,22.4,.5),box(0,0,W,4.4)]; t=[]; T=text('Frame rate test',MONO,1.9,1.6,3.2); g=[UU(g).difference(T)]
    rows=(('Software',4,'4'),('This card',16,'30'),('This card, facing a wall',99,'999'))
    for i,(n,v,s) in enumerate(rows):
        y=5.7+i*5.6; t.append(text(n,MONO,1.5,1.8,y+1.6)); 
        if i<2: t+=[box(1.8,y+2.4,1.8+v,y+4.2),text(s+' fps',MONO,1.5,1.8+v+1.0,y+4.05)]
        else:
            bar=Polygon([(1.8,y+2.4),(W+2.4,y+2.4),(W+1.4,y+3.0),(W+3.0,y+3.3),(W+1.6,y+3.8),(W+2.6,y+4.2),(1.8,y+4.2)]); g[0]=g[0].difference(box(W-1.2,y+1.9,W+1,y+4.7)); t.append(bar.difference(text(s+' fps',MONO,1.2,3.0,y+3.9)))
    return UU(g+t)
def fog():
    W,H=184,104; im=Image.new('1',(W,H),1); d=ImageDraw.Draw(im); hz=30; vh=78
    for y in range(3,3+vh):
        for x in range(3,W-3):
            th=(B4[y%4][x%4]+.5)/16; dy=y-hz
            if dy<=1: f=1.0; l=1
            else:
                z=46/dy; wx=(x-W/2)*z/60; ck=(math.floor(wx*1.1)+math.floor(z*1.7))%2; l=.62 if ck else .04; f=1-math.exp(-max(0,z-.75)*1.15)
            im.putpixel((x,y),1 if l*(1-f)+f>th else 0)
    # a lonely low-poly tree and a coin-in-the-slot telescope sign
    def P(p,f): d.polygon(p,fill=f)
    P([(32,8),(44,34),(39,34),(50,60),(14,60),(25,34),(20,34)],0); P([(31,13),(31,31),(23,31)],1); P([(31,35),(31,57),(18,57),(27,35)],1); d.rectangle([29,60,35,69],fill=0)
    for y in range(16,57,2): 
        for x in range(33,46): 
            if x-32<((y-12)*10/22 if y<33 else (y-26)*15/34) and (x+y//2)%2==0: im.putpixel((x,y),1)
    d.rectangle([92,16,170,43],fill=0); d.rectangle([93,17,169,42],outline=1); ptext(d,'SCENIC',131,21,anchor='m'); ptext(d,'VIEW',131,31,anchor='m'); d.rectangle([128,44,134,74],fill=0); d.rectangle([130,44,132,72],fill=1)
    d.rectangle([0,0,W-1,H-1],outline=1,width=2); d.rectangle([2,3+vh,W-3,H-3],fill=0); d.rectangle([2,2+vh,W-3,3+vh],fill=1); ptext(d,'DRAW DISTANCE: 3 M',W//2,3+vh+7,anchor='m'); return px(im)
C=[('solderer','First person solderer',solderer),('missing','Missing texture',missing),('caution','Low polygon area',caution),('bench','Frame rate test',bench),('fog','Scenic view',fog)]
def norm(g): a,b,c,d=g.bounds; g=A.translate(g,-a,-b); return MultiPolygon([p for p in getattr(g,'geoms',[g]) if p.geom_type=='Polygon' and p.area>.01])
def path(g): return ''.join('M'+'L'.join(f'{x:.3f} {y:.3f}' for x,y in r.coords[:-1])+'Z' for p in g.geoms for r in [p.exterior,*p.interiors])
if __name__=='__main__':
    import cairosvg; ims=[]
    for i,n,f in C:
        g=norm(f()); w,h=g.bounds[2:]; o=g.buffer(-.075+1e-4).buffer(.075+.05); print(n,f'{w:.1f} x {h:.1f} mm, shapes {len(g.geoms)}, thinner than 0.15 mm: {g.difference(o).area:.3f} mm2')
        open(f'back-{i}.svg','w').write(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w:.3f} {h:.3f}" width="{w*20:.0f}" height="{h*20:.0f}"><path fill="#f4f3ea" fill-rule="evenodd" d="{path(g)}"/></svg>')
        im=Image.open(io.BytesIO(cairosvg.svg2png(url=f'back-{i}.svg',output_width=int(w*20)))).convert('RGBA'); bg=Image.new('RGBA',(1000,im.height+40),'#18643c'); bg.alpha_composite(im,(20,20)); ims.append(bg)
    H=[ims[0].height+ims[1].height+ims[2].height+20,ims[3].height+ims[4].height+10]; s=Image.new('RGB',(2010,max(H))); y=0
    for i in ims[:3]: s.paste(i.convert('RGB'),(0,y)); y+=i.height+10
    y=0
    for i in ims[3:]: s.paste(i.convert('RGB'),(1010,y)); y+=i.height+10
    s.save('backs.png')
