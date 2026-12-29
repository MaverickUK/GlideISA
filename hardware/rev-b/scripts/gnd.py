# Ground stitching shared by place.py (before routing) and finish.py (after it)
import math,pcbnew
from pcbnew import FromMM as F, ToMM as M, VECTOR2I
def setup(b_):
    global b,FN,gnd,ZN,tr,pads,edge,OL,SEG,vias
    b=b_; FN={p.m_Uuid.AsString():f.GetReference() for f in list(b.GetFootprints()) for p in f.Pads()}
    gnd=b.FindNet('GND'); ZN=[b.GetArea(i) for i in range(b.GetAreaCount())]
    tr=list(b.GetTracks()); pads=[p for f in list(b.GetFootprints()) for p in f.Pads()]
    edge=pcbnew.SHAPE_POLY_SET(); b.GetBoardPolygonOutlines(edge)
    OL=edge.Outline(0); SEG=[pcbnew.SEG(OL.CPoint(i),OL.CPoint((i+1)%OL.PointCount())) for i in range(OL.PointCount())]
    vias=[t for t in tr if t.GetClass()=='PCB_VIA']
def free(x,y,r=.3,c=.2):
    p=VECTOR2I(F(x),F(y))
    if not edge.Contains(p) or min(SEG[i].Distance(p) for i in range(len(SEG)))<F(r+.35): return False
    s=pcbnew.SHAPE_CIRCLE(p,F(r))
    for q in pads:
        bb=q.GetBoundingBox(); 
        if abs(bb.GetCenter().x-p.x)>bb.GetWidth()/2+F(1) or abs(bb.GetCenter().y-p.y)>bb.GetHeight()/2+F(1): continue
        if q.GetEffectivePolygon().Collide(p,F(r+c)): return False
    for t in tr:
        if t.GetNetCode()==gnd.GetNetCode() and t.GetClass()!='PCB_VIA': continue
        if t.GetEffectiveShape().Collide(p,F(r+c)): return False
    for z in ZN:
        if z.GetIsRuleArea() and (z.GetDoNotAllowVias() or z.GetDoNotAllowTracks()) and (z.Outline().Contains(p) or z.Outline().Collide(p,F(r+.05))): return False
        if not z.GetIsRuleArea() and z.GetNetCode()!=gnd.GetNetCode() and z.Outline().Area()<5e14 and z.Outline().Collide(p,F(r+c)): return False
    return True
def add(x,y,d=.6,h=.3):
    v=pcbnew.PCB_VIA(b); v.SetPosition(VECTOR2I(F(x),F(y))); v.SetWidth(F(d)); v.SetDrill(F(h)); v.SetNet(gnd); b.Add(v); tr.append(v); vias.append(v)
def track(a,x,y,layer,w=.25):
    t=pcbnew.PCB_TRACK(b); t.SetStart(a); t.SetEnd(VECTOR2I(F(x),F(y))); t.SetWidth(F(w)); t.SetLayer(layer); t.SetNet(gnd); b.Add(t); tr.append(t)
def clear(a,x,y,w=.25,c=.16):
    q=VECTOR2I(F(x),F(y)); seg=pcbnew.SHAPE_SEGMENT(a,q,F(w))
    for t in tr:
        if t.GetNetCode()!=gnd.GetNetCode() and (t.GetClass()=='PCB_VIA' or t.GetLayer()==0) and t.GetEffectiveShape().Collide(seg,F(c)): return False
    for p in pads:
        if p.GetNetCode()!=gnd.GetNetCode() and p.IsOnLayer(0) and p.GetEffectivePolygon().Collide(seg,F(c)): return False
    return True
def by_pads(only=None,skip=('J1',)):
    n=0; miss=[]
    for p in pads:
        if p.GetNetCode()!=gnd.GetNetCode() or p.GetAttribute()!=pcbnew.PAD_ATTRIB_SMD or not p.IsOnLayer(0): continue
        f=FN[p.m_Uuid.AsString()]
        if f in skip or (only and f not in only): continue
        a=p.GetPosition(); x0,y0=M(a.x),M(a.y); ok=any(math.hypot(M(v.GetPosition().x)-x0,M(v.GetPosition().y)-y0)<1.3 and v.GetNetCode()==gnd.GetNetCode() for v in vias)
        if ok: continue
        for d,c in((.6,.2),(.5,.155)):      # full-size via first, then a smaller one
            for r in [.7+.1*i for i in range(16)]:
                for k in range(24):
                    x,y=x0+r*math.cos(k*math.pi/12),y0+r*math.sin(k*math.pi/12)
                    if free(x,y,d/2,c) and clear(a,x,y): add(x,y,d); track(a,x,y,0); n+=1; ok=True; break
                if ok: break
            if ok: break
        if not ok: miss.append(f+'.'+p.GetNumber())
    return n,miss
