# Glide ISA logo ideas as board geometry. Units mm, y down. Two inks: silk (white) and gold (bare plated copper).
import math, json
from shapely.geometry import Polygon, LineString, MultiPolygon, box, Point
from shapely.ops import unary_union, polygonize
from shapely import affinity as A
G=0.3                                            # gap between shapes
def U(*g): return unary_union([x for x in g if x is not None and not x.is_empty])
def poly(*p): return Polygon(p)
def stroke(pts,t,cap=2,join=2): return LineString(pts).buffer(t/2,cap_style=cap,join_style=join,mitre_limit=4)
def skew(g,deg): return A.affine_transform(g,[1,-math.tan(math.radians(deg)),0,1,0,0])
def at(g,x,y): return A.translate(g,x,y)
def fit(g,x,y,w=None,h=None):
    a,b,c,d=g.bounds; s=(w/(c-a)) if w else h/(d-b)
    return A.translate(A.scale(g,s,s,origin=(a,b)),x-a,y-b)
# ---- letters: one centreline skeleton, drawn at any width, height, weight and corner cut
def word(s,H,t,W,c,gap,mid=.5,cap=3,join=2):
    out=[];x=0;h=H-t
    for ch in s:
        w=W-t; e=min(c,h/2.01,w/2.01); m=h*mid
        L={'G':[[(w,0),(e,0),(0,e),(0,h-e),(e,h),(w,h),(w,m),(w*.6,m)]],
           'L':[[(0,0),(0,h),(w*.86,h)]],'I':[[(0,0),(0,h)]],
           'D':[[(0,0),(w-e,0),(w,e),(w,h-e),(w-e,h),(0,h),(0,0),(w*.2,0)]],
           'E':[[(w*.92,0),(0,0),(0,h),(w*.92,h)],[(0,m),(w*.8,m)]],
           'S':[[(w,0),(e,0),(0,e),(0,m-e*.4),(e*.4,m),(w-e*.4,m),(w,m+e*.4),(w,h-e),(w-e,h),(0,h)]],
           'A':[[(0,h),(0,e),(e,0),(w-e,0),(w,e),(w,h)],[(0,m*1.25),(w,m*1.25)]]}[ch]
        g=U(*[stroke(p,t,cap,join) for p in L]); out.append(at(g,x+t/2,t/2)); x+=(t if ch=='I' else w*({'L':.86,'E':.92}.get(ch,1))+t)+gap
    return U(*out)
def hatch(g,pitch,t,deg=0):
    a,b,c,d=g.bounds; r=math.hypot(c-a,d-b); cx,cy=(a+c)/2,(b+d)/2; L=[]; y=-r
    while y<r: L.append(box(-r,y,r,y+t)); y+=pitch
    return U(*L).__class__ and A.translate(A.rotate(U(*L),deg,origin=(0,0)),cx,cy).intersection(g)
