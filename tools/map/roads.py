"""Stage A: Overture/OSM segments -> split edges with attributes. Output ../net_a.npz + names."""
import numpy as np,pyarrow.parquet as pq,pyarrow.compute as pc,pyarrow as pa,shapely,numba as nb,time,pickle,re
from common import *
t0=time.time(); L=lambda *a:print(*a,'%.0fs'%(time.time()-t0),flush=True)
T=pq.read_table('../gr/segment.parquet',columns=['subtype','class','subclass','geometry','names','connectors','routes','road_surface','road_flags','speed_limits','access_restrictions','level_rules','width_rules','subclass_rules'])
T=T.filter(pc.equal(T['subtype'],'road')).combine_chunks()
CL=dict(motorway=0,trunk=1,primary=2,secondary=3,tertiary=4,unclassified=5,residential=6,living_street=7,service=8,unknown=8,track=9,pedestrian=10)
c=np.array([CL.get(k,99) for k in T['class'].to_pylist()],'i4'); sub=np.array([s or '' for s in T['subclass'].to_pylist()])
fl=T['road_flags'].to_pylist(); ab=np.array([bool(r) and any(('is_abandoned' in v['values'] or 'is_under_construction' in v['values'] or 'is_indoor' in v['values']) for v in r) for r in fl]); keep=(c<99)&~ab&~np.isin(sub,['sidewalk','crosswalk','cycle_crossing']); T=T.filter(pa.array(keep)).combine_chunks(); c=c[keep]; sub=sub[keep]; fl=[f for f,k in zip(fl,keep) if k]; n=len(c); L('segments',n)
g=shapely.from_wkb(T['geometry'].to_numpy()); xy,gi=shapely.get_coordinates(g,return_index=True); X,Z=fwd(xy[:,0],xy[:,1]); off=np.searchsorted(gi,np.arange(n+1)); L('points',len(X))
# connectors
cn=T['connectors'].combine_chunks(); co=np.asarray(cn.offsets); cv=cn.values if len(cn.values)==co[-1] else cn.flatten(); ids=cv.field('connector_id').dictionary_encode(); cid=ids.indices.to_numpy(False).astype('i8'); at=cv.field('at').to_numpy(False); co=co-co[0]; nid=int(cid.max())+1; L('connectors',nid)
use=np.bincount(cid,minlength=nid)
S=np.zeros(len(X)); d=np.hypot(np.diff(X),np.diff(Z)); d[np.nonzero(np.diff(gi))[0]]=0; S[1:]=np.cumsum(d); S-=S[off[:-1]][gi]; SL=S[off[1:]-1]      # chainage
flag=np.zeros(n,'u4'); spd=np.zeros(n,'u1'); wid=np.zeros(n,'f4'); one=np.zeros(n,'i1'); cuts=[]     # flags: 1 bridge 2 tunnel 4 link 8 unpaved 16 roundabout 32 private 64 paving stones 128 covered 256 driveway/aisle
rng={}                                                    # per segment: list of (a,b,bits,level)
for i,r in enumerate(fl):
    if r:
        for v in r:
            b=(1 if 'is_bridge' in v['values'] else 0)|(2 if 'is_tunnel' in v['values'] else 0)|(4 if 'is_link' in v['values'] else 0)|(128 if 'is_covered' in v['values'] else 0)
            if b==0: continue
            w=v['between']; 
            if w is None or (w[0]<=1e-6 and w[1]>=1-1e-6): flag[i]|=b
            else: rng.setdefault(i,[]).append((w[0],w[1],b,0))
for i,r in enumerate(T['level_rules'].to_pylist()):
    if r:
        for v in r:
            if v['value']: w=v['between'] or [0.,1.]; rng.setdefault(i,[]).append((w[0],w[1],0,v['value']))
for i,r in enumerate(T['subclass_rules'].to_pylist()):
    if r and any(v['value']=='link' for v in r): flag[i]|=4
flag[sub=='link']|=4; flag[np.isin(sub,['driveway','parking_aisle'])]|=256
for i,r in enumerate(T['speed_limits'].to_pylist()):
    if r:
        for v in r:
            m=v['max_speed']
            if m and m['unit']=='km/h' and not v.get('when'): spd[i]=max(spd[i],min(130,m['value']))
for i,r in enumerate(T['road_surface'].to_pylist()):
    if r: v=r[0]['value']; flag[i]|=8 if v in('unpaved','gravel','dirt') else (64 if v=='paving_stones' else (1024 if v=='paved' else 0))
for i,r in enumerate(T['width_rules'].to_pylist()):
    if r: wid[i]=min(30,max(v['value'] for v in r))
for i,r in enumerate(T['access_restrictions'].to_pylist()):
    if r:
        for v in r:
            w=v.get('when') or {}; 
            if v['access_type']=='denied' and w.get('heading') and not w.get('mode') and not w.get('using') and v.get('between') is None: one[i]=1 if w['heading']=='backward' else -1
            elif v['access_type']=='denied' and not w: flag[i]|=32
L('attributes')
nm=T['names'].combine_chunks(); pr=nm.field('primary').dictionary_encode(); NAMES=pr.dictionary.to_pylist(); nix=pr.indices.fill_null(-1).to_numpy(False).astype('i4')
REF={}; rix=np.full(n,-1,'i4'); RN=[]; PRI={'GR:motorway':0,'GR:national':1,'e-road':2,'GR:national_old':3}
for i,r in enumerate(T['routes'].to_pylist()):
    if r:
        q=[(PRI.get(v['network'],9 if not str(v['network']).startswith('GR:prov') else 5),v['ref'],v['network']) for v in r if v['ref']]
        if q:
            a=sorted(set(q),key=lambda e:(e[0],e[1])); m=[e[1].replace('ΕΟ','ΕΟ') for e in a if e[0]<=1][:1]; e2=[e[1].replace(' ','') for e in a if e[0]==2][:1]; s=' '.join(m+e2) or a[0][1]
            if s not in REF: REF[s]=len(RN); RN.append(s)
            rix[i]=REF[s]
