"""Makes game/data/people/people.bin from the avatars of the Microsoft Rocketbox library (MIT): smoother meshes, skeletons, movements.
One skeleton of bones for everybody, each person with its own lengths; movements are turned into rotations of the bones."""
import os
import struct

import numpy as np

import fbx
from build_car import octahedral

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
SRC, OUT = os.path.join(ROOT, 'assets', 'people'), os.path.join(ROOT, 'game', 'data', 'people')
PEOPLE = [('man', 'Male_Adult_09'), ('woman', 'Female_Adult_08'), ('mechanic', 'Wood_Male_01'), ('dealer', 'Business_Male_02'), ('saleswoman', 'Business_Female_02'),
          ('brother', 'Male_Adult_07'), ('master', 'Male_Adult_05'), ('tasos', 'Male_Adult_10'), ('leonidas', 'Business_Male_04'), ('rea', 'Female_Adult_13'),  # of the story
          ('sofia', 'Female_Adult_01'), ('eleni', 'Female_Adult_05'), ('marina', 'Female_Adult_12'), ('katerina', 'Female_Adult_14'), ('anna', 'Female_Adult_15'), ('petros', 'Male_Adult_01'),
          ('thanasis', 'Male_Adult_03'), ('sam', 'Male_Adult_04'), ('kostas', 'Male_Adult_08'), ('giannis', 'Male_Adult_14'), ('erik', 'Male_Adult_16'), ('alexis', 'Male_Adult_20'), ('officer', 'Police_Male_07')]  # on the streets
MOVES = [  # name in the game, file, goes round, seconds that are used
    ('idle', 'm_idle_neutral_01', 1, 0), ('look', 'm_idle_look_around_01', 0, 0), ('wait', 'm_idle_waiting_01', 1, 16), ('walk', 'm_walk_neutral', 1, 0), ('run', 'm_run_neutral', 1, 0), ('crouch_in', 'm_crouch_in', 0, 0),
    ('crouch', 'm_crouch_idle', 1, 0), ('crouch_out', 'm_crouch_out', 0, 0), ('crouch_work', 'm_crouch_gestic', 1, 0), ('work', 'm_work_mid', 1, 0), ('work_table', 'm_work_table', 1, 0), ('sit_down', 'm_sit_down_chair_left', 0, 0),
    ('sit', 'm_sit_chair_idle_neutral_01', 1, 8), ('stand_up', 'm_sit_stand_up_chair_left', 0, 0), ('door', 'm_try_door_outwards', 0, 0), ('talk', 'm_gestic_talk_neutral_01', 1, 14),
    ('talk2', 'm_gestic_talk_neutral_02', 1, 9), ('talk3', 'm_gestic_talk_neutral_03', 1, 9), ('talk_calm', 'm_gestic_talk_relaxed_01', 1, 8), ('talk_lively', 'm_gestic_talk_excited_01', 1, 8),
    ('listen', 'm_gestic_listen_neutral_01', 1, 9), ('nod', 'm_gestic_listen_accept_01', 0, 4), ('laugh', 'm_gestic_laugh_low', 0, 4), ('text', 'm_cell_phone_textmessage', 1, 9),
    ('idle2', 'm_idle_neutral_03', 1, 9), ('idle3', 'm_idle_neutral_05', 1, 9), ('look2', 'm_idle_look_around_02', 0, 6), ('wave', 'm_wave_01', 0, 4),
    ('shrug', 'm_gestic_shrug_01', 0, 3), ('cough', 'm_idle_cough_01', 0, 4), ('walk_cool', 'm_walk_cool_01', 1, 0), ('walk_neutral', 'm_walk_neutral_01', 1, 0),
    ('walk_other', 'm_walk_neutral_02', 1, 0), ('walk_slow', 'm_walk_slow_01', 1, 0), ('walk_stroll', 'm_walk_stroll_01', 1, 0), ('talk2_f', 'f_gestic_talk_neutral_02', 1, 9),
    ('talk3_f', 'f_gestic_talk_neutral_03', 1, 9), ('talk_calm_f', 'f_gestic_talk_relaxed_01', 1, 8), ('talk_lively_f', 'f_gestic_talk_excited_01', 1, 8), ('listen_f', 'f_gestic_listen_neutral_01', 1, 9),
    ('nod_f', 'f_gestic_listen_accept_01', 0, 4), ('laugh_f', 'f_gestic_laugh_low', 0, 4), ('text_f', 'f_cell_phone_textmessage', 1, 9), ('idle2_f', 'f_idle_neutral_03', 1, 9),
    ('idle3_f', 'f_idle_neutral_05', 1, 9), ('look_f', 'f_idle_look_around_02', 0, 6), ('wave_f', 'f_wave_01', 0, 4), ('shrug_f', 'f_gestic_shrug_01', 0, 3),
    ('cough_f', 'f_idle_cough_01', 0, 4), ('walk_cool_f', 'f_walk_cool_01', 1, 0), ('walk_neutral_f', 'f_walk_neutral_01', 1, 0), ('walk_other_f', 'f_walk_neutral_02', 1, 0),
    ('walk_slow_f', 'f_walk_slow_01', 1, 0), ('walk_stroll_f', 'f_walk_stroll_01', 1, 0), ('talk_f', 'f_gestic_talk_neutral_01', 1, 9), ('talk_angry_f', 'f_gestic_talk_angry_01', 1, 8),
    ('angry', 'm_idle_angry_01', 1, 8), ('wait_f', 'f_idle_waiting_01', 1, 9), ('hair_f', 'f_idle_touch_hair_01', 0, 5), ('scratch', 'm_idle_scratch_head_01', 0, 5),
    ('phone_talk', 'm_cell_phone_talk_01', 1, 10), ('phone_listen', 'm_cell_phone_listen_01', 1, 8), ('walk_proud_f', 'f_walk_self-assured', 1, 0),
    ('idle_f', 'f_idle_neutral_01', 1, 0), ('walk_f', 'f_walk_neutral', 1, 0), ('run_f', 'f_run_neutral', 1, 0)]
