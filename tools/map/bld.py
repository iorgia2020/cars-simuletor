"""Stage C: building footprints -> simplified rings + floors, use, roof and tint. Then road clearance."""
import numpy as np,pyarrow.parquet as pq,pyarrow as pa,shapely,time,pickle,sys,gc
from concurrent.futures import ThreadPoolExecutor
from common import *
t0=time.time(); L=lambda *a:print(*a,'%.0fs'%(time.time()-t0),flush=True)
bh=np.load('../bake_bh.npy',mmap_mode='r'); cls=np.load('../bake_cls.npy',mmap_mode='r'); col=np.load('../bake_col.npy',mmap_mode='r')
AT=pq.read_table('../raw/division_area.parquet'); import pyarrow.compute as pc
q=AT.filter(pc.and_(pc.and_(pc.equal(AT['country'],'GR'),pc.equal(AT['subtype'],'region')),pc.equal(AT['class'],'land'))); RG=[(dict(n['common'] or []).get('en') or n['primary']) for n in q['names'].to_pylist()]; RGg=shapely.transform(shapely.from_wkb(q['geometry'].to_pylist()),lambda a:np.column_stack(fwd(a[:,0],a[:,1]))); print(RG)
# style regions: 0 mainland tiles,1 Athens/urban flat,2 Cyclades white,3 Dodecanese,4 Ionian,5 Crete,6 Epirus stone,7 Aegean north,8 Macedonia/Thrace,9 Mani/Peloponnese stone
def style():
    f=np.zeros((NJ,NI),'u1'); jj,ii=np.mgrid[0:NJ,0:NI]; cx=OX+(ii+.5)*T; cz=OZ+(jj+.5)*T; p=shapely.points(cx.ravel(),cz.ravel()); lo,la=inv(cx,cz); r=np.full(NJ*NI,-1); 
    d=np.stack([shapely.distance(shapely.simplify(g,300),p) for g in RGg]); r=d.argmin(0).reshape(NJ,NI)
    for k,n in enumerate(RG):
        m=r==k; s=0
        if 'Attica' in n: s=1
        elif 'South Aegean' in n: s=2
        elif 'Ionian' in n or 'Ioanian' in n: s=4
        elif 'Crete' in n: s=5
        elif 'Epirus' in n: s=6
        elif 'North Aegean' in n: s=7
        elif 'Macedonia' in n or 'Thrace' in n: s=8
        elif 'Pelop' in n: s=9
        f[m]=s
    f[(f==2)&((lo>26.55)|((lo>26.2)&(la>36.75)))]=3; return f
ST=style(); np.save('../style.npy',ST); L('style',np.bincount(ST.ravel()))
F=pq.ParquetFile('../gr/building.parquet'); CLS=dict(greenhouse=7,industrial=3,warehouse=3,factory=3,manufacture=3,church=4,chapel=4,cathedral=4,mosque=4,monastery=4,hotel=5,school=6,university=6,kindergarten=6,hospital=6,public=6,government=6,civic=6,office=2,retail=2,commercial=2,supermarket=2,kiosk=2,apartments=1,residential=0,house=0,detached=0,garage=8,garages=8,shed=8,farm_auxiliary=8,farm=8,barn=8,stable=8,hut=8,roof=9,carport=9,ruins=10,cabin=8,terrace=0,semidetached_house=0,bungalow=0,service=8,train_station=6,sports_hall=3,hangar=3,parking=2)
from collections import Counter
def part(b):
    g=shapely.from_wkb(b.column('geometry').to_numpy(False)); g=shapely.transform(g,lambda a:np.column_stack(fwd(a[:,0],a[:,1]))); mp=shapely.get_type_id(g)==6; h=np.array([v or 0 for v in b.column('height').to_pylist()],'f4'); fl=np.array([v or 0 for v in b.column('num_floors').to_pylist()],'f4'); c=np.array([CLS.get(k,255) for k in b.column('class').to_pylist()],'u1'); rs=np.array([{'flat':1,'gabled':2,'hipped':3,'pyramidal':3,'dome':4,'onion':4,'skillion':5}.get(k,0) for k in b.column('roof_shape').to_pylist()],'u1')
    if mp.any():
        p,ix=shapely.get_parts(g,return_index=True); g=p; h,fl,c,rs=h[ix],fl[ix],c[ix],rs[ix]
    ar=shapely.area(g); k=ar>9; g,h,fl,c,rs,ar=g[k],h[k],fl[k],c[k],rs[k],ar[k]; g=shapely.polygons(shapely.get_exterior_ring(g)); s=shapely.simplify(g,.3); bad=(shapely.get_type_id(s)!=3)|(shapely.get_num_coordinates(s)<4); s[bad]=g[bad]; s=shapely.orient_polygons(s,exterior_cw=False)
    many=shapely.get_num_coordinates(s)>64
    if many.any(): s[many]=shapely.convex_hull(shapely.simplify(s[many],1.5)); 
    cen=shapely.get_coordinates(shapely.centroid(s)); xy=shapely.get_coordinates(s); nv=shapely.get_num_coordinates(s); return xy,nv.astype('i4'),cen,h,fl,c,rs,ar.astype('f4'),shapely.length(s).astype('f4')
