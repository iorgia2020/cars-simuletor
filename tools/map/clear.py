"""Stage D: road widths from class, urban flag, and real clearance between buildings; buildings standing on a road are dropped."""
import numpy as np,shapely,time,pickle; from common import *
from concurrent.futures import ThreadPoolExecutor
t0=time.time(); L=lambda *a:print(*a,'%.0fs'%(time.time()-t0),flush=True); A=np.load('../net_a.npz'); X,Z,ea,eb,cls,flag,one,wid,ref,nm=[A[k] for k in('X','Z','ea','eb','cls','flag','one','wid','ref','name')]; n=len(ea); NAMES,RN=pickle.load(open('../net_names.pkl','rb')); B=np.load('../bld_a.npz'); cen=B['cen']; ar=B['ar']; use=B['use']
H=np.zeros((NJ*32,NI*32),'f4'); np.add.at(H,(((cen[:,1]-OZ)//64).astype(int),((cen[:,0]-OX)//64).astype(int)),np.minimum(ar,900)); from scipy.ndimage import uniform_filter
H=uniform_filter(H,3)/4096; K=np.load('../bake_cls.npy',mmap_mode='r'); d=np.hypot(np.diff(X),np.diff(Z)); C=np.concatenate([[0],np.cumsum(d)]); ln=C[eb]-C[ea]
def dens(f): s=C[ea]+ln*f; k=np.clip(np.searchsorted(C,s),ea+1,eb); u=(s-C[k-1])/np.maximum(C[k]-C[k-1],1e-6); x=X[k-1]+(X[k]-X[k-1])*u; z=Z[k-1]+(Z[k]-Z[k-1])*u; return H[((z-OZ)//64).astype(int),((x-OX)//64).astype(int)]
D=(dens(.12)+dens(.5)+dens(.88))/3; urb=(D>.075)&(cls>=1)&(cls<=8); L('urban edges',urb.sum(),'km',ln[urb].sum()/1000)
o=one!=0; W=np.array([11,11,9,7.4,6.2,5.0,5.0,4.4,3.8,2.9,4.0],'f4')[cls]; W=np.where(o,np.array([11,8.2,7.5,6.6,5.4,4.4,4.6,4.2,3.6,2.8,3.6],'f4')[cls],W); W=np.where(urb&(cls==6)&~o,np.where(D>.2,6.0,5.2),W); W=np.where(urb&(cls==2)&~o,10,W); W=np.where(urb&(cls==4),W+.4,W)
lk=(flag&4)>0; W=np.where(lk,np.array([6.2,5.8,5.4,5.2,5,5,5,4,4,3,4])[cls],W); R=np.array([str(r) for r in RN]+['']); r=R[ref]; big=(cls==0)&~lk&np.array([any(q in ('Α6','Α61','Α62','Α621','Α64','Α65','Α642') or q=='Α1' for q in s.split()) for s in r]); W=np.where(big,14.8,W); L('three-lane km',ln[big].sum()/1000)
W=np.where((flag&256)>0,3.3,W); W=np.where(wid>2.2,np.clip(wid,2.6,np.maximum(W*1.8,8)),W); hw=W/2
g=shapely.linestrings(np.column_stack([X,Z]),indices=None) if 0 else None
sel=np.nonzero((cls<=8)|(cls==10))[0]; nv=(eb-ea+1); idx=np.concatenate([np.arange(ea[k],eb[k]+1) for k in sel]) if len(sel)<1 else None
rep=np.repeat(np.arange(len(sel)),nv[sel]); st=np.repeat(ea[sel]-np.concatenate([[0],np.cumsum(nv[sel])[:-1]]),nv[sel]); idx=np.arange(len(rep))+st; lines=shapely.linestrings(np.column_stack([X[idx],Z[idx]]),indices=rep); L('lines',len(lines))
xy=B['xy']; bn=B['nv']; polys=shapely.polygons(shapely.linearrings(xy,indices=np.repeat(np.arange(len(bn)),bn))); L('polys',len(polys)); T_=shapely.STRtree(polys); L('tree')
def q(a): s=slice(a,a+60000); p=T_.query(lines[s],predicate='dwithin',distance=hw[sel[s]]+.6); return p[0]+a,p[1],shapely.distance(lines[s][p[0]],polys[p[1]])
with ThreadPoolExecutor(4) as ex: R=list(ex.map(q,range(0,len(lines),60000)))
i,j,dist=[np.concatenate(a) for a in zip(*R)]; e=sel[i]; L('close pairs',len(e)); gone=np.zeros(len(polys),bool); hit=dist<.05; cov=(flag[e]&(1|2|128))>0
over=np.zeros(len(e)); over[hit]=shapely.length(shapely.intersection(lines[i[hit]],polys[j[hit]])); kill=hit&~cov&(over>1.2)&((cls[e]<=7)|(over>5)); gone[j[kill]]=True; L('buildings on roads removed',gone.sum())
main_=cls[e]<=4; small=ar[j]<70; near_=dist<hw[e]+.35; gone[j[main_&small&near_&~cov]]=True; gone[j[(cls[e]<=6)&(ar[j]<24)&near_&~cov]]=True
tl=((flag[e]&16384)>0)&(dist<hw[e]+.35); gone[j[tl]]=True; L('at toll stations',tl.sum())
two=~o; floor_=np.array([4.2,3.6,3.3,2.9,2.6,2.0,1.65,1.5,1.5,1.5,1.5])[cls]; floor_=np.where(o,np.array([3.2,3.0,2.9,2.4,2.0,1.65,1.55,1.5,1.5,1.5,1.5])[cls],floor_); hw=np.maximum(hw,1.45); floor_=np.minimum(floor_,hw); deep=(dist<floor_[e]-1.9)&~cov&(cls[e]<=5); gone[j[deep]]=True; L('removed with obstructions',gone.sum())
ok=~gone[j]&~cov&(use[j]!=9); m=np.full(n,99.); np.minimum.at(m,e[ok],np.maximum(dist[ok],.0)); lim=np.maximum(np.minimum(hw,m-.12),floor_); nar=lim<hw-.05; print('narrowed',nar.sum(),'km',ln[nar].sum()/1000,'below 3.5 m wide km',ln[(lim<1.75)&(cls<=7)].sum()/1000); hw=lim
np.savez('../net_c.npz',hw=hw.astype('f4'),urb=urb,dens=D.astype('f4'),gone=gone); L('saved')
