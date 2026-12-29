#!/usr/bin/env python3
"""An animal model (from Ludo, or anywhere) ready for arc_fauna (0.10.84): turned to face +z, its back straightened, sized, and a light far version.

    python3 tools/animal_import.py deer.glb --kind deer --out assets/animals/deer.arcm            and assets/animals/deer_far.arcm
    python3 tools/animal_import.py stag.glb --kind deer --out assets/animals/stag.arcm --length 1.9

The game loads a folder of them with arc_fauna_models("assets/animals"): deer.arcm, sheep.arcm, cow.arcm, horse.arcm, wolf.arcm, rabbit.arcm, gull.arcm, crow.arcm,
duck.arcm, fish.arcm (any that are there), and NAME_1.arcm, NAME_2.arcm for other looks of a kind (deer_1.arcm: a stag). ARC finds legs, neck, tail and wings by itself.

A model that works: one unrigged mesh with one texture, standing on four straight, separate legs, looking straight ahead; a bird gliding, wings level and spread.
For Ludo: create3DModelImage "exact side profile view of a ... facing left, head NOT turned to the camera, all four legs separately visible", then create3DModel
(prop, target_num_faces 6000, texture_type simple).

  --kind K         deer sheep cow horse wolf rabbit gull crow duck fish: its size, and how it is straightened
  --length M       metres from nose to tail (a bird: between the wing tips) instead of the usual
  --turn DEG       extra turn about y, if it guessed the front wrong (180: back to front)
  --bright F       lighten the texture (default: by itself; 1 = as it is)
  --far N          triangles of the far version (700, more if it falls apart; 0 = none)      --texture N   its texture's size (512)
Needs numpy, Pillow and meshoptimizer (pip)."""
import argparse, io, json, os, struct, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
LENGTH = {'deer': 1.75, 'sheep': 1.35, 'cow': 2.45, 'horse': 2.45, 'wolf': 1.60, 'rabbit': 0.42, 'gull': 1.24, 'crow': 0.92, 'duck': 0.84, 'fish': 0.36}
BIRDS = ('gull', 'crow', 'duck')


def read_glb(path):
    import numpy as np
    from PIL import Image
    b = open(path, 'rb').read()
    if b[:4] != b'glTF': sys.exit('animal_import: %s is not a .glb file' % path)
    n = struct.unpack('<I', b[12:16])[0]; j = json.loads(b[20:20 + n]); d = b[28 + n:]
    def view(i): v = j['bufferViews'][i]; o = v.get('byteOffset', 0); return d[o:o + v['byteLength']]
    def acc(i):
        a = j['accessors'][i]; v = j['bufferViews'][a['bufferView']]; o = v.get('byteOffset', 0) + a.get('byteOffset', 0)
        t = {5126: '<f4', 5125: '<u4', 5123: '<u2', 5121: 'u1'}[a['componentType']]; c = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}[a['type']]
        if v.get('byteStride', 0) not in (0, c * np.dtype(t).itemsize): sys.exit('animal_import: interleaved vertices: export the model again')
        return np.frombuffer(d, t, a['count'] * c, o).reshape(-1, c)
    P, U, I, at = [], [], [], 0
    for m in j['meshes']:
        for p in m['primitives']:
            q = acc(p['attributes']['POSITION']).astype('f8'); P.append(q); U.append(acc(p['attributes']['TEXCOORD_0']).astype('f8')); I.append(acc(p['indices']).reshape(-1, 3).astype('i8') + at); at += len(q)
    tex = Image.open(io.BytesIO(view(j['images'][0]['bufferView']))).convert('RGB')
    mat = (j.get('materials') or [{}])[0].get('pbrMetallicRoughness', {}); t = mat.get('baseColorTexture', {}).get('index')
    if t is not None: tex = Image.open(io.BytesIO(view(j['images'][j['textures'][t]['source']]['bufferView']))).convert('RGB')
    return np.concatenate(P), np.concatenate(U), np.concatenate(I), tex


