"""Makes tests/toyface.glb: a toy head in two materials (skin, eyes) with morph targets, some of them stored sparse.
    python3 tests/make_toyface.py tests/toyface.glb
Everything is a function of a few numbers (how open the jaw is, how far the brows are up ...); a shape is the head made again with one changed."""
import json, struct, sys, numpy as np
RX, RY, RZ = .5, .6, .5
def head_z(x, y): return RZ * np.sqrt(np.maximum(1 - (x / RX) ** 2 - (y / RY) ** 2, 0.02))
def grid(nu, nv, wrap):   # quads of a (nv + 1) x nu grid, u going round when wrap
    I = []
    for v in range(nv):
        for u in range(nu if wrap else nu - 1):
            a, b = v * nu + u, v * nu + (u + 1) % nu; I += [a, a + nu, b, b, a + nu, b + nu]
    return I
def ball(c, r, nu=20, nv=12, v0=0.0, v1=1.0):
    v, u = np.meshgrid(np.linspace(v0, v1, nv + 1) * np.pi, np.arange(nu) / nu * 2 * np.pi, indexing='ij')
    return np.stack([c[0] + r[0] * np.sin(v) * np.sin(u), c[1] + r[1] * np.cos(v), c[2] + r[2] * np.sin(v) * np.cos(u)], -1).reshape(-1, 3), grid(nu, nv, True)
REST = dict(jaw=0, smile=0, oh=0, lid=.12, brow=0, angry=0, look_x=0, look_y=0, wide=0)
def build(**k):
    p = dict(REST, **k); skin, eyes = [], []
    P, I = ball((0, 0, 0), (RX, RY, RZ), 40, 26)
    chin = np.clip((-.15 - P[:, 1]) / .3, 0, 1) * np.clip(P[:, 2] / .3 + .4, 0, 1); P[:, 1] -= .11 * p['jaw'] * chin; skin.append((P, I, (.93, .70, .52)))
    skin.append((*ball((0, .06, -.03), (.53, .60, .53), 40, 9, 0, .34), (.35, .20, .10)))                         # hair
    for s in (-1, 1): skin.append((*ball((s * .5, .0, 0), (.06, .11, .09), 12, 8), (.90, .64, .47)))              # ears
    skin.append((*ball((0, -.06, .50), (.065, .075, .08), 14, 10), (.90, .58, .45)))                              # nose
    ex, ey, h, w = .18, .10, .125 + .02 * p['wide'], .105
    for s in (-1, 1):
        c = (s * ex, ey, .40); eyes.append((*ball(c, (w, h, .09), 20, 12), (.97, .97, .97)))
        d = (s * ex + .045 * p['look_x'], ey + .05 * p['look_y'], .478); eyes.append((*ball(d, (.05, .055, .018), 16, 8), (.10, .22, .35))); eyes.append((*ball((d[0], d[1], d[2] + .006), (.026, .028, .018), 12, 8), (.02, .02, .02)))
        n = 11; Q = []   # the lid: a sheet that comes down in front of the eye, always the same distance out
        for v in np.linspace(0, 1, 7):
            for u in np.linspace(-1, 1, n):
                a = max(1 - u * u, 0) ** .5; top, bot = ey + (h + .012) * a, ey - (h + .012) * a
                Q.append((s * ex + (w + .012) * u, top + (bot - top) * v * p['lid'], .395 + (.112 * a if v > 0 else .06 * a)))
        skin.append((np.array(Q), grid(n, 6, False), (.86, .60, .44)))
        t, r = np.meshgrid(np.linspace(-1, 1, 9), np.arange(8) / 8 * 2 * np.pi, indexing='ij'); rad = .022 * np.sqrt(np.maximum(1 - (t * .97) ** 2, 0.02))   # brows
        x = s * ex + t * .11; y = ey + .185 - .03 * t * t + .07 * p['brow'] + .05 * p['angry'] * t * s + .02 * p['wide']
        skin.append((np.stack([x, y + rad * np.cos(r), .445 - .04 * t * t + rad * np.sin(r)], -1).reshape(-1, 3), grid(8, 8, True), (.30, .17, .09)))
    a = np.arange(32) / 32 * 2 * np.pi; cx = np.cos(a) * (.16 + .035 * p['smile'] - .085 * p['oh']); up = np.sin(a)
    op = np.where(up > 0, up * (.012 + .05 * p['oh'] + .02 * p['jaw']), up * (.012 + .06 * p['oh'] + .15 * p['jaw']))
    def ring(k, out):
        y = -.30 + op * k + 2.6 * p['smile'] * (cx * cx * k * k - .012)
        return np.stack([cx * k, y, head_z(cx * k, y + .11 * p['jaw'] * np.clip((-.15 - y) / .3, 0, 1)) + out], -1)
    skin.append((np.concatenate([ring(k, .006) for k in (0.02, .5, 1)]), grid(32, 2, True), (.28, .05, .06)))       # the inside of the mouth
    lips = []
    for r in np.arange(8) / 8 * 2 * np.pi: q = ring(1, .008 + .017 * np.sin(r)); q[:, 0] += np.cos(a) * .017 * np.cos(r); q[:, 1] += np.sin(a) * .017 * np.cos(r); lips.append(q)
    skin.append((np.concatenate(lips + lips[:1]), grid(32, 8, True), (.80, .32, .30)))
    out = []
    for ps in (skin, eyes):
        P = np.concatenate([q[0] for q in ps]); C = np.concatenate([np.tile(q[2], (len(q[0]), 1)) for q in ps]); I = []; b = 0
        for q in ps: I += [i + b for i in q[1]]; b += len(q[0])
        I = np.array(I).reshape(-1, 3); N = np.zeros_like(P); f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
        for k in range(3): np.add.at(N, I[:, k], f)
        l = np.linalg.norm(N, axis=1, keepdims=True); N = np.where(l > 1e-12, N / np.maximum(l, 1e-12), [0, 0, 1]); out.append((P + [0, .75, 0], N, C, I.reshape(-1)))
    return out
