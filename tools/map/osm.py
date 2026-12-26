"""The tags of OpenStreetMap that Overture leaves out: lanes, pavements, walls, trees, squares, pools, building parts. ../raw/osm_greece.parquet -> ../osm/<group>.pkl: lists (type, id, tags, wkb)"""
import pyarrow.parquet as pq,pyarrow.compute as pc,pyarrow as pa,numpy as np,pickle,time,sys
t0=time.time(); L=lambda *a:print(*a,'%.0fs'%(time.time()-t0),flush=True)
AREA_KEYS=('leisure','landuse','natural','man_made','amenity','historic','tourism','place','area:highway','waterway','railway','aeroway','power','barrier','shop','highway','military','golf','attraction','bridge','sport')
G={k:[] for k in('ways','bld','barrier','tree','areas','points','rail')}
DROP=('source','note','fixme','created_by','name:','addr:','contact:','phone','website','email','opening_hours','wikidata','wikipedia','ref:','alt_name','old_name','official_name','int_name','is_in','check_date','survey:','payment:','operator','import','gns','description','url','facebook','instagram','diet:','internet','cuisine','brand')
def slim(t): return {k:v for k,v in t if v and not k.startswith(DROP)}
f=pq.ParquetFile('../raw/osm_greece.parquet')
for g in range(f.metadata.num_row_groups):
    t=f.read_row_group(g,columns=['osm_type','osm_id','tags','geometry']); tg=t['tags'].combine_chunks(); 
    if isinstance(tg,pa.ChunkedArray): tg=tg.chunk(0) if tg.num_chunks==1 else pa.concat_arrays(tg.chunks)
    ty=t['osm_type'].to_pylist(); ids=t['osm_id'].to_pylist(); wk=t['geometry'].to_pylist(); tl=tg.to_pylist()
    for a in range(len(ids)):
        q=tl[a]
        if not q: continue
        d=dict(q); w=wk[a]
        if w is None: continue
        kind=int.from_bytes(w[1:5],'little')                                  # 1 point, 2 line, 3 polygon, 6 multipolygon
        if 'building' in d or 'building:part' in d:
            if kind in(3,6): 
                s=slim(q)
                if len(s)>1 or d.get('building','yes')!='yes' or 'building:part' in d: 
                    if 'name' in d: s['name']=d['name']
                    G['bld'].append((ty[a],ids[a],s,w))
            continue
        if 'highway' in d and kind==2: G['ways'].append((ty[a],ids[a],slim(q),w)); continue
        if 'railway' in d and kind==2: G['rail'].append((ty[a],ids[a],slim(q),w)); continue
        if 'barrier' in d and kind in(2,3): G['barrier'].append((ty[a],ids[a],slim(q),w)); continue
        if d.get('natural') in('tree','tree_row'): G['tree'].append((ty[a],ids[a],slim(q),w)); continue
        if kind in(3,6,2):
            if any(k in d for k in AREA_KEYS): G['areas'].append((ty[a],ids[a],slim(q),w))
        elif kind==1:
            if any(k in d for k in AREA_KEYS) or 'emergency' in d or 'advertising' in d: G['points'].append((ty[a],ids[a],slim(q),w))
    if g%8==0: L(g,{k:len(v) for k,v in G.items()})
for k,v in G.items(): pickle.dump(v,open('../osm/%s.pkl'%k,'wb'),protocol=5)
L({k:len(v) for k,v in G.items()})
