"""Ferry network: mapped sea routes joined to car-accessible harbours, split at every port they call at; reports islands nobody can reach."""
import numpy as np,pyarrow.parquet as pq,pyarrow.compute as pc,shapely,shapely.ops,pickle,time,sys
from scipy.spatial import cKDTree
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from common import *
A=np.load('../net_a.npz'); na,nb_,cls,flag=A['na'],A['nb'],A['cls'],A['flag']; NX,NZ=A['NX'],A['NZ']; nn=len(NX); drv=(cls<=9); nc,lab=connected_components(coo_matrix((np.ones(drv.sum()),(na[drv],nb_[drv])),shape=(nn,nn)),directed=False); size=np.bincount(lab); print('road components over 200 nodes',(size>200).sum())
okn=np.zeros(nn,bool); m=(cls<=8)&((flag&3)==0); okn[na[m]]=True; okn[nb_[m]]=True; okn&=size[lab]>=12; ids=np.nonzero(okn)[0]; kn=cKDTree(np.column_stack([NX[ids],NZ[ids]]))
S=pq.read_table('../gr/segment.parquet',columns=['subtype','names','geometry']); S=S.filter(pc.equal(S['subtype'],'water')); g=shapely.from_wkb(S['geometry'].to_pylist()); nm=[(n or {}).get('primary') or '' for n in S['names'].to_pylist()]
D=pq.read_table('../raw/division.parquet'); D=D.filter(pc.and_(pc.equal(D['country'],'GR'),pc.equal(D['subtype'],'locality'))); c=shapely.get_coordinates(shapely.from_wkb(D['geometry'].to_pylist())); lx,lz=fwd(c[:,0],c[:,1]); LN=[(dict(n['common'] or []).get('en'),n['primary']) for n in D['names'].to_pylist()]; cl=D['class'].to_pylist(); kl=cKDTree(np.column_stack([lx,lz])); pop=D['population'].to_pylist()
L=[]
for q,n in zip(g,nm):
    if 'ρουαζ' in n or 'ruise' in n: continue
    for p in (q.geoms if q.geom_type=='MultiLineString' else [q]):
        a=np.array(p.coords); x,z=fwd(a[:,0],a[:,1]); L.append((np.column_stack([x,z]),n))
# extra real routes that the source lacks: (from, to) as lon/lat of the quays
X=[]
def ll(a,b): x,z=fwd(np.array([a,b]),np.array([0.,0.])); 
EXTRA=pickle.load(open('../extra_ferry.pkl','rb')) if len(sys.argv)>1 and sys.argv[1]=='x' else []
for a,b,n in EXTRA: x,z=fwd(np.array([a[0],b[0]]),np.array([a[1],b[1]])); L.append((np.column_stack([x,z]),n))
E=np.array([l[0][k] for l in L for k in(0,-1)]); d,i=kn.query(E); print('lines',len(L),'ends near a road <450 m',(d<450).sum(),'of',len(E))
# cluster harbour points
good=np.nonzero(d<600)[0]; P=E[good]; t=cKDTree(P); pr=t.query_pairs(420,output_type='ndarray'); k,pl=connected_components(coo_matrix((np.ones(len(pr)),(pr[:,0],pr[:,1])),shape=(len(P),len(P))),directed=False); port=[]
for q in range(k):
    m=good[pl==q]; e=m[np.argmin(d[m])]; pos=E[e]; node=ids[i[e]]; dd,ii=kl.query(pos,k=6); r=np.array([{'city':3.2,'town':2.2,'village':1.0,'hamlet':.7}.get(cl[w],.6) for w in ii]); w=ii[np.argmin(dd/r)]; port.append(dict(x=float(pos[0]),z=float(pos[1]),node=int(node),n=LN[w][1],e=LN[w][0] or '',m=len(m)))
print('ports',len(port)); PP=np.array([(p['x'],p['z']) for p in port]); kp=cKDTree(PP); F={}
for a,n in L:
    s=np.concatenate([[0],np.cumsum(np.hypot(*np.diff(a,axis=0).T))]); 
    if s[-1]<150: continue
    ls=shapely.linestrings(a); hit=[]
    for q in np.nonzero(shapely.distance(shapely.points(PP),ls)<330)[0]: hit.append((shapely.line_locate_point(ls,shapely.points(PP[q])),q))
    hit.sort()
    for (s0,p),(s1,q) in zip(hit,hit[1:]):
        if p==q or s1-s0<150: continue
        ln=shapely.get_coordinates(shapely.ops.substring(ls,s0,s1)) if hasattr(shapely,'ops') else None; key=(min(p,q),max(p,q)); 
        if p>q: ln=ln[::-1]
        if key not in F or s1-s0<F[key][0]: F[key]=(s1-s0,ln,n)