SHAPES = dict(smile=dict(smile=1), frown=dict(smile=-1), jaw_open=dict(jaw=1), oh=dict(oh=1), blink=dict(lid=1), brows_up=dict(brow=1), angry=dict(angry=1), sad=dict(angry=-1),
              surprised=dict(wide=1, brow=.7, lid=.0), look_left=dict(look_x=1), look_right=dict(look_x=-1), look_up=dict(look_y=1), look_down=dict(look_y=-1))
bufs, views, acc = [], [], []
def view(b): off = sum(len(x) for x in bufs); views.append(dict(buffer=0, byteOffset=off, byteLength=len(b))); bufs.append(b + b'\0' * (-len(b) % 4)); return len(views) - 1
def add(a, t, comp):
    d = dict(bufferView=view(a.tobytes()), componentType=comp, count=len(a), type=t)
    if t == 'VEC3': d['min'] = a.min(0).tolist(); d['max'] = a.max(0).tolist()
    acc.append(d); return len(acc) - 1
def add_sparse(a):
    a = a.astype('<f4'); ix = np.nonzero(np.abs(a).max(1) > 1e-6)[0]
    if not len(ix) or len(ix) > len(a) // 2: return add(a, 'VEC3', 5126)
    acc.append(dict(componentType=5126, count=len(a), type='VEC3', min=a.min(0).tolist(), max=a.max(0).tolist(), sparse=dict(count=len(ix), indices=dict(bufferView=view(ix.astype('<u2').tobytes()), componentType=5123), values=dict(bufferView=view(a[ix].tobytes()))))); return len(acc) - 1
rest = build(); made = {k: build(**v) for k, v in SHAPES.items()}; prims = []
for m, (P, N, C, I) in enumerate(rest):
    pr = dict(attributes=dict(POSITION=add(P.astype('<f4'), 'VEC3', 5126), NORMAL=add(N.astype('<f4'), 'VEC3', 5126), COLOR_0=add(C.astype('<f4'), 'VEC3', 5126)), indices=add(I.astype('<u2'), 'SCALAR', 5123), material=m, targets=[])
    for k in SHAPES: Q = made[k][m]; pr['targets'].append(dict(POSITION=add_sparse(Q[0] - P), NORMAL=add_sparse(Q[1] - N)))
    prims.append(pr)
b = b''.join(bufs)
j = dict(asset=dict(version='2.0'), scene=0, scenes=[dict(nodes=[0])], nodes=[dict(mesh=0)], meshes=[dict(primitives=prims, extras=dict(targetNames=list(SHAPES)))],
         materials=[dict(name='skin', doubleSided=True, pbrMetallicRoughness=dict(metallicFactor=0, roughnessFactor=.6)), dict(name='eyes', pbrMetallicRoughness=dict(metallicFactor=0, roughnessFactor=.08))],
         accessors=acc, bufferViews=views, buffers=[dict(byteLength=len(b))])
t = json.dumps(j, separators=(',', ':')).encode(); t += b' ' * (-len(t) % 4)
open(sys.argv[1], 'wb').write(b'glTF' + struct.pack('<2I', 2, 12 + 8 + len(t) + 8 + len(b)) + struct.pack('<I', len(t)) + b'JSON' + t + struct.pack('<I', len(b)) + b'BIN\0' + b)
