"""Pentium clocks and bytes a triangle for games with and without a z-buffer, from the real GLIDE2X.OVL on an emulated processor. After building it, from the top folder:
python3 tools/speed/dos.py. To compare two drivers, run it in a copy of each."""
import sys,struct,random
sys.path.insert(0,'tools/speed'); import clocks
src=open('driver/dos/tests/test_ovl.py').read().split("\novl = Ovl(")[0].replace("OVL, SO = sys.argv[1:3]","OVL='driver/dos/build/GLIDE2X.OVL'").replace("__file__","'driver/dos/tests/test_ovl.py'")
exec(src)
from unicorn import UC_HOOK_CODE
o=Ovl(OVL,{'GLIDEISA.CFG':bytearray(b'port=320\n')}); tr=[]; on=[0]
o.u.hook_add(UC_HOOK_CODE,lambda u,a,s,d: tr.append(a) if on[0] else None)
g=o; g('grGlideInit'); g('grSstSelect',0); g('grSstWinOpen',0,7,0,0,0,2,1)
g.put(0x40000,bytes(random.Random(1).getrandbits(8) for _ in range(65536)))
t=g.texinfo((2,2,3,10)); g('grTexDownloadMipMap',0,0,3,t); g('grTexSource',0,0,3,t); g('grDepthMask',1)
def V(i,x,y,w,s,tt,c,a): g.put(0x10000+60*i,struct.pack('<15f',x,y,0,*c,65646.54-3938.8/w,a,1/w,s/w,tt/w,1/w,0,0,0))
def mesh(N,cell,edges,col):
    r=random.Random(3); T=0
    for m in range(40):
        ox=r.uniform(50,400); oy=r.uniform(50,300); q=r.uniform(20,40)
        for i in range(N*N):
            c=float(int(r.uniform(90,200))); V(i,ox+i%N*cell+r.uniform(-3,3),oy+i//N*cell+r.uniform(-3,3),q+i%N*.7+i//N,i%N*40.,i//N*40.,(200.,180.,60.) if not col else (c,c,c),float(int(r.uniform(180,250))) if col else 255.)
        p=lambda i:0x10000+60*i
        for j in range(N-1):
            for i in range(N-1):
                a=j*N+i
                if edges and r.random()<.5:           # the same corner with another place in the texture
                    d=bytearray(g.u.mem_read(p(a+1),60)); struct.pack_into('<2f',d,36,r.uniform(0,250)/q,r.uniform(0,250)/q); g.put(p(a+1),bytes(d))
                on[0]=1; g('grDrawTriangle',p(a),p(a+1),p(a+N)); g('grDrawTriangle',p(a+1),p(a+N+1),p(a+N)); on[0]=0; T+=2
    return T
def meas(name,f):
    f(); f(); g('grBufferSwap',1); b=len(g.stream); tr.clear(); T=f(); by=(len(g.stream)-b)/T
    c=clocks.clocks(tr,lambda a:bytes(g.u.mem_read(a,16)))[0]/T
    print('%-44s %5.0f instructions %5.0f clocks %5.1f bytes: %5.0f clocks with the bus at 57 a byte'%(name,len(tr)/T,c,by,c+57*by),flush=True)
for nm,mode,hint,fog in(('depth from 1/w (Quake, GTA)',2,0,0),('z-buffer',1,0,0),('z-buffer and fog (Carmageddon)',1,2,2)):
    g('grDepthBufferMode',mode); g('grHints',0,hint); g('grFogMode',fog)
    for k,(N,ce,e,co) in {'smooth mesh, one colour':(6,16,0,0),'shaded and fogged mesh':(6,16,0,1),'small pieces, corners reused':(3,16,1,1)}.items():
        g('guColorCombineFunction',6 if co else 4); g('guAlphaSource',1 if co else 0); meas(nm+', '+k,lambda:mesh(N,ce,e,co))
def tiles(n=300):
    r=random.Random(4)
    for k in range(n):
        x,y,q,turn=r.uniform(0,580),r.uniform(0,420),r.uniform(3,60),r.randrange(4); c=float(int(r.uniform(60,250)))
        for i in range(4): e=(i^i>>1)^turn; V(i,x+(i in(1,2))*r.uniform(10,40),y+(i>1)*r.uniform(8,30),q+(i>1)*r.uniform(0,4),(e&1)*255.,(e>>1)*255.,(c,c,c),255.)
        p=lambda i:0x10000+60*i
        on[0]=1; g('grDrawTriangle',p(0),p(1),p(2)); g('grDrawTriangle',p(0),p(2),p(3)); on[0]=0
    return 2*n
g('grDepthBufferMode',2); g('grHints',0,0); g('grFogMode',0); g('guColorCombineFunction',6); g('guAlphaSource',0); meas('a whole texture on each pair (Need for Speed)',tiles)
