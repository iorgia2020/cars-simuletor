"""Stage C3: the room between the houses along every street. ../net_a.npz ../bld_a.npz -> ../net_r.npz (room: most houses stand further away from the middle of the road, least: the nearest one)"""
import numpy as np,shapely,time; from common import *
from concurrent.futures import ThreadPoolExecutor
from scipy.ndimage import uniform_filter
t0=time.time(); L=lambda *a:print(*a,'%.0fs'%(time.time()-t0),flush=True)
A=np.load('../net_a.npz'); X,Z,ea,eb,cls,flag=[A[k] for k in('X','Z','ea','eb','cls','flag')]; n=len(ea); B=np.load('../bld_a.npz'); cen=B['cen']; ar=B['ar']
H=np.zeros((NJ*32,NI*32),'f4'); np.add.at(H,(((cen[:,1]-OZ)//64).astype(int),((cen[:,0]-OX)//64).astype(int)),np.minimum(ar,900)); H=uniform_filter(H,3)/4096
d=np.hypot(np.diff(X),np.diff(Z)); C=np.concatenate([[0],np.cumsum(d)]); ln=C[eb]-C[ea]
def at(f): s=C[ea]+ln*f; k=np.clip(np.searchsorted(C,s),ea+1,eb); u=(s-C[k-1])/np.maximum(C[k]-C[k-1],1e-6); return X[k-1]+(X[k]-X[k-1])*u,Z[k-1]+(Z[k]-Z[k-1])*u
def dens(f): x,z=at(f); return H[((z-OZ)//64).astype(int),((x-OX)//64).astype(int)]
D=(dens(.12)+dens(.5)+dens(.88))/3
# Room between the houses: the nearest wall at places along every street
xy=B['xy']; bn=B['nv']; polys=shapely.polygons(shapely.linearrings(xy,indices=np.repeat(np.arange(len(bn)),bn))); L('polys',len(polys)); T_=shapely.STRtree(polys); cov=(flag&(1|2|128))>0
sel=np.nonzero((cls<=8)&~cov&(((D>.03)&(cls<=7))|(cls<=5)|(D>.16)))[0]; m=np.clip(np.ceil(ln[sel]/np.where(D[sel]>.05,10,25)),1,30).astype('i8'); REACH=16.; room=np.full(n,REACH,'f4'); least=np.full(n,REACH,'f4'); L('places',m.sum())
def near(r):
    a,b=r; sl,mm_=sel[a:b],m[a:b]; rep=np.repeat(np.arange(len(sl)),mm_); k_=np.arange(len(rep))-np.repeat(np.concatenate([[0],np.cumsum(mm_)[:-1]]),mm_); f=(k_+.5)/mm_[rep]; e=sl[rep]; end=np.minimum(5.,ln[e]*.25); s=C[ea[e]]+end+(ln[e]-2*end)*f; k=np.clip(np.searchsorted(C,s),ea[e]+1,eb[e]); u=(s-C[k-1])/np.maximum(C[k]-C[k-1],1e-6); q=T_.query_nearest(shapely.points(X[k-1]+(X[k]-X[k-1])*u,Z[k-1]+(Z[k]-Z[k-1])*u),max_distance=REACH,return_distance=True,all_matches=False); c=np.full(len(rep),REACH,'f4'); c[q[0][0]]=q[1]
    o_=np.lexsort((c,rep)); st=np.concatenate([[0],np.cumsum(mm_)[:-1]]); room[sl]=c[o_][st+(mm_*.22).astype('i8')]; least[sl]=c[o_][st]      # most of the houses stand further away than room
with ThreadPoolExecutor(4) as ex: list(ex.map(near,[(v,min(v+20000,len(sel))) for v in range(0,len(sel),20000)]))
L('nearest walls')
np.savez('../net_r.npz',room=room,least=least); L('saved')
