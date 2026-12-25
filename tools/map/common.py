"""Shared grid: transverse Mercator (Greek Grid parameters on WGS84), true 1:1 metres. Game X = E-500000, Z = 4250000-N."""
import numpy as np,pyproj
P=pyproj.Transformer.from_crs('EPSG:4326','+proj=tmerc +lat_0=0 +lon_0=24 +k=0.9996 +x_0=500000 +y_0=0 +ellps=WGS84 +units=m',always_xy=True)
T=2048; I0,J0=-200,-192; NI,NJ=456,392           # tiles of 2048 m
OX,OZ=I0*T,J0*T
def fwd(lon,lat): e,n=P.transform(lon,lat); return np.asarray(e)-500000.0,4250000.0-np.asarray(n)
def inv(x,z): return P.transform(np.asarray(x)+500000.0,4250000.0-np.asarray(z),direction='INVERSE')
def coarse(x0,z0,step,nx,nz):
    """lon/lat at the nodes of a coarse grid; bilinear interpolation between nodes 512 m apart is exact to about 5 mm"""
    X,Z=np.meshgrid(x0+np.arange(nx)*step,z0+np.arange(nz)*step); lo,la=inv(X.ravel(),Z.ravel()); return np.asarray(lo).reshape(nz,nx),np.asarray(la).reshape(nz,nx)
