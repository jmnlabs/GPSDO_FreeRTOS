#!/usr/bin/env python3
"""tuner_csv_test.py - the tuner's CSV row and its tab-report check (build 72).

Build 72 appends the holdover model's inputs to the CSV: the BMP280's
pressure, the AHT temperature, the INA219 current and the LM75. A sensor that
is not fitted prints zeros, and those go in as empty cells, bmp_c included.
It also recognises the firmware's tab-delimited report (RD), which neither
the plots nor the CSV read, so the state label can say why nothing is drawn.

CSV_COLUMNS, CsvRowBuilder, _not_fitted() and is_tab_report() are lifted out
of gpsdo_tuner.py as they stand and run without Qt. The position on the Lat:
line below is all zeros: no real position goes into a test.

    python3 tuner_csv_test.py [path to gpsdo_tuner.py]
"""
import os, re, sys

here = os.path.dirname(os.path.abspath(__file__))
path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "gpsdo_tuner.py")
src = open(path, encoding="utf-8").read().replace("\r\n", "\n")
a = src.index("CSV_COLUMNS = [")
b = src.index("class TelemetryParser:", a)
ns = {"re": re}
exec(src[a:b], ns)
CSV_COLUMNS = ns["CSV_COLUMNS"]
CsvRowBuilder = ns["CsvRowBuilder"]
is_tab_report = ns["is_tab_report"]

fails = 0
checks = 0
def check(cond, what):
    global fails, checks
    checks += 1
    if not cond:
        fails += 1
        print("FAIL:", what)


# 1. The columns before build 72's additions keep their places; the new ones
#    follow them, in this order.
BEFORE = ["utc", "up_s", "algo", "state", "dph_ns", "cpu_pct", "qerr_ns", "vphase_v",
          "pwm", "f10", "f100", "ph_ns", "level", "corr", "sig_ns", "zc", "est_ns",
          "bmp_c", "sat", "hdop"]
check(CSV_COLUMNS[:len(BEFORE)] == BEFORE, f"older columns moved: {CSV_COLUMNS[:len(BEFORE)]}")
check(CSV_COLUMNS[len(BEFORE):] == ["bmp_hpa", "aht_c", "ina_ma", "lm75_c"],
      f"new columns: {CSV_COLUMNS[len(BEFORE):]}")


def block(sensor_line, up="000d 01:00:00", utc="19/11/2026 10:00:00"):
    return [f"Up: {up}  UTC: {utc}",
            "Lat: 0.000000  Lon: 0.000000  Alt: 0.0m  Sat:12  HDOP:TIME",
            "Freq: 10000000 Hz  10s:10000000.0 100s:10000000.00  1ks:10000000.000",
            "PWM:23717  Vctl:1.468V KAL ",
            "Learn: algo=13 (kalman) ph=5.6ns f=-28.11ps/s sig=0.83ns R=2.14 rej=19 qErr=-8.6ns",
            sensor_line]


def row_of(sensor_line):
    """Feed one block and the next Up: line; return the finished row as a dict."""
    c = CsvRowBuilder()
    out = None
    for ln in block(sensor_line) + ["Up: 000d 01:00:01  UTC: 19/11/2026 10:00:01"]:
        r = c.feed(ln)
        if r is not None:
            out = r
    check(out is not None and len(out) == len(CSV_COLUMNS), "row missing or of the wrong width")
    return dict(zip(CSV_COLUMNS, out or [""] * len(CSV_COLUMNS)))


# 2. Every sensor fitted.
r = row_of("BMP:22.1C 1019.7hPa  AHT:47.0C 16.6%rH  INA:12.11V 166mA  "
           "Vphase:1.881V dph:4.8ns  CPU:31%  LM75:41.125C")
