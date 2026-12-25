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
src = os.path.join(root, '..', 'ENGINE SOURCE', 'gemrb', 'core', 'Scriptable', name + '.cpp')
if not os.path.exists(src):  # a core class outside Scriptable/ (Item, Inventory, EffectQueue...)
    src = os.path.join(root, '..', 'ENGINE SOURCE', 'gemrb', 'core', name + '.cpp')
if not os.path.exists(src):  # the GUI classes the core drives (GameControl)
    src = os.path.join(root, '..', 'ENGINE SOURCE', 'gemrb', 'core', 'GUI', name + '.cpp')
if not os.path.exists(src):  # the text system under the GUI (Font)
    src = os.path.join(root, '..', 'ENGINE SOURCE', 'gemrb', 'core', 'GUI', 'TextSystem', name + '.cpp')
if not os.path.exists(src):  # the video base class the map's drawing calls
    src = os.path.join(root, '..', 'ENGINE SOURCE', 'gemrb', 'core', 'Video', name + '.cpp')
dst = os.path.join(root, 'src', 'core', name + '.cpp')
subprocess.run([sys.executable, '-I', os.path.join(here, 'port.py'), src, dst], check=True)
c = open(dst).read()
for a, b in (('#include "GUI/TextSystem/', '#include "'), ('#include "Audio/Playback.h"', '#include "Audio.h"'), ('#include "Plugins/', '#include "'),
             ('#include "Audio/', '#include "'), ('#include "Video/', '#include "'), ('#include "GUI/', '#include "'),
             ('#include "Streams/', '#include "'), ('#include "Logging/Logging.h"', '#include "Log.h"'),
             ('#include "Strings/', '#include "'), ('#include "System/', '#include "'), ('#include "Scriptable/', '#include "'), ('#include "GameScript/', '#include "script/'),
             ('#include "GUI/TextSystem/', '#include "'), ('#include "GUI/', '#include "')):
    c = c.replace(a, b)
# headers of classes not ported yet: their users are deferred by the compile below
def _exists(m):
    h = m.group(1)
    return m.group(0) if os.path.exists(os.path.join(root, 'src', 'core', h)) else ''
c = re.sub(r'#include "([^"]+)"[^\n]*\n', _exists, c)
# the overhead text widget arrives in stage 8; dumps show the string's strref meanwhile
c = c.replace('"InfoString: {}\\n", fmt::WideToChar { overHead.GetText() }', '"InfoString: strref {}\\n", ieDword(StrRef)')
c = re.sub(r'(?<![>.\w])gamedata->', 'core->gamedata->', c)
for lvl, o in (('WARNING', 'Warning'), ('ERROR', 'Error'), ('DEBUG', 'Debug'), ('MESSAGE', 'Message'), ('FATAL', 'Error')):
    c = c.replace(f'Log({lvl},', f'Log(LogLevel::{o},')
# our edits inside definitions that otherwise stay GemRB's, so a rerun keeps them
EDITS = {
    'GlobalTimer': [('1000 / core->Time.ticksPerSec;', 'core->GetUpdateInterval();')],
    'Map': [
        ('VideoDriver->CreateBuffer(stencilRgn, Video::BufferFormat::DISPLAY_ALPHA)', 'VideoDriver->CreateStencilBuffer(stencilRgn)'),
        ('VideoDriver->CreateBuffer(Region(Point(), vp.size), Video::BufferFormat::DISPLAY_ALPHA)', 'VideoDriver->CreateStencilBuffer(Region(Point(), vp.size))'),
        ('if (wallStencil == nullptr) {', "if (wallStencil == nullptr || wallStencil->Size() != vp.size) { // the port's: Godot's window and zoom resize the viewport"),
    ],
}
for a, b in EDITS.get(name, []):
    if a not in c:
        raise SystemExit(f'port_core_unit: "{a}" not found in {name}.cpp')
    c = c.replace(a, b)
sys.path.insert(0, here)
import port_replace
c = port_replace.apply(name, c)
open(dst, 'w').write(c)
deferred = os.path.join(root, 'src', 'core', 'deferred', name + '.cpp.txt')
if os.path.exists(deferred):
    os.remove(deferred)
subprocess.run([sys.executable, '-I', os.path.join(here, 'defer_unbuildable.py'), build, dst], check=True)
subprocess.run([sys.executable, '-I', os.path.join(here, 'stub_deferred.py'), name], check=True)
