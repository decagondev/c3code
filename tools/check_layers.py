#!/usr/bin/env python3
"""Layering check: the core layers (core/, providers/, git/, work/) must not use what ui/ or features/ define.
Prints each violation; exits 1 if there are more than the baseline (tools/layers_baseline.txt), so new ones fail the
build while the known ones are worked off."""
import re, glob, os, sys
SRC = 'src'
CORE = ('core/', 'providers/', 'git/', 'work/')
UPPER = ('ui/', 'features/')
ID = re.compile(r'[A-Za-z_]\w*')
def strip(t): return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:[^"\\]|\\.)*"|\'(?:[^\'\\]|\\.)*\'', ' ', t, flags=re.S)
owner = {}   # shared symbol -> the module that defines it
is_func = set()   # ...of which these are functions: they count only where they're called
files = sorted(f[len(SRC) + 1:] for f in glob.glob(f'{SRC}/*/*.c'))
for f in files:
    s = strip(open(f'{SRC}/{f}').read())
    for m in re.finditer(r'(?m)^(?!static\b)[A-Za-z_][\w \*]*?\b(\w+)\s*\([^;{]*\)\s*\{', s): owner.setdefault(m.group(1), f); is_func.add(m.group(1))
    for m in re.finditer(r'(?m)^(?!static\b|extern\b|typedef\b|struct\b|enum\b|#)(?:const\s+)?[A-Za-z_][\w \*]*?\b(\w+)\s*(?:\[[^\]]*\])*\s*(?:=|;)', s): owner.setdefault(m.group(1), f)
viol = []
for f in files:
    if not f.startswith(CORE): continue
    text = strip(open(f'{SRC}/{f}').read())
    text = re.sub(r'(?:\.|->)\s*[A-Za-z_]\w*', ' ', text)   # a struct's member (t->cx.out, ops->compact(t)) is never a use of a global name
    called = set(re.findall(r'\b([A-Za-z_]\w*)\s*\(', text))
    declared = set(re.findall(r'[\w\*]\s+\**\s*\b([A-Za-z_]\w*)\s*(?:\[[^\]]*\]\s*)*[,;=)]', text))   # its own variables and parameters
    # a name this file declares as a variable (char *out) counts only where it's called; any other use counts (a function
    # passed as a value, like a window procedure, is a dependency too)
    used = set(n for n in ID.findall(text) if not (n in is_func and n in declared) or n in called)
    mine = set(re.findall(r'(?m)^static\b[^;{(=]*?\b(\w+)\s*[\[(=;]', text))   # its own private names
    for name in sorted(used - mine):
        o = owner.get(name)
        if o and o != f and o.startswith(UPPER): viol.append(f'{f}: uses {name} ({o})')
base_path = os.path.join(os.path.dirname(__file__), 'layers_baseline.txt')
baseline = set(open(base_path).read().split('\n')) if os.path.exists(base_path) else None
if '--write-baseline' in sys.argv:
    open(base_path, 'w').write('\n'.join(viol) + '\n'); print(len(viol), 'known violations written to the baseline'); sys.exit(0)
new = [v for v in viol if baseline is None or v not in baseline]
by = {}
for v in viol: by.setdefault(v.split(':')[0], 0); by[v.split(':')[0]] += 1
print(f'{len(viol)} uses of the UI from the core layers ({len(new)} new):')
for f, n in sorted(by.items(), key=lambda x: -x[1]): print(f'  {n:4d}  {f}')
for v in new: print('  NEW:', v)
sys.exit(1 if new else 0)
