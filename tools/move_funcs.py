#!/usr/bin/env python3
"""Move function definitions, variables and CMD()/MENU_ITEM() lines from one module to another, sharing whatever the two
then need from each other. Finds everything first; changes nothing unless all of it is there.
  move_funcs.py SRC DST --funcs a,b --vars "static HWND g_x;" --macros k_cmd_y --header "what DST is"   (run in src/)"""
import re, sys, argparse
ap = argparse.ArgumentParser()
ap.add_argument('src'); ap.add_argument('dst')
ap.add_argument('--funcs', default=''); ap.add_argument('--vars', action='append', default=[]); ap.add_argument('--macros', default='')
ap.add_argument('--header', default='')
a = ap.parse_args()
ID = re.compile(r'[A-Za-z_]\w*')
def load(p): return open(p).read()
def save(p, s): open(p, 'w').write(s)
def strip(t): return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'', ' ', t, flags=re.S)
def def_span(s, name):   # a definition (never a declaration): its signature at column 0, then "{"
    m = re.search(r'(?m)^(static\s+)?[A-Za-z_][\w \*]*?\b' + re.escape(name) + r'\s*\([^;{]*\)[^\n;{]*\s*\{', s)
    if not m: return None
    j = s.index('{', m.start() + len(m.group(0)) - 1); d = 0; k = j
    while k < len(s):
        c = s[k]
        if s.startswith('/*', k): k = s.index('*/', k) + 2; continue
        if c in '"\'':
            q = c; k += 1
            while s[k] != q: k += 2 if s[k] == '\\' else 1
        elif c == '{': d += 1
        elif c == '}':
            d -= 1
            if d == 0: return m.start(), k + 1, bool(m.group(1))
        k += 1
src, dst = load(a.src), None
try: dst = load(a.dst)
except FileNotFoundError: dst = '/* c3code: %s. %s */\n#include "app/c3.h"\n' % (a.dst, a.header)
funcs = [f for f in a.funcs.split(',') if f]
macros = [m for m in a.macros.split(',') if m]
spans = {}
for f in funcs:
    sp = def_span(src, f)
    if not sp: sys.exit('not found: function ' + f)
    spans[f] = sp
for v in a.vars:
    if src.count(v + '\n') != 1: sys.exit('not found once: ' + v)
mlines = {}
for m in macros:
    hits = re.findall(r'(?m)^(?:CMD|MENU_ITEM)\(' + re.escape(m) + r',.*$', src)
    if len(hits) != 1: sys.exit('not found once: macro ' + m)
    mlines[m] = hits[0]
# cut, from the end backwards
moved_bodies, moved_static = {}, set()
for f, (s0, s1, st) in sorted(spans.items(), key=lambda x: -x[1][0]):
    moved_bodies[f] = src[s0:s1]
    if st: moved_static.add(f)
    src = src[:s0] + src[s1:].lstrip('\n')
for v in a.vars: src = src.replace(v + '\n', '', 1)
for m, line in mlines.items(): src = src.replace(line + '\n', '', 1)
protos = []
for f in funcs:   # forward declarations of the moved statics go with them
    body = moved_bodies[f]
    head = re.sub(r'\s+', ' ', strip(body[:body.index('{')])).strip()
    pat = re.compile(r'(?m)^' + re.escape(head.replace(' (', '(')) + r'\s*;[^\n]*\n')
    src = re.sub(r'(?m)^static [^;\n(]*\b' + re.escape(f) + r'\s*\([^;\n]*\);[^\n]*\n', '', src)
    if f in moved_static: protos.append(head + ';')
dst = dst.rstrip('\n') + '\n\n' + ('\n'.join(protos) + '\n\n' if protos else '') + ''.join(v + '\n' for v in a.vars) + \
      ('\n' if a.vars else '') + '\n\n'.join(moved_bodies[f] for f in funcs) + '\n' + ''.join('\n' + mlines[m] for m in macros) + '\n'
# what each side now needs from the other: make it shared
def statics(text):
    fs = {}
    for m in re.finditer(r'(?m)^static\s+([A-Za-z_][\w \*]*?\b(\w+)\s*\([^;{]*\))[^\n;{]*\s*\{', text): fs[m.group(2)] = m.group(1)
    vs = {}
    for m in re.finditer(r'(?m)^static\s+([^;(=\n]+?)\s*(?:=[^;]*)?;', text):
        decl = m.group(1)
        for part in decl.split(','):
            nm = ID.findall(re.sub(r'\[[^\]]*\]', '', part))
            if nm: vs[nm[-1]] = m.group(0)
    return fs, vs
protos_h, globals_h = load('app/protos.h'), load('app/globals.h')
for name_here in ('src', 'dst'):   # one pass, then the other, each on the current text
    here, there = (src, dst) if name_here == 'src' else (dst, src)
    fs, vs = statics(here)
    used = set(ID.findall(strip(there)))
    for f, sig in fs.items():
        if f in used:
            here = re.sub(r'(?m)^static\s+(' + re.escape(sig) + ')', r'\1', here)   # every occurrence: its declaration and its definition agree
            here = re.sub(r'(?m)^static (' + re.escape(re.sub(r'\s+', ' ', sig)) + r'\s*;)', r'\1', here)
            there_new = re.sub(r'(?m)^static [^;\n(]*\b' + re.escape(f) + r'\s*\([^;\n]*\);[^\n]*\n', '', there)
            if name_here == 'src': dst = there_new
            else: src = there_new
            protos_h = protos_h.replace('\n#endif', '\n' + re.sub(r'\s+', ' ', sig) + ';\n#endif', 1)
            print('shared function:', f)
    for v, line in vs.items():
        if v in used and v not in fs:
            here = here.replace(line, line[len('static '):], 1)
            decl = re.sub(r'\s*=[^;]*;', ';', line[len('static '):])
            globals_h = globals_h.replace('\n#endif', '\nextern ' + decl + '\n#endif', 1)
            print('shared variable:', v)
    if name_here == 'src': src = here
    else: dst = here
save(a.src, src); save(a.dst, dst); save('app/protos.h', protos_h); save('app/globals.h', globals_h)
print('moved', len(funcs), 'functions,', len(a.vars), 'variables,', len(macros), 'registrations to', a.dst)
