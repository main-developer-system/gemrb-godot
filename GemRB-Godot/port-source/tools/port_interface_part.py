#!/usr/bin/env python3
"""Port selected definitions of GemRB's core/Interface.cpp into one of our Interface
units, the same way port_core_unit.py ports a whole file.

GemRB's Interface also owns the video, audio, GUI and plugin setup, which the Godot
side replaces; its game-rule half is ported by name, unit by unit:

    port_interface_part.py <build dir> <Part> <list file>

The list file holds one line per definition: the start of its first line as GemRB
writes it (e.g. "int Interface::GetStrengthBonus(" or "struct AbilityTables {").
Each is copied whole with the comments above it, in GemRB's order, into
src/core/Interface<Part>.cpp; what does not compile goes to deferred/ and becomes a
stub, as for every unit. Declarations stay in our Interface.h."""
import os
import re
import subprocess
import sys

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)
build, part, listfile = sys.argv[1], sys.argv[2], sys.argv[3]
# the class whose definitions these are: Interface by default, or GameData (its game
# rule half, ported the same way)
cls = sys.argv[4] if len(sys.argv) > 4 else 'Interface'
name = cls + part
gemrb = os.path.join(root, '..', 'ENGINE SOURCE', 'gemrb', 'core', cls + '.cpp')
lines = open(gemrb).read().split('\n')
wanted = [l.rstrip('\n') for l in open(listfile) if l.strip() and not l.startswith('#')]

blocks = []
for w in wanted:
    start = next((i for i, l in enumerate(lines) if l.startswith(w)), None)
    if start is None:
        raise SystemExit(f'{w!r} not found in GemRB {cls}.cpp')
    s = start
    while s > 0 and lines[s - 1].startswith('//'):
        s -= 1
    e = start
    if not lines[start].rstrip().endswith(';'):
        while not (lines[e].startswith('}') and e > start or (e == start and lines[e].rstrip().endswith('}'))):
            e += 1
    blocks.append((start, s, e))
blocks.sort()
body = '\n\n'.join('\n'.join(lines[s:e + 1]) for _, s, e in blocks)

head = f'''// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/{cls}.cpp, the definitions listed in {os.path.relpath(listfile, root)}
// (tools/port_interface_part.py).

#include "Interface.h"
#include "{cls}.h"

#include "Actor.h"
#include "DisplayMessage.h"
#include "Game.h"
#include "GameData.h"
#include "Inventory.h"
#include "Item.h"
#include "GameControl.h"
#include "Spell.h"
#include "ScriptedAnimation.h"
#include "VEFObject.h"
#include "Projectile.h"
#include "EffectQueue.h"
#include "Map.h"
#include "ie_stats.h"
#include "Log.h"
#include "Tables.h"
#include "TlkFile.h"

#include <stdexcept>

namespace GemRB {{

'''
tmp = os.path.join(os.environ.get('TMPDIR', '/tmp'), name + '.src.cpp')
open(tmp, 'w').write(head + body + '\n\n}\n')
dst = os.path.join(root, 'src', 'core', name + '.cpp')
subprocess.run([sys.executable, '-I', os.path.join(here, 'port.py'), tmp, dst], check=True)
c = open(dst).read()
c = re.sub(r'\bAutoTable (\w+);', r'std::shared_ptr<const Table2DA> \1;', c)
c = re.sub(r'\bAutoTable\b', 'auto', c)
c = re.sub(r'(?<![>.\w])gamedata->', 'core->gamedata->', c)
# Interface::vars lives in GameData here; GetDictionary() is GemRB's own accessor for it
if cls == 'Interface':
    c = re.sub(r'(?<![>.\w])vars\.', 'GetDictionary().', c)
for lvl, o in (('WARNING', 'Warning'), ('ERROR', 'Error'), ('DEBUG', 'Debug'), ('MESSAGE', 'Message'), ('FATAL', 'Error')):
    c = c.replace(f'Log({lvl},', f'Log(LogLevel::{o},')
# our additions (deferred/<Name>.port-extra.cpp), e.g. the line of Interface::Init that
# builds what these definitions read
extra = os.path.join(root, 'src', 'core', 'deferred', name + '.port-extra.cpp')
if os.path.exists(extra):
    c += '\n' + open(extra).read()
open(dst, 'w').write(c)
deferred = os.path.join(root, 'src', 'core', 'deferred', name + '.cpp.txt')
if os.path.exists(deferred):
    os.remove(deferred)
subprocess.run([sys.executable, '-I', os.path.join(here, 'defer_unbuildable.py'), build, dst], check=True)
subprocess.run([sys.executable, '-I', os.path.join(here, 'stub_deferred.py'), name], check=True)
