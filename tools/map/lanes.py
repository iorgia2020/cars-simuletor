"""Stage C2: what OpenStreetMap knows about every road: lanes in each direction, width, pavements, parked cars, surface, lamps, turn arrows. ../osm/ways.pkl + ../net_a.npz -> ../net_l.npz, one entry per edge, along the drawn direction"""
import numpy as np,shapely,pickle,time,re
from common import *
t0=time.time(); L=lambda *a:print(*a,'%.0fs'%(time.time()-t0),flush=True)
A=np.load('../net_a.npz'); X,Z,ea,eb,cls,flag,one=[A[k] for k in('X','Z','ea','eb','cls','flag','one')]; n=len(ea)
W=pickle.load(open('../osm/ways.pkl','rb')); L('ways',len(W))
SKIP={'proposed','construction','corridor','elevator','platform','abandoned','razed','raceway'}
W=[w for w in W if w[2].get('highway') not in SKIP]; g=shapely.from_wkb(np.array([w[3] for w in W],object)); T=[w[2] for w in W]; del W
xy,gi=shapely.get_coordinates(g,return_index=True); x,z=fwd(xy[:,0],xy[:,1]); L('points',len(x))
def key(x,z): return ((np.rint(np.asarray(x)*1000).astype('i8')+(1<<30))<<31)|(np.rint(np.asarray(z)*1000).astype('i8')+(1<<30))
P1,P2=np.uint64(0x9E3779B97F4A7C15),np.uint64(0xC2B2AE3D27D4EB4F)
def pair(a,b): h=(a.astype('u8')*P1)^((b.astype('u8')+np.uint64(77))*P2); return h^(h>>np.uint64(29))
k=key(x,z); m=np.nonzero(gi[1:]==gi[:-1])[0]; fw=pair(k[m],k[m+1]); o=np.argsort(fw,kind='stable'); fw=fw[o]; way=gi[m][o]
K=key(X,Z); q=np.arange(len(X)-1); a,b=pair(K[q],K[q+1]),pair(K[q+1],K[q]); d=np.hypot(np.diff(X),np.diff(Z)).astype('f4')
def find(h): i=np.minimum(np.searchsorted(fw,h),len(fw)-1); return np.where(fw[i]==h,way[i],-1)
f,r=find(a),find(b); w=np.where(f>=0,f,r); back=(f<0)&(r>=0); nv=eb-ea; e=np.repeat(np.arange(n),nv); s=np.arange(len(e))+np.repeat(ea-np.concatenate([[0],np.cumsum(nv)[:-1]]),nv); w,back,d=w[s],back[s],d[s]; ok=w>=0; L('pieces with a way',ok.sum(),'of',len(ok))
e,w,back,d=e[ok],w[ok],back[ok],d[ok]; o=np.lexsort((w,e)); e,w,back,d=e[o],w[o],back[o],d[o]; new=np.concatenate([[True],(e[1:]!=e[:-1])|(w[1:]!=w[:-1])]); st=np.nonzero(new)[0]; tot=np.add.reduceat(d,st); rev=np.add.reduceat(np.where(back,d,0),st)*2>tot; E,V=e[st],w[st]
o=np.lexsort((tot,E)); last=np.concatenate([E[o][1:]!=E[o][:-1],[True]]); pick=o[last]; ew=np.full(n,-1); er=np.zeros(n,bool); ew[E[pick]]=V[pick]; er[E[pick]]=rev[pick]; L('edges with a way',(ew>=0).sum(),'of',n)
for c in range(11): print('  class',c,'%.3f'%(ew[cls==c]>=0).mean(),end=''); 
print()
num=re.compile(r'^\s*(\d+(?:[.,]\d+)?)')
def number(v): q=num.match(v or ''); return float(q.group(1).replace(',','.')) if q else 0
def count(v): return int(min(number(v),15)) if v else 0
NO={'no','none','no_parking','no_stopping','no_standing','fire_lane'}; YES={'lane','street_side','on_kerb','half_on_kerb','yes','on_street','marked','parallel','diagonal','perpendicular','shoulder','separate'}
U=np.unique(ew[ew>=0]); N=len(T); lt=np.zeros(N,'u1'); lf=np.zeros(N,'u1'); lb=np.zeros(N,'u1'); wd=np.zeros(N,'f4'); sw=np.zeros(N,'u1'); pk=np.zeros(N,'u1'); sf=np.zeros(N,'u1'); sm=np.zeros(N,'u1'); lit=np.zeros(N,'u1'); mk=np.zeros(N,'u1'); tf=np.zeros(N,'i4'); tb=np.zeros(N,'i4'); pl=np.full(N,99,'f4'); bus=np.zeros(N,'u1'); emb=np.zeros(N,'u1')
TURN={'':0}; SURF=dict(asphalt=1,concrete=2,paved=1,paving_stones=3,sett=4,cobblestone=4,unhewn_cobblestone=4,pebblestone=5,gravel=5,fine_gravel=5,compacted=6,unpaved=6,ground=7,dirt=7,earth=7,mud=7,sand=8,grass=9,rock=10,wood=11,metal=12); SM=dict(excellent=1,good=2,intermediate=3,bad=4,very_bad=5,horrible=6,very_horrible=7,impassable=8)
def turns(v):
    v=(v or '').replace('none','').replace('through;through','through')
    if not v.strip('| '): return 0
    return TURN.setdefault(v,len(TURN))
