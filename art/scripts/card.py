import pcbnew,subprocess,re,io,cairosvg,numpy as np
from PIL import Image
from logos import build,path
b=pcbnew.LoadBoard('../../hardware/kicad/GlideISA.kicad_pcb'); mm=pcbnew.ToMM
for d in list(b.GetDrawings()):
    if not hasattr(d,'GetText') or d.GetLayerName()!='F.Silkscreen': continue
    x,y=mm(d.GetPosition().x),mm(d.GetPosition().y)
    if d.GetText()=='GLIDE ISA': b.Remove(d)
    elif abs(x-32)<.1 and y>66: d.Move(pcbnew.VECTOR2I(0,pcbnew.FromMM(6.6 if y<70 else 4.2)))
b.Save('t.kicad_pcb')
S=16; X0,Y0,X1,Y1=28,53.5,185.2,133.9; w,h=int((X1-X0)*S),int((Y1-Y0)*S)
def layer(l):
    f=l.replace('.','_')+'.svg'; r=subprocess.run(['kicad-cli','pcb','export','svg','-l',l,'--black-and-white','--exclude-drawing-sheet','--page-size-mode','0','-o',f,'t.kicad_pcb'],capture_output=True,text=True)
    s=open(f).read(); s=re.sub(r'<svg[^>]*>',f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="{X0} {Y0} {X1-X0} {Y1-Y0}">',s,1,re.S)
    im=Image.open(io.BytesIO(cairosvg.svg2png(bytestring=s.encode(),background_color='white'))).convert('L'); return 255-np.asarray(im).astype(int)
cu,mask,silk=[layer(l) for l in('F.Cu','F.Mask','F.Silkscreen')]
edge=layer('Edge.Cuts')
from PIL import ImageDraw
e=Image.fromarray((edge>90).astype('uint8')*255).convert('RGB'); 
pad=Image.new('RGB',(w+4,h+4)); pad.paste(e,(2,2)); ImageDraw.floodfill(pad,(0,0),(255,0,0)); a=np.asarray(pad)[2:-2,2:-2]
inside=~((a[...,0]==255)&(a[...,1]==0))
def mix(im,m,c): m=(m/255.)[...,None]; return im*(1-m)+np.array(c)*m
base=np.zeros((h,w,3))+np.array([11,70,42.]); base=mix(base,cu,(24,100,60)); base=mix(base,mask,(217,169,63)); base=mix(base,silk,(240,239,230))
for id,(n,s,g) in build().items():
    im=base
    for q,c in((g,(217,169,63)),(s,(244,243,234))):
        svg=f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="{X0} {Y0} {X1-X0} {Y1-Y0}"><path transform="translate(31.2 55.6)" fill-rule="evenodd" d="{path(q)}"/></svg>'
        m=np.asarray(Image.open(io.BytesIO(cairosvg.svg2png(bytestring=svg.encode(),background_color='white'))).convert('L')).astype(int); im=mix(im,255-m,c)
    o=np.dstack([im,inside*255.]).clip(0,255).astype('uint8'); Image.fromarray(o).resize((w*5//8,h*5//8),Image.LANCZOS).save(f'card-{id}.png')
print(w*5//8,h*5//8)
