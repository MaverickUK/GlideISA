import subprocess,re,io,cairosvg,numpy as np
from PIL import Image,ImageDraw
from shapely import affinity as A
import backs
B='../../hardware/kicad/GlideISA.kicad_pcb'; S=16; X0,Y0,X1,Y1=28,53.5,185.2,133.9; w,h=int((X1-X0)*S),int((Y1-Y0)*S)
def ras(s): return 255-np.asarray(Image.open(io.BytesIO(cairosvg.svg2png(bytestring=s.encode(),background_color='white'))).convert('L')).astype(int)
def layer(l,m=False):
    subprocess.run(['kicad-cli','pcb','export','svg','-l',l,'--black-and-white','--exclude-drawing-sheet','--page-size-mode','0','-o','l.svg',B],capture_output=True)
    a=ras(re.sub(r'<svg[^>]*>',f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="{X0} {Y0} {X1-X0} {Y1-Y0}">',open('l.svg').read(),count=1,flags=re.S)); return a[:,::-1] if m else a
def mix(im,m,c): m=(m/255.)[...,None]; return im*(1-m)+np.array(c)*m
def side(s):
    m=s=='B'; e=Image.fromarray((layer('Edge.Cuts',m)>90).astype('uint8')*255).convert('RGB'); p=Image.new('RGB',(w+4,h+4)); p.paste(e,(2,2)); ImageDraw.floodfill(p,(0,0),(255,0,0)); a=np.asarray(p)[2:-2,2:-2]; ins=~((a[...,0]==255)&(a[...,1]==0))
    im=np.zeros((h,w,3))+np.array([11,70,42.]); im=mix(im,layer(s+'.Cu',m),(24,100,60)); im=mix(im,layer(s+'.Mask',m),(217,169,63)); return mix(im,layer(s+'.Silkscreen',m),(244,243,234)),ins
def save(im,ins,n): Image.fromarray(np.dstack([im,ins*255.]).clip(0,255).astype('uint8')).resize((w*5//8,h*5//8),Image.LANCZOS).save(n)
if __name__=='__main__':
    im,i=side('F'); save(im,i,'front.png'); im,i=side('B'); save(im,i,'back.png')
    for id,n,f in backs.C:
        g=backs.norm(f()); gx=X1-X0-28-g.bounds[2]/2; gy=22.5-g.bounds[3]/2
        s=f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {X1-X0} {Y1-Y0}"><path transform="translate({gx} {gy})" fill-rule="evenodd" d="{backs.path(g)}"/></svg>'
        save(mix(im,ras(s),(244,243,234)),i,f'cardback-{id}.png')
