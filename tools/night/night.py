from scene import *
def box(a,r):
    for ax in (0,1):
        p=np.pad(a,[(r+1,r) if i==ax else (0,0) for i in range(a.ndim)],'edge').cumsum(ax); n=a.shape[ax]; a=(np.take(p,np.arange(2*r+1,2*r+1+n),ax)-np.take(p,np.arange(0,n),ax))/(2*r+1)
    return a
def blur(a,r): return box(box(box(a,r),r),r)
def prepare(q,c,ss=2):
    far=[round(1/v[2]) for k in c if k[0]=='tri' for v in k[1][1:] if v[2]<.9]; base=max(set(far),key=lambda z:(far.count(z)>len(far)*.15)*z)
    g=draw(q,c,ss); g['base']=base; z=g['z']; z[z!=0]+=base-320; g['z']=np.where((g['what']==0)|(z!=0),z,0); h,w=z.shape; Y,X=np.mgrid[0:h,0:w].astype(np.float32)
    d=(base-g['z'])/base; g['X']=(X-w/2)*d+w/2; g['Y']=(Y-h/2)*d+h/2; g['sx']=X; g['sy']=Y; return g
def night(g,heads=True,town=True,moon=(.050,.072,.145)):
    ss=g['ss']; alb=(g['alb']/255)**2.0; z=g['z']; h,w=z.shape; what=g['what']; X,Y=g['X'],g['Y']; light=np.zeros_like(alb)+np.array(moon,np.float32); glow=np.zeros_like(alb); own=g['num']
    world=what!=3; cars=g['cars']
    if town: light+=np.array((.020,.014,.006),np.float32)
    def shade(p,lamp,mine,reach,x0,x1,y0,y1):          # is anything taller than the lamp between here and there?
        s=(slice(y0,y1),slice(x0,x1)); vis=np.ones((y1-y0,x1-x0),np.float32); N=36
        for i in range(1,N):
            f=i/N; xx=np.clip(p[0]+(g['sx'][s]-p[0])*f,0,w-1).astype(int); yy=np.clip(p[1]+(g['sy'][s]-p[1])*f,0,h-1).astype(int)
            hit=z[yy,xx]>lamp; hit|=(own[yy,xx]>=0)&(own[yy,xx]!=mine)&(own[yy,xx]!=own[s]) if mine is not None else False
            vis-=hit*.34
        return np.clip(vis,0,1)
    if heads:
        for n,c in enumerate(cars):
            f,b=c['front']*ss,c['back']*ss; L=np.linalg.norm(f-b); d=(f-b)/L; side=(c['right']-c['left'])*ss; reach=3.6*L
            for sg in(-.36,.36):
                p=f+side*sg-d*L*.02; a=d*.998+side/np.linalg.norm(side)*np.sign(sg)*.05; a/=np.linalg.norm(a)
                x0,x1=max(0,int(p[0]-reach)),min(w,int(p[0]+reach)); y0,y1=max(0,int(p[1]-reach)),min(h,int(p[1]+reach))
                if x0<x1 and y0<y1:
                    s=(slice(y0,y1),slice(x0,x1)); vx,vy=X[s]-p[0],Y[s]-p[1]; r=np.hypot(vx,vy)+1e-3; co=(vx*a[0]+vy*a[1])/r
                    cone=np.clip((co-.86)/(.985-.86),0,1)**1.5+.30*np.clip((co-.35)/.65,0,1)**2*np.clip(1-r/(1.1*L),0,1); fall=np.clip(1-r/reach,0,1)**1.5/(.35+(r/L)**1.1)*np.clip(r/(.03*L),0,1); I=cone*fall*np.exp(-np.maximum(z[s]-10*g['base']/320,0)/38)*shade(p,14,n,reach,x0,x1,y0,y1)
                    I=np.where(own[s]==n,0,np.where(own[s]>=0,I*.45,I)); light[s]+=(I[...,None]*np.array((3.1,2.6,1.65)))*1.0; glow[s]+=(cone*np.clip(1-r/(1.6*L),0,1)**2*.06*(I>0))[...,None]*np.array((1,.92,.7))
                q=f+side*sg-d*L*.03; r=np.hypot(g['sx']-q[0],g['sy']-q[1])/L; glow+=(1.5*np.exp(-(r/.028)**2)+.22*np.exp(-(r/.12)**2))[...,None]*np.array((1,.95,.8))
                q=b+side*sg+d*L*.02; r=np.hypot(g['sx']-q[0],g['sy']-q[1])/L; glow+=(.95*np.exp(-(r/.026)**2)+.13*np.exp(-(r/.12)**2))[...,None]*np.array((1,.10,.05)); rr=np.hypot(X-q[0],Y-q[1])/L; light+=(.8*np.exp(-(rr/.32)**2)*(z<20))[...,None]*np.array((1,.10,.06))
    if town:
        S=np.linalg.norm(cars[0]['front']-cars[0]['back'])*ss if cars else 80*ss
        for p in g.get('lamps',[]):
            p=np.array(p)*ss; r=np.hypot(X-p[0],Y-p[1])/S; I=1/(1+(r/.62)**2)**1.5*np.clip(1-r/3,0,1); light+=(I*np.exp(-np.maximum(z-70,0)/40)*1.15)[...,None]*np.array((1.25,.78,.34)); glow+=(.9*np.exp(-(r/.035)**2)+.20*np.exp(-(r/.20)**2))[...,None]*np.array((1,.75,.4))
        wall=(z>2)&(z<g['base']*.79)&(what==0); a=alb; blue=(a[...,2]>a[...,0]*1.25)&(a[...,2]>.035)&wall
        for i in np.unique(g['pic'][blue]):
            m=(g['pic']==i)&wall
            if blue[m].mean()>.5: blue[m]=False
        # lit windows: whole panes, by the pane's place in the picture; and what shines by itself
        on=blur(blue.astype(np.float32)[...,None],2)[...,0]; glow+=np.clip(on*1.5-.25,0,1)[...,None]*np.array((.95,.62,.24))*(.35+1.6*a.max(-1,keepdims=True))*.62*blue[...,None]
        sign=np.isin(g['pic'],[g['names'].index(k) for k in g.get('signs',[]) if k in g['names']])&(what!=3); glow+=(alb*1.15)*sign[...,None]
        em=np.where(sign[...,None],alb,0)+np.where(blue[...,None],np.array((.5,.3,.1)),0); light+=blur(em.astype(np.float32),26*ss//2)*2.2
    o=alb*light+glow; b=np.maximum(o-.55,0); o=o+blur(b,5*ss)*.55+blur(b,14*ss)*.45; o=1-np.exp(-o*1.55); o=np.clip(o,0,1)**(1/2.0)*255
    return np.where((what==3)[...,None],g['alb'],o)
def shrink(a,ss): h,w=a.shape[:2]; return a.reshape(h//ss,ss,w//ss,ss,3).mean((1,3))
