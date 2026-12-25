"""Stage A3: toll stations at the 255 mapped booths. ../net_a1.npz -> ../net_a.npz, ../tolls.npy (x, z, heading, half width, kind, both directions)
Main stations are mapped as one line for both directions: they become two carriageways beside each other. In front of the booths every road opens into more lanes."""
import numpy as np,shapely,time,pyarrow.parquet as pq
from common import fwd
t0=time.time(); L=lambda *a:print(*a,'%.0fs'%(time.time()-t0),flush=True); F_TOLL=16384
A=dict(np.load('../net_a1.npz')); X,Z,ea,eb,cls,flag,lev,one=[A[k] for k in('X','Z','ea','eb','cls','flag','lev','one')]; flag=flag.astype('u2' if flag.dtype.itemsize<2 else flag.dtype); n0=len(ea); keys=('cls','flag','lev','spd','wid','one','name','ref','es')
na=list(A['na']); nb=list(A['nb']); NX=list(A['NX']); NZ=list(A['NZ']); V={k:list(flag if k=='flag' else A[k]) for k in keys}; hw0=np.load('../net_c.npz')['hw']; hw0=hw0 if len(hw0)==n0 else np.array([5.5,4.5]+[3]*10)[cls]
base=lambda e: 3.1 if V['flag'][e]&4 else (7.4 if hw0[src(e)]>6.5 else 5.5) if V['cls'][e]==0 else 4.1
P={}; dead=set(); SRC={}; src=lambda e: SRC.get(e,e)
line=lambda e: P[e] if e in P else np.column_stack([X[ea[e]:eb[e]+1],Z[ea[e]:eb[e]+1]])
chain=lambda p: np.concatenate([[0],np.cumsum(np.hypot(*np.diff(p,axis=0).T))])
o=np.argsort(np.concatenate([A['na'],A['nb']]),kind='stable'); k=np.concatenate([A['na'],A['nb']])[o]; IN=np.searchsorted(k,np.arange(len(NX)+1)); IE=o%n0; add_={}
def at(v): return [int(e) for e in (IE[IN[v]:IN[v+1]] if v<len(IN)-1 else [])]+add_.get(v,[])
at_=lambda v: sorted({e for e in at(v) if e not in dead and (na[e]==v or nb[e]==v)})
def pt(p,c,s): return np.column_stack([np.interp(s,c,p[:,0]),np.interp(s,c,p[:,1])])
def node(q): NX.append(q[0]); NZ.append(q[1]); return len(NX)-1
def edge(like,a,b,p,**kw):
    e=len(na); na.append(a); nb.append(b); P[e]=p; SRC[e]=src(like)
    for k in keys: V[k].append(kw.get(k,V[k][like]))
    for v in(a,b): add_.setdefault(v,[]).append(e)
    return e
# the booths and their roads
t=pq.read_table('../gr/infrastructure.parquet',columns=['class','geometry']); c=np.array(t['class'].to_pylist(),dtype=object); g=shapely.from_wkb(t['geometry'].take(np.nonzero(c=='toll_booth')[0]).to_numpy()); xy=shapely.get_coordinates(shapely.centroid(g)); BX,BZ=fwd(xy[:,0],xy[:,1]); L('booths',len(BX))
big=np.nonzero(((cls<=1)|((flag&4)>0))&((flag&3)==0))[0]; m=(eb-ea)[big]; seg=np.concatenate([np.arange(a,b) for a,b in zip(ea[big],eb[big])]); own=np.repeat(big,m)
def nearest(x,z,r=13.):
    k=np.nonzero((np.minimum(X[seg],X[seg+1])<x+r)&(np.maximum(X[seg],X[seg+1])>x-r)&(np.minimum(Z[seg],Z[seg+1])<z+r)&(np.maximum(Z[seg],Z[seg+1])>z-r))[0]
    if not len(k): return -1,0.
    a=seg[k]; dx,dz=X[a+1]-X[a],Z[a+1]-Z[a]; u=np.clip(((x-X[a])*dx+(z-Z[a])*dz)/np.maximum(dx*dx+dz*dz,1e-9),0,1); d=np.hypot(x-X[a]-dx*u,z-Z[a]-dz*u); i=int(np.argmin(d))
    return (int(own[k[i]]),float(d[i])) if d[i]<r else (-1,0.)
st=[]
for x,z in zip(BX,BZ):
    e,d=nearest(x,z)
    if e>=0: st.append((e,x,z))
