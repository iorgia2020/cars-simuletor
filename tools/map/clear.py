"""Stage D: road widths from the mapped lanes, the class and the real room between the houses; pavements, medians, parked cars; buildings standing on a road are dropped. ../net_a.npz ../net_l.npz ../bld_a.npz -> ../net_c.npz"""
import numpy as np,shapely,time,pickle,numba as nb; from common import *
from concurrent.futures import ThreadPoolExecutor
from scipy.ndimage import uniform_filter
REACH=16.; t0=time.time(); L=lambda *a:print(*a,'%.0fs'%(time.time()-t0),flush=True)
A=np.load('../net_a.npz'); X,Z,ea,eb,na,nb_,cls,flag,lev,one,wid,ref,name=[A[k] for k in('X','Z','ea','eb','na','nb','cls','flag','lev','one','wid','ref','name')]; n=len(ea); O=np.load('../net_l.npz'); LT,LF,LB,PK,SW=[O[k].astype('i4') for k in('total','lf','lb','park','walk')]; ow=O['width']
NAMES,RN=pickle.load(open('../net_names.pkl','rb')); B=np.load('../bld_a.npz'); cen=B['cen']; ar=B['ar']; use=B['use']; cls=cls.astype('i4'); o=one!=0; lk=(flag&4)>0; rnd=(flag&16)>0
H=np.zeros((NJ*32,NI*32),'f4'); np.add.at(H,(((cen[:,1]-OZ)//64).astype(int),((cen[:,0]-OX)//64).astype(int)),np.minimum(ar,900)); H=uniform_filter(H,3)/4096
d=np.hypot(np.diff(X),np.diff(Z)); C=np.concatenate([[0],np.cumsum(d)]); ln=C[eb]-C[ea]
def at(f): s=C[ea]+ln*f; k=np.clip(np.searchsorted(C,s),ea+1,eb); u=(s-C[k-1])/np.maximum(C[k]-C[k-1],1e-6); return X[k-1]+(X[k]-X[k-1])*u,Z[k-1]+(Z[k]-Z[k-1])*u
def dens(f): x,z=at(f); return H[((z-OZ)//64).astype(int),((x-OX)//64).astype(int)]
D=(dens(.12)+dens(.5)+dens(.88))/3; urb=(D>.075)&(cls>=1)&(cls<=8); L('urban edges',urb.sum(),'km',ln[urb].sum()/1000)
# Lanes: pieces without a number take that of their neighbours with the same name, or of the road that they continue
LF[o&(LF==0)&(LT>0)]=LT[o&(LF==0)&(LT>0)]; LB[o]=0
def known(): return np.where(o,LF>0,(LF>0)|(LT==1))
have=known(); xm,zm=at(.5); kk=np.nonzero(have&(name>=0)&(cls<=6))[0]; cell=lambda e:(((xm[e]-OX)//3000).astype('i8')*400+((zm[e]-OZ)//3000).astype('i8'))*16+cls[e]*2+o[e]
key=name.astype('i8')<<32|0
def fill(src,dst,ks,kd):                                                      # the most common numbers among the pieces with the same key
    v=(LT[src]*4096+np.where(one[src]>=0,LF[src],LB[src])*64+np.where(one[src]>=0,LB[src],LF[src])).astype('i8'); q=np.lexsort((v,ks)); a,b=ks[q],v[q]; new=np.concatenate([[True],(a[1:]!=a[:-1])|(b[1:]!=b[:-1])]); st=np.nonzero(new)[0]; w=np.add.reduceat(ln[src][q],st); a,b=a[st],b[st]; q=np.lexsort((w,a)); a,b=a[q],b[q]; last=np.concatenate([a[1:]!=a[:-1],[True]]); a,b=a[last],b[last]; i=np.minimum(np.searchsorted(a,kd),len(a)-1); ok=a[i]==kd; e=dst[ok]; v=b[i[ok]]; LT[e]=v>>12; f,g=(v>>6)&63,v&63; r=one[e]<0; LF[e]=np.where(o[e],np.maximum(f,g),f); LB[e]=np.where(o[e],0,g); return ok.sum()
mm=np.nonzero(~have&(name>=0)&(cls<=6))[0]; print('from the same street',fill(kk,mm,(name[kk].astype('i8')<<36)|cell(kk),(name[mm].astype('i8')<<36)|cell(mm)),'of',len(mm))
@nb.njit
def spread(na,nb_,NN,cls,o,LT,LF,LB,have,X,Z,ea,eb,rounds):                   # straight on over a node
    n=len(na); deg=np.zeros(NN+1,np.int64)
    for e in range(n): deg[na[e]+1]+=1; deg[nb_[e]+1]+=1
    for i in range(NN): deg[i+1]+=deg[i]
    at=deg[:-1].copy(); lst=np.empty(2*n,np.int64)
    for e in range(n): lst[at[na[e]]]=e; at[na[e]]+=1; lst[at[nb_[e]]]=e; at[nb_[e]]+=1
    tot=0
    for r in range(rounds):
        got=0; new=have.copy()
        for e in range(n):
            if have[e] or cls[e]>4: continue
            best=.80; b=-1
            for end in(0,1):
                v=nb_[e] if end else na[e]
                if end: px,pz,qx,qz=X[eb[e]],Z[eb[e]],X[eb[e]-1],Z[eb[e]-1]
                else: px,pz,qx,qz=X[ea[e]],Z[ea[e]],X[ea[e]+1],Z[ea[e]+1]
                l=max(((qx-px)**2+(qz-pz)**2)**.5,1e-3); ux,uz=(qx-px)/l,(qz-pz)/l
                for k in range(deg[v],deg[v+1]):
                    g=lst[k]
                    if g==e or not have[g] or cls[g]!=cls[e] or o[g]!=o[e]: continue
                    if na[g]==v: ax,az,bx,bz=X[ea[g]],Z[ea[g]],X[ea[g]+1],Z[ea[g]+1]
                    else: ax,az,bx,bz=X[eb[g]],Z[eb[g]],X[eb[g]-1],Z[eb[g]-1]
                    l=max(((bx-ax)**2+(bz-az)**2)**.5,1e-3); c=-(ux*(bx-ax)+uz*(bz-az))/l
                    if c>best: best=c; b=g if (na[g]==v)==(end==1) else -g-2
            if b!=-1:
                g=b if b>=0 else -b-2; LT[e]=LT[g]; new[e]=True; got+=1
                if o[e]: LF[e]=LF[g]
                elif b>=0: LF[e]=LF[g]; LB[e]=LB[g]
                else: LF[e]=LB[g]; LB[e]=LF[g]
        have[:]=new; tot+=got
        if got==0: break
    return tot
have=known(); print('from the road before',spread(na.astype('i8'),nb_.astype('i8'),int(max(na.max(),nb_.max()))+1,cls,o,LT,LF,LB,have,X,Z,ea.astype('i8'),eb.astype('i8'),12)); have=known(); L('lanes known, km by class',[round(ln[have&(cls==c)].sum()/max(ln[cls==c].sum(),1),2) for c in range(9)])
R=np.array([str(r) for r in RN]+['']); big=(cls==0)&~lk&np.array([any(q in ('Α6','Α61','Α62','Α621','Α64','Α65','Α642') or q=='Α1' for q in s.split()) for s in R[ref]]); g=lambda a,c=cls:np.array(a,'f4')[c]
DEF1=g([2,2,2,1,1,1,1,1,1,1,1]); DEF1=np.where(big,3,DEF1); DEF1=np.where(lk,1,DEF1); lanes=np.where(o,np.where(LF>0,LF,DEF1),np.where(LT==1,1,np.where(LF+LB>0,LF+LB,2))).astype('f4')
lw=np.where(urb,g([3.6,3.3,3.2,3.1,3.0,2.75,2.75,2.6,2.6,2.6,2.6]),g([3.75,3.6,3.5,3.3,3.05,2.6,2.6,2.4,2.3,2.0,2.4]))
sh=np.where(urb,g([1.2,.5,.3,.25,.2,.1,.1,.1,0,0,0]),g([1.7,1.2,.6,.35,.2,.1,.1,.1,0,0,0])); sh=np.where(lk,np.minimum(sh,g([.9,.8,.5,.35,.2,.1,.1,.1,0,0,0])),sh)
W=lanes*lw+2*sh; single=lanes==1; W=np.where(single&o,np.maximum(W,g([6.0,5.4,4.8,4.3,3.9,3.6,3.3,3.2,3.2,2.7,3.4])),W); W=np.where(single&~o,g([5,5,5,4.4,4.0,3.5,3.4,3.2,3.2,2.8,3.4]),W); W=np.where(cls>=7,np.where(o,g([0,0,0,0,0,0,0,4.0,3.6,2.8,3.6]),g([0,0,0,0,0,0,0,4.4,3.8,2.9,4.0])),W); W=np.where(rnd&(lanes==1),np.maximum(W,6.2),W); W=np.where((flag&256)>0,3.3,W); base=W.copy()
w=np.where(ow>0,ow,wid); tag=(w>2.2)&(w>=lanes*2.3)&(w<np.maximum(lanes*5.2+5,8)); W=np.where(tag,np.maximum(w,2.6),W); toll=((flag&16384)>0)&(wid>2.2); W=np.where(toll,np.clip(wid,2.6,np.where(big,26.6,19.8)),W); tag|=toll; L('with a mapped width',tag.sum(),'at toll stations',toll.sum())
cov=(flag&(1|2|128))>0; Q=np.load('../net_r.npz'); room,least=Q['room'],Q['least']
T2=2*room; pv=np.where(T2<6,.35+(T2-4.5)*.4,.95+(T2-6)*.15); pav=np.where(urb&(cls>=5),np.clip(pv,.3,2.2),np.where(urb,np.clip(pv,.35,g([1.0,1.6,2.0,1.7,1.5,1.0,1.0,.4,.35,.3,.4])),.35)); a=2*(room-pav)      # narrow streets have narrow pavements
side=(PK&1)+((PK>>1)&1); no=(PK&12)==12; street=urb&(cls>=4)&(cls<=6)&~lk&~rnd; want=np.where(side>0,side,np.where(street,np.where(D>.13,2,1),np.where(urb&(cls==3)&~lk&~rnd&(lanes<=2),1,0))); want=np.where(no|toll,0,want); fit=np.where(o,np.minimum(W,2.75*lanes),np.minimum(W,np.where(cls>=5,3.0,W)))
P=np.where((want>=2)&(fit+3.9<=a+.05),2,np.where((want>=1)&(fit+1.95<=a+.05),1,0)); P=np.where(tag&(w>=lanes*2.6+3.6),want,np.where(tag&(w>=lanes*2.6+1.7),np.minimum(want,1),np.where(tag,0,P))); full=W+1.95*np.where(P>0,want,0); W=np.where(tag,W,np.where(street&(P>0),np.clip(a,fit+1.95*P,W+1.95*P),W+1.95*P)); spare=street&~tag&(P==0)&(room<REACH-.1); W=np.where(spare,np.clip(a,np.where(o,3.0,3.0),W+1.0),W)
floor_=np.where(o,g([3.3,3.1,3.0,2.7,2.5,2.4,2.4,2.2,2.2,2.0,2.4]),g([6.0,5.6,5.2,4.6,4.0,3.0,2.9,2.4,2.4,2.2,2.4])); keepw=np.where(cls<=3,.80,.55)*base; W=np.where(~cov,np.maximum(np.minimum(W,a),np.minimum(np.maximum(floor_,keepw),W)),W); hw=np.maximum(W/2,1.4); L('three-lane km',ln[big].sum()/1000)
# Two carriageways side by side: each keeps its own ground; what lies between the directions is a median
@nb.njit(parallel=True)
def beside(px,pz,tx,tz,e,hw,cls,na,nb_,lev,cov,one,cell,start,order,x0,z0,G,nx,nz):
    n=len(px); shrink=np.ones(n,np.float32); left=np.full(n,99.,np.float32); right=np.full(n,99.,np.float32)
    for i in nb.prange(n):
        a=e[i]; ci=int((px[i]-x0)//G); cj=int((pz[i]-z0)//G); L_=99.; R_=99.; S_=1.
        for dj in(-1,0,1):
            for di in(-1,0,1):
                q=cj+dj; p=ci+di
                if q<0 or p<0 or q>=nz or p>=nx: continue
                for k in range(start[q*nx+p],start[q*nx+p+1]):
                    j=order[k]; b=e[j]
                    if b==a or lev[a]!=lev[b] or cov[a]!=cov[b]: continue
                    c=tx[i]*tx[j]+tz[i]*tz[j]
                    if abs(c)<.93: continue
                    dx=px[j]-px[i]; dz=pz[j]-pz[i]; al=dx*tx[i]+dz*tz[i]; la=-dx*tz[i]+dz*tx[i]      # la>0: to the right
                    if abs(al)>6.5 or abs(la)<.6: continue
                    w=hw[a]+hw[b]; g=abs(la)-w
                    if g<.7 and not(na[a]==na[b] or na[a]==nb_[b] or nb_[a]==na[b] or nb_[a]==nb_[b]): S_=min(S_,max((abs(la)-.7)/w,.45))
                    if one[a]!=0:
                        s=la if one[a]>0 else -la; opp=one[b]!=0 and (c>0)!=(one[a]*one[b]>0)
                        if s<0 and opp and g<L_: L_=g
                        if (s>0 or not opp) and one[b]!=0 and not opp and s>0 and g<R_: R_=g
        shrink[i]=S_; left[i]=L_; right[i]=R_
    return shrink,left,right
s2=np.nonzero((cls<=4)|((cls<=7)&(D>.05)))[0]; m2=np.clip(np.ceil(ln[s2]/11),1,300).astype('i4'); f2=np.concatenate([[0],np.cumsum(m2)]); rp=np.repeat(np.arange(len(s2),dtype='i4'),m2)
@nb.njit(parallel=True)
def places(X,Z,C,ea,eb,s2,m2,f2):
    N=f2[-1]; qx=np.empty(N); qz=np.empty(N); ux=np.empty(N,np.float32); uz=np.empty(N,np.float32)
    for r in nb.prange(len(s2)):
        e=s2[r]; k=ea[e]+1; l=C[eb[e]]-C[ea[e]]
        for i in range(m2[r]):
            s=C[ea[e]]+l*(i+.5)/m2[r]
            while k<eb[e] and C[k]<s: k+=1
            g=max(C[k]-C[k-1],1e-6); u=(s-C[k-1])/g; w=f2[r]+i; qx[w]=X[k-1]+(X[k]-X[k-1])*u; qz[w]=Z[k-1]+(Z[k]-Z[k-1])*u; ux[w]=(X[k]-X[k-1])/g; uz[w]=(Z[k]-Z[k-1])/g
    return qx,qz,ux,uz
qx,qz,ux,uz=places(X,Z,C,ea.astype('i8'),eb.astype('i8'),s2,m2,f2); E=s2[rp].astype('i4')
G=48.; nx,nz=int(NI*T/G)+1,int(NJ*T/G)+1; ci=((qz-OZ)//G).astype('i4')*nx+((qx-OX)//G).astype('i4'); od=np.argsort(ci,kind='stable').astype('i4'); start=np.searchsorted(ci[od],np.arange(nx*nz+1)).astype('i4'); del ci; L('places on roads',len(qx))
shr,le,ri=beside(qx,qz,ux,uz,E,hw.astype('f8'),cls,na.astype('i8'),nb_.astype('i8'),lev.astype('i8'),cov,one.astype('i8'),None,start,od,float(OX),float(OZ),G,nx,nz); L('beside each other')
st2=f2[:-1]; SH=np.ones(n,'f4'); q=np.lexsort((shr,rp)); SH[s2]=np.where((flag[s2]&16384)>0,1,1)*np.maximum(shr[q][st2+(m2*.55).astype('i8')],np.where(cls[s2]<=3,.72,.6)); print('too close to the next road: km %.0f'%(ln[SH<.995].sum()/1000)); hw=np.maximum(hw*SH,np.where(cls<=4,1.55,1.4))
def middle(v): q=np.lexsort((v,rp)); r=np.full(n,99.,'f4'); r[s2]=v[q][st2+m2//2]; return r
ML,MR=middle(le),middle(ri); med=o&(ML<14)&(cls<=4); del qx,qz,ux,uz,E,od,start,shr,le,ri,rp; L('with a median, km %.0f'%(ln[med].sum()/1000))
# Houses on the road
xy=B['xy']; bn=B['nv']; polys=shapely.polygons(shapely.linearrings(xy,indices=np.repeat(np.arange(len(bn)),bn))); T_=shapely.STRtree(polys); L('polys',len(polys))
sel=np.nonzero((cls<=8)|(cls==10))[0]; nv=(eb-ea+1); rep=np.repeat(np.arange(len(sel)),nv[sel]); st=np.repeat(ea[sel]-np.concatenate([[0],np.cumsum(nv[sel])[:-1]]),nv[sel]); idx=np.arange(len(rep))+st; lines=shapely.linestrings(np.column_stack([X[idx],Z[idx]]),indices=rep)
def q_(a): s=slice(a,a+60000); p=T_.query(lines[s],predicate='dwithin',distance=hw[sel[s]]+.6); return p[0]+a,p[1],shapely.distance(lines[s][p[0]],polys[p[1]])
with ThreadPoolExecutor(4) as ex: Q=list(ex.map(q_,range(0,len(lines),60000)))
i,j,dist=[np.concatenate(a_) for a_ in zip(*Q)]; e=sel[i]; L('close pairs',len(e)); gone=np.zeros(len(polys),bool); hit=dist<.05; cv=cov[e]
over=np.zeros(len(e)); over[hit]=shapely.length(shapely.intersection(lines[i[hit]],polys[j[hit]])); kill=hit&~cv&(over>1.2)&((cls[e]<=7)|(over>5)); gone[j[kill]]=True; L('buildings on roads removed',gone.sum())
main_=cls[e]<=4; small=ar[j]<70; near_=dist<hw[e]+.35; gone[j[main_&small&near_&~cv]]=True; gone[j[(cls[e]<=6)&(ar[j]<24)&near_&~cv]]=True
tl=((flag[e]&16384)>0)&(dist<hw[e]+.35); gone[j[tl]]=True; L('at toll stations',tl.sum())
fl=np.minimum(floor_/2,hw); deep=(dist<fl[e]-1.9)&~cv&(cls[e]<=5); gone[j[deep]]=True; L('removed with obstructions',gone.sum())
ok=~gone[j]&~cv&(use[j]!=9); mn=np.full(n,99.); np.minimum.at(mn,e[ok],np.maximum(dist[ok],.0)); bite=np.where(cls<=3,1.6,np.where(cls==4,1.2,.8)); lim=np.maximum(np.minimum(hw,mn+bite),fl); nar=lim<hw-.05; print('narrowed by a single house',nar.sum(),'km',ln[nar].sum()/1000,'below 3.5 m wide km',ln[(lim<1.75)&(cls<=6)].sum()/1000); hw=lim
# Pavements: up to the houses, on both sides, not towards the other carriageway
wk=np.clip(np.minimum(room,least+1.5)-hw-.1,0,6.2); wk=np.where(urb&(cls>=1)&(cls<=6)&((flag&(8|256))==0),np.where(room>=REACH-.1,g([0,2.6,2.8,2.4,2.0,1.4,1.5,0,0,0,0]),np.clip(wk,g([0,.9,1.2,1.0,.8,.45,.45,0,0,0,0]),g([0,4.,5.,4.5,4.,3.2,3.2,0,0,0,0]))),0); wk=np.where((SW&12)==12,np.where(D>.2,wk,0),wk); wk=np.where((wk==0)&((SW&3)>0)&(cls>=1)&(cls<=6)&((flag&8)==0),1.5,wk); wk=np.where(np.isin(cls,[7,10]),0,wk)
ws=np.full(n,3,'u1'); ws=np.where((SW&3)>0,(SW&3)|np.where((SW&4)>0,0,np.where((SW&1)==0,0,0)),ws).astype('u1'); r1=np.where(one>=0,2,1); ws=np.where(med,ws&~r1.astype('u1'),ws).astype('u1')      # 1 right, 2 left of the drawn direction
pk=np.where(P>=2,3,np.where(P==1,np.where(side==1,PK&3,1+((ea.astype('i8')*2654435761>>13)&1)),0)); pk=np.where(P==0,0,pk).astype('u1')
print('width by class (urban, rural), mean m:',[(round(float((2*hw*ln)[urb&(cls==c)].sum()/max(ln[urb&(cls==c)].sum(),1)),1),round(float((2*hw*ln)[~urb&(cls==c)].sum()/max(ln[~urb&(cls==c)].sum(),1)),1)) for c in range(9)]); print('parked cars on 2 sides km %.0f, on 1 side km %.0f'%(ln[pk==3].sum()/1000,ln[(pk==1)|(pk==2)].sum()/1000),'streets with pavement km %.0f, mean %.1f m'%(ln[wk>0].sum()/1000,(wk*ln)[wk>0].sum()/ln[wk>0].sum()))
np.savez('../net_c.npz',hw=hw.astype('f4'),urb=urb,dens=D.astype('f4'),gone=gone,lf=np.where(o,np.where(one>0,lanes,0),np.where(LT==1,0,np.where(LF+LB>0,LF,1))).astype('u1'),lb=np.where(o,np.where(one<0,lanes,0),np.where(LT==1,0,np.where(LF+LB>0,LB,1))).astype('u1'),walk=wk.astype('f4'),sides=ws,park=pk,median=np.where(med,ML,99).astype('f4'),shoulder=sh.astype('f4'),room=room); L('saved')
