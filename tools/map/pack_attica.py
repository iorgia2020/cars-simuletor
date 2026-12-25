"""Stage F: everything into one streaming file, greece.map (zstd blocks, 2048 m tiles)."""
import numpy as np,numba as nb,zstandard,struct,time,pickle,sys,io,os
from concurrent.futures import ThreadPoolExecutor
from PIL import Image
from common import *
t0=time.time(); L=lambda *a:print(*a,'%.0fs'%(time.time()-t0),flush=True)
A=np.load('../net_a.npz'); B=np.load('../net_b.npz'); C=np.load('../net_c.npz'); X,Z,ea,eb,na,nb_,cls,flag,lev,spd,one,name,ref=[A[k] for k in('X','Z','ea','eb','na','nb','cls','flag','lev','spd','one','name','ref')]; NX,NZ=A['NX'].copy(),A['NZ'].copy(); y,yo,h,ln=B['y'],B['off'],B['h'],B['ln']; hw,urb=C['hw'],C['urb']; n=len(ea)
@nb.njit(parallel=True)
def simp(X,Z,ea,eb,y,yo,h,ln,tol,gap,MAXP):                # simplified vertices with heights; at most `gap` metres apart
    n=len(ea); cnt=np.zeros(n,np.int64); keep=np.zeros(len(X),np.uint8)
    for e in nb.prange(n):
        a=ea[e]; b=eb[e]; st=[(a,b)]; keep_=np.zeros(b-a+1,np.uint8); keep_[0]=1; keep_[b-a]=1; t=tol[e]
        while st:
            i,j=st.pop(); 
            if j-i<2: continue
            dx=X[j]-X[i]; dz=Z[j]-Z[i]; L=max((dx*dx+dz*dz)**.5,1e-6); m=0.; k=-1
            for q in range(i+1,j):
                u=min(1.,max(0.,((X[q]-X[i])*dx+(Z[q]-Z[i])*dz)/(L*L))); d=((X[q]-X[i]-dx*u)**2+(Z[q]-Z[i]-dz*u)**2)**.5
                if d>m: m=d;k=q
            if m>t: keep_[k-a]=1; st.append((i,k)); st.append((k,j))
        c=1; p=a
        for q in range(a+1,b+1):
            if keep_[q-a]: d=((X[q]-X[p])**2+(Z[q]-Z[p])**2)**.5; c+=max(1,int(np.ceil(d/gap[e]))); p=q
        cnt[e]=c
        for q in range(a,b+1): pass
    off=np.zeros(n+1,np.int64)
    for e in range(n): off[e+1]=off[e]+cnt[e]
    px=np.empty(off[n]); pz=np.empty(off[n]); py=np.empty(off[n],np.float32)
    for e in nb.prange(n):
        a=ea[e]; b=eb[e]; st=[(a,b)]; keep_=np.zeros(b-a+1,np.uint8); keep_[0]=1; keep_[b-a]=1; t=tol[e]
        while st:
            i,j=st.pop(); 
            if j-i<2: continue
            dx=X[j]-X[i]; dz=Z[j]-Z[i]; L=max((dx*dx+dz*dz)**.5,1e-6); m=0.; k=-1
            for q in range(i+1,j):
                u=min(1.,max(0.,((X[q]-X[i])*dx+(Z[q]-Z[i])*dz)/(L*L))); d=((X[q]-X[i]-dx*u)**2+(Z[q]-Z[i]-dz*u)**2)**.5
                if d>m: m=d;k=q
            if m>t: keep_[k-a]=1; st.append((i,k)); st.append((k,j))
        w=off[e]; s=0.; S=np.zeros(b-a+1)
        for q in range(a+1,b+1): S[q-a]=S[q-a-1]+((X[q]-X[q-1])**2+(Z[q]-Z[q-1])**2)**.5
        def_=yo[e]; m1=yo[e+1]-yo[e]-1; T=max(S[b-a],1e-6)
        p=a; px[w]=X[a]; pz[w]=Z[a]; py[w]=y[def_]; w+=1
        for q in range(a+1,b+1):
            if keep_[q-a]:
                d=((X[q]-X[p])**2+(Z[q]-Z[p])**2)**.5; k=max(1,int(np.ceil(d/gap[e])))
                for i in range(1,k+1):
                    f=i/k; px[w]=X[p]+(X[q]-X[p])*f; pz[w]=Z[p]+(Z[q]-Z[p])*f; s=(S[p-a]+(S[q-a]-S[p-a])*f)/T*m1; g=min(int(s),m1-1) if m1>0 else 0; py[w]=y[def_+g]+(y[def_+g+1]-y[def_+g])*(s-g) if m1>0 else y[def_]; w+=1
                p=q
    return off,px,pz,py
