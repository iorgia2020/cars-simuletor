"""Sentinel-2 median composite (ESA WorldCover S2, CC BY 4.0) -> 10.67 m colour for detailed tiles, 128 m colour everywhere."""
import numpy as np,tifffile,urllib.request,os,sys,time,io,numba as nb,imagecodecs
from concurrent.futures import ThreadPoolExecutor
from common import *
m=np.load('../mask.npy'); PX=192; f='../bake_col.npy'; F='../bake_far.npy'
if not os.path.exists(f): np.lib.format.open_memmap(f,'w+','u1',(NJ,NI,PX,PX,3)); np.lib.format.open_memmap(F,'w+','u1',(NJ*16,NI*16,3))
C=np.load(f,mmap_mode='r+'); FA=np.load(F,mmap_mode='r+')
def fetch(u):
    n=int(urllib.request.urlopen(urllib.request.Request(u,method='HEAD'),timeout=60).headers['Content-Length']); S=16<<20
    def g(i):
        for t in range(6):
            try: return urllib.request.urlopen(urllib.request.Request(u,headers={'Range':f'bytes={i*S}-{min(n,(i+1)*S)-1}'}),timeout=90).read()
            except Exception as e: time.sleep(2)
        raise e
    with ThreadPoolExecutor(6) as ex: return b''.join(ex.map(g,range((n+S-1)//S)))
@nb.njit(parallel=True,fastmath=True)
def warp(A,lo,la,LO,LA,N,out):        # box-filtered bilinear: two samples per axis
    H,W=A.shape[0],A.shape[1]
    for i in nb.prange(N):
        for j in range(N):
            s0=0.;s1=0.;s2=0.;n=0
            for q in range(4):
                u=(i+.25+.5*(q>>1))/N; v=(j+.25+.5*(q&1))/N; L=(lo[0,0]*(1-v)+lo[0,1]*v)*(1-u)+(lo[1,0]*(1-v)+lo[1,1]*v)*u; B=(la[0,0]*(1-v)+la[0,1]*v)*(1-u)+(la[1,0]*(1-v)+la[1,1]*v)*u
                r=(LA+1-B)*H-.5; c=(L-LO)*W-.5
                if r<-.5 or c<-.5 or r>=H-.5 or c>=W-.5: continue
                p=int(max(r,0)); k=int(max(c,0)); p2=min(p+1,H-1); k2=min(k+1,W-1); fr=max(r,0)-p; fc=max(c,0)-k
                if A[p,k,1]==0 or A[p2,k2,1]==0: continue
                for ch in range(3):
                    t=(A[p,k,ch]*(1-fc)+A[p,k2,ch]*fc)*(1-fr)+(A[p2,k,ch]*(1-fc)+A[p2,k2,ch]*fc)*fr
                    if ch==0: s0+=t
                    elif ch==1: s1+=t
                    else: s2+=t
                n+=1
            if n>=2 or (n==1 and out[i,j,1]==0): out[i,j,0]=np.uint8(min(255.,(s0/n/5000.)**.5*255+.5)); out[i,j,1]=np.uint8(min(255.,(s1/n/5000.)**.5*255+.5)); out[i,j,2]=np.uint8(min(255.,(s2/n/5000.)**.5*255+.5))
jj,ii=np.mgrid[0:NJ+1,0:NI+1]; lo,la=inv(OX+ii.ravel()*T,OZ+jj.ravel()*T); lo=np.asarray(lo).reshape(jj.shape); la=np.asarray(la).reshape(jj.shape)
nb.set_num_threads(3); done='../s2done.txt'; D=set(open(done).read().split()) if os.path.exists(done) else set()
for LA in range(34,42):
    for LO in range(19,30):
        k=f'{LA}_{LO}'
        if k in D or not os.path.exists(f'../dem/{k}.tif'): continue
        t=time.time(); x0=np.minimum(lo[:-1,:-1],lo[1:,:-1]); x1=np.maximum(lo[:-1,1:],lo[1:,1:]); y1=np.maximum(la[:-1,:-1],la[:-1,1:]); y0=np.minimum(la[1:,:-1],la[1:,1:]); h=(x1>LO)&(x0<LO+1)&(y1>LA)&(y0<LA+1); full=h&(m>0)
        try: b=fetch(f'https://esa-worldcover-s2.s3.eu-central-1.amazonaws.com/rgbnir/2021/N{LA}/ESA_WorldCover_10m_2021_v200_N{LA}E{LO:03d}_S2RGBNIR.tif')
        except Exception as e: print(k,e,flush=True); continue
        t1=time.time(); tf=tifffile.TiffFile(io.BytesIO(b)); A=tf.pages[0].asarray(maxworkers=3)[...,:3] if full.any() else None; O=tf.pages[3].asarray()[...,:3]
        for j,i in zip(*np.nonzero(h)):
            q=(slice(j,j+2),slice(i,i+2)); warp(O,lo[q],la[q],LO,LA,16,FA[j*16:j*16+16,i*16:i*16+16])
            if full[j,i]: warp(A,lo[q],la[q],LO,LA,PX,C[j,i])
        open(done,'a').write(k+'\n'); print(k,int(full.sum()),'dl %.0fs'%(t1-t),'bake %.0fs'%(time.time()-t1),flush=True); del A,O,b,tf
print('ALLDONE',flush=True)
