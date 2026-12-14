#!/usr/bin/env python3
"""Port one GemRB core/Scriptable/<Name>.cpp into src/core whole, then set aside the
definitions that need classes not ported yet (src/core/deferred/<Name>.cpp.txt).
Rerun after porting what they wait for: it starts again from GemRB's file.

usage: port_core_unit.py <build dir> <Name>"""
import os
import re
import subprocess
import sys

build, name = sys.argv[1], sys.argv[2]
here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)
src = os.path.join(root, '..', 'gemrb', 'gemrb', 'core', 'Scriptable', name + '.cpp')
dst = os.path.join(root, 'src', 'core', name + '.cpp')
subprocess.run([sys.executable, '-I', os.path.join(here, 'port.py'), src, dst], check=True)
c = open(dst).read()
for a, b in (('#include "Scriptable/', '#include "'), ('#include "GameScript/', '#include "script/'),
             ('#include "defsounds.h"\n', ''), ('#include "GUI/GameControl.h"\n', '')):
    c = c.replace(a, b)
# the overhead text widget arrives in stage 8; dumps show the string's strref meanwhile
c = c.replace('"InfoString: {}\\n", fmt::WideToChar { overHead.GetText() }', '"InfoString: strref {}\\n", ieDword(StrRef)')
c = re.sub(r'(?<![>.\w])gamedata->', 'core->gamedata->', c)
for lvl, o in (('WARNING', 'Warning'), ('ERROR', 'Error'), ('DEBUG', 'Debug'), ('MESSAGE', 'Message'), ('FATAL', 'Error')):
    c = c.replace(f'Log({lvl},', f'Log(LogLevel::{o},')
open(dst, 'w').write(c)
deferred = os.path.join(root, 'src', 'core', 'deferred', name + '.cpp.txt')
if os.path.exists(deferred):
    os.remove(deferred)
subprocess.run([sys.executable, '-I', os.path.join(here, 'defer_unbuildable.py'), build, dst], check=True)
