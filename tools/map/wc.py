import urllib.request,os
from concurrent.futures import ThreadPoolExecutor
os.makedirs('../wc',exist_ok=True)
def dl(a):
    la,lo=a; n=f'ESA_WorldCover_10m_2021_v200_N{la}E{lo:03d}_Map.tif'; f='../wc/'+n
    if os.path.exists(f): return n
    try: b=urllib.request.urlopen('https://esa-worldcover.s3.eu-central-1.amazonaws.com/v200/2021/map/'+n,timeout=200).read(); open(f,'wb').write(b); return n
    except Exception as e: return n+' '+str(e)
with ThreadPoolExecutor(6) as x: print(list(x.map(dl,[(a,b) for a in(33,36,39) for b in(18,21,24,27)])))
