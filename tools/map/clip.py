import pyarrow.parquet as pq,pyarrow.compute as pc,pyarrow as pa,shapely,numpy as np,sys,time,pickle,os
D='../raw/'; G='../gr/'; os.makedirs(G,exist_ok=True)
def greece():
    f=G+'greece.pkl'
    if os.path.exists(f): return pickle.load(open(f,'rb'))
    T=pq.read_table(D+'division_area.parquet'); m=T.filter(pc.and_(pc.equal(T['country'],'GR'),pc.equal(T['subtype'],'country'))); g={c:shapely.from_wkb(w) for c,w in zip(m['class'].to_pylist(),m['geometry'].to_pylist())}; pickle.dump(g,open(f,'wb')); return g
if __name__=='__main__':
    P=greece(); land=P['land'].buffer(.0025); sea=P['maritime']
    # coarse-to-fine test on a 0.01 degree raster of the polygon keeps this fast
    from PIL import Image,ImageDraw
    def ras(poly,S=400): 
        x0,y0,x1,y1=19.0,34.5,30.0,42.0; im=Image.new('1',(int((x1-x0)*S),int((y1-y0)*S))); d=ImageDraw.Draw(im)
        for p in (poly.geoms if hasattr(poly,'geoms') else [poly]): d.polygon([((x-x0)*S,(y1-y)*S) for x,y in p.exterior.coords],fill=1,outline=1)
        return np.asarray(im)
    RL=ras(land); RS=ras(sea)
    for ty in sys.argv[1:]:
        t=time.time(); R=RS if ty in('place','segment') else RL; w=None; n=0; f=pq.ParquetFile(D+ty+'.parquet')
        for b in f.iter_batches(batch_size=200000):
            q=b.column('bbox'); x=(q.field('xmin').to_numpy(False)+q.field('xmax').to_numpy(False))/2; y=(q.field('ymin').to_numpy(False)+q.field('ymax').to_numpy(False))/2; i=((42-y)*400).astype(int); j=((x-19)*400).astype(int); ok=(i>=0)&(j>=0)&(i<R.shape[0])&(j<R.shape[1]); m=np.zeros(len(x),bool); m[ok]=R[i[ok],j[ok]]
            if ty=='segment': st=b.column('subtype').to_numpy(False); wm=(st=='water')&ok; k=np.zeros(len(x),bool); k[wm]=RS[i[wm],j[wm]]|True; m|=k
            if ty=='water': m|=ok&(b.column('subtype').to_numpy(False)=='ocean')
            T=pa.Table.from_batches([b]).filter(pa.array(m)); 
            if w is None: w=pq.ParquetWriter(G+ty+'.parquet',T.schema,compression='zstd')
            w.write_table(T); n+=T.num_rows
        w.close(); print(ty,n,'%.0f MB'%(os.path.getsize(G+ty+'.parquet')/1e6),'%.0fs'%(time.time()-t),flush=True)
