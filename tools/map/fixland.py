"""Small ponds and fountains leave the 16 m water field; squares, car parks and aprons become paved ground."""
import land,numpy as np,shapely,pickle,pyarrow.parquet as pq,time; from land import *; from PIL import Image,ImageDraw
t0=time.time(); LANDP,G,C,WP=pickle.load(open('../gr/polys.pkl','rb')); a=shapely.area(WP); small=a<3000; print('small water',small.sum(),'of',len(a)); WS=WP[small]; big=WP[~small]; TL=shapely.STRtree(LANDP); TB=shapely.STRtree(big); mask=np.load('../mask.npy'); S=np.load('../bake_sdf.npy',mmap_mode='r+'); K=np.load('../bake_cls.npy',mmap_mode='r+')
b=shapely.bounds(WS); ts=set(); R=130
for x0,z0,x1,z1 in b:
    for i in range(int((x0-R-OX)//T),int((x1+R-OX)//T)+1):
        for j in range(int((z0-R-OZ)//T),int((z1+R-OZ)//T)+1):
            if 0<=i<NI and 0<=j<NJ and mask[j,i]: ts.add((j,i))
print('tiles to redo',len(ts))
def one(q):
    j,i=q; x0=OX+i*T; z0=OZ+j*T; bx=shapely.box(x0-M*4,z0-M*4,x0+T+M*4,z0+T+M*4); n=512+2*M; im=Image.new('L',(n,n),0); d=ImageDraw.Draw(im)
    for k in TL.query(bx): draw(d,LANDP[k],x0,z0,4,255,M)
    for k in TB.query(bx): draw(d,big[k],x0,z0,4,0,M,255)
    a=np.asarray(im)>0; f=a.mean()
    if f==1: s=np.full((129,129),127,'i1')
    elif f==0: s=np.full((129,129),-127,'i1')
    else: D=(edt(a)-edt(~a))*4-np.where(a,2,-2); s=np.clip(np.rint(D),-127,127); s=(s[M-1:-M+1,M-1:-M+1][:-1,:-1]+s[M-1:-M+1,M-1:-M+1][1:,1:])*.5; s=np.rint(s[::4,::4]).astype('i1')
    return j,i,s
def go():
    with Pool(4) as p:
        for j,i,s in p.imap_unordered(one,sorted(ts),chunksize=32): S[j,i]=s
go(); print('water %.0fs'%(time.time()-t0),flush=True)
P=[]; U=pq.read_table('../gr/land_use.parquet',columns=['subtype','class','geometry']); c=np.array(U['class'].to_pylist()); g=shapely.from_wkb(U['geometry'].to_numpy()); m=np.isin(shapely.get_type_id(g),(3,6))&np.isin(c,['plaza','pedestrian','runway','apron','parking','school','bus_station']); P.append(shapely.transform(g[m],tr))
I=pq.read_table('../gr/infrastructure.parquet',columns=['class','geometry']); c=np.array(I['class'].to_pylist()); g=shapely.from_wkb(I['geometry'].to_numpy()); m=np.isin(shapely.get_type_id(g),(3,6))&np.isin(c,['parking','apron','runway','taxiway','bus_station','ferry_terminal','platform','pier','helipad']); P.append(shapely.transform(g[m],tr)); l=np.isin(shapely.get_type_id(g),(1,5))&np.isin(c,['runway','taxiway']); w=np.where(c[l]=='runway',24.,10.); P.append(shapely.buffer(shapely.transform(g[l],tr),w)); P=np.concatenate(P); print('paved areas',len(P)); n=0
for p in P:
    x0,z0,x1,z1=p.bounds
    for i in range(int((x0-OX)//T),int((x1-OX)//T)+1):
        for j in range(int((z0-OZ)//T),int((z1-OZ)//T)+1):
            if not(0<=i<NI and 0<=j<NJ and mask[j,i]): continue
            im=Image.new('L',(128,128),0); draw(ImageDraw.Draw(im),p,OX+i*T,OZ+j*T,16,1,-.5); q=np.asarray(im)>0
            if q.any(): k=np.asarray(K[j,i]).copy(); q&=k!=0; k[q]=18; K[j,i]=k; n+=int(q.sum())
print('paved cells',n,'%.0fs'%(time.time()-t0))