def shrink(g,d): return g.buffer(-d,join_style=2,mitre_limit=8)
W,H=61,17
def slice_():                                    # a wedge of pie, drawn the way a 3D card would: as a triangle mesh
    T=(0,8.2);A1=(10.6,0.6);B=(17.6,7.4);n=4;d=5.6
    P=lambda i,j:(T[0]+(A1[0]-T[0])*i/n+(B[0]-A1[0])*j/n, T[1]+(A1[1]-T[1])*i/n+(B[1]-A1[1])*j/n)
    silk,gold=[],[]
    for i in range(1,n+1):
        for j in range(i): silk.append(shrink(poly(P(i-1,j),P(i,j),P(i,j+1)),.17))
        for j in range(i-1): gold.append(shrink(poly(P(i-1,j),P(i,j+1),P(i-1,j+1)),.17))
    # front face: filling, then the base crust
    v=lambda k:(poly((T[0],T[1]+k[0]),(B[0],B[1]+k[0]),(B[0],B[1]+k[1]),(T[0],T[1]+k[1])))
    clip=box(0.35,0,17.6,30)
    for k in ((.75,1.35),(1.95,2.55),(3.15,3.75)): gold.append(v(k).intersection(clip))
    silk.append(v((4.35,d)).intersection(clip))
    # the raised rim along the back edge, crimped into tiles
    ux,uy=B[0]-A1[0],B[1]-A1[1]; L=math.hypot(ux,uy); ux/=L;uy/=L; nx,ny=uy,-ux
    for k in range(5):
        a=L*k/5+.17;b=L*(k+1)/5-.17
        q=[(A1[0]+ux*s+nx*o,A1[1]+uy*s+ny*o) for s,o in((a,.35),(b,.35),(b,2.0),(a,2.0))]
        silk.append(Polygon(q).buffer(-.3,join_style=2).buffer(.3))
    ex=[(B[0]+nx*o,B[1]+ny*o) for o in(.35,2.0)]
    silk.append(poly((ex[0][0],ex[0][1]+.55),(ex[1][0],ex[1][1]+.45),(ex[1][0]-.2,ex[1][1]+4.2),(ex[0][0],B[1]+d)))
    s,g=U(*silk),U(*gold); b=U(s,g).bounds; k=14.5/(b[3]-b[1]); f=lambda q:A.translate(A.scale(q,k,k,origin=(b[0],b[1])),-b[0],1.2-b[1])
    s,g=f(s),f(g)
    w=fit(word('GLIDE',9,1.9,7.2,1.7,1.0),23,1.6,w=37.5); wb=w.bounds
    isa=fit(word('ISA',4,.8,3.9,.8,.9),23,wb[3]+1.4,h=15.7-wb[3]-1.4); ib=isa.bounds
    y=(ib[1]+ib[3])/2; tri=[]
    x=ib[2]+1.8; k=ib[3]-ib[1]; up=True
    while x+k*1.15<=60.6: tri.append(poly((x,ib[3]),(x+k*1.15,ib[3]),(x+k*.575,ib[1])) if up else poly((x,ib[1]),(x+k*1.15,ib[1]),(x+k*.575,ib[3]))); up=not up; x+=k*.575+.42
    return U(s,w,isa),U(g,*tri)
def raster_pi():                                 # triangles in, pixels out
    pi=U(poly((0,3.6),(2.0,.9),(4.2,0),(20,0),(20,3.4),(4.6,3.4),(3.2,3.9),(2.1,5.2)),
         poly((5.2,3.4),(8.4,3.4),(7.3,11.2),(5.6,15),(2.3,15),(4.3,10.8)),
         poly((12.4,3.4),(15.6,3.4),(15.6,12),(16.6,12.2),(18.6,10.6),(19.6,12.4),(17,15),(13.6,15),(12.4,13.6)))
    cut=9.6; left=pi.intersection(box(-1,-1,cut,20)); right=pi.intersection(box(cut,-1,30,20))
    pts=[[(0,3.6),(2.0,.9),(2.1,5.2)],[(2.0,.9),(4.2,0),(2.1,5.2)],[(4.2,0),(4.6,3.4),(2.1,5.2)],[(4.2,0),(7.2,0),(4.6,3.4)],[(7.2,0),(7.6,3.4),(4.6,3.4)],[(7.2,0),(cut,0),(7.6,3.4)],[(cut,0),(cut,3.4),(7.6,3.4)],
         [(5.2,3.75),(8.35,3.75),(4.75,7.3)],[(8.35,3.75),(7.85,7.4),(4.75,7.3)],[(4.75,7.3),(7.85,7.4),(4.3,10.8)],[(7.85,7.4),(7.3,11.2),(4.3,10.8)],[(4.3,10.8),(7.3,11.2),(2.3,15)],[(7.3,11.2),(5.6,15),(2.3,15)]]
    silk=[];gold=[]
    for i,p in enumerate(pts): (gold if i in(1,4,8,11) else silk).append(shrink(Polygon(p),.16))
    c=1.0; x=cut+.3
    while x<20:
        y=-.02
        while y<15:
            cell=box(x,y,x+c,y+c)
            if right.intersection(cell).area>.45*c*c:
                f=(x-cut)/10.4; s=c*(.86-.42*max(0,f-.12)); q=box(x+c/2-s/2,y+c/2-s/2,x+c/2+s/2,y+c/2+s/2)
                (gold if (int(x*7.3)+int(y*3.1)*5)%7==0 else silk).append(q)
            y+=c
        x+=c
    for px,py,s in((20.9,1.2,.5),(21.4,3.0,.4),(20.6,12.6,.45),(22.3,.4,.36),(20.9,9.8,.36)): silk.append(box(px,py,px+s,py+s))
    w=fit(word('GLIDE',9,1.25,7,2.6,1.35,cap=1,join=1),27.4,1.2,w=33.2); wb=w.bounds
    isa=fit(word('ISA',4,.62,4.3,1.2,1.4,cap=1,join=1),27.4,wb[3]+1.6,h=4.6)
    return U(at(U(*silk),0,1.1),w,isa),at(U(*gold),0,1.1)
