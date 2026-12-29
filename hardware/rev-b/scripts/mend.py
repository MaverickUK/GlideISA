# Joins what the autorouter left open. A* on a 0.1 mm grid, two layers. It may cross other nets' movable tracks at a price;
# those are then lifted and routed again. Locked tracks, pads, holes, keepouts and the board edge are never crossed.
import os,sys,heapq,collections,numpy as np,pcbnew
from PIL import Image,ImageDraw
from pcbnew import FromMM as F, ToMM as M, VECTOR2I
src,dst=sys.argv[1:3]; b=pcbnew.LoadBoard(src); G=.1; CL=.15; X0,Y0=28,53.4; W,H=int(157.3/G),int(80.4/G); LY=(0,31)
WID={'+3V3':.25,'/+1V2':.25,'+5V':.6,'/CONV_LX':.3,'/VGA_5V':.25}; VR,VD=.25,.3
FP=list(b.GetFootprints()); PADS=[p for f in FP for p in f.Pads()]; T=list(b.GetTracks())
edge=pcbnew.SHAPE_POLY_SET(); b.GetBoardPolygonOutlines(edge); KO=[z for z in [b.GetArea(i) for i in range(b.GetAreaCount())] if z.GetIsRuleArea() and z.GetDoNotAllowTracks()]
import math
def disc(s,p,r):
    s.NewOutline()
    for i in range(24): s.Append(int(p.x+r*1.006*math.cos(i*math.pi/12)),int(p.y+r*1.006*math.sin(i*math.pi/12)))
def cap(s,p,q,r):
    a=math.atan2(q.y-p.y,q.x-p.x); s.NewOutline(); r*=1.006
    for c,b0 in((q,a-math.pi/2),(p,a+math.pi/2)):
        for i in range(13): s.Append(int(c.x+r*math.cos(b0+i*math.pi/12)),int(c.y+r*math.sin(b0+i*math.pi/12)))
class Pour:      # one piece of the ground pour
    def __init__(s,l,q): s.l,s.q=l,q
    def GetClass(s): return 'POUR'
    def GetLayer(s): return s.l
    def GetBoundingBox(s): bb=s.q.BBox(); return pcbnew.BOX2I(bb.GetPosition(),bb.GetSize())
def poly(it,l,c):
    if it.GetClass()=='POUR': return it.q
    s=pcbnew.SHAPE_POLY_SET(); 
    if it.GetClass()=='PAD': it.TransformShapeToPolygon(s,l,F(c),F(.005))
    elif it.GetClass()=='PCB_VIA': disc(s,it.GetPosition(),it.GetWidth()/2+F(c))
    else: cap(s,it.GetStart(),it.GetEnd(),it.GetWidth()/2+F(c))
    return s
def draw(d,s,v):
    for i in range(s.OutlineCount()):
        o=s.Outline(i); d.polygon([((M(o.CPoint(k).x)-X0)/G,(M(o.CPoint(k).y)-Y0)/G) for k in range(o.PointCount())],fill=v,outline=v)
def fill(a,s):      # exact: every grid point inside a convex outline
    for i in range(s.OutlineCount()):
        o=s.Outline(i); n=o.PointCount(); p=np.array([((M(o.CPoint(k).x)-X0)/G,(M(o.CPoint(k).y)-Y0)/G) for k in range(n)])
        x0,y0=np.maximum(np.floor(p.min(0)),0).astype(int); x1,y1=np.minimum(np.ceil(p.max(0)),(W-1,H-1)).astype(int)
        if x1<x0 or y1<y0: continue
        X,Y=np.meshgrid(np.arange(x0,x1+1),np.arange(y0,y1+1)); q=np.roll(p,-1,0); pos=np.ones(X.shape,bool); neg=pos.copy()
        for (ax,ay),(bx,by) in zip(p,q):
            c=(bx-ax)*(Y-ay)-(by-ay)*(X-ax); pos&=c>=-1e-9; neg&=c<=1e-9
        a[y0:y1+1,x0:x1+1]|=pos|neg
