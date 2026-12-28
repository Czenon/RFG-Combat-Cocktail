import numpy as np, math, cairocffi as cairo, cv2, sys
S=1024
def splat(seed):
    g=np.random.default_rng(seed); surf=cairo.ImageSurface(cairo.FORMAT_ARGB32,S,S); c=cairo.Context(surf); c.set_antialias(cairo.ANTIALIAS_BEST)
    D=[]     # x,y,size,colour 0 dark..1 bright
    cx,cy=g.normal(0,.03,2)
    # the middle: a ragged heap of drops, longer in one direction
    a0=g.uniform(0,math.pi); st=g.uniform(1.1,1.4)
    def turn(p): x,y=p[:,0]*st,p[:,1]/st*1.1; return np.c_[x*math.cos(a0)-y*math.sin(a0),x*math.sin(a0)+y*math.cos(a0)]
    P=turn(g.normal(0,1,(4300,2))*.150); D+= [(x+cx,y+cy,s,1-.75*min(1,math.hypot(x,y)/.36)**1.5) for (x,y),s in zip(P,g.lognormal(-4.75,.42,len(P)))]
    # arms: clouds of drops thrown out in uneven directions
    n=g.integers(6,9); base=g.uniform(0,2*math.pi)
    for i in range(n):
        a=base+(i+g.uniform(-.33,.33))*2*math.pi/n; reach=g.uniform(.58,.95); w=g.uniform(.055,.11); m=int(g.uniform(420,820)); t=g.beta(1.5,1.35,m)*reach
        off=g.normal(0,1,m)*(w*(.75+t/reach*.6)); x=np.cos(a)*t-np.sin(a)*off; y=np.sin(a)*t+np.cos(a)*off
        D+=[(X+cx,Y+cy,s*(1.05-.35*T/reach),.75-.95*T/reach) for X,Y,s,T in zip(x,y,g.lognormal(-5.05,.55,m),t)]
    # fine spray everywhere
    m=2600; a=g.uniform(0,2*math.pi,m); r=np.abs(g.normal(.36,.2,m)); D+=[(math.cos(q)*R+cx,math.sin(q)*R+cy,s,.25-.4*R) for q,R,s in zip(a,r,g.lognormal(-6.0,.4,m))]
    D=[d for d in D if max(abs(d[0]),abs(d[1]))<.965]
    order=np.argsort([d[3]+g.normal(0,.22) for d in D])          # dark ones below, bright on top, mixed
    for i in order:
        x,y,s,b=D[i]; b=min(1,max(0,b+g.normal(0,.17))); r=.33+.37*b; X,Y=(x*.5+.5)*S,(y*.5+.5)*S; L=s*S*.62*g.uniform(.9,1.6); W=L*g.uniform(.42,.75)
        out=math.atan2(y-cy,x-cx); an=out+g.normal(0,.75) if math.hypot(x,y)>.25 else g.uniform(0,2*math.pi)
        c.save(); c.translate(X,Y); c.rotate(an); c.move_to(-L,0); c.curve_to(-L*.35,-W*1.15,L*.45,-W*1.05,L,0); c.curve_to(L*.35,W*1.05,-L*.45,W*1.15,-L,0); c.set_source_rgba(r,.012*b,.012*b,1); c.fill(); c.restore()
    im=np.ndarray((S,S,4),np.uint8,bytes(surf.get_data())).astype(np.float32)/255; a=im[...,3:]; rgb=im[...,:3]/np.maximum(a,1e-4)      # BGR
    # colour goes on under the edges, so no light rim shows
    k=(a[...,0]>.5).astype(np.float32); num=cv2.GaussianBlur(rgb*k[...,None],(0,0),3); den=cv2.GaussianBlur(k,(0,0),3)[...,None]; fill=np.where(den>.002,num/np.maximum(den,.002),np.array([0.,0.,.36],np.float32)); rgb=np.where(a>.5,rgb,fill)
    # height for the bumps
    h=cv2.GaussianBlur(a[...,0]*(.6+.4*rgb[...,2]),(0,0),1.6); nx=-cv2.Sobel(h,cv2.CV_32F,1,0)*.45; ny=-cv2.Sobel(h,cv2.CV_32F,0,1)*.45; nz=np.ones_like(nx); l=np.sqrt(nx*nx+ny*ny+1)
    nrm=np.dstack([nz/l,ny/l,nx/l])*.5+.5
    return np.dstack([rgb,a]).clip(0,1),nrm.clip(0,1)
if __name__=='__main__':
    T=[]
    for i,s in enumerate((3,11,24,42)):
        im,n=splat(s); np.save('/tmp/bl%d.npy'%i,np.dstack([im,n]).astype(np.float32)); T.append(cv2.resize(im[...,:3]*im[...,3:]+(1-im[...,3:]),(600,600),interpolation=cv2.INTER_AREA)); print(i,'covered',im[...,3].mean().round(3))
    cv2.imwrite('/tmp/bl.png',(np.vstack([np.hstack(T[:2]),np.hstack(T[2:])])*255).astype(np.uint8))
