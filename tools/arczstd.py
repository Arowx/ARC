"""Zstandard for ARC's tools (0.10.20): .arct version 2 textures and pack entries with method 2.

ARC decodes Zstd itself (src/arc_zstd.c). Writing needs one of:
  Python 3.14+ (compression.zstd, built in), or  pip install zstandard
Without either, the tools write zlib as before and say so once. Files written that way load in every ARC.
"""
import sys

_impl = None
_warned = False


def _load():
    global _impl
    if _impl is None:
        try:
            from compression import zstd as z            # Python 3.14+
            _impl = ('std', z)
        except ImportError:
            try:
                import zstandard as z
                _impl = ('zstandard', z)
            except ImportError:
                _impl = ('none', None)
    return _impl


def available():
    return _load()[1] is not None


def compress(data, level=19):
    """bytes -> a Zstd frame (content size in the header), or None when no Zstd module is installed"""
    global _warned
    kind, z = _load()
    if z is None:
        if not _warned:
            print('note: no Zstandard module (Python 3.14+, or pip install zstandard): writing zlib instead', file=sys.stderr)
            _warned = True
        return None
    if kind == 'std': return z.compress(data, level=level)
    return z.ZstdCompressor(level=level, write_content_size=True).compress(data)


def decompress(data):
    kind, z = _load()
    if z is None: sys.exit('this file is Zstd-compressed: install a Zstandard module (Python 3.14+, or pip install zstandard)')
    if kind == 'std': return z.decompress(data)
    return z.ZstdDecompressor().decompress(data, max_output_size=1 << 30)
