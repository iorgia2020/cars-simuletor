import numpy as np,time
from segs import *
t=time.time(); A=np.load('../net_a0.npz'); X,Z,ea,eb,na,nb_,cls,flag,lev=[A[k] for k in('X','Z','ea','eb','na','nb','cls','flag','lev')]
E,F,P,S,U=crossings(X,Z,ea,eb,na,nb_); print('crossings without a common node',len(E),'%.0f s'%(time.time()-t))
eff=np.where(lev!=0,lev,np.where(flag&2,-1,np.where(flag&1,1,0))).astype(int); st=(flag&3)>0
same=eff[E]==eff[F]; print('different level',(~same).sum(),'same level',same.sum())
g=same&~st[E]&~st[F]; print('both on the ground',g.sum())
C='motorway trunk primary secondary tertiary unclass resid living service track pedes'.split()
import collections; c=collections.Counter((C[min(a,b)],C[max(a,b)]) for a,b in zip(cls[E[g]],cls[F[g]])); print(c.most_common(30))
print('ground part with a level that is not 0',(~st&(lev!=0)).sum())
np.savez('/tmp/claude-0/s/342359962713/scratchpad/road/cross0.npz',E=E,F=F,P=P,S=S,U=U)