def on(t,l): return t.GetClass()=='PCB_VIA' or t.GetLayer()==l
def hole(p): return M(max(p.GetDrillSizeX(),p.GetDrillSizeY()))
def masks(net,r):
    """per layer: hard (never), soft (cost)"""
    out=[]
    for l in LY:
        h=Image.new('L',(W,H),1); d=ImageDraw.Draw(h); e=pcbnew.SHAPE_POLY_SET(edge); e.Inflate(-F(.32+r),16); draw(d,e,0)
        s=Image.new('L',(W,H),0); ds=ImageDraw.Draw(s)
        for z in KO: draw(d,(lambda q:(q.Inflate(F(r+.05),16),q)[1])(pcbnew.SHAPE_POLY_SET(z.Outline())),1)
        d.rectangle([0,(126.2-Y0)/G,W,H],fill=1)
        h=np.array(h)
        for p in PADS:      # a gold finger may be reached down its own column
            if p.GetNetname()==net and p.IsOnLayer(l) and M(p.GetPosition().y)>126: x=int((M(p.GetPosition().x)-X0)/G); h[int((126-Y0)/G):int((130-Y0)/G),x-3:x+4]=0
        A1=np.zeros((H,W),bool); A2=A1.copy()
        for p in PADS:
            if p.GetNetname()==net and p.GetNetname(): continue
            if p.IsOnLayer(l): fill(A1,poly(p,l,r+CL+.005))
            if p.GetDrillSizeX():
                q=p.GetPosition(); R=hole(p)/2+r+.21; cx,cy=(M(q.x)-X0)/G,(M(q.y)-Y0)/G; d.ellipse([cx-R/G,cy-R/G,cx+R/G,cy+R/G],fill=1)
        for t in T:
            if t.GetNetname()==net or not on(t,l): continue
            fill(A1 if t.IsLocked() else A2,poly(t,l,r+CL+.005))
        out.append((np.array(h).astype(bool)|A1,A2))
    return out
def comps(net):
    I=[p for p in PADS if p.GetNetname()==net]+[t for t in T if t.GetNetname()==net]; par=list(range(len(I)))
    def root(i):
        while par[i]!=i:i=par[i]
        return i
    S=[]
    if net=='GND': I+=FILL; par=list(range(len(I)))
    for it in I: S.append({l:poly(it,l,0) for l in LY if (it.IsOnLayer(l) if it.GetClass()=='PAD' else on(it,l))})
    for i in range(len(I)):
        for j in range(i):
            if I[i].GetClass()=='POUR' and I[j].GetClass()=='PCB_VIA':
                if root(i)!=root(j) and I[i].q.Outline(0).BBox().Contains(I[j].GetPosition()) and I[i].q.Contains(I[j].GetPosition()): par[root(i)]=root(j)
                continue
            if I[i].GetClass()=='POUR' and I[j].GetClass()=='POUR': continue
            if root(i)!=root(j) and I[i].GetBoundingBox().Intersects(I[j].GetBoundingBox()) and any(l in S[j] and S[i][l].Collide(S[j][l],0) for l in S[i]): par[root(i)]=root(j)
    c=collections.defaultdict(list)
    for i in range(len(I)): c[root(i)].append((I[i],S[i]))
    return [v for v in c.values() if any(i.GetClass()=='PAD' for i,_ in v)] , [v for v in c.values() if not any(i.GetClass()=='PAD' for i,_ in v)]
