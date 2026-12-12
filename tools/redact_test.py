#!/usr/bin/env python3
"""redact_test.py - checks the tuner's position redaction (build 67).

Cuts the redaction code out of gpsdo_tuner.py (the tuner itself needs Qt, this
does not) and checks both halves of what it promises: every form a position
line has been seen to take loses its coordinates, and nothing else in the
telemetry changes. All coordinates here are made up.

    python3 tools/redact_test.py              # the cases below
    python3 tools/redact_test.py LOG...       # also: the lines it changes in
                                              # real logs, digits masked
Exit status 1 if any check fails.
"""
import os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, 'gpsdo_tuner.py'), encoding='utf-8').read().replace('\r\n', '\n')
m = re.search(r'^_RX_POS_HUMAN = re\.compile\(.*?^    return line\n', src, re.M | re.S)
assert m, 'redaction code not found in gpsdo_tuner.py'
ns = {'re': re}
exec(m.group(0), ns)
redact = ns['redact_position']

def leaks(out, coord):
    """A coordinate leaks if its integer part with three decimals, or four of
    its decimals after the point, or any five decimals in a row survive."""
    a = coord.lstrip('-'); ip, dp = a.split('.')
    pats = [r'(?<!\d)' + re.escape(ip + '.' + dp[:3]), r'\.' + dp[:4]]
    pats += [re.escape(dp[i:i + 5]) for i in range(len(dp) - 4)]
    return any(re.search(q, out) for q in pats)
def no_coord(out, *coords):
    """Coordinates (five decimals or more) by leaks(); any other fragment -
    an altitude, the digits a split left over - must simply be gone."""
    for c in coords:
        full = '.' in c and len(c.split('.')[1]) >= 5
        if (leaks(out, c) if full else c in out):
            return False
    return True

ok = True
def check(name, cond):
    global ok
    print('  %-58s %s' % (name, 'ok' if cond else 'FAIL'))
    ok &= bool(cond)

LAT, LON = '12.345678', '98.765432'
std = 'Lat: %s Lon: %s Alt: 123.4m Sat:9 HDOP:TIME' % (LAT, LON)
check('the report line, exactly as before',
      redact(std) == 'Lat: --.------ Lon: --.------ Alt: ---m Sat:9 HDOP:TIME')
check('southern / western signs', no_coord(redact('Lat: -33.123456 Lon: -70.654321 Alt: 520.0m Sat:12 HDOP:TIME'),
                                            '33.123456', '70.654321', '520.0'))
check('short forms, alone on a line', redact('La 12.34567') == 'La --.-----' and redact('Lo 98.76543') == 'Lo --.-----'
      and redact('Al 123m') == 'Al ---m')
# the two shapes the 07.10 capture kept (made-up numbers)
a = redact('2.345678 Lon: %s Alt: 123.4m Sat:9 HDOP:1.23' % LON)
check('latitude cut in front ("d.dddddd Lon: ...")', no_coord(a, '2.345678', LON, '123.4') and 'Sat:9 HDOP:1.23' in a)
b = redact('at: %s Lon: %s Alt: 123.4m Sat:9 HDOUp: 000d 01:02:03  UTC: 7/10/2026 17:33:58' % (LAT, LON))
check('"at:" with the next Up: line run in', no_coord(b, LAT, LON, '123.4') and '000d 01:02:03' in b and '17:33:58' in b)
# splits and losses that have not been seen yet, but can happen the same way
check('a line ending inside the latitude', no_coord(redact('Lat: 12.34'), '12.34'))
c = redact('5678 Lon: %s Alt: 123.4m Sat:9 HDOP:TIME' % LON)
check('...and the rest of it on the next', no_coord(c, '5678', LON, '123.4'))
d = redact('%s %s Alt: 123.4m Sat:9 HDOP:1.2' % (LAT, LON))
check('both labels lost', no_coord(d, LAT, LON))
e = redact('Freq: 10000000 Hz  La 12.34567')
check('short form run onto another line', no_coord(e, '12.34567') and e.startswith('Freq: 10000000 Hz'))
# build 67, after an independent review: what one or two lost bytes can still do
f = redact('Lat: 5.123456 Lon: -0.987654 Alt: 12.0m Sat:7 HDOP:TIME')
check('below 10 degrees, both signs', no_coord(f, '5.123456', '-0.987654'))
check('the only integer digit lost ("Lon: .987654")', no_coord(redact('Lat: 5.123456 Lon: .987654 Alt: 12.0m Sat:7'), '0.987654', '5.123456'))
check('...and a sign before it ("Lon: -.987654")', no_coord(redact('Lon: -.987654 Alt: 12.0m'), '0.987654'))
g = redact('.765432 Alt: 123.4m Sat:9 HDOP:1.23')
check('a line starting inside the longitude', no_coord(g, '98.765432') and 'Sat:9 HDOP:1.23' in g)
check('...or its last digits only ("65432 Alt:")', no_coord(redact('65432 Alt: 123.4m Sat:9 HDOP:1.23'), '98.765432'))
h = redact('Up: 000d 01:02:03  UTC: 7/10/2026 17:33:58Lat: 12.3456')
check('"Lat:" run onto the line before', no_coord(h, '12.345678') and '17:33:58' in h)
check('the redacted line redacted again is the same', redact(redact(std)) == redact(std))
# nothing else may change
for s in ('Learn: algo=13 (kalman) ph=0.4ns f=25.282ps/s sig=1.26ns R=2.80 rej=0 qErr=(wait)',
          ' LDT=0.000000000500', 'K = 0.000322 Hz/LSB', 'ACQ:  Kp=155.2208', 'tic_offset=2.1108',
          'BMP:46.5C 1010.0hPa  AHT:45.2C 11.3%rH  INA:4.92V 204mA  Vphase:0.273V dph:ovf  CPU:9%',
          'Up: 000d 00:00:03  UTC: 13/10/2026 19:18:07', 'LA 13', 'Algo 12 (multi-level accumulator)',
          'KAL: from CT/LC  res 0.84ns  R0 2.10ns  Q0 0.000004410  P0 1500ns  lim 4LSB  arm<0.75Hz',
          'LEA-T: svin dur=788s acc=10075mm valid=0 active=1', 'Freq: 9999999.99876 Hz',
          # the receiver's name at the head of its lines (build 74)
          'ZED-F9T: svin dur=86400s acc=1234mm valid=1 active=0', 'u-blox 6: svin dur=60s acc=9876mm valid=0 active=1',
          'LEA-M8T: receiver now: survey valid=1 active=0 dur=300s acc=4321mm, fix time-only',
          # the report's own words, with numbers that are not a position
          'GPS: Sat:9 HDOP:1.23 fix 3D', 'Sat:12 HDOP:0.98 TDOP:1.02 PDOP:1.45',
          'Lat: --.------ Lon: --.------ Alt: ---m Sat:9 HDOP:TIME'):
    check('unchanged: ' + s[:44], redact(s) == s)

# real logs: how many lines change, and what they look like (digits masked) -
# every rule needs one of the report's words, so this is for the eye, not a test
for path in sys.argv[1:]:
    changed = []
    for line in open(path, encoding='utf-8', errors='replace'):
        line = line.rstrip('\r\n')
        if redact(line) != line:
            changed.append(re.sub(r'\d', '#', line))
    print('  %s: %d lines changed' % (os.path.basename(path), len(changed)))
    for c in changed[:5]:
        print('      ' + c[:100])

sys.exit(0 if ok else 1)
