"""Stage E: signals, stops, crossings, bus stops, mapped trees, pylons, services, place-name and direction signs, ports, search index."""
import numpy as np,pyarrow.parquet as pq,pyarrow.compute as pc,pyarrow as pa,shapely,pickle,time,unicodedata,re,json
from scipy.spatial import cKDTree
from common import *
t0=time.time(); L=lambda *a:print(*a,'%.0fs'%(time.time()-t0),flush=True); A=np.load('../net_a.npz'); X,Z,ea,eb,es,na,nb_,cls,flag,one,spd=[A[k] for k in('X','Z','ea','eb','es','na','nb','cls','flag','one','spd')]; NX,NZ=A['NX'],A['NZ']; C=np.load('../net_c.npz'); urb=C['urb']; hw=C['hw']; n=len(ea); NAMES,RN=pickle.load(open('../net_names.pkl','rb')); S=list(NAMES); IX={s:i for i,s in enumerate(S)}
def nid(s):
    if s not in IX: IX[s]=len(S); S.append(s)
    return IX[s]
P=[]                                                      # kind, par, x, z, name
def add(k,par,x,z,nm=0xffffffff): P.append((k,int(par)&255,float(x),float(z),int(nm)))
K=dict(SIGNAL=1,STOP=2,YIELD=3,CROSS=4,BUS=5,LAMP=6,TREE=7,TOWER=8,POLE=9,FUEL=10,PARK=11,HOTEL=12,FOOD=13,MARKET=14,PHARM=15,DEALER=16,WORK=17,TOWN=18,DIR=19,SPEED=20,PORT=21,BEACH=22,HIST=23,VIEW=24,BENCH=25,KIOSK=26,WIND=27,AIR=28,LIGHTH=29,SHRINE=30,KM=31,CURVE=32,TOLL=33)
def cen(T): g=shapely.from_wkb(T['geometry'].to_pylist()); c=shapely.get_coordinates(shapely.centroid(g)); x,z=fwd(c[:,0],c[:,1]); return g,x,z
def nm(v): return (v or {}).get('primary') or ''
def both(v):
    g=nm(v); c=dict((v or {}).get('common') or []); e=c.get('en') or ''; return g,e
T=pq.read_table('../gr/infrastructure.parquet',columns=['class','geometry','names']); I=dict(traffic_signals='SIGNAL',stop='STOP',give_way='YIELD',crossing='CROSS',bus_stop='BUS',power_tower='TOWER',parking='PARK',viewpoint='VIEW',bench='BENCH',ferry_terminal='PORT')
SE=[]                                                    # search: name, latin, kind, x, z, weight
for c,k in I.items():
    m=T.filter(pc.equal(T['class'],c)); g,x,z=cen(m); N=m['names'].to_pylist(); print(c,len(x),end='  ')
    for a in range(len(x)):
        s=nm(N[a]); add(K[k],0,x[a],z[a],nid(s) if s and k in('PARK','VIEW','PORT') else 0xffffffff)
        if k=='PORT' and s: SE.append((s,both(N[a])[1],'port',x[a],z[a],2000))
m=T.filter(pc.equal(T['class'],'generator')); 
T=pq.read_table('../gr/land.parquet',columns=['subtype','class','geometry','names','source_tags','elevation']); m=T.filter(pc.equal(T['class'],'tree')); g,x,z=cen(m); tg=[dict(v) if v else {} for v in m['source_tags'].to_pylist()]
def tk(t): s=(t.get('species','')+t.get('genus','')+t.get('taxon','')).lower(); return 1 if 'pinus' in s or t.get('leaf_type')=='needleleaved' else 2 if 'platan' in s else 3 if any(w in s for w in('phoenix','washingt','palm')) or 'palm' in t.get('leaf_type','') else 4 if 'olea' in s else 5 if 'cupress' in s else 0
for a in range(len(x)): add(K['TREE'],tk(tg[a]),x[a],z[a])
print('trees',len(x)); m=T.filter(pc.or_(pc.equal(T['class'],'beach'),pc.or_(pc.equal(T['class'],'peak'),pc.is_in(T['class'],pa.array(['island','volcano']))))); g,x,z=cen(m); c=m['class'].to_pylist(); N=m['names'].to_pylist(); ar=shapely.area(g)
for a in range(len(x)):
    s,e=both(N[a]); 
    if s: SE.append((s,e,{'beach':'beach','peak':'mountain','volcano':'mountain','island':'island'}[c[a]],x[a],z[a],3000+ar[a]*1e6 if c[a]=='island' else 60)); 
    if s and c[a]=='beach': add(K['BEACH'],0,x[a],z[a],nid(s))