L('booths on motorways, trunk roads and ramps',len(st))
right=lambda d: np.column_stack([-d[:,1],d[:,0]])
def turn(p): d=np.gradient(p,axis=0); return d/np.maximum(np.hypot(*d.T),1e-9)[:,None]
def project(p,x,z): c=chain(p); d=np.diff(p,axis=0); u=np.clip(((x-p[:-1,0])*d[:,0]+(z-p[:-1,1])*d[:,1])/np.maximum((d**2).sum(1),1e-9),0,1); q=p[:-1]+d*u[:,None]; r=np.hypot(x-q[:,0],z-q[:,1]); i=int(np.argmin(r)); return c[i]+u[i]*(c[i+1]-c[i]),float(r[i])
spots=[]; parted=0                                                             # edge, x, z of the booths after the change
FULL=24.; SLOPE=22.
def width(t,full,b): return np.maximum(b,full-np.maximum(np.abs(t)-FULL,0)/SLOPE)
for e,x,z in st:
    if e in dead or V['one'][e]!=0 or V['cls'][e]>1 or V['flag'][e]&4: continue
    ch=[e]; ok=True; ends=[]
    for side in(1,0):
        v=nb[e] if side else na[e]; q=e
        while True:
            nx=[f for f in at_(v) if f!=q and V['cls'][f]<=1 and V['one'][f]==0]
            if len(nx)!=1 or nx[0] in ch: break
            q=nx[0]; v=nb[q] if na[q]==v else na[q]; ch=ch+[q] if side else [q]+ch
        ends.append(int(v))
    B_,A_=ends; M=[]; v=A_
    for q in ch: p=line(q); f=na[q]==v; p=p if f else p[::-1]; v=nb[q] if f else na[q]; M.append(p if not M else p[1:])
    M=np.concatenate(M); cM=chain(M)
    if cM[-1]>700: continue
    def ways(v): 
        i=[f for f in at_(v) if f not in ch and V['cls'][f]<=1 and V['one'][f]!=0 and not V['flag'][f]&4]; a=[f for f in i if (nb[f]==v)==(V['one'][f]>0)]; b=[f for f in i if f not in a]; return (a[0],b[0]) if len(a)==1 and len(b)==1 else None
    wa,wb=ways(A_),ways(B_)
    if wa is None or wb is None or len({*wa,*wb})<4: continue
    b=base(e); full=max(b+3.4,9.) if b<7 else 9.9; sb,_=project(M,x,z); T1=lambda f: line(f) if V['one'][f]>0 else line(f)[::-1]
    path=[(wa[0],M,wb[1],sb),(wb[0],M[::-1],wa[1],cM[-1]-sb)]; new=[]
    raw=[np.concatenate([T1(i),m_[1:],T1(o_)[1:]]) for i,m_,o_,_ in path]; opp=[shapely.linestrings(r) for r in raw]
    for w,(i,m_,o_,s_) in enumerate(path):
        li,lo=chain(T1(i))[-1],chain(T1(o_))[-1]; r=raw[w]; cr=chain(r); a,b2=max(0.,li-420),min(cr[-1],li+cM[-1]+420); s=np.unique(np.concatenate([np.arange(a,b2,5.),[a,b2,li,li+cM[-1]]])); p=pt(r,cr,s); sep=shapely.distance(shapely.points(p),opp[1-w])/2; sep[(s>=li)&(s<=li+cM[-1])]=0
        want=width(s-(li+s_),full,b)+.9; sh=np.maximum(want-sep,0); K=np.ones(9)/9; pad=lambda q: np.convolve(np.pad(q,4,'edge'),K,'valid'); sh=np.maximum(pad(np.maximum(sh,0)),0); fade=np.clip(np.minimum(s-a,b2-s)/60,0,1); fade=fade*fade*(3-2*fade); d=turn(p); d=np.column_stack([pad(d[:,0]),pad(d[:,1])]); d/=np.maximum(np.hypot(*d.T),1e-9)[:,None]; p=p+right(d)*(sh*fade)[:,None]
        for _ in range(3): p[1:-1]=p[1:-1]*.5+(p[:-2]+p[2:])*.25
        new.append((s,p,li,lo,cr,r,a,b2,s_))
    A2,B2=node((0,0)),node((0,0)); N=[(A_,B_),(B2,A2)]; side_roads={v:[f for f in at_(v) if f not in ch and f not in (*wa,*wb)] for v in {A_,B_}|{x_ for q in ch for x_ in(na[q],nb[q])}}
    dead.update(ch); parted+=1; made=[]
    for w,(i,m_,o_,s_) in enumerate(path):
        s,p,li,lo,cr,r,a,b2,_=new[w]; va,vb=N[w]; cp=chain(p); f=lambda q: float(np.interp(q,s,cp)); qa,qb=pt(p,cp,[f(li)])[0],pt(p,cp,[f(li+cM[-1])])[0]; NX[va],NZ[va]=qa; NX[vb],NZ[vb]=qb
        h=np.concatenate([r[cr<a-.01],p[s<=li+1e-6]]); t_=np.concatenate([p[s>=li+cM[-1]-1e-6],r[cr>b2+.01]]); mid=p[(s>=li-1e-6)&(s<=li+cM[-1]+1e-6)]
        for f_,l_,end in((i,h,vb if 0 else va),(o_,t_,vb)):
            fw=V['one'][f_]>0; P[f_]=l_ if fw else l_[::-1]; enter=f_==i
            if enter==fw: nb[f_]=end
            else: na[f_]=end
            add_.setdefault(end,[]).append(f_)
        z_=edge(e,va,vb,mid,one=1); made.append((z_,mid,m_)); spots.append((z_,*pt(mid,chain(mid),[f(li+s_)-f(li)])[0]))
    for v,fs in side_roads.items():                                          # small roads at the station join the carriageway on their side
        for f_ in fs:
            l_=line(f_); first=na[f_]==v; l_=l_ if first else l_[::-1]; c_=chain(l_); q=pt(l_,c_,[min(20.,c_[-1])])[0]; w=int(np.argmin([project(mk[1],*q)[1] for mk in made])); z_,mid,_=made[w]; near=min(((np.hypot(NX[u]-q[0],NZ[u]-q[1]),u) for u in (na[z_],nb[z_])))[1]
            if v not in (A_,B_):                                             # in the middle: a new junction on that side
                cm=chain(P[z_]); s1,_=project(P[z_],*l_[0]); 
                if 3<s1<cm[-1]-3: q1=pt(P[z_],cm,[s1])[0]; u=node(q1); pz=P[z_]; e2=edge(z_,u,nb[z_],np.concatenate([[q1],pz[cm>s1+.01]])); P[z_]=np.concatenate([pz[cm<s1-.01],[q1]]); nb[z_]=u; add_.setdefault(u,[]).append(z_); near=u
            l_=np.concatenate([[(NX[near],NZ[near])],l_[1:]]); P[f_]=l_ if first else l_[::-1]
            if first: na[f_]=near
            else: nb[f_]=near
            add_.setdefault(near,[]).append(f_)