def swap(b): return ((b&5)<<1)|((b&10)>>1)                                 # bits 1 right yes, 2 left yes, 4 right no, 8 left no
for i in U:
    t=T[i]; ow=t.get('oneway') in('yes','true','1','-1') or t.get('junction') in('roundabout','circular') or t.get('highway') in('motorway',); minus=t.get('oneway')=='-1'; full=count(t.get('lanes')); a,b=count(t.get('lanes:forward')),count(t.get('lanes:backward')); m=count(t.get('lanes:both_ways'))
    tl=t.get('turn:lanes'); F=t.get('turn:lanes:forward'); B=t.get('turn:lanes:backward')
    if ow:
        a=full or (len(tl.split('|')) if tl else 0); b=0
        if minus: a,b=b,a; B,F=tl,None
        else: F=F or tl
    elif not(a and b):
        if F and not a: a=len(F.split('|'))
        if B and not b: b=len(B.split('|'))
        if full>=2:
            if a and not b: b=max(full-a,1)
            elif b and not a: a=max(full-b,1)
            elif not a: b=full//2; a=full-b
        elif full==1: a=b=0
    lt[i]=full or a+b; lf[i]=a; lb[i]=b; wd[i]=min(number(t.get('width') or t.get('width:carriageway') or t.get('est_width')),40)
    v=t.get('sidewalk') or t.get('sidewalk:both') or ''; q=0
    if v in('both','yes','separate','shared'): q=3
    elif v=='right': q=1|8
    elif v=='left': q=2|4
    elif v in('no','none'): q=12
    for side,bit in(('right',1),('left',2)):
        y=t.get('sidewalk:'+side)
        if y: q=(q&~(bit|bit<<2))|(bit<<2 if y in NO else bit)
    sw[i]=q; q=0
    for side,bit in(('right',1),('left',2)):
        y=t.get('parking:'+side) or t.get('parking:both') or t.get('parking:lane:'+side) or t.get('parking:lane:both')
        if y: q|=bit<<2 if y in NO else (bit if y in YES else 0)
    pk[i]=q; sf[i]=SURF.get(t.get('surface',''),0); sm[i]=SM.get(t.get('smoothness',''),0); y=t.get('lit'); lit[i]=0 if not y else (1 if y in('no','disused') else 2); y=t.get('lane_markings'); mk[i]=0 if not y else (1 if y=='no' else 2)
    tf[i]=turns(F); tb[i]=turns(B); y=t.get('placement') or t.get('placement:forward')
    if y and ':' in y and full:
        k_,w_=y.split(':')[:2]; w_=count(w_); p={'left_of':w_-1,'right_of':w_,'middle_of':w_-.5}.get(k_)
        if p is not None and ow: pl[i]=full/2-p                                # lanes from the drawn line to the middle of the carriageway, to the right
    y=t.get('bus:lanes') or t.get('bus:lanes:forward') or ''; bus[i]=1 if 'designated' in y or t.get('busway:right')=='lane' or t.get('busway') in('lane','yes') else 0
    emb[i]=(1 if t.get('embankment')=='yes' else 0)|(2 if t.get('cutting')=='yes' else 0)
L('tags read, turn lanes',len(TURN))
has=ew>=0; g_=lambda v,z=0: np.where(has,v[np.maximum(ew,0)],z).astype(v.dtype); R=er
LF,LB=g_(lf),g_(lb); LF,LB=np.where(R,LB,LF),np.where(R,LF,LB); TF,TB=g_(tf),g_(tb); TF,TB=np.where(R,TB,TF),np.where(R,TF,TB); SW,PK=g_(sw),g_(pk); SW,PK=np.where(R,swap(SW),SW),np.where(R,swap(PK),PK); PL=g_(pl,99); PL=np.where(R&(PL<90),-PL,PL)
np.savez('../net_l.npz',total=g_(lt),lf=LF,lb=LB,width=g_(wd),walk=SW,park=PK,surf=g_(sf),smooth=g_(sm),lit=g_(lit),mark=g_(mk),tf=TF,tb=TB,place=PL,bus=g_(bus),emb=g_(emb),has=has); pickle.dump(list(TURN),open('../turns.pkl','wb'))
C=np.concatenate([[0],np.cumsum(np.hypot(np.diff(X),np.diff(Z)))]); ln=C[eb]-C[ea]; LT=g_(lt)
for c in range(9): m=cls==c; print('class',c,'km %.0f'%(ln[m].sum()/1000),'lanes known %.2f'%(ln[m&(LT>0)].sum()/ln[m].sum()),'pavement %.2f'%(ln[m&(SW>0)].sum()/ln[m].sum()),'lit %.2f'%(ln[m&(g_(lit)>0)].sum()/ln[m].sum()),'surface %.2f'%(ln[m&(g_(sf)>0)].sum()/ln[m].sum()))
print('direction disagrees',int((has&(one!=0)&(LT>0)&np.where(one>0,LB>0,LF>0)).sum()),'of',int((has&(one!=0)&(LT>0)).sum())); L('saved')