T=pq.read_table('../gr/place.parquet',columns=['basic_category','names','confidence','brand','geometry']); bc=T['basic_category'].to_pylist(); cf=np.array(T['confidence'].to_pylist(),'f4'); PK=dict(gas_station='FUEL',hotel='HOTEL',lodging='HOTEL',private_lodging='HOTEL',restaurant='FOOD',casual_eatery='FOOD',cafe='FOOD',coffee_shop='FOOD',fast_food_restaurant='FOOD',bar='FOOD',food_and_beverage_store='MARKET',supermarket='MARKET',grocery_store='MARKET',pharmacy_and_drug_store='PHARM',auto_dealer='DEALER',automotive_service='WORK',vehicle_parts_store='WORK',historic_site='HIST',museum='HIST'); k=np.array([K.get(PK.get(b,''),0) for b in bc]); m=T.filter(pa.array((k>0)&(cf>.45))); k=k[(k>0)&(cf>.45)]; g,x,z=cen(m); N=m['names'].to_pylist(); BR=m['brand'].to_pylist()
seen=set()
for a in range(len(x)):
    s=nm(N[a])[:40]; b=nm((BR[a] or {}).get('names')); 
    if k[a]==K['FUEL']:
        q=(int(x[a]/45),int(z[a]/45)); 
        if q in seen: continue
        seen.add(q); s=b or (s if any(w in s.lower() for w in('shell','eko','bp','avin','revoil','jet','aegean','elin','cyclon','eteka','silk','kmoil','ελιν','αιγαιον','ετεκα','αβιν')) else 'ΚΑΥΣΙΜΑ')
    if k[a] in (K['WORK'],K['DEALER']) and not b: s='ΣΥΝΕΡΓΕΙΟ' if k[a]==K['WORK'] else 'ΑΥΤΟΚΙΝΗΤΑ'       # small firms are often a person's name
    add(k[a],0,x[a],z[a],nid(s))
    if k[a]==K['HIST'] and len(s)>5: SE.append((s,both(N[a])[1],'sight',x[a],z[a],40))
L('services',np.bincount(k))
D=pq.read_table('../raw/division.parquet'); g=D.filter(pc.equal(D['country'],'GR')); q,x,z=cen(g); st=g['subtype'].to_pylist(); cl=g['class'].to_pylist(); N=g['names'].to_pylist(); po=g['population'].to_pylist(); LO=[]
for a in range(len(x)):
    if st[a] in('locality','macrohood','neighborhood'):
        s,e=both(N[a]); 
        if not s: continue
        r={'city':0,'town':1,'village':2,'hamlet':3}.get(cl[a],4); w=(po[a] or [90000,9000,500,60,40][r]); LO.append((s,e,r,x[a],z[a],w)); SE.append((s,e,['city','town','village','hamlet','area'][r],x[a],z[a],w+[200000,20000,900,50,40][r]))
