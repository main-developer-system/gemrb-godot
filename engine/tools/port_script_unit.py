#!/usr/bin/env python3
"""Port one GemRB core/GameScript/*.cpp file into src/core/script whole, then set aside
(tools/defer_unbuildable.py) only the definitions that still need classes not ported yet.

Rerun it after porting a class those definitions need: it starts from GemRB's file again,
so every definition that compiles now comes back, and deferred/<file>.txt is rewritten
to list what is still waiting and why.

usage: port_script_unit.py <build dir> <GemRB file name, e.g. GSUtils.cpp>"""
import os
import re
import subprocess
import sys

build, name = sys.argv[1], sys.argv[2]
here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)
gemrb = os.path.join(root, '..', 'gemrb', 'gemrb', 'core', 'GameScript', name)
dst = os.path.join(root, 'src', 'core', 'script', name)

# definitions already ported in other files of ours (GemRB has them here as statics or
# duplicates); they are dropped so they neither clash nor show up as deferred
ALREADY = {
    'GSUtils.cpp': ['static Holder<Object> ObjectCopy', 'Holder<Action> ParamCopy(', 'Holder<Action> ParamCopyNoOverride(',
                    'bool IsInObjectRect(', 'GroupType GetGroup(', 'Holder<Action> GenerateActionCore(',
                    'Holder<Trigger> GenerateTriggerCore(', 'static int GetIdsValue(', 'static void ParseIdsTarget(',
                    'static void ParseObject(', 'static const char* ReadSpellSort(', 'static int ParseInt(',
                    'static void ParseString(', 'static Holder<Object> DecodeObject(', 'static bool Hostile(',
                    'void FreeSrc(', 'SrcVector* LoadSrc('],
}

subprocess.run([sys.executable, '-I', os.path.join(here, 'port.py'), gemrb, dst], check=True)
c = open(dst).read()

# GemRB's include block becomes ours
first = c.index('#include')
last = c.rindex('#include')
last = c.index('\n', last) + 1
std = ''.join(l + '\n' for l in c[first:last].split('\n') if l.startswith('#include <'))
own = '#include "GSUtils.h"\n' if name != 'GSUtils.cpp' else ''
# GemRB's own includes of core headers that are ported (by base name, any folder)
fixed = {'Actor.h', 'Container.h', 'Door.h', 'InfoPoint.h', 'Game.h', 'GameData.h', 'Geometry.h', 'Interface.h',
         'Map.h', 'SClassID.h', 'Tables.h', 'TileMap.h', 'ie_stats.h'}
coreDir = os.path.join(os.path.dirname(os.path.dirname(dst)))
extra = ''
for inc in re.findall(r'^#include "([^"]+)"', c[first:last], re.M):
    base = os.path.basename(inc)
    if base in fixed or base.startswith('GSUtils') or base.startswith('GameScript'):
        continue
    if os.path.exists(os.path.join(coreDir, base)):
        extra += f'#include "../{base}"\n'
        fixed.add(base)
c = c[:first] + f'''// Port of GemRB core/GameScript/{name}, made by tools/port_script_unit.py; the
// definitions that need classes not ported yet are in deferred/{name}.txt.
#include "GSUtils.h"

#include "ScriptUnported.h"

#include "../Actor.h"
#include "../Container.h"
#include "../Door.h"
#include "../InfoPoint.h"
#include "../Game.h"
#include "../GameData.h"
#include "../Geometry.h"
#include "../Interface.h"
#include "../Map.h"
#include "../SClassID.h"
#include "../Tables.h"
#include "../TileMap.h"
#include "../ie_stats.h"
{extra}
{std}''' + c[last:]

for lvl, ours in (('WARNING', 'Warning'), ('ERROR', 'Error'), ('DEBUG', 'Debug'), ('MESSAGE', 'Message'), ('FATAL', 'Error')):
    c = c.replace(f'Log({lvl},', f'Log(LogLevel::{ours},')
c = c.replace('const Holder<Action> parameter', 'const Holder<Action>& parameter')
c = re.sub(r'\bAutoTable\b', 'auto', c)
c = re.sub(r'(?<![>.\w])gamedata->', 'core->gamedata->', c)
if name == 'GSUtils.cpp':
    i = c.index('//these tables will get freed by Core')
    j = c.index('Gem_Polygon** polygons;')
    c = c[:i] + c[j:]


def drop_definition(text, head):
    i = text.find(head)
    while i > 0 and text[i - 1] != '\n':
        i -= 1
    if i < 0 or text.find(head) < 0:
        return text
    j = text.index('{', i)
    depth = 0
    k = j
    while True:
        if text[k] == '{':
            depth += 1
        elif text[k] == '}':
            depth -= 1
            if depth == 0:
                break
        k += 1
    return text[:i] + text[k + 2:]


for head in ALREADY.get(name, []):
    c = drop_definition(c, head)
open(dst, 'w').write(c)

deferred = os.path.join(root, 'src', 'core', 'script', 'deferred', name + '.txt')
if os.path.exists(deferred):
    os.remove(deferred)
subprocess.run([sys.executable, '-I', os.path.join(here, 'defer_unbuildable.py'), build, dst], check=True)

# a deferred GSUtils function must not stay declared, or a caller would compile and then
# fail to link: its callers are deferred instead
if name == 'GSUtils.cpp':
    names = set()
    kept = open(dst).read()
    for m in re.finditer(r'^[A-Za-z][^\n(]*?\b(\w+)\(', open(deferred).read(), re.M):
        names.add(m.group(1))
    names = {n for n in names if not re.search(r'^[A-Za-z][^\n(]*?\b' + n + r'\(', kept, re.M)}
    hp = os.path.join(root, 'src', 'core', 'script', 'GSUtils.h')
    h = open(hp).read().split('\n')
    out = []
    for l in h:
        l0 = l[len('// deferred: '):] if l.startswith('// deferred: ') else l
        m = re.match(r'^[A-Za-z][^(]*?\b(\w+)\(', l0)
        out.append('// deferred: ' + l0 if m and m.group(1) in names else l0)
    open(hp, 'w').write('\n'.join(out))
    print('GSUtils.h: hid', len(names), 'deferred declarations')
