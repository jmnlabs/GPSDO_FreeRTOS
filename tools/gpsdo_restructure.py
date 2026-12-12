#!/usr/bin/env python3
"""gpsdo_restructure.py — one-shot: uniform gpsdo_ filenames + a GitHub layout.

    python3 tools/gpsdo_restructure.py            # dry run, prints every action
    python3 tools/gpsdo_restructure.py --apply    # do it

Idempotent: run it twice and the second run reports "nothing to do". Safe to
run from anywhere — it finds the sketch folder by looking for the .ino, not by
counting directory levels.

WHAT IT DOES
------------
 1. Renames seventeen files so every project source carries the gpsdo_ prefix
    in lower case, and rewrites every reference to them — #includes, the paths
    the simulator scripts compile, and the filenames named in comments.
 2. Moves doc/, tools/ and README.md out of the sketch folder and up to the
    repository root, leaving the sketch folder holding nothing but code.
 3. Writes a .gitignore at that root.

FOUR FILES ARE DELIBERATELY NOT RENAMED, and each for a reason that would cost
a silent breakage rather than a compile error:

    GPSDO_FreeRTOS.ino      Arduino requires the sketch file to carry the same
                            name as the folder holding it. Rename one without
                            the other and the IDE stops seeing a sketch at all.
    build_opt.h             A name the Arduino builder looks for BY NAME to
                            pick up extra compiler flags. Renamed, the flags
                            (SERIAL_RX_BUFFER_SIZE and friends) are silently
                            dropped — it still builds, just differently.
    STM32FreeRTOSConfig.h   The STM32FreeRTOS library includes it by that exact
                            name. Same failure mode.
    TM1637Display.cpp/.h    A vendored copy of somebody else's library. Keeping
                            upstream's filename is what makes a future diff
                            against upstream readable.

THE ONE RENAME THAT NEEDS CARE is GPSDO_algorithms.* -> gpsdo_algorithms.*,
which differs only in case. On Windows and macOS the filesystem is
case-insensitive, so a direct rename can be a no-op or can confuse tools that
cache names; this does it in two steps through a temporary name, which works
the same everywhere. If the tree is under git, run `git add -A` afterwards and
check `git status` shows renames rather than a delete plus an add.
"""
import os, re, sys, shutil

RENAMES = [
    ("GPSDO_algorithms.cpp", "gpsdo_algorithms.cpp"),
    ("GPSDO_algorithms.h",   "gpsdo_algorithms.h"),
    ("dac_ext.cpp",          "gpsdo_dac_ext.cpp"),
    ("dac_ext.h",            "gpsdo_dac_ext.h"),
    ("flash_ring.cpp",       "gpsdo_flash_ring.cpp"),
    ("flash_ring.h",         "gpsdo_flash_ring.h"),
    ("flash_ring_core.c",    "gpsdo_flash_ring_core.c"),
    ("flash_ring_core.h",    "gpsdo_flash_ring_core.h"),
    ("live_store.cpp",       "gpsdo_live_store.cpp"),
    ("live_store.h",         "gpsdo_live_store.h"),
    ("settings_store.cpp",   "gpsdo_settings_store.cpp"),
    ("settings_store.h",     "gpsdo_settings_store.h"),
    ("tz_table.h",           "gpsdo_tz_table.h"),
    ("ubx_timtp.cpp",        "gpsdo_ubx_timtp.cpp"),
    ("ubx_timtp.h",          "gpsdo_ubx_timtp.h"),
    ("TeeSerial.h",          "gpsdo_tee_serial.h"),
    ("build_id.h",           "gpsdo_build_id.h"),
]

# Include guards, so a header's guard still says what the header is called.
GUARDS = [
    ("DAC_EXT_H",         "GPSDO_DAC_EXT_H"),
    ("FLASH_RING_CORE_H", "GPSDO_FLASH_RING_CORE_H"),
    ("FLASH_RING_H",      "GPSDO_FLASH_RING_H"),
    ("LIVE_STORE_H",      "GPSDO_LIVE_STORE_H"),
    ("SETTINGS_STORE_H",  "GPSDO_SETTINGS_STORE_H"),
    ("TZ_TABLE_H",        "GPSDO_TZ_TABLE_H"),
    ("UBX_TIMTP_H",       "GPSDO_UBX_TIMTP_H"),
    ("TEE_SERIAL_H",      "GPSDO_TEE_SERIAL_H"),
]

