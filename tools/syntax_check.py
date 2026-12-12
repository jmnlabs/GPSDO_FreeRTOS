#!/usr/bin/env python3
"""Crude C++ brace/paren parity check after comment/string stripping."""
import re
import sys

src = open(sys.argv[1], encoding='utf-8', errors='replace').read()
s = re.sub(r'/\*.*?\*/', '', src, flags=re.S)
s = re.sub(r'//[^\n]*', '', s)
s = re.sub(r'"(\\.|[^"\\])*"', '""', s)
s = re.sub(r"'(\\.|[^'\\])*'", "''", s)
ok = True
for a, b in [('{', '}'), ('(', ')')]:
    o, c = s.count(a), s.count(b)
    status = 'OK' if o == c else 'MISMATCH'
    if o != c:
        ok = False
    print('%s%s: %d  %s%s: %d  %s' % (a, a, o, b, b, c, status))
sys.exit(0 if ok else 1)