L('localities',len(LO)); loc=np.array([(l[3],l[4]) for l in LO if l[2]<4]); LL=[l for l in LO if l[2]<4]; kd=cKDTree(loc)
for x_,z_,h_,w_,k_,b_ in np.load('../tolls.npy'): add(K['TOLL'],round(np.arctan2(np.sin(h_),-np.cos(h_))/(2*np.pi)*256),x_,z_,nid('ΔΙΟΔΙΑ'))
# town-name signs where a rural road becomes a street
inc={}; 
bn=np.nonzero(np.bincount(np.concatenate([na[urb&(cls<=5)],nb_[urb&(cls<=5)]]),minlength=len(NX))&(np.bincount(np.concatenate([na[~urb&(cls<=5)],nb_[~urb&(cls<=5)]]),minlength=len(NX))>0))[0]; B=set(bn.tolist()); cnt=0; used={}
for e in np.nonzero(~urb&(cls>=2)&(cls<=5)&((flag&7)==0))[0]:
    for end,v in((0,na[e]),(1,nb_[e])):
        if v not in B or eb[e]-ea[e]<1: continue
        d,i=kd.query((NX[v],NZ[v]),k=4); best=None
        for dd,ii in zip(d,i):
            l=LL[ii]; R=[3600,2200,1100,600][l[2]]
            if dd<R and (best is None or dd/R<best[0]): best=(dd/R,l)
        if best is None: continue
        l=best[1]; key=(l[0],int(NX[v]/160),int(NZ[v]/160))
        if key in used: continue
        used[key]=1; a,b=(eb[e]-1,eb[e]) if end else (ea[e]+1,ea[e]); dx,dz=X[b]-X[a],Z[b]-Z[a]; u=np.hypot(dx,dz)
        if u<.5: continue
        hd=np.arctan2(dx/u,dz/u); add(K['TOWN'],round(hd/(2*np.pi)*256),X[b]-dx/u*min(4,u/2),Z[b]-dz/u*min(4,u/2),nid(l[0]+'\n'+(l[1] or '~'))); cnt+=1
L('town signs',cnt)
# speed limits
DEF=np.array([130,110,90,90,80,70,50,30,30,30,20]); lim=np.where(spd>0,spd,np.where(urb,50,DEF[cls])); inc=np.concatenate([na,nb_]); o=np.argsort(inc,kind='stable'); ino=np.searchsorted(inc[o],np.arange(len(NX)+1)); cnt=0
for e in np.nonzero((cls<=4)&(spd>0)&(eb-ea>=1)&((flag&3)==0))[0]:
    for d in(1,-1):
        if one[e]*d<0: continue
        v=na[e] if d>0 else nb_[e]; pv=[int(q%n) for q in o[ino[v]:ino[v+1]] if q%n!=e]; pv=[p for p in pv if cls[p]<=cls[e]+1 and cls[p]<=5]
        if not pv or min(abs(int(lim[p])-int(lim[e])) for p in pv)<5: continue
        a,b=(ea[e],ea[e]+1) if d>0 else (eb[e],eb[e]-1); dx,dz=X[b]-X[a],Z[b]-Z[a]; u=np.hypot(dx,dz)
        if u<1: continue
        f=min(u*.6,9); add(K['SPEED'],round(np.arctan2(dx,dz)/(2*np.pi)*256),X[a]+dx/u*f,Z[a]+dz/u*f,int(lim[e])); cnt+=1
