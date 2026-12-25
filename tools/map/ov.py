"""Overture Maps reader: finds the GeoParquet row groups that touch Greece through HTTP range requests and saves only those columns."""
import urllib.request,re,io,json,sys,os,time,struct,pyarrow.parquet as pq,pyarrow as pa
from concurrent.futures import ThreadPoolExecutor
U='https://overturemaps-us-west-2.s3.us-west-2.amazonaws.com/'; REL='release/2026-12-16.0/'; BB=(19.2,34.6,29.8,41.85)
def get(u,rng=None,t=5):
    for k in range(t):
        try:
            r=urllib.request.Request(u,headers={'Range':'bytes=%d-%d'%rng} if rng else {}); return urllib.request.urlopen(r,timeout=90).read()
        except Exception as e: er=e; time.sleep(1.5*(k+1))
    raise er
def ls(prefix):
    o=[];tok=None
    while True:
        u=U+'?list-type=2&prefix='+urllib.parse.quote(prefix)+(('&continuation-token='+urllib.parse.quote(tok)) if tok else ''); x=get(u).decode()
        o+=[(k,int(s)) for k,s in re.findall(r'<Key>([^<]*)</Key>.*?<Size>(\d+)</Size>',x,re.S)]; m=re.search(r'<NextContinuationToken>([^<]*)<',x)
        if not m: return o
        tok=m[1]
class F(io.RawIOBase):
    """Random access over HTTP with a small read-ahead cache"""
    def __init__(s,k,n): s.u=U+urllib.parse.quote(k); s.n=n; s.p=0; s.c=[]
    def readable(s): return True
    def seekable(s): return True
    def seek(s,o,w=0): s.p=o if w==0 else (s.p+o if w==1 else s.n+o); return s.p
    def tell(s): return s.p
    def read(s,n=-1):
        if n<0: n=s.n-s.p
        n=min(n,s.n-s.p)
        if n<=0: return b''
        for a,b in s.c:
            if a<=s.p and s.p+n<=a+len(b): r=b[s.p-a:s.p-a+n]; s.p+=n; return r
        e=min(s.n,s.p+max(n,1<<16)); b=get(s.u,(s.p,e-1)); s.c=(s.c+[(s.p,b)])[-6:]; r=b[:n]; s.p+=n; return r
    def readinto(s,b): r=s.read(len(b)); b[:len(r)]=r; return len(r)
def foot(k,n):
    f=F(k,n); b=get(f.u,(max(0,n-(1<<20)),n-1)); L=struct.unpack('<I',b[-8:-4])[0]
    f.c=[(n-len(b),b)]
    if L+8>len(b): b=get(f.u,(n-L-8,n-1)); f.c=[(n-len(b),b)]
    return pq.ParquetFile(f),f
def groups(md):
    ix={md.schema.column(i).path:i for i in range(md.num_columns)}; o=[]
    for g in range(md.num_row_groups):
        r=md.row_group(g); s=lambda p:r.column(ix[p]).statistics
        a,b,c,d=s('bbox.xmin'),s('bbox.xmax'),s('bbox.ymin'),s('bbox.ymax')
        if a is None or (a.min<=BB[2] and b.max>=BB[0] and c.min<=BB[3] and d.max>=BB[1]): o.append(g)
    return o
def index(theme,typ):
    fs=ls(f'{REL}theme={theme}/type={typ}/'); 
    def one(x):
        p,f=foot(*x); return x,groups(p.metadata),p.metadata.num_row_groups,p.metadata.num_rows
    with ThreadPoolExecutor(12) as ex: return [r for r in ex.map(one,fs)]
if __name__=='__main__':
    for a in sys.argv[1:]:
        t=time.time(); th,ty=a.split('/'); R=index(th,ty); H=[(x,g) for x,g,_,_ in R if g]; json.dump(H,open(f'../log/ix_{ty}.json','w')); print(a,'files',len(R),'with Greece',len(H),'groups',sum(len(g) for _,g in H),'GB of files %.1f'%(sum(x[1] for x,g in H)/1e9),'%.0fs'%(time.time()-t),flush=True)