def write_glb(path, P, U, I, tex, size):
    import numpy as np
    used = np.unique(I); re = np.full(len(P), -1); re[used] = np.arange(len(used)); P, U, I = P[used], U[used], re[I]
    a, b, c = P[I[:, 0]], P[I[:, 1]], P[I[:, 2]]; fn = np.cross(b - a, c - a); key = np.unique(np.round(P, 5), axis=0, return_inverse=True)[1].reshape(-1); N = np.zeros((key.max() + 1, 3))
    for k in range(3): np.add.at(N, key[I[:, k]], fn)
    N = N[key]; N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)   # smooth over the texture's seams
    t = tex.copy(); t.thumbnail((size, size)); o = io.BytesIO(); t.save(o, 'JPEG', quality=88); parts = [P.astype('<f4').tobytes(), N.astype('<f4').tobytes(), U.astype('<f4').tobytes(), I.astype('<u4').tobytes(), o.getvalue()]
    views, blob = [], b''
    for p in parts: views.append({'buffer': 0, 'byteOffset': len(blob), 'byteLength': len(p)}); blob += p + b'\0' * (-len(p) % 4)
    ac = lambda v, t_, n, ty, **k: dict(bufferView=v, componentType=t_, count=n, type=ty, **k)
    js = {'asset': {'version': '2.0'}, 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0}], 'buffers': [{'byteLength': len(blob)}], 'bufferViews': views,
          'meshes': [{'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1, 'TEXCOORD_0': 2}, 'indices': 3, 'material': 0}]}], 'images': [{'bufferView': 4, 'mimeType': 'image/jpeg'}], 'textures': [{'source': 0}],
          'materials': [{'pbrMetallicRoughness': {'baseColorTexture': {'index': 0}, 'metallicFactor': 0, 'roughnessFactor': 1}}],
          'accessors': [ac(0, 5126, len(P), 'VEC3', min=P.min(0).tolist(), max=P.max(0).tolist()), ac(1, 5126, len(P), 'VEC3'), ac(2, 5126, len(P), 'VEC2'), ac(3, 5125, I.size, 'SCALAR')]}
    h = json.dumps(js).encode(); h += b' ' * (-len(h) % 4)
    open(path, 'wb').write(struct.pack('<4sIIII', b'glTF', 2, 28 + len(h) + len(blob), len(h), 0x4E4F534A) + h + struct.pack('<II', len(blob), 0x004E4942) + blob)


def turn(P, a):
    import numpy as np
    s, c = np.sin(a), np.cos(a); Q = P.copy(); Q[:, 0] = c * P[:, 0] + s * P[:, 2]; Q[:, 2] = -s * P[:, 0] + c * P[:, 2]; return Q


def shape(P, kind, extra):
    """facing +z, straight, the middle over the origin"""
    import numpy as np
    P = P - (P.min(0) + P.max(0)) / 2; ext = P.max(0) - P.min(0); H = ext[1]
    if kind in BIRDS:
        if ext[2] > ext[0]: P = turn(P, np.pi / 2)
        ends = [np.abs(P[P[:, 2] * s > (P[:, 2] * s).max() * 0.9][:, 0]).max() for s in (1, -1)]   # the tail is the wider end
        if ends[0] > ends[1]: P = turn(P, np.pi)
    else:
        if ext[0] > ext[2]: P = turn(P, np.pi / 2)
        if kind == 'fish': low = [np.ptp(P[P[:, 2] * s > (P[:, 2] * s).max() * 0.96][:, 1]) for s in (1, -1)]; back = low[0] > low[1]   # the tail fin is the taller end
        else: feet = P[P[:, 1] < P[:, 1].min() + 0.05 * H]; over = lambda s: (P[:, 2] * s).max() - (feet[:, 2] * s).max(); back = over(-1) > over(1) + 0.04 and kind != 'wolf'   # the head hangs out further than the tail (not a wolf's)
        if back: P = turn(P, np.pi)
    if extra: P = turn(P, np.radians(extra))
    if kind not in BIRDS and kind != 'fish':
        body = P[(P[:, 1] > np.quantile(P[:, 1], 0.45)) & (np.abs(P[:, 2]) < 0.3 * np.ptp(P[:, 2]))]   # the trunk's own direction, then what is left of the bend
        k = np.polyfit(body[:, 2], body[:, 0], 1)[0]; P = turn(P, -np.arctan(k))
    if kind not in BIRDS:
        z = np.linspace(P[:, 2].min(), P[:, 2].max(), 25); mid = []
        for q in z:
            s = P[np.abs(P[:, 2] - q) < 0.045 * np.ptp(P[:, 2])]; s = s[s[:, 1] > np.quantile(P[:, 1], 0.42)] if len(s[s[:, 1] > np.quantile(P[:, 1], 0.42)]) > 8 else s
            mid.append((np.quantile(s[:, 0], 0.05) + np.quantile(s[:, 0], 0.95)) / 2 if len(s) > 3 else 0)
        c = np.polyfit(z, mid, 4); P[:, 0] -= np.polyval(c, P[:, 2])
    return P


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); ap.add_argument('model'); ap.add_argument('--kind', required=True, choices=sorted(LENGTH)); ap.add_argument('--out', required=True)
    ap.add_argument('--length', type=float, default=0); ap.add_argument('--turn', type=float, default=0); ap.add_argument('--bright', type=float, default=0); ap.add_argument('--far', type=int, default=700); ap.add_argument('--texture', type=int, default=512); a = ap.parse_args()
    import numpy as np
    P, U, I, tex = read_glb(a.model); P = shape(P, a.kind, a.turn); long_ = P[:, 0 if a.kind in BIRDS else 2]; P *= (a.length or LENGTH[a.kind]) / np.ptp(long_); P[:, 2] -= (P[:, 2].min() + P[:, 2].max()) / 2
    P[:, 1] -= (P[:, 1].min() + P[:, 1].max()) / 2 if a.kind == 'fish' else P[:, 1].min()
    T = np.asarray(tex).astype('f4') / 255; f = a.bright or float(np.clip(0.86 / max(np.quantile(T.max(2), 0.97), 0.05), 1, 1.9)); tex = type(tex).fromarray(np.uint8(np.clip(T * f, 0, 1) * 255 + 0.5)) if hasattr(type(tex), 'fromarray') else __import__('PIL.Image').Image.fromarray(np.uint8(np.clip(T * f, 0, 1) * 255 + 0.5))
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True); tmp = tempfile.mkdtemp()
    def put(J, out, size, more=()):
        g = os.path.join(tmp, 'a.glb'); write_glb(g, P, U, J, tex, size); subprocess.run([sys.executable, os.path.join(HERE, 'mesh2arcm.py'), g, out, '--no-material', '--texture-size', str(size), *more], check=True, stdout=subprocess.DEVNULL); print('%s: %d triangles, %d KB' % (out, len(J), os.path.getsize(out) // 1024))
    put(I, a.out, a.texture)
    if a.far:
        import meshoptimizer as mo
        # joined over the texture's seams: a corner's colour is the same on both sides
        key, first, inv = np.unique(np.round(P, 5), axis=0, return_index=True, return_inverse=True); W = P[first].astype('f4'); K = inv.reshape(-1)[I].astype('u4').reshape(-1); o = np.zeros_like(K)
        def area(T): T = T.reshape(-1, 3); return np.linalg.norm(np.cross(W[T[:, 1]] - W[T[:, 0]], W[T[:, 2]] - W[T[:, 0]]), axis=1).sum()
        def lost(T):   # how far the furthest parts (a leg, an ear) are from what is left, as a share of its length
            T = T.reshape(-1, 3); r = np.random.default_rng(1); w = r.dirichlet((1, 1, 1), (len(T), 24)).astype('f4'); S = np.einsum('tsk,tkc->tsc', w, W[T]).reshape(-1, 3); return np.quantile([((S - p) ** 2).sum(1).min() for p in W[::5]], 0.99) ** 0.5 / np.ptp(W[:, 2])
        want = a.far
        while True:   # a tangled mesh (three faces on one edge) uses the triangles up before its body is kept: give it more
            n = mo.simplify(o, K, W, target_index_count=want * 3, target_error=1.0); left = area(o[:n]) / area(K); gone = lost(o[:n])
            if (left > 0.94 and gone < 0.03) or want * 3 > len(K) * 0.7: break
            want = int(want * 1.2)
        print('far version: %d triangles, %.0f%% of its surface%s' % (n // 3, left * 100, '' if want == a.far else ' (%d were too few)' % a.far))
        J = first[o[:n]].reshape(-1, 3); put(J, os.path.splitext(a.out)[0] + '_far.arcm', a.texture, ['--bake-colors'])   # coloured corners, no texture


if __name__ == '__main__': main()