hist=np.zeros((2,H,W),np.float32)
def path(net,A,B,r):
    trk=masks(net,r); via=masks(net,VR); s=[np.zeros((H,W),bool) for _ in LY]; t=[np.zeros((H,W),bool) for _ in LY]
    def cells(m,it,sh):      # only grid points really inside the copper
        bb=sh.BBox(); x0,x1=int((M(bb.GetLeft())-X0)/G),int((M(bb.GetRight())-X0)/G)+1; y0,y1=int((M(bb.GetTop())-Y0)/G),int((M(bb.GetBottom())-Y0)/G)+1
        for y in range(max(0,y0),min(H,y1+1)):
            for x in range(max(0,x0),min(W,x1+1)):
                if not m[y,x] and sh.Contains(VECTOR2I(F(X0+x*G),F(Y0+y*G))): m[y,x]=True
    for m,cs in((s,[A]),(t,B)):
        for c in cs:
            for it,sh in c:
                for k,l in enumerate(LY):
                    if l in sh: cells(m[k],it,sh[l])
    hard=[trk[k][0] for k in(0,1)]; K=400 if net=='GND' else 12; cost=[1+K*trk[k][1].astype(np.float32)+hist[k] for k in(0,1)]
    vh=via[0][0]|via[1][0]; vc=12+2*K*(via[0][1].astype(np.float32)+via[1][1])
    ys,xs=np.nonzero(t[0]|t[1]); box=(xs.min(),xs.max(),ys.min(),ys.max())
    def hh(x,y):
        dx=max(box[0]-x,0,x-box[1]); dy=max(box[2]-y,0,y-box[3]); return max(dx,dy)+.414*min(dx,dy)
    dist={}; prev={}; q=[]
    for k in(0,1):
        for y,x in zip(*np.nonzero(s[k])):
            if not hard[k][y,x]: dist[k,y,x]=0; heapq.heappush(q,(hh(x,y),0,k,y,x))
    n=0
    while q:
        f,g,k,y,x=heapq.heappop(q)
        if g>dist.get((k,y,x),9e9): continue
        if t[k][y,x]:
            P=[(k,y,x)]
            while P[-1] in prev:P.append(prev[P[-1]])
            return P[::-1]
        n+=1
        if n>4000000: return None
        for dy in(-1,0,1):
            for dx in(-1,0,1):
                if not(dx or dy): continue
                u,v=y+dy,x+dx
                if not(0<=u<H and 0<=v<W) or hard[k][u,v]: continue
                ng=g+(1.414 if dx and dy else 1)*float(cost[k][u,v])
                if ng<dist.get((k,u,v),9e9): dist[k,u,v]=ng; prev[k,u,v]=(k,y,x); heapq.heappush(q,(ng+hh(v,u),ng,k,u,v))
        if not vh[y,x]:
            ng=g+float(vc[y,x]); o=1-k
            if not hard[o][y,x] and ng<dist.get((o,y,x),9e9): dist[o,y,x]=ng; prev[o,y,x]=(k,y,x); heapq.heappush(q,(ng+hh(x,y),ng,o,y,x))
    return None
def lay(net,P,w):
    N=b.FindNet(net); pt=lambda y,x: VECTOR2I(F(float(round(X0+x*G,3))),F(float(round(Y0+y*G,3)))); new=[]
    i=0
    while i<len(P)-1:
        a,c=P[i],P[i+1]
        if a[0]!=c[0]:
            v=pcbnew.PCB_VIA(b); v.SetPosition(pt(a[1],a[2])); v.SetWidth(F(2*VR)); v.SetDrill(F(VD)); v.SetNet(N); new.append(v); i+=1; continue
        d=(c[1]-a[1],c[2]-a[2]); j=i+1
        while j<len(P)-1 and P[j+1][0]==a[0] and (P[j+1][1]-P[j][1],P[j+1][2]-P[j][2])==d: j+=1
        t=pcbnew.PCB_TRACK(b); t.SetStart(pt(a[1],a[2])); t.SetEnd(pt(P[j][1],P[j][2])); t.SetWidth(F(w)); t.SetLayer(LY[a[0]]); t.SetNet(N); new.append(t); i=j
    hit=[]
    for t in T:
        if t.GetNetname()==net or t.IsLocked(): continue
        bt=t.GetBoundingBox(); bt.Inflate(F(CL+.05))
        for n in new:
            if bt.Intersects(n.GetBoundingBox()) and any(on(t,l) and on(n,l) and poly(n,l,CL).Collide(poly(t,l,0),0) for l in LY): hit.append(t); break
    names=set()
    for t in hit: names.add(t.GetNetname()); T.remove(t); b.Delete(t)
    for n in new: b.Add(n); T.append(n)
    for k,y,x in P: hist[k][max(0,y-2):y+3,max(0,x-2):x+3]+=1.5
    return names
