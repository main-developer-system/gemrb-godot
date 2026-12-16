"""Replacements for single GemRB definitions that cannot port as written because they
draw or decode pixels through GemRB's video layer, which Godot replaces here.

src/core/deferred/<Name>.port-replace.cpp holds our versions, each marked by a comment
line naming GemRB's definition it replaces:

    // replaces: static TileProps MakeTileProps(
    <our definition>

apply(name, text) removes GemRB's definitions so marked from a freshly ported file and
appends the replacements; replaced_names(name) tells stub_deferred.py to make no stub
for them. Everything else in the file stays GemRB's."""
import os
import re

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)


def _path(name):
    return os.path.join(root, 'src', 'core', 'deferred', name + '.port-replace.cpp')


def _markers(name):
    p = _path(name)
    if not os.path.exists(p):
        return [], ''
    text = open(p).read()
    return re.findall(r'^// replaces: (.+)$', text, re.M), text


def replaced_names(name):
    marks, _ = _markers(name)
    out = []
    for m in marks:
        f = re.search(r'([\w:~]+)\s*\($', m.strip())
        if f:
            out.append(f.group(1))
    return out


def apply(name, text):
    marks, repl = _markers(name)
    if not marks:
        return text
    lines = text.split('\n')
    first = None
    for mark in marks:
        start = next((i for i, l in enumerate(lines) if l.startswith(mark)), None)
        if start is None:
            raise SystemExit(f'port_replace: "{mark}" not found in {name}.cpp')
        # take the comment block above, then the body to its closing brace at column 0
        s = start
        while s > 0 and lines[s - 1].startswith('//'):
            s -= 1
        e = start
        while not lines[e].startswith('}'):
            e += 1
        del lines[s:e + 1]
        first = s if first is None else min(first, s)
    # the replacements go where the first replaced definition was, so code after it sees them
    # our #include lines join the file's own, above its namespace
    incs = [l for l in repl.split('\n') if l.startswith('#include')]
    repl = '\n'.join(l for l in repl.split('\n') if not l.startswith('#include'))
    if incs:
        last = max(i for i, l in enumerate(lines[:first]) if l.startswith('#include'))
        lines[last + 1:last + 1] = incs
        first += len(incs)
    note = '// ---- ours (tools/port_replace.py, deferred/' + name + '.port-replace.cpp)'
    lines[first:first] = [note] + repl.rstrip('\n').split('\n') + ['// ---- end of ours']
    return '\n'.join(lines)