FACE = ('Eye', 'Jaw', 'Lip', 'Tongue', 'Mouth', 'Masseter', 'Caninus', 'Cheek', 'brow', 'Nose', 'lip')
# Parts of the face that move by themselves, must match enum FacePart in src/people/Face.h. The other bones of the face belong to the head
PARTS = [('MJaw', 'MTongue'), ('MBottomLip', 'LMouthBottom', 'RMouthBottom'), ('MUpperLip', 'LUpperlip', 'RUpperlip'), ('LMouthCorner',), ('RMouthCorner',), ('LEyeBlinkTop',), ('REyeBlinkTop',),
         ('LEyeBlinkBottom', 'REyeBlinkBottom'), ('LEye',), ('REye',), ('RInnerEyebrow', 'LInnerEyebrow', 'MMiddleEyebrow', 'ROuterEyebrow', 'LOuterEyebrow')]
# The people of the library are drawn a little like dolls: large heads, short legs and arms. Real measures: a man is about 7.6 heads tall, his legs are 46 % of him.
# (length, thickness) of the limbs; the trunk: width, height, depth; height of the whole person in metres
SHAPE = {False: dict(thigh=(1.17, 0.94), calf=(1.17, 0.94), arm=(1.15, 0.95), hand=0.98, neck=(1.12, 0.92), head=0.965, trunk=(0.95, 1.0, 0.96), tall=1.81),
         True: dict(thigh=(1.11, 0.97), calf=(1.11, 0.97), arm=(1.11, 0.97), hand=0.98, neck=(1.05, 0.97), head=1.01, trunk=(0.97, 1.0, 0.97), tall=1.72)}