L('names',len(NAMES),'refs',len(RN),RN[:30])
# split positions
@nb.njit
def splits(n,off,S,SL,co,cid,at,use,rs,ra):              # nearest vertex for each shared connector, plus range ends inserted by chainage
    ex=np.full(len(S),-1,np.int64)
    for i in range(n):
        a=off[i]; b=off[i+1]-1
        for k in range(co[i],co[i+1]):
            s=at[k]*SL[i]; lo=a; hi=b
            while lo<hi:
                m=(lo+hi)>>1
                if S[m]<s: lo=m+1
                else: hi=m
            if lo>a and abs(S[lo-1]-s)<abs(S[lo]-s): lo-=1
            if use[cid[k]]>1 or lo==a or lo==b: ex[lo]=cid[k]
    return ex
ex=splits(n,off,S,SL,co,cid,at,use,0,0); miss=((ex[off[:-1]]<0)|(ex[off[1:]-1]<0)).sum(); L('ends without connector',miss)
# insert vertices at bridge/tunnel ends
ins=[]; cut2=[]
for i,r in rng.items():
    a,b=off[i],off[i+1]-1; P=sorted({round(v,7) for w in r for v in w[:2] if 1e-6<v<1-1e-6})
    for f in P:
        s=f*SL[i]; k=a+int(np.searchsorted(S[a:b+1],s))
        if abs(S[k]-s)<1.0: cut2.append(k)
        elif k>a and abs(S[k-1]-s)<1.0: cut2.append(k-1)
        else: u=(s-S[k-1])/(S[k]-S[k-1]); ins.append((k,X[k-1]+(X[k]-X[k-1])*u,Z[k-1]+(Z[k]-Z[k-1])*u,s,i))
nn=nid
for k in cut2:
    if ex[k]<0: ex[k]=nn; nn+=1
if ins:
    ins.sort(); K=np.array([q[0] for q in ins]); X=np.insert(X,K,[q[1] for q in ins]); Z=np.insert(Z,K,[q[2] for q in ins]); S=np.insert(S,K,[q[3] for q in ins]); gi=np.insert(gi,K,[q[4] for q in ins]); ex=np.insert(ex,K,np.arange(nn,nn+len(ins))); nn+=len(ins); off=np.searchsorted(gi,np.arange(n+1))
bad=np.nonzero(ex[off[:-1]]<0)[0]; ex[off[bad]]=np.arange(nn,nn+len(bad)); nn+=len(bad); bad=np.nonzero(ex[off[1:]-1]<0)[0]; ex[off[bad+1]-1]=np.arange(nn,nn+len(bad)); nn+=len(bad)
sp=np.nonzero(ex>=0)[0]; seg=gi[sp]; same=seg[:-1]==seg[1:]; ea=sp[:-1][same]; eb=sp[1:][same]; es=gi[ea]; ok=(S[eb]-S[ea])>.05; L('edges',len(ea),'tiny dropped',(~ok).sum())
# contract tiny edges
par=np.arange(nn)
def root(a):
    while par[a]!=a: par[a]=par[par[a]]; a=par[a]
    return a
for a,b in zip(ex[ea[~ok]],ex[eb[~ok]]): par[root(int(a))]=root(int(b))
R=np.array([root(int(a)) for a in range(nn)]) if (~ok).any() else par; ea,eb,es=ea[ok],eb[ok],es[ok]; na=R[ex[ea]]; nb_=R[ex[eb]]
f=flag[es].copy(); lev=np.zeros(len(es),'i1'); mid=(S[ea]+S[eb])/2/SL[es]; order=np.argsort(es,kind='stable'); st=np.searchsorted(es[order],np.arange(n+1))
for i,r in rng.items():
    for k in order[st[i]:st[i+1]]:
        for w in r:
            if w[0]<=mid[k]<=w[1]: f[k]|=w[2]; lev[k]=w[3] or lev[k]
u,inv_=np.unique(np.concatenate([na,nb_]),return_inverse=True); m=len(na); na,nb_=inv_[:m],inv_[m:]
NX=np.zeros(len(u)); NZ=np.zeros(len(u)); NX[na]=X[ea]; NZ[na]=Z[ea]; NX[nb_]=X[eb]; NZ[nb_]=Z[eb]
ln=S[eb]-S[ea]; cc=c[es]
for k,v in CL.items(): print('  %-14s %7d edges %8.0f km'%(k,(cc==v).sum(),ln[cc==v].sum()/1000)) if k!='unknown' else None
print('total km',ln.sum()/1000,'nodes',len(u),'bridges',((f&1)>0).sum(),'tunnels',((f&2)>0).sum(),'levels',np.unique(lev,return_counts=True))
np.savez('../net_a.npz',X=X,Z=Z,ea=ea,eb=eb,es=es,na=na,nb=nb_,NX=NX,NZ=NZ,cls=cc.astype('u1'),flag=f,lev=lev,spd=spd[es],wid=wid[es],one=one[es],name=nix[es],ref=rix[es]); pickle.dump((NAMES,RN),open('../net_names.pkl','wb')); L('saved')