def glider():                                    # a folded delta wing leaving scan lines behind it
    N=(20.5,.8);LW=(3.2,5.6);K=(9.6,8.3);RW=(14.6,15.8);F=(8.2,13.4)
    a=shrink(poly(N,LW,K),.17); b=poly(N,K,(11.9,10.0)); e=shrink(poly(N,(11.9,10.0),RW),.17)
    fold=shrink(poly(N,K,(8.4,13.6),(11.9,10.0)),.17)
    silk=[a,hatch(e,.62,.34,-54),]; gold=[fold]
    silk.append(e.difference(shrink(e,.36)))
    tr=[]
    for i,(y,x0,x1) in enumerate(((6.9,0,4.9),(8.1,2.2,7.6),(9.3,.8,8.0),(10.5,3.4,7.7),(11.7,1.6,7.3),(12.9,4.2,7.0))): tr.append(skew(box(x0+y*.23,y,x1+y*.23,y+.46-.03*i),13))
    silk+= [t.difference(U(a,fold,e).buffer(.35)) for t in tr]
    w=skew(word('GLIDE',9,2.0,7.4,2.0,.95),13); w=fit(w,22.6,1.6,w=38.2); wb=w.bounds
    # speed cuts through the word, thinner towards the top
    cuts=[box(0,wb[1]+(wb[3]-wb[1])*f,70,wb[1]+(wb[3]-wb[1])*f+t) for f,t in((.60,.22),(.72,.3),(.85,.4))]
    isa=skew(word('ISA',4,.85,4.0,.9,.9),13); isa=fit(isa,0,wb[3]+1.3,h=15.8-wb[3]-1.3); ib=isa.bounds; isa=at(isa,wb[2]-1.6-ib[2],0); ib=isa.bounds
    k=(ib[1]+ib[3])/2; bar=skew(U(*[box(26.5+i*1.6,y,70,y+.42) for i,y in enumerate((ib[1]+.1,ib[1]+1.25,ib[1]+2.4))]),13).intersection(box(0,0,ib[0]-1.3,20))
    return U(*silk,w,isa),U(*gold,bar)
def iso_g():                                     # G as a machined block on a gold edge connector
    f=word('G',10.6,2.9,10.6,2.4,0); dx,dy=3.6,-2.9
    ring=list(f.exterior.coords); 
    if Polygon(ring).exterior.is_ccw: ring=ring[::-1]
    top,side=[],[]; body=f
    for (x0,y0),(x1,y1) in zip(ring,ring[1:]):
        q=Polygon([(x0,y0),(x1,y1),(x1+dx,y1+dy),(x0+dx,y0+dy)])
        if q.area<.05: continue
        nx,ny=(y1-y0),-(x1-x0); c=Polygon(ring).contains(Point((x0+x1)/2+nx*.01,(y0+y1)/2+ny*.01)); 
        if c: nx,ny=-nx,-ny
        if nx*dx+ny*dy<=1e-6: continue
        (top if abs(ny)>abs(nx) else side).append((q,ny))
    # painter's order: nearer faces hide those behind; the front face hides all
    allq=[q for q,_ in top+side]; res_t,res_s=[],[]
    def vis(q):
        r=shrink(q.difference(f.buffer(.3,join_style=2)),.15)
        r=r.buffer(-.3,join_style=2).buffer(.3,join_style=2); return U(*[p for p in getattr(r,'geoms',[r]) if p.area>1.2])
    for q,_ in top: res_t.append(vis(q))
    T=U(*[q for q,_ in top])
    for q,_ in side: res_s.append(hatch(vis(q.difference(T.buffer(.02))),.62,.32,0))
    s=U(f,*res_s); g=U(*res_t)
    b=U(s,g).bounds; k=lambda q:at(q,-b[0],.6-b[1]); s,g=k(s),k(g)
    w=fit(word('GLIDE',9,2.4,7.4,1.3,.8),19.2,.9,w=41.4); wb=w.bounds
    isa=fit(word('ISA',4,.95,4.2,.7,.8),19.2,wb[3]+1.3,h=16.4-wb[3]-1.3); ib=isa.bounds
    fing=[]; x=ib[2]+1.6
    while x+1.5<=wb[2]+.01: fing.append(box(x,ib[1],x+1.5,ib[3])); x+=2.27
    d=wb[2]-fing[-1].bounds[2]; fing=[at(q,d*i/(len(fing)-1),0) for i,q in enumerate(fing)]
    return U(s,w,isa),U(g,*fing)