TEXT_EXT = ('.cpp', '.c', '.h', '.ino', '.py', '.sh', '.md')
MOVE_UP  = ['doc', 'tools', 'README.md']

GITIGNORE = """\
# --- Arduino / build output -------------------------------------------------
# The IDE drops a build/ tree inside the sketch folder. It is several megabytes
# of object files that rebuild from source in seconds, and it changes on every
# compile, so it has no business in history.
build/
*.o
*.d
*.elf
*.bin
*.hex
*.map
*.lst

# --- tooling scratch --------------------------------------------------------
__pycache__/
*.pyc
# md2pdf writes its intermediate HTML here; the PDFs themselves ARE committed,
# because they are what people download.
doc/pdf-build/

# --- working material, deliberately not published ---------------------------
# doc/ holds the manuals AND the project's correspondence, audits and to-do
# lists. The first group is documentation; the second is working material that
# names people and quotes private mail, and it should not be published by a
# careless `git add .`. Move anything here into doc/ proper once you have read
# it and decided it belongs in public.
doc/reply_*.md
doc/brief_*.md
doc/mail_*.md
doc/AUDIT_*.md
doc/TODO_*.md
doc/forum_post_*.md
doc/*.patch
doc/v105_line_changelogs_backup/

# --- editors and operating systems ------------------------------------------
*.bak
*~
.vscode/
.idea/
.DS_Store
Thumbs.db
desktop.ini
"""


def find_sketch(start):
    d = os.path.abspath(start)
    for _ in range(6):
        if os.path.isfile(os.path.join(d, 'GPSDO_FreeRTOS.ino')):
            return d
        cand = os.path.join(d, 'GPSDO_FreeRTOS')
        if os.path.isfile(os.path.join(cand, 'GPSDO_FreeRTOS.ino')):
            return cand
        d = os.path.dirname(d)
    sys.exit('no GPSDO_FreeRTOS.ino found above ' + os.path.abspath(start))


