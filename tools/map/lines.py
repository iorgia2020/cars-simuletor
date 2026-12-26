"""Stage D5: walls, fences, hedges, steps and footpaths mapped in OpenStreetMap, cut at the borders of the map squares. ../lines.npz (xy, nv, kind, h, w, cen)
kind: 1 wall 2 dry stone 3 retaining wall 4 railing 5 wire fence 6 hedge 7 steps 8 footpath 9 wall of a castle or town 12 wooden fence. h metres (0 unknown), w metres (0 unknown)"""
import numpy as np,shapely,pickle,time
from common import *
t0=time.time(); L=lambda *a:print(*a,'%.0fs'%(time.time()-t0),flush=True)
def num(v,m=30):
    try: return min(float(str(v).replace('m','').replace(',','.').strip()),m)
    except: return 0.
K=[];H=[];Wd=[];G=[]
for ty,i,t,w in pickle.load(open('../osm/barrier.pkl','rb')):
    b=t['barrier']; s=t.get('wall','')+t.get('material','')+t.get('fence_type',''); ls=num(t.get('layer',0) or 0,9)
    if ls<0 or t.get('tunnel') or t.get('amenity')=='fountain': continue
    k={'wall':1,'fence':4,'retaining_wall':3,'hedge':6,'city_wall':9,'wire_fence':5,'handrail':4}.get(b,0)
    if k==1: k=9 if 'castle' in s or t.get('historic') in('castle_wall','citywalls') else 2 if 'dry_stone' in s else 3 if 'seawall' in s else 1
    if k==4: k=5 if 'chain' in s or 'wire' in s or 'barbed' in s else 12 if 'wood' in s else 1 if 'stone' in s or 'concrete' in s else 4
    if k: G.append(w); K.append(k); H.append(num(t.get('height') or 0)); Wd.append(num(t.get('width') or t.get('thickness') or 0,6))
L('barriers',len(G))
for ty,i,t,w in pickle.load(open('../osm/ways.pkl','rb')):
    h=t.get('highway')
    if h=='steps': k=7
    elif h=='footway' or (h=='path' and t.get('surface','') in('asphalt','paved','paving_stones','concrete','sett','cobblestone','concrete:plates')): k=8
    else: continue
    if t.get('footway') in('sidewalk','crossing','traffic_island','access_aisle','link') or t.get('tunnel') not in(None,'no') or t.get('bridge') not in(None,'no') or t.get('indoor')=='yes' or t.get('conveying') or num(t.get('layer',0) or 0,9)<0 or t.get('covered')=='yes': continue
    G.append(w); K.append(k); H.append(1. if t.get('surface','') in('ground','dirt','earth','gravel','fine_gravel','compacted','unpaved','sand','grass') else 0.); Wd.append(num(t.get('width') or t.get('est_width') or 0,20))
g=shapely.from_wkb(np.array(G,object)); g=shapely.transform(g,lambda a:np.column_stack(fwd(a[:,0],a[:,1]))); L('lines',len(g))
o=[]
XY=[];N=[];C=[];kk=[];hh=[];ww=[]
def put(c,k,h,w):
    if len(c)<2: return
    m=len(c)//2; x,z=(c[m]+c[m-1])/2; i,j=int((x-OX)//T),int((z-OZ)//T)
    if not(0<=i<NI and 0<=j<NJ): return
    XY.append(c); N.append(len(c)); C.append((x,z)); kk.append(k); hh.append(h); ww.append(w)
for q,k,h,w in zip(g,K,H,Wd):
    if q is None or q.is_empty: continue
    for r in ([q] if q.geom_type=='LineString' else [p.exterior for p in shapely.get_parts(q)]):
        r=shapely.simplify(shapely.LineString(r.coords),.12); x0,z0,x1,z1=r.bounds; i0,i1,j0,j1=int((x0-OX)//T),int((x1-OX)//T),int((z0-OZ)//T),int((z1-OZ)//T)
        if r.length<.8: continue
        parts=[r] if i0==i1 and j0==j1 else [p for i in range(i0,i1+1) for j in range(j0,j1+1) for p in shapely.get_parts(shapely.intersection(r,shapely.box(OX+i*T,OZ+j*T,OX+i*T+T,OZ+j*T+T))) if p.geom_type=='LineString']
        for p in parts:
            c=np.asarray(p.coords)
            for a in range(0,len(c)-1,120): put(c[a:a+121],k,h,w)
np.savez('../lines.npz',xy=np.concatenate(XY),nv=np.array(N,'i4'),kind=np.array(kk,'u1'),h=np.array(hh,'f4'),w=np.array(ww,'f4'),cen=np.array(C)); L('pieces',len(N),'corners',sum(N),np.bincount(kk))
