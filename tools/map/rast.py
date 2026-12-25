"""Copernicus DEM GLO-30, WorldCover classes and Sentinel-2 composite tiles for Greece (1 degree / 3 degree COGs)."""
import urllib.request,os,sys,time
from concurrent.futures import ThreadPoolExecutor
os.makedirs('../dem',exist_ok=True)
def dl(a):
    u,f=a
    if os.path.exists(f): return 1
    for t in range(4):
        try: b=urllib.request.urlopen(u,timeout=120).read(); open(f+'.t','wb').write(b); os.rename(f+'.t',f); return 1
        except urllib.error.HTTPError as e:
            if e.code in(403,404): return 0
        except Exception as e: pass
        time.sleep(2)
    print('fail',u); return 0
J=[]
for la in range(34,42):
    for lo in range(19,30): n=f'Copernicus_DSM_COG_10_N{la:02d}_00_E{lo:03d}_00_DEM'; J.append((f'https://copernicus-dem-30m.s3.eu-central-1.amazonaws.com/{n}/{n}.tif',f'../dem/{la}_{lo}.tif'))
with ThreadPoolExecutor(8) as ex: r=list(ex.map(dl,J)); print(len(J),sum(r))
