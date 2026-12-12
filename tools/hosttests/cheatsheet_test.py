#!/usr/bin/env python3
"""cheatsheet_test.py - the manuals' Appendices E and F against the firmware.

The cheat sheet (build 73) must stay what the firmware is, in all three
manuals. So:

  1. every verb the console takes is in E.1 (the commands), and nothing in
     E.1 names a verb the firmware does not have;
  2. E.1 lists the same commands, and E.2 and E.3 the same messages, in EN,
     PL and ES - the firmware's words are not translated;
  3. every message quoted in E.2 and E.3 is text the firmware prints: each
     piece of it between the '…' that stand for what varies is found in the
     sketch's string literals - inside one, or cut into up to four parts at
     the edges of literals and printf conversions (a line printed in parts,
     such as "SPAN: FULL -> REDUCED"). Runs of spaces count as one;
  4. every pin the firmware assigns is in Appendix F (the BlackPill pins), in
     all three manuals, with the same pins in the same rows (each row starts
     with its pin in bold): the PIN_ defines
     of gpsdo_config.h and gpsdo_dac_ext.h, the TM1637's two, Serial2's two
     and the TFT's wiring as gpsdo_config.h gives it.

The verbs are read as tuner_help_test.py reads them: every
cli_ieq(verb, "...") in gpsdo_cli.cpp, plus RUN. A command in E.1 is the first
word of each code span in a row's first cell ("`KP` `KI` `KD n val`" is KP, KI
and KD).

    python3 cheatsheet_test.py [path to doc/] [path to the sketch folder]
"""
import os, re, sys

here = os.path.dirname(os.path.abspath(__file__))
doc = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "..", "doc")
sk = sys.argv[2] if len(sys.argv) > 2 else os.path.join(here, "..", "..", "GPSDO_FreeRTOS")
if not os.path.isfile(os.path.join(sk, "gpsdo_cli.cpp")):
    sk = os.path.join(here, "..", "..")

fails = checks = 0
def check(cond, what):
    global fails, checks
    checks += 1
    if not cond:
        fails += 1
        print("FAIL:", what)

def rd(p):
    return open(p, encoding="utf-8").read().replace("\r\n", "\n")

cli = rd(os.path.join(sk, "gpsdo_cli.cpp"))
src = "".join(rd(os.path.join(sk, f)) + "\n" for f in sorted(os.listdir(sk))
              if f.endswith((".cpp", ".ino", ".h")))
verbs = {v.upper() for v in re.findall(r'cli_ieq\(\s*verb\s*,\s*"([^"]+)"\s*\)', cli)}
check(len(verbs) > 80, f"the dispatcher read ({len(verbs)} verbs)")
if "type RUN" in src:
    verbs.add("RUN")
check("RUN" in verbs, "RUN found in the sketch")

# The firmware's text: its string literals, and adjacent ones joined as the
# compiler joins them. B marks an edge: between two literals, and where a
# printf conversion stands; the spaces next to an edge are dropped, and a run
# of spaces counts as one.
B = "\x01"
lits = re.findall(r'"((?:[^"\\\n]|\\.)*)"', src)
lits += re.findall(r'"((?:[^"\\\n]|\\.)*)"', re.sub(r'"\s*\n\s*"', "", src))
corpus = B + B.join(lits).replace("\\r", "").replace("\\n", "").replace('\\"', '"') + B
corpus = re.sub(r"%[-+ #0]*[0-9*]*(?:\.[0-9*]+)?(?:hh|h|ll|l|z)?[diouxXfFeEgGcs]", B, corpus)
corpus = re.sub(r" *\x01 *", B, re.sub(r" +", " ", corpus))

def found(piece, parts=4, first=True):
    """piece inside a literal; or its head ends a literal (the whole of one,
    past the first part) and the rest is found the same way."""
    if first and piece in corpus:
        return True
    if not first and (B + piece) in corpus:
        return True
    if parts <= 1:
        return False
    for k in range(1, len(piece)):
        head, rest = piece[:k].rstrip(), piece[k:].lstrip()
        if not head or not rest:
            continue
        if ((head + B) in corpus) if first else ((B + head + B) in corpus):
            if found(rest, parts - 1, False):
                return True
    return False

def section(text, a, b):
    i = text.find(a)
    j = text.find(b, i + 1) if i >= 0 else -1
    return text[i:j] if i >= 0 and j > i else ""

def body_rows(part):
    """The body rows of every table in part: not the header, not the rule."""
    rows, lines = [], part.split("\n")
    for k, l in enumerate(lines):
        if not l.startswith("|") or l.startswith("|---"):
            continue
        if k + 1 < len(lines) and lines[k + 1].startswith("|---"):
            continue                                   # a header row
        rows.append(l)
    return rows

def first_cell(row):
    return re.split(r"(?<!\\)\|", row)[1]

