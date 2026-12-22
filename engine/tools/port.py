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
    s = re.sub(r'\bGEM_EXPORT(_T)? ', '', s)
    s = s.replace('fmt::format(u"', 'FormatU16(u"')  # std::format has no char16_t: Common.h
    s = re.sub(r'fmt::format\((DisplayFormat\w*)\b', r'FormatU16(\1', s)  # DisplayMessage's u"" formats
    s = re.sub(r'fmt::format\((fmt|format|formatString)\b, ', r'FormatString(\1, ', s)  # a String format read at run time
    s = s.replace('fmt::format(', 'std::format(').replace('fmt::to_string(', 'std::to_string(')
    for f in ('format_to_n', 'format_to', 'vformat', 'make_format_args', 'format_string', 'formatter'):
        s = s.replace(f'fmt::{f}', f'std::{f}')
    s = re.sub(r'\bFixedSizeString<', 'FixedString<', s)
    # file signatures are built in a ResRef there, which keeps case; ours lowercases
    s = re.sub(r'\bResRef signature = "', 'FixedString<8> signature = "', s)
    # the port's DataStream::ReadLine answers false where GemRB's answers DataStream::Error
    s = re.sub(r'(ReadLine\([^()]*\)) != DataStream::Error', r'\1', s)
    # an INI value as DataFileMgr answers it: empty and missing stay apart (GemRB's StringView is null)
    s = re.sub(r'StringView (\w+) = (\w+)->GetKeyAsString', r'IniText \1 = \2->GetKeyAsString', s)
    return s

src, dst = sys.argv[1], sys.argv[2]
text = convert(open(src).read())
open(dst, 'w').write(text)
