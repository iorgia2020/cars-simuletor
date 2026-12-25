"""Ground classes (16 m), exact water distance field (16 m nodes, from 4 m rasters) and tree types."""
import numpy as np,shapely,pyarrow.parquet as pq,tifffile,os,sys,time,pickle
from PIL import Image,ImageDraw
from scipy.ndimage import distance_transform_edt as edt
from multiprocessing import Pool
from common import *
def tr(a): x,z=fwd(a[:,0],a[:,1]); return np.column_stack([x,z])
def prep():
    t=time.time(); R=[]                       # (code, priority) polygons
    W=pq.read_table('../raw/land.parquet',columns=['subtype','class','geometry','source_tags']); st=np.array(W['subtype'].to_pylist()); cl=np.array(W['class'].to_pylist()); g=shapely.from_wkb(W['geometry'].to_numpy()); P=np.isin(shapely.get_type_id(g),(3,6))
    LANDP=shapely.transform(g[P&(st=='land')&np.isin(cl,['land','island','islet'])],tr); print('land polys',len(LANDP),'%.0f'%(time.time()-t),flush=True)
    tg=[dict(a) if a else {} for a in W['source_tags'].to_pylist()]; lt=np.array([a.get('leaf_type','') for a in tg]); L=[]; C=[]
    def add(m,c): L.append(shapely.transform(g[m],tr)); C.append(np.full(m.sum(),c,'u1'))
    add(P&(st=='forest'),5); add(P&(st=='forest')&(lt=='needleleaved'),6); add(P&(st=='forest')&(lt=='broadleaved'),16); add(P&(st=='shrub'),4); add(P&(st=='rock'),1); add(P&(st=='sand'),13); add(P&(cl=='shingle'),13); add(P&(st=='wetland'),14); add(P&(st=='grass'),3)
    print('land classes %.0f'%(time.time()-t),flush=True)
    U=pq.read_table('../gr/land_use.parquet',columns=['subtype','class','geometry','source_tags']); st=np.array(U['subtype'].to_pylist()); cl=np.array(U['class'].to_pylist()); g=shapely.from_wkb(U['geometry'].to_numpy()); P=np.isin(shapely.get_type_id(g),(3,6)); tg=[dict(a) if a else {} for a in U['source_tags'].to_pylist()]; ts=np.array([(a.get('trees','')+a.get('produce','')+a.get('crop','')).lower() for a in tg]); ol=np.char.find(ts,'olive')>=0
    fr=np.array([any(k in s for k in('orange','citrus','lemon','mandarin','peach','apple','cherry','apricot','almond','pistach','kiwi','walnut','fig','pear')) for s in ts])
    add(P&(cl=='farmland'),7); add(P&(cl=='meadow'),3); add(P&(cl=='orchard')&~fr,8); add(P&(cl=='orchard')&fr,10); add(P&(cl=='vineyard'),9); add(P&(cl=='residential'),11); add(P&np.isin(cl,['industrial','commercial','retail','railway']),12); add(P&np.isin(cl,['park','garden','grass','recreation_ground','cemetery','playground']),15); add(P&(cl=='quarry'),1); print('olive tagged',int((ol&(cl=='orchard')).sum()),'fruit',int(fr.sum()))
    V=pq.read_table('../raw/water.parquet',columns=['subtype','class','geometry','names']); st=np.array(V['subtype'].to_pylist()); cl=np.array(V['class'].to_pylist()); g=shapely.from_wkb(V['geometry'].to_numpy()); m=np.isin(shapely.get_type_id(g),(3,6))&np.isin(st,['lake','reservoir','river','pond','canal','water','human_made'])&~np.isin(cl,['swimming_pool','reflecting_pool','wastewater','fish_pass']); w=shapely.transform(g[m],tr); w=w[shapely.area(w)>400]; print('inland water',len(w))
    pickle.dump((LANDP,np.concatenate(L),np.concatenate(C),w),open('../gr/polys.pkl','wb')); print('prep %.0fs'%(time.time()-t))
def draw(d,g,x0,z0,s,fill,off=0,hole=None):
    for p in (g.geoms if g.geom_type=='MultiPolygon' else [g]):
        d.polygon([((x-x0)/s+off,(z-z0)/s+off) for x,z in p.exterior.coords],fill=fill)
        if p.interiors and hole is not None:
            for r in p.interiors: d.polygon([((x-x0)/s+off,(z-z0)/s+off) for x,z in r.coords],fill=hole)
def init():
    global LP,G,C,WP,TL,TG,TW,mask,WC,dem
    LP,G,C,WP=pickle.load(open('../gr/polys.pkl','rb')); TL=shapely.STRtree(LP); TG=shapely.STRtree(G); TW=shapely.STRtree(WP); mask=np.load('../mask.npy'); dem=np.load('../bake_dem.npy',mmap_mode='r'); WC={}
