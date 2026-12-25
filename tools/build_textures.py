"""Compresses the source pictures (assets/textures) into game/data/textures. Only what changed is done again.
usage: build_textures.py [name ...]"""
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
SRC, OUT = os.path.join(ROOT, 'assets', 'textures'), os.path.join(ROOT, 'game', 'data', 'textures')
TOOL = os.path.join(ROOT, 'out', 'texcomp' + ('.exe' if os.name == 'nt' else ''))


def build_tool():
    tp = os.path.join(ROOT, 'third_party')
    src = os.path.join(ROOT, 'tools', 'texcomp.cpp')
    if os.path.exists(TOOL) and os.path.getmtime(TOOL) > os.path.getmtime(src):
        return
    os.makedirs(os.path.dirname(TOOL), exist_ok=True)
    subprocess.check_call(['g++', '-O3', '-march=native', '-w', '-I', tp + '/bc7enc_rdo', '-I', tp + '/stb', src, tp + '/bc7enc_rdo/bc7enc.cpp', tp + '/bc7enc_rdo/rgbcx.cpp', '-o', TOOL])


def write_means(files):  # mean colours: the shaders divide by them to give a texture another colour
    from PIL import Image
    text = '// Mean colours of the textures (linear light). Written by tools/build_textures.py\n#ifndef TEXTUREMEANS_HLSLI\n#define TEXTUREMEANS_HLSLI\n'
    linear = [v / 255 / 12.92 if v / 255 <= 0.04045 else ((v / 255 + 0.055) / 1.055) ** 2.4 for v in range(256)]
    for name, path in files:
        im = Image.open(path)
        im.draft('RGB', (512, 512))
        h, n = im.convert('RGB').histogram(), im.width * im.height
        text += 'static const float3 mean_%s = float3(%s);\n' % (name, ', '.join('%.4f' % (sum(a * b for a, b in zip(h[c * 256:c * 256 + 256], linear)) / n) for c in range(3)))
    text += '#endif\n'
    path = os.path.join(ROOT, 'shaders', 'texturemeans.hlsli')
    if not os.path.exists(path) or open(path).read() != text:
        open(path, 'w').write(text)


def main():
    build_tool()
    os.makedirs(OUT, exist_ok=True)
    jobs, means = [], []
    for line in open(os.path.join(ROOT, 'tools', 'texture_list.txt')):
        line = line.split('#')[0].split()
        if not line or (sys.argv[1:] and line[0] not in sys.argv[1:]):
            continue
        name, kind, size, source = line
        a, b = os.path.join(SRC, source), os.path.join(OUT, name + '.dds')
        parts = [os.path.join(SRC, p) for p in source.split('+')]
        if kind == 'colour':
            means.append((name, parts[0]))
        if not os.path.exists(b) or os.path.getmtime(b) < max(map(os.path.getmtime, parts)):
            jobs.append((name, [TOOL, a, b, kind, size]))
    if not sys.argv[1:]:
        write_means(means)
    with ThreadPoolExecutor(max(1, (os.cpu_count() or 4) - 1)) as ex:
        for (name, _), p in zip(jobs, ex.map(lambda j: subprocess.run(j[1], capture_output=True, text=True), jobs)):
            print(name, 'ok' if p.returncode == 0 else 'FAILED ' + p.stdout + p.stderr, flush=True)


main()
