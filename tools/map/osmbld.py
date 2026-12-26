"""Which houses of ../bld_a.npz somebody has drawn in OpenStreetMap (the others were found by a computer on satellite pictures). -> ../bld_o.npy"""
import pyarrow.parquet as pq,pyarrow.compute as pc,pyarrow as pa,numpy as np,time
from scipy.spatial import cKDTree
from concurrent.futures import ThreadPoolExecutor
from common import *
t0=time.time(); f='../raw/osm_greece.parquet'; n=pq.ParquetFile(f).metadata.num_row_groups
def one(g):
    t=pq.ParquetFile(f).read_row_group(g,columns=['tags','bbox']); m=t['tags'].combine_chunks(); m=m if not isinstance(m,pa.ChunkedArray) else m.chunk(0); k=pc.equal(m.keys,'building').to_numpy(False); o=m.offsets.to_numpy(); c=np.concatenate([[0],np.cumsum(k)]); has=c[o[1:]]>c[o[:-1]]; b=t['bbox'].combine_chunks(); b=b if not isinstance(b,pa.ChunkedArray) else b.chunk(0); x=(b.field('xmin').to_numpy()+b.field('xmax').to_numpy())/2; y=(b.field('ymin').to_numpy()+b.field('ymax').to_numpy())/2; return np.column_stack([x[has],y[has]])
with ThreadPoolExecutor(4) as ex: Q=np.concatenate(list(ex.map(one,range(n))))
print('mapped houses',len(Q),'%.0fs'%(time.time()-t0)); x,z=fwd(Q[:,0],Q[:,1]); B=np.load('../bld_a.npz'); xy=B['xy']; o=np.concatenate([[0],np.cumsum(B['nv'].astype('i8'))]); c=(np.minimum.reduceat(xy,o[:-1],axis=0)+np.maximum.reduceat(xy,o[:-1],axis=0))/2; d=cKDTree(np.column_stack([x,z])).query(c,distance_upper_bound=2,workers=4)[0]; own=np.isfinite(d); np.save('../bld_o.npy',own); print('of',len(own),'drawn',own.sum(),'%.0fs'%(time.time()-t0))