def wc(lo,la):
    o=np.zeros(lo.shape,'u1')
    for A in{int(v) for v in np.unique(la.ravel()//3*3)}:
        for B in{int(v) for v in np.unique(lo.ravel()//3*3)}:
            f=f'../wc/N{A}E{B}.npy'
            if (A,B) not in WC: WC[A,B]=np.load(f,mmap_mode='r') if os.path.exists(f) else None
            a=WC[A,B]; m=(la>=A)&(la<A+3)&(lo>=B)&(lo<B+3)
            if a is not None and m.any(): r=np.minimum(((A+3-la[m])*12000).astype(int),35999); c=np.minimum(((lo[m]-B)*12000).astype(int),35999); r0,c0=r.min(),c.min(); o[m]=np.asarray(a[r0:r.max()+1,c0:c.max()+1])[r-r0,c-c0]
    return o
M=48
def tile(j):
    out=[]
    for i in np.nonzero(mask[j])[0]:
        x0=OX+i*T; z0=OZ+j*T; bx=shapely.box(x0-M*4,z0-M*4,x0+T+M*4,z0+T+M*4); n=512+2*M; im=Image.new('L',(n,n),0); d=ImageDraw.Draw(im)
        for k in TL.query(bx): draw(d,LP[k],x0,z0,4,255,M)
        q=TW.query(bx)
        for k in q: draw(d,WP[k],x0,z0,4,0,M,255)
        a=np.asarray(im)>0; f=a.mean()
        if f==1: s=np.full((129,129),127,'i1')
        elif f==0: s=np.full((129,129),-127,'i1')
        else: S=(edt(a)-edt(~a))*4-np.where(a,2,-2); s=np.clip(np.rint(S),-127,127); s=((s[M-1:-M+1,M-1:-M+1][:-1,:-1]+s[M-1:-M+1,M-1:-M+1][1:,1:])*.5); s=np.rint(s[::4,::4]).astype('i1')
        # classes
        lo,la=coarse(x0+8,z0+8,240,10,10); u=np.arange(128)/15.; p=np.minimum(u.astype(int),8); fu=u-p; r=lambda A:(A[p][:,p]*(1-fu)+A[p][:,p+1]*fu)*(1-fu[:,None])+(A[p+1][:,p]*(1-fu)+A[p+1][:,p+1]*fu)*fu[:,None]; w=wc(r(lo),r(la))
        lut=np.zeros(256,'u1'); lut[[10,20,30,40,50,60,70,80,90,95,100]]=[17,4,3,7,11,2,1,0,14,14,2]; c=lut[w]; im=Image.new('L',(128,128),0); d=ImageDraw.Draw(im); q=TG.query(shapely.box(x0,z0,x0+T,z0+T)); area=shapely.area(G[q])
        for k in q[np.argsort(-area,kind='stable')]: draw(d,G[k],x0,z0,16,int(C[k]),-.5)
        o=np.asarray(im); lat=float(la.mean()); lon=float(lo.mean()); h=dem[j*64:j*64+64,i*64:i*64+64].repeat(2,0).repeat(2,1)
        tree=c==17; veg=np.isin(c,(17,4,3,2,7)); res=c.copy()
        olive=(h<650)&((lat<38.95)|(lon<20.5)|((lat<39.6)&(lon>25.5))|(h<120)); res[tree]=np.where(olive[tree],8,np.where(h[tree]<520,16,6 if lat<39.2 else 5)); res[tree&(o==6)]=6; res[tree&(o==16)]=16; f5=tree&(o==5); res[f5]=np.where(h[f5]<700,6,np.where((h[f5]>1000)|(lat<39.2),6,16)); res[(c==0)&False]=0
        for k in(8,9,10): res[(o==k)&(c!=11)&(c!=0)]=k
        res[(o==13)&(c!=17)]=13; res[(o==1)&(c!=17)]=1; res[(o==11)&(c==11)]=11; res[(o==12)&(c!=17)&(c!=0)]=12; res[(o==15)&(c!=11)]=15; res[(o==7)&np.isin(c,(3,7,2))]=7; res[(o==4)&np.isin(c,(3,2))]=4; res[(c==0)]=np.where(o[c==0]==13,13,2)
        out.append((i,s,res.astype('u1')))
    return j,out
if __name__=='__main__':
    if 'prep' in sys.argv:
        for f in os.listdir('../wc'):
            if f.endswith('.tif'): a,b=int(f[33:35] if 0 else f.split('_N')[1][:2]),int(f.split('E0')[1][:2]); np.save(f'../wc/N{a}E{b}.npy',tifffile.imread('../wc/'+f)); os.remove('../wc/'+f)
        prep(); sys.exit()
    t=time.time(); S=np.lib.format.open_memmap('../bake_sdf.npy','w+','i1',(NJ,NI,129,129)); K=np.lib.format.open_memmap('../bake_cls.npy','w+','u1',(NJ,NI,128,128))
    with Pool(3,init) as p:
        for n,(j,o) in enumerate(p.imap_unordered(tile,range(NJ))):
            for i,s,c in o: S[j,i]=s; K[j,i]=c
            if n%40==0: print(n,'%.0fs'%(time.time()-t),flush=True)
    print('DONE %.0fs'%(time.time()-t),flush=True)
