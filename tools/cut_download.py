"""The map of the download: Attica, and a square around every other place where one can start (src/ui/UIManager.cpp). Uses cut_region.py.
usage: cut_download.py <greece.map> <out.map> <out landmarks.bin> [squares of 2 km more on every side]"""
import os
import re
import subprocess
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
more = int(sys.argv[4]) if len(sys.argv) > 4 else 0
areas = [(168, 206, 196, 241), (250, 264, 239, 249), (257, 265, 294, 304)]  # Attica with Poros and Aegina, Mykonos, Santorini
wide = {'Thessaloniki': 11, 'Rhodes': 9, 'Corfu': 9}
for name, x, z in re.findall(r'^        \{"[^"]*", "([^"]*)", "[^"]*", "[^"]*", (-?\d+), (-?\d+), \d+\},', open(os.path.join(ROOT, 'src', 'ui', 'UIManager.cpp'), encoding='utf-8').read(), re.M):
    i, j = int(x) // 2048 + 200, int(z) // 2048 + 192
    if any(a + 3 <= i <= b - 3 and c + 3 <= j <= d - 3 for a, b, c, d in areas):
        continue
    r = wide.get(name, 7) + more
    areas.append((max(i - r, 0), min(i + r, 455), max(j - r, 0), min(j + r, 391)))
    print(name, areas[-1])
subprocess.check_call([sys.executable, os.path.join(ROOT, 'tools', 'cut_region.py'), sys.argv[1], sys.argv[2], *[str(v) for a in areas for v in a], '-landmarks', os.path.join(ROOT, 'game', 'data', 'map', 'landmarks.bin'), sys.argv[3]])
