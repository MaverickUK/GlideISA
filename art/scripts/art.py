# Turns shapely artwork (mm, y down) into a board-only KiCad footprint. Back artwork is mirrored so it reads from the back.
import pcbnew
from pcbnew import FromMM as M,VECTOR2I as V
from shapely.geometry import box
from shapely import affinity as A
def flat(g):                                     # KiCad polygons have no holes: cut through each one, overlapping by 0.01 mm
    out=[]
    for p in getattr(g,'geoms',[g]):
        if p.geom_type!='Polygon' or p.area<1e-4: continue
        if not p.interiors: out.append(p); continue
        x=p.interiors[0].centroid.x; a,b,c,d=p.bounds
        out+=flat(p.intersection(box(a-1,b-1,x+.03,d+1)))+flat(p.intersection(box(x-.03,b-1,c+1,d+1)))
    return out
def footprint(b,name,ref,layers,x,y,back=False):
    f=pcbnew.FOOTPRINT(b); f.SetFPID(pcbnew.LIB_ID('GlideISA',name)); f.SetReference(ref); f.SetValue(name)
    f.Reference().SetVisible(False); f.Value().SetVisible(False)
    f.SetAttributes(pcbnew.FP_BOARD_ONLY|pcbnew.FP_EXCLUDE_FROM_POS_FILES|pcbnew.FP_EXCLUDE_FROM_BOM)
    for l,g in layers:
        for p in flat(g):
            s=pcbnew.FP_SHAPE(f); s.SetShape(pcbnew.SHAPE_T_POLY); s.SetLayer(l); s.SetFilled(True); s.SetWidth(0)
            c=pcbnew.VECTOR_VECTOR2I([V(M(-u if back else u),M(v)) for u,v in list(p.exterior.coords)[:-1]]); s.SetPolyPoints(c); s.SetLocalCoord(); f.Add(s)
    b.Add(f); f.SetPosition(V(M(x),M(y))); 
    return f