R=[]
with ThreadPoolExecutor(4) as ex:
    for i,r in enumerate(ex.map(part,F.iter_batches(batch_size=150000,columns=['geometry','class','height','num_floors','roof_shape']))): R.append(r)
xy,nv,cen,h,fl,c,rs,ar,pe=[np.concatenate(a) for a in zip(*R)]; del R; gc.collect(); L('buildings',len(nv),'verts',len(xy))
ti=((cen[:,0]-OX)//T).astype('i4'); tj=((cen[:,1]-OZ)//T).astype('i4'); lx=cen[:,0]-OX-ti*T; lz=cen[:,1]-OZ-tj*T; st=ST[tj,ti]
key=tj.astype('i8')*NI+ti; o=np.argsort(key,kind='stable'); B=np.zeros(len(nv),'f4'); G=np.zeros(len(nv),'u1'); RGB=np.zeros((len(nv),3),'u1'); nbr=np.zeros(len(nv),'i4')
for s in np.split(o,np.nonzero(np.diff(key[o]))[0]+1):
    i,j=ti[s[0]],tj[s[0]]; a=lx[s]/32; b=lz[s]/32; p=np.asarray(bh[j*64:j*64+65,i*64:i*64+65]); x=a.astype(int); y=b.astype(int); u=a-x; v=b-y; B[s]=(p[y,x]*(1-u)+p[y,x+1]*u)*(1-v)+(p[y+1,x]*(1-u)+p[y+1,x+1]*u)*v; G[s]=np.asarray(cls[j,i])[(lz[s]/16).astype(int),(lx[s]/16).astype(int)]; RGB[s]=np.asarray(col[j,i])[(lz[s]/T*192).astype(int),(lx[s]/T*192).astype(int)]
    H=np.zeros((18,18)); np.add.at(H,((lz[s]/128).astype(int)+1,(lx[s]/128).astype(int)+1),ar[s]); nbr[s]=H[(lz[s]/128).astype(int)+1,(lx[s]/128).astype(int)+1]      # built m2 per 128 m block
L('sampled'); rng=np.random.default_rng(4); u=rng.random(len(nv)); dens=nbr/16384.
f=np.where(h>0,np.maximum(1,np.rint(h/3.1)),fl); un=f==0; e=B*1.30/np.clip(dens*1.6+.25,.45,1.)
g=np.rint(e/3.1+(u-.5)*1.1); lowrise=np.where(u<.5,1,2)
g=np.where(B<2.2,lowrise,g); g=np.where((B<4.5)&(g>3),3,g); g=np.where(ar<45,np.minimum(g,1),np.where(ar<80,np.minimum(g,2+(dens>.35)*3),g)); g=np.where((ar>70)&(dens>.18)&(g<2),2-(u<.25),g); g=np.where((dens>.33)&(B>7)&(ar>90),np.maximum(g,4+(u>.6)),g); g=np.clip(g,1,9)
CORE=[(23.735,37.985,9500,5.7),(23.700,38.020,6000,4.6),(23.755,37.945,5000,4.8),(23.646,37.945,3600,5.4),(22.947,40.632,4200,6.2),(22.965,40.600,3500,4.6),(21.735,38.246,2300,4.8),(25.135,35.337,2400,3.9),(22.419,39.639,2400,5.0),(22.943,39.362,2300,4.3),(20.853,39.666,1900,4.2),(24.412,40.938,1700,5.0),(23.548,41.090,1500,4.2),(25.876,40.848,1500,4.3),(24.888,41.141,1500,4.2),(25.405,41.120,1300,3.9),(24.147,41.151,1500,4.2),(22.508,40.270,1700,4.2),(22.202,40.524,1500,4.6),(21.788,40.301,1500,4.3),(21.768,39.556,1500,3.8),(21.922,39.365,1300,3.8),(22.434,38.900,1500,4.3),(23.595,38.463,1600,4.5),(21.408,38.624,1500,3.9),(22.113,37.038,1700,4.2),(22.379,37.510,1200,4.1),(22.932,37.940,1200,3.9),(24.018,35.514,1700,3.4),(24.475,35.366,1100,3.1),(28.224,36.443,1600,3.6),(19.922,39.624,1300,4.4),(26.555,39.106,1200,3.0),(26.137,38.371,1200,3.2)]
from scipy.ndimage import uniform_filter
A5=np.zeros((NJ*16,NI*16)); np.add.at(A5,((cen[:,1]-OZ)//128).astype(int).tolist() if 0 else (((cen[:,1]-OZ)//128).astype(int),((cen[:,0]-OX)//128).astype(int)),np.minimum(ar,1500)); A5=uniform_filter(A5,5)/16384.; D5=A5[((cen[:,1]-OZ)//128).astype(int),((cen[:,0]-OX)//128).astype(int)]
tg=np.full(len(nv),2.0)
for lo_,la_,R_,c_ in CORE: x_,z_=fwd(lo_,la_); dd=np.hypot(cen[:,0]-x_,cen[:,1]-z_)/R_; tg=np.maximum(tg,2+(c_-2)*np.exp(-dd**2*1.1))
bk=np.random.default_rng(9).normal(0,.55,(NJ*24,NI*24)); blk=bk[((cen[:,1]-OZ)/T*24).astype(int),((cen[:,0]-OX)/T*24).astype(int)]; k5=np.clip((D5-.13)/.17,0,1); tg=2+(tg-2)*k5; q5=tg>2.35; est=np.rint(tg+blk*np.clip(tg-2,0,1.4)+(u-.5)*1.7); est=np.where(ar<48,np.minimum(est,2),np.where(ar<75,np.minimum(est,4),est)); g=np.where(q5,np.clip(np.maximum(est,np.minimum(g,est+2)),1,9),g); print('core floors',np.round([tg[q5].mean(),g[q5].mean()],2),q5.sum())
island=np.isin(st,(2,3)); g=np.where(island&(dens<.55),np.minimum(g,2+(u>.93)),g)
f=np.where(un,g,f); f=np.where((c==1)&un,np.maximum(f,3),f); f=np.where((c==5)&un,np.maximum(f,2+(ar>400)),f); f=np.where(np.isin(c,(7,8,9,10))&un,1,f); f=np.where(np.isin(c,(3,))&un,np.where(ar>300,2,1),f); f=np.where((c==4)&un,np.where(ar>180,3,np.where(ar>60,2,1)),f)
big=(c==255)&(ar>900)&(dens<.45)&np.isin(G,(12,7,3)); c=np.where(big,3,c); f=np.where(big&un,2,f); c=np.where((c==255)&(ar<28)&(dens<.2),8,c); c=np.where((c==255)&(f>=3),1,c); c=np.where(c==255,0,c)
r,g_,b_=[RGB[:,k].astype('f4')**2 for k in range(3)]; red=(r-b_)/(r+g_+b_+1); pri=np.array([.72,.16,0,.10,.75,.16,.55,.70,.72,.68])[st]; pt=np.clip(pri+(red-.16)*2.2*(pri>0),0,.97); pt=np.where((ar>450)|(f>4)|((f>=3)&(dens>.25)&(st!=4)),pt*.12,pt); pt=np.where((f==1)&(ar<40),pt*.6,pt); roof=np.where(rs>0,rs,np.where(rng.random(len(nv))<pt,np.where(ar>70,3,2),1)); roof=np.where((c==3)&(rs==0),np.where(ar>200,2,5),roof); roof=np.where((c==4)&(rs==0),np.where(st==2,4,np.where(ar>90,6,2)),roof); roof=np.where(c==7,2,roof); roof=np.where((c==9),1,roof)
print('floors',np.bincount(np.clip(f,0,20).astype(int))); print('use',np.bincount(c)); print('roof',np.bincount(roof))
for n,lo,la,rad in(('Kypseli',23.7435,38.0010,300),('Kolonaki',23.7440,37.9785,300),('Larissa',22.4190,39.6385,300),('Oia',25.3761,36.4618,300),('Metsovo',21.1830,39.7700,300),('Thess',22.9444,40.6335,300),('Patras',21.7346,38.2466,300),('Glyfada',23.7560,37.8650,300)):
    x,z=fwd(lo,la); m=np.hypot(cen[:,0]-x,cen[:,1]-z)<rad; print(n,m.sum(),'floors mean %.1f'%f[m].mean(),'tile roof %.2f'%(roof[m]>1).mean(),'dens %.2f'%dens[m].mean())
np.savez('../bld_a.npz',xy=xy,nv=nv,cen=cen,floors=np.clip(f,1,30).astype('u1'),use=c.astype('u1'),roof=roof.astype('u1'),rgb=RGB,ar=ar,tj=tj.astype('i2'),ti=ti.astype('i2'),hm=h); L('saved')
