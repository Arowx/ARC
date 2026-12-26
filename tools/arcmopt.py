#!/usr/bin/env python3
"""meshopt compression for ARC meshes (0.10.23): .arcm version 3/4 <-> version 5.

    python3 tools/arcmopt.py in.arcm out.arcm          encode (out may be in); prints the sizes
    python3 tools/arcmopt.py --decode in.arcm out.arcm back to version 4 (or 3), e.g. for tools that edit the layout
    python3 tools/arcmopt.py --batch DIR               every .arcm under DIR, in place

Version 5 keeps everything of version 4 and stores the geometry with meshoptimizer's codecs (src/arc_meshopt.c decodes
them): the triangles are first reordered for the GPU's vertex cache, the vertices for fetch order (unused ones dropped),
then the 16-byte vertices and the 8-byte skin weights go through the vertex codec (version 1) and the indices through the
triangle codec. Packs then compress the result well: on the template meshes the geometry comes out about half the size
after Zstd. Textures are untouched (texcompress.py works on version 5 files too).

Needs the meshoptimizer module (pip install meshoptimizer) and numpy. mesh2arcm.py --meshopt and
arc_import.py --meshopt call this.
"""
import argparse, os, struct, sys

HEAD = 56   # the version 3/4 header (with the bounds)


def need():
    try:
        import numpy as np, meshoptimizer as mo
        return np, mo
    except ImportError:
        sys.exit('arcmopt needs numpy and meshoptimizer (pip install numpy meshoptimizer)')


def split(d):
    """-> dict(ver, vc, ic, flags, head, verts, skin, idx (numpy uint32), rest) for a version 3, 4 or 5 .arcm"""
    np, mo = need()
    if d[:4] != b'ARCM': raise ValueError('not an .arcm')
    ver, vc, ic, flags, tb, mb = struct.unpack('<6I', d[4:28])
    if ver in (3, 4):
        at = HEAD; verts = d[at:at + vc * 16]; at += vc * 16
        skin = d[at:at + vc * 8] if flags & 1 else b''; at += len(skin)
        ib = ic * (2 if flags & 4 else 4)
        idx = np.frombuffer(d[at:at + ib], np.uint16 if flags & 4 else np.uint32).astype(np.uint32); at += (ib + 3) & ~3
    elif ver == 5:
        vb, sb, ib = struct.unpack('<3I', d[HEAD:HEAD + 12]); at = HEAD + 12
        pad = lambda n: (n + 3) & ~3
        verts = bytes(mo.decode_vertex_buffer(vc, 16, np.frombuffer(d[at:at + vb], np.uint8)).tobytes()); at += pad(vb)
        skin = bytes(mo.decode_vertex_buffer(vc, 8, np.frombuffer(d[at:at + sb], np.uint8)).tobytes()) if flags & 1 else b''; at += pad(sb)
        idx = np.asarray(mo.decode_index_buffer(ic, 4, np.frombuffer(d[at:at + ib], np.uint8)), np.uint32); at += pad(ib)
    else:
        raise ValueError('version %d: only versions 3, 4 and 5 (mesh2arcm.py writes 3 by default)' % ver)
    return dict(ver=ver, vc=vc, ic=ic, flags=flags, tb=tb, mb=mb, head=d[:HEAD], verts=verts, skin=skin, idx=idx, rest=d[at:])


def split_parts(d):
    """0.10.61: .arcm bytes -> (the mesh without its PART blocks, [(8 + 36 byte block head, the part's .arcm or b'')])"""
    if d[:4] != b'ARCM': return d, []
    ver, vc, ic, flags, tb, mb = struct.unpack('<6I', d[4:28])
    if ver == 5: vb, sb, ib = struct.unpack('<3I', d[HEAD:HEAD + 12]); at = HEAD + 12 + sum((n + 3) & ~3 for n in (vb, sb, ib))
    elif ver in (2, 3, 4): at = (HEAD if ver > 2 else 32) + vc * (16 if ver > 2 else 36) + (vc * 8 if flags & 1 else 0) + ((ic * (2 if flags & 4 else 4) + 3) & ~3)
    else: return d, []
    at += tb + mb
    if d[at:at + 4] == b'GLOW': at += 8 + struct.unpack('<I', d[at + 4:at + 8])[0]
    if d[at:at + 4] == b'MRPH': at += 8 + struct.unpack('<I', d[at + 4:at + 8])[0]
    own, parts = d[:at], []
    while d[at:at + 4] == b'PART':
        n = struct.unpack('<I', d[at + 4:at + 8])[0]
        if n < 36 or at + 8 + n > len(d): break
        parts.append((d[at + 8:at + 44], d[at + 44:at + 8 + n])); at += 8 + n
    return (own, parts) if parts else (d, [])


def join_parts(own, parts):
    return own + b''.join(b'PART' + struct.pack('<I', len(h) + len(b)) + h + b for h, b in parts)


def each_part(d, fn):
    """fn over the mesh and every part of it, put together again"""
    own, parts = split_parts(d)
    if not parts: return fn(d)
    return join_parts(fn(own), [(h, fn(b) if b else b) for h, b in parts])


