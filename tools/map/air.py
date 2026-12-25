"""Runways and taxiways as drivable surfaces: centre lines with levelled profiles."""
import numpy as np,shapely,pyarrow.parquet as pq,struct; from common import *; from scipy.ndimage import gaussian_filter1d
I=pq.read_table('../gr/infrastructure.parquet',columns=['class','geometry','names']); c=np.array(I['class'].to_pylist()); g=shapely.from_wkb(I['geometry'].to_numpy()); G=np.load('../bake_ground.npy',mmap_mode='r'); out=[]; ty=shapely.get_type_id(g)
print({k:np.bincount(ty[c==k],minlength=7).tolist() for k in('runway','taxiway','apron')}); runs=[]
def h(x,z): u=(x-OX)/32; v=(z-OZ)/32; a=u.astype(int); b=v.astype(int); return np.array([G[q,p] for p,q in zip(a,b)])*(1-(u-a))*(1-(v-b))+np.array([G[q,p+1] for p,q in zip(a,b)])*(u-a)*(1-(v-b))+np.array([G[q+1,p] for p,q in zip(a,b)])*(1-(u-a))*(v-b)+np.array([G[q+1,p+1] for p,q in zip(a,b)])*(u-a)*(v-b)
def add(l,hw,kind):
    n=max(2,int(l.length/24)+1); p=np.array([l.interpolate(t,normalized=True).coords[0] for t in np.linspace(0,1,n)]); y=h(p[:,0],p[:,1]); 
    if kind==0: k=np.polyfit(np.arange(n),y,2 if n>8 else 1); f=np.polyval(k,np.arange(n)); y=f+gaussian_filter1d(y-f,6,mode='nearest')*.5
    else: y=gaussian_filter1d(y,3,mode='nearest')
    y=np.maximum(y,1.2); L=l.length; m=max(1,int(np.ceil(L/800))); ix=np.linspace(0,n-1,m+1).astype(int)
    for a,b in zip(ix,ix[1:]):
        if b>a: out.append((hw,kind|(1 if a==0 else 0)<<4|(1 if b==n-1 else 0)<<5,np.column_stack([p[a:b+1,0],y[a:b+1],p[a:b+1,1]])))
def xy(q): a=shapely.get_coordinates(q); x,z=fwd(a[:,0],a[:,1]); return np.column_stack([x,z])
for q in g[(c=='runway')]:
    if q.geom_type=='LineString':
        l=shapely.LineString(xy(q)); 
        if l.length>300: runs.append(l)
    elif q.geom_type=='Polygon':
        r=shapely.minimum_rotated_rectangle(shapely.Polygon(xy(q))); a=np.array(r.exterior.coords)[:4]; d=[np.hypot(*(a[k]-a[(k+1)%4])) for k in range(4)]; k=int(np.argmax(d)); 
        if max(d)>500: runs.append(shapely.LineString([(a[k]+a[(k+3)%4])/2,(a[(k+1)%4]+a[(k+2)%4])/2]))
keep=[]
for l in sorted(runs,key=lambda l:-l.length):
    if any(m.buffer(25).intersection(l).length>.6*l.length for m in keep): continue
    keep.append(l); add(l,22.5 if l.length>1500 else 15.,0)
n=0
for q in g[(c=='taxiway')]:
    if q.geom_type!='LineString': continue
    l=shapely.LineString(xy(q)); n+=1
    if l.length>12 and l.length<4000: add(l,9.,1)
print('runways',len(keep),'longest',[round(l.length) for l in keep[:8]],'taxiway lines',n,'pieces',len(out))
b=struct.pack('<I',len(out))
for hw,k,p in out: b+=struct.pack('<fII',hw,k,len(p))+np.concatenate([p[:,0],p[:,2]]).astype('<f8').tobytes()+p[:,1].astype('<f4').tobytes()
open('../air.bin','wb').write(b); print(len(b))
