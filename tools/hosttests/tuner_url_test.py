#!/usr/bin/env python3
"""tuner_url_test.py - the tuner's port across the network (build 79).

SerialWorker in gpsdo_tuner.py opens a port typed as a pyserial URL -
socket://host:port for a ser2net bridge in raw TCP mode, rfc2217://host:port
for an RFC 2217 server - through serial.serial_for_url(), and any other name
through serial.Serial() as before. The class is lifted out of the file as it
stands and run on fakes of the two, which record what they were asked to open
and then behave as a port: the board's line comes back, a command goes out.
A URL pyserial refuses (ValueError) and a bridge that is not there (an
OSError) end in "disconnected" with the reason, after the usual three tries.

The port box's list (build 79): net_port_url() makes the URL from what the
"Network port" dialog was given, net_port_parts() takes one apart again and
net_port_history() keeps the ports connected to, the latest first. They are
lifted out of the file too, and each URL they make is put to pyserial's own
parser for its kind, when pyserial is there to ask.

    python3 tuner_url_test.py [path to gpsdo_tuner.py]
"""
import os, sys, time, threading
from collections import deque

here = os.path.dirname(os.path.abspath(__file__))
path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "gpsdo_tuner.py")
src = open(path, encoding="utf-8").read().replace("\r\n", "\n")
a = src.index("class SerialWorker(QThread):")
b = src.index("\n# ------------------------------------------------------------------------------\n"
              "# Settings backup", a)


class _Sig:
    def __init__(self): self.slots = []
    def connect(self, f): self.slots.append(f)
    def emit(self, *args):
        for f in self.slots: f(*args)

class Signal:
    def __init__(self, *types): self.name = None
    def __set_name__(self, owner, name): self.name = "_sig_" + name
    def __get__(self, obj, owner):
        if obj is None: return self
        return obj.__dict__.setdefault(self.name, _Sig())

class QThread:
    def __init__(self): self._t = None
    def msleep(self, ms): time.sleep(ms / 1000.0 / 20.0)   # the retries, 20x faster
    def start(self):
        self._t = threading.Thread(target=self.run, daemon=True); self._t.start()
    def wait(self, ms): self._t.join(ms / 1000.0); return not self._t.is_alive()
    def isRunning(self): return self._t is not None and self._t.is_alive()


opened, ports = [], []

class FakePort:
    def __init__(self, how, name, baud, timeout):
        opened.append((how, name, baud, timeout)); ports.append(self)
        self.timeout, self.is_open = timeout, True
        self.rx, self.writes = b"Up: 000d 00:00:01  UTC: 8/12/2026 10:00:00\r\n", []
    def write(self, data): self.writes.append(data); return len(data)
    def read(self, n):
        d, self.rx = self.rx[:n], self.rx[n:]
        if not d: time.sleep(self.timeout)
        return d
    def close(self): self.is_open = False

class _Serial:
    SerialException = type("SerialException", (Exception,), {})
    fail = None                                   # an exception to raise on open
    @staticmethod
    def Serial(port, baud, timeout=None):
        if _Serial.fail: raise _Serial.fail
        return FakePort("Serial", port, baud, timeout)
    @staticmethod
    def serial_for_url(url, baudrate=None, timeout=None):
        if _Serial.fail: raise _Serial.fail
        return FakePort("url", url, baudrate, timeout)

ns = {"QThread": QThread, "Signal": Signal, "deque": deque, "time": time, "serial": _Serial}
exec(src[a:b], ns)
Worker = ns["SerialWorker"]

ok = bad = 0
def check(cond, what):
    global ok, bad
    if cond: ok += 1
    else: bad += 1; print("  FAIL  " + what)

def session(port, baud=115200):
    got, conn = [], []
    w = Worker()
    w.line_received.connect(got.append)
    w.connection_changed.connect(lambda up, msg: conn.append((up, msg)))
    w.configure(port, baud)
    w.start(); time.sleep(0.4)
    w.send("V"); time.sleep(0.4)
    w.stop(); w.wait(2000)
    return got, conn, w