# ---- the pins the firmware assigns
def rd_opt(name):
    q = os.path.join(sk, name)
    return rd(q) if os.path.isfile(q) else ""
cfg_h, dac_h = rd_opt("gpsdo_config.h"), rd_opt("gpsdo_dac_ext.h")
pins = {}
for src_txt in (cfg_h, dac_h):
    for name, pin in re.findall(r"#define\s+(PIN_\w+)\s+(P[A-H]\d{1,2})\b", src_txt):
        pins.setdefault(pin, name)
for name, pin in re.findall(r"#define\s+(TM_CLK|TM_DIO)\s+(P[A-H]\d{1,2})\b", src):
    pins.setdefault(pin, name)
m = re.search(r"HardwareSerial\s+Serial2\((P[A-H]\d{1,2}),\s*(P[A-H]\d{1,2})\)", src)
if m:
    pins.setdefault(m.group(1), "Serial2 RX"); pins.setdefault(m.group(2), "Serial2 TX")
w = cfg_h.find("Wiring (fixed, hardware SPI1)")
for pin in re.findall(r"→\s*(P[A-H]\d{1,2})", cfg_h[w:w + 400] if w >= 0 else ""):
    pins.setdefault(pin, "TFT wiring")
check(len(pins) >= 20, f"the firmware's pins read ({len(pins)})")

per_lang, msgs, pinrows = {}, {}, {}
for lang in ("EN", "PL", "ES"):
    path = os.path.join(doc, f"MANUAL_{lang}.md")
    if not os.path.isfile(path):
        check(False, f"{path} not found")
        continue
    text = rd(path)
    e1 = section(text, "\n### E.1", "\n### E.2")
    e23 = section(text, "\n### E.2", "\n### E.4")
    check(e1 != "" and e23 != "" and "\n### E.4" in text, f"{lang}: Appendix E with E.1-E.4")

    named, cells = {}, []
    for row in body_rows(e1):
        cell = first_cell(row)
        cells.append(cell.strip())
        for span in re.findall(r"`([^`]+)`", cell):
            word = span.split()[0].upper() if span.split() else ""
            if word:
                named.setdefault(word, span)
    per_lang[lang] = cells
    check(len(named) > 80, f"{lang}: E.1 read ({len(named)} commands)")
    for v in sorted(verbs):
        check(v in named, f"{lang}: {v} is a firmware command, not in E.1")
    for n in sorted(named):
        check(n in verbs, f"{lang}: {named[n]} in E.1 is not a firmware command")

    pieces = 0
    msgs[lang] = [first_cell(r).strip() for r in body_rows(e23)]
    for row in body_rows(e23):
        for span in re.findall(r"`([^`]+)`", first_cell(row)):
            for piece in span.replace("\\|", "|").split("…"):
                p = re.sub(r" +", " ", piece.strip())
                if len(p) < 3:
                    continue
                pieces += 1
                check(found(p), f"{lang}: E.2/E.3 quotes {p!r}, which the firmware does not print")
    check(pieces > 200, f"{lang}: E.2/E.3 read ({pieces} pieces of messages)")

    mf = re.search(r"\n## [^\n]* F — [^\n]*\n", text)
    f_part = text[mf.end():] if mf else ""
    nxt = f_part.find("\n## ")
    f_part = f_part[:nxt] if nxt >= 0 else f_part
    check(mf is not None and "| **PA15** " in f_part, f"{lang}: Appendix F with its pin tables")
    # A row starts with its pin, or pins, in bold: "**PA11, PA12** USB D-, D+".
    cells = []
    for r in body_rows(f_part):
        c = first_cell(r).strip()
        m = re.match(r"\*\*(P[A-H]\d{1,2}(?:, P[A-H]\d{1,2})*)\*\* \S", c)
        check(m is not None, f"{lang}: F row {c[:40]!r} starts with its pin, or pins, in bold")
        cells.append(m.group(1) if m else c)
    pinrows[lang] = cells
    named_pins = set()
    for c in cells:
        named_pins.update(re.findall(r"\bP[A-H]\d{1,2}\b", c))
    for pin, why in sorted(pins.items()):
        check(pin in named_pins, f"{lang}: {pin} ({why}) is assigned by the firmware, not in Appendix F")

if len(per_lang) == 3:
    check(per_lang["EN"] == per_lang["PL"] == per_lang["ES"],
          "E.1 lists the same commands, in the same order, in EN, PL and ES")
    check(msgs["EN"] == msgs["PL"] == msgs["ES"],
          "E.2 and E.3 quote the same messages, in the same order, in EN, PL and ES")
    check(pinrows["EN"] == pinrows["PL"] == pinrows["ES"],
          "Appendix F lists the same pins, in the same rows, in EN, PL and ES")

print(f"cheatsheet_test: {checks - fails}/{checks} checks passed"
      + ("" if fails == 0 else f", {fails} FAILED"))
sys.exit(1 if fails else 0)
