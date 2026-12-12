#!/usr/bin/env python3
"""tuner_help_test.py - the tuner's command reference against the firmware.

The Help tab must stay what the firmware is (build 72, Marek's rule: every
new or changed command goes into the tuner's Help in the same build). So:

  1. every verb the console takes is in the tuner's reference;
  2. nothing in the reference names a verb the firmware does not have;
  3. every verb is in the firmware's own help too (H, and H TZ).

The verbs are read from gpsdo_cli.cpp as it stands - every
cli_ieq(verb, "...") the dispatcher tests - plus RUN, which the sketch reads
while a failed flash check holds the board. The reference is the `sections`
list of gpsdo_tuner.py's _tab_help(), read as the Python literal it is; the
firmware's help is the text of print_help() and print_help_tz(), where
"AQP/I/D/L" stands for AQP AQI AQD AQL.

    python3 tuner_help_test.py [path to gpsdo_tuner.py] [path to the sketch folder]
"""
import ast, os, re, sys

here = os.path.dirname(os.path.abspath(__file__))
tuner = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "gpsdo_tuner.py")
sk = sys.argv[2] if len(sys.argv) > 2 else os.path.join(here, "..", "..", "GPSDO_FreeRTOS")
if not os.path.isfile(os.path.join(sk, "gpsdo_cli.cpp")):
    sk = os.path.join(here, "..", "..")
cli = open(os.path.join(sk, "gpsdo_cli.cpp"), encoding="utf-8").read().replace("\r\n", "\n")
ino = "".join(open(os.path.join(sk, f), encoding="utf-8").read()
              for f in os.listdir(sk) if f.endswith(".ino"))
src = open(tuner, encoding="utf-8").read().replace("\r\n", "\n")

fails = checks = 0
def check(cond, what):
    global fails, checks
    checks += 1
    if not cond:
        fails += 1
        print("FAIL:", what)

# ---- the firmware's verbs
verbs = {v.upper() for v in re.findall(r'cli_ieq\(\s*verb\s*,\s*"([^"]+)"\s*\)', cli)}
check(len(verbs) > 80, f"the dispatcher read ({len(verbs)} verbs)")
if "type RUN" in ino:
    verbs.add("RUN")                 # the sketch's, while a failed flash check holds the board
check("RUN" in verbs, "RUN found in the sketch")

# ---- the tuner's reference: the sections list in _tab_help()
a = src.index("sections = [", src.index("def _tab_help"))
b = src.index("\n        ]\n", a) + len("\n        ]")
sections = ast.literal_eval(src[a + len("sections = "):b])
named = {}
for title, rows in sections:
    for name, _text in rows:
        name = re.sub(r"\[[^\]]*\]|<[^>]*>", " ", name)      # "LPOL [-1/0/1]" is LPOL
        for part in name.split("/"):
            word = part.split()[0].upper() if part.split() else ""
            if word:
                named.setdefault(word, title)
check(len(named) > 80, f"the reference read ({len(named)} names)")

for v in sorted(verbs):
    check(v in named, f"{v}: in the firmware, not in the tuner's Help")
for n in sorted(named):
    check(n in verbs, f"{n}: in the tuner's Help ({named[n]}), not a firmware command")

# ---- the firmware's own help
def body(fn):
    i = cli.index("static void " + fn + "(void)")
    return cli[i:cli.index("\n}\n", i)]
helptext = " ".join(re.findall(r'"((?:[^"\\]|\\.)*)"', body("print_help") + body("print_help_tz")))
helptext = re.sub(r"\b([A-Z]{2})([A-Z])/([A-Z])/([A-Z])/([A-Z])\b",
                  lambda m: " ".join(m.group(1) + m.group(k) for k in range(2, 6)), helptext)
words = {w.upper() for w in re.findall(r"[A-Za-z][A-Za-z0-9]*|\?", helptext)}
for v in sorted(verbs - {"RUN"}):
    check(v in words, f"{v}: not in the firmware's own help (H)")

print(f"tuner_help_test: {checks - fails}/{checks} checks passed"
      + ("" if fails == 0 else f", {fails} FAILED"))
sys.exit(1 if fails else 0)
