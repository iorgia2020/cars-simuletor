"""Stage D6: colours of single houses that somebody has mapped. ../osm/bld.pkl + ../bld_a.npz -> ../paint.npz (house, wall rgb, roof rgb; 0 0 0: not known)"""
import numpy as np,shapely,pickle,time,sys
from common import *
sys.path.insert(0,'/home/user/GreeceCarSimulator/tools'); import landmark_parts as lp
A=[a for a in pickle.load(open('../osm/bld.pkl','rb')) if 'building:part' not in a[2] and ('building:colour' in a[2] or 'roof:colour' in a[2])]; g=shapely.from_wkb(np.array([a[3] for a in A],object)); g=shapely.transform(g,lambda a:np.column_stack(fwd(a[:,0],a[:,1]))); print(len(A))
B=np.load('../bld_a.npz'); cen=B['cen']; T_=shapely.STRtree(shapely.points(cen)); c=shapely.get_coordinates(shapely.point_on_surface(g)); i,j=T_.query(g,predicate='contains'); ar=shapely.area(g); ok=np.abs(B['ar'][j]/np.maximum(ar[i],1)-1)<.35; i,j=i[ok],j[ok]; print('matched',len(j))
w=np.array([lp.colour(A[k][2].get('building:colour'),(0,0,0)) for k in i],'u1'); r=np.array([lp.colour(A[k][2].get('roof:colour'),(0,0,0)) for k in i],'u1'); np.savez('../paint.npz',house=j,wall=w,roof=r)
