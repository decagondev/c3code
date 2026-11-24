#!/usr/bin/env python3
"""Turn c3code's single translation unit into separately compiled modules.
Types and shared macros go to app/types.h, prototypes of cross-file functions to app/protos.h, extern declarations of
cross-file variables to app/globals.h; app/c3.h includes them. Symbols used by one file only stay static."""
import re, os, sys
SRC = sys.argv[1] if len(sys.argv) > 1 else 'src'
files = [l.split('"')[1] for l in open(f'{SRC}/main.c') if l.startswith('#include "')]
ID = re.compile(r'[A-Za-z_]\w*')

def scan_items(s):
    """Top-level items: (kind, text, start, end); kind in pp, gap, item."""
    out = []; i = 0; n = len(s)
    while i < n:
        j = i
        while j < n and s[j] in ' \t\r\n': j += 1
        if j >= n: out.append(('gap', s[i:], i, n)); break
        if s.startswith('/*', j) or s.startswith('//', j):
            e = s.index('*/', j) + 2 if s.startswith('/*', j) else s.find('\n', j)
            e = n if e == -1 else e
            out.append(('gap', s[i:e], i, e)); i = e; continue
        if s[j] == '#':   # a preprocessor line (with continuations)
            e = j
            while True:
                nl = s.find('\n', e)
                if nl == -1: e = n; break
                if s[nl - 1] == '\\': e = nl + 1; continue
                e = nl; break
            out.append(('gap', s[i:j], i, j)); out.append(('pp', s[j:e], j, e)); i = e; continue
        # an item: up to ; at depth 0, or a function body's closing brace, or a macro call's )
        k = j; dp = db = 0; seen_paren_close = False; body = False
        m = ID.match(s, j)
        macro = m and m.group(0) in ('CMD', 'MENU_ITEM')
        while k < n:
            c = s[k]
            if s.startswith('/*', k): k = s.index('*/', k) + 2; continue
            if s.startswith('//', k): k = s.index('\n', k); continue
            if c in '"\'':
                q = c; k += 1
                while s[k] != q: k += 2 if s[k] == '\\' else 1
                k += 1; continue
            if c == '(': dp += 1
            elif c == ')':
                dp -= 1
                if dp == 0: seen_paren_close = True
                if macro and dp == 0 and db == 0: k += 1; break
            elif c == '{':
                if db == 0 and dp == 0 and seen_paren_close and not body:
                    pre = s[j:k]
                    if '=' not in pre and not re.match(r'\s*(typedef|struct|enum|union)\b', pre) and not re.match(r'\s*static\s+(const\s+)?struct\s*\{', pre):
                        body = True
                db += 1
            elif c == '}':
                db -= 1
                if db == 0 and body: k += 1; break
            elif c == ';' and dp == 0 and db == 0: k += 1; break
            k += 1
        out.append(('gap', s[i:j], i, j)); out.append(('item', s[j:k], j, k)); i = k
    return out

def strip_comments(t): return re.sub(r'/\*.*?\*/|//[^\n]*', ' ', t, flags=re.S)

def classify(text):
    t = strip_comments(text).strip()
    if re.match(r'(CMD|MENU_ITEM)\s*\(', t): return 'macro'
    if re.match(r'typedef\b', t) or re.match(r'(struct|enum|union)\b[^;{=]*\{', t) and t.rstrip().endswith('};'): return 'type'
    if re.match(r'(struct|enum|union)\s+\w+\s*;$', t): return 'type'
    if t.endswith('}') and not t.endswith('};'):
        head = t[:t.index('{')]
        if '(' in head: return 'func'
    if t.endswith(';'):
        flat = re.sub(r'\([^()]*\)', '()', t)
        if re.match(r'(static\s+)?[\w\s\*]+?\b(\w+)\s*\([^()]*\)\s*;$', re.sub(r'\s+', ' ', t)) and '=' not in t and not re.search(r'\(\s*\*', t):
            return 'proto'
        return 'var'
    return 'other'

def func_name(text):
    t = strip_comments(text); head = t[:t.index('{')]
    return ID.findall(head[:head.index('(')])[-1]

def proto_name(text):
    t = strip_comments(text); return ID.findall(t[:t.index('(')])[-1]

def split_top(t, sep=','):
    parts, d, cur, k = [], 0, '', 0
    while k < len(t):
        c = t[k]
        if c in '"\'':
            q = c; e = k + 1
            while t[e] != q: e += 2 if t[e] == '\\' else 1
            cur += t[k:e + 1]; k = e + 1; continue
        if c in '([{': d += 1
        if c in ')]}': d -= 1
        if c == sep and d == 0: parts.append(cur); cur = ''
        else: cur += c
        k += 1
    parts.append(cur); return parts

def var_names_and_extern(text):
    t = strip_comments(text).strip().rstrip(';').strip()
    t = re.sub(r'^static\s+', '', t)
    anon = re.match(r'((?:const\s+)?)(struct|union)\s*(\{.*\})\s*(.*)$', t, re.S)
    if anon: return None   # handled separately
    parts = split_top(t)
    decls = [re.sub(r'\s*=.*$', '', p, flags=re.S) for p in parts]
    names = []
    for d in decls:
        dd = re.sub(r'\[[^\]]*\]', '', d)
        ids = ID.findall(dd)
        if ids: names.append(ids[-1])
    return names, 'extern ' + ', '.join(x.strip() for x in decls) + ';'

