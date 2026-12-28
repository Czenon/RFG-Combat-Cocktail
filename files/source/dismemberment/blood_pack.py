import numpy as np, struct, io, cv2
from PIL import Image
def enc(im,fmt):
    b=io.BytesIO(); Image.fromarray(im).save(b,'DDS',pixel_format=fmt); return b.getvalue()[128:]
def write(path,im,fmt,mask=False):       # im float RGBA
    lv=[]; S=im.shape[0]; cov=(im[...,3]>.5).mean(); cur=im.copy(); s=S; k=1
    pre=im.copy(); pre[...,:3]*=pre[...,3:]
    while True:
        if s==S: q=im
        else:
            p=cv2.resize(pre,(s,s),interpolation=cv2.INTER_AREA); c=cv2.resize(im[...,:3],(s,s),interpolation=cv2.INTER_AREA); a=p[...,3:]; w=np.minimum(1,a/.05); q=np.dstack([p[...,:3]/np.maximum(a,1e-3)*w+c*(1-w),a]) if fmt=='DXT5' else cv2.resize(im,(s,s),interpolation=cv2.INTER_AREA)
        if fmt=='DXT5': q=q.copy(); q[...,:3]*=np.clip(q[...,3:]*2,0,1); q[...,:3][q[...,3]<.02]=0      # light from muzzle flashes ignores transparency: no colour where there is no blood
        q8=(q.clip(0,1)*255+.5).astype(np.uint8)
        if s<4: q8=cv2.resize(q8,(4,4),interpolation=cv2.INTER_NEAREST)
        lv.append(enc(q8,fmt))
        if s==1: break
        s//=2
    n=len(lv); bs=16 if fmt=='DXT5' else 8
    for i,l in enumerate(lv): assert len(l)==max(1,(S>>i)//4)**2*bs,(i,len(l))
    hd=b'DDS '+struct.pack('<7I',124,0xA1007,S,S,len(lv[0]),0,n)+b'\0'*44+struct.pack('<2I4s5I',32,4,fmt.encode(),0,0,0,0,0)+struct.pack('<5I',0x401008,0,0,0,0); assert len(hd)==128
    open(path,'wb').write(hd+b''.join(lv)); return n
import os; O='/mnt/user-data/outputs/mod_work/dismemberment/blood'; os.makedirs(O,exist_ok=True); T=[]
for i in range(4):
    z=np.load('/tmp/bl%d.npy'%i); rgb=z[...,[2,1,0]]; lo=82/255; rgb[...,0]=np.where(rgb[...,0]>lo,lo+(rgb[...,0]-lo)*.55,rgb[...,0]);      # the middle only a little brighter than the edges
    a=z[...,3]; nr=z[...,[6,5,4]]
    write(f'{O}/blood{i+1}.dds',np.dstack([rgb,a]).astype(np.float32),'DXT5'); n512=cv2.resize(nr,(512,512),interpolation=cv2.INTER_AREA); write(f'{O}/blood{i+1}_n.dds',np.dstack([n512,np.ones((512,512),np.float32)]),'DXT1')
    q=np.asarray(Image.open(f'{O}/blood{i+1}.dds').convert('RGBA')).astype(np.float32)/255; bg=np.array([.62,.45,.33]); T.append(cv2.resize((q[...,:3]*q[...,3:]+bg*(1-q[...,3:])).astype(np.float32),(500,500),interpolation=cv2.INTER_AREA))
T.append(cv2.resize(np.asarray(Image.open(f'{O}/blood1_n.dds').convert('RGB')).astype(np.float32)/255,(500,500)))
cv2.imwrite('/tmp/bl2.png',(np.hstack(T)[...,::-1]*255).astype(np.uint8))
