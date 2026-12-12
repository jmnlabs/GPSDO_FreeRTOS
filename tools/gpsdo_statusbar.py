#!/usr/bin/env python3
"""The TFT status bar's state machine, replayed against a day in the life.

A mirror of the logic in tft_update(), kept so the rules can be checked
without a panel and re-checked when they change. The bug it was written for:
the bar said "DISCIPLINED  FIX OK" in lock green whenever a GPS position fix
existed and the board was not in holdover — regardless of whether the control
loop had converged, was warming up, or was in the middle of a calibration that
was deliberately sweeping the output.
"""
DWELL   = 5    # STATUS_LOCK_DWELL:   consecutive samples before the bar believes lock
UNDWELL = 2    # STATUS_UNLOCK_DWELL: ...and before it believes the loss

BAR = {0: ("WAITING FOR GPS FIX", "red"),
       1: ("DISCIPLINED  FIX OK", "GREEN"),
       2: ("HOLDOVER (manual)",   "amber"),
       3: ("HOLDOVER (fix lost)", "red"),
       4: ("OCXO WARMUP",         "amber"),
       5: ("CALIBRATING",         "amber"),
       6: ("ACQUIRING  FIX OK",   "amber")}

class Bar:
    def __init__(self):
        self.run = 0
        self.unrun = 0
        self.latched = False
    def step(self, *, fix, holdover, holdover_auto, warmup, calib, locked):
        if locked:
            self.unrun = 0
            if self.run < DWELL: self.run += 1
            if self.run >= DWELL: self.latched = True
        else:
            self.run = 0
            if self.unrun < UNDWELL: self.unrun += 1
            if self.unrun >= UNDWELL: self.latched = False
        if   holdover and holdover_auto: st = 3
        elif holdover:                   st = 2
        elif not fix:                    st = 0
        elif warmup:                     st = 4
        elif calib:                      st = 5
        elif self.latched:               st = 1
        else:                            st = 6
        return st

def old_rule(*, fix, holdover, holdover_auto, **_):
    if   holdover and holdover_auto: return 3
    elif holdover:                   return 2
    elif fix:                        return 1
    return 0

SCENARIO = [
    # (seconds, description, flags)
    (3,  "power on, oscillator cold, no fix yet",
         dict(fix=False, holdover=False, holdover_auto=False, warmup=True,  calib=False, locked=False)),
    (3,  "fix acquired, still warming up",
         dict(fix=True,  holdover=False, holdover_auto=False, warmup=True,  calib=False, locked=False)),
    (3,  "warm, loop chasing a large phase error",
         dict(fix=True,  holdover=False, holdover_auto=False, warmup=False, calib=False, locked=False)),
    (3,  "operator runs CT — the output is being swept on purpose",
         dict(fix=True,  holdover=False, holdover_auto=False, warmup=False, calib=True,  locked=False)),
    (8,  "CT done, loop converging",
         dict(fix=True,  holdover=False, holdover_auto=False, warmup=False, calib=False, locked=True)),
    (1,  "one-sample wobble: the 0.1 Hz grid drops the verdict",
         dict(fix=True,  holdover=False, holdover_auto=False, warmup=False, calib=False, locked=False)),
    (7,  "settled again",
         dict(fix=True,  holdover=False, holdover_auto=False, warmup=False, calib=False, locked=True)),
    (3,  "antenna unplugged — fix lost, auto holdover",
         dict(fix=False, holdover=True,  holdover_auto=True,  warmup=False, calib=False, locked=False)),
    (2,  "operator freezes it by hand",
         dict(fix=True,  holdover=True,  holdover_auto=False, warmup=False, calib=False, locked=False)),
]

if __name__ == "__main__":
    bar, t = Bar(), 0
    print("%4s  %-46s  %-21s %-6s   %s" % ("t", "what is happening", "bar says", "colour", "old rule said"))
    print("-" * 118)
    wrong = 0
    for n, what, flags in SCENARIO:
        for i in range(n):
            st  = bar.step(**flags)
            ost = old_rule(**flags)
            txt, col = BAR[st]
            otxt, ocol = BAR[ost]
            mark = "" if st == ost else "   <-- old rule was wrong here"
            if st != ost: wrong += 1
            print("%4d  %-46s  %-21s %-6s   %s%s"
                  % (t, what if i == 0 else "", txt, col, otxt, mark))
            t += 1
    print("-" * 118)
    print("the old rule claimed DISCIPLINED on %d of %d seconds when the loop was not"
          % (wrong, t))
    print("locked, warming up, or calibrating — always in lock green.")
