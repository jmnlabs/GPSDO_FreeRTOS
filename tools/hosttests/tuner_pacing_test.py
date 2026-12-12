#!/usr/bin/env python3
"""tuner_pacing_test.py - how the tuner sends commands (build 72).

SerialWorker in gpsdo_tuner.py writes one queued command per TX_GAP_S, so that
a series - Read all on the algo 12 tab is 15 commands - reaches the board one
command at a time instead of in one burst. The class is lifted out of the file
as it stands and run here in its own thread, on a fake port that answers every
command with a line, as the board does, and keeps pyserial's read() timing.
Qt is replaced by the little the class takes from it: a thread with msleep(),
and signals. It runs in real time, about six seconds.

    python3 tuner_pacing_test.py [path to gpsdo_tuner.py]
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
    """A class attribute that gives each instance a signal of its own."""
    def __init__(self, *types): self.name = None
    def __set_name__(self, owner, name): self.name = "_sig_" + name
    def __get__(self, obj, owner):
        if obj is None: return self
        return obj.__dict__.setdefault(self.name, _Sig())

class QThread:
    def __init__(self): self._t = None
    def msleep(self, ms): time.sleep(ms / 1000.0)
    def start(self):
        self._t = threading.Thread(target=self.run, daemon=True); self._t.start()
    def wait(self, ms): self._t.join(ms / 1000.0); return not self._t.is_alive()
    def isRunning(self): return self._t is not None and self._t.is_alive()


class FakePort:
    """Answers 'X' with 'reply X'. read() returns at once only when it can fill
    the request, as pyserial's does; otherwise after the timeout."""
    last = None
    def __init__(self, port, baud, timeout=None):
        self.timeout, self.is_open = timeout, True
        self.writes, self.rx, self.lock = [], b"", threading.Lock()
        FakePort.last = self
    def write(self, data):
        self.writes.append((time.monotonic(), data))
        with self.lock:
            self.rx += b"reply " + data.strip() + b"\r\n"
        return len(data)
    def read(self, n):
        t0 = time.monotonic()
        while time.monotonic() - t0 < self.timeout:
            with self.lock:
                if len(self.rx) >= n: break
            time.sleep(0.002)
        with self.lock:
            d, self.rx = self.rx[:n], self.rx[n:]
        return d
    def close(self): self.is_open = False

class _Serial:                          # what the class uses of pyserial
    SerialException = type("SerialException", (Exception,), {})
    Serial = FakePort

ns = {"QThread": QThread, "Signal": Signal, "deque": deque, "time": time, "serial": _Serial}
exec(src[a:b], ns)
Worker = ns["SerialWorker"]
GAP = Worker.TX_GAP_S

ok = bad = 0
def check(cond, what):
    global ok, bad
    if cond: ok += 1
    else: bad += 1; print("  FAIL  " + what)

got, conn = [], []
w = Worker()
w.line_received.connect(got.append)
w.connection_changed.connect(lambda up, msg: conn.append(up))
w.configure("FAKE", 115200)
w.start(); time.sleep(0.3)
p = FakePort.last
check(p is not None and conn == [True], "the port opens")
check(abs(GAP - 0.15) < 1e-9 and p.timeout <= 0.05, "150 ms between commands, reads that wait 50 ms at most")

# a series of 15, as Read all on the algo 12 tab sends it
series = ["MG", "MR", "MF", "MFT"] + ["MLP %d" % n for n in range(11)]
t_q = time.monotonic()
for c in series: w.send(c)
time.sleep(15 * 0.2 + 0.5)
ws = p.writes
check([d.decode() for _, d in ws] == [c + "\r\n" for c in series], "all 15 written, in order, each with CR LF")
gaps = [y[0] - x[0] for x, y in zip(ws, ws[1:])] or [-1.0]
check(len(gaps) == 14 and min(gaps) >= GAP - 1e-3, "never closer than 150 ms (closest %.3f s)" % min(gaps))
check(max(gaps) <= 0.3, "nor much further apart (furthest %.3f s)" % max(gaps))
check(ws and ws[0][0] - t_q <= 0.1, "the first goes at once (%.3f s)" % (ws[0][0] - t_q if ws else -1))
check(got == ["reply " + c for c in series], "every answer comes back, in order (%d of 15)" % len(got))

# one command after a pause goes at once; two typed together keep their order
time.sleep(0.4); n0 = len(p.writes); t_q = time.monotonic()
w.send("V"); time.sleep(0.3)
check(len(p.writes) == n0 + 1 and p.writes[-1][0] - t_q <= 0.1,
      "a single command after a pause goes at once (%.3f s)" % (p.writes[-1][0] - t_q))
w.send("FA"); w.send("LL"); time.sleep(0.6)
d = p.writes[-1][0] - p.writes[-2][0]
check([x for _, x in p.writes[-2:]] == [b"FA\r\n", b"LL\r\n"] and d >= GAP - 1e-3,
      "two sent together: both go, in order, %.3f s apart" % d)
w.send("EL END 0 0\r"); time.sleep(0.3)
check(p.writes[-1][1] == b"EL END 0 0\r", "a line that already ends in CR gets no second line end")

w.stop(); check(w.wait(2000) and not p.is_open and conn == [True, False], "stop() closes the port and says so")
print("tuner pacing: %d/%d" % (ok, ok + bad))
sys.exit(1 if bad else 0)
