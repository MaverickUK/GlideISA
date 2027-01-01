"""What a Direct3D triangle costs in ddraw.dll and glide2x.dll. With a file name, also saves what the card got, for tools/compare/streams.c."""
from windows import *
import random
load('glide2x'); dd=load('ddraw')
if os.environ.get('T'):
    tgt={mods['glide2x'][k]:k for k in mods['glide2x'] if 'raw' in k or 'lip' in k or 'Win' in k or 'Swap' in k}
    for a_ in tgt: u.hook_add(UC_HOOK_CODE,lambda uc,a,s,d:print(tgt[a],[hex(x) for x in rd(uc.reg_read(UC_X86_REG_ESP)+4,4)],len(stream)) if a in tgt else 0,None,a_,a_)
P=0x10000; assert call(dd['DirectDrawCreate'],0,P,0)==0; d=rd(P); com(d,20,0x77,0x11); com(d,21,640,480,16)
def desc(flags,caps,w=0,h=0,bb=0,pf=None):
    u.mem_write(P+0x100,bytes(108)); wr(P+0x100,108,flags,h,w,0,bb); wr(P+0x100+104,caps)
    if pf: wr(P+0x100+72,*pf)
desc(0x21,0x2218,bb=1); assert com(d,6,P+0x100,P+4,0)==0; front=rd(P+4); wr(P+8,4); assert com(front,12,P+8,P+12)==0; back=rd(P+12)
desc(0x1007,0x20000,640,480,pf=(32,0x400,0,16,0,0,0,0)); com(d,6,P+0x100,P+16,0); com(back,3,rd(P+16))
G=lambda s:bytes.fromhex(s)
u.mem_write(P+0x200,struct.pack('<IHH8B',0x6AAE1EC1,0x662A,0x11D0,0x88,0x9D,0,0xAA,0,0xBB,0xB7,0x6A)); assert com(d,0,P+0x200,P+20)==0; d3=rd(P+20)
u.mem_write(P+0x210,struct.pack('<IHH8B',0x84E63DE0,0x46AA,0x11CF,0x81,0x6F,0,0,0xC0,0x20,0x15,0x6E)); r=com(d3,8,P+0x210,back,P+24); assert r==0,hex(r); dev=rd(P+24)
com(d3,6,P+28,0); view=rd(P+28); com(dev,6,view); wr(P+0x300,44,0,0,640,480); u.mem_write(P+0x314,struct.pack('<6f',-1,1,2,2,0,1)); com(view,17,P+0x300); com(dev,13,view)
desc(0x1007,0x5000,64,64,pf=(32,0x40,0,16,0xf800,0x7e0,0x1f,0)); com(d,6,P+0x100,P+32,0); tex=rd(P+32); u.mem_write(P+0x220,struct.pack('<IHH8B',0x93281502,0x8CF8,0x11D0,0x89,0xAB,0,0xA0,0xC9,5,0x41,0x29)); assert com(tex,0,P+0x220,P+36)==0; com(rd(P+36),3,dev,P+40)
RS=lambda k,v:com(dev,23,k,v)
RS(1,rd(P+40)); RS(7,1); RS(22,3)
com(dev,10); wr(P+0x400,0,0,640,480); com(view,12,1,P+0x400,2)
B=0x30000
def tlv(i,x,y,w,s,t,c=0xffc8b43c): u.mem_write(B+32*i,struct.pack('<4f2I2f',x,y,1-1/w,1/w,c,0xff000000,s,t))
def grid(ind):
    r=random.Random(3)
    for m in range(12):
        N=6; ox=r.uniform(50,400); oy=r.uniform(50,300)
        for i in range(N*N): tlv(i,ox+i%N*17+r.uniform(-3,3),oy+i//N*15+r.uniform(-3,3),r.uniform(20,40),i%N*.2,i//N*.2)
        ix=[]
        for j in range(N-1):
            for i in range(N-1): a=j*N+i; ix+=[a,a+1,a+N,a+1,a+N+1,a+N]
        u.mem_write(B+0x4000,struct.pack('<%dH'%len(ix),*ix)); r_=com(dev,30,4,3,B,N*N,B+0x4000,len(ix),0); assert r_==0,hex(r_)
def loose():
    r=random.Random(4)
    for m in range(40):
        for q in range(10):
            x,y=r.uniform(50,500),r.uniform(50,400)
            for i in range(3): tlv(q*3+i,x+r.uniform(-40,40),y+r.uniform(-40,40),r.uniform(5,40),r.uniform(0,1),r.uniform(0,1))
        com(dev,29,4,3,B,30,0)
def fans():
    r=random.Random(5)
    for m in range(200):
        x,y=r.uniform(100,500),r.uniform(100,350)
        for i,(a,b) in enumerate([(0,0),(60,0),(80,50),(40,90),(-10,50)]): tlv(i,x+a,y+b,r.uniform(5,40),r.uniform(0,1),r.uniform(0,1))
        com(dev,29,6,3,B,5,0)
def pieces():                                                   # as Carmageddon 2: a mesh in loose triangles, two to a call, half of them flat, a texture set each time
    r=random.Random(7)
    for m in range(200):
        RS(9,1+m%2); RS(1,rd(P+40)); x,y=r.uniform(100,500),r.uniform(100,350); w=[r.uniform(5,40) for _ in range(4)]
        for i,k in enumerate((0,1,2,1,3,2)): tlv(i,x+k%2*25,y+k//2*20,w[k],k%2*.5,k//2*.5,0xff808080+k*0x0a0a0a)
        com(dev,29,4,3,B,6,0)
    RS(9,2)
def lit():
    RS(22,1)
    r=random.Random(6); wr(B+0x5000,*[0x3f800000,0,0,0,0,0x3f800000,0,0,0,0,0x3f800000,0,0,0,0,0x3f800000])
    for k in(1,2,3): com(dev,26,k,B+0x5000)
    for m in range(12):
        N=6
        for i in range(N*N): u.mem_write(B+32*i,struct.pack('<3f3I2f',-.5+i%N*.1+r.uniform(-.01,.01),-.5+i//N*.1+r.uniform(-.01,.01),r.uniform(.1,.9),0,0xffc8b43c,0xff000000,i%N*.2,i//N*.2))
        ix=[]
        for j in range(N-1):
            for i in range(N-1): a=j*N+i; ix+=[a,a+1,a+N,a+1,a+N+1,a+N]
        u.mem_write(B+0x4000,struct.pack('<%dH'%len(ix),*ix)); com(dev,30,4,2,B,N*N,B+0x4000,len(ix),0)
if __name__=='__main__':
    for n,f,t in(('indexed grid',lambda:grid(1),600),('loose',loose,400),('fans of 5',fans,600),('meshes in pieces',pieces,400),('grid, ours to transform',lit,600)):
        f(); com(front,11,0,1); f(); a=measure(f); print(n,a[0]//t,'instructions',a[1]//t,'clocks',{k:v//t for k,v in a[2].items()},round(a[3]/t,1),'bytes')
    com(front,11,0,1)
    if len(sys.argv)>1: open(sys.argv[1],'wb').write(bytes(stream))
