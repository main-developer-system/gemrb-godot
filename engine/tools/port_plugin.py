#!/usr/bin/env python3
"""Port one GemRB plugin source (e.g. plugins/ITMImporter/ITMImporter.cpp) into src/core
whole: port.py, then the same mechanical fixes as port_core_unit.py (includes of headers
not ported dropped, Logging, AutoTable, gamedata), the plugin registration block dropped,
then defer_unbuildable.py and stub_deferred.py. Rerun after porting what the deferred
definitions wait for.

usage: port_plugin.py <build dir> <path under gemrb/gemrb>"""
import os
import re
import subprocess
import sys

build, rel = sys.argv[1], sys.argv[2]
here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)
src = os.path.join(root, '..', 'gemrb', 'gemrb', rel)
name = os.path.splitext(os.path.basename(rel))[0]
dst = os.path.join(root, 'src', 'core', name + '.cpp')
extra = os.path.join(root, 'src', 'core', 'deferred', name + '.port-extra.cpp')
subprocess.run([sys.executable, '-I', os.path.join(here, 'port.py'), src, dst], check=True)
c = open(dst).read()
if '#include "plugindef.h"' in c:
    c = c[:c.index('#include "plugindef.h"')]
for a, b in (('#include "PluginMgr.h"\n', '#include "Plugin.h"\n#include "SClassID.h"\n'),
             ('#include "TableMgr.h" //needed for autotable\n', '#include "Tables.h"\n'),
             ('#include "TableMgr.h"\n', '#include "Tables.h"\n'),
             ('#include "Logging/Logging.h"\n', '#include "Log.h"\n'),
             ('#include "Audio/Playback.h"', '#include "Audio.h"'), ('#include "Plugins/', '#include "'),
             ('#include "Audio/', '#include "'), ('#include "Video/', '#include "'), ('#include "GUI/', '#include "'),
             ('#include "Streams/', '#include "'), ('#include "Logging/Logging.h"', '#include "Log.h"'),
             ('#include "Strings/', '#include "'), ('#include "System/', '#include "'), ('#include "Scriptable/', '#include "'),
             ('#include "GameScript/', '#include "script/')):
    c = c.replace(a, b)


def _exists(m):
    h = m.group(1)
    return m.group(0) if os.path.exists(os.path.join(root, 'src', 'core', h)) else ''


c = re.sub(r'#include "([^"]+)"[^\n]*\n', _exists, c)
if 'core->' in c or 'gamedata->' in c:
    # GemRB's Interface.h brings GameData.h; ours declares it only
    c = c.replace('#include', '#include "Interface.h"\n#include "GameData.h"\n#include', 1)
c = re.sub(r'\bAutoTable\b', 'auto', c)
c = re.sub(r'(?<![>.\w])gamedata->', 'core->gamedata->', c)
for lvl, o in (('WARNING', 'Warning'), ('ERROR', 'Error'), ('DEBUG', 'Debug'), ('MESSAGE', 'Message'), ('FATAL', 'Error')):
    c = c.replace(f'Log({lvl},', f'Log(LogLevel::{o},')
# our additions that replace GemRB's plugin registration (MakePluginHolder specialisations)
if os.path.exists(extra):
    c += '\n' + open(extra).read()
sys.path.insert(0, here)
import port_replace
c = port_replace.apply(name, c)
open(dst, 'w').write(c)
deferred = os.path.join(root, 'src', 'core', 'deferred', name + '.cpp.txt')
if os.path.exists(deferred):
    os.remove(deferred)
subprocess.run([sys.executable, '-I', os.path.join(here, 'defer_unbuildable.py'), build, dst], check=True)
subprocess.run([sys.executable, '-I', os.path.join(here, 'stub_deferred.py'), name], check=True)
