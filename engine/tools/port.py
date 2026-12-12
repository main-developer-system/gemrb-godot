#!/usr/bin/env python3
"""Copy a GemRB source file into engine/src/core with the mechanical changes every
ported file needs (namespace, export macros, fmt -> std::format). Anything beyond
that is edited by hand afterwards, so this only ever runs once per file."""
import re
import sys

def convert(s: str) -> str:
    s = s.replace('namespace GemRB', 'namespace ie')
    s = s.replace('GemRB::', 'ie::')
    s = re.sub(r'#include "exports.h"\n', '', s)
    s = re.sub(r'#include "fmt/format.h"\n', '#include <format>\n', s)
    s = re.sub(r'\bGEM_EXPORT ', '', s)
    s = s.replace('fmt::format(', 'std::format(').replace('fmt::to_string(', 'std::to_string(')
    return s

src, dst = sys.argv[1], sys.argv[2]
text = convert(open(src).read())
open(dst, 'w').write(text)
