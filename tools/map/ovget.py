import sys,json,time,threading,pyarrow.parquet as pq,pyarrow as pa,pyarrow.compute as pc,os
from concurrent.futures import ThreadPoolExecutor
from ov import *
SEL=dict(segment='id geometry bbox subtype class subclass names connectors routes road_surface road_flags speed_limits access_restrictions level_rules width_rules subclass_rules destinations rail_flags',
 building='id geometry bbox subtype class names height num_floors roof_shape roof_color facade_color has_parts level',
 infrastructure='*',water='*',land='*',land_use='*',place='*',division='*',division_area='*',connector='id geometry bbox')
os.makedirs('../raw',exist_ok=True); loc=threading.local()
def one(a):
    (k,n),g=a; f=foot_cache[k]
    p,_=foot(k,n) if f is None else f
    for t in range(4):
        try:
            cols=[c.name for c in p.schema_arrow]; want=SEL[ty]; c=None if want=='*' else [x for x in want.split() if x in cols]; T=p.read_row_group(g,columns=c); break
        except Exception as e: err=e; p,_=foot(k,n); time.sleep(2)
    else: raise err
    b=T['bbox'].combine_chunks(); m=pc.and_(pc.and_(pc.less_equal(b.field('xmin'),BB[2]),pc.greater_equal(b.field('xmax'),BB[0])),pc.and_(pc.less_equal(b.field('ymin'),BB[3]),pc.greater_equal(b.field('ymax'),BB[1]))); return T.filter(m)
for ty in sys.argv[1:]:
    t=time.time(); H=json.load(open(f'../log/ix_{ty}.json')); J=[(tuple(x),g) for x,gs in H for g in gs]; foot_cache={x[0]:None for x,_ in H}; out=[]; w=None; n=0
    with ThreadPoolExecutor(8) as ex:
        for i,T in enumerate(ex.map(one,J)):
            if w is None: w=pq.ParquetWriter(f'../raw/{ty}.parquet',T.schema,compression='zstd')
            if T.num_rows: w.write_table(T); n+=T.num_rows
            if i%25==0: print(ty,i,len(J),n,'%.0fs'%(time.time()-t),flush=True)
    w.close(); print('DONE',ty,n,'%.0f MB'%(os.path.getsize(f'../raw/{ty}.parquet')/1e6),'%.0fs'%(time.time()-t),flush=True)
