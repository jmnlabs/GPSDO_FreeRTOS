#!/usr/bin/env python3
"""tuner_backup_test.py - the tuner's side of the settings backup (build 72).

The three functions of gpsdo_tuner.py that know the backup format are lifted
out of the file as they stand (they need neither Qt nor a serial port) and
run here: a printout parsed, the EL lines that send it back, and every
damaged file that must be refused before a byte is sent. The firmware's side
of the same format is setbak_test.cpp.

    python3 tuner_backup_test.py [path to gpsdo_tuner.py]
"""
import os, re, sys, zlib

here = os.path.dirname(os.path.abspath(__file__))
path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "gpsdo_tuner.py")
src = open(path, encoding="utf-8").read().replace("\r\n", "\n")
a = src.index("SETTINGS_BACKUP_LINE = ")
b = src.index("# ------------------------------------------------------------------------------\n# Main window")
ns = {"re": re, "zlib": zlib, "TOOL_VERSION": "test"}
exec(src[a:b], ns)
parse, el_lines, file_text = (ns["settings_backup_parse"], ns["settings_backup_el_lines"],
                              ns["settings_backup_file_text"])

ok = bad = 0
def check(cond, what):
    global ok, bad
    if cond: ok += 1
    else: bad += 1; print("  FAIL  " + what)

def printout(data, layout=None):
    """What the firmware's EB prints for a record."""
    out = ["EB: settings record, %d bytes, layout %d, crc32 %08X"
           % (len(data), data[0] if layout is None else layout, zlib.crc32(data) & 0xFFFFFFFF)]
    for off in range(0, len(data), 24):
        out.append("EB %04X %s" % (off, data[off:off + 24].hex().upper()))
    return out + ["EB: end"]

def refused(text, why):
    try:
        parse(text)
    except ValueError as e:
        return why in str(e)
    return False

rec = bytes([6] + [(i * 37 + 11) & 0xFF for i in range(1, 420)])
eb = printout(rec)

data, layout = parse("\n".join(eb))
check(data == rec and layout == 6, "a printout parses to the record")
text = file_text(eb, "v1.09.72rt build 72", "2026-11-10 19:00")
check(parse(text) == (rec, 6), "...and so does the file made from it, comments and all")
check(text.startswith("# GPSDO settings backup") and "# firmware: v1.09.72rt build 72" in text
      and text.endswith("EB: end\n"), "the file names itself and the firmware")
check(parse(text.replace("\n", "\r\n")) == (rec, 6), "CRLF line ends are taken")
check(parse(text.lower().replace("eb", "EB").replace("EB: settings", "EB: settings")
            .replace("# gpsdo", "# GPSDO")) == (rec, 6), "lower-case hex is taken")

lines, end = el_lines(rec)
check(len(lines) == 18 and lines[0] == "EL 0000 " + rec[:24].hex().upper()
      and lines[-1].startswith("EL 0198 "), "EL lines: 24 bytes each, offsets in hex")
check(end == "EL END 01A4 %08X" % (zlib.crc32(rec) & 0xFFFFFFFF), "END carries the length and the crc")
check(max(len(l) for l in lines + [end]) <= 63, "every command fits the firmware's 63-character line")
check(["EL" + l[2:] for l in eb[1:-1]] == lines, "the EL lines are the EB lines sent back")
short = rec[:376]
check(parse("\n".join(printout(short))) == (short, 6) and len(el_lines(short)[0]) == 16,
      "a 376-byte record from an older build")

t = "\n".join(eb)
check(refused("\n".join(eb[:-1]), "cut short"), "no 'EB: end'")
check(refused("\n".join(eb[1:]), "outside the record"), "no header")
check(refused("\n".join(eb[:5] + eb[6:]), "missing or repeated"), "a line missing")
check(refused("\n".join(eb[:5] + [eb[4]] + eb[5:]), "missing or repeated"), "a line twice")
check(refused("\n".join(eb[:-2] + eb[-1:]), "where the header says"), "the last line missing")
check(refused(t.replace(eb[3], eb[3][:-2] + ("00" if eb[3][-2:] != "00" else "01")), "CRC"), "one byte changed")
check(refused(t.replace(eb[3], eb[3][:-1]), "odd number"), "a digit lost")
check(refused(t.replace(eb[3], eb[3][:-1] + "G"), "not a line"), "a letter that is not hex")
check(refused(t + "\n" + t, "two records"), "two records in one file")
check(refused("", "no settings record") and refused("# just a comment\n", "no settings record"), "an empty file")
check(refused("Up: 0d 01:02:03\n" + t, "not a line"), "a line of something else")
check(refused("\n".join(printout(rec, layout=7)), "layout byte"), "a header that names another layout")

print("tuner_backup: %d/%d" % (ok, ok + bad))
sys.exit(1 if bad else 0)
