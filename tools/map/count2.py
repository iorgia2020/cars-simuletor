import numpy as np,time
A=np.load('../net_a0.npz'); X,Z,ea,eb,na,nb_,cls,flag,lev=[A[k] for k in('X','Z','ea','eb','na','nb','cls','flag','lev')]; hw=np.load('../net_c.npz')['hw']; n=len(ea)
q=np.load('/tmp/claude-0/s/342359962713/scratchpad/road/cross0.npz'); E,F,P,S,U=[q[k] for k in 'EFPSU']
eff=np.where(lev!=0,lev,np.where(flag&2,-1,np.where(flag&1,1,0))).astype(int)
CS=np.concatenate([[0],np.cumsum(np.hypot(np.diff(X),np.diff(Z)))]); ln=CS[eb]-CS[ea]
def along(e,seg,u): return CS[seg]+(CS[seg+1]-CS[seg])*u-CS[ea[e]]
sE=along(E,S[:,0],U[:,0]); sF=along(F,S[:,1],U[:,1])
dE=np.column_stack([X[S[:,0]+1]-X[S[:,0]],Z[S[:,0]+1]-Z[S[:,0]]]); dF=np.column_stack([X[S[:,1]+1]-X[S[:,1]],Z[S[:,1]+1]-Z[S[:,1]]]); dE/=np.hypot(*dE.T)[:,None]; dF/=np.hypot(*dF.T)[:,None]
sn=np.abs(dE[:,0]*dF[:,1]-dE[:,1]*dF[:,0]); cs=np.abs((dE*dF).sum(1))
deg=np.bincount(na,minlength=n*2)+np.bincount(nb_,minlength=n*2)
rows=[]
for a,b,sa in ((E,F,sE),(F,E,sF)):
    up=eff[a]>eff[b]; st=np.where(up,(flag[a]&1)>0,(flag[a]&2)>0); k=st&(eff[a]!=eff[b]); r=np.minimum((hw[b]+np.where(up,1.0,1.5))/np.maximum(sn,.2)+hw[a]*cs/np.maximum(sn,.2),30)
    rows.append(np.column_stack([a[k],b[k],sa[k],r[k],up[k]]))
R=np.concatenate(rows); a=R[:,0].astype(int); print('structures over or under a road',len(R))
lo=R[:,2]-R[:,3]; hi=R[:,2]+R[:,3]; short0=np.maximum(-lo,0); short1=np.maximum(hi-ln[a],0)
print('too short at the start',(short0>.5).sum(),'at the end',(short1>.5).sum()); print('metres',np.percentile(np.concatenate([short0[short0>.5],short1[short1>.5]]),[10,50,90,99]))
no=np.ones(len(E),bool); k1=((eff[E]>eff[F])&((flag[E]&1)==0)&((flag[F]&2)==0))|((eff[F]>eff[E])&((flag[F]&1)==0)&((flag[E]&2)==0)); print('different levels without any bridge or tunnel',(k1&(eff[E]!=eff[F])).sum())
