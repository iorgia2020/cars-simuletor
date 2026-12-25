"""Stage D3: the mapped parking areas as outlines with use 12 (asphalt) or 13 (gravel). ../park.npz (xy, nv, cen, use, bays 1 across 2 along 3 slanting)"""
import numpy as np,shapely,pyarrow.parquet as pq
from common import *
t=pq.read_table('../gr/infrastructure.parquet',columns=['class','geometry','source_tags','level']); c=np.array(t['class'].to_pylist(),dtype=object); m=np.nonzero(c=='parking')[0]; tags=[dict(v) if v else {} for v in t['source_tags'].take(m).to_pylist()]; g=shapely.from_wkb(t['geometry'].take(m).to_numpy()); lev=t['level'].take(m).to_pylist()
LOOSE={'unpaved','gravel','ground','dirt','compacted','fine_gravel','sand','pebblestone','grass','earth'}; P=[]; U=[]; B=[]
for p,a,l in zip(g,tags,lev):
    if p.geom_type=='Point' or a.get('parking') in ('underground','multi-storey','rooftop','garage','sheds','garage_boxes','carports') or (l or 0)<0 or a.get('building') or a.get('covered') in('yes','shelter'): continue
    for q in (p.geoms if p.geom_type=='MultiPolygon' else [p]):
        xy=np.array(q.exterior.coords); x,z=fwd(xy[:,0],xy[:,1]); q=shapely.Polygon(np.column_stack([x,z])); q=q if q.is_valid else q.buffer(0)
        if q.is_empty or q.geom_type!='Polygon' or not 40<q.area<150000: continue
        q=shapely.simplify(q,.25); x0,z0,x1,z1=q.bounds
        for j in range(int((z0-OZ)//T),int((z1-OZ)//T)+1):                    # large areas are cut where the map squares end
            for i in range(int((x0-OX)//T),int((x1-OX)//T)+1):
                r=shapely.intersection(q,shapely.box(OX+i*T-1,OZ+j*T-1,OX+i*T+T+1,OZ+j*T+T+1))
                for s in (r.geoms if hasattr(r,'geoms') else [r]):
                    if s.geom_type!='Polygon' or s.area<30: continue
                    P.append((s,min(max(s.centroid.x,OX+i*T+.5),OX+i*T+T-.5),min(max(s.centroid.y,OZ+j*T+.5),OZ+j*T+T-.5))); U.append(13 if a.get('surface') in LOOSE else 12); B.append({'parallel':2,'diagonal':3}.get(a.get('orientation'),1))
xy=[]; nv=[]
for s,_,_ in P:
    r=np.array(s.exterior.coords); a=np.sum(r[:-1,0]*r[1:,1]-r[1:,0]*r[:-1,1]); r=r if a>0 else r[::-1]
    while len(r)>240: r=np.concatenate([r[:-1][::2],r[:-1][:1]])
    xy.append(r); nv.append(len(r))
np.savez('../park.npz',xy=np.concatenate(xy),nv=np.array(nv,'i4'),cen=np.array([(x,z) for _,x,z in P]),use=np.array(U,'u1'),bays=np.array(B,'u1')); print('parking areas',len(P),'gravel',U.count(13),'km2 %.2f'%(sum(s.area for s,_,_ in P)/1e6))