L('stations with a carriageway for each direction',parted)
live={}
for e,x,z in st:
    if e not in dead: spots.append((e,x,z))
wide={}; T=[]; lines_=None                                                     # edge -> pieces (from, to, half width)
def others(e,x,z,h):                                                         # room beside the station: distance to the next road with about the same direction
    r=32.; k=np.nonzero((np.minimum(X[seg],X[seg+1])<x+r)&(np.maximum(X[seg],X[seg+1])>x-r)&(np.minimum(Z[seg],Z[seg+1])<z+r)&(np.maximum(Z[seg],Z[seg+1])>z-r))[0]; best=99.
    for f in {int(own[i]) for i in k}|{q for q in P if q not in dead and abs(P[q][:,0]-x).min()<200 and abs(P[q][:,1]-z).min()<200}:
        if f in dead or f==e: continue
        l=line(f); s,d=project(l,x,z); c=chain(l)
        if d<2.5 or d>r or s<.5 or s>c[-1]-.5: continue
        a=pt(l,c,[max(s-4,0),min(s+4,c[-1])]); q=a[1]-a[0]; q/=max(np.hypot(*q),1e-9)
        if abs(q[0]*np.sin(h)-q[1]*np.cos(h))>.8: best=min(best,d)
    return best
used=[]
for e,x,z in spots:
    while e in dead: break
    cand=[f for f in [e]+[q for q in SRC if SRC[q]==src(e) and q not in dead] if f not in dead]; e=min(cand,key=lambda f: project(line(f),x,z)[1]); p=line(e); s,d=project(p,x,z); c=chain(p); q=pt(p,c,[max(s-6,0),min(s+6,c[-1])]); f=q[1]-q[0]; f/=max(np.hypot(*f),1e-9); fw=V['one'][e]>=0; f=f if fw else -f; h=float(np.arctan2(f[0],-f[1])); pos=pt(p,c,[s])[0]
    if any(np.hypot(pos[0]-u[0],pos[1]-u[1])<70 and np.cos(h-u[2])>.5 and (np.hypot(pos[0]-u[0],pos[1]-u[1])<9 or abs((pos[0]-u[0])*np.cos(h)+(pos[1]-u[1])*np.sin(h))<4) for u in used): continue       # the same station
    b=base(e); ramp=bool(V['flag'][e]&4); full=5.4 if ramp else (max(b+3.4,9.) if b<7 else 9.9); room=others(e,*pos,h); room=(room-.9)/2 if room<30 else 99.; full=float(min(full,max(room,b))); used.append((*pos,h))
    T.append((pos[0],pos[1],h,full,0 if ramp else 1,int(V['one'][e]==0))); reach=FULL+(full-b)*SLOPE
    for way in(1,-1):
        g,s1,dist,go=e,s,0.,way
        while dist<reach:
            l=chain(line(g))[-1]; end=l if go>0 else 0.; run=min(abs(end-s1),reach-dist); m_=max(1,int(np.ceil(run/11.)))
            for i in range(m_):
                a,b1=dist+run*i/m_,dist+run*(i+1)/m_; w=float(width(np.array([(a+b1)/2]),full,b)[0]); u0,u1=s1+go*run*i/m_,s1+go*run*(i+1)/m_; wide.setdefault(g,[]).append((min(u0,u1),max(u0,u1),w))
            dist+=run
            if dist>=reach-.5: break
            v=nb[g] if go>0 else na[g]; nx=[f for f in at_(v) if f!=g and V['cls'][f]==V['cls'][g] and (V['flag'][f]&7)==(V['flag'][g]&7)]
            if len(nx)!=1 or any(V['cls'][f]<=5 for f in at_(v) if f not in (g,nx[0])): break   # small roads of the station may join
            g=nx[0]; go=1 if na[g]==v else -1; s1=0. if go>0 else chain(line(g))[-1]
