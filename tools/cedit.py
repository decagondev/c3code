"""c3code tools: small, safe edits to C sources (for scripted refactors).
find_def: a function's definition, not its prototype (the line has no ';', the next opens the body).
drop_fn: removes a function's definition, comment above it untouched, blank lines after it too."""

def find_def(s, sig):
    pos = 0
    while True:
        i = s.find(sig, pos)
        if i < 0: raise ValueError("no definition of " + sig)
        eol = s.find('\n', i)
        if ';' not in s[i:eol] and s[eol + 1:eol + 2] == '{': return i
        pos = i + 1

def drop_fn(s, sig):
    i = find_def(s, sig)
    j = s.index('\n{', i)
    depth = 0; k = j + 1
    while True:
        c = s[k]
        if c == '{': depth += 1
        elif c == '}':
            depth -= 1
            if depth == 0: break
        k += 1
    end = k + 1
    while end < len(s) and s[end] == '\n': end += 1
    return s[:i] + s[end:]