PART = {'Bip01 ' + n: k for k, q in enumerate(PARTS) for n in q}
TURN = np.diag([-1.0, 1.0, -1.0])  # the library looks along +z, the game along -z


def bones_of(s):
    index = {}
    order = []

    def go(i, above):
        n = s.label(i)
        if s.items[i].props[2] == 'Mesh' or 'Footsteps' in n or any(f in n for f in FACE) or 'Nub' in n or 'Ponytail' in n:
            return
        index[n] = len(order)
        order.append((n, above, i))
        me = index[n]
        for c in s.children(i, 'Model'):
            go(c, me)

    for i in s.models:
        if s.parent(i) is None and s.label(i) == 'Bip01':
            go(i, -1)
    return order


def quaternion(m):
    t = np.trace(m)
    if t > 0:
        r = np.sqrt(1 + t) * 2
        q = [(m[2, 1] - m[1, 2]) / r, (m[0, 2] - m[2, 0]) / r, (m[1, 0] - m[0, 1]) / r, r / 4]
    else:
        i = int(np.argmax(np.diag(m)))
        j, k = (i + 1) % 3, (i + 2) % 3
        r = np.sqrt(max(1 + m[i, i] - m[j, j] - m[k, k], 1e-12)) * 2
        q = [0, 0, 0, (m[k, j] - m[j, k]) / r]
        q[i], q[j], q[k] = r / 4, (m[j, i] + m[i, j]) / r, (m[k, i] + m[i, k]) / r
    q = np.array(q)
    return q / np.linalg.norm(q)