def encode(d, vertex_version=1):
    """.arcm bytes (version 3, 4 or 5) -> version 5 bytes, parts and all"""
    return each_part(d, lambda b: encode_one(b, vertex_version))


def decode(d):
    """version 5 bytes -> version 4 (or 3 when its images are not block-compressed) bytes, 32-bit indices"""
    return each_part(d, decode_one)


def remap_morphs(rest, skip, remap):
    """0.10.64: the MRPH block of what follows the geometry, its vertex numbers moved like the vertices"""
    np, _ = need(); at = skip
    if rest[at:at + 4] == b'GLOW': at += 8 + struct.unpack('<I', rest[at + 4:at + 8])[0]
    if rest[at:at + 4] != b'MRPH': return rest
    size, count = struct.unpack('<2I', rest[at + 4:at + 12]); end = at + 8 + size; q = at + 12; out = rest[at + 8:q]
    for _ in range(count):
        head = rest[q:q + 36]; n = struct.unpack('<I', rest[q + 36:q + 40])[0]; q += 40
        r = np.frombuffer(rest[q:q + 16 * n], np.uint8).reshape(n, 16).copy(); q += 16 * n
        v = remap[r[:, :4].copy().view('<u4').reshape(-1)]; ok = v != 0xFFFFFFFF; r[:, :4] = v.astype('<u4').reshape(-1, 1).view(np.uint8); r = r[ok]
        out += head + struct.pack('<I', len(r)) + r.tobytes()
    return rest[:at] + b'MRPH' + struct.pack('<I', len(out)) + out + rest[end:]


def encode_one(d, vertex_version=1):
    np, mo = need()
    if d[:4] == b'ARCM' and struct.unpack('<I', d[4:8])[0] in (1, 2):
        return d                                                # the old float layouts: kept as they are
    m = split(d)
    vc, ic, flags = m['vc'], m['ic'], m['flags']
    if ic == 0 or ic % 3: return d                              # points or lines: keep as is
    idx = m['idx'].copy()
    mo.optimize_vertex_cache(idx, m['idx'], ic, vc)
    remap = np.zeros(vc, np.uint32)
    nv = int(mo.optimize_vertex_fetch_remap(remap, idx, ic, vc))
    used = remap != 0xFFFFFFFF
    V = np.zeros((nv, 16), np.uint8); V[remap[used]] = np.frombuffer(m['verts'], np.uint8).reshape(vc, 16)[used]
    idx = remap[idx]
    S = None
    if flags & 1:
        S = np.zeros((nv, 8), np.uint8); S[remap[used]] = np.frombuffer(m['skin'], np.uint8).reshape(vc, 8)[used]
    mo.encode_vertex_version(vertex_version)
    ve = mo.encode_vertex_buffer(V, nv, 16)
    se = mo.encode_vertex_buffer(S, nv, 8) if S is not None else b''
    ie = mo.encode_index_buffer(idx.astype(np.uint32), ic, nv)
    pad = lambda b: b + b'\0' * ((4 - len(b) % 4) % 4)
    head = bytearray(m['head']); struct.pack_into('<4I', head, 4, 5, nv, ic, flags & ~4)
    return bytes(head) + struct.pack('<3I', len(ve), len(se), len(ie)) + pad(ve) + pad(se) + pad(ie) + remap_morphs(m['rest'], m['tb'] + m['mb'], remap)


def decode_one(d):
    np, _ = need()
    m = split(d)
    if m['ver'] != 5: return d
    ver = 4 if b'ARCT' in m['rest'][:max(m['tb'], 4)] or (m['mb'] and b'ARCT' in m['rest']) else 3
    head = bytearray(m['head']); struct.pack_into('<I', head, 4, ver); struct.pack_into('<I', head, 16, m['flags'] & ~4)
    return bytes(head) + m['verts'] + m['skin'] + m['idx'].astype('<u4').tobytes() + m['rest']


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('src', nargs='?'); ap.add_argument('dst', nargs='?')
    ap.add_argument('--decode', action='store_true'); ap.add_argument('--batch', metavar='DIR')
    ap.add_argument('--v0', action='store_true', help='vertex codec version 0 (the glTF EXT_meshopt_compression one)')
    a = ap.parse_args()
    files = []
    if a.batch:
        for root, _, fs in os.walk(a.batch):
            files += [(os.path.join(root, f), os.path.join(root, f)) for f in sorted(fs) if f.endswith('.arcm')]
    elif a.src: files = [(a.src, a.dst or a.src)]
    else: ap.error('give IN [OUT] or --batch DIR')
    for s, t in files:
        d = open(s, 'rb').read()
        out = decode(d) if a.decode else encode(d, 0 if a.v0 else 1)
        open(t, 'wb').write(out)
        same = out == d
        print('%s: %d -> %d bytes%s' % (t, len(d), len(out), '' if a.decode else ' (kept: only versions 3 to 5 are encoded)' if same else ' (meshopt)'))


if __name__ == '__main__':
    main()
