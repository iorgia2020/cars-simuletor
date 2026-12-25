"""Stage B2: roads that cross at different levels get real clearance; big sea bridges get their arch. Updates ../net_b0.npz -> ../net_b.npz"""
import numpy as np,numba as nb,time,pickle
from common import *
t0=time.time(); L=lambda *a:print(*a,'%.0fs'%(time.time()-t0),flush=True); A=np.load('../net_a.npz'); B=np.load('../net_b0.npz'); X,Z,ea,eb,na,nb_,cls,flag,lev=[A[k] for k in('X','Z','ea','eb','na','nb','cls','flag','lev')]; y=B['y'].copy(); off=B['off']; h=B['h']; ln=B['ln']; nn=len(A['NX']); n=len(ea); NAMES,RN=pickle.load(open('../net_names.pkl','rb')); nm=A['name']
from segs import crossings
eff=np.where(lev!=0,lev,np.where(flag&2,-1,np.where(flag&1,1,0))).astype(int)      # a tunnel lies below and a bridge above, also where the map gives no level
CS=np.concatenate([[0],np.cumsum(np.hypot(np.diff(X),np.diff(Z)))]); i,j,P_,S_,U_=crossings(X,Z,ea,eb,na,nb_,(flag&3)>0); L('crossings',len(i))
sa=CS[S_[:,0]]+(CS[S_[:,0]+1]-CS[S_[:,0]])*U_[:,0]-CS[ea[i]]; sb=CS[S_[:,1]]+(CS[S_[:,1]+1]-CS[S_[:,1]])*U_[:,1]-CS[ea[j]]; far=np.full(len(i),1e9); FAR=28.  # a ramp may pass below the bridge it comes from, but not next to their junction
for p,sp_ in((na,sa),(nb_,ln[i]-sa)):
    for q,sq in((na,sb),(nb_,ln[j]-sb)): far=np.where(p[i]==q[j],np.minimum(far,np.minimum(sp_,sq)),far)
m=(eff[i]!=eff[j])&(far>FAR); i,j,sa,sb=i[m].astype(int),j[m].astype(int),sa[m],sb[m]; up=eff[i]>eff[j]; hi=np.where(up,i,j); lo=np.where(up,j,i); shi=np.where(up,sa,sb); slo=np.where(up,sb,sa); L('grade separations',len(hi))
br=(flag&3)>0; ends=np.bincount(na[br],minlength=nn)+np.bincount(nb_[br],minlength=nn)
for e in np.nonzero(br&(ln>1200)&((flag&1)>0))[0]: print('long bridge',ln[e],NAMES[nm[e]] if nm[e]>=0 else '')
W=np.array([30,24,18,12,8,5,4,3,2,1,1.5],'f4')[cls]; GR=np.array([.045,.05,.055,.065,.075,.09,.10,.10,.12,.14,.12],'f4')[cls]; inc=np.concatenate([na,nb_]); o=np.argsort(inc,kind='stable'); ino=np.searchsorted(inc[o],np.arange(nn+1)); ie=(o%n).astype('i4'); iend=(o>=n)
@nb.njit(parallel=True)
def spread(d,off,h,GR,ino,ie,iend,na,nb_,nn,it):
    v=np.zeros(nn,np.float32)
    for k in range(it):
        for q in nb.prange(nn):
            m=0.
            for r in range(ino[q],ino[q+1]): e=ie[r]; m=max(m,d[off[e+1]-1] if iend[r] else d[off[e]])
            v[q]=m
        for e in nb.prange(len(h)):
            a=off[e]; b=off[e+1]-1; g=GR[e]*h[e]; d[a]=v[na[e]]; d[b]=v[nb_[e]]
            for i in range(a+1,b+1): d[i]=max(d[i],d[i-1]-g)
            for i in range(b-1,a-1,-1): d[i]=max(d[i],d[i+1]-g)
@nb.njit(parallel=True)
def sm(y,ch,off,ino,ie,iend,na,nb_,W,h,nn,it):
    nz=np.zeros(nn,np.float32); y2=y.copy()
    for k in range(it):
        for e in nb.prange(len(h)):
            for i in range(off[e]+1,off[e+1]-1): y2[i]=y[i]+(.5*((y[i-1]+y[i+1])*.5-y[i]) if ch[i]>.01 else 0.)
        for q in nb.prange(nn):
            s=0.;w=0.;c=0.;z=0.
            for r in range(ino[q],ino[q+1]):
                e=ie[r]; a=off[e]; b=off[e+1]-1; k2=W[e]/max(h[e],1.); s+=k2*(y[b-1] if iend[r] else y[a+1]); w+=k2; z=y[b] if iend[r] else y[a]; c=max(c,ch[b] if iend[r] else ch[a])
            nz[q]=z+(.5*(s/w-z) if c>.01 and w>0 else 0.)
        for e in nb.prange(len(h)): y2[off[e]]=nz[na[e]]; y2[off[e+1]-1]=nz[nb_[e]]
        y[:]=y2
