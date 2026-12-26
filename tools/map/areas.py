"""Stage D4: the ground of towns: squares, pedestrian areas, lawns, parks, sports grounds, mapped in OpenStreetMap, as outlines behind the parking areas in ../park.npz. use: 12 parking asphalt, 13 parking gravel,
14 slabs of concrete, 15 marble, 16 cobbles, 17 lawn, 18 beaten earth or gravel, 19 ground of a park, 21 football, 22 basketball and other courts, 23 tennis. Marks houses that stand on them: ../bld_x.npy
Points of tree rows: ../rows.npy"""
import numpy as np,shapely,pickle,time
from common import *
t0=time.time(); L=lambda *a:print(*a,'%.0fs'%(time.time()-t0),flush=True)
A=pickle.load(open('../osm/areas.pkl','rb')); L('areas',len(A)); LOOSE={'ground','gravel','fine_gravel','compacted','dirt','earth','sand','unpaved','pebblestone','clay','woodchips'}
K=[]; U=[]; S=[]
def kind(t):
    s=t.get('surface',''); g=lambda k:t.get(k,'')
    if g('leisure')=='pitch' or g('leisure')=='track':
        p=g('sport'); return 21 if 'soccer' in p or 'football' in p or 'rugby' in p else 23 if 'tennis' in p and 'table' not in p else 22 if 'basket' in p or 'volley' in p or 'handball' in p or 'multi' in p else (17 if s=='grass' else 18 if s in LOOSE else 22) if g('leisure')=='pitch' else 0
    if g('place')=='square' or g('highway')=='pedestrian' or g('area:highway') in('pedestrian','footway','traffic_island') or g('leisure')=='outdoor_seating' or (g('man_made')=='bridge' and 0):
        return 17 if s=='grass' else 18 if s in LOOSE else 16 if s in('sett','cobblestone','unhewn_cobblestone') else 15 if s=='marble' else 14
    if g('landuse') in('grass','village_green','flowerbed') or g('leisure')=='garden' or g('golf') in('green','tee','fairway'): return 17
    if g('leisure')=='park' or g('landuse')=='recreation_ground': return 19
    if g('leisure')=='playground': return 18
    return 0
for ty,i,t,w in A:
    if w[1] not in(3,6): continue
    k=kind(t)
    if k: K.append(w); U.append(k)
g=shapely.from_wkb(np.array(K,object)); g=shapely.transform(g,lambda a:np.column_stack(fwd(a[:,0],a[:,1]))); g,ix=shapely.get_parts(g,return_index=True); U=np.array(U,'u1')[ix]; bad=~shapely.is_valid(g); g[bad]=shapely.buffer(g[bad],0); ar=shapely.area(g); ok=(ar>22)&(ar<400000)&(shapely.get_type_id(g)==3); g,U,ar=g[ok],U[ok],ar[ok]; L('outlines',len(g),np.bincount(U))
# houses on squares and sports grounds that nobody has mapped as houses: shadows and trees that a computer took for roofs
B=np.load('../bld_a.npz'); cen=B['cen']; o=np.concatenate([[0],np.cumsum(B['nv'].astype('i8'))]); m=np.isin(U,(14,15,16,21,22,23)); T_=shapely.STRtree(g[m]); q=T_.query(shapely.points(cen),predicate='within'); h=np.unique(q[0]); plain=(B['hm'][h]==0)&(B['ar'][h]>30)&~np.isin(B['use'][h],(4,9,11)); gone=np.zeros(len(cen),bool); gone[h[plain]]=True; drawn=np.load('../bld_o.npy'); m=np.isin(U,(14,15,16,17,19,21,22,23)); q=shapely.STRtree(g[m]).query(shapely.points(cen),predicate='within')[0]; far=np.zeros(len(cen),bool); far[q]=True; gone|=far&~drawn
try:
    S_=np.load('../sites.npz'); so=np.concatenate([[0],np.cumsum(S_['nv'])]); sp=shapely.buffer(shapely.make_valid(np.array([shapely.Polygon(S_['xy'][so[k]:so[k+1]]) for k in range(len(S_['nv']))])),45); near=np.zeros(len(cen),bool); near[shapely.STRtree(sp).query(shapely.points(cen),predicate='within')[0]]=True; gone|=near&~drawn
