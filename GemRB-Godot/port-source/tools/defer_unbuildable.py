#!/usr/bin/env python3
"""Compile one ported GemRB source file and move every top-level definition that does
not compile yet out of it, into src/core/script/deferred/<name>.txt with the first
error it hit. Repeats until the file compiles. The script engine's stub generator then
gives each moved script function a reporting stub, so what is left in the file is real
GemRB code and what is missing is listed in one place, waiting for the classes it needs.

usage: defer_unbuildable.py <build dir> <source file>"""
import json
import os
import re
import subprocess
import sys

build, src = sys.argv[1], os.path.abspath(sys.argv[2])
cmds = json.load(open(os.path.join(build, 'compile_commands.json')))
entry = next(c for c in cmds if os.path.abspath(c['file']) == src)
cmd = entry['command'].split()
# syntax check only, every error
args = [a for a in cmd if a not in ('-o',)]
out_i = cmd.index('-o')
args = cmd[:out_i] + cmd[out_i + 2:]
args = [a for a in args if a != '-c'] + ['-fsyntax-only', '-ferror-limit=0']

deferred_dir = os.path.join(os.path.dirname(src), 'deferred')
os.makedirs(deferred_dir, exist_ok=True)
deferred_path = os.path.join(deferred_dir, os.path.basename(src) + '.txt')


def code_only(line):
    """the line without string and char literals or a // comment, so braces in them
    (a '{' character, "{}" in a format string) do not count"""
    line = re.sub(r'"(?:\\.|[^"\\])*"', '""', line)
    line = re.sub(r"'(?:\\.|[^'\\])*'", "''", line)
    return line.split('//', 1)[0]


def blocks(lines):
    """top-level definitions as (start, end) line indexes, end inclusive"""
    res = []
    i = 0
    n = len(lines)
    in_comment = False
    while i < n:
        line = lines[i]
        # lines inside a /* */ comment are not code, however they start
        if in_comment:
            if '*/' in line:
                in_comment = False
            i += 1
            continue
        if line.lstrip().startswith('/*') and '*/' not in line:
            in_comment = True
            i += 1
            continue
        if not line or line[0] in ' \t#/}' or line.startswith('namespace') or line.startswith('using'):
            i += 1
            continue
        # a one-line declaration or definition
        if line.rstrip().endswith(';') and '{' not in line:
            res.append((i, i))
            i += 1
            continue
        j = i
        depth = 0
        seen = False
        while j < n:
            code = code_only(lines[j])
            depth += code.count('{') - code.count('}')
            seen = seen or '{' in code
            if seen and depth <= 0:
                break
            j += 1
        # take the comment block just above with it
        s = i
        while s > 0:
            if lines[s - 1].startswith('//'):
                s -= 1
            elif lines[s - 1].rstrip().endswith('*/'):
                # a /* */ block comment: take all of it, or its opening would be left behind
                k = s - 1
                while k > 0 and '/*' not in lines[k]:
                    k -= 1
                s = k
            else:
                break
        res.append((s, j))
        i = j + 1
    return res


for round_ in range(40):
    p = subprocess.run(args, cwd=entry['directory'], capture_output=True, text=True)
    errs = []
    outside = False
    for m in re.finditer(r'^(.*?):(\d+):\d+: error: (.*)$', p.stderr, re.M):
        if os.path.abspath(os.path.join(entry['directory'], m.group(1))) == src:
            errs.append((int(m.group(2)) - 1, m.group(3)))
        else:
            outside = True  # an error in a header: fix that first, defer nothing
            print("outside:", m.group(0)[:300])
    if outside:
        print(p.stderr[:4000])
        sys.exit('errors outside the file; fix those first')
    if p.returncode == 0:
        print(f'{os.path.basename(src)} compiles after {round_} rounds')
        break
    if not errs:
        print(p.stderr[:4000])
        sys.exit('errors outside the file; fix those first')
    lines = open(src).read().split('\n')
    bl = blocks(lines)
    drop = {}
    for ln, msg in errs:
        for b in bl:
            if b[0] <= ln <= b[1]:
                drop.setdefault(b, msg)
                break
    if not drop:
        print(p.stderr[:4000])
        sys.exit('errors outside any definition')
    with open(deferred_path, 'a') as f:
        for (s, e), msg in sorted(drop.items()):
            f.write(f'// ---- deferred: {msg}\n' + '\n'.join(lines[s:e + 1]) + '\n\n')
    keep = []
    dropset = set()
    for (s, e) in drop:
        dropset.update(range(s, e + 1))
    keep = [l for i, l in enumerate(lines) if i not in dropset]
    open(src, 'w').write('\n'.join(keep))
    print(f'round {round_}: deferred {len(drop)} definitions')