L('stations',len(T),'main',sum(t[4] for t in T),'half widths',np.round(np.percentile([t[3] for t in T],[0,10,50,90,100]),1)); short=0
for e,q in wide.items():
    p=line(e); c=chain(p); q.sort(); cuts=[0.]
    for a,b1,_ in q:
        for u in(a,b1):
            if u>cuts[-1]+2 and u<c[-1]-2: cuts.append(u)
    cuts.append(c[-1]); a=na[e]; last=nb[e]; like=e; w_=lambda u: max([w for a_,b_,w in q if a_-.01<=u<=b_+.01],default=0.)
    for i in range(len(cuts)-1):
        u0,u1=cuts[i],cuts[i+1]; w=w_((u0+u1)/2); l=np.concatenate([pt(p,c,[u0]),p[(c>u0+.02)&(c<u1-.02)],pt(p,c,[u1])]); end=last if i==len(cuts)-2 else node(l[-1]); kw=dict(flag=int(V['flag'][like])|F_TOLL,wid=2*w) if w>0 else dict(flag=int(V['flag'][like]),wid=V['wid'][like])
        if i==0: first=(l,end,kw)
        else: edge(like,a,end,l,**kw)
        a=end
    l,end,kw=first; P[e]=l; nb[e]=end; V['flag'][e]=kw['flag']; V['wid'][e]=kw['wid']
# the arrays again
N=len(na); keep=np.ones(N,bool); keep[list(dead)]=False; ids=np.nonzero(keep)[0]; cnt=np.empty(N,'i8'); cnt[:n0]=eb-ea+1
for e,p in P.items(): cnt[e]=len(p)
cn=cnt[ids]; off=np.concatenate([[0],np.cumsum(cn)]); X2=np.empty(off[-1]); Z2=np.empty(off[-1]); same=np.array([e<n0 and e not in P for e in ids]); k=np.nonzero(same)[0]; rep=np.repeat(k,cn[k]); idx=np.arange(len(rep))-np.repeat(np.concatenate([[0],np.cumsum(cn[k])[:-1]]),cn[k]); X2[off[rep]+idx]=X[ea[ids[rep]]+idx]; Z2[off[rep]+idx]=Z[ea[ids[rep]]+idx]
for i in np.nonzero(~same)[0]: p=P[ids[i]]; X2[off[i]:off[i+1]]=p[:,0]; Z2[off[i]:off[i+1]]=p[:,1]
na=np.array(na)[ids]; nb=np.array(nb)[ids]; NX=np.array(NX); NZ=np.array(NZ); u,inv=np.unique(np.concatenate([na,nb]),return_inverse=True); na,nb=inv[:len(ids)],inv[len(ids):]; NX,NZ=NX[u],NZ[u]; ea,eb=off[:-1],off[1:]-1
gap=np.maximum(np.hypot(X2[ea]-NX[na],Z2[ea]-NZ[na]),np.hypot(X2[eb]-NX[nb],Z2[eb]-NZ[nb])); print('largest gap at a node %.3f m, over 1 cm: %d'%(gap.max(),(gap>.01).sum())); X2[ea]=NX[na]; Z2[ea]=NZ[na]; X2[eb]=NX[nb]; Z2[eb]=NZ[nb]
out={k:np.array(V[k])[ids].astype('u2' if k=='flag' else A[k].dtype) for k in keys}; np.savez('../net_a.npz',X=X2,Z=Z2,ea=ea,eb=eb,na=na,nb=nb,NX=NX,NZ=NZ,**out); np.save('../tolls.npy',np.array(T,'f8')); L('roads',n0,'->',len(ids),'saved')