tr=cls>=9; tol=np.where(tr,.45,np.where(cls>=7,.18,.09)); gap=np.where(tr,40.,24.); off,px,pz,py=simp(X,Z,ea,eb,y,yo,h,ln,tol,gap,0); L('points',len(px),'per edge',len(px)/n)
# long edges are cut so that every piece stays near its tile
a_,b_,o0,o1,src=[],[],[],[],[]; cs=np.concatenate([[0],np.cumsum(np.hypot(np.diff(px),np.diff(pz)))]); el=cs[off[1:]-1]-cs[off[:-1]]; big=np.nonzero(el>880)[0]; keepm=np.ones(n,bool); keepm[big]=False; nx2=[];nz2=[]; nn=len(NX)
for e in big:
    k=int(np.ceil(el[e]/820)); v=na[e]; p=off[e]; last=off[e+1]-1
    for q in range(1,k+1):
        r=last if q==k else int(np.searchsorted(cs,cs[off[e]]+el[e]*q/k)); r=min(max(r,p+1),last)
        if q<k and r<last: w=nn; nn+=1; nx2.append(px[r]); nz2.append(pz[r])
        else: w=nb_[e]; r=last
        a_.append(v); b_.append(w); o0.append(p); o1.append(r+1); src.append(e); v=w; p=r
        if r==last: break
k=np.nonzero(keepm)[0]; EA=np.concatenate([na[k],np.array(a_,int)]); EB=np.concatenate([nb_[k],np.array(b_,int)]); O0=np.concatenate([off[k],np.array(o0,int)]); O1=np.concatenate([off[k+1],np.array(o1,int)]); SRC=np.concatenate([k,np.array(src,int)]); NX=np.concatenate([NX,nx2]); NZ=np.concatenate([NZ,nz2]); NE=len(EA); L('edges',NE,'nodes',len(NX))
NODEQ=np.rint((NX-OX)*10).astype('i8'),np.rint((NZ-OZ)*10).astype('i8')
@nb.njit(parallel=True)
def bbox(px,pz,O0,O1):
    r=np.empty((len(O0),2))
    for e in nb.prange(len(O0)): a,b=O0[e],O1[e]; r[e,0]=(px[a:b].min()+px[a:b].max())/2; r[e,1]=(pz[a:b].min()+pz[a:b].max())/2
    return r
