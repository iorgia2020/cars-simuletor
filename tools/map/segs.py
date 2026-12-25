"""Crossings of all road centre lines, found on a grid of 32 m."""
import numpy as np, numba as nb
CELL=32.
@nb.njit
def cells_of(X,Z,ea,eb,x0,z0,nx):
    m=0
    for pas in range(2):
        if pas: key=np.empty(m,np.int64); seg=np.empty(m,np.int64); own=np.empty(m,np.int32)
        m=0
        for e in range(len(ea)):
            for i in range(ea[e],eb[e]):
                a0=int(min(X[i],X[i+1])//CELL-x0); a1=int(max(X[i],X[i+1])//CELL-x0); b0=int(min(Z[i],Z[i+1])//CELL-z0); b1=int(max(Z[i],Z[i+1])//CELL-z0)
                for b in range(b0,b1+1):
                    for a in range(a0,a1+1):
                        if pas: key[m]=b*nx+a; seg[m]=i; own[m]=e
                        m+=1
    return key,seg,own
@nb.njit(parallel=True)
def meet(st,seg,own,X,Z,na,nb_,skip_joined,cap,both):
    n=len(st)-1; cnt=np.zeros(nb.get_num_threads(),np.int64); T=nb.get_num_threads()
    E=np.empty((T,cap),np.int32); F=np.empty((T,cap),np.int32); P=np.empty((T,cap,2)); S=np.empty((T,cap,2),np.int64); U=np.empty((T,cap,2)); C=np.empty((T,cap),np.int64)
    for c in nb.prange(n):
        t=nb.get_thread_id()
        for i in range(st[c],st[c+1]):
            e=own[i]; a=seg[i]; ax=X[a]; az=Z[a]; bx=X[a+1]-ax; bz=Z[a+1]-az
            for j in range(i+1,st[c+1]):
                f=own[j]
                if f==e: continue
                if (skip_joined or not (both[e] or both[f])) and (na[e]==na[f] or na[e]==nb_[f] or nb_[e]==na[f] or nb_[e]==nb_[f]): continue
                q=seg[j]; cx=X[q]-ax; cz=Z[q]-az; dx=X[q+1]-X[q]; dz=Z[q+1]-Z[q]; D=bx*dz-bz*dx
                if abs(D)<1e-9: continue
                u=(cx*dz-cz*dx)/D; v=(cx*bz-cz*bx)/D
                if u<0 or u>1 or v<0 or v>1: continue
                k=cnt[t]
                if k<cap: E[t,k]=e; F[t,k]=f; P[t,k,0]=ax+bx*u; P[t,k,1]=az+bz*u; S[t,k,0]=a; S[t,k,1]=q; U[t,k,0]=u; U[t,k,1]=v; C[t,k]=c; cnt[t]+=1
    return cnt,E,F,P,S,U,C
def crossings(X,Z,ea,eb,na,nb_,with_joined=None):                            # with_joined: roads that are also compared with the roads joined to them
    x0=int(X.min()//CELL); z0=int(Z.min()//CELL); nx=int(X.max()//CELL)-x0+1
    key,seg,own=cells_of(X,Z,ea,eb,x0,z0,nx); o=np.argsort(key,kind='stable'); key,seg,own=key[o],seg[o],own[o]; st=np.concatenate([[0],np.nonzero(np.diff(key))[0]+1,[len(key)]]); ck=key[st[:-1]]
    cap=8_000_000//nb.get_num_threads(); cnt,E,F,P,S,U,C=meet(st,seg,own,X,Z,na,nb_,with_joined is None,cap,np.zeros(len(ea),bool) if with_joined is None else with_joined); assert cnt.max()<cap
    j=lambda A: np.concatenate([A[t,:cnt[t]] for t in range(len(cnt))])
    E,F,P,S,U,C=map(j,(E,F,P,S,U,C)); k=ck[C]; own_cell=((P[:,0]//CELL-x0)+(P[:,1]//CELL-z0)*nx).astype('i8')==k      # every crossing is counted once: in the cell where it lies
    return [A[own_cell] for A in (E,F,P,S,U)]
