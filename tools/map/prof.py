"""Stage B: elevation profile of every road on the network. Output ../net_b.npz (uniform samples per edge)."""
import numpy as np,shapely,numba as nb,time,sys
from common import *
t0=time.time(); L=lambda *a:print(*a,'%.0fs'%(time.time()-t0),flush=True); nb.set_num_threads(4)
A=np.load('../net_a.npz'); X,Z,ea,eb,na,nb_,cls,flag,lev=[A[k] for k in('X','Z','ea','eb','na','nb','cls','flag','lev')]; NX,NZ=A['NX'],A['NZ']; n=len(ea); nn=len(NX); D=np.load('../bake_ground.npy')
H0=np.where(cls==9,20.,12.); d=np.hypot(np.diff(X),np.diff(Z)); C=np.concatenate([[0],np.cumsum(d)]); ln=C[eb]-C[ea]; ns=np.maximum(1,np.ceil(ln/H0)).astype('i8')+1; off=np.concatenate([[0],np.cumsum(ns)]); L('samples',off[-1])
@nb.njit(parallel=True)
def sample(X,Z,C,ea,eb,ns,off,D,ox,oz):
    N=off[-1]; px=np.empty(N,np.float64); pz=np.empty(N,np.float64); y=np.empty(N,np.float32)
    for e in nb.prange(len(ea)):
        k=ea[e]; L=C[eb[e]]-C[ea[e]]
        for i in range(ns[e]):
            s=C[ea[e]]+L*i/(ns[e]-1)
            while k<eb[e]-1 and C[k+1]<s: k+=1
            u=min(1.,max(0.,(s-C[k])/max(C[k+1]-C[k],1e-6))); a=X[k]+(X[k+1]-X[k])*u; b=Z[k]+(Z[k+1]-Z[k])*u; q=off[e]+i; px[q]=a; pz[q]=b; c=(a-ox)/32; r=(b-oz)/32; ci=int(c); ri=int(r); fc=c-ci; fr=r-ri
            y[q]=(D[ri,ci]*(1-fc)+D[ri,ci+1]*fc)*(1-fr)+(D[ri+1,ci]*(1-fc)+D[ri+1,ci+1]*fc)*fr
    return px,pz,y
px,pz,y=sample(X,Z,C,ea,eb,ns,off,D,OX,OZ); y=np.maximum(y,.8); L('sampled')
inc=np.concatenate([na,nb_]); o=np.argsort(inc,kind='stable'); ino=np.searchsorted(inc[o],np.arange(nn+1)); ie=(o%n).astype('i4'); iend=(o>=n)
h=(ln/(ns-1)).astype('f4'); br=(flag&3)>0
W=np.array([30,24,18,12,8,5,4,3,2,1,1.5],'f4')[cls]
@nb.njit(parallel=True)
def nodes(y,nz,ino,ie,iend,off,h,W,only,mode):            # node height = weighted mean of the neighbouring samples
    for v in nb.prange(len(nz)):
        if only is not None and not only[v]: continue
        s=0.;w=0.
        for q in range(ino[v],ino[v+1]):
            e=ie[q]; a=off[e]; b=off[e+1]-1
            if mode==1: k=1./max(h[e]*(b-a),1.); s+=k*(y[b] if not iend[q] else y[a]); w+=k      # far end, 1/length
            else: k=W[e]/max(h[e],1.); s+=k*(y[b-1] if iend[q] else y[a+1]); w+=k
        if w>0: nz[v]=s/w
@nb.njit(parallel=True)
def setends(y,nz,off,na,nb_):
    for e in nb.prange(len(na)): y[off[e]]=nz[na[e]]; y[off[e+1]-1]=nz[nb_[e]]
@nb.njit(parallel=True)
def linear(y,off,br):
    for e in nb.prange(len(br)):
        if br[e]:
            a=off[e]; b=off[e+1]-1
            for i in range(a+1,b): y[i]=y[a]+(y[b]-y[a])*(i-a)/(b-a)
nz=np.zeros(nn,'f4'); cnt=np.zeros(nn); np.add.at(nz,na,y[off[:-1]]); np.add.at(cnt,na,1); np.add.at(nz,nb_,y[off[1:]-1]); np.add.at(cnt,nb_,1); nz/=np.maximum(cnt,1)
allb=np.zeros(nn,bool); nbr=np.bincount(na[br],minlength=nn)+np.bincount(nb_[br],minlength=nn); allb=(nbr>0)&(nbr==cnt); L('bridge/tunnel inner nodes',allb.sum())
setends(y,nz,off,na,nb_); E=np.nonzero(br)[0]
@nb.njit
def solve(nz,free,E,na,nb_,ln,it):                       # heights of nodes in the middle of bridges: straight between the abutments
    s=np.zeros(len(nz)); w=np.zeros(len(nz))
    for k in range(it):
        for e in E: s[na[e]]=0;s[nb_[e]]=0;w[na[e]]=0;w[nb_[e]]=0
        for e in E:
            q=1/max(ln[e],1.); a=na[e];b=nb_[e]; s[a]+=q*nz[b]; w[a]+=q; s[b]+=q*nz[a]; w[b]+=q
        for e in E:
            for v in(na[e],nb_[e]):
                if free[v] and w[v]>0: nz[v]=s[v]/w[v]
solve(nz,allb,E,na,nb_,ln,3000); setends(y,nz,off,na,nb_); linear(y,off,br); L('bridges')
SG=np.array([110,90,70,50,40,32,30,28,22,24,22],'f4')[cls]; GR=np.array([.06,.07,.085,.10,.13,.16,.20,.20,.24,.27,.22],'f4')[cls]; IT=100; kk=np.minimum(.9,(SG/h)**2/IT*.5*2).astype('f4')
@nb.njit(parallel=True)
def relax(y,y2,off,kk,h,GR):
    for e in nb.prange(len(kk)):
        a=off[e]; b=off[e+1]-1; k=kk[e]; g=GR[e]*h[e]
        for i in range(a+1,b):
            v=y[i]+k*((y[i-1]+y[i+1])*.5-y[i]); hi=min(y[i-1],y[i+1])+g; lo=max(y[i-1],y[i+1])-g
            y2[i]=min(max(v,lo),hi) if lo<=hi else (lo+hi)*.5
        y2[a]=y[a]; y2[b]=y[b]
NK=np.zeros(nn,'f4'); np.maximum.at(NK,na,kk); np.maximum.at(NK,nb_,kk)
def smooth(y,nz,it):
    y2=np.empty_like(y); nz2=np.empty_like(nz)
    for k in range(it): relax(y,y2,off,kk,h,GR); nodes(y,nz2,ino,ie,iend,off,h,W,None,0); nz=nz+NK*(nz2-nz); y,y2=y2,y; setends(y,nz,off,na,nb_)
    return y,nz
y,nz=smooth(y,nz,IT); L('relaxed')
np.savez('../net_b0.npz',y=y,nz=nz,off=off,px=px,pz=pz,h=h,ln=ln); L('saved')