bb=bbox(px,pz,O0,O1); ti=((bb[:,0]-OX)//T).astype(int); tj=((bb[:,1]-OZ)//T).astype(int); key=tj*NI+ti; o=np.lexsort((bb[:,0]//128,bb[:,1]//128,key)); EA,EB,O0,O1,SRC,key=EA[o],EB[o],O0[o],O1[o],SRC[o],key[o]
fl=(flag[SRC]&(0x7ff|16384)).astype('u4'); fl|=np.where(urb[SRC],512,0).astype('u4'); fl|=np.where(one[SRC]!=0,2048,0).astype('u4'); fl|=np.where(one[SRC]<0,4096,0).astype('u4'); elen=(np.concatenate([[0],np.cumsum(np.hypot(np.diff(px),np.diff(pz)))])); elen=(elen[O1-1]-elen[O0]).astype('f4')
QX=np.rint((px-OX)*10).astype('i8'); QZ=np.rint((pz-OZ)*10).astype('i8'); QY=np.rint(py*50).astype('i8')
@nb.njit
def snap(QX,QZ,O0,O1,EA,EB,nx,nz):
    for e in range(len(O0)): QX[O0[e]]=nx[EA[e]]; QZ[O0[e]]=nz[EA[e]]; QX[O1[e]-1]=nx[EB[e]]; QZ[O1[e]-1]=nz[EB[e]]
snap(QX,QZ,O0,O1,EA,EB,*NODEQ)
@nb.njit
def vint(v):
    out=np.empty(len(v)*5,np.uint8); w=0
    for x in v:
        u=(x<<1)^(x>>63)
        while u>127: out[w]=(u&127)|128; w+=1; u>>=7
        out[w]=u; w+=1
    return out[:w]
@nb.njit
def uint_(v):
    out=np.empty(len(v)*5,np.uint8); w=0
    for x in v:
        while x>127: out[w]=(x&127)|128; w+=1; x>>=7
        out[w]=x; w+=1
    return out[:w]
HW=np.clip(np.rint(hw[SRC]*20),1,255).astype('u1'); st=np.searchsorted(key,np.arange(NI*NJ+1)); mask=np.load('../mask.npy'); style=np.load('../style.npy')
G=np.load('../bake_ground.npy',mmap_mode='r'); SDF=np.load('../bake_sdf.npy',mmap_mode='r'); K=np.load('../bake_cls.npy',mmap_mode='r'); COL=np.load('../bake_col.npy',mmap_mode='r')
b=np.load('../bld_a.npz'); b2=np.load('../bld_b.npz'); src_=np.concatenate([np.arange(len(b['nv'])),b2['src']]); bk=(b['tj'].astype(int)*NI+b['ti'])[src_]; keepb=~b2['gone']; bo=np.concatenate([[0],np.cumsum(b2['nv'])]); cen=b['cen'][src_]; bx=b2['xy']; BF,BU,BR,BC,BH=[b[k][src_] for k in('floors','use','roof','rgb','hm')];
q_=np.load('../park.npz'); pn=len(q_['nv']); bk=np.concatenate([bk,((q_['cen'][:,1]-OZ)//T).astype(int)*NI+((q_['cen'][:,0]-OX)//T).astype(int)]); keepb=np.concatenate([keepb,np.ones(pn,bool)]); bx=np.concatenate([bx,q_['xy']]); cen=np.concatenate([cen,q_['cen']]); BF=np.concatenate([BF,q_['bays']]); BU=np.concatenate([BU,q_['use']]); BR=np.concatenate([BR,np.zeros(pn,'u1')]); BC=np.concatenate([BC,np.zeros((pn,3),'u1')]); BH=np.concatenate([BH,np.zeros(pn,'f4')]); bnv=np.concatenate([b2['nv'],q_['nv']]); bo=np.concatenate([[0],np.cumsum(bnv)])      # parking areas
order=np.lexsort((cen[:,0]//64,cen[:,1]//64,bk)); order=order[keepb[order]]; bs=np.searchsorted(bk[order],np.arange(NI*NJ+1)); L('buildings kept',len(order))
P=np.load('../points.npy'); pi=((P['x']-OX)//T).astype(int); pj=((P['z']-OZ)//T).astype(int); ok=(pi>=0)&(pj>=0)&(pi<NI)&(pj<NJ); P=P[ok]; pk=(pj*NI+pi)[ok]; po=np.argsort(pk,kind='stable'); P=P[po]; ps=np.searchsorted(pk[po],np.arange(NI*NJ+1))
TOT=np.zeros(7)
def tile(id):
    j,i=divmod(id,NI); zc=zstandard.ZstdCompressor(level=12); R=[]; x0=OX+i*T; z0=OZ+j*T
    q=np.rint(np.asarray(G[j*64:j*64+64,i*64:i*64+64])*4).astype('i4'); d=q.copy(); d[:,1:]-=q[:,:-1]; d[1:,1:]-=q[:-1,1:]-q[:-1,:-1]; d[1:,0]=q[1:,0]-q[:-1,0]; u=d.astype('i2').view('u2') if 0 else (d&0xffff).astype('u2'); R.append(np.concatenate([(u&255).ravel(),(u>>8).ravel()]).astype('u1').tobytes() if q.any() else b'')
    s=np.asarray(SDF[j,i]).astype('i4'); 
    if (s==s[0,0]).all() and abs(s[0,0])==127: R.append(1 if s[0,0]>0 else 0)
    else: d=s.copy(); d[:,1:]-=s[:,:-1]; d[1:,0]-=s[:-1,0]; R.append((d&255).astype('u1').tobytes())
    R.append(np.asarray(K[j,i]).tobytes())
    a,e=st[id],st[id+1]
    c=np.zeros((196,196,3),'u1')
    for dj in(-1,0,1):
        for di in(-1,0,1):
            if 0<=j+dj<NJ and 0<=i+di<NI and mask[j+dj,i+di]:
                t=COL[j+dj,i+di]; ys=slice(0,2) if dj<0 else slice(2,194) if dj==0 else slice(194,196); xs=slice(0,2) if di<0 else slice(2,194) if di==0 else slice(194,196); c[ys,xs]=t[slice(190,192) if dj<0 else slice(0,192) if dj==0 else slice(0,2),slice(190,192) if di<0 else slice(0,192) if di==0 else slice(0,2)]
    z=c[...,1]==0
    if z.any(): c[z]=(26,46,60)
    sf=np.asarray(SDF[j,i]).astype('f4'); u=np.clip((np.arange(196)-1.5)/192*128,0,127.99); a0=u.astype(int); f0=u-a0; w=(sf[a0][:,a0]*(1-f0)+sf[a0][:,a0+1]*f0)*(1-f0[:,None])+(sf[a0+1][:,a0]*(1-f0)+sf[a0+1][:,a0+1]*f0)*f0[:,None]; lowg=np.asarray(G[j*64:j*64+65:8,i*64:i*64+65:8]).max()<1.5 or (sf<0).mean()>.35; q=np.clip((-w-45)/70,0,1)[...,None]*(1. if lowg else 0.); c=(c*(1-q)+np.array([26,46,60])*q+.5).astype('u1')
    if z[0].any() or z[-1].any() or z[:,0].any() or z[:,-1].any(): c[:2]=np.where(z[:2,:,None],c[2],c[:2]); c[-2:]=np.where(z[-2:,:,None],c[-3],c[-2:]); c[:,:2]=np.where(z[:,:2,None],c[:,2:3],c[:,:2]); c[:,-2:]=np.where(z[:,-2:,None],c[:,-3:-2],c[:,-2:])
    f=io.BytesIO(); Image.fromarray(c).save(f,'WEBP',quality=58,method=4); R.append(f.getvalue())
    if e>a:
        w=np.concatenate([np.arange(O0[k],O1[k]) for k in range(a,e)]); X_=QX[w]-i*T*10; Z_=QZ[w]-j*T*10; R.append(struct.pack('<I',e-a)+uint_(O1[a:e]-O0[a:e]).tobytes()+HW[a:e].tobytes()+vint(np.diff(X_,prepend=0)).tobytes()+vint(np.diff(Z_,prepend=0)).tobytes()+vint(np.diff(QY[w],prepend=0)).tobytes())
    else: R.append(b'')
    B_=order[bs[id]:bs[id+1]]
    if len(B_):
        nv=b_nv[B_]; o_=np.concatenate([np.arange(bo[k],bo[k+1]-1) for k in B_]); nv=nv-1; V=np.rint((bx[o_]-(x0,z0))*5).astype('i8'); fs=np.concatenate([[0],np.cumsum(nv)[:-1]]); D=np.diff(V,axis=0,prepend=0); F=V[fs]; D[fs]=np.diff(F,axis=0,prepend=0); tint=np.clip((BC[B_].astype(int).sum(1)//6),0,127); hm=np.nonzero(BH[B_]>0)[0]; ex=[len(hm)]
        for k in hm: ex+=[int(k),int(round(BH[B_[k]]*10))]
        R.append(struct.pack('<I',len(B_))+nv.astype('u1').tobytes()+BF[B_].tobytes()+BU[B_].tobytes()+BR[B_].tobytes()+tint.astype('u1').tobytes()+vint(D.ravel()).tobytes()+uint_(np.array(ex,'i8')).tobytes())
    else: R.append(b'')
    p=P[ps[id]:ps[id+1]]
    if len(p): r=np.zeros(len(p),dtype=[('k','u1'),('p','u1'),('x','<u2'),('z','<u2'),('n','<u4')]); r['k']=p['k']; r['p']=p['p']; r['x']=np.clip(np.rint((p['x']-x0)*20),0,40959); r['z']=np.clip(np.rint((p['z']-z0)*20),0,40959); r['n']=p['n']; R.append(struct.pack('<I',len(p))+r.tobytes())
    else: R.append(b'')
    out=[]
    for k,v in enumerate(R):
        if isinstance(v,int): out.append((v,0,b''))
        elif k==3: out.append((len(v),len(v),v))
        elif len(v)==0: out.append((0,0,b''))
        else: q=zc.compress(v); out.append((len(q),len(v),q))
    return id,out
b_nv=bnv; META='meta' in sys.argv; ids=np.nonzero((mask>0).ravel()|(np.diff(st)>0)|(np.diff(bs)>0))[0]; AREA=next((a[5:] for a in sys.argv if a.startswith('area=')),''); OUT='../area.map' if AREA else '../greece_new.map'      # area=x0,z0,x1,z1: only the squares of a part of the country, for tests
if AREA: x0_,z0_,x1_,z1_=map(float,AREA.split(',')); cx_,cz_=ids%NI*T+OX,ids//NI*T+OZ; ids=ids[(cx_+T>x0_-T)&(cx_<x1_+T)&(cz_+T>z0_-T)&(cz_<z1_+T)]
F=open(OUT,'r+b' if META else 'wb'); F.write(b'GRMP'+struct.pack('<I',1)+b'\0'*56); pos=64; IDX=[struct.pack('<I',len(ids))]
if META: IDX,pos=pickle.load(open('../pack_idx.pkl','rb')); F.seek(pos); F.truncate()
sub=[] if META else [int(v) for v in ids]; 
with ThreadPoolExecutor(4) as ex:
    for q in range(0,len(sub),512):
        for id,out in ex.map(tile,sub[q:q+512]):
            r=struct.pack('<III',id,int(style.ravel()[id]),int(st[id]))
            for k,(cl_,ul,v) in enumerate(out): r+=struct.pack('<QII',pos if v else 0,cl_,ul); F.write(v); pos+=len(v); TOT[k]+=len(v)
            IDX.append(r)
        if (q//512)%12==0: L(q,'/',len(sub),'MB',np.round(TOT/1e6,1))
if not META and not AREA: pickle.dump((IDX,pos),open('../pack_idx.pkl','wb'))
L('tiles MB',dict(zip(['dem','sdf','class','colour','roads','buildings','points'],np.round(TOT/1e6,1))))
S,SE=pickle.load(open('../names.pkl','rb')); RN=pickle.load(open('../net_names.pkl','rb'))[1]; deg=np.bincount(EA,minlength=len(NX))+np.bincount(EB,minlength=len(NX)); nf=np.minimum(deg,3).astype('u1'); nxq=(NODEQ[0]+OX*10).astype('<i4') if 0 else np.rint(NX*10).astype('<i4'); nzq=np.rint(NZ*10).astype('<i4')
AREA or np.savez('../graph.npz',NX=NX,NZ=NZ,EA=EA,EB=EB,cls=cls[SRC],flag=fl,elen=elen,deg=deg)
fer=pickle.load(open('../ferry.pkl','rb')) if os.path.exists('../ferry.pkl') else None
if fer: nf[np.unique(np.concatenate([fer['a'],fer['b']]))]|=4 if fer['a'].max()<len(nf) else 0
gr=struct.pack('<II',len(NX),NE)+nxq.tobytes()+nzq.tobytes()+nf.tobytes()+EA.astype('<u4').tobytes()+EB.astype('<u4').tobytes()+elen.astype('<f4').tobytes()+name[SRC].astype('<i4').tobytes()+ref[SRC].astype('<i2').tobytes()+fl.astype('<u2').tobytes()+cls[SRC].astype('u1').tobytes()+spd[SRC].tobytes()+lev[SRC].astype('i1').tobytes()+key.astype('<u4').tobytes()
import json; fj=json.dumps(dict(ports=[dict(n=p['n'],e=p['e'],x=round(float(p['x']),1),z=round(float(p['z']),1),node=int(p['node'])) for p in fer['ports']],links=[[int(a),int(b),int(round(l)),g.tolist(),nm] for a,b,l,g,nm in fer['links']]),ensure_ascii=False,default=float).encode()
D=np.load('../bake_dem.npy',mmap_mode='r'); far=np.rint(np.clip(np.asarray(G[::4,::4]),-10,3500)*4).astype('<i2'); fd=np.diff(far.astype('i4'),axis=1,prepend=0); fb=struct.pack('<II',far.shape[1],far.shape[0])+(fd&255).astype('u1').tobytes()+((fd>>8)&255).astype('u1').tobytes()
FC=np.load('../bake_far.npy'); z=(FC[...,1]==0)|(np.asarray(G[2::4,2::4])[:FC.shape[0],:FC.shape[1]]<=.02); FC[z]=(26,46,60); im=io.BytesIO(); Image.fromarray(FC).save(im,'WEBP',quality=72,method=4)
nt='\x00'.join(S).encode(); rt='\x00'.join(RN).encode(); se='\x01'.join('\x02'.join([s,e,k,'%.0f'%x,'%.0f'%z_,'%d'%min(w,9e6)]) for s,e,k,x,z_,w in SE).encode()
sec=[(b'INDEX',b''.join(IDX)),(b'GRAPH',gr),(b'FARDEM',fb),(b'NAMES',nt),(b'REFS',rt),(b'SEARCH',se),(b'FERRY',fj),(b'AIR',open('../air.bin','rb').read())]; toc=[]; zc=zstandard.ZstdCompressor(level=15 if AREA else 17,threads=4)
for k,v in sec: q=zc.compress(v); toc.append((k,pos,len(q),len(v))); F.write(q); pos+=len(q); print(k,len(v)/1e6,'->',len(q)/1e6)
v=im.getvalue(); toc.append((b'FARCOL',pos,len(v),len(v))); F.write(v); pos+=len(v); print('far colour',len(v)/1e6)
t=struct.pack('<I',len(toc))+b''.join(k.ljust(8,b'\0')+struct.pack('<QQQ',a,b2,c) for k,a,b2,c in toc); F.write(t); F.seek(8); F.write(struct.pack('<QQ',pos,len(t))); F.close(); L('%s %.1f MB'%(OUT,os.path.getsize(OUT)/1e6))
