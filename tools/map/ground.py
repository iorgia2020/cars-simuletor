"""Bare-earth terrain from the surface model: in built-up areas the low envelope between buildings is the street level; the rest is building height."""
import numpy as np,time
from scipy.ndimage import gaussian_filter as G,percentile_filter,maximum_filter
from concurrent.futures import ThreadPoolExecutor
from common import *
t=time.time(); D=np.load('../bake_dem.npy',mmap_mode='r'); K=np.load('../bake_cls.npy',mmap_mode='r'); mask=np.load('../mask.npy'); H,W=D.shape; out=np.lib.format.open_memmap('../bake_ground.npy','w+','f4',(H,W)); hb=np.lib.format.open_memmap('../bake_bh.npy','w+','f4',(H,W)); P=24
def block(a):
    j0,i0=a; j1=min(j0+512,H); i1=min(i0+512,W); y0=max(0,j0-P); y1=min(H,j1+P); x0=max(0,i0-P); x1=min(W,i1+P); d=np.asarray(D[y0:y1,x0:x1]).copy(); b=np.zeros(d.shape,'f4')
    for tj in range(y0//64,min(NJ,(y1-1)//64+1)):
        for ti in range(x0//64,min(NI,(x1-1)//64+1)):
            if mask[tj,ti]==0: continue
            k=np.asarray(K[tj,ti]); f=np.isin(k,(11,12)).reshape(64,2,64,2).mean((1,3)); a0=max(y0,tj*64); a1=min(y1,tj*64+64); b0=max(x0,ti*64); b1=min(x1,ti*64+64)
            if a1>a0 and b1>b0: b[a0-y0:a1-y0,b0-x0:b1-x0]=f[a0-tj*64:a1-tj*64,b0-ti*64:b1-ti*64]
    s=(slice(j0-y0,j1-y0),slice(i0-x0,i1-x0))
    if b.max()>0:
        g=G(d,4); r=d-g; low=G(percentile_filter(r,18,size=9),2.2); gy,gx=np.gradient(G(d,2.0),32.); sl=np.hypot(gx,gy); flat=1-np.clip((G(sl,1.5)-.07)/.13,0,1); corr=np.clip(d-(g+low),0,22)*flat; bm=np.clip(G(maximum_filter(b,3),1.0)*1.6,0,1); e=d-corr*bm; dens=G(b,2); e=e*(1-dens)+G(e,1.3)*dens; return j0,j1,i0,i1,e[s],(corr*(b>0))[s]
    return j0,j1,i0,i1,d[s],np.zeros((j1-j0,i1-i0),'f4')
with ThreadPoolExecutor(4) as ex:
    for j0,j1,i0,i1,e,c in ex.map(block,[(a,b) for a in range(0,H,512) for b in range(0,W,512)]): out[j0:j1,i0:i1]=e; hb[j0:j1,i0:i1]=c
print('ground %.0fs'%(time.time()-t))
for n,lo,la in(('Omonia',23.7280,37.9841),('Kypseli',23.7435,38.0010),('Thess centre',22.9444,40.6335),('Larissa',22.4190,39.6385),('Oia',25.3761,36.4618)):
    x,z=fwd(lo,la); i=int(round((z-OZ)/32)); j=int(round((x-OX)/32)); print(n,'surface %.1f'%D[i-3:i+4,j-3:j+4].mean(),'ground %.1f'%out[i-3:i+4,j-3:j+4].mean(),'bld %.1f max %.1f'%(hb[i-3:i+4,j-3:j+4].mean(),hb[i-3:i+4,j-3:j+4].max()))