def main():
    apply_it = '--apply' in sys.argv
    args = [a for a in sys.argv[1:] if not a.startswith('-')]
    sketch = find_sketch(args[0] if args else os.path.dirname(os.path.abspath(__file__)))
    root = os.path.dirname(sketch)
    act = 0
    say = lambda s: print(('  ' if apply_it else '  would ') + s)

    print('sketch folder: ' + sketch)
    print('repository root: ' + root)
    print('mode: ' + ('APPLY' if apply_it else 'dry run (add --apply to act)'))
    print()

    # ---- 1. rename ---------------------------------------------------------
    print('renames:')
    for old, new in RENAMES:
        o, n = os.path.join(sketch, old), os.path.join(sketch, new)
        same = old.lower() == new.lower()
        if not os.path.exists(o):
            print('  - %-24s not present (already done?)' % old)
            continue
        if os.path.exists(n) and not same:
            sys.exit('REFUSING: both %s and %s exist. Sort that out by hand.'
                     % (old, new))
        say('rename %-24s -> %s' % (old, new))
        act += 1
        if apply_it:
            if same:
                tmp = o + '.casetmp'
                os.rename(o, tmp); os.rename(tmp, n)
            else:
                os.rename(o, n)

    # ---- 2. rewrite references --------------------------------------------
    fmap = dict(RENAMES)
    keys = sorted(fmap, key=len, reverse=True)
    print('\nreference rewrites:')
    scan = [sketch] + [os.path.join(p, 'tools') for p in (sketch, root)]
    # NEVER rewrite this file. It walks tools/, this file lives in tools/, and
    # it contains every old filename in its own rename table — so without this
    # line the first run turns that table into a list of identities and the
    # script quietly stops being able to do anything. Found by running it
    # twice and noticing the second run had nothing left to say.
    seen, touched = {os.path.realpath(__file__)}, 0
    for base in scan:
        if not os.path.isdir(base):
            continue
        for dirpath, dirs, files in os.walk(base):
            dirs[:] = [d for d in dirs if d not in ('__pycache__', 'build', '.git')]
            for f in files:
                if not f.endswith(TEXT_EXT):
                    continue
                p = os.path.realpath(os.path.join(dirpath, f))
                if p in seen:
                    continue
                seen.add(p)
                try:
                    s = open(p, encoding='utf-8').read()
                except (UnicodeDecodeError, OSError):
                    continue
                orig = s
                for k in keys:
                    s = re.sub(r'(?<![\w])' + re.escape(k) + r'(?![\w])', fmap[k], s)
                if f.endswith('.h'):
                    for og, ng in GUARDS:
                        s = re.sub(r'\b' + og + r'\b', ng, s)
                if s != orig:
                    n = sum(1 for a, b in zip(orig.split('\n'), s.split('\n')) if a != b)
                    say('%-46s %d line(s)' % (os.path.relpath(p, root), n))
                    touched += 1; act += 1
                    if apply_it:
                        open(p, 'w', encoding='utf-8').write(s)
    if not touched:
        print('  - nothing to rewrite')

    # ---- 3. lift doc/ tools/ README.md to the repository root --------------
    #
    # BEFORE MOVING tools/, check the scripts inside it can still find the
    # sources. hostcheck.sh, loopsim/run.sh and algoswitch/run.sh used to say
    # "the tree is two directories up", which is true only while tools/ lives
    # INSIDE the sketch folder. Moving tools/ to the root makes that point at
    # the root instead, and hostcheck would then compile nothing and report
    # success — the worst possible failure. The versions that ship with this
    # script walk up looking for the .ino instead, which works in both layouts;
    # if an old one is still here, say so rather than break it quietly.
    stale = []
    for rel in ('hostcheck/hostcheck.sh', 'loopsim/run.sh', 'algoswitch/run.sh'):
        for base in (os.path.join(sketch, 'tools'), os.path.join(root, 'tools')):
            p2 = os.path.join(base, rel)
            if os.path.isfile(p2):
                try:
                    if 'gpsdo_find_tree' not in open(p2, encoding='utf-8').read():
                        stale.append(os.path.relpath(p2, root))
                except OSError:
                    pass
    if stale:
        print('\n!! These still locate the sources by counting directories:')
        for f in stale:
            print('     ' + f)
        print('   Update them FIRST (the versions shipped with this script walk')
        print('   up to the .ino instead). Moving tools/ before that leaves')
        print('   hostcheck compiling an empty tree and reporting success.')
        if apply_it:
            sys.exit('refusing to move tools/ while those would break')

    print('\nlayout:')
    moved = 0
    for name in MOVE_UP:
        src, dst = os.path.join(sketch, name), os.path.join(root, name)
        if not os.path.exists(src):
            continue
        if os.path.exists(dst):
            print('  ! %s exists at the root already — leaving %s alone'
                  % (name, os.path.join(os.path.basename(sketch), name)))
            continue
        say('move %s out of the sketch folder' % name)
        moved += 1; act += 1
        if apply_it:
            shutil.move(src, dst)
    if not moved:
        print('  - already laid out')

    # ---- 4. .gitignore -----------------------------------------------------
    gi = os.path.join(root, '.gitignore')
    print('\n.gitignore:')
    if os.path.exists(gi):
        print('  - already present, not touched')
    else:
        say('write .gitignore')
        act += 1
        if apply_it:
            open(gi, 'w', encoding='utf-8').write(GITIGNORE)

    print('\n%d action(s)%s.' % (act, '' if apply_it else ' pending — re-run with --apply'))
    if apply_it and act:
        print('Now rebuild: tools/hostcheck/hostcheck.sh should report 14/14 clean.')


if __name__ == '__main__':
    main()