def person(name, file, bones):
    s = fbx.Scene(os.path.join(SRC, file + '.fbx'))
    own = {n: i for n, _, i in bones_of(s)}
    number = {n: k for k, n in enumerate(bones)}
    geometry = next(i for i, k in s.items.items() if k.name == 'Geometry' and k.get('Vertices'))
    g = s.items[geometry]
    model = next(m for m, _ in s.above[geometry] if m in s.models)
    stand = TURN @ s.local(model)[:3, :3]  # the mesh lies on its back in the file
    P = np.array(g.value('Vertices'), float).reshape(-1, 3) * 0.01 @ stand.T
    if P[:, 1].min() < -0.2:  # this one lies below its skeleton in the file
        P[:, 1] -= P[:, 1].min()
    poly = np.array(g.value('PolygonVertexIndex'))
    layer = lambda n: g.get(n)
    ends = np.nonzero(poly < 0)[0]
    idx = np.where(poly < 0, -poly - 1, poly)
    ne = layer('LayerElementNormal')
    nn = np.array(ne.value('Normals'), float).reshape(-1, 3)
    if ne.value('ReferenceInformationType') == 'IndexToDirect':
        nn = nn[np.array(ne.value('NormalsIndex'))]
    if ne.value('MappingInformationType') != 'ByPolygonVertex':
        nn = nn[idx]
    nn = nn @ stand.T
    ue = layer('LayerElementUV')
    uv = np.array(ue.value('UV'), float).reshape(-1, 2)[np.array(ue.value('UVIndex'))]
    me = layer('LayerElementMaterial')
    pm = np.array(me.value('Materials'))
    tris, corner, mats = [], [], []
    a = 0
    for f, e in enumerate(ends):
        for k in range(a + 1, e):
            corner.append((a, k, k + 1))
            mats.append(pm[f] if len(pm) > 1 else pm[0])
        a = e + 1
    corner, mats = np.array(corner), np.array(mats)
    names = [s.label(k) for k in s.children(model, 'Material')]
    kind = np.array([1 if 'head' in n else 2 if 'opac' in n or 'glass' in n else 0 for n in names])[mats]
    W = np.zeros((len(P), len(bones) + len(PARTS)))
    bind, pivots = {}, {}
    head = number['Bip01 Head']

    def carrier(i):  # the bone that this one belongs to: small ones of the face move with the head
        while i is not None:
            n = s.label(i)
            if n in number:
                return number[n]
            i = s.parent(i)
        return head

    for d in s.children(geometry, 'Deformer'):
        for c in s.children(d, 'Deformer'):
            b = [k for k, _ in s.below.get(c, []) if k in s.models]
            if not b or s.items[c].get('Indexes') is None:
                continue
            q = s.items[c]
            part = PART.get(s.label(b[0]))
            if part is not None:  # its place in the pose of the model
                pivots.setdefault(part, []).append(TURN @ np.array(q.value('TransformLink')).reshape(4, 4).T[:3, 3] * 0.01)
            np.add.at(W[:, len(bones) + part if part is not None else carrier(b[0])], np.array(q.value('Indexes')), np.array(q.value('Weights')))
            if s.label(b[0]) in number:
                bind[number[s.label(b[0])]] = np.array(q.value('TransformLink')).reshape(4, 4).T
    # rest: lengths of the bones, place of all of them in the pose of the model
    rest = np.zeros((len(bones), 3))
    world = [None] * len(bones)
    for k, n in enumerate(bones):
        m = s.local(own[n])
        rest[k] = m[:3, 3] * 0.01
        p = PARENT[k]
        world[k] = m if p < 0 else world[p] @ m
    place = [bind.get(k, world[k]) for k in range(len(bones))]
    inverse = []
    for m in place:
        q = np.eye(4)
        q[:3, :3] = TURN @ (m[:3, :3] / np.linalg.norm(m[:3, :3], axis=0))
        q[:3, 3] = TURN @ m[:3, 3] * 0.01
        inverse.append(q)
    rest[0] = place[0][:3, 3] * 0.01
    # ---- the measures of a real person
    shape = SHAPE['Female' in file]
    D, new = [], []
    for k, n in enumerate(bones):
        r = inverse[k][:3, :3]
        limb = {'Thigh': 'thigh', 'Calf': 'calf', 'UpperArm': 'arm', 'Forearm': 'arm', 'Neck': 'neck'}.get(n.split()[-1])
        if limb:
            a, c = shape[limb]
            d = r @ np.diag([a, c, c]) @ r.T
        elif n == 'Bip01 Head':
            d = np.eye(3) * shape['head']
        elif 'Hand' in n or 'Finger' in n:
            d = np.eye(3) * shape['hand']
        elif 'Foot' in n or 'Toe' in n:
            d = np.eye(3)
        else:
            d = np.diag(shape['trunk'])
        D.append(d)
        p = PARENT[k]
        new.append(inverse[k][:3, 3] if p < 0 else new[p] + D[p] @ (inverse[k][:3, 3] - inverse[p][:3, 3]))
    move_ = lambda q, k: (q - inverse[k][:3, 3]) @ D[k].T + new[k]
    M = sum(W[:, k:k + 1] * move_(P, k) for k in range(len(bones))) + W[:, len(bones):].sum(1, keepdims=True) * move_(P, head)
    ground, up = P[:, 1].min(), M[:, 1].min()
    scale = shape['tall'] / (M[:, 1].max() - up)
    fit = lambda q: (np.asarray(q) - [0, up, 0]) * scale + [0, ground, 0]
    nn = nn / np.linalg.norm(nn, axis=1, keepdims=True)
    turned = np.zeros_like(nn)
    share = W[idx]
    for k in range(len(bones)):
        turned += (share[:, k:k + 1] + (share[:, len(bones):].sum(1, keepdims=True) if k == head else 0)) * (nn @ np.linalg.inv(D[k]))
    nn = turned
    P = fit(M)
    pivots = {k: [fit(move_(q, head)) for q in v] for k, v in pivots.items()}
    for k in range(len(bones)):
        p = PARENT[k]
        if p >= 0:  # the same way, seen from the bone above
            r = inverse[p][:3, :3]
            rest[k] = r.T @ D[p] @ r @ rest[k] * scale
    rest[0] = np.linalg.inv(TURN) @ fit(new[0])
    for k in range(len(bones)):
        inverse[k][:3, 3] = fit(new[k])
        inverse[k] = np.linalg.inv(inverse[k])
    # ---- corners, then every triangle into four on a round surface (PN triangles, halfway points)
    cp, cn, cu, cw = P[idx], nn / np.linalg.norm(nn, axis=1, keepdims=True), uv, W[idx]
    T = [x[corner] for x in (cp, cn, cu, cw)]
    for level in range(1):
        p, n, u, w = T
        i, j = [0, 1, 2], [1, 2, 0]
        a, b, na, nb = p[:, i], p[:, j], n[:, i], n[:, j]
        d = b - a
        b1 = (2 * a + b - (d * na).sum(2, keepdims=True) * na) / 3
        b2 = (2 * b + a + (d * nb).sum(2, keepdims=True) * nb) / 3
        mp = (a + b) / 8 + (b1 + b2) * 3 / 8
        flat = (na * nb).sum(2, keepdims=True) < 0.2
        mp = np.where(flat, (a + b) / 2, mp)
        mn = na + nb
        mn /= np.linalg.norm(mn, axis=2, keepdims=True) + 1e-9
        mu, mw = (u[:, i] + u[:, j]) / 2, (w[:, i] + w[:, j]) / 2
        quad = [np.concatenate([x, y], 1) for x, y in ((p, mp), (n, mn), (u, mu), (w, mw))]
        rule = np.array([(0, 3, 5), (3, 1, 4), (5, 4, 2), (3, 4, 5)])
        T = [q[:, rule].reshape(-1, 3, q.shape[2]) for q in quad]
        kind = np.repeat(kind, 4)
    p, n, u, w = [x.reshape(-1, x.shape[2]) for x in T]
    top = np.argsort(-w, 1)[:, :4]
    tw = np.take_along_axis(w, top, 1)
    tw /= tw.sum(1, keepdims=True) + 1e-9
    q = np.floor(tw * 255 + 0.5)
    q[:, 0] += 255 - q.sum(1)
    order = np.argsort(kind.repeat(3), kind='stable')
    key = np.concatenate([np.round(p / 2e-5), np.round(n * 500), np.round(u * 16384), kind.repeat(3)[:, None], top], 1).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    inv = inv.reshape(-1)[order]
    v = np.zeros(len(first), np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('a', '<f4', 2), ('b', '<f4', 2)]))
    v['p'], v['n'] = p[first], np.round(np.clip(octahedral(n[first]), -1, 1) * 32767)
    v['c'] = np.clip(q[first], 0, 255)
    v['a'] = np.stack([u[first, 0], 1 - u[first, 1]], 1)
    t = top[first]
    v['b'] = np.stack([t[:, 0] + t[:, 1] * 64 + t[:, 2] * 4096, t[:, 3] + kind.repeat(3)[first] * 64], 1)
    counts = [int((kind == k).sum() * 3) for k in range(3)]
    pivot = np.array([np.mean(pivots[k], 0) if k in pivots else place[head][:3, 3] * 0.01 @ TURN.T for k in range(len(PARTS))])
    print('%-11s %6d triangles %6d corners, height %.2f m, materials %s' % (name, len(kind), len(v), p[:, 1].max(), counts), names)
    head_ = struct.pack('<32s5I', name.encode(), len(v), len(inv), *counts)
    return head_ + pivot.astype('<f4').tobytes() + rest.astype('<f4').tobytes() + np.array([m[:3].reshape(-1) for m in inverse], '<f4').tobytes() + v.tobytes() + inv.astype('<u4').tobytes(), rest