print('sea links',len(F)); a=np.array([port[k[0]]['node'] for k in F]); b=np.array([port[k[1]]['node'] for k in F]); LL=np.array([v[0] for v in F.values()])
nc2,l2=connected_components(coo_matrix((np.ones(drv.sum()+len(a)),(np.concatenate([na[drv],a]),np.concatenate([nb_[drv],b]))),shape=(nn,nn)),directed=False); main=np.bincount(l2).argmax(); un={}
al=np.unique(np.concatenate([na[drv],nb_[drv]])); dn,ni=cKDTree(np.column_stack([NX[al],NZ[al]])).query(np.column_stack([lx,lz])); ni=al[ni]
for q in range(len(lx)):
    if dn[q]<600 and l2[ni[q]]!=main: un.setdefault(int(l2[ni[q]]),[]).append((-(pop[q] or 0),LN[q][0] or LN[q][1],cl[q]))
r=sorted(un.items(),key=lambda v:sorted(v[1])[0][0]); print('isolated groups with localities',len(r)); 
for k_,v in r[:60]: v.sort(); print('  ',np.bincount(l2)[k_],[f'{w[1]}({-w[0]})' for w in v[:4]])
pickle.dump(dict(a=a,b=b,len=LL,ports=port,links=[(k[0],k[1],float(v[0]),np.round(shapely.get_coordinates(shapely.simplify(shapely.linestrings(v[1]),15))).astype(int),v[2]) for k,v in F.items()]),open('../ferry.pkl','wb'))

ISL=dict(Crete=(25.13,35.33),Rhodes=(28.22,36.44),Corfu=(19.92,39.62),Zakynthos=(20.90,37.79),Kefalonia=(20.49,38.18),Lefkada=(20.71,38.83),Ithaca=(20.72,38.365),Kos=(27.29,36.89),Mykonos=(25.33,37.445),Santorini=(25.43,36.42),Naxos=(25.38,37.10),Paros=(25.15,37.085),Syros=(24.94,37.44),Tinos=(25.16,37.54),Andros=(24.94,37.83),Milos=(24.44,36.73),Sifnos=(24.72,36.97),Ios=(25.28,36.72),Serifos=(24.51,37.155),Kythnos=(24.43,37.41),Kea=(24.34,37.64),Folegandros=(24.92,36.625),Sikinos=(25.13,36.69),Anafi=(25.77,36.35),Amorgos=(25.90,36.83),Kimolos=(24.57,36.79),Antiparos=(25.08,37.04),Donousa=(25.81,37.10),Schinoussa=(25.52,36.875),Iraklia=(25.455,36.85),Koufonisia=(25.60,36.935),Skiathos=(23.49,39.16),Skopelos=(23.73,39.12),Alonissos=(23.865,39.15),Skyros=(24.57,38.905),Chios=(26.135,38.37),Oinousses=(26.22,38.515),Psara=(25.565,38.54),Lesbos=(26.55,39.105),Lemnos=(25.065,39.875),AgiosEfstratios=(24.99,39.54),Samos=(26.97,37.755),Ikaria=(26.29,37.615),Fournoi=(26.48,37.577),Thassos=(24.71,40.78),Samothrace=(25.525,40.475),Kythira=(22.99,36.15),Antikythera=(23.31,35.87),Aegina=(23.43,37.745),Agistri=(23.35,37.71),Hydra=(23.465,37.35),Spetses=(23.155,37.265),Poros=(23.455,37.50),Salamina=(23.50,37.96),Kalymnos=(26.985,36.95),Leros=(26.85,37.13),Patmos=(26.545,37.31),Lipsi=(26.765,37.295),Arkoi=(26.735,37.38),Agathonisi=(26.97,37.46),Astypalaia=(26.355,36.545),Nisyros=(27.135,36.615),Tilos=(27.375,36.43),Symi=(27.84,36.615),Chalki=(27.615,36.22),Karpathos=(27.21,35.51),Kasos=(26.92,35.415),Kastellorizo=(29.59,36.15),Paxoi=(20.185,39.20),Antipaxoi=(20.23,39.155),Othonoi=(19.40,39.85),Erikousa=(19.58,39.89),Mathraki=(19.52,39.78),Meganisi=(20.76,38.66),Kalamos=(20.93,38.62),Kastos=(20.91,38.57),Gavdos=(24.09,34.84),Elafonisos=(22.98,36.51),Ammouliani=(23.92,40.33),Trizonia=(22.07,38.37),Telendos=(26.92,36.99),Pserimos=(27.13,36.93),Chrysi=(25.7,34.87))
bad=[]
for k_,(lo,la) in ISL.items():
    x,z=fwd(lo,la); d_=np.hypot(NX[al]-x,NZ[al]-z); q=np.argsort(d_)[:400]; q=q[d_[q]<4000]
    if len(q)==0: bad.append(k_+' (no road)'); continue
    c=np.bincount(l2[al[q]]).argmax(); 
    if c!=main: bad.append(f'{k_} ({np.bincount(l2)[c]} nodes)')
print('islands checked',len(ISL),'not reachable:',bad)