L('speed signs',cnt)
# direction signs from the mapped destinations
Q=pq.read_table('../gr/segment.parquet',columns=['id','subtype','destinations']); Q=Q.filter(pc.is_valid(Q['destinations'])); ids=Q['id'].to_pylist(); ds=Q['destinations'].to_pylist(); full=pq.read_table('../gr/segment.parquet',columns=['id','subtype','class','subclass','road_flags']); 
CLN=set('motorway trunk primary secondary tertiary unclassified residential living_street service unknown track pedestrian'.split()); full=full.filter(pc.equal(full['subtype'],'road')); fc=full['class'].to_pylist(); sb=full['subclass'].to_pylist(); fl=full['road_flags'].to_pylist(); keep=np.array([(c in CLN) and s not in('sidewalk','crosswalk','cycle_crossing') and not (f and any(('is_abandoned' in v['values'] or 'is_under_construction' in v['values'] or 'is_indoor' in v['values']) for v in f)) for c,s,f in zip(fc,sb,fl)]); fid=np.array(full['id'].to_pylist())[keep]; SI={s:i for i,s in enumerate(fid)}; so=np.argsort(es,kind='stable'); s0=np.searchsorted(es[so],np.arange(len(fid)+1)); cnt=0
GRK=re.compile('[\u0370-\u03ff\u1f00-\u1fff]')
def ends(i): r=so[s0[i]:s0[i+1]]; return (r[0],r[-1]) if len(r) else (None,None)
for a in range(len(ids)):
    i=SI.get(ids[a]); 
    if i is None: continue
    e0,e1=ends(i)
    if e0 is None or cls[e0]>5: continue
    side={}
    for r in ds[a]:
        j=SI.get(r['to_segment_id']); 
        if j is None: continue
        t0_,t1_=ends(j); 
        if t0_ is None: continue
        A0=(X[ea[e0]],Z[ea[e0]]); A1=(X[eb[e1]],Z[eb[e1]]); Tn=[(X[ea[t0_]],Z[ea[t0_]],X[min(ea[t0_]+1,eb[t0_])],Z[min(ea[t0_]+1,eb[t0_])]),(X[eb[t1_]],Z[eb[t1_]],X[max(eb[t1_]-1,ea[t1_])],Z[max(eb[t1_]-1,ea[t1_])])]
        best=min(((np.hypot(E[0]-t[0],E[1]-t[1]),k,t) for k,E in((0,A0),(1,A1)) for t in Tn),key=lambda q:q[0])
        if best[0]>2: continue
        k,t=best[1],best[2]; lb=[l['value'] for l in (r['labels'] or []) if l['value']]; gk=[l for l in lb if GRK.search(l)]; la=[l for l in lb if not GRK.search(l)]
        if not gk: continue
        if k==1: hx,hz=X[eb[e1]]-X[eb[e1]-1],Z[eb[e1]]-Z[eb[e1]-1]
        else: hx,hz=X[ea[e0]]-X[ea[e0]+1],Z[ea[e0]]-Z[ea[e0]+1]
        tx,tz=t[2]-t[0],t[3]-t[1]; ang=np.degrees(np.arctan2(hx*tz-hz*tx,hx*tx+hz*tz)); ar='→' if ang>35 else('←' if ang<-35 else '↑'); w=side.setdefault(k,{}).setdefault(ar,[]) 
        for q in range(min(2,len(gk))): 
            s=gk[q]+('  '+la[q] if q<len(la) else '')
            if s not in w: w.append(s)
    for k,w in side.items():
        e=e1 if k else e0; tot=np.hypot(np.diff(X[ea[e]:eb[e]+1]),np.diff(Z[ea[e]:eb[e]+1])); 
        if len(tot)<1: continue
        c=np.concatenate([[0],np.cumsum(tot)]); back=min(45 if cls[e]>1 else 120,c[-1]*.75); s=c[-1]-back if k else back; q=max(1,int(np.searchsorted(c,s))); q=min(q,len(c)-1); u=(s-c[q-1])/max(c[q]-c[q-1],1e-6); x=X[ea[e]+q-1]+(X[ea[e]+q]-X[ea[e]+q-1])*u; z=Z[ea[e]+q-1]+(Z[ea[e]+q]-Z[ea[e]+q-1])*u; dx,dz=X[ea[e]+q]-X[ea[e]+q-1],Z[ea[e]+q]-Z[ea[e]+q-1]; 
        if not k: dx,dz=-dx,-dz
        txt='\n'.join(ar+' '+s_ for ar in '↑←→' for s_ in w.get(ar,[])[:2]); add(K['DIR'],round(np.arctan2(dx,dz)/(2*np.pi)*256),x,z,nid(('G' if cls[e]==0 else 'B')+txt)); cnt+=1
L('direction signs',cnt)
P=np.array(P,dtype=[('k','u1'),('p','u1'),('x','f8'),('z','f8'),('n','u4')]); np.save('../points.npy',P); pickle.dump((S,SE),open('../names.pkl','wb')); L('points',len(P),'names',len(S),'search',len(SE)); print({k:int((P['k']==v).sum()) for k,v in K.items()})