want = {"bmp_c": "22.1", "bmp_hpa": "1019.7", "aht_c": "47.0", "ina_ma": "166",
        "lm75_c": "41.125", "dph_ns": "4.8", "vphase_v": "1.881", "cpu_pct": "31",
        "state": "KAL", "algo": "13", "qerr_ns": "-8.6", "sat": "12", "hdop": "TIME",
        "utc": "2026-11-19T10:00:00Z", "up_s": "3600", "pwm": "23717",
        "f10": "10000000.0", "f100": "10000000.00"}
for k, v in want.items():
    check(r[k] == v, f"all fitted: {k} = {r[k]!r}, expected {v!r}")

# 3. No sensor fitted: the firmware prints zeros, the CSV leaves the cells
#    empty. The detector's fields are not sensors and stay.
r = row_of("BMP:0.0C 0.0hPa  AHT:0.0C 0.0%rH  INA:0.00V 0mA  Vphase:1.881V dph:4.8ns  CPU:31%")
for k in ("bmp_c", "bmp_hpa", "aht_c", "ina_ma", "lm75_c"):
    check(r[k] == "", f"none fitted: {k} = {r[k]!r}, expected empty")
check(r["dph_ns"] == "4.8" and r["vphase_v"] == "1.881", "none fitted: detector fields lost")

# 4. A real reading of zero is not a missing sensor: an AHT at 0.0 C in a cold
#    garage still reports humidity.
r = row_of("BMP:0.4C 1003.2hPa  AHT:0.0C 81.5%rH  INA:12.11V 0mA  Vphase:1.881V dph:4.8ns  CPU:31%")
check(r["aht_c"] == "0.0", f"0 C with humidity: aht_c = {r['aht_c']!r}")
check(r["ina_ma"] == "0", f"0 mA at 12.11 V: ina_ma = {r['ina_ma']!r}")

# 5. An LM75 that has stopped answering prints ---: no cell, no exception.
r = row_of("BMP:22.1C 1019.7hPa  AHT:47.0C 16.6%rH  INA:12.11V 166mA  "
           "Vphase:1.881V dph:4.8ns  CPU:31%  LM75:---")
check(r["lm75_c"] == "", f"LM75 ---: lm75_c = {r['lm75_c']!r}")

# 6. Something that is not a number never throws inside the line handler.
try:
    r = row_of("BMP:22.1C 1019.7hPa  AHT:.C .%rH  INA:12.11V 166mA  Vphase:1.881V dph:4.8ns  CPU:31%")
    check(r["aht_c"] == ".", f"garbled AHT written as printed: {r['aht_c']!r}")
except Exception as e:
    check(False, f"garbled AHT raised {e!r}")

# 7. The tab-delimited report, as print_tab_report() lays it out: 23 fields.
rd = "\t".join(["1234", "19/11/2026 10:00:00", "000d 01:00:00", "10000000", "10000000",
                "10000000.0", "10000000.00", "", "", "", "12", "99.99", "24281", "1.519",
                "4.99", "3.293", "32.4", "1003.9", "47.0", "16.6", "12.10", "136", "2375"]) + "\r\n"
check(is_tab_report(rd), "RD line not recognised")
check(is_tab_report(rd.replace("19/11/2026", "9/11/2026")), "RD line with a one-digit day not recognised")
for ln in block("BMP:22.1C 1019.7hPa  AHT:47.0C 16.6%rH  INA:12.11V 166mA  Vphase:1.881V dph:4.8ns  CPU:31%"):
    check(not is_tab_report(ln), f"RH line taken for RD: {ln[:30]}")
check(not is_tab_report("EB\t1\t2\t3\n"), "a reply with three tabs taken for RD")
check(not is_tab_report(""), "an empty line taken for RD")
check(not is_tab_report("\t".join(["x"] * 25)), "25 fields of text taken for RD")

# 8. An RD line feeds the CSV nothing and closes no row.
c = CsvRowBuilder()
check(c.feed(rd) is None and c.row == {}, "an RD line went into the CSV row")

print(f"tuner_csv_test: {checks - fails}/{checks} checks passed"
      + ("" if fails == 0 else f", {fails} FAILED"))
sys.exit(1 if fails else 0)
