#!/usr/bin/env python3
# ino2cpp.py — turn GPSDO_FreeRTOS.ino into a translation unit a compiler will
# take, the same way the Arduino builder does.
#
# WHY THIS EXISTS
# ---------------
# hostcheck compiled every .cpp in eleven configurations and still let a sketch
# that does not build reach the maintainer's IDE twice in one afternoon: a hook
# whose linkage disagreed with its auto-generated prototype, and a call to a
# function whose header the sketch did not include. Neither is visible from any
# .cpp, because the .ino was simply not a translation unit here.
#
# The Arduino builder prepends <Arduino.h> and inserts a prototype for every
# function the sketch defines. Both of those are what break: the prototype has
# C++ linkage, and the sketch's own include list is the only thing declaring
# what it calls. Reproducing them is the whole job.
#
# Usage: ino2cpp.py <sketch.ino> <out.cpp>

import re, sys

src, dst = sys.argv[1], sys.argv[2]
s = open(src, encoding='utf-8').read()

# Comments and literals blanked for scanning only; the emitted text is untouched.
blank = lambda m: re.sub(r'[^\n]', ' ', m.group(0))
scan = re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'',
              blank, s, flags=re.S)
lines = scan.split('\n')

# The Arduino builder's prototype pass is LINE ORIENTED: it takes the ctags
# entry's line and looks at that line alone. That is not a detail — a definition
# written as
#
#     extern "C"
#     void vApplicationIdleHook(void)
#
# gets a prototype anyway, because "extern" is not on the line ctags reports,
# and the generated C++ prototype then conflicts with the C-linkage definition.
# That is exactly the sketch error this check exists to catch, so the emulation
# has to be line oriented too.
DEF = re.compile(r'^([A-Za-z_][A-Za-z_0-9:<>,&\* \t]*?[\*&\s])'
                 r'([A-Za-z_][A-Za-z_0-9]*)[ \t]*'
                 r'\(([^;{}()]*)\)[ \t]*(?:const[ \t]*)?\{?[ \t]*$')
KEYWORD = {'if','for','while','switch','return','else','do','sizeof','case',
           'catch','new','delete'}

protos, first = [], None
for i, ln in enumerate(lines):
    m = DEF.match(ln)
    if not m:
        continue
    rt, name, args = m.group(1), m.group(2), m.group(3)
    if name in KEYWORD or rt.split()[0] in KEYWORD:
        continue
    # Body must open here or on the next non-blank line.
    if not ln.rstrip().endswith('{'):
        j = i + 1
        while j < len(lines) and not lines[j].strip():
            j += 1
        if j >= len(lines) or not lines[j].lstrip().startswith('{'):
            continue
    if first is None:
        first = i
    if 'extern' in rt:          # already carries its own linkage
        continue
    protos.append('%s%s(%s);' % (rt, name, args.strip()))

cut = len('\n'.join(lines[:first])) + 1 if first else 0
out = ('#include <Arduino.h>\n#line 1 "%s"\n' % src
       + s[:cut]
       + '\n/* --- Arduino auto-generated prototypes --- */\n'
       + '\n'.join(protos) + '\n#line %d "%s"\n' % (first + 1, src)
       + s[cut:])
open(dst, 'w', encoding='utf-8').write(out)
sys.stderr.write('prototypes: %d\n' % len(protos))
