import sys,pcbnew; sys.path.insert(0,'.')
from shapely.geometry import Point
from logos import build; from art import *
mm=pcbnew.ToMM; b=pcbnew.LoadBoard('pre_logo.kicad_pcb'); LX,LY=31.2,55.6
n,s,g=build()['slice']
for d in list(b.GetDrawings()):
    if not hasattr(d,'GetText') or d.GetLayer()!=pcbnew.F_SilkS: continue
    x,y=mm(d.GetPosition().x),mm(d.GetPosition().y)
    if d.GetText()=='GLIDE ISA': b.Delete(d)
    elif abs(x-32)<.1 and y>66: d.Move(V(0,M(6.6 if y<70 else 4.2)))
for d in b.GetDrawings():
    if hasattr(d,'GetText') and d.GetText().startswith('JLCJLC'): d.SetPosition(V(M(56),M(98)))
rm=[t for t in b.GetTracks() if t.GetClass()=='PCB_VIA' and t.GetNetname()=='GND' and Point(mm(t.GetPosition().x)-LX,mm(t.GetPosition().y)-LY).buffer(.45).intersects(s.union(g))]
print('stitching vias removed under the logo',len(rm))
for t in rm: b.Delete(t)
footprint(b,'LOGO_GlideISA_Slice','LOGO1',[(pcbnew.F_SilkS,s),(pcbnew.F_Mask,g)],LX,LY)
pcbnew.FootprintSave('GlideISA/GlideISA.pretty',b.FindFootprintByReference('LOGO1'))
t=pcbnew.PCB_TEXT(b); t.SetText('Nostalgia by Peter Bridger'); t.SetLayer(pcbnew.B_SilkS); t.SetTextSize(V(M(1.2),M(1.2))); t.SetTextThickness(M(.18)); t.SetMirrored(True)
t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_CENTER); t.SetPosition(V(M(183.4),M(87.5))); t.SetTextAngle(pcbnew.EDA_ANGLE(270,pcbnew.DEGREES_T)); b.Add(t)
import backs
art=backs.norm(backs.bench()); w,h=art.bounds[2:]; vias=[(mm(t.GetPosition().x),mm(t.GetPosition().y)) for t in b.GetTracks() if t.GetClass()=='PCB_VIA']
def hits(cx,cy): return [(x,y) for x,y in vias if Point(cx-x+w/2,y-cy+h/2).buffer(.3).intersects(art)]
best=min(((len(hits(56+i*.25,76+j*.25)),abs(i)+abs(j),56+i*.25,76+j*.25) for i in range(-9,10) for j in range(-9,10)))
cx,cy=best[2:]; print('graphic centre',cx,cy,'holes touching the artwork',best[0],'(centred would be',len(hits(56,76)),')')
footprint(b,'EGG_FrameRateTest','EGG1',[(pcbnew.B_SilkS,A.translate(art,-w/2,-h/2))],cx,cy,back=True)
pcbnew.FootprintSave('GlideISA/GlideISA.pretty',b.FindFootprintByReference('EGG1'))
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
# every gold shape must sit on solid ground copper
z=pcbnew.SHAPE_POLY_SET()
for q in b.Zones():
    if not q.GetIsRuleArea() and q.GetNetname()=='GND' and q.IsOnLayer(pcbnew.F_Cu): z.Append(q.GetFilledPolysList(pcbnew.F_Cu))
miss=sum(not z.Contains(V(M(x+LX),M(y+LY))) for p in g.buffer(.15).geoms for x,y in p.exterior.coords); print('gold corners off the ground copper',miss)
pcbnew.SaveBoard('GlideISA/GlideISA.kicad_pcb',b)
