"""The same for OpenGL: opengl32.dll and glide2x.dll."""
from windows import *
import random
load('glide2x'); g=load('opengl32')
def fl(*a): return [float(x) for x in a]
def c(n,*a): return call(g[n],*a)
dc=0x55; c('wglSetPixelFormat',dc,1,0); rc=c('wglCreateContext',dc); assert c('wglMakeCurrent',dc,rc)==1
D=lambda *a:[x for v in a for x in struct.unpack('<2I',struct.pack('<d',v))]
c('glViewport',0,0,640,480); c('glMatrixMode',0x1701); c('glLoadIdentity'); c('glFrustum',*D(-1,1,-.75,.75,1,4096)); c('glMatrixMode',0x1700); c('glLoadIdentity')
T=0x40000; u.mem_write(T,bytes(random.Random(1).getrandbits(8) for _ in range(64*64*3)))
def tex(n):
    c('glBindTexture',0xDE1,n); c('glTexImage2D',0xDE1,0,3,64,64,0,0x1907,0x1401,T); c('glTexParameterf',0xDE1,0x2801,9729.0); c('glTexParameterf',0xDE1,0x2800,9729.0)
tex(1); tex(2); c('glBindTexture',0xDE1,1); c('glEnable',0xDE1); c('glEnable',0xB71); c('glDepthFunc',0x203); c('glDepthMask',1); c('glTexEnvf',0x2300,0x2200,8448.0)
def walls(two):
    def f():
        r=random.Random(5)
        if two: c('glSelectTextureSGIS',0x835F); c('glEnable',0xDE1); c('glBindTexture',0xDE1,2)
        else: c('glSelectTextureSGIS',0x835F); c('glDisable',0xDE1)
        c('glSelectTextureSGIS',0x835E); c('glColor4f',1.0,1.0,1.0,1.0)
        for m in range(150):
            x,y,z=r.uniform(-60,40),r.uniform(-45,30),r.uniform(-90,-70); c('glBegin',9)
            for a,b in((0,0),(10,0),(16,8),(16,16),(8,20),(0,16)):
                if two: c('glMTexCoord2fSGIS',0x835E,a/16,b/16); c('glMTexCoord2fSGIS',0x835F,a/64,b/64)
                else: c('glTexCoord2f',a/16,b/16)
                c('glVertex3f',x+a,y+b,z+a*.2)
            c('glEnd')
    return f
def strips():
    r=random.Random(6); c('glSelectTextureSGIS',0x835F); c('glDisable',0xDE1); c('glSelectTextureSGIS',0x835E); c('glShadeModel',0x1D01)
    for m in range(60):
        x,y,z=r.uniform(-30,20),r.uniform(-25,20),r.uniform(-60,-50); c('glBegin',5+(m&1))
        for i in range(12):
            q=r.uniform(.3,1); c('glColor3f',q,q,q); c('glTexCoord2f',i/12,(i&1)*.5)
            if m&1 and i: import math; c('glVertex3f',x+4*math.cos(i*.5),y+4*math.sin(i*.5),z)
            else: c('glVertex3f',x+i*1.0,y+(i&1)*2.5,z+r.uniform(-1,1))
        c('glEnd')
tot={}
for n,f,t in(('walls, one texture',walls(0),600),('walls, two textures',walls(1),600),('model strips and fans',strips,600)):
    f(); c('wglSwapBuffers',dc); f(); a=measure(f); print(n,a[0]//t,'instructions',a[1]//t,'clocks',{k:v//t for k,v in a[2].items()},round(a[3]/t,1),'bytes')
c('wglSwapBuffers',dc)
if len(sys.argv)>1: open(sys.argv[1],'wb').write(bytes(stream))
