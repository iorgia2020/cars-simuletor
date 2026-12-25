"""Stage A2: repairs of the road network before the heights are made. ../net_a0.npz -> ../net_a1.npz
1. Bridges and tunnels reach at least from one border of the crossing road to the other.
2. Dead ends that lie on another road of the same level are joined to it.
3. One-way streets without a way out or in: small ones are opened in both directions."""
import numpy as np, numba as nb, time, sys
from segs import crossings, cells_of, CELL
t0=time.time(); L=lambda *a:print(*a,'%.0fs'%(time.time()-t0),flush=True)
A=dict(np.load('../net_a0.npz')); X,Z,ea,eb,na,nb_,cls,flag,lev,one=[A[k] for k in('X','Z','ea','eb','na','nb','cls','flag','lev','one')]; na,nb_=na.astype('i8').copy(),nb_.astype('i8').copy(); flag=flag.copy(); lev=lev.copy(); one=one.copy(); NX,NZ=A['NX'].copy(),A['NZ'].copy(); n=len(ea); hw=np.load('../net_c0.npz')['hw']
CS=np.concatenate([[0],np.cumsum(np.hypot(np.diff(X),np.diff(Z)))]); ln=CS[eb]-CS[ea]; eff=np.where(lev!=0,lev,np.where(flag&2,-1,np.where(flag&1,1,0))).astype(int)
inc={}                                                                       # edges at the nodes that matter
def around():
    o=np.argsort(np.concatenate([na,nb_]),kind='stable'); k=np.concatenate([na,nb_])[o]; return o%n,np.searchsorted(k,np.arange(len(NX)+1))
IE,IN=around(); at=lambda v: IE[IN[v]:IN[v+1]]
P={}                                                                         # changed middle lines
line=lambda e: P[e] if e in P else np.column_stack([X[ea[e]:eb[e]+1],Z[ea[e]:eb[e]+1]])
length=lambda p: float(np.hypot(*np.diff(p,axis=0).T).sum())
def cut(p,s):                                                                # the line up to s and the rest
    d=np.hypot(*np.diff(p,axis=0).T); c=np.concatenate([[0],np.cumsum(d)]); k=min(max(int(np.searchsorted(c,s,'right'))-1,0),len(d)-1); u=(s-c[k])/max(d[k],1e-9); q=p[k]+(p[k+1]-p[k])*u
    a=[p[:k+1]] + ([q[None]] if u>1e-4 else []); b=([q[None]] if u<1-1e-4 else [])+[p[k+1:]]; return np.concatenate(a),np.concatenate(b)
# ---- 1
E,F,PT,S,U=crossings(X,Z,ea,eb,na,nb_); L('crossings',len(E)); sE=CS[S[:,0]]+(CS[S[:,0]+1]-CS[S[:,0]])*U[:,0]-CS[ea[E]]; sF=CS[S[:,1]]+(CS[S[:,1]+1]-CS[S[:,1]])*U[:,1]-CS[ea[F]]
D=lambda s: np.column_stack([X[s+1]-X[s],Z[s+1]-Z[s]])/np.maximum(np.hypot(X[s+1]-X[s],Z[s+1]-Z[s]),1e-9)[:,None]
a_,b_=D(S[:,0]),D(S[:,1]); sn=np.maximum(np.abs(a_[:,0]*b_[:,1]-a_[:,1]*b_[:,0]),.2); cs=np.abs((a_*b_).sum(1)); want={}
for a,b,s in ((E,F,sE),(F,E,sF)):
    up=eff[a]>eff[b]; k=np.nonzero((eff[a]!=eff[b])&np.where(up,(flag[a]&1)>0,(flag[a]&2)>0))[0]
    for i in k:
        r=min((hw[b[i]]+(1.0 if up[i] else 1.7))/sn[i]+hw[a[i]]*cs[i]/sn[i],30.); e=int(a[i])
        for side,sh in ((0,r-s[i]),(1,s[i]+r-ln[e])):
            if sh>.3: want[(e,side)]=max(want.get((e,side),0.),float(sh))
L('ends that are too short',len(want)); done=stuck=whole=0
for (e,side),sh in sorted(want.items(),key=lambda q:-q[1]):
    kind=int(flag[e]&3); lv=lev[e]
    for step in range(6):
        v=int(nb_[e] if side else na[e]); q=[int(c) for c in at(v) if c!=e]
        if len(q)!=1: stuck+=1; break
        c=q[0]; first=na[c]==v
        if na[c]==nb_[c]: stuck+=1; break
        p=line(c); p=p if first else p[::-1]; l=length(p)
        if flag[c]&3:                                                        # the bridge goes on
            if (flag[c]&3)!=kind or sh<=l: break
            sh-=l; e=c; side=1 if first else 0; continue
        if sh>l-2.5:                                                         # this piece belongs to it completely
            flag[c]|=kind; lev[c]=lv; whole+=1; sh-=l; e=c; side=1 if first else 0
            if sh<.3: break
            continue
        x,y=cut(p,sh); w=line(e); w=np.concatenate([w,x[1:]]) if side else np.concatenate([x[1:][::-1],w]); P[e]=w; P[c]=y if first else y[::-1]; NX[v],NZ[v]=y[0]; done+=1; break