def move(name, file, loop, seconds, bones, hip):
    s = fbx.Scene(os.path.join(SRC, 'moves', file + '.max.fbx'))
    own = {s.label(i): i for i in s.models}
    curves = s.curves()
    end = max(t[-1] for c in curves.values() for q in c.values() for t, _ in q)
    full = end
    if seconds:
        end = min(end, seconds)
    n = max(int(round(end * 30)), 1) + 1
    times = np.linspace(0, end, n)
    more = 15 if seconds and loop and full > end + 0.6 else 0  # a cut loop: its end runs into its beginning
    n += more
    times = np.concatenate([times, end + np.arange(1, more + 1) / 30])
    root, turns = np.zeros((n, 3)), np.zeros((n, len(bones), 4))
    for k, b in enumerate(bones):
        i = own.get(b)
        c = curves.get(i, {}) if i is not None else {}
        val = lambda what: np.stack([np.interp(times, t, v) for t, v in c[what]], 1) if what in c else None
        t, r = val('T'), val('R')
        for f in range(n):
            m = s.local(i, None if t is None else t[f], None if r is None else r[f], (1, 1, 1)) if i is not None else np.eye(4)
            q = m[:3, :3]
            if PARENT[k] < 0:
                q = TURN @ q
                root[f] = TURN @ m[:3, 3] * 0.01
            turns[f, k] = quaternion(q)
            if f and turns[f, k] @ turns[f - 1, k] < 0:
                turns[f, k] *= -1
    if more:
        for f in range(more):
            k = f / more
            k = k * k * (3 - 2 * k)
            last = n - more + f
            root[f] = root[last] * (1 - k) + root[f] * k
            q = turns[last] * np.where((turns[last] * turns[f]).sum(1, keepdims=True) < 0, -1, 1) * (1 - k) + turns[f] * k
            turns[f] = q / np.linalg.norm(q, axis=1, keepdims=True)
        n -= more
        root, turns = root[:n], turns[:n]
        for f in range(1, n):
            turns[f] *= np.where((turns[f] * turns[f - 1]).sum(1, keepdims=True) < 0, -1, 1)
    way = root[-1] - root[0]
    speed = 0.0
    if loop and np.hypot(way[0], way[2]) > 0.4:  # stays on its place in the file: the game moves the person
        speed = float(np.hypot(way[0], way[2]) / end)
        k = np.linspace(0, 1, n)[:, None]
        root[:, [0, 2]] -= k * way[[0, 2]]
    root[:, [0, 2]] -= root[0, [0, 2]]
    print('%-11s %4d pictures, %.2f s, %.2f m/s, height of the hips %.2f..%.2f, ends at %s' % (name, n, end, speed, root[:, 1].min(), root[:, 1].max(), root[-1].round(2)))
    h = struct.pack('<32sIffI', name.encode(), n, end, speed, loop)
    return h + root.astype('<f4').tobytes() + np.round(turns * 32767).astype('<i2').tobytes()


PARENT = []


def main():
    s = fbx.Scene(os.path.join(SRC, PEOPLE[0][1] + '.fbx'))
    tree = bones_of(s)
    bones = [n for n, _, _ in tree]
    PARENT[:] = [p for _, p, _ in tree]
    assert len(bones) + len(PARTS) <= 64
    out = [struct.pack('<4s4I', b'GCPE', 2, len(bones), len(PEOPLE), len(MOVES))]
    out += [struct.pack('<32si', n.encode(), p) for n, p in zip(bones, PARENT)]
    hips = None
    for name, file in PEOPLE:
        b, rest = person(name, file, bones)
        hips = hips if hips is not None else rest[0, 1]
        out.append(b)
    for m in MOVES:
        out.append(move(*m, bones, hips))
    os.makedirs(OUT, exist_ok=True)
    b = b''.join(out)
    open(os.path.join(OUT, 'people.bin'), 'wb').write(b)
    print(len(bones), 'bones, %.1f MB' % (len(b) / 1e6))


if __name__ == '__main__':
    main()
