"""Which 2048 m tiles get full detail: Greek land (1), and a coast/border belt (2)."""
import numpy as np,shapely,pickle; from common import *
from scipy.ndimage import binary_dilation
from PIL import Image,ImageDraw
g=pickle.load(open('../gr/greece.pkl','rb'))['land']; K=8; im=Image.new('1',(NI*K,NJ*K)); d=ImageDraw.Draw(im)
for p in (g.geoms if hasattr(g,'geoms') else [g]):
    c=np.array(p.exterior.coords); x,z=fwd(c[:,0],c[:,1]); d.polygon(list(zip((x-OX)/T*K,(z-OZ)/T*K)),fill=1,outline=1)
a=np.asarray(im); L=a.reshape(NJ,K,NI,K).any((1,3)); b=binary_dilation(a,iterations=int(3000/T*K)).reshape(NJ,K,NI,K).any((1,3)); m=np.where(L,1,np.where(b,2,0)).astype('u1'); np.save('../mask.npy',m); np.save('../greece256.npy',a); print('land tiles',L.sum(),'belt',(m==2).sum(),'area km2',a.sum()*(T/K)**2/1e6)
ys,xs=np.nonzero(m); print(xs.min(),xs.max(),ys.min(),ys.max())
