#!/usr/bin/env python3
"""Find a name in ARC by word (0.11.2): the functions, types and macros of include/arc.h, the agent commands and flags in
AGENTS.md. The MCP tool `arc_search` is this file; it also finds the running game's tunables.

    python3 <ARC>/tools/arc_search.py decal add            every name with both words, best match first
    python3 <ARC>/tools/arc_search.py --limit 50 texture

Any case; all words must match. Exact names come first, then names that hold the words, then the fields and constants
inside types, then comments. One line a match: the signature, its comment and its page in docs/api/.
"""
import argparse, importlib, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
LONG = 400       # a type's text longer than this shows only its matching lines (all of it when its exact name was asked for)
COMMENT = 280    # characters of a comment shown, round the words found
_cache = {'key': None, 'entries': []}


def one_line(s): return ' '.join(s.split())


def header_entries():
    import gen_api_docs as docs
    if docs.src != open(os.path.join(ROOT, 'include', 'arc.h'), encoding='utf-8').read(): docs = importlib.reload(docs)
    out, seen = [], set()
    for sl in docs.topic_order:
        for it in docs.topics[sl]['items']:
            sig = one_line(re.sub(r'^\s*ARC_API\s+', '', it['sig'].split('*/')[-1]))
            name = docs.name_of(it['sig']) or ''
            if (name or sig) in seen: continue      # the C and C++ variants of one macro
            seen.add(name or sig)
            kind = 'macro' if sig.startswith('#define') else 'type' if re.match(r'(typedef|enum|struct)\b', sig) else 'function'
            out.append({'kind': kind, 'names': [name.lower()] if name else [], 'name': name, 'sig': sig, 'raw': it['raw'] if kind == 'type' else '',
                        'comment': one_line(it['desc'] + ' ' + it['note']), 'where': 'docs/api/%s.md' % sl})
    return out


def table_entries():
    """The rows of AGENTS.md's tables whose first cell is `code`: agent commands and command-line flags."""
    out, kind = [], None
    for l in open(os.path.join(ROOT, 'AGENTS.md'), encoding='utf-8').read().splitlines():
        if not l.startswith('|'): kind = None; continue
        cells = [c.strip().replace('\\|', '|') for c in re.split(r'(?<!\\)\|', l.strip().strip('|'))]
        if cells[0] in ('Command', 'Flag'): kind = cells[0].lower(); continue
        if not kind or not cells[0].startswith('`') or len(cells) < 2: continue
        names = []
        for code in re.findall(r'`([^`]+)`', cells[0]):
            words = []
            for w in code.split():       # the words you type as they stand: `net wait tick N` -> net wait tick
                if re.search(r'[A-Z\[<"]', w): break
                words.append(w)
            if words: names.append(' '.join(words).lower())
        out.append({'kind': kind, 'names': names, 'name': names[0] if names else cells[0], 'sig': cells[0].replace('`', ''), 'raw': '',
                    'comment': cells[1].replace('`', ''), 'where': 'AGENTS.md'})
    return out


def entries():
    key = tuple(os.path.getmtime(os.path.join(ROOT, *p)) for p in (('include', 'arc.h'), ('AGENTS.md',)))
    if _cache['key'] != key: _cache.update(key=key, entries=header_entries() + table_entries())   # (read again after a pull)
    return _cache['entries']


def tunables(lines):
    """`vars` output -> entries."""
    out = []
    for l in lines:
        m = re.match(r'ARC var (\S+) (.*)$', l)
        if m: out.append({'kind': 'tunable', 'names': [m.group(1).lower()], 'name': m.group(1), 'sig': '%s = %s' % m.groups(), 'raw': '', 'comment': '', 'where': 'this game: arc_set'})
    return out


def cut(text, words, n):
    if len(text) <= n: return text
    low = text.lower(); at = [low.find(w) for w in words if w in low]
    a = 0 if not at or min(at) < n - 40 else min(at) - 60
    return ('...' if a else '') + text[a:a + n].strip() + '...'


def show(e, words, exact):
    sig = e['sig']
    if e['kind'] == 'type' and len(sig) > LONG and not exact:
        hits = [one_line(l) for l in e['raw'].splitlines()[1:] if any(w in l.lower() for w in words)]
        hits.sort(key=lambda l: -sum(w in l.lower() for w in words))
        sig = (sig[:sig.index('{') + 1] if '{' in sig else sig[:80]) + ' ' + ''.join('... %s ' % cut(h, words, 200) for h in hits[:3]) + '... }' + (' ' + e['name'] if e['name'] else '')
    c = cut(e['comment'], words, COMMENT)
    return '%s%s   [%s]' % (sig, '   // ' + c if c else '', e['where'])


def search(query, limit=20, extra=()):
    words = [w for w in re.findall(r'[a-z0-9_.+-]+', query.lower()) if w.strip('.-') or w == '-']
    if not words: return 'nothing to look for: give a word or two, e.g. "decal add"'
    spaced, joined = ' '.join(words), '_'.join(words)
    found = []
    for e in list(extra) + entries():
        exact = any(n in (spaced, joined, 'arc_' + joined) for n in e['names'])
        inner = set(re.findall(r'[a-z_][a-z0-9_]*', re.sub(r'/\*.*?\*/|//[^\n]*', ' ', e['raw'], flags=re.S).lower())) if e['raw'] else ()
        if exact: rank = 0
        elif joined in inner: rank = 1               # a field or a constant by its exact name
        elif any(all(w in n for w in words) for n in e['names']): rank = 2
        elif any(all(w in n for w in words) for n in inner): rank = 3
        else:
            text = (e['name'] + ' ' + e['sig'] + ' ' + one_line(e['raw']) + ' ' + e['comment']).lower()
            if not all(w in text for w in words): continue
            rank = 4
        found.append(((rank, e['kind'] == 'macro', len(e['name']) if rank < 4 else 0, e['name']), e, exact))
    if not found: return 'nothing in ARC matches "%s" (all words must match; try fewer, or a part of one)' % query.strip()
    found.sort(key=lambda f: f[0])
    limit = max(1, limit)
    lines = [show(e, words, exact) for _, e, exact in found[:limit]]
    if len(found) > limit: lines.append('(%d of %d matches shown; a larger limit or one more word for the rest)' % (limit, len(found)))
    return '\n'.join(lines)


def main():
    ap = argparse.ArgumentParser(description='find a name in ARC', formatter_class=argparse.RawDescriptionHelpFormatter, epilog=__doc__)
    ap.add_argument('words', nargs='+'); ap.add_argument('--limit', type=int, default=20)
    a = ap.parse_args()
    if hasattr(sys.stdout, 'reconfigure'): sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    print(search(' '.join(a.words), a.limit))


if __name__ == '__main__':
    main()