texts = {f: open(f'{SRC}/{f}').read() for f in files}
parsed = {f: scan_items(texts[f]) for f in files}
# who defines what
defs = {}   # name -> (file, kind)
for f in files:
    for kind, text, a, b in parsed[f]:
        if kind == 'pp':
            m = re.match(r'#\s*define\s+(\w+)', text)
            if m: defs.setdefault(m.group(1), (f, 'macro'))
        if kind != 'item': continue
        c = classify(text)
        if c == 'func': defs.setdefault(func_name(text), (f, 'func'))
        elif c == 'var':
            r = var_names_and_extern(text)
            if r:
                for nm in r[0]: defs.setdefault(nm, (f, 'var'))
            else:
                m = re.search(r'\}\s*(\w+)', strip_comments(text)); defs.setdefault(m.group(1), (f, 'var'))
# where each name is used
words = {f: set(ID.findall(strip_comments(texts[f]))) for f in files}
extra = set()
for h in ('ui.h', 'ui/commands.h', 'ui/menus.h', 'core/session.h', 'ui/thread_view.h', 'providers/provider_state.h'):
    if os.path.exists(f'{SRC}/{h}'): extra |= set(ID.findall(strip_comments(open(f'{SRC}/{h}').read())))
for tf in ('text/markdown.c', 'text/highlight.c'):
    extra |= set(ID.findall(strip_comments(open(f'{SRC}/{tf}').read())))
def exported(name, f): return name in extra or any(name in words[g] for g in files if g != f)

types_h, protos_h, globals_h, includes = [], [], [], []
new_text = {}
for f in files:
    s = texts[f]; pieces = []; local_protos = []
    for kind, text, a, b in parsed[f]:
        if kind == 'gap': pieces.append(text); continue
        if kind == 'pp':
            if text.startswith('#include'): includes.append(text); continue
            m = re.match(r'#\s*define\s+(\w+)', text)
            if m and exported(m.group(1), f): types_h.append(text); continue
            pieces.append(text); continue
        c = classify(text)
        if c == 'type': types_h.append(text.strip()); continue
        if c == 'proto': continue   # regenerated from the definitions
        if c == 'func':
            nm = func_name(text); exp = exported(nm, f)
            t2 = re.sub(r'^static\s+(?!const\b)', '', text) if exp else text
            head = strip_comments(t2[:t2.index('{')]).strip()
            head = re.sub(r'\s+', ' ', head)
            (protos_h if exp else local_protos).append(head + ';')
            pieces.append(t2); continue
        if c == 'var':
            r = var_names_and_extern(text)
            if r is None:   # static struct { ... } name;  -> a named struct
                tt = strip_comments(text).strip()
                m = re.match(r'static\s+((?:const\s+)?)(struct|union)\s*(\{.*\})\s*(\w+)(.*);$', tt, re.S)
                nm = m.group(4); tag = nm + '_s'
                types_h.append(f'{m.group(2)} {tag} {m.group(3)};')
                exp = exported(nm, f)
                pieces.append(f'{"" if exp else "static "}{m.group(1)}{m.group(2)} {tag} {nm}{m.group(5)};')
                if exp: globals_h.append(f'extern {m.group(1)}{m.group(2)} {tag} {nm};')
                continue
            names, ext = r
            exp = any(exported(nm, f) for nm in names)
            if exp:
                pieces.append(re.sub(r'^static\s+', '', text)); globals_h.append(ext)
            else: pieces.append(text)
            continue
        pieces.append(text)
    body = ''.join(pieces).strip('\n')
    head = f'#include "app/c3.h"\n'
    if local_protos: head += '\n/* this file\'s own functions */\n' + '\n'.join(local_protos) + '\n'
    new_text[f] = head + '\n' + body + '\n'
seen = set(); inc = []
for i in includes:
    if i not in seen: seen.add(i); inc.append(i)
os.makedirs(f'{SRC}/app', exist_ok=True)
open(f'{SRC}/app/types.h', 'w').write('/* c3code: shared types and macros (generated by tools/split_units.py, then maintained by hand). */\n#ifndef C3_TYPES_H\n#define C3_TYPES_H\n\n' + '\n\n'.join(types_h) + '\n\n#endif\n')
open(f'{SRC}/app/protos.h', 'w').write('/* c3code: functions shared between modules. */\n#ifndef C3_PROTOS_H\n#define C3_PROTOS_H\n\n' + '\n'.join(protos_h) + '\n\n#endif\n')
open(f'{SRC}/app/globals.h', 'w').write('/* c3code: variables shared between modules. */\n#ifndef C3_GLOBALS_H\n#define C3_GLOBALS_H\n\n' + '\n'.join(globals_h) + '\n\n#endif\n')
open(f'{SRC}/app/c3.h', 'w').write('/* c3code: what every module includes. */\n#ifndef C3_H\n#define C3_H\n\n' + '\n'.join(inc) + '\n\n#include "app/types.h"\n#include "app/globals.h"\n#include "app/protos.h"\n\n#endif\n')
for f, t in new_text.items(): open(f'{SRC}/{f}', 'w').write(t)
open(f'{SRC}/main.c', 'w').write('/* c3code is built from the modules under src/ (see ARCHITECTURE.md); this file is no longer the build. */\n')
print(len(files), 'modules;', len(types_h), 'types/macros;', len(protos_h), 'shared functions;', len(globals_h), 'shared variable declarations;', len(inc), 'includes')