except FileNotFoundError: pass
np.save('../bld_x.npy',gone); L('houses on squares and courts',len(h),'taken away with what a computer has drawn on lawns and beside sights',int(gone.sum()))
P=np.load('../park.npz'); PX=P['xy']; sel=P['use']<14; no=np.concatenate([[0],np.cumsum(P['nv'])]); XY=[PX[no[k]:no[k+1]] for k in np.nonzero(sel)[0]]; N=list(P['nv'][sel]); C=list(P['cen'][sel]); US=list(P['use'][sel]); BA=list(P['bays'][sel])
g=shapely.simplify(g,.25)
for q,u in zip(g,U):
    if q.is_empty or q.geom_type!='Polygon': continue
    x0,z0,x1,z1=q.bounds; r_=q.minimum_rotated_rectangle; c=np.asarray(r_.exterior.coords) if r_.geom_type=='Polygon' else None
    for j in range(int((z0-OZ)//T),int((z1-OZ)//T)+1):
        for i in range(int((x0-OX)//T),int((x1-OX)//T)+1):
            r=q if (x0>=OX+i*T and x1<=OX+i*T+T and z0>=OZ+j*T and z1<=OZ+j*T+T) else shapely.intersection(q,shapely.box(OX+i*T-1,OZ+j*T-1,OX+i*T+T+1,OZ+j*T+T+1))
            for s in (r.geoms if hasattr(r,'geoms') else [r]):
                if s.geom_type!='Polygon' or s.area<20: continue
                e=np.array(s.exterior.coords); a=np.sum(e[:-1,0]*e[1:,1]-e[1:,0]*e[:-1,1]); e=e if a>0 else e[::-1]
                while len(e)>240: e=np.concatenate([e[:-1][::2],e[:-1][:1]])
                XY.append(e); N.append(len(e)); C.append((min(max(s.centroid.x,OX+i*T+.5),OX+i*T+T-.5),min(max(s.centroid.y,OZ+j*T+.5),OZ+j*T+T-.5))); US.append(u); BA.append(1)
np.savez('../park.npz',xy=np.concatenate(XY),nv=np.array(N,'i4'),cen=np.array(C),use=np.array(US,'u1'),bays=np.array(BA,'u1')); L('ground outlines',len(N),np.bincount(US))
# trees: rows, and the kind of the single ones
W=pickle.load(open('../osm/tree.pkl','rb')); L('trees',len(W))
def tk(t):
    s=(t.get('species','')+' '+t.get('genus','')+' '+t.get('taxon','')+' '+t.get('species:en','')+' '+t.get('species:el','')).lower(); lt=t.get('leaf_type','')
    for w,k in (('pinus',1),('πεύκ',1),('platan',2),('πλάταν',2),('phoenix',3),('washingt',3),('palm',3),('chamaerops',3),('φοίνικ',3),('olea',4),('ελιά',4),('cupress',5),('κυπαρ',5),('citrus',6),('νεραντζ',6),('morus',7),('μουρι',7),('populus',8),('eucalypt',9),('nerium',10),('hibiscus',10),('tamari',11),('quercus',12),('abies',13),('ceratonia',4),('ficus',7),('robinia',7),('tilia',7),('acer',7),('melia',7),('jacaranda',7),('cercis',10),('ailanth',7),('ligustr',6),('laurus',10)):
        if w in s: return k
    return 1 if lt=='needleleaved' else 3 if lt=='palm' else 7 if lt=='broadleaved' else 0
R=[]; Q=[]
for ty,i,t,w in W:
    q=shapely.from_wkb(w); c=shapely.get_coordinates(q); x,z=fwd(c[:,0],c[:,1])
    if q.geom_type=='Point': Q.append((x[0],z[0],tk(t)))
    elif q.geom_type=='LineString':
        d=np.concatenate([[0],np.cumsum(np.hypot(np.diff(x),np.diff(z)))]); n=max(1,int(d[-1]/6.5)); f=np.linspace(0,d[-1],n+1); xs,zs=np.interp(f,d,x),np.interp(f,d,z); k=tk(t); R+=[(a,b,k) for a,b in zip(xs,zs)]
np.save('../rows.npy',np.array(R)); np.save('../trees.npy',np.array(Q)); L('trees in rows',len(R),'single',len(Q),'kinds',np.bincount(np.array(Q)[:,2].astype(int)))