def scan():                                      # one wide wordmark, drawn as if being rasterised line by line
    w=skew(word('GLIDE',9.4,2.35,9.4,2.3,1.0),16); w=fit(w,8.6,.7,w=51.8); a,b,c,d=w.bounds; h=d-b
    lines=[];gold=[];n=11;p=h/n
    for i in range(n):
        t=p*(.80 if i>=3 else .62+.06*i); y=b+p*i; band=box(-5,y,70,y+t); row=w.intersection(band); lines.append(row)
        x0=row.bounds[0]; L=(1.2+6.4*abs(math.sin(i*2.1+.6))); g=box(max(0,x0-.5-L),y+(t-.42)/2,x0-.5,y+(t-.42)/2+.42)
        if i%2==0: gold.append(g)
    y=d+1.15; hh=16.5-y; I=skew(word('ISA',4,.85,4.2,1.0,1.0),16); I=fit(I,0,y,h=hh); ib=I.bounds; I=at(I,c-3.4-ib[2],0); ib=I.bounds
    bar=skew(box(-5,y+hh/2-.25,70,y+hh/2+.25),0).intersection(box(5.0,0,ib[0]-1.2,20))
    tri=[poly((ib[0]-1.2-3.2+0,0),(0,0),(0,1))]
    return U(*lines,I),U(*gold,bar)
C=[('slice','Slice',slice_),('raster-pi','Raster Pi',raster_pi),('glider','Glider',glider),('block-g','Block G',iso_g),('scanline','Scanline',scan)]
def clean(g):
    g=g.buffer(-.1,join_style=2).buffer(.1,join_style=2,mitre_limit=3); ps=[p for p in (g.geoms if hasattr(g,'geoms') else [g]) if p.geom_type=='Polygon' and p.area>.06]; return MultiPolygon(ps)
def path(g): return ''.join('M'+'L'.join(f'{x:.3f} {y:.3f}' for x,y in r.coords[:-1])+'Z' for p in g.geoms for r in [p.exterior,*p.interiors])
def thin(g,w):                                   # area lost when anything narrower than w disappears
    o=g.buffer(-w/2+1e-4).buffer(w/2); return g.difference(o.buffer(.06)).area
def build():
    out={}
    for id,name,f in C:
        s,g=f(); g=clean(g); s=clean(s.difference(g.buffer(.2))); out[id]=(name,s,g)
    return out
if __name__=='__main__':
    for id,(name,s,g) in build().items():
        b=U(s,g).bounds; gap=s.distance(g)
        print(f'{name:10s} size {b[0]:.1f},{b[1]:.1f} to {b[2]:.1f},{b[3]:.1f}  silk under 0.18 mm: {thin(s,.18):.2f} mm2  gold under 0.25: {thin(g,.25):.2f}  silk-gold gap {gap:.2f}')
        for kind,sc,gc in (('board','#f4f3ea','#d9a93f'),):
            open(f'{id}.svg','w').write(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="-0.5 -0.5 {W+1} {H+1}" width="{(W+1)*20}" height="{(H+1)*20}"><path fill="{sc}" fill-rule="evenodd" d="{path(s)}"/><path fill="{gc}" fill-rule="evenodd" d="{path(g)}"/></svg>')