def prune(net):
    # lift loose ends left behind by a lifted track
    while True:
        gone=False
        for t in [t for t in T if t.GetNetname()==net and not t.IsLocked()]:
            others=[o for o in T+PADS if o is not t and o.GetNetname()==net]
            if t.GetClass()=='PCB_VIA': n=sum(any(o.HitTest(t.GetPosition()) and (o.IsOnLayer(l) if o.GetClass()=='PAD' else on(o,l)) for o in others) for l in LY); loose=n<2
            else: loose=any(not any(o.HitTest(e) and (o.IsOnLayer(t.GetLayer()) if o.GetClass()=='PAD' else on(o,t.GetLayer())) for o in others) for e in(t.GetStart(),t.GetEnd()))
            if loose: T.remove(t); b.Delete(t); gone=True; break
        if not gone: return
FILL=[]; GND=sys.argv[3:]==['ground']; WID['GND']=.25
def pours():
    FILL.clear(); pcbnew.ZONE_FILLER(b).Fill(b.Zones())
    for z in [b.GetArea(i) for i in range(b.GetAreaCount())]:
        if not z.GetIsRuleArea() and z.GetNetname()=='GND':
            for l in LY:
                if z.IsOnLayer(l):
                    q=z.GetFilledPolysList(l)
                    for i in range(q.OutlineCount()): FILL.append(Pour(l,pcbnew.SHAPE_POLY_SET(q.Outline(i))))
def strays():      # ground vias and scraps of pour that reach no pad: take the vias out, the scraps then vanish
    k=0
    for c in comps('GND')[1]:
        for it,_ in c:
            if it.GetClass()!='POUR': T.remove(it); b.Delete(it); k+=1
    return k
nets=sorted({p.GetNetname() for p in PADS}-{'','GND'})
if GND: pours(); print('stray ground vias removed',strays()); pours(); nets.append('GND')
todo=[n for n in nets if not n.startswith('unconnected') and len(comps(n)[0])>1]
print('open nets',todo,flush=True); rounds=0
while todo and rounds<120:
    n=todo.pop(0); rounds+=1
    if n!='GND': prune(n)
    for tries in range(3 if n=='GND' else 8):
        c,_=comps(n)
        if len(c)<2: break
        c.sort(key=len); c=[[x for x in g if x[0].GetClass()!='POUR'] for g in c]; base=.15 if n not in WID and not n.split('_')[-1] in('R','G','B') else WID.get(n,.25); P=None
        if n=='GND':      # ground: join every loose piece to the main one in a single pass
            print('loose ground pieces with pads',len(c)-1,flush=True); touched=set()
            for g in c[:-1]:
                for w in(.3,.2,.15):
                    P=path(n,g,c[-1:],w/2)
                    if P: break
                nm=[f.GetReference()+'.'+p.GetNumber() for f in FP for p in f.Pads() if any(p.m_Uuid.AsString()==i.m_Uuid.AsString() for i,_ in g)]
                if not P: print('  NO WAY',nm); continue
                hit=lay(n,P,w); touched|=hit; print('  ',nm,len(P),'moved',sorted(hit),flush=True)
            for h in touched:
                if h not in todo: todo.append(h)
            pours(); continue
        for w in sorted({base,.2 if base>.2 else base,.15},reverse=True):
            P=path(n,c[0],c[1:],w/2)
            if P: break
        if not P: print(rounds,n,'NO WAY',flush=True); break
        hit=lay(n,P,w); print(rounds,n,f'w{w}',len(P),'moved',sorted(hit),flush=True)
        for h in hit:
            if h not in todo: todo.append(h)
if GND: pours(); print('stray ground vias removed',strays()); pours()
print('left open',[n for n in nets if not n.startswith('unconnected') and len(comps(n)[0])>1],flush=True); b.Save(dst); os._exit(0)
