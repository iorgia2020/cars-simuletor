"""Mosaic of Copernicus GLO-30 warped to the 32 m game grid (node samples)."""
import numpy as np,tifffile,os,time,numba as nb
from scipy.ndimage import gaussian_filter
from concurrent.futures import ThreadPoolExecutor
from common import *
S=32; W,H=NI*64+1,NJ*64+1; t=time.time(); M=np.zeros((8*3600+1,11*3600+1),'f4')
def ld(a):
    la,lo=a; f=f'../dem/{la}_{lo}.tif'
    if os.path.exists(f): r=(41-la)*3600; c=(lo-19)*3600; M[r:r+3600,c:c+3600]=tifffile.imread(f)
with ThreadPoolExecutor(3) as ex: list(ex.map(ld,[(a,b) for a in range(34,42) for b in range(19,30)]))
print('mosaic %.0fs'%(time.time()-t),flush=True)
def sm(k): a=max(0,k-8); b=min(M.shape[0],k+1200+8); return k,gaussian_filter(M[a:b],(.55,.7),truncate=3)[k-a:k-a+1200]
N=np.empty_like(M)
with ThreadPoolExecutor(3) as ex:
    for k,a in ex.map(sm,range(0,M.shape[0],1200)): N[k:k+len(a)]=a
del M; print('smooth %.0fs'%(time.time()-t),flush=True)
lo,la=coarse(OX,OZ,512,NI*4+2,NJ*4+2)
@nb.njit(parallel=True,fastmath=True)
def warp(N,lo,la,H,W,K,out):
    for i in nb.prange(H):
        a=i//K; u=(i-a*K)/K
        for j in range(W):
            b=j//K; v=(j-b*K)/K; L=(lo[a,b]*(1-v)+lo[a,b+1]*v)*(1-u)+(lo[a+1,b]*(1-v)+lo[a+1,b+1]*v)*u; A=(la[a,b]*(1-v)+la[a,b+1]*v)*(1-u)+(la[a+1,b]*(1-v)+la[a+1,b+1]*v)*u
            r=(42-A)*3600; c=(L-19)*3600
            if r<0 or c<0 or r>=N.shape[0]-1 or c>=N.shape[1]-1: out[i,j]=0; continue
            p=int(r); q=int(c); f=r-p; g=c-q; out[i,j]=(N[p,q]*(1-g)+N[p,q+1]*g)*(1-f)+(N[p+1,q]*(1-g)+N[p+1,q+1]*g)*f
nb.set_num_threads(3); out=np.empty((H,W),'f4'); warp(N,lo,la,H,W,16,out); np.save('../bake_dem.npy',out); print('done %.0fs'%(time.time()-t),out.shape)
for n,a,b,h in(('Olympus',22.3505,40.0855,2917),('Lycabettus',23.7433,37.9819,277),('Psiloritis',24.7706,35.2264,2456),('Syntagma',23.7348,37.9755,95),('Taygetus',22.3507,36.9535,2405)):
    x,z=fwd(a,b); i=int(round((z-OZ)/S)); j=int(round((x-OX)/S)); print(n,'real',h,'map max',out[i-3:i+4,j-3:j+4].max(),'at',out[i,j])