for port, how in (("COM7", "Serial"), ("/dev/ttyACM0", "Serial"),
                  ("socket://192.0.2.10:7000", "url"), ("rfc2217://gpsdo.lan:2217", "url")):
    del opened[:]; del ports[:]
    got, conn, w = session(port)
    check(len(opened) == 1 and opened[0][0] == how and opened[0][1] == port,
          "%s opens through %s (%s)" % (port, how, opened))
    check(opened and opened[0][2] == 115200 and opened[0][3] == 0.05,
          "%s: the baud rate and the 50 ms read wait go with it" % port)
    check(got and got[0].startswith("Up: "), "%s: the board's line comes back" % port)
    check(ports and ports[0].writes == [b"V\r\n"],
          "%s: the command goes out (%s)" % (port, ports[0].writes if ports else None))
    check(conn and conn[0] == (True, port) and conn[-1][0] is False,
          "%s: connected under its own name, and disconnected at the end (%s)" % (port, conn))

for exc, what in ((ValueError("invalid URL"), "a URL pyserial refuses"),
                  (OSError(111, "Connection refused"), "a bridge that is not there")):
    del opened[:]
    _Serial.fail = exc
    got, conn, w = session("socket://192.0.2.10:7000")
    _Serial.fail = None
    check(len(conn) == 1 and conn[0][0] is False and str(exc) in conn[0][1],
          "%s ends in 'disconnected' with the reason (%s)" % (what, conn))
    check(not w.isRunning(), "%s leaves no thread behind" % what)

# ---- the port box's helpers --------------------------------------------
h0 = src.index("# ---- ports across the network (build 79)")
hns = {}
exec(src[h0:a], hns)
url, parts, hist = hns["net_port_url"], hns["net_port_parts"], hns["net_port_history"]
for args, want in ((("socket", "192.168.1.50", 23), "socket://192.168.1.50:23"),
                   (("rfc2217", " gpsdo.local ", 2217), "rfc2217://gpsdo.local:2217"),
                   (("socket", "192.168.1.50:7000", 23), "socket://192.168.1.50:7000"),
                   (("socket", "fe80::1", 23), "socket://[fe80::1]:23"),
                   (("socket", "[fe80::1]:2000", 23), "socket://[fe80::1]:2000"),
                   (("socket", "[fe80::1]", 23), "socket://[fe80::1]:23"),
                   (("socket", "", 23), None), (("socket", "a b", 23), None),
                   (("socket", "host", 0), None), (("socket", "host", 70000), None),
                   (("socket", "host:x", 23), None), (("telnet", "host", 23), None),
                   (("socket", "socket://h:1", 23), None)):
    got = url(*args)
    check(got == want, "net_port_url%s gives %r (%r)" % (args, want, got))
for u, want in (("socket://h:23", ("socket", "h", 23)),
                ("rfc2217://[fe80::1]:2217", ("rfc2217", "fe80::1", 2217)),
                ("socket://h", None), ("COM3", None), ("/dev/ttyACM0", None),
                ("loop://", None), ("socket://h:99999", None)):
    got = parts(u)
    check(got == want, "net_port_parts(%r) gives %r (%r)" % (u, want, got))
check(hist("", "socket://a:1") == ["socket://a:1"], "a first port is remembered")
check(hist("socket://a:1\nsocket://b:2", "socket://b:2") == ["socket://b:2", "socket://a:1"],
      "the port used goes to the top, once")
check(hist(["socket://a:1", "rfc2217://b:2"]) == ["socket://a:1", "rfc2217://b:2"],
      "a list from QSettings reads as well as one URL a line")
check(hist("COM3\nsocket://a:1\n\njunk\nsocket://a:1") == ["socket://a:1"],
      "what is not a network port, or comes twice, is dropped")
check(len(hist("\n".join("socket://h:%d" % p for p in range(1, 20)))) == hns["NET_PORT_KEEP"],
      "no more than NET_PORT_KEEP are kept")
try:
    from serial.urlhandler.protocol_socket import Serial as _PS
    from serial.urlhandler.protocol_rfc2217 import Serial as _PR
except ImportError:
    _PS = _PR = None
if _PS is not None:
    for u in (url("socket", "192.168.1.50", 23), url("socket", "fe80::1", 2000),
              url("rfc2217", "gpsdo.local", 2217)):
        k, hh, pp = parts(u)
        cls = _PS if k == "socket" else _PR
        got = cls.from_url(cls(), u)[:2]
        check(got == (hh, pp), "pyserial reads %s as %s:%d (%s)" % (u, hh, pp, got))
        check(url(k, hh, pp) == u, "%s comes back the same from its parts" % u)
else:
    print("  (pyserial not installed: its own URL parser not asked)")

print("tuner network port: %d/%d" % (ok, ok + bad))
sys.exit(1 if bad else 0)
