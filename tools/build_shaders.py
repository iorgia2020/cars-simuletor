"""Compiles shaders/*.hlsl to DXIL. usage: build_shaders.py <output folder>
The list of shaders is shaders/shaders.txt:  name  file  entry  profile  [DEFINE=1 ...]
dxc comes from the Windows SDK (Visual Studio 2022 installs it), from PATH, or from the variable DXC. On Linux dxc.exe runs through wine."""
import glob
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
SRC = os.path.join(ROOT, 'shaders')


def find_dxc():
    if os.environ.get('DXC'):
        return os.environ['DXC']
    p = shutil.which('dxc')
    if p:
        return p
    kits = sorted(glob.glob(r'C:\Program Files (x86)\Windows Kits\10\bin\*\x64\dxc.exe'))
    if kits:
        return kits[-1]
    sys.exit('dxc.exe was not found: install the Windows 10/11 SDK with Visual Studio, or set the variable DXC')


def doubles(file):
    b = open(file, 'rb').read()
    for at in struct.unpack_from('<%dI' % struct.unpack_from('<I', b, 28)[0], b, 32):
        if b[at:at + 4] == b'SFI0' and struct.unpack_from('<Q', b, at + 8)[0] & 0x21:
            return True
    return False


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    jobs = []
    for line in open(os.path.join(SRC, 'shaders.txt')):
        line = line.split('#')[0].split()
        if line:
            jobs.append((line[0], line[1], line[2], line[3], line[4:]))
    common = b''.join(open(f, 'rb').read() for f in sorted(glob.glob(os.path.join(SRC, '*.hlsli'))))
    stamp_file = os.path.join(ROOT, 'out', 'shader_hashes.json')
    try:
        stamps = json.load(open(stamp_file))
    except (OSError, ValueError):
        stamps = {}
    dxc = find_dxc()
    run = [dxc] if os.name == 'nt' or not dxc.endswith('.exe') else ['wine', dxc]
    env = dict(os.environ, WINEDEBUG='-all')

    def one(job):
        name, file, entry, profile, defines = job
        text = open(os.path.join(SRC, file), 'rb').read()
        h = hashlib.sha1(common + text + repr(job).encode()).hexdigest()
        target = os.path.join(out, name + '.dxil')
        if stamps.get(name) == h and os.path.exists(target):
            return name, h, 0, ''
        cmd = run + ['-nologo', '-T', profile, '-E', entry, '-O3', '-HV', '2021', '-Qstrip_debug', '-Qstrip_reflect', '-Wno-ignored-attributes', '-I', '.']
        for d in defines:
            cmd += ['-D', d]
        cmd += ['-Fo', os.path.relpath(target, SRC), file]
        p = subprocess.run(cmd, cwd=SRC, capture_output=True, text=True, env=env, errors='replace')
        msg = '\n'.join(l for l in (p.stdout + p.stderr).splitlines() if l.strip() and 'X connection' not in l and 'explicit kill' not in l)
        if not p.returncode and doubles(target):  # a choice between plain numbers, x ? 0.5 : 0.25, is made in double precision: write 0.5f
            os.remove(target)
            return name, h, 1, '%s needs double precision, which many graphics cards do not have\n' % name
        if p.returncode:
            return name, None, 1, msg
        return name, h, 0, msg

    if not jobs:
        return
    failed = 0
    with ThreadPoolExecutor(4) as ex:
        for name, h, bad, msg in ex.map(one, jobs):
            if msg:
                print('== %s\n%s' % (name, msg), flush=True)
            failed += bad
            if h:
                stamps[name] = h
            else:
                stamps.pop(name, None)
    wanted = {j[0] + '.dxil' for j in jobs}
    for f in os.listdir(out):
        if f.endswith('.dxil') and f not in wanted:
            os.remove(os.path.join(out, f))
    os.makedirs(os.path.dirname(stamp_file), exist_ok=True)
    json.dump(stamps, open(stamp_file, 'w'), indent=0)
    print('shaders: %d ready, %d failed' % (len(jobs) - failed, failed))
    sys.exit(1 if failed else 0)


main()