L('moved',done,'whole pieces',whole,'at a junction, left as they are',stuck)
# ---- 2
deg=np.bincount(na,minlength=len(NX))+np.bincount(nb_,minlength=len(NX)); de=np.nonzero(((deg[na]==1)|(deg[nb_]==1))&(cls<=8)&((flag&3)==0)&(na!=nb_))[0]
x0=int(X.min()//CELL); z0=int(Z.min()//CELL); nx=int(X.max()//CELL)-x0+1; key,seg,own=cells_of(X,Z,ea,eb,x0,z0,nx); o=np.argsort(key,kind='stable'); key,seg,own=key[o],seg[o],own[o]
ends=np.concatenate([np.column_stack([de[deg[na[de]]==1],na[de[deg[na[de]]==1]]]),np.column_stack([de[deg[nb_[de]]==1],nb_[de[deg[nb_[de]]==1]]])]); L('dead ends',len(ends))
@nb.njit(parallel=True)
def near(ends,NX,NZ,key,seg,own,X,Z,x0,z0,nx,na,nb_,cls,flag,eff,hw):
    m=len(ends); best=np.full(m,1e9); who=np.full(m,-1,np.int64); sg=np.zeros(m,np.int64); uu=np.zeros(m)
    for i in nb.prange(m):
        e=ends[i,0]; v=ends[i,1]; x=NX[v]; z=NZ[v]
        for b in range(int((z-8)//CELL-z0),int((z+8)//CELL-z0)+1):
            for a in range(int((x-8)//CELL-x0),int((x+8)//CELL-x0)+1):
                k=b*nx+a; j=np.searchsorted(key,k)
                while j<len(key) and key[j]==k:
                    f=own[j]; q=seg[j]; j+=1
                    if f==e or cls[f]>8 or flag[f]&3 or eff[f]!=eff[e]: continue
                    w=na[e]+nb_[e]-v
                    if na[f]==w or nb_[f]==w: continue                         # the next street of the same corner
                    dx=X[q+1]-X[q]; dz=Z[q+1]-Z[q]; l=dx*dx+dz*dz
                    if l<1e-9: continue
                    u=min(1.,max(0.,((x-X[q])*dx+(z-Z[q])*dz)/l)); d=((x-X[q]-dx*u)**2+(z-Z[q]-dz*u)**2)**.5
                    if d-hw[f]<best[i]-0: best[i]=d-hw[f]; who[i]=f; sg[i]=q; uu[i]=u
    return best,who,sg,uu
gap,who,sg,uu=near(ends,NX,NZ,key,seg,own,X,Z,x0,z0,nx,na,nb_,cls,flag,eff,hw); hit=np.nonzero((who>=0)&(gap<.4))[0]; L('dead ends on another road',len(hit),'by class',np.bincount(cls[ends[hit,0]],minlength=9))
CUT={}; merged=0; mv={}
def root(v):
    while v in mv: v=mv[v]
    return v
for i in hit:
    e,v=int(ends[i,0]),int(ends[i,1]); f=int(who[i])
    if f in P or e in P: continue
    s=float(CS[sg[i]]+(CS[sg[i]+1]-CS[sg[i]])*uu[i]-CS[ea[f]]); q=X[sg[i]]+(X[sg[i]+1]-X[sg[i]])*uu[i],Z[sg[i]]+(Z[sg[i]+1]-Z[sg[i]])*uu[i]
    if s<1.5 or s>ln[f]-1.5: w=int(na[f] if s<1.5 else nb_[f]); q=NX[w],NZ[w]; mv[v]=w if root(w)!=v else mv.get(v,v); merged+=1
    else: CUT.setdefault(f,[]).append((s,v))
    if mv.get(v)==v: del mv[v]
    p=line(e).copy(); at0=na[e]==v; k=0 if at0 else -1
    if np.hypot(p[k][0]-q[0],p[k][1]-q[1])>.05: p=np.concatenate([[q],p]) if at0 else np.concatenate([p,[q]]); P[e]=p
    NX[v],NZ[v]=q
L('roads that get a new junction',len(CUT),'joined to an end',merged)
extra=[]; keys=('cls','flag','lev','spd','wid','one','name','ref','es'); V={k:(flag if k=='flag' else lev if k=='lev' else one if k=='one' else A[k]) for k in keys}; src=list(range(n)); nn_a=list(na); nn_b=list(nb_)
for f,q in CUT.items():
    q.sort(); p=line(f); v0=int(na[f]); s0=0.; keep=True; last=int(nb_[f]); use=[]
    for s,v in q:
        if s-s0<1.0 and not keep: mv[v]=pv; continue                           # two dead ends at the same place
        a,p=cut(p,s-s0); use.append((v0,v,a)); v0=v; s0=s; keep=False; pv=v
    use.append((v0,last,p))
    for k,(a,b,l) in enumerate(use):
        l=l.copy()
        if k: l[0]=NX[a],NZ[a]
        if k<len(use)-1: l[-1]=NX[b],NZ[b]
        if k==0: P[f]=l; nn_a[f]=a; nn_b[f]=b
        else: src.append(f); nn_a.append(a); nn_b.append(b); P[len(src)-1]=l
src=np.array(src); na=np.array([root(v) for v in nn_a]) if mv else np.array(nn_a); nb_=np.array([root(v) for v in nn_b]) if mv else np.array(nn_b); V={k:V[k][src].copy() for k in keys}; m=len(src); L('roads',n,'->',m)
# ---- the arrays again, every road with its own points
cnt=np.where(np.arange(m)<n,(eb-ea+1)[np.minimum(np.arange(m),n-1)],0)
for e,p in P.items(): cnt[e]=len(p)
off=np.concatenate([[0],np.cumsum(cnt)]); fresh=np.ones(m,bool); fresh[n:]=False; fresh[list(P)]=False; k=np.nonzero(fresh)[0]; rep=np.repeat(k,cnt[k]); idx=np.arange(len(rep))-np.repeat(np.concatenate([[0],np.cumsum(cnt[k])[:-1]]),cnt[k]); X2=np.empty(off[-1]); Z2=np.empty(off[-1]); X2[off[rep]+idx]=X[ea[rep]+idx]; Z2[off[rep]+idx]=Z[ea[rep]+idx]
for e,p in P.items(): X2[off[e]:off[e+1]]=p[:,0]; Z2[off[e]:off[e+1]]=p[:,1]
ea,eb=off[:-1],off[1:]-1; ln=np.zeros(m); CS=np.concatenate([[0],np.cumsum(np.hypot(np.diff(X2),np.diff(Z2)))]); ln=CS[eb]-CS[ea]
u,inv=np.unique(np.concatenate([na,nb_]),return_inverse=True); na,nb_=inv[:m],inv[m:]; NX,NZ=NX[u],NZ[u]; X2[ea]=NX[na]; Z2[ea]=NZ[na]; X2[eb]=NX[nb_]; Z2[eb]=NZ[nb_]; L('nodes',len(u))
# ---- 3
@nb.njit
def components(n,st,to):                                                     # Tarjan without recursion
    idx=np.full(n,-1,np.int64); low=np.zeros(n,np.int64); comp=np.full(n,-1,np.int64); stack=[0]; stack.pop(); on=np.zeros(n,np.uint8); c=0; t=0
    for r in range(n):
        if idx[r]>=0: continue
        call=[(r,st[r])]; idx[r]=low[r]=t; t+=1; stack.append(r); on[r]=1
        while call:
            v,i=call.pop()
            if i<st[v+1]:
                call.append((v,i+1)); w=to[i]
                if idx[w]<0: idx[w]=low[w]=t; t+=1; stack.append(w); on[w]=1; call.append((w,st[w]))
                elif on[w]: low[v]=min(low[v],idx[w])
            else:
                if low[v]==idx[v]:
                    while True:
                        w=stack.pop(); on[w]=0; comp[w]=c
                        if w==v: break
                    c+=1
                if call: p=call[-1][0]; low[p]=min(low[p],low[v])
    return comp
def scc(one):
    use=V['cls']<=8; f=use&(one>=0); b=use&(one<=0); fr=np.concatenate([na[f],nb_[b]]); to=np.concatenate([nb_[f],na[b]]); o=np.argsort(fr,kind='stable'); return components(len(NX),np.searchsorted(fr[o],np.arange(len(NX)+1)),to[o])
one=V['one']; opened=0
for r in range(12):
    comp=scc(one); size=np.bincount(comp); bad=(V['cls']<=8)&(one!=0)&(comp[na]!=comp[nb_]); small=bad&(V['cls']>=3)&((V['flag']&16)==0); L('one-way roads between separate parts',int(bad.sum()),'by class',np.bincount(V['cls'][bad],minlength=9))
    if not small.any(): break
    one[small]=0; opened+=int(small.sum())
L('opened in both directions',opened)
np.savez('../net_a1.npz',X=X2,Z=Z2,ea=ea,eb=eb,es=V['es'],na=na,nb=nb_,NX=NX,NZ=NZ,cls=V['cls'],flag=V['flag'],lev=V['lev'],spd=V['spd'],wid=V['wid'],one=one,name=V['name'],ref=V['ref']); L('saved')