def at(e,s): k=np.clip(s/h[e],0,off[e+1]-off[e]-1.0001); a=k.astype(int); f=k-a; return off[e]+a,f
need=np.where((flag[lo]&2)>0,7.6,np.where(cls[lo]>=8,4.9,6.1)); need=np.where(cls[lo]==10,3.4,need); need=np.where((cls[hi]>=8)&(cls[lo]>=5),np.minimum(need,4.6),need)
for r in range(7):
    a,f=at(hi,shi); b,g_=at(lo,slo); gap=(y[a]*(1-f)+y[a+1]*f)-(y[b]*(1-g_)+y[b+1]*g_); d=need-gap; bad=d>.05; L('round',r,'too close',int((d>.3).sum()),'worst %.1f'%d.max())
    if r==6: break
    low=((flag[lo]&2)>0)|(eff[lo]<0); mj=(cls[hi]<=1)&(cls[lo]>cls[hi])&~low; share=np.where(low,0.,np.where(mj,.55,1.)); U=np.zeros_like(y); D=np.zeros_like(y)
    for V,ix,w in((U,a,share),(U,a+1,share),(D,b,1-share),(D,b+1,1-share)): np.maximum.at(V,ix[bad],((d+.12)*w)[bad])
    spread(U,off,h,GR,ino,ie,iend,na,nb_,nn,14); spread(D,off,h,GR,ino,ie,iend,na,nb_,nn,14); y+=U-D
    if r<3: sm(y,np.maximum(U,D),off,ino,ie,iend,na,nb_,W,h,nn,4)
# Rio-Antirrio: deck climbs from both shores to 52 m above the strait
x_,z_=fwd(21.773,38.321); dd=np.hypot((X[ea]+X[eb])/2-x_,(Z[ea]+Z[eb])/2-z_); e=np.nonzero(br&(cls<=2)&(dd<1900)&(ln>200))[0]; print('Rio-Antirrio parts',len(e),ln[e])
if len(e):
    px,pz=B['px'],B['pz']; P=np.array(fwd(21.7857,38.3095)).ravel(); Q=np.array(fwd(21.7610,38.3335)).ravel(); R=np.hypot(*(Q-P))
    for k in e: s_=slice(off[k],off[k+1]); t=np.clip(((px[s_]-P[0])*(Q-P)[0]+(pz[s_]-P[1])*(Q-P)[1])/R**2,0,1); y[s_]=np.maximum(y[s_],4+52*np.clip(4*t*(1-t)*1.2,0,1))
    for v in {int(v) for k in e for v in(na[k],nb_[k])}:                       # the roads that go on from the bridge start at its height
        ie_=[(int(k),0) for k in np.nonzero(na==v)[0]]+[(int(k),1) for k in np.nonzero(nb_==v)[0]]; top=max(float(y[off[k+1]-1] if q else y[off[k]]) for k,q in ie_)
        for k,q in ie_:
            s_=np.arange(off[k],off[k+1]); far=(s_[-1]-s_ if q else s_-s_[0])*h[k]; y[s_]+=(top-float(y[s_[-1]] if q else y[s_[0]]))*np.clip(1-far/min(max(ln[k],1.),160.),0,1)
gr=[]; 
for c in range(11):
    m=np.repeat(cls==c,np.diff(off)); 
d=np.diff(y); hh=np.repeat(h,np.diff(off))[:-1]; e_=np.repeat(np.arange(n),np.diff(off)); same=e_[:-1]==e_[1:]; G=np.abs(d[same])/hh[same]; ce=cls[e_[:-1][same]]
for c in range(10): print('class',c,'gradient 50/95/99.9%%: %s'%np.round(np.percentile(G[ce==c],[50,95,99.9])*100,1))
np.savez('../net_b.npz',y=y.astype('f4'),off=off,h=h,ln=ln); np.savez('../net_x.npz',hi=hi,lo=lo,shi=shi,slo=slo); L('saved')
