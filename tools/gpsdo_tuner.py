#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
GPSDO Tuner — live parameter tuning and phase visualisation
============================================================

A real-time control panel for the GPSDO_FreeRTOS firmware. It reads the serial
telemetry, plots phase / control voltage / frequency error live, and exposes the
firmware's tuning commands (PID gains for every algorithm, the LTIC three-stage
loop, the FA damping windows, and the detector calibration) as direct controls —
so each builder can trim the loop to their own OCXO and phase detector instead of
chasing a single set of compile-time defaults that can never suit every board.

Every parameter is read back from the firmware before you touch it, written live
with a single click, and can be reverted from EEPROM (`ER`) or committed with
`ES`. The controls are deliberately direct: this is a bench tuning tool for people
who know their hardware, not a guard-railed appliance.

Credits
-------
Inspired by GPSDO_log.py by "lucido" (the live Vphase/Vctl/dPh/qErr logger with
PyQtGraph and a serial TX line) — this tool grew out of that idea and reuses its
overall shape: a serial worker thread, configurable live plots, a command line
and a raw monitor. The tuning panels, the parameter read-back, and the phase-ramp
visualiser are new here.

  Original logger .............. lucido
  GPSDO_FreeRTOS firmware ...... J. M. Niewiński (jmnlabs), from André Balsa's
                                 v0.06c Arduino GPSDO
  Algorithm 11 (continuous PI) . the late Lars Walenius
  Algorithm 12 (multi-level) ... Alan Cashin (MIS42N on EEVblog), whose Budget
                                 GPSDO is also the origin of the zero-crossing
                                 correction, the dithered PWM and the CS
                                 self-assessment idea. The LTIC-MLA (algo 12)
                                 tab drives his design, so his name belongs on it.
  Algorithm 13 (Kalman filter) . J. M. Niewiński — original to this project
  Measurements, algos 10 & 11 .. Dan Wiering (rubidium reference) — invaluable
                                 help, persistence and patience through the
                                 algorithm testing and measurement campaigns
  This tuning tool ............. built for the jmnlabs GPSDO project

Dependencies:  pip install pyserial pyqtgraph PySide6

Usage:  python gpsdo_tuner.py

Full docs: doc/gpsdo_tuner_EN.md (also PL, ES).
"""

import sys
import os
import re
import time
import math
import zlib

# Tracks the firmware release it was built against. The tuner reads the board's
# own version on connect and says so when the two disagree — an older tuner
# against newer firmware silently mis-parses telemetry and writes commands the
# board no longer understands, which is a confusing way to lose an evening.
# Bump this whenever the firmware version changes, even if nothing here moved.
TOOL_VERSION = "1.10"
from collections import deque, defaultdict
from array import array
from bisect import bisect_left

# Force pyqtgraph to use the same Qt binding as the rest of this file (PySide6).
# pyqtgraph auto-detects a binding, and if PyQt5/PyQt6 is also installed it may
# pick that instead — then its PlotWidget is a PyQt widget that PySide6's layouts
# reject ("addWidget called with wrong argument types"). Pinning the env var
# before pyqtgraph is imported keeps everything on one Qt.
os.environ["PYQTGRAPH_QT_LIB"] = "PySide6"

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    print("pyserial not found — run: pip install pyserial")
    sys.exit(1)

try:
    from PySide6.QtCore import Qt, QThread, Signal, QTimer, QRect, QSize
    from PySide6.QtWidgets import (
        QApplication, QMainWindow, QWidget, QVBoxLayout, QHBoxLayout,
        QGridLayout, QLabel, QLineEdit, QPushButton, QComboBox, QTextEdit,
        QDoubleSpinBox, QSpinBox, QTabWidget, QGroupBox, QSplitter, QCheckBox,
        QScrollArea,
        QMessageBox, QFileDialog,
        QLayout, QStackedWidget, QToolButton, QButtonGroup, QSizePolicy,
        QDialog, QFormLayout, QDialogButtonBox,
    )
    from PySide6.QtGui import (QFont, QPainter, QPen, QColor, QLinearGradient,
                               QPalette, QShortcut, QKeySequence, QDoubleValidator)
    import pyqtgraph as pg
except ImportError:
    print("PySide6 / pyqtgraph not found — run: pip install pyqtgraph PySide6")
    sys.exit(1)


def theme_colours(widget):
    """Text colours that survive both light and dark desktop themes.

    The Help tab and the small note labels used to hardcode colours chosen
    against a white background — #333 descriptions and a navy heading. Under the
    Windows 11 dark theme that put dark grey on near-black and the command
    reference was effectively invisible. Qt already knows which palette the OS
    handed us, so ask it and pick accordingly rather than guessing.

    The application's palette, not the widget's (build 72): after a change of
    theme a widget's own copy follows only with the next event, and the
    colours are asked for at once."""
    app = QApplication.instance()
    pal = app.palette() if app is not None else widget.palette()
    dark = pal.color(QPalette.Window).lightness() < 128
    if dark:
        return {"muted": "#9aa4b2",   # secondary text
                "head":  "#7ab8ff",   # section headings
                "verb":  "#ffb27a",   # command verbs
                "desc":  "#d6dbe3"}   # descriptions
    return {"muted": "#666666",
            "head":  "#1a4d80",
            "verb":  "#8a2b2b",
            "desc":  "#333333"}


# ------------------------------------------------------------------------------
# Light and dark (build 72)
# ------------------------------------------------------------------------------
# Windows 11 gives the tuner a dark window by itself: Qt's windows11 style
# follows the system's app mode. Windows 10 does not, although it has the same
# setting (Settings - Personalisation - Colours - "Choose your default app
# mode"): its style, windowsvista, draws Windows' own light controls whatever
# the palette says. So the tuner has a Theme choice beside the plots:
#
#   Auto    the system's - and on Windows 10 too: when the system is dark and
#           its own style cannot be, Fusion with a dark palette instead
#   Light   light, whatever the system
#   Dark    dark, whatever the system
#
# The system's own way is tried first (Qt 6.8 and later can be told the colour
# scheme) and kept if it gives what was asked; only where it does not is the
# style replaced, by Fusion, with a palette of the tuner's own. The choice is
# remembered (QSettings: gpsdo_tuner.ini in the user's settings folder, under
# jmnlabs). The plots stay as they always were - dark in both.
THEMES = ("Auto", "Light", "Dark")


def tuner_settings():
    """Where the tuner keeps what it remembers between runs: an .ini file in
    the user's settings folder (%APPDATA%\\jmnlabs on Windows), not the
    registry and not the script's folder, which may not be writable."""
    from PySide6.QtCore import QSettings
    return QSettings(QSettings.Format.IniFormat, QSettings.Scope.UserScope,
                     "jmnlabs", "gpsdo_tuner")


def windows_apps_dark():
    """Windows' "default app mode": True dark, False light, None not known
    (not Windows, or the value is missing)."""
    if os.name != "nt":
        return None
    try:
        import winreg
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER,
                            r"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize") as k:
            v, _ = winreg.QueryValueEx(k, "AppsUseLightTheme")
            return int(v) == 0
    except Exception:
        return None


def system_is_dark(app):
    """Whether the desktop asks for dark: Qt's colour scheme (6.5 and later),
    else Windows' app mode, else no."""
    try:
        cs = app.styleHints().colorScheme()
        if cs == Qt.ColorScheme.Dark:
            return True
        if cs == Qt.ColorScheme.Light:
            return False
    except Exception:
        pass
    return bool(windows_apps_dark())


def dark_palette():
    """A dark palette for Fusion, in the greys Windows uses for its own."""
    p = QPalette()
    win, base, text = QColor(45, 45, 48), QColor(30, 30, 30), QColor(220, 220, 220)
    dis = QColor(127, 127, 127)
    for role, c in ((QPalette.ColorRole.Window, win), (QPalette.ColorRole.WindowText, text),
                    (QPalette.ColorRole.Base, base), (QPalette.ColorRole.AlternateBase, win),
                    (QPalette.ColorRole.ToolTipBase, QColor(60, 60, 64)),
                    (QPalette.ColorRole.ToolTipText, text), (QPalette.ColorRole.Text, text),
                    (QPalette.ColorRole.Button, QColor(53, 53, 57)),
                    (QPalette.ColorRole.ButtonText, text),
                    (QPalette.ColorRole.BrightText, QColor(255, 85, 85)),
                    (QPalette.ColorRole.Link, QColor(110, 170, 255)),
                    (QPalette.ColorRole.Highlight, QColor(38, 95, 150)),
                    (QPalette.ColorRole.HighlightedText, QColor(255, 255, 255)),
                    (QPalette.ColorRole.PlaceholderText, QColor(140, 140, 140)),
                    (QPalette.ColorRole.Light, QColor(75, 75, 80)),
                    (QPalette.ColorRole.Midlight, QColor(62, 62, 66)),
                    (QPalette.ColorRole.Mid, QColor(85, 85, 90)),
                    (QPalette.ColorRole.Dark, QColor(25, 25, 27)),
                    (QPalette.ColorRole.Shadow, QColor(10, 10, 10))):
        p.setColor(role, c)
    for role in (QPalette.ColorRole.Text, QPalette.ColorRole.ButtonText,
                 QPalette.ColorRole.WindowText):
        p.setColor(QPalette.ColorGroup.Disabled, role, dis)
    return p


class ThemeKeeper:
    """Applies a theme to the application and remembers the native style, so
    that Auto and Light can go back to it."""

    def __init__(self, app):
        self.app = app
        st = app.style()
        self.native = (st.name() if hasattr(st, "name") else st.objectName()) or "Fusion"
        self.choice = "Auto"
        self.dark = False

    def apply(self, choice):
        if choice not in THEMES:
            choice = "Auto"
        self.choice = choice
        want = {"Dark": True, "Light": False}.get(choice)        # None: Auto
        sh = self.app.styleHints()
        if hasattr(sh, "setColorScheme"):                        # Qt 6.8 and later
            try:
                sh.setColorScheme({True: Qt.ColorScheme.Dark, False: Qt.ColorScheme.Light,
                                   None: Qt.ColorScheme.Unknown}[want])
            except Exception:
                pass
        if want is None:
            want = system_is_dark(self.app)
        # The system's own way first: its style, its palette. windowsvista -
        # Windows 10's - draws Windows' light controls whatever the palette,
        # so a dark palette under it would only make a mixed window.
        self.app.setStyle(self.native)
        self.app.setPalette(QPalette())
        got = self.app.palette().color(QPalette.ColorRole.Window).lightness() < 128
        cannot_dark = self.native.lower() in ("windowsvista", "windows")
        if got != want or (want and cannot_dark):
            # It cannot: Fusion, with the palette asked for.
            self.app.setStyle("Fusion")
            self.app.setPalette(dark_palette() if want else self.app.style().standardPalette())
        self.dark = want
        return want


def set_dark_title_bar(widget, dark):
    """The window's title bar to match, on Windows 10 (1809 on) and 11. Qt
    darkens it by itself only when the system is dark; a Dark chosen here
    needs the attribute set by hand. Cosmetic: any failure is ignored."""
    if os.name != "nt":
        return
    try:
        import ctypes
        hwnd = int(widget.winId())
        val = ctypes.c_int(1 if dark else 0)
        for attr in (20, 19):           # DWMWA_USE_IMMERSIVE_DARK_MODE, and its pre-20H1 number
            if ctypes.windll.dwmapi.DwmSetWindowAttribute(
                    hwnd, attr, ctypes.byref(val), ctypes.sizeof(val)) == 0:
                break
    except Exception:
        pass


# ------------------------------------------------------------------------------
# Firmware command registry
# ------------------------------------------------------------------------------
# Each tuning parameter maps to a firmware CLI verb. The firmware accepts the
# verb with no argument to READ (it prints the value), or with an argument to
# WRITE. The GUI uses exactly the same grammar so the two never drift apart.
#
# PID for algorithms 3-9:  KP/KI/KD/IL <algo> <value>   (read back with LP <algo>)
# LTIC three-stage PID:    ACQ  -> AQP/AQI/AQD/AQL <value>
#                          DPLL -> DPP/DPI/DPD/DPL <value>
#                          LOCK -> LKP/LKI/LKD/LKL <value>
# LTIC calibration:        LNV/LZO/LRN <value>,  LPOL -1|0|1,  LCV <value>
# LTIC thresholds:         LAT (acq ns), LIV (lock interval s)
# FA damping windows:      FAD/FAL/FA 10|100|1000
# ------------------------------------------------------------------------------

# LTIC stage PID verbs: (Kp, Ki, Kd, I_limit)
LTIC_STAGE_VERBS = {
    "ACQ":  ("AQP", "AQI", "AQD", "AQL"),
    "DPLL": ("DPP", "DPI", "DPD", "DPL"),
    "LOCK": ("LKP", "LKI", "LKD", "LKL"),
}

# LTIC calibration verbs and their sensible ranges (lo, hi, decimals)
LTIC_CAL = {
    "LNV": ("ns_per_volt (ns/V)", 0.0, 1e6, 3),
    "LZO": ("zero_offset (V)", 0.0, 3.3, 4),
    "LRN": ("range_ns (ns) — not self-learn", 0.0, 1e9, 2),
    "LCV": ("centre_v (V)", 0.0, 3.3, 3),
    "LAT": ("acq_thresh (ns)", 1.0, 5000.0, 2),
    "LIV": ("lock_interval (s)", 1.0, 3600.0, 0),
}

FA_VALUES = ["10", "100", "1000"]

# Visible span of the live plots, as (label, seconds); 0 means "everything held".
# Without a window the X axis stretches to cover the whole buffer, so after an
# hour of acquisition 3600 points are crushed into the plot width and the trace
# stops appearing to move — new samples just thicken the right-hand edge. A
# fixed span makes the plot scroll instead, which is what the eye needs to judge
# a loop that is settling.
PLOT_SPANS = [("1 min", 60), ("5 min", 300), ("15 min", 900),
              ("1 h", 3600), ("all", 0)]
PLOT_SPAN_DEFAULT = "5 min"

# Which telemetry field feeds each of the two upper plots, per algorithm family.
# The LTIC loops (10, 11) are the only ones with a phase detector, so under any
# other algorithm those two panes would sit empty for the whole session. Drift
# and the control voltage are the informative pair there: drift is what the
# self-learning feed-forward is doing, the control voltage is what the loop sets.
#
# THE CONTROL VOLTAGE IS DRAWN FROM THE PWM CODE (Vcmd = code / 65536 x DV), not
# from the ADC read-back (Vctl). The read-back carries about 1 mV of ADC noise,
# some twenty LSB of the code, while a settled loop moves the code by one or two
# LSB at a time - so a Vctl pane shows the ADC, not the loop. DV is read from the
# device at connect; the ADC value stays in the log and the live fields.
PLOT_SERIES = {
    "ltic": [("dph",    "Phase  dph (ns)",                        "#22aa44"),
             ("Vphase", "Detector Vphase (V) — ramp position",    "#2277cc")],
    "pid":  [("drift",  "Learned drift (LSB) — LRN feed-forward", "#22aa44"),
             ("Vcmd",   "Control voltage from the PWM code (V)",  "#2277cc")],
    # Algorithm 12 does not use the self-learning feed-forward, and its phase
    # comes straight from the detector rather than through a loop filter, so
    # neither pair above describes it.
    #
    # The top pane used to show `ph`, which looks like the right field and is
    # not: the firmware prints it as a whole number of nanoseconds
    # (g_last_offset is an int16 cast of the reading), so the pane was the
    # detector quantised to 1 ns and labelled "phase error". `dph` is the same
    # measurement with its decimal, which is what every other family's top pane
    # shows and what makes this one comparable with them. The ESTIMATE goes
    # over it as an overlay, exactly as on algorithm 13 - see PLOT_OVERLAY.
    "mlacc": [("dph",    "Phase  dph (ns) - measured, accumulator estimate over it", "#22aa44"),
              ("Vcmd",   "Control voltage from the PWM code (V)",  "#2277cc")],
    # Algorithm 11 shared the "ltic" pair with algorithm 10 and therefore drew
    # only the reading, although it is the one LTIC loop that maintains a
    # filtered phase of its own (s_phase_filt, printed as phase=). Same panes as
    # algorithm 10; the difference is the overlay below.
    "lars": [("dph",    "Phase  dph (ns) - measured, filtered phase over it", "#22aa44"),
             ("Vphase", "Detector Vphase (V) - ramp position",     "#2277cc")],
    # Algorithm 13 fell through to "pid" and so showed the LRN feed-forward
    # drift, a series it never emits: an empty pane labelled as if it meant
    # something. What it has instead is an ESTIMATE of the phase, which is the
    # one number the filter exists to produce. Vphase underneath it, with the
    # band guides, because the question this loop most often raises is whether
    # the detector is alive at all.
    # ...and then showed ONLY the estimate, which is the opposite mistake and a
    # more flattering one. An estimate is what the filter believes after it has
    # removed the detector's white noise: on the 03/04.09 overnight capture it
    # has sd 1.06 ns where the reading it came from has 4.4 ns. A pane showing
    # just that says the loop is holding phase four times better than it is, and
    # it cannot be compared with algorithm 11's pane, which shows a measurement.
    #
    # So the top pane shows what every other algorithm's does - dph, the reading
    # - and the estimate goes OVER it as a second trace. The gap between them is
    # the innovation, which is the one thing worth watching on this loop: while
    # they sit together the filter is tracking, and when the estimate walks away
    # from the reading it is either rejecting at the gate or believing something
    # the detector is not saying.
    "kalman": [("dph",    "Phase  dph (ns) - measured, filter estimate over it", "#22aa44"),
               ("Vphase", "Detector Vphase (V) - ramp position",    "#2277cc")],
}

# THE SECOND TRACE ON THE TOP PANE, AND THE SECOND IT BELONGS TO.
#
# field, legend name, colour, and HOW MANY SAMPLES THE FIELD LAGS THE TOP SERIES
# IN THE LOG. That last number is not a fudge: the Learn line and the BMP line
# are printed by vDisplayTask on the first wake after the pulse, and the control
# task updates the filter on the same wake. The report wins the race, so `dph`
# on a block is THIS second's reading while `ph` on the same block is the
# estimate as it stood after the PREVIOUS one.
#
# Measured, and it is not subtle. First differences of both series, settled
# window, cross-correlated against lag:
#
#            lag   0 s      +1 s
#   build 41      -0.587    +0.729
#   build 40      -0.589    +0.720   (7.5 h overnight, 10 000 samples)
#
# The peak at +1 is the alignment; the strong NEGATIVE at 0 is its companion -
# both series share the reading of second N-1 with opposite signs there, which
# is exactly what a one-sample offset produces and what makes it certain rather
# than probable. Plotting them index-aligned draws the estimate a second late
# and makes a filter that is tracking perfectly look like one that lags.
#
# EVERY LTIC LOOP THAT HAS AN ESTIMATE NOW DRAWS IT, not only algorithm 13. The
# three are the same idea arrived at three ways, and the same purple, because
# the question the trace answers is identical in each: what does the loop
# believe, against what it was told?
#
#   algo 11  phase   s_phase_filt - an exponential smoother whose constant is
#            time_const/filter_div once locked and 1 while acquiring, so the gap
#            between trace and reading widens exactly as the loop settles.
#   algo 12  est     the accumulator's own answer, last_phase normalised the way
#            the correction normalises it. This is the average of 2^level
#            readings, so on a settled loop it sits far quieter than the trace
#            underneath it - which is the whole claim of the algorithm, drawn.
#   algo 13  ph      the Kalman state x0.
#
# Algorithm 10 has NO overlay and that is not an omission. The three-stage loop
# works on the raw reading and keeps no filtered phase anywhere - its smoothing
# lives in the PID integrator, which is a control state and not an estimate of
# anything. Drawing the integrator here would be inventing an estimator the
# algorithm does not have, so its pane stays a single honest trace.
#
# THE LAG IS 1 FOR ALL THREE, and for algorithms 11 and 12 that is by
# STRUCTURE rather than by measurement: all three fields are written by the
# control task and printed on the Learn line by vDisplayTask in the same wake,
# racing the same way, while `dph` on the same block is read live. The
# cross-correlation that established it for algorithm 13 (below) has not been
# repeated on a capture of 11 or 12 - a few minutes of RH telemetry under each
# would settle it, and if either turns out to be 0 the fix is this number.
PLOT_OVERLAY = {
    "lars":   ("phase", "Filtered phase (algo 11)",   "#b96ccc", 1),
    "mlacc":  ("est",   "Accumulator estimate",       "#b96ccc", 1),
    "kalman": ("ph",    "Kalman estimate",            "#b96ccc", 1),
}

# Algorithm 11 (LTIC-Lars) parameters: verb -> (label, lo, hi, decimals).
# These share the LTIC tab, shown when algorithm 11 is active. Saved by ES LTIC
# alongside the algo-10 block. gain is board-specific (see firmware note).
# Every label carries its unit, or says plainly that the value has none. Half
# of them used to leave it to the reader, and "LTO — tic_offset ADC" beside
# "LZO — zero_offset V" is how the same physical point ended up held in two
# units that disagreed by 37 ns. LTO and LTR are VOLTS now (the firmware still
# stores ADC counts; only the face changed).
LARS_PARAMS = {
    "LG":  ("gain (LSB/ns)",   0.0, 10000.0, 3),
    "LD":  ("damping (ratio)", 0.0, 1000.0,  3),
    "LTC": ("time_const (s)",  1.0, 600.0,   0),
    "LFD": ("filter_div (x)",  1.0, 100.0,   0),
    "LTO": ("tic_offset (V)",  0.0, 3.3,     4),
    "LPL": ("lock_ns_lim (ns)",1.0, 10000.0, 0),
    "LPF": ("lock_factor (x)", 1.0, 100.0,   0),
    "LTK": ("temp_coeff (LSB/ADC step)", -32000.0, 32000.0, 0),
    "LTR": ("temp_ref (V)",    0.0, 3.3,     4),
}

# Firmware prints each algo 11 parameter as "<field>=<value>" when queried with
# no argument. Map that field name back to the verb so the readback lands in the
# right spinbox. Field names match the firmware's cli_puts() strings.
LARS_FIELD_NAMES = {
    "LG":  "gain",
    "LD":  "damping",
    "LTC": "time_const_s",
    "LFD": "filter_div",
    "LTO": "tic_offset",
    "LPL": "lock_ns_lim",
    "LPF": "lock_factor",
    "LTK": "temp_coeff",
    "LTR": "temp_ref",
}

# Algorithm 12 (multi-level accumulator, after Alan Cashin) parameters:
# verb -> (label, lo, hi, decimals). The per-level limit table (MLP/MLS) is
# 22 values and is edited via CLI (ML lists it); only the scalar tuning is
# exposed as spinboxes here. Saved by ES ALGO. gain is board-specific.
MLACC_PARAMS = {
    "MG":  ("gain (LSB/ns)", 0.0, 10000.0, 3),
    "MR":  ("run level",     0.0,    10.0, 0),
    # Limit source and its one parameter. Kept beside the gain in the GUI but
    # deliberately separate from it in the firmware: the gain is a property of
    # the oscillator (LSB per ns, so it changes with Vctl sensitivity) and the
    # limits are a property of the phase noise the board sees.
    "MF":  ("limits 0-3",    0.0,     3.0, 0),
    "MFT": ("target s",      0.0, 65535.0, 0),
}

# Per-level phase limits, in nanoseconds. Eleven levels spanning 2 s to 2048 s;
# only one was ever derived — 125 ns at 128 s, from the original 10 MHz +/-0.01 Hz
# specification — and Alan describes the rest as arbitrary. They are exposed for
# editing because they are the thing most likely to need changing per oscillator.
MLACC_LEVEL_SECS = [2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048]

# The LTIC family on one tab (build 72): the algorithm picked at the top, its
# page below, as the PID tab picks among 3-9. Picking a page sends nothing;
# Make active is LA.
LTIC_FAMILY = ((10, "LTIC 3-stage"), (11, "LTIC-Lars"), (12, "LTIC-MLA-Alan"),
               (13, "LTIC-Kalman"))

# Algorithms 3-9 on the PID tab (build 72): the name the firmware gives each on
# its Learn line, a few words from the manual's table (4.0, 4.2), and the
# settings it takes. 8 runs on 6's and 7's gains and 9 on fixed weights, so
# theirs are the integrator clamp and their own extras.
PID_FAMILY = (
    (3, "FLL-PID-man", "PID on the 100 s frequency average: a frequency-locked "
        "loop, tuned by hand.", ("KP", "KI", "KD", "IL")),
    (4, "PLL-PI-man", "PI on the phase, on a 10 s cycle: a phase-locked loop, "
        "tuned by hand.", ("KP", "KI", "KD", "IL")),
    (5, "PLL-PID-man", "As 4, with a tuning slot of its own.",
        ("KP", "KI", "KD", "IL")),
    (6, "FLL-PID-gen", "A frequency-locked PID with genetically derived tuning. "
        "Algorithm 8 takes its gains as its FLL half.", ("KP", "KI", "KD", "IL")),
    (7, "PLL-PID-gen", "The old workhorse PLL. Its Kp also keeps what CT measured, "
        "and algorithm 8 takes its gains as its PLL half.", ("KP", "KI", "KD", "IL")),
    (8, "hybrid-FLL-PLL", "A sigmoid blend of 6 (FLL) and 7 (PLL) by the size of "
        "the error: BC is the error at which the two are mixed half and half, BS how "
        "wide the change-over is. Its gains are 6's and 7's - set them there.",
        ("IL", "BC", "BS")),
    (9, "NN-MLP", "A small neural network with fixed weights, plus learned "
        "temperature steering in holdover. NS caps the step it may take.",
        ("IL", "NS")),
)
# The settings: verb -> (label, what it is, low, high, decimals, step, box key).
# The box keys of the four gains are the names LP prints them under.
PID_PARAMS = {
    "KP": ("Kp", "proportional gain", 0.0, 100000.0, 4, 0.1, "Kp"),
    "KI": ("Ki", "integral gain", 0.0, 100000.0, 6, 0.001, "Ki"),
    "KD": ("Kd", "derivative gain", 0.0, 100000.0, 3, 0.1, "Kd"),
    "IL": ("I-limit", "integrator clamp", 0.0, 100000.0, 1, 100.0, "IL"),
    "BC": ("BC", "blend crossover, Hz", 0.0001, 0.9999, 4, 0.001, "BC"),
    "BS": ("BS", "blend scale, Hz", 0.0001, 0.9999, 4, 0.001, "BS"),
    "NS": ("NS", "largest step, LSB", 1.0, 10000.0, 1, 1.0, "NS"),
}
# Every algorithm's name, for "the board runs ..." on both tabs.
ALGO_NAMES = dict([(0, "primitive"), (1, "forced-drift"), (2, "random-walk")]
                  + [(n, name) for n, name, _d, _p in PID_FAMILY] + list(LTIC_FAMILY))

# Algorithm 13's settings, which build 72 gives a page: verb, label, low, high,
# decimals, step, unit, what 0 means (the filter's own), tooltip. KQ is typed,
# not spun: its values run down to 1e-9. The board saves each as it is set, in
# its own flash record - no ES.
KALMAN_PARAMS = (
    ("KR", "Measurement noise R", 0.0, 1000.0, 3, 0.1, "ns", "measured",
     "KR - 0 = measured from the detector's own first differences (the\n"
     "default, and what you want). Set it only to pin the filter for an\n"
     "experiment."),
    ("KQ", "Process noise Q", 0.0, 1.0, 0, 0.0, "(ns/s)²/s", "adapted",
     "KQ - 0 = adapted from the innovations (the default). Typed, e.g. 2.5e-7."),
    ("KT", "Estimator horizon", 10.0, 10000.0, 0, 10.0, "s", "",
     "KT - how long the filter trusts its model of the oscillator; 100 s is\n"
     "the default. Longer suits a quiet oscillator, not one that walks: judge\n"
     "it by ADEV, a run at each value. A cold start acquires at 100 s whatever\n"
     "KT says."),
    ("KC", "Controller horizon", 0.0, 10000.0, 0, 5.0, "s", "auto (KT/3)",
     "KC - how fast the estimated phase is nulled: 10..10000 s, or 0 = auto,\n"
     "KT/3. Below ~15 s the phase gains little and the DAC moves much more."),
    ("KF", "Disturbance horizon", 0.0, 250.0, 0, 1.0, "s", "off",
     "KF - the horizon while a disturbance lasts: 10..250 s (16 by default),\n"
     "or 0 = off. From the moment the phase is plainly out until it has been\n"
     "home for two minutes."),
)

# Firmware prints each algo 12 scalar as "<field>=<value>" when queried with
# no argument. Map that field name back to the verb so the readback lands in
# the right spinbox. Field names match the firmware's cli_puts() strings.
# Prefixed, because algorithm 11 answers LG with "gain=" too. Without the prefix
# the Lars absorber — which runs first — swallowed the reply to MG and returned,
# so the algo-12 boxes never filled and neither did anything after them in the
# same pass. Two commands answering to the same field name is a trap worth
# avoiding rather than ordering around.
# ------------------------------------------------------------------------------
# Position redaction for saved logs.
#
# A telemetry log is the thing you end up posting on a forum or mailing to
# whoever offered to measure your board, and every second of it carries the
# receiver's fix to six decimal places — about ten centimetres. Redacting after
# the fact works but depends on remembering, and the one time it is forgotten is
# the time the file is already sent. Doing it at the moment of writing means
# there is nothing to remember.
#
# Two formats carry a position, both from gpsdo_tasks.cpp:
#   human report   "Lat: dd.dddddd Lon: dd.dddddd Alt: ddd.dm Sat:10 HDOP:TIME"
#   rotating line  "La dd.ddddd" / "Lo dd.ddddd"   (compact displays / RD mode)
#
# Altitude goes too. On its own it is weak, but combined with a timezone and a
# forum post it is not nothing, and nobody reading a phase log needs it.
# Everything after the coordinates — satellite count, HDOP, the TIME flag — is
# kept, because that is diagnostic and says nothing about where you are.
#
# The substitution keeps the field WIDTH so anything that parses by column still
# lines up, and it is visibly a redaction rather than a plausible wrong number:
# a log that quietly claims the wrong position is worse than one that says it
# was scrubbed.
#
# NOT ONLY WHERE A LINE STARTS (build 67). The serial stream drops bytes now
# and then - in the first minute of a capture especially - and a position line
# that has lost its first few characters or its newline no longer starts with
# "Lat:". A capture on 07.10 kept two such lines whole: one beginning at the
# middle of the latitude ("d.dddddd Lon: ..."), one at "at: " with the next
# "Up:" line run into its HDOP. Both carried the full fix. So after the exact
# forms above, every line also loses: the number after any "Lat:" or "Lon:"
# label, whatever its precision and even with its integer digits gone (a line
# can end in the middle of one, and below 10 degrees one lost byte takes the
# only integer digit); the number standing just before " Lon:" (a latitude
# whose label was lost) and the one just before " Alt:" (the same for the
# longitude); the number after "Alt:", and the short forms anywhere on the
# line - a label run straight onto the digits of the line before included;
# and, on any line that carries one of the report's own words (Lat, Lon, Alt,
# HDOP, Sat:), every number shaped like a coordinate - four to seven decimals,
# integer digits or not - even with both labels gone. Nothing else in the
# telemetry prints that next to those words, so a whole log loses nothing else
# (tools/redact_test.py checks both halves of that).
_RX_POS_HUMAN = re.compile(
    r"^(Lat:\s*)-?\d+\.\d+(\s+Lon:\s*)-?\d+\.\d+(\s+Alt:\s*)-?\d+\.?\d*(m\b)")
_RX_POS_SHORT = re.compile(r"^(La|Lo)\s*-?\d+\.\d+\s*$")
_RX_POS_ALT   = re.compile(r"^(Al)\s*-?\d+\.?\d*(m\b)")
_RX_FR_NUM    = r"-?(?:\d+\.?\d*|\.\d+)"     # a number, integer digits or not
_RX_FR_LABEL  = re.compile(r"((?<![A-Za-z])(?:Lat|Lon)\s*:\s*)(" + _RX_FR_NUM + r")")
_RX_FR_BEFORE = re.compile(r"(?<![\d.])(" + _RX_FR_NUM + r")(\s+Lon\s*:)")
_RX_FR_ALT    = re.compile(r"((?<![A-Za-z])Alt\s*:\s*)(" + _RX_FR_NUM + r")")
_RX_FR_BALT   = re.compile(r"(?<!\d)(-?\d*\.?\d{3,})(\s+Alt\s*:)")
_RX_FR_SHORT  = re.compile(r"((?<![A-Za-z])(?:La|Lo)\s*)(-?\d*\.\d{4,})")
_RX_FR_ALSH   = re.compile(r"((?<![A-Za-z])Al\s*)(-?\d+(?:\.\d*)?)(m\b)")
_RX_FR_WORDS  = re.compile(r"Lat|Lon|Alt|HDOP|Sat:")
_RX_FR_COORD  = re.compile(r"(?<!\d)-?\d{0,3}\.\d{4,7}(?![\d.])")


def _dashes(s):
    return re.sub(r"\d", "-", s)


def redact_position(line):
    """Return the line with any GPS coordinates replaced by placeholders."""
    m = _RX_POS_HUMAN.match(line)
    if m:
        line = _RX_POS_HUMAN.sub(
            lambda k: f"{k.group(1)}--.------{k.group(2)}--.------{k.group(3)}---{k.group(4)}",
            line)
    elif _RX_POS_SHORT.match(line):
        return _RX_POS_SHORT.sub(lambda k: f"{k.group(1)} --.-----", line)
    elif _RX_POS_ALT.match(line):
        return _RX_POS_ALT.sub(lambda k: f"{k.group(1)} ---{k.group(2)}", line)
    # The fragments (build 67) - see above. A line the exact forms already
    # scrubbed has no digits left in those fields, so this changes nothing there.
    line = _RX_FR_LABEL.sub(lambda k: k.group(1) + _dashes(k.group(2)), line)
    line = _RX_FR_BEFORE.sub(lambda k: _dashes(k.group(1)) + k.group(2), line)
    line = _RX_FR_ALT.sub(lambda k: k.group(1) + _dashes(k.group(2)), line)
    line = _RX_FR_SHORT.sub(lambda k: k.group(1) + _dashes(k.group(2)), line)
    line = _RX_FR_ALSH.sub(lambda k: k.group(1) + _dashes(k.group(2)) + k.group(3), line)
    line = _RX_FR_BALT.sub(lambda k: _dashes(k.group(1)) + k.group(2), line)
    if _RX_FR_WORDS.search(line):
        line = _RX_FR_COORD.sub(lambda k: _dashes(k.group(0)), line)
    return line


MLACC_FIELD_NAMES = {
    "MG":  "m_gain",
    "MR":  "m_run_level",
    "MF":  "m_thr_src",
    "MFT": "m_thr_tgt",
}


# ------------------------------------------------------------------------------
# Telemetry parser
# ------------------------------------------------------------------------------
class RingBuffer:
    """Fixed-capacity buffer of doubles, stored in one array('d').

    A deque of Python floats costs about 32 bytes a sample once the object
    header and the pointer are counted. That was invisible at 30 h and 17
    fields; at a week it measures 406 MB, which is enough to matter on a laptop
    and simply will not fit a 32-bit interpreter. An array('d') holds the same
    numbers in 8 bytes each - 82 MB for the same seventeen week-long series.

    The second reason is speed, and it is the one the operator would actually
    have noticed. refresh_plots ran `list(deque)` on three series every second
    and scanned the whole time buffer linearly to find the visible window. At
    108 000 samples that is tolerable; at 604 800 it is roughly 2.4 million
    Python object touches a second, once a second, forever. Here `tail` slices
    the array in C and `count_since` is a binary search, because the timestamps
    are sorted by construction.

    Only what this tool needs is implemented: append, pad, len, total, logical
    indexing, tail and clear. It is not a general deque replacement.

    `total` counts every sample ever appended, which len() does not: len()
    stops at maxlen. Up to build 72 the plot code compared lengths to tell
    whether a series already had the current second, and a week into a
    session both lengths stopped at MAXPTS - from then on every new sample
    looked like one already held, and the plots froze. It compares totals now.
    """

    __slots__ = ("maxlen", "_a", "_start", "total")

    def __init__(self, maxlen):
        self.maxlen = int(maxlen)
        self._a = array("d")
        self._start = 0        # logical index 0 sits here once the ring is full
        self.total = 0         # samples ever appended; len() stops at maxlen

    def append(self, v):
        self.total += 1
        if len(self._a) < self.maxlen:
            self._a.append(float(v))
        else:
            self._a[self._start] = float(v)
            self._start = (self._start + 1) % self.maxlen

    def pad(self, count, v):
        """Append v count times. Past one ring's worth the rest would only
        overwrite it again, so that much is written and the rest counted."""
        count = int(count)
        for _ in range(min(count, self.maxlen)):
            self.append(v)
        if count > self.maxlen:
            self.total += count - self.maxlen

    def clear(self):
        self._a = array("d")
        self._start = 0
        self.total = 0

    def __len__(self):
        return len(self._a)

    def __bool__(self):
        return len(self._a) > 0

    def __getitem__(self, i):
        """Logical index: 0 is the oldest sample held, -1 the newest."""
        n = len(self._a)
        if n == 0:
            raise IndexError("empty")
        if i < 0:
            i += n
        if not (0 <= i < n):
            raise IndexError(i)
        return self._a[(self._start + i) % n] if self._start else self._a[i]

    def tail(self, n):
        """The n newest samples as a list, oldest first."""
        L = len(self._a)
        n = max(0, min(int(n), L))
        if n == 0:
            return []
        if self._start == 0:                       # not wrapped: one slice
            return self._a[L - n:].tolist()
        end = self._start                          # one past the newest
        first = end - n
        if first >= 0:
            return self._a[first:end].tolist()
        return self._a[L + first:].tolist() + self._a[:end].tolist()

    def count_since(self, value):
        """How many of the newest samples are >= value.

        Only meaningful on a non-decreasing series - which the time buffer is,
        by construction. Binary search over the LOGICAL order, so it costs the
        same whether the ring has wrapped or not.
        """
        n = len(self._a)
        if n == 0:
            return 0
        if self._start == 0:
            return n - bisect_left(self._a, value)
        lo, hi = 0, n
        while lo < hi:
            mid = (lo + hi) // 2
            if self[mid] < value:
                lo = mid + 1
            else:
                hi = mid
        return n - lo


# CSV columns, in the order they are written. This is not "everything the
# firmware prints" - it is what every analysis of these logs has actually
# needed, which is a shorter list. Vctl is left out because it is PWM through an
# RC network and PWM is the exact number; the humidity and the INA's volts are
# left out because across every capture so far they have never moved enough to
# explain anything. The pressure and the temperatures and current that the
# holdover model can learn from are in since build 72, at the end. Position is
# not here at all, so a CSV is redacted by construction whatever the checkbox
# says.
CSV_COLUMNS = [
    # USE utc AS THE TIME AXIS, not up_s. Measured over 75 055 telemetry
    # blocks: UTC advanced by exactly one second 75 054 times out of 75 054,
    # while the firmware's uptime counter repeated or skipped a second 118
    # times (0.16%). The two are printed on the same line by the same task, so
    # this is the uptime accumulator drifting against the PPS, not a capture
    # artefact. Both columns are written as received; neither is repaired here,
    # because a logger that quietly fixes its input is a logger you cannot use
    # to find this kind of thing.
    "utc",        # ISO-8601 as the receiver reported it, not the host clock
    "up_s",       # firmware uptime, seconds - see above
    "algo",
    "state",      # ACQ/DPLL/LOCK for algo 10, the trend word otherwise
    "dph_ns",     # detector phase, sawtooth-corrected
    "cpu_pct",    # CPU load [%], from the idle-task counter
    "qerr_ns",    # UBX-TIM-TP sawtooth for this second
    "vphase_v",   # raw ramp voltage: the only field that shows a railed detector
    "pwm",
    "f10", "f100",
    "ph_ns", "level", "corr", "sig_ns", "zc",   # algorithm 12 diagnostics
    "est_ns",     # algorithm 12's phase ESTIMATE (ns); ph_ns is the reading
    "bmp_c",      # board sensor, nearest the OCXO
    "sat", "hdop",
    # THE HOLDOVER MODEL'S INPUTS (build 72): the BMP280's pressure, which it
    # always uses, and the three sensors HM X can take instead of the BMP280's
    # temperature. Dan Wiering logged in RD to keep them (19.11), and the
    # tuner cannot plot RD. Appended, so every column before keeps its place.
    # A sensor that is not fitted prints zeros - the firmware never writes its
    # values - so a reading that is all zeros goes in as an empty cell, and
    # bmp_c with it.
    "bmp_hpa",    # BMP280 pressure as printed (with your PO offset)
    "aht_c",      # AHT10/AHT20 temperature
    "ina_ma",     # INA219 current: on most boards the OCXO's supply, so the oven's heat loss
    "lm75_c",     # LM75-family thermometer, printed only where one answers
]


def _not_fitted(*found):
    """True when every number a sensor printed is zero.

    A sensor that did not answer at boot is printed all the same, from values
    the firmware never writes: BMP:0.0C 0.0hPa, AHT:0.0C 0.0%rH, INA:0.00V
    0mA. No working sensor reads all zeros - no air is at 0.0 hPa or 0.0 %rH
    - so that is "not fitted", and the cell stays empty. Takes regex matches;
    None ones are skipped, so with nothing matched it says False and the
    caller writes nothing anyway. Anything that is not a number is not a
    zero either: the cell is written as printed, and the line handler, which
    this runs inside, never sees an exception from it."""
    try:
        vals = [float(v) for m in found if m for v in m.groups()]
    except ValueError:
        return False
    return bool(vals) and all(v == 0.0 for v in vals)


# THE TAB-DELIMITED REPORT (RD). One line a second with its fields between
# tabs: line number, date and time, uptime, counts, frequency averages, then
# satellites, HDOP, PWM and the sensors. Neither the plots nor the CSV read it:
# both are fed by the human-readable report (RH). The firmware switches with RD
# and RH, at run time and unsaved, so a board in RD looks connected - a line
# every second - and draws nothing. Recognised here only so the tuner can say
# so (Dan Wiering, 19.11: empty plots, no word why).
_RD_WHEN = re.compile(r"\d{1,2}/\d{1,2}/\d{4} \d{1,2}:\d{2}:\d{2}$")


def is_tab_report(line):
    """True for one line of the firmware's tab-delimited report."""
    f = line.rstrip("\r\n").split("\t")
    return len(f) >= 20 and f[0].strip().isdigit() and bool(_RD_WHEN.match(f[1].strip()))


class CsvRowBuilder:
    """Turns the firmware's multi-line telemetry block into one CSV row.

    The block is six lines per second, but its ORDER is not fixed: the sensor
    line is printed by a different task from the loop line, so a capture from
    20.08 has BMP last and one from 21.08 has it first. Anything that keyed off
    "the block starts with X" would silently mis-assign a field the first time
    the task scheduling shifted.

    So there is no assumed order. Each line type contributes a disjoint set of
    keys, and a row is closed the moment a line tries to write a key that is
    already set - which can only mean the next second has begun. Lines that
    carry no telemetry (banners, CLI replies) contribute nothing and cannot
    close a row.
    """

    def __init__(self):
        self.row = {}

    # -- per-line extraction, one method's worth of regexes ------------------
    @staticmethod
    def _parse(line):
        got = {}
        m = re.search(r"Up:\s*(\d+)d\s*(\d+):(\d+):(\d+)", line)
        if m:
            d, h, mi, sec = (int(x) for x in m.groups())
            got["up_s"] = d * 86400 + h * 3600 + mi * 60 + sec
            u = re.search(r"UTC:\s*(\d+)/(\d+)/(\d+)\s+(\d+):(\d+):(\d+)", line)
            if u:
                dd, mm, yy, hh, mn, ss = (int(x) for x in u.groups())
                got["utc"] = "%04d-%02d-%02dT%02d:%02d:%02dZ" % (yy, mm, dd, hh, mn, ss)
            return got
        if line.startswith("Lat:"):
            m = re.search(r"Sat:\s*(\d+)", line)
            if m: got["sat"] = int(m.group(1))
            # HDOP is not always a number: a LEA-T that has finished survey-in
            # prints HDOP:TIME, and that is the more useful of the two facts —
            # it is the mode in which the 1PPS is worth trusting. Written
            # through as the firmware said it, so a reader gets the flag rather
            # than a blank; parse this column with errors="coerce".
            m = re.search(r"HDOP:\s*(\S+)", line)
            if m: got["hdop"] = m.group(1)
            return got
        if line.startswith("Freq:"):
            m = re.search(r"\b10s:\s*([\d.]+)", line)
            if m: got["f10"] = m.group(1)
            m = re.search(r"\b100s:\s*([\d.]+)", line)
            if m: got["f100"] = m.group(1)
            return got
        if line.startswith("PWM:"):
            m = re.search(r"PWM:\s*(\d+)", line)
            if m: got["pwm"] = m.group(1)
            # The trend word sits at the end of this line. "___" means the loop
            # has nothing to say, and an empty cell says that better.
            m = re.search(r"V\s+(\S+)\s*$", line)
            if m and m.group(1) != "___":
                got["_trend"] = m.group(1)
            return got
        if line.startswith("Learn:"):
            m = re.search(r"algo=(\d+)", line)
            if m: got["algo"] = m.group(1)
            m = re.search(r"state=(\w+)", line)
            if m: got["_state"] = m.group(1)
            for key, pat in (("qerr_ns", r"qErr=(-?[\d.]+)ns"),
                             ("ph_ns",   r"\bph=(-?[\d.]+)ns"),
                             ("level",   r"\blevel=(\d+)"),
                             ("corr",    r"\bcorr=(\d+)"),
                             ("sig_ns",  r"\bsig=([\d.]+)ns"),
                             ("est_ns",  r"\best=(-?[\d.]+)ns"),
                             ("zc",      r"\bzc=(\d+)")):
                m = re.search(pat, line)
                if m: got[key] = m.group(1)
            # A Learn line with qErr=(wait) still marks a second; keep the key
            # so the row closes on the next one.
            if "algo" in got or "_state" in got:
                got.setdefault("_learn", "1")
            return got
        if line.startswith("BMP:"):
            t = re.search(r"BMP:\s*(-?[\d.]+)C", line)
            p = re.search(r"(-?[\d.]+)hPa", line)
            if not _not_fitted(t, p):
                if t: got["bmp_c"] = t.group(1)
                if p: got["bmp_hpa"] = p.group(1)
            m = re.search(r"AHT:\s*(-?[\d.]+)C\s+(-?[\d.]+)%rH", line)
            if m and not _not_fitted(m):
                got["aht_c"] = m.group(1)
            m = re.search(r"INA:\s*(-?[\d.]+)V\s+(-?[\d.]+)mA", line)
            if m and not _not_fitted(m):
                got["ina_ma"] = m.group(2)
            # "LM75:---" once it has stopped answering: no digits, no cell.
            m = re.search(r"LM75:\s*(-?[\d.]+)C", line)
            if m: got["lm75_c"] = m.group(1)
            m = re.search(r"Vphase:\s*([\d.]+)V", line)
            if m: got["vphase_v"] = m.group(1)
            m = re.search(r"dph:\s*(-?[\d.]+)ns", line)
            if m: got["dph_ns"] = m.group(1)
            m = re.search(r"CPU:\s*(\d+)%", line)
            if m: got["cpu_pct"] = m.group(1)
            return got
        return got

    def feed(self, line):
        """Consume one telemetry line; return a finished row, or None."""
        got = self._parse(line)
        if not got:
            return None
        out = None
        if any(k in self.row for k in got):
            out = self.flush()
        self.row.update(got)
        return out

    def flush(self):
        """Close the row in hand. Returns a list of strings, or None if empty."""
        r = self.row
        self.row = {}
        if not r:
            return None
        # The state column has two possible sources and they do not overlap:
        # algorithm 10 names its stage on the Learn line, everything else only
        # has the trend word on the PWM line.
        state = r.get("_state") or r.get("_trend") or ""
        r["state"] = state
        return [str(r.get(c, "")) for c in CSV_COLUMNS]


class TelemetryParser:
    """Pulls numeric fields out of the firmware's serial lines.

    Field extraction is deliberately case-insensitive and tolerant of the
    firmware's spacing, matching the same approach lucido's logger used so that
    a rename like dPh->dph never breaks a plot. It also parses the LL and LP
    read-backs so the tuning panels can show the firmware's current values.
    """

    # Live telemetry fields -> label used on plots / spin boxes
    LIVE_FIELDS = ["CPU", "Vphase", "Vctl", "Vcmd", "dph", "qErr", "PWM", "drift", "damp",
                   "scale", "phase",
                   # Algorithm 12: the phase it accumulates (ns), which level
                   # last acted, and the cumulative correction count.
                   # All three come from the Learn line.
                   "ph", "level", "corr", "arm", "sig", "zc",
                   # Algorithm 12's phase ESTIMATE (ns) - what the accumulator
                   # believes, as against "ph" above, which is the reading.
                   "est"]

    def extract(self, line, name):
        """Return the first number following `name` on the line, or None.
        The leading \\b prevents a short field name from matching inside a longer
        one — e.g. 'phase' (algo 11) must not match the 'phase' inside 'Vphase'."""
        pattern = r"\b" + re.escape(name) + r"\s*[:=]?\s*([-+]?\d+(?:\.\d+)?)"
        m = re.search(pattern, line, re.IGNORECASE)
        return float(m.group(1)) if m else None

    # What each trend word means, shown beside the label so the reader does not
    # have to know the firmware. Not a filter — see parse_state: a word missing
    # from this table is displayed without a hint, never dropped.
    STATE_HINT = {
        # LTIC loops (algorithms 10 and 11)
        "ACQ":      "acquiring",
        "DPLL":     "phase tracking (algo 10)",
        "PLL":      "phase tracking (algo 11)",
        "LOCK":     "locked",
        # algorithm 12 holds in several distinct ways and saying which one
        # matters when nothing is moving
        "WAIT":     "waiting for frequency data",
        "SYNC":     "settling after the divider armed",
        "FLL":      "detector railed - frequency pull-in",
        "NOPH":     "holding - detector not reading",
        "NoPL":     "holding - set LPOL first",
        "NoCT":     "holding - run CT first",
        "CORR":     "correction applied",
        "ZC":       "zero-crossing cancellation",
        "STAL":     "phase not answering - divider re-armed",
        # algorithm 13 (Kalman)
        "KAL":      "filter tracking",
        "ARM":      "detector not following - divider re-armed",
        "REJ":      "reading rejected by the innovation gate",
        "HOLD":     "holdover - steering from the model",
        # firmware build 66 on: the detector published its last reading again
        "KEPT":     "reading repeated - the filter skips this second",
        # any loop, firmware build 65 on: the code went from one end of the
        # DAC to the other with no lock between (the console says LOOP:)
        "RAILS":    "rail to rail with no lock - diverging, see the LOOP: line",
        # firmware build 72 on: TEST ON - the loop off, the DAC by hand
        "TEST":     "test mode - the loop is off, TEST OFF ends it",
        # algorithms 0-9
        "hit":      "on target",
        "HYB":      "hybrid FLL+PLL blend",
        "f+":       "frequency high - stepping down",
        "f-":       "frequency low - stepping up",
        "c+":       "coarse step up",
        "c-":       "coarse step down",
        "p+":       "phase step up",
        "p-":       "phase step down",
        "uf+":      "micro step up",
        "uf-":      "micro step down",
        "vf+":      "very fine step up",
        "vf-":      "very fine step down",
        # not a loop state at all
        "HOLDOVER": "no GPS - free running",
    }

    def parse_state(self, line):
        """Loop state from the PWM/Vctl telemetry line, e.g. '... LOCK'.

        READ THE FIELD, DO NOT SEARCH FOR A VOCABULARY. This used to scan the
        whole line for a list of known words, and the list could not keep up:
        the firmware emits SYNC, FLL, ZC, HYB, NoPL, hit and ten direction words
        like 'uf+' that were never in it, so on those seconds parse_state
        returned None and the label went on showing whatever it had last
        recognised. Under algorithm 12 that meant the panel read LOCK through
        every CORR and ZC second — a stale state that looks like information,
        which is exactly the failure the previous version of this docstring
        claimed to have fixed for a different set of words.

        Worse, the search was not anchored, so any of those words appearing
        anywhere in any line could set the state.

        The trend is a FIELD: it is the last token of the PWM line, and in
        holdover the firmware replaces it with [HOLDOVER] outright. Taking it
        by position means a word the firmware invents tomorrow is displayed
        verbatim instead of being silently dropped, and nothing else on the wire
        can be mistaken for it. Returns None for any other line, so the caller
        keeps the last value exactly as before.
        """
        if not line.startswith("PWM:"):
            return None
        if "[HOLDOVER]" in line:
            return "HOLDOVER"
        m = re.search(r"V\s+(\S+)\s*$", line)
        if not m:
            return None
        st = m.group(1)
        # "___" is the firmware saying it has nothing to report; an empty label
        # says that better than three underscores do.
        return "" if st.startswith("_") else st

    def parse_freq(self, line):
        """Best available frequency estimate from a 'Freq:' line."""
        m = re.search(r"1ks:\s*([\d.]+)", line)
        if m:
            return float(m.group(1))
        m = re.search(r"100s:\s*([\d.]+)", line)
        if m:
            return float(m.group(1))
        m = re.search(r"Freq:\s*([\d.]+)", line)
        return float(m.group(1)) if m else None

    def parse_ll(self, text):
        """Parse an LL read-back block into {stage: {Kp,Ki,Kd,IL}, cal:{...}}.

        From build 72 each stage is one line: "ACQ:  Kp=.. Ki=.. Kd=.. IL=..".
        Up to build 71 the firmware ended a line after every number, so the
        stage label came with its Kp alone and Ki, Kd, IL followed on lines of
        their own. Both are read: the rest of the stage line first, then the
        lines after it until IL has been seen. The cal fields (LNV/LZO/LRN/...)
        are picked up wherever they land.
        """
        out = {"ACQ": {}, "DPLL": {}, "LOCK": {}, "cal": {}}
        current = None
        for raw in text.splitlines():
            line = raw.strip()
            # a stage line names the stage and carries its Kp
            m = re.match(r"(ACQ|DPLL|LOCK):\s*Kp=([-+]?[\d.]+)(.*)", line, re.IGNORECASE)
            if m:
                current = m.group(1).upper()
                out[current]["Kp"] = float(m.group(2))
                for k in ("Ki", "Kd", "IL"):          # the same line (build 72 on)
                    mm = re.search(r"(?<![A-Za-z])" + k + r"=([-+]?[\d.]+)",
                                   m.group(3), re.IGNORECASE)
                    if mm:
                        out[current][k] = float(mm.group(1))
                if "IL" in out[current]:
                    current = None
                continue
            # Ki/Kd/IL on their own lines belong to the current stage
            if current:
                m = re.match(r"(Ki|Kd|IL)=([-+]?[\d.]+)", line, re.IGNORECASE)
                if m:
                    out[current][m.group(1)] = float(m.group(2))
                    if m.group(1).upper() == "IL":
                        current = None   # IL is the last field of a stage
                    continue
            # cal / threshold / polarity fields, wherever they appear
            for key, rx in (("LNV", r"LNV=([-+]?[\d.]+)"),
                            ("LZO", r"LZO=([-+]?[\d.]+)"),
                            ("LRN", r"LRN=([-+]?[\d.]+)"),
                            ("LAT", r"LAT=([-+]?[\d.]+)"),
                            ("LIV", r"LIV=([-+]?\d+)"),
                            ("LPOL", r"LPOL=([-+]?\d+)"),
                            ("LCV", r"LCV=([-+]?[\d.]+)")):
                m = re.search(rx, line, re.IGNORECASE)
                if m:
                    out["cal"][key] = float(m.group(1))
        return out

    def parse_lp(self, text):
        """Parse an 'Algo N Kp=..' block; Ki/Kd/IL may be on following lines."""
        m = re.search(r"Algo\s+(\d+)\s+Kp=([-+]?[\d.]+)", text, re.IGNORECASE)
        if not m:
            return None, None
        algo = int(m.group(1))
        vals = {"Kp": float(m.group(2))}
        for k in ("Ki", "Kd", "IL"):
            mm = re.search(k + r"=([-+]?[\d.]+)", text, re.IGNORECASE)
            if mm:
                vals[k] = float(mm.group(1))
        return algo, vals

    def parse_fa(self, text):
        """Parse 'FA windows: DPLL=100s LOCK=100s'."""
        m = re.search(r"DPLL=(\d+)s?\s+LOCK=(\d+)", text, re.IGNORECASE)
        if m:
            return int(m.group(1)), int(m.group(2))
        return None, None


# ------------------------------------------------------------------------------
# Tabs in rows (build 72)
# ------------------------------------------------------------------------------
# The control pane is the narrow two fifths of the window, and a QTabWidget
# keeps its tabs on one line: past the pane's width they scroll sideways behind
# two small arrows, and with the GNSS tab there were eight of them. Here they
# wrap onto as many rows as the width needs, as in a Windows dialog with many
# pages, each row stretched to the full width. Unlike Windows the rows keep
# their places when a tab is chosen - Windows moves the chosen row down to the
# page, and the tab the mouse was going for moves away under it. The page
# itself is a QStackedWidget; TabRows answers the few QTabWidget calls the
# tuner makes, and Ctrl+Tab / Ctrl+Shift+Tab step through the pages as before.
class FlowRows(QLayout):
    """Items in rows that wrap at the width, every row stretched to fill it."""

    def __init__(self, parent=None, hspace=3, vspace=3):
        super().__init__(parent)
        self._items = []
        self._h, self._v = hspace, vspace
        self.setContentsMargins(0, 0, 0, 0)

    def addItem(self, item):
        self._items.append(item)

    def count(self):
        return len(self._items)

    def itemAt(self, i):
        return self._items[i] if 0 <= i < len(self._items) else None

    def takeAt(self, i):
        return self._items.pop(i) if 0 <= i < len(self._items) else None

    def expandingDirections(self):
        return Qt.Orientation(0)

    def hasHeightForWidth(self):
        return True

    def heightForWidth(self, width):
        return self._place(QRect(0, 0, width, 0), False)

    def setGeometry(self, rect):
        super().setGeometry(rect)
        self._place(rect, True)

    def sizeHint(self):
        return self.minimumSize()

    def minimumSize(self):
        s = QSize()
        for it in self._items:
            s = s.expandedTo(it.minimumSize())
        m = self.contentsMargins()
        return s + QSize(m.left() + m.right(), m.top() + m.bottom())

    def rows(self, width):
        """The items, row by row, for a width."""
        rows, row, used = [], [], 0
        for it in self._items:
            w = it.sizeHint().width()
            if row and used + self._h + w > width:
                rows.append(row)
                row, used = [], 0
            used += (self._h if row else 0) + w
            row.append(it)
        if row:
            rows.append(row)
        return rows

    def _place(self, rect, apply):
        m = self.contentsMargins()
        r = rect.adjusted(m.left(), m.top(), -m.right(), -m.bottom())
        y = r.y()
        rows = self.rows(r.width())
        for row in rows:
            hints = [it.sizeHint() for it in row]
            h = max(s.height() for s in hints)
            if apply:
                spare = r.width() - sum(s.width() for s in hints) - self._h * (len(row) - 1)
                x = r.x()
                for k, (it, s) in enumerate(zip(row, hints)):
                    extra = max(0, spare // len(row) + (1 if k < spare % len(row) else 0))
                    it.setGeometry(QRect(x, y, s.width() + extra, h))
                    x += s.width() + extra + self._h
            y += h + self._v
        if rows:
            y -= self._v
        return y - rect.y() + m.bottom()


class TabRows(QWidget):
    """Pages chosen with tabs that wrap onto rows (see above)."""
    currentChanged = Signal(int)

    STYLE = ("QWidget#tabrows { border-bottom: 1px solid palette(mid); }"
             "QToolButton#tabrow { border: 1px solid palette(mid); border-radius: 3px;"
             " padding: 3px 7px; background: palette(button); color: palette(button-text); }"
             "QToolButton#tabrow:hover:!checked { background: palette(midlight); }"
             "QToolButton#tabrow:checked { background: palette(highlight);"
             " color: palette(highlighted-text); border-color: palette(highlight);"
             " font-weight: bold; }")

    def __init__(self, parent=None):
        super().__init__(parent)
        v = QVBoxLayout(self)
        v.setContentsMargins(0, 0, 0, 0)
        v.setSpacing(4)
        self._bar = QWidget()
        self._bar.setObjectName("tabrows")
        self._bar.setAttribute(Qt.WidgetAttribute.WA_StyledBackground, True)
        self._flow = FlowRows(self._bar)
        self._flow.setContentsMargins(0, 0, 0, 4)
        self._stack = QStackedWidget()
        self._group = QButtonGroup(self)
        self._group.setExclusive(True)
        self._group.idClicked.connect(self.setCurrentIndex)
        self._buttons = []
        v.addWidget(self._bar)
        v.addWidget(self._stack, 1)
        for seq, step in (("Ctrl+Tab", 1), ("Ctrl+Shift+Tab", -1)):
            sc = QShortcut(QKeySequence(seq), self)
            sc.setContext(Qt.ShortcutContext.WidgetWithChildrenShortcut)
            sc.activated.connect(lambda s=step: self.setCurrentIndex(
                (self.currentIndex() + s) % max(1, self.count())))
        self.restyle()

    def restyle(self):
        """Set again after a palette change, so palette() is read afresh."""
        self._bar.setStyleSheet("")
        self._bar.setStyleSheet(self.STYLE)

    def addTab(self, widget, label):
        i = len(self._buttons)
        b = QToolButton()
        b.setObjectName("tabrow")
        b.setText(label)
        b.setCheckable(True)
        b.setFocusPolicy(Qt.FocusPolicy.TabFocus)
        b.setSizePolicy(QSizePolicy.Policy.Preferred, QSizePolicy.Policy.Fixed)
        self._group.addButton(b, i)
        self._flow.addWidget(b)
        self._buttons.append(b)
        self._stack.addWidget(widget)
        if i == 0:
            b.setChecked(True)
        return i

    def count(self):
        return len(self._buttons)

    def currentIndex(self):
        return self._stack.currentIndex()

    def currentWidget(self):
        return self._stack.currentWidget()

    def widget(self, i):
        return self._stack.widget(i)

    def indexOf(self, w):
        return self._stack.indexOf(w)

    def tabText(self, i):
        return self._buttons[i].text()

    def setTabText(self, i, text):
        self._buttons[i].setText(text)
        self._flow.invalidate()

    def setTabToolTip(self, i, tip):
        self._buttons[i].setToolTip(tip)

    def rowCount(self):
        """How many rows the tabs take at the bar's width now."""
        return len(self._flow.rows(self._bar.width()))

    def setCurrentIndex(self, i):
        if not 0 <= i < len(self._buttons):
            return
        self._buttons[i].setChecked(True)
        if self._stack.currentIndex() != i:
            self._stack.setCurrentIndex(i)
            self.currentChanged.emit(i)


# ------------------------------------------------------------------------------
# The Calibration tab's reading of the span report (build 72)
# ------------------------------------------------------------------------------
# SPAN prints it, and so does the DAC report (span_report() in gpsdo_span.cpp):
# which position the EFC span jumper is in, and what CT measured in each.
#
#     span: FULL (PB14 high)
#           FULL    K 1.23456 mHz/LSB = 810 LSB/Hz, null 32768
#           REDUCED not calibrated - type CT to measure it
#           ratio 3.46x, pair FULL 32768 = REDUCED 33012
#
# K is how far one LSB of the 16-bit code moves the frequency in that
# position, and the null the code CT found 10 MHz at there, renewed by every
# code pair measured since; the ratio and the pair come once both positions
# have a K. A board built without GPSDO_SPAN_SENSE has one calibration and
# says so in the first line alone. The numbers are kept as the board prints
# them, as text: they are shown, never computed with. span_report_parse()
# passes over every line that is not the report's, so the lines of a window
# can be handed to it as they came - a telemetry block among them. None of
# the three functions knows Qt; tools/hosttests/tuner_span_test.py runs them
# on lines made from the firmware's own formats.
SPAN_POSITIONS = ("FULL", "REDUCED")
_SPAN_HEAD = re.compile(r"\s*span: (?:(FULL|REDUCED) \(PB14 (high|low)\)|(sensing not compiled.*?))\s*$")
_SPAN_K = re.compile(r"\s+(FULL|REDUCED)\s+K (\S+) mHz/LSB = (\S+) LSB/Hz(?:, null (\d+))?\s*$")
_SPAN_NOCAL = re.compile(r"\s+(FULL|REDUCED)\s+not calibrated(?: - (.+?))?\s*$")
_SPAN_RATIO = re.compile(r"\s+ratio (\S+)x, (?:pair FULL (\d+) = REDUCED (\d+)|(.+?))\s*$")


def span_line_kind(line):
    """The line's part in the span report: "head" for its first line, "body"
    for one of the lines under it, None for any other line."""
    if _SPAN_HEAD.match(line):
        return "head"
    if _SPAN_K.match(line) or _SPAN_NOCAL.match(line) or _SPAN_RATIO.match(line):
        return "body"
    return None


def span_report_parse(lines):
    """The span report as a dict, {} without its first line. "sense" is False
    when the board is built without span sensing, with "note", its words;
    else "active" (FULL or REDUCED) and "pin" (high or low). Per position a
    dict: "k" (mHz/LSB), "lsb_hz" and "null" (None when it has none) once CT
    has measured it, else "status" ("not calibrated - ..."). "ratio" once both
    have a K, with "pair" (FULL's code, REDUCED's) or "pair_note"."""
    r = {}
    for line in lines:
        s = line.rstrip()
        m = _SPAN_HEAD.match(s)
        if m:
            if m.group(3):
                r = {"sense": False, "note": m.group(3)}
            else:
                r = {"sense": True, "active": m.group(1), "pin": m.group(2)}
            continue
        if not r:
            continue
        m = _SPAN_K.match(s)
        if m:
            r[m.group(1)] = {"k": m.group(2), "lsb_hz": m.group(3), "null": m.group(4)}
            continue
        m = _SPAN_NOCAL.match(s)
        if m:
            r[m.group(1)] = {"status": "not calibrated" + (" - " + m.group(2) if m.group(2) else "")}
            continue
        m = _SPAN_RATIO.match(s)
        if m:
            r["ratio"] = m.group(1)
            if m.group(2):
                r["pair"] = (m.group(2), m.group(3))
            else:
                r["pair_note"] = m.group(4)
    return r


def span_reread_wanted(line):
    """True after a line that changes what SPAN would say: one of the span
    module's messages - a move of the jumper, a CT a position asked for, a
    code pair measured, SPAN CLR's answer - or the end of a CT, which measures
    the position the jumper is in."""
    s = line.strip()
    return s.startswith("SPAN:") or s.startswith("CT: done")


# ------------------------------------------------------------------------------
# The GNSS tab's reading of the receiver report (build 72)
# ------------------------------------------------------------------------------
# GI - and GE, GC, CD, GNSS, SV, SVT and SVA without an argument - print the
# receiver report (gpsdo_gnss.cpp and gpsdo_gps.cpp):
#
#   GNSS integrity: receiver u-blox 6/7/8 (CFG-NAV5/TP5)
#     receiver LEA-M8T-0, firmware TIM 1.10, protocol 22.00
#     software ROM CORE 3.01 (107888), hardware 00080000 (MON-VER)
#     antenna OK (powered), jamming ok (indicator 12/255), noise 87, AGC 2861/8191
#     from MON-HW, 3 s ago
#     spoofing: none indicated
#     faults now: none
#     start a holdover on (GI): nothing - report only
#     masks (GE/GC): elevation 10 deg, C/N0 floor receiver's own
#       the receiver now: elevation 10 deg, C/N0 floor 6 dBHz
#     delays (CD): receiver's own
#       the receiver now: cable 50 ns, user 0 ns
#     systems (GNSS): GPS+GAL+QZSS
#       the receiver now: GPS+GAL+QZSS
#     signals (GSIG): receiver's own
#       the receiver now: GPS L1CA+L2C, GAL E1+E5B, GLO L1+L2, BDS B1+B2,
#                         QZSS L1CA+L2C, SBAS L1CA
#       also on the receiver, off: QZSS L1S
#   GNSS survey-in (SV): on
#     limits: SVT 300 s (build default), SVA 5.000 m (build default)
#     now: surveying, 123 s, 7.210 m
#   GNSS restart (GR): none since boot
#     set up again (lost settings): last 3 min ago, its survey-in had stopped, took 21 s; 1 since boot
#
# gnss_report_parse() turns those lines into what the board holds - each of the
# operator's settings as the command that would set it - and what the receiver
# says of itself; gnss_commands() turns the tab's controls into the same
# commands, so that Send sends only what differs. Neither knows Qt, and
# tools/hosttests/tuner_gnss_test.py runs both. The report carries no position
# and none is looked for.
#
# The signals (GSIG, build 75) are an F9's only, and their lists are longer
# than a line: the board breaks one after a comma and starts the next under
# it (gpsdo_gnss.cpp, put_list()), and gnss_join() puts them back together.
# The two lines under "signals (GSIG)" are what the module runs and what it
# has but runs not; a module that prints neither has no such settings.
GNSS_SYS_ORDER = ("GPS", "GAL", "GLO", "BDS", "QZSS", "SBAS")
GNSS_CMD_ORDER = ("GNSS", "GSIG", "GE", "GC", "CD", "GI", "SV", "SVT", "SVA")
# Each system, its L1 signal - which GSIG always keeps - and its others, in
# the order the board prints them. SBAS keeps none: its L1CA, like QZSS L1S,
# goes only when named (build 76).
GNSS_SIGNALS = (("GPS", "L1CA", ("L2C", "L5")), ("GAL", "E1", ("E5A", "E5B")),
                ("GLO", "L1", ("L2",)), ("BDS", "B1", ("B2", "B2A")),
                ("QZSS", "L1CA", ("L1S", "L2C", "L5")), ("SBAS", "", ("L1CA",)))
GNSS_SIG_EXTRAS = tuple(f"{s}_{x}" for s, _p, xs in GNSS_SIGNALS for x in xs)
# The receiver's own lines - its survey-in, its Time Mode - start with its
# name from build 74, as MON-VER gives it less a variant number ("LEA-M8T: ",
# "ZED-F9T: ") or its generation ("u-blox 6: "), and "GPS: " while it has not
# said what it is; up to build 73 they all started "LEA-T: ". The GNSS tab
# follows them while the receiver restarts. A model is three letters and a
# part with a letter in it, so that a "PWM-10: " is not taken for one.
RX_LINE_RE = re.compile(r"(?:LEA-T|[A-Z]{3}-(?=[0-9A-Z]*[A-Z])[0-9A-Z]{2,8}"
                        r"|u-blox (?:[5-7]|M8|F9|M10)): ")
# The board's first word on a restart, however it was asked for: from the
# tab's buttons or typed in the command box. Up to build 74 the tab followed
# only its own, and a typed GR left out what the receiver said in it (Dan,
# 26.11). The start is the group.
GR_START_RE = re.compile(r"GR: restarting the receiver, (\w+) start\b")


def gnss_join(lines):
    """The report's lines with a list the board broke over two or more put
    back together: a line that ends in a comma, and the next one, which starts
    with spaces (build 75)."""
    out = []
    for raw in lines:
        if out and out[-1].rstrip().endswith(",") and raw.startswith("      ") and raw.strip():
            out[-1] = out[-1].rstrip() + " " + raw.strip()
        else:
            out.append(raw)
    return out


def gnss_sig_names(text):
    """The signals in one of the report's lists - "GPS L1CA+L2C, GAL E1" - by
    the names GSIG takes: {"GPS_L1CA", "GPS_L2C", "GAL_E1"}. "none" is none."""
    out = set()
    for part in text.split(","):
        w = part.split()
        if len(w) == 2:
            out.update(f"{w[0]}_{x}" for x in w[1].split("+") if x)
    return out


def gnss_report_parse(lines):
    """(settings, facts) from the lines of a receiver report."""
    st, fx = {}, {}
    sect = None                                  # the signals' own lines follow theirs
    for raw in gnss_join(lines):
        s = raw.strip()
        if sect == "sig":
            m = re.match(r"the receiver now: (.+)$", s)
            if m:
                fx["signals_now"] = m.group(1)
                continue
            m = re.match(r"also on the receiver, off: (.+)$", s)
            if m:
                fx["signals_off"] = m.group(1)
                continue
            sect = None
        m = re.match(r"GNSS integrity: receiver (.+)$", s)
        if m:
            fx["generation"] = m.group(1)
            continue
        if s.startswith("GNSS integrity: the receiver has taken no UBX"):
            fx["generation"] = "has taken no UBX command (a clone, or no answer)"
            continue
        if s.startswith("receiver identity:"):
            fx["module"] = s.split(":", 1)[1].strip()
            continue
        m = re.match(r"receiver (.+)$", s)
        if m:
            fx["module"] = m.group(1)
            continue
        m = re.match(r"software (.+) \(MON-VER\)$", s)
        if m:
            fx["software"] = m.group(1)
            continue
        m = re.match(r"antenna (\S+)( \(powered\))?, jamming (\S+(?: monitor)?) "
                     r"\(indicator (\d+)/255\), noise (\d+), AGC (\d+)/8191$", s)
        if m:
            fx["antenna"] = m.group(1) + (" (powered)" if m.group(2) else "")
            fx["jamming"] = f"{m.group(3)}, indicator {m.group(4)}/255"
            fx["rf"] = f"noise {m.group(5)}, AGC {m.group(6)}/8191"
            continue
        if s.startswith("antenna / jamming:"):
            fx["antenna"] = "no answer yet"
            continue
        m = re.match(r"from (MON-HW|MON-RF), (\d+) s ago", s)
        if m:
            fx["rf_age"] = f"{m.group(1)}, {m.group(2)} s ago"
            continue
        m = re.match(r"spoofing: (.+)$", s)
        if m:
            fx["spoofing"] = m.group(1)
            continue
        m = re.match(r"faults now: (.*)$", s)
        if m:
            fx["faults"] = m.group(1).strip() or "none"
            continue
        m = re.match(r"start a holdover on \(GI\): (.*)$", s)
        if m:
            words = [x for x in ("ANT", "JAM", "SPOOF") if x in m.group(1).split()]
            st["GI"] = "GI " + (" ".join(words) if words else "0")
            continue
        m = re.match(r"masks \(GE/GC\): elevation (.+?), C/N0 floor (.+)$", s)
        if m:
            me = re.match(r"(-?\d+) deg$", m.group(1))
            mc = re.match(r"(\d+) dBHz$", m.group(2))
            st["GE"] = f"GE {me.group(1)}" if me else "GE OFF"
            st["GC"] = f"GC {mc.group(1)}" if mc else "GC OFF"
            continue
        m = re.match(r"the receiver now: elevation (.+), C/N0 floor (.+)$", s)
        if m:
            fx["masks_now"] = f"elevation {m.group(1)}, C/N0 floor {m.group(2)}"
            continue
        m = re.match(r"delays \(CD\): cable (-?\d+) ns, user (-?\d+) ns$", s)
        if m:
            st["CD"] = f"CD {m.group(1)} {m.group(2)}"
            continue
        if s == "delays (CD): receiver's own":
            st["CD"] = "CD OFF"
            continue
        m = re.match(r"the receiver now: cable (-?\d+) ns, user (-?\d+) ns$", s)
        if m:
            fx["delays_now"] = f"cable {m.group(1)} ns, user {m.group(2)} ns"
            continue
        m = re.match(r"systems \(GNSS\): (.+)$", s)
        if m:
            v = m.group(1)
            st["GNSS"] = ("GNSS OFF" if v == "receiver's own" else
                          "GNSS " + ",".join(x for x in GNSS_SYS_ORDER if x in v.split("+")))
            continue
        m = re.match(r"the receiver now: ([A-Z+]+|none)$", s)
        if m:
            fx["systems_now"] = m.group(1)
            continue
        m = re.match(r"signals \(GSIG\): (.+)$", s)
        if m:
            sect = "sig"
            v = m.group(1)
            ex = [x for x in GNSS_SIG_EXTRAS if x in gnss_sig_names(v)]
            st["GSIG"] = "GSIG OFF" if v == "receiver's own" else "GSIG " + (",".join(ex) or "L1")
            continue
        m = re.match(r"GNSS survey-in \(SV\): (on|off)", s)
        if m:
            st["SV"] = "SV 1" if m.group(1) == "on" else "SV 0"
            continue
        if s.startswith("GNSS survey-in: not in this build"):
            fx["survey"] = "not in this build (GPSDO_GPS_TIMING)"
            fx["no_timing"] = "1"
            continue
        m = re.match(r"limits: SVT (\d+) s( \(build default\))?, "
                     r"SVA (\d+\.\d{3}) m( \(build default\))?$", s)
        if m:
            st["SVT"] = "SVT DEF" if m.group(2) else f"SVT {m.group(1)}"
            st["SVA"] = "SVA DEF" if m.group(4) else f"SVA {m.group(3)}"
            fx["limits"] = f"{m.group(1)} s, {m.group(3)} m"
            continue
        m = re.match(r"now: (.+)$", s)
        if m:
            fx["survey"] = m.group(1)
            continue
        m = re.match(r"this survey runs to (.+?) - ", s)
        if m:
            fx["survey_limits"] = m.group(1)
            continue
        m = re.match(r"GNSS restart \(GR\): (.+)$", s)
        if m:
            fx["restart"] = m.group(1)
            continue
        # a module that lost its settings by itself, set up again (build 72)
        m = re.match(r"set up again \(lost settings\): (.+)$", s)
        if m:                                    # the last one, and one waiting
            fx["resetup"] = (fx["resetup"] + "\n" if fx.get("resetup") else "") + m.group(1)
            continue
    return st, fx


def gnss_sys_shown(st, fx):
    """The systems the tab's boxes show: the board's own setting, or - with the
    systems left to the module (GNSS OFF) - what the module uses now. Up to
    build 74 the boxes showed GPS alone then: a module on GPS+QZSS looked as
    if it had GPS only (Marek, 26.11)."""
    v = st.get("GNSS", "")
    if v and v != "GNSS OFF":
        return [x for x in v.split(" ", 1)[1].split(",") if x]
    now = fx.get("systems_now", "")
    return [] if now in ("", "none") else [x for x in now.split("+") if x]


def gnss_sig_shown(st, fx):
    """The signals the tab's boxes show beside each system's L1, by GSIG's
    names: the board's own setting, or - with the signals left to the module
    (GSIG OFF) - what the module runs now (build 75)."""
    v = st.get("GSIG", "")
    if v and v != "GSIG OFF":
        arg = v.split(" ", 1)[1]
        return [] if arg == "L1" else [x for x in arg.split(",") if x in GNSS_SIG_EXTRAS]
    now = gnss_sig_names(fx.get("signals_now", ""))
    return [x for x in GNSS_SIG_EXTRAS if x in now]


def gnss_sig_have(fx):
    """The signals the module has, on or off - the boxes it can take; none
    from a module that reports no signals: it has no such settings."""
    if not fx.get("signals_now"):
        return set()
    return gnss_sig_names(fx["signals_now"]) | gnss_sig_names(fx.get("signals_off", ""))


def gnss_commands(c):
    """The commands for what the tab's controls hold, by name (GNSS_CMD_ORDER).
    c: sys_own, sys (names), elev_own, elev, cno_own, cno, cd_own, cable, user,
    gi (names), timing, sv, svt_def, svt, sva_def, sva (metres); and sig_fw -
    the board knows GSIG - with sig_own and sig (GSIG's names, build 75)."""
    out = {
        "GNSS": "GNSS OFF" if c["sys_own"] else
                "GNSS " + ",".join(x for x in GNSS_SYS_ORDER if x == "GPS" or x in c["sys"]),
        "GE": "GE OFF" if c["elev_own"] else f"GE {int(c['elev'])}",
        "GC": "GC OFF" if c["cno_own"] else f"GC {int(c['cno'])}",
        "CD": "CD OFF" if c["cd_own"] else f"CD {int(c['cable'])} {int(c['user'])}",
        "GI": "GI " + (" ".join(x for x in ("ANT", "JAM", "SPOOF") if x in c["gi"]) or "0"),
    }
    if c.get("sig_fw"):
        ex = [x for x in GNSS_SIG_EXTRAS if x in c.get("sig", ())]
        out["GSIG"] = "GSIG OFF" if c.get("sig_own", True) else "GSIG " + (",".join(ex) or "L1")
    if c.get("timing", True):
        out["SV"] = "SV 1" if c["sv"] else "SV 0"
        out["SVT"] = "SVT DEF" if c["svt_def"] else f"SVT {int(c['svt'])}"
        out["SVA"] = "SVA DEF" if c["sva_def"] else f"SVA {float(c['sva']):.3f}"
    return out


def gnss_changes(board, cmds):
    """The commands in cmds that the board does not hold already, in order.
    With nothing read from the board, all of them."""
    return [cmds[k] for k in GNSS_CMD_ORDER if k in cmds and board.get(k) != cmds[k]]


# ---- ports across the network (build 79) ------------------------------------
# The port box lists this computer's serial ports, then the network ports
# connected to before (remembered in gpsdo_tuner.ini, the latest first), and
# last an entry that asks for a new one. A network port is a pyserial URL:
# socket://host:port for raw TCP - ser2net, or an ESP running a serial bridge
# (esp-link, for one) wired where the HC-06 goes - and rfc2217://host:port for
# a server that speaks RFC 2217. tools/hosttests/tuner_url_test.py runs these
# three helpers as they stand here.
NET_PORT_ENTRY = "Network port (ser2net, ESP bridge)…"
NET_PORT_KEEP = 8
NET_PORT_KINDS = ("socket", "rfc2217")


def net_port_url(kind, host, port):
    """The pyserial URL of a port across the network, or None when the host or
    the port number will not do. kind is "socket" or "rfc2217"; a host typed
    as host:port gives its own port."""
    host = str(host or "").strip()
    if host.startswith("[") and "]:" in host:      # [IPv6]:port
        host, _, typed = host[1:].partition("]:")
        port = typed.strip() or port
    elif host.count(":") == 1:                     # host:port in the host box
        host, _, typed = host.partition(":")
        port = typed.strip() or port
    host = host.strip().strip("[]")
    if kind not in NET_PORT_KINDS or not host or any(c in host for c in " /?#@[]\\"):
        return None
    try:
        port = int(port)
    except (TypeError, ValueError):
        return None
    if not 1 <= port <= 65535:
        return None
    if ":" in host:                                # an IPv6 address
        host = "[" + host + "]"
    return f"{kind}://{host}:{port}"


def net_port_parts(url):
    """(kind, host, port) of a network port's URL, or None."""
    from urllib.parse import urlsplit
    try:
        u = urlsplit(str(url).strip())
        if u.scheme in NET_PORT_KINDS and u.hostname and u.port:
            return u.scheme, u.hostname, u.port
    except ValueError:
        pass
    return None


def net_port_history(saved, used=None, keep=NET_PORT_KEEP):
    """The network ports to list, the latest first and each once: saved is
    what the settings held (one URL a line; QSettings may hand back a list),
    used a port just connected to."""
    if isinstance(saved, (list, tuple)):
        saved = "\n".join(str(x) for x in saved)
    urls = [u.strip() for u in str(saved or "").splitlines()]
    if used:
        urls.insert(0, str(used).strip())
    out = []
    for u in urls:
        if net_port_parts(u) and u not in out:
            out.append(u)
    return out[:keep]


# ------------------------------------------------------------------------------
# Serial worker thread
# ------------------------------------------------------------------------------
# A background QThread owns the serial port: it reads lines and emits them, and
# accepts outgoing commands via send(). Keeping all port I/O off the GUI thread
# is the same pattern lucido's logger used, and it keeps the plots smooth while
# commands are flying back and forth.
class SerialWorker(QThread):
    line_received = Signal(str)
    connection_changed = Signal(bool, str)

    # Commands go to the board one at a time, TX_GAP_S apart (build 72).
    # The firmware reads its console a character at a time, answers each
    # command before it reads the next one, and holds its answers back for
    # the 150 ms before every PPS edge. A series written in one go - Read all
    # on the algo 12 tab is 15 commands, Send limits 11 - waits meanwhile in
    # the board's receive buffers, and on 13.11 one such Read all got no
    # answer to its last three commands (MLP 8-10). Spaced out, each one is
    # read and answered on its own; a single command typed in the console
    # still goes at once, and the order is kept.
    TX_GAP_S = 0.15

    def __init__(self):
        super().__init__()
        self.ser = None
        self.port = None
        self.baud = 115200
        self._running = False
        self._tx_queue = deque()

    def configure(self, port, baud):
        self.port = port
        self.baud = baud

    def send(self, text):
        """Queue a command for transmission (CR-terminated)."""
        if not text.endswith("\r") and not text.endswith("\n"):
            text += "\r\n"
        self._tx_queue.append(text.encode("ascii", errors="ignore"))

    def stop(self):
        self._running = False

    def run(self):
        # Windows: after a board RESET the USB CDC device re-enumerates, and
        # the first port open inside that window fails (access denied / stale
        # name) — the user had to press Connect twice. Three attempts with a
        # pause covers the whole re-enumeration; a genuinely absent port
        # still fails on the third try with the real error.
        #
        # A PORT ACROSS THE NETWORK (build 79, from Zsolt Zsiros's fork): a
        # port typed as a pyserial URL - socket://host:port for a ser2net
        # bridge in raw TCP mode, rfc2217://host:port for an RFC 2217 server -
        # opens through serial_for_url(), and reads and writes from there on
        # exactly as a local port does. The retries cover a bridge that is
        # still starting as well.
        self.ser = None
        err = None
        for attempt in range(3):
            try:
                if "://" in str(self.port):
                    self.ser = serial.serial_for_url(self.port, baudrate=self.baud, timeout=0.05)
                else:
                    self.ser = serial.Serial(self.port, self.baud, timeout=0.05)
                break
            except (serial.SerialException, ValueError, OSError) as e:
                err = e
                if attempt < 2:
                    self.msleep(1000)
        if self.ser is None:
            self.connection_changed.emit(False, str(err))
            return
        self._running = True
        self.connection_changed.emit(True, self.port)
        buf = b""
        t_tx = 0.0
        while self._running:
            # one queued command per TX_GAP_S (see above); the read below
            # waits 50 ms at most, so the gaps come out at 150-200 ms
            if self._tx_queue and time.monotonic() - t_tx >= self.TX_GAP_S:
                try:
                    self.ser.write(self._tx_queue.popleft())
                except serial.SerialException:
                    pass
                t_tx = time.monotonic()
            # read available bytes, split into lines
            try:
                data = self.ser.read(256)
            except serial.SerialException:
                break
            if data:
                buf += data
                while b"\n" in buf:
                    line, buf = buf.split(b"\n", 1)
                    text = line.decode("utf-8", errors="replace").rstrip("\r")
                    if text:
                        self.line_received.emit(text)
            else:
                time.sleep(0.01)
        try:
            if self.ser and self.ser.is_open:
                self.ser.close()
        except Exception:
            pass
        self.connection_changed.emit(False, "disconnected")


# ------------------------------------------------------------------------------
# Settings backup (EB / EL, firmware build 72)
# ------------------------------------------------------------------------------
# The firmware prints its stored settings record with EB:
#
#     EB: settings record, 420 bytes, layout 6, crc32 1A2B3C4D
#     EB 0000 <up to 24 bytes as hex>
#     ...
#     EB: end
#
# and takes it back with EL, a line at a time, each answered "EL: <next> ok".
# The backup file is that printout as it came, under a few '#' comment lines,
# so it can be read, compared with diff and even typed back by hand. These
# three functions are everything that touches the format; they know nothing of
# Qt or of the serial port, so they can be tested on their own.
SETTINGS_BACKUP_LINE = 24          # bytes per EL line: 8 + 48 characters < 63


def settings_backup_parse(text):
    """The record held in an EB printout or a backup file.

    Returns (data, layout). Raises ValueError, with a message for the operator,
    on anything that is not a whole and intact record: a missing header or
    end, a gap or a repeat in the offsets, bad hex, a length or a CRC that
    does not match the header."""
    n = crc = layout = None
    data = bytearray()
    ended = False
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        m = re.match(r"EB: settings record, (\d+) bytes, layout (\d+), "
                     r"crc32 ([0-9A-Fa-f]{8})$", line)
        if m:
            if n is not None:
                raise ValueError("two records in one file")
            n, layout, crc = int(m.group(1)), int(m.group(2)), int(m.group(3), 16)
            continue
        if line == "EB: end":
            ended = True
            continue
        m = re.match(r"EB ([0-9A-Fa-f]{4}) ([0-9A-Fa-f]+)$", line)
        if m:
            if n is None or ended:
                raise ValueError("data outside the record")
            if int(m.group(1), 16) != len(data):
                raise ValueError("a line is missing or repeated at offset "
                                 + m.group(1))
            if len(m.group(2)) % 2:
                raise ValueError("an odd number of hex digits at offset "
                                 + m.group(1))
            data += bytes.fromhex(m.group(2))
            continue
        raise ValueError("not a line of a settings backup: " + line[:40])
    if n is None:
        raise ValueError("no settings record in it")
    if not ended:
        raise ValueError("the record is cut short (no 'EB: end')")
    if len(data) != n:
        raise ValueError(f"{len(data)} bytes where the header says {n}")
    if zlib.crc32(bytes(data)) & 0xFFFFFFFF != crc:
        raise ValueError("the CRC does not match - the file is damaged")
    if not data or data[0] != layout:
        raise ValueError("the layout byte does not match the header")
    return bytes(data), layout


def settings_backup_el_lines(data):
    """The EL commands that send a record back: the data lines, then END."""
    lines = []
    for off in range(0, len(data), SETTINGS_BACKUP_LINE):
        lines.append("EL %04X %s" % (
            off, data[off:off + SETTINGS_BACKUP_LINE].hex().upper()))
    end = "EL END %04X %08X" % (len(data), zlib.crc32(data) & 0xFFFFFFFF)
    return lines, end


def settings_backup_file_text(eb_lines, firmware, when):
    """A backup file: comments for the reader, then the printout as it came."""
    head = ["# GPSDO settings backup - the settings record of the flash ring",
            "# saved " + when + " by gpsdo_tuner v" + TOOL_VERSION,
            "# firmware: " + (firmware or "unknown"),
            "# Restore with the tuner (Restore...), or by sending each EB line",
            "# back as EL and then: EL END <length> <crc32>, both in hex.",
            "# It holds this board's calibration (CT, LC, span): restoring it to",
            "# another board gives that board the wrong ones until they are run.",
            ""]
    return "\n".join(head + list(eb_lines)) + "\n"


# ------------------------------------------------------------------------------
# Start-up gate: when to read the board's parameters (build 72)
# ------------------------------------------------------------------------------
# On connect the tuner reads every parameter its panels show, two dozen
# commands. Sent at once, they reached a board that was still starting: the
# USB port comes back at a reset and the firmware waits up to 3 s for it, so
# the tuner is usually connected before the banner, and its commands waited
# in the board's buffer until the command task ran - then were answered in
# the middle of the sensors', the display's and the receiver's start-up lines
# (Marek's captures of 11.11). So the read waits until the board has finished
# starting:
#
#   - a report has arrived and no start-up line has come for QUIET_S. A board
#     that is already running has nothing to finish: it is read QUIET_S after
#     the connect;
#   - with no report at all (no PPS yet after a power-on, reports paused with
#     RP), NOREPORT_S without a start-up line. That is longer than the longest
#     silence in the firmware's setup(), the receiver's baud probe: about 6 s
#     when nothing answers;
#   - MAX_S after the connect, the reset or the RUN in any case;
#   - but never while the board is stopped by its flash check: it answers
#     nothing but RUN, and starts reporting once it has been given one.
#
# Neither a report block nor a status that repeats is a start-up line. "Up:"
# opens a block and the rest of it arrives with it, in one write; a tab-
# delimited report (RD) is one line with its fields between tabs. A line seen
# before in the same wait, digits aside, is a status: the survey-in prints one
# every second for minutes. The class knows no Qt and keeps no clock of its
# own, so tools/hosttests/tuner_startup_test.py drives it line by line.
class StartupGate:
    QUIET_S = 1.5        # after the first report, this long with no start-up line
    NOREPORT_S = 8.0     # with no report yet, this long
    MAX_S = 30.0         # the backstop, from the connect, the reset or the RUN
    BLOCK_S = 0.3        # the rest of a report block arrives within this of "Up:"

    def __init__(self):
        self.armed = False

    @staticmethod
    def is_boot(line):
        """The firmware prints this once, near the top of every boot."""
        return line.lstrip().startswith("Reset cause:")

    def arm(self, now):
        self.armed = True
        self.t_arm = self.t_last = now
        self.t_up = None
        self.report = False
        self.halted = False
        self.shapes = set()

    def disarm(self):
        self.armed = False

    def feed(self, line, now):
        """One received line, at monotonic time `now`."""
        if not self.armed:
            return
        s = line.strip()
        if not s:
            return
        if s.startswith("Up:") or s.count("\t") >= 3:
            if self.halted:                      # it was started with RUN after all
                self.t_arm = now
            self.report, self.halted, self.t_up = True, False, now
            return
        if self.t_up is not None and now - self.t_up <= self.BLOCK_S:
            return                               # the rest of that report block
        if "FLASH CHECK FAILED" in s:
            self.halted = True
        elif self.halted and s.startswith("Flash check: RUN"):
            self.halted, self.t_arm = False, now # the backstop counts from the RUN
        shape = re.sub(r"\d+", "#", s)
        if shape in self.shapes:
            return                               # a status that repeats
        self.shapes.add(shape)
        self.t_last = now

    def due(self, now):
        """True once the board has finished starting: read it now."""
        if not self.armed or self.halted:
            return False
        quiet = now - self.t_last
        if self.report and quiet >= self.QUIET_S:
            return True
        return quiet >= self.NOREPORT_S or now - self.t_arm >= self.MAX_S


# ------------------------------------------------------------------------------
# Main window
# ------------------------------------------------------------------------------
class GpsdoTuner(QMainWindow):
    # One week at 1 Hz telemetry. This began as a tuning tool and 30 h was
    # chosen to cover an overnight acquisition, but it is being used as a
    # logger, and a stability run that ends because the buffer wrapped is a run
    # that has to be repeated. A week covers a full thermal cycle of a room,
    # a weekend of nobody touching the bench, and the tau=100 000 s end of an
    # ADEV plot.
    #
    # It is affordable only because the buffers are arrays of doubles rather
    # than deques of Python floats: 82 MB for seventeen full week-long series
    # against 406 MB measured for the same data as objects. See RingBuffer.
    # Nothing is preallocated, so a five-minute session still costs kilobytes.
    MAXPTS = 604800

    def __init__(self, theme=None):
        super().__init__()
        # Light or dark (build 72): main() applies the remembered choice before
        # the window is built, so that every colour taken at construction is
        # the right one; the Theme box beside the plots changes it.
        self._theme = theme or ThemeKeeper(QApplication.instance())
        self.setWindowTitle(f"GPSDO Tuner v{TOOL_VERSION} — live tuning & phase visualisation")
        # Fit a 1366x768 laptop panel with room for the taskbar, rather than
        # assuming a desktop monitor. showMaximized() below takes whatever is
        # actually available.
        self.resize(1180, 700)

        self.parser = TelemetryParser()
        self.worker = SerialWorker()
        self.worker.line_received.connect(self.on_line)
        self.worker.connection_changed.connect(self.on_conn)

        # rolling data buffers
        self.t0 = time.time()
        self.data = defaultdict(lambda: RingBuffer(self.MAXPTS))
        self.tbuf = RingBuffer(self.MAXPTS)
        self.last_state = "?"
        self._rd_mode = False      # the board is sending the tab-delimited report
        self.dac_fullscale = 3.30  # DV, volts at full code; replaced by the device's
        self._active_algo = None   # set from telemetry; toggles LTIC tab sections
        self._logfile = None       # open handle while logging to file, else None
        self._log_redacting = True # latched from the checkbox when a file opens
        self._log_path = ""
        self._log_lines = 0
        self._csvfile = None       # open handle while writing CSV, else None
        self._csv_path = ""
        self._csv_rows = 0
        self._csv = CsvRowBuilder()
        self._monitor_lines = 0
        self._ll_buf = []
        self._ll_active = False
        self._lp_buf = []
        self._lp_active = False
        self._plot_max = None      # the plot filling the window, or None
        self._bak_lines = None     # an EB printout being collected, or None
        self._rst = None           # a restore in progress: dict, or None
        self._bak_timer = QTimer(self)
        self._bak_timer.setSingleShot(True)
        self._bak_timer.timeout.connect(self._backup_timeout)
        # The read of every parameter (_read_all_params): armed on connect and
        # by a reset seen while connected, sent once the board has finished
        # starting (StartupGate), one command every 150 ms from a queue that a
        # reset or a disconnect empties.
        self._gate = StartupGate()
        self._gate_timer = QTimer(self)
        self._gate_timer.setInterval(200)
        self._gate_timer.timeout.connect(self._gate_tick)
        self._sweep = deque()
        self._sweep_timer = QTimer(self)
        self._sweep_timer.setInterval(150)
        self._sweep_timer.timeout.connect(self._sweep_next)

        # widgets that read-back panels populate (verb -> spinbox)
        self.ltic_boxes = {}     # (stage, k) -> spinbox
        self.cal_boxes = {}      # verb -> spinbox
        self.pid_boxes = {}      # k -> spinbox (for the currently shown algo)

        self._build_ui()

        # Auto follows the desktop when it goes light or dark (Qt 6.5 and later).
        try:
            QApplication.instance().styleHints().colorSchemeChanged.connect(self._on_system_scheme)
        except Exception:
            pass

        # periodic replot (decoupled from serial rate)
        self.timer = QTimer(self)
        self.timer.timeout.connect(self.refresh_plots)
        self.timer.start(250)

    # ---- UI construction --------------------------------------------------
    def _build_ui(self):
        central = QWidget()
        self.setCentralWidget(central)
        outer = QVBoxLayout(central)

        outer.addLayout(self._build_connect_row())

        split = QSplitter(Qt.Orientation.Horizontal)
        split.addWidget(self._build_plot_area())
        split.addWidget(self._build_control_tabs())
        split.setStretchFactor(0, 3)
        split.setStretchFactor(1, 2)
        # Stretch factors alone are advisory — they divide the SPARE space, not
        # the total. Give the splitter explicit starting sizes as well, or a wide
        # tab still claims more than its share on the first show.
        # Proportional, not absolute. Fixed sizes of 1100 + 620 add up to 1720,
        # which on a 1366-wide screen made Qt report a minimum the display could
        # not satisfy — "Unable to set geometry ... minimum size: 1383x363". The
        # panes are told to take three fifths and two fifths of whatever the
        # window actually has, and both are allowed to shrink; the tabs scroll if
        # their content will not fit, which is what the scroll areas are for.
        split.setSizes([600, 400])
        self._ctl_pane = split.widget(1)      # hidden while a plot is maximised
        split.setChildrenCollapsible(True)
        for i, w in enumerate(( 400, 260)):
            split.widget(i).setMinimumWidth(w)
        outer.addWidget(split, 1)

        outer.addLayout(self._build_command_row())

        # Esc gives the window back when a plot is maximised (as a second
        # click on the plot does). A shortcut, not keyPressEvent: the key has
        # to work whichever widget happens to hold the focus.
        self._esc = QShortcut(QKeySequence(Qt.Key.Key_Escape), self)
        self._esc.activated.connect(lambda: self._set_plot_max(None))

    def _build_connect_row(self):
        row = QHBoxLayout()
        self.port_combo = QComboBox()
        # Editable, so that a port across the network can be typed in as a
        # pyserial URL (build 79; SerialWorker.run says how it opens), and
        # with an entry at the end of the list that asks for one.
        self.port_combo.setEditable(True)
        self.port_combo.setToolTip(
            "A serial port on this computer, or one across the network: pick\n"
            "\"" + NET_PORT_ENTRY + "\" at the end of the list, or type\n"
            "socket://host:port (ser2net, an ESP serial bridge: raw TCP) or\n"
            "rfc2217://host:port. The ones connected to before are listed too.")
        self.port_combo.setMinimumContentsLength(18)
        self._port_prev = ""
        self.port_combo.activated.connect(self._port_picked)
        self.refresh_ports()
        refresh = QPushButton("Refresh")
        refresh.setToolTip("List the serial ports again")
        refresh.clicked.connect(self.refresh_ports)
        self.baud_combo = QComboBox()
        self.baud_combo.addItems(["115200", "57600", "38400", "9600"])
        self.connect_btn = QPushButton("Connect")
        self.connect_btn.setToolTip("Open the selected port and read every panel from the board, "
                                    "once it has finished starting - click again to disconnect")
        self.connect_btn.clicked.connect(self.toggle_connect)
        self.status_lbl = QLabel("disconnected")
        # Firmware identity, filled from the V reply (see _handle_line). Kept as
        # separate fields rather than one string so a board that answers only
        # part of it still shows what it did answer.
        self._fw_ver = self._fw_date = self._fw_time = ""
        self._fw_build = self._fw_crc = ""
        self._fw_match = True
        self.state_lbl = QLabel("state: ?")
        self.state_lbl.setStyleSheet("font-weight: bold;")
        for w in (QLabel("Port:"), self.port_combo, refresh,
                  QLabel("Baud:"), self.baud_combo, self.connect_btn,
                  self.status_lbl):
            row.addWidget(w)
        # The whole settings record of the flash ring, to a file and back
        # (firmware commands EB and EL, build 72).
        bak = QPushButton("Backup…")
        bak.setToolTip("Save every setting stored in the flash ring to a file "
                       "(what is SAVED on the board - run ES first to include "
                       "a change that is not)")
        bak.clicked.connect(self.backup_settings)
        rst = QPushButton("Restore…")
        rst.setToolTip("Write a settings backup file back to the flash ring")
        rst.clicked.connect(self.restore_settings)
        row.addWidget(bak)
        row.addWidget(rst)
        row.addStretch(1)
        row.addWidget(self.state_lbl)
        return row

    def _build_plot_area(self):
        pg.setConfigOptions(antialias=True)
        w = QWidget()
        v = QVBoxLayout(w)

        bar = QHBoxLayout()
        bar.addWidget(QLabel("Span:"))
        self.span_combo = QComboBox()
        for label, _ in PLOT_SPANS:
            self.span_combo.addItem(label)
        self.span_combo.setCurrentText(PLOT_SPAN_DEFAULT)
        self.span_combo.currentTextChanged.connect(self._on_span_changed)
        bar.addWidget(self.span_combo)

        # Follow keeps the window pinned to the newest sample. Untick it (or just
        # drag a plot) to hold the view still and scroll back through everything
        # the buffer holds — the axis is then left entirely to the mouse, so pan
        # and zoom behave normally instead of being yanked back once a second.
        self.follow_chk = QCheckBox("Follow live")
        self.follow_chk.setChecked(True)
        self.follow_chk.toggled.connect(self._on_follow_toggled)
        bar.addWidget(self.follow_chk)

        clr = QPushButton("Clear plots")
        clr.setToolTip("Discard all buffered samples and restart the time axis")
        clr.clicked.connect(self.clear_plots)
        bar.addWidget(clr)

        about = QPushButton("About")
        about.setToolTip("Replay the boot animation")
        about.clicked.connect(self.show_about)
        bar.addWidget(about)

        bar.addWidget(QLabel("Theme:"))
        self.theme_combo = QComboBox()
        self.theme_combo.addItems(THEMES)
        self.theme_combo.setCurrentText(self._theme.choice)
        self.theme_combo.setToolTip(
            "Auto - light or dark as the system's app mode says, on Windows 10 too\n"
            "Light / Dark - whatever the system says\n"
            "Remembered for the next start.")
        self.theme_combo.currentTextChanged.connect(self._on_theme_changed)
        bar.addWidget(self.theme_combo)

        self.span_hint = QLabel("")
        self.span_hint.setStyleSheet("font-size:11px;")
        bar.addWidget(self.span_hint)
        bar.addStretch(1)
        holder = QWidget(); holder.setLayout(bar)
        v.addWidget(holder)

        self.plot_phase = pg.PlotWidget(title="Phase  dph (ns)")
        self.plot_vph = pg.PlotWidget(title="Detector Vphase (V) — ramp position")
        self.plot_freq = pg.PlotWidget(title="Frequency error (Hz, from 1ks avg)")
        for p in (self.plot_phase, self.plot_vph, self.plot_freq):
            p.showGrid(x=True, y=True, alpha=0.3)
            p.setLabel("bottom", "time", units="s")
        # A legend, because the top pane carries two series under algorithm 13
        # and identity must never be colour alone. addLegend() before the plot()
        # calls, so the named curves register themselves; wrapped because older
        # pyqtgraph builds differ on the offset/labelTextColor keywords and this
        # tool has to run on whatever the operator happens to have.
        try:
            # top-right: the interesting end of a phase trace is the newest
            # samples at the right edge, but the left is where a pull-in puts
            # its excursion, and that is what the legend was sitting on.
            self.phase_legend = self.plot_phase.addLegend(offset=(-10, 10))
        except Exception:
            try:
                self.phase_legend = self.plot_phase.addLegend()
            except Exception:
                self.phase_legend = None
        self.curve_phase = self.plot_phase.plot(
            pen=pg.mkPen("#22aa44", width=2), connect="finite", name="measured")
        # The overlay: a second trace on the SAME axis, which is allowed here
        # precisely because it is the same quantity in the same units. Dashed as
        # well as coloured - the estimate is the smooth one, and between the dash
        # and the legend it stays readable to a colour-blind reader and on a
        # monochrome screenshot. Hidden until a family asks for it.
        self.curve_over = self.plot_phase.plot(
            pen=pg.mkPen("#b96ccc", width=2), connect="finite", name="estimate")
        self.curve_over.setVisible(False)
        self.curve_vph = self.plot_vph.plot(
            pen=pg.mkPen("#2277cc", width=2), connect="finite")
        self.curve_freq = self.plot_freq.plot(
            pen=pg.mkPen("#cc7722", width=2), connect="finite")

        # Dragging or wheeling a plot means the operator wants to look at
        # something, so stop following rather than fighting them for the axis.
        # sigRangeChangedManually fires only for mouse-driven changes, so the
        # tool's own setXRange() calls do not trip it.
        for plot in (self.plot_phase, self.plot_vph, self.plot_freq):
            try:
                plot.getViewBox().sigRangeChangedManually.connect(
                    self._on_manual_range)
            except Exception:
                pass          # older pyqtgraph without the signal: checkbox only

        # Vphase band guides: anchor and the 15-85% Vsat window get drawn once
        # calibration is known (updated from LL). They make it obvious at a
        # glance when the detector is drifting toward a rail.
        # Guide-line pens — deliberately the most primitive form pyqtgraph
        # accepts: a colour string and an integer width. Three rounds of builder
        # testing showed every fancier form breaking on some version pairing:
        # mkPen(style=enum) crashes one pyqtgraph, a hand-built QPen is treated
        # as a *colour* by another, and a non-cosmetic QPen draws data-unit-wide
        # bands. Solid thin lines in distinct colours carry the same meaning
        # (grey = anchor, red = band edges) and work everywhere.
        self.vph_anchor = pg.InfiniteLine(angle=0, pen=pg.mkPen("#888888", width=1))
        self.vph_lo = pg.InfiniteLine(angle=0, pen=pg.mkPen("#cc3333", width=1))
        self.vph_hi = pg.InfiniteLine(angle=0, pen=pg.mkPen("#cc3333", width=1))
        for ln in (self.vph_anchor, self.vph_lo, self.vph_hi):
            self.plot_vph.addItem(ln)

        # A click on a plot gives it the whole window: the other plots and the
        # control pane go, and a second click or Esc brings them back. The
        # scene's sigMouseClicked fires for a click and not for a drag, so
        # panning and box-zooming still work as they did.
        self._plots = (self.plot_phase, self.plot_vph, self.plot_freq)
        for p in self._plots:
            # Equal stretch, so the three always share the height equally. With
            # no stretch the layout goes by each plot's size hint, and a plot
            # that had just filled the window kept most of it after the others
            # came back.
            v.addWidget(p, 1)
            p.setToolTip("Click: maximise this plot - click again or Esc to restore")
            p.scene().sigMouseClicked.connect(
                lambda ev, pp=p: self._on_plot_clicked(pp, ev))
        return w

    def _on_plot_clicked(self, plot, ev):
        # Left button only: the right one opens pyqtgraph's menu. The second
        # click of a double click arrives flagged as such and is ignored, or a
        # double click would maximise and restore in one gesture.
        try:
            if ev.button() != Qt.MouseButton.LeftButton or ev.double():
                return
        except Exception:
            return
        self._set_plot_max(None if self._plot_max is plot else plot)

    def _set_plot_max(self, plot):
        """Maximise one plot (hide the others and the control pane), or with
        None put everything back."""
        if plot is self._plot_max:
            return
        self._plot_max = plot
        for p in self._plots:
            p.setVisible(plot is None or p is plot)
        self._ctl_pane.setVisible(plot is None)

    def _build_control_tabs(self):
        # In rows that wrap (TabRows, build 72), not one line that scrolls.
        tabs = self._tabs = TabRows()
        # Every tab goes inside a scroll area. A QSplitter will not shrink a pane
        # below its content's minimum size hint, so one crowded tab silently sets
        # the width of the whole right-hand panel and the plots lose the space —
        # which is exactly what the algo-12 limit table did. Wrapped like this, a
        # tab that does not fit scrolls instead of pushing.
        def scrolled(widget):
            sa = QScrollArea()
            sa.setWidget(widget)
            sa.setWidgetResizable(True)
            sa.setFrameShape(QScrollArea.Shape.NoFrame)
            sa.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAsNeeded)
            return sa

        # Order follows the algorithm numbers: 3-9 first, then the LTIC line
        # 10-13 on one tab (build 72; one tab each before), then the tools.
        # The FA damping widgets are on the algo-10 page (they are that loop's
        # damping windows, not a peer of the algorithm groups).
        tabs.addTab(scrolled(self._tab_pid()), "PID algo 3-9")
        tabs.addTab(self._tab_ltic_family(scrolled), "LTIC (algo 10-13)")
        tabs.addTab(scrolled(self._tab_cal()), "Calibration")
        tabs.addTab(scrolled(self._tab_gnss()), "GNSS")
        tabs.addTab(self._build_monitor(), "Raw monitor")
        tabs.addTab(scrolled(self._tab_help()), "Help")
        return tabs

    def _spin(self, lo, hi, dec, step):
        s = QDoubleSpinBox()
        s.setRange(lo, hi)
        s.setDecimals(dec)
        s.setSingleStep(step)
        s.setMinimumWidth(110)
        return s

    def _tab_ltic_family(self, scrolled):
        """Algorithms 10-13 on one tab (build 72): the algorithm picked at the
        top, its page below, as the PID tab does for 3-9. The pick follows the
        board when the board changes algorithm and otherwise stays where it was
        put; picking sends nothing. Make active is LA, asked first. Each page
        scrolls on its own, so the picker stays in view."""
        w = QWidget()
        v = QVBoxLayout(w)
        v.setContentsMargins(0, 0, 0, 0)
        bar, self.ltic_pick, self.ltic_make, self.ltic_runs = self._algo_bar(LTIC_FAMILY)
        bar.setContentsMargins(8, 8, 8, 0)
        v.addLayout(bar)
        self.ltic_stack = QStackedWidget()
        for page in (self._tab_ltic(), self._tab_lars(), self._tab_algo12(), self._tab_kalman()):
            self.ltic_stack.addWidget(scrolled(page))
        v.addWidget(self.ltic_stack, 1)
        self.ltic_pick.currentIndexChanged.connect(self._ltic_page)
        self._ltic_page(0)
        return w

    def _algo_bar(self, family):
        """The bar at the top of the PID and LTIC tabs (build 72): the algorithm
        whose settings are shown, Make active (LA, asked first), and the one
        the board runs. Picking sends nothing."""
        bar = QHBoxLayout()
        bar.addWidget(QLabel("Algorithm:"))
        pick = QComboBox()
        for n, name in family:
            pick.addItem(f"{n} — {name}", n)
        pick.setToolTip("Whose settings this tab shows. It sends nothing: the board\n"
                        "runs the algorithm LA chose, as it says beside")
        bar.addWidget(pick)
        make = QPushButton("Make active (LA)")
        make.setToolTip("Switch the board's loop to the algorithm shown (LA n) - asks\n"
                        "first. Not saved: ES ALGO keeps it after a reboot")
        make.clicked.connect(lambda: self._make_active(pick))
        bar.addWidget(make)
        runs = QLabel("")
        self._tone(runs)
        bar.addWidget(runs)
        bar.addStretch(1)
        return bar, pick, make, runs

    def _algo_runs(self, pick, make, runs):
        """Say which algorithm the board runs, beside the one shown."""
        n = pick.currentData()
        a = self._active_algo
        if a is None:
            text = "the board's algorithm: not known yet"
        elif a == n:
            text = "the board runs this one"
        else:
            name = ALGO_NAMES.get(a)
            text = f"the board runs {a} — {name}" if name else f"the board runs algorithm {a}"
        runs.setText(text)
        make.setEnabled(a != n)

    def _algo_follow(self, algo):
        """The board changed algorithm: its page on whichever tab has it, and
        what the board runs said on both."""
        for attr in ("pid", "ltic"):
            pick = getattr(self, "pid_algo" if attr == "pid" else "ltic_pick", None)
            if pick is None:
                continue
            nums = [pick.itemData(i) for i in range(pick.count())]
            if algo in nums:
                pick.setCurrentIndex(nums.index(algo))
            if attr == "pid":
                self._algo_runs(pick, self.pid_make, self.pid_runs)
            else:
                self._algo_runs(pick, self.ltic_make, self.ltic_runs)

    def _make_active(self, pick):
        n = pick.currentData()
        if not self.worker.isRunning():
            QMessageBox.information(self, "LA", "Connect to the board first.")
            return
        self.confirm_send(f"LA {n}",
                          f"Switch the board's loop to algorithm {n} — {ALGO_NAMES[n]} "
                          f"(LA {n})?\n\nIt changes at once, and the Raw monitor says what to "
                          "watch. It is not saved: ES ALGO keeps it after a reboot.")

    def _ltic_page(self, i=None):
        """Show the picked algorithm's page, and say which one the board runs."""
        if i is None:
            i = self.ltic_pick.currentIndex()
        self.ltic_stack.setCurrentIndex(max(0, i))
        self._algo_runs(self.ltic_pick, self.ltic_make, self.ltic_runs)

    def _tab_kalman(self):
        """Algorithm 13, the Kalman filter: its five settings, and what it has
        measured (KL). The board saves each as it is set - no ES."""
        w = QWidget()
        g = QGridLayout(w)
        row = 0
        title = QLabel("LTIC-Kalman (algo 13) — Kalman filter: phase, frequency, aging")
        title.setStyleSheet("font-weight:bold;")
        g.addWidget(title, row, 0, 1, 4)
        row += 1
        self.kf_boxes = {}
        for verb, label, lo, hi, dec, step, unit, zero, tip in KALMAN_PARAMS:
            g.addWidget(QLabel(label + ":"), row, 0)
            if verb == "KQ":
                box = QLineEdit()
                box.setPlaceholderText("0 = " + zero)
                val = QDoubleValidator(lo, hi, 12, box)
                val.setNotation(QDoubleValidator.Notation.ScientificNotation)
                box.setValidator(val)
                box.setMinimumWidth(110)
            else:
                box = self._spin(lo, hi, dec, step)
                if zero:
                    box.setSpecialValueText(zero)
            box.setToolTip(tip)
            self.kf_boxes[verb] = box
            g.addWidget(box, row, 1)
            g.addWidget(QLabel(unit), row, 2)
            b = QPushButton(f"Set {verb}")
            b.setToolTip(f"Send {verb} - the board saves it at once (no ES)")
            b.clicked.connect(lambda _, vv=verb: self._kalman_set(vv))
            g.addWidget(b, row, 3)
            row += 1
        rd = QPushButton("Read (KL)")
        rd.setToolTip("Ask the board for the filter's settings and state (KL)")
        rd.clicked.connect(lambda: self.worker.send("KL"))
        g.addWidget(rd, row, 0)
        row += 1
        note = QLabel("Saved on the board as they are set, in their own flash record - "
                      "no ES. R and Q are measured unless pinned: leave KR and KQ at 0 "
                      "except for an experiment. A holdover needs no setting: with no "
                      "phase the filter keeps steering from frequency and aging.")
        note.setWordWrap(True)
        self._tone(note)
        g.addWidget(note, row, 0, 1, 4)
        row += 1
        g.addWidget(QLabel("What the filter says (KL):"), row, 0, 1, 4)
        row += 1
        self.kf_text = QTextEdit()
        self.kf_text.setReadOnly(True)
        self.kf_text.setFont(QFont("Consolas" if os.name == "nt" else "Monospace", 8))
        self.kf_text.setLineWrapMode(QTextEdit.LineWrapMode.NoWrap)
        self.kf_text.setMinimumHeight(170)
        g.addWidget(self.kf_text, row, 0, 1, 4)
        g.setColumnStretch(4, 1)
        self._kl_lines = []
        self._kl_until = 0.0
        return w

    def _kalman_set(self, verb):
        box = self.kf_boxes[verb]
        if verb == "KQ":
            try:
                v = float(box.text().strip() or "0")
            except ValueError:
                QMessageBox.warning(self, "KQ", "KQ: a number from 0 to 1, e.g. 2.5e-7 (0 = adapted)")
                return
            self.worker.send(f"KQ {v:.3e}" if v else "KQ 0")
        elif verb == "KR":
            self.worker.send(f"KR {box.value():.3f}")
        else:
            self.worker.send(f"{verb} {int(round(box.value()))}")

    def _kf_fill(self, verb, v):
        box = getattr(self, "kf_boxes", {}).get(verb)
        if box is None:
            return
        if verb == "KQ":
            box.setText("0" if v == 0 else f"{v:.3e}")
        else:
            box.setValue(v)

    def _kalman_line(self, line):
        """Every received line, for the algo-13 page: KL's listing, and the
        replies to KR / KQ / KT / KC / KF."""
        s = line.rstrip()
        st = s.strip()
        if not st or not hasattr(self, "kf_text"):
            return
        now = time.monotonic()
        if st.startswith("Algo 13 (Kalman"):
            self._kl_lines = [st]
            self._kl_until = now + 2.0
            self._gn_cap_until = 0.0    # a GNSS report is over: not into its pane
            self.kf_text.setPlainText(st)
            return
        if now <= self._kl_until and s.startswith("  "):
            self._kl_lines.append(s)
            self.kf_text.setPlainText("\n".join(self._kl_lines))
            m = re.match(r"\s*KR=([\d.]+) ns(\(meas\))?\s+KQ=([-+0-9.eE]+?)(\(adapt\))?\s+"
                         r"KT=(\d+) s\s+KC=(\d+) s(\(auto\))?", s)
            if m:
                self._kf_fill("KR", 0.0 if m.group(2) else float(m.group(1)))
                self._kf_fill("KQ", 0.0 if m.group(4) else float(m.group(3)))
                self._kf_fill("KT", float(m.group(5)))
                self._kf_fill("KC", 0.0 if m.group(7) else float(m.group(6)))
            m = re.match(r"\s*KF=(\d+) s", s)
            if m:
                self._kf_fill("KF", float(m.group(1)))
            return
        m = re.match(r"k_([RQTCF])=([-+0-9.eE]+)(.*)$", st)
        if m:
            rest = m.group(3)
            v = 0.0 if any(x in rest for x in ("(measured)", "(adapted)", "(auto", "(off)")) \
                else float(m.group(2))
            self._kf_fill("K" + m.group(1), v)

    def _tab_ltic(self):
        """Three-stage ACQ/DPLL/LOCK PID, read from LL, written live."""
        w = QWidget()
        g = QGridLayout(w)
        g.addWidget(QLabel("<b>LTIC 3-stage (algo 10) — stage PID, direct write, live</b>"), 0, 0, 1, 6)

        hdr = ["", "Kp", "Ki", "Kd", "I-limit", ""]
        for c, h in enumerate(hdr):
            g.addWidget(QLabel(f"<b>{h}</b>"), 1, c)

        row = 2
        for stage in ("ACQ", "DPLL", "LOCK"):
            g.addWidget(QLabel(stage), row, 0)
            for c, k in enumerate(("Kp", "Ki", "Kd", "IL"), start=1):
                box = self._spin(0.0, 100000.0, 4, 0.1)
                # ACQ reads Kp and I-limit and nothing else: its branch in
                # ltic_three_stage() never touches Ki or Kd, and the centring
                # pull is a separate global set by ACG. Greyed rather than
                # hidden, so the readback still shows what the board holds —
                # you can see the number, you just cannot be misled into
                # tuning it. Apply still sends all four, because the firmware
                # accepts and stores them and a partial group would look like
                # a fault here.
                if stage == "ACQ" and k in ("Ki", "Kd"):
                    box.setEnabled(False)
                    box.setToolTip("ACQ does not read this — the centring "
                                   "pull is the ACG command")
                self.ltic_boxes[(stage, k)] = box
                g.addWidget(box, row, c)
            btn = QPushButton("Apply")
            btn.setToolTip(f"Send this row ({stage}) to the board. " + "Takes effect at once; not saved until Save (ES LTIC)")
            btn.clicked.connect(lambda _, s=stage: self.apply_ltic_stage(s))
            g.addWidget(btn, row, 5)
            row += 1
            if stage == "ACQ":
                n = QLabel("ACQ uses Kp and I-limit only — Ki/Kd are inert; "
                           "the centring pull is the ACG command")
                self._tone(n)
                g.addWidget(n, row, 1, 1, 5)
                row += 1

        read_btn = QPushButton("Read from device (LL)")
        read_btn.setToolTip("Ask the board for its LTIC settings (LL) and fill these boxes")
        read_btn.clicked.connect(lambda: self.worker.send("LL"))
        g.addWidget(read_btn, row, 0, 1, 3)
        save_btn = QPushButton("Save (ES LTIC)")
        save_btn.setToolTip("Save the LTIC group to the flash ring (ES LTIC) - asks first")
        save_btn.clicked.connect(lambda: self.confirm_send("ES LTIC",
                                 "Commit LTIC tuning to EEPROM?"))
        g.addWidget(save_btn, row, 3, 1, 2)
        revert_btn = QPushButton("Revert (ER)")
        revert_btn.setToolTip("Recall the saved settings from the flash ring (ER): "
                              "undoes every change not saved")
        revert_btn.clicked.connect(lambda: self.confirm_send("ER",
                                   "Reload all parameters from EEPROM?"))
        g.addWidget(revert_btn, row, 5)
        row += 1

        note = QLabel("Values read back from LL. Apply writes one stage live via "
                      "AQ*/DP*/LK* verbs. Nothing is saved until ES.")
        note.setWordWrap(True)
        self._tone(note)
        g.addWidget(note, row, 0, 1, 6)
        row += 1

        # ---- FA damping windows, formerly their own tab ----
        # They belong to the algo-10 stage loop (the damping term's averaging
        # window, split acquisition/steady-state), so they live under it now;
        # a whole tab for two combos was navigation cost without information.
        # The attribute names stay fa_dpll/fa_lock — the FA read-back absorption
        # writes straight into them.
        g.addWidget(QLabel("<b>Damping-term averaging window (FA)</b>"), row, 0, 1, 4)
        row += 1
        fadesc = QLabel("Shorter windows damp a limit cycle but pass more "
                        "short-tau noise. 100 = firmware default.")
        fadesc.setWordWrap(True)
        self._tone(fadesc)
        g.addWidget(fadesc, row, 0, 1, 4)
        row += 1
        g.addWidget(QLabel("DPLL (acquisition):"), row, 0)
        self.fa_dpll = QComboBox(); self.fa_dpll.addItems(FA_VALUES)
        self.fa_dpll.setCurrentText("100")
        g.addWidget(self.fa_dpll, row, 1)
        b1 = QPushButton("Apply FAD")
        b1.setToolTip("Send the damping window used during acquisition (FAD). "
                      "Takes effect at once; not saved until Save (ES LTIC)")
        b1.clicked.connect(lambda: self.worker.send(f"FAD {self.fa_dpll.currentText()}"))
        g.addWidget(b1, row, 2)
        row += 1
        g.addWidget(QLabel("LOCK (steady state):"), row, 0)
        self.fa_lock = QComboBox(); self.fa_lock.addItems(FA_VALUES)
        self.fa_lock.setCurrentText("100")
        g.addWidget(self.fa_lock, row, 1)
        b2 = QPushButton("Apply FAL")
        b2.setToolTip("Send the damping window used in lock (FAL). "
                      "Takes effect at once; not saved until Save (ES LTIC)")
        b2.clicked.connect(lambda: self.worker.send(f"FAL {self.fa_lock.currentText()}"))
        g.addWidget(b2, row, 2)
        row += 1
        readb = QPushButton("Read (FA)")
        readb.setToolTip("Ask the board for both damping windows (FA)")
        readb.clicked.connect(lambda: self.worker.send("FA"))
        g.addWidget(readb, row, 0)
        saveb = QPushButton("Save (ES LTIC)")
        saveb.setToolTip("Save the LTIC group, the damping windows included, to the "
                         "flash ring (ES LTIC) - asks first")
        saveb.clicked.connect(lambda: self.confirm_send("ES LTIC",
                              "Commit FA windows to EEPROM?"))
        g.addWidget(saveb, row, 1, 1, 2)
        row += 1

        g.setRowStretch(row + 1, 1)
        return w

    def _tab_lars(self):
        """Algorithm 11 (LTIC-Lars) parameters on their own tab, mirroring the
        algo-10 LTIC tab for a consistent view."""
        w = QWidget()
        g = QGridLayout(w)
        row = 0
        title = QLabel("LTIC-Lars (algo 11) — continuous PI (after Lars Walenius)")
        title.setStyleSheet("font-weight:bold;")
        g.addWidget(title, row, 0, 1, 6); row += 1

        self.lars_boxes = {}
        grid = QGridLayout()
        for c, (verb, (label, lo, hi, dec)) in enumerate(LARS_PARAMS.items()):
            gr, gc = divmod(c, 3)          # 3 params per row
            cell = QVBoxLayout()
            cell.addWidget(QLabel(label))
            box = self._spin(lo, hi, dec, 0.1 if dec else 1.0)
            self.lars_boxes[verb] = box
            cell.addWidget(box)
            btn = QPushButton("Set")
            btn.setToolTip(f"Send {verb} to the board. " + "Takes effect at once; not saved until Save (ES LTIC)")
            btn.clicked.connect(lambda _, v=verb: self.apply_lars_param(v))
            cell.addWidget(btn)
            holder = QWidget(); holder.setLayout(cell)
            grid.addWidget(holder, gr, gc)
        gwrap = QWidget(); gwrap.setLayout(grid)
        g.addWidget(gwrap, row, 0, 1, 6); row += 1

        read11 = QPushButton("Read all (LG/LD/…)")
        read11.setToolTip("Ask the board for every algorithm-11 parameter and fill these boxes")
        read11.clicked.connect(self.read_lars_params)
        g.addWidget(read11, row, 0, 1, 2)
        saveb = QPushButton("Save (ES LTIC)")
        saveb.setToolTip("Save the LTIC group, algorithm 11's parameters included, to "
                         "the flash ring (ES LTIC) - asks first")
        saveb.clicked.connect(lambda: self.confirm_send(
            "ES LTIC", "Save LTIC + Lars params to the flash ring?"))
        g.addWidget(saveb, row, 2, 1, 2); row += 1

        note = QLabel("gain=0 means auto from CT calibration; set a non-zero LG "
                      "for a manual scale. Trend: ACQ=freq-led, PLL=phase, "
                      "LOCK=locked. Saved together with LTIC by ES LTIC.")
        note.setWordWrap(True)
        self._tone(note)
        g.addWidget(note, row, 0, 1, 6); row += 1

        g.setRowStretch(row + 1, 1)
        return w

    def _tab_algo12(self):
        """Algorithm 12 (multi-level accumulator, after Alan Cashin).

        Two scalars and an eleven-row limit table. The Lars tab lays its nine
        parameters out three to a row, which suits nine; with only two the same
        grid stretches each cell across half the window and the Set buttons come
        out enormous. So the scalars go in a fixed-width row here, and the space
        that frees is given to the limit table — which is the thing most likely
        to need changing per oscillator, and which previously had no GUI at all.
        """
        w = QWidget()
        g = QGridLayout(w)
        row = 0
        title = QLabel("LTIC-MLA-Alan (algo 12) — multi-level accumulator (after Alan Cashin, MIS42N)")
        title.setStyleSheet("font-weight:bold;")
        g.addWidget(title, row, 0, 1, 6); row += 1

        # ---- scalars, side by side, not stretched -------------------------
        self.algo12_boxes = {}
        sc = QHBoxLayout()
        for verb, (label, lo, hi, dec) in MLACC_PARAMS.items():
            cell = QVBoxLayout()
            lab = QLabel(label)
            cell.addWidget(lab)
            box = self._spin(lo, hi, dec, 0.1 if dec else 1.0)
            box.setMaximumWidth(110)
            self.algo12_boxes[verb] = box
            cell.addWidget(box)
            btn = QPushButton("Set")
            btn.setToolTip(f"Send {verb} to the board. " + "Takes effect at once; not saved until Save (ES ALGO)")
            btn.setMaximumWidth(110)
            btn.clicked.connect(lambda _, v=verb: self.apply_algo12_param(v))
            cell.addWidget(btn)
            holder = QWidget(); holder.setLayout(cell)
            holder.setMaximumWidth(120)
            sc.addWidget(holder)
        sc.addStretch(1)          # keep the cells at their natural width
        scw = QWidget(); scw.setLayout(sc)
        g.addWidget(scw, row, 0, 1, 6); row += 1

        # ---- per-level phase limits ---------------------------------------
        lt = QLabel("Phase limits per level (ns), the configured table that MF 1 "
                    "uses — a correction fires at the lowest level whose error "
                    "exceeds its limit. List (ML) shows the table in use")
        lt.setWordWrap(True)
        g.addWidget(lt, row, 0, 1, 6); row += 1

        # Two columns, not four. Each cell is a label plus a spin box, and at four
        # across the tab demanded about 770 px — more than the splitter would give
        # the right-hand panel, so the plots were squeezed to a third of the window.
        # A splitter cannot shrink a pane below its minimum size hint, so the tab
        # content has to be narrow rather than the splitter told to be firmer.
        # The per-row Set buttons are gone too: one button sends the whole table,
        # which is what you want after adjusting several rows anyway.
        self.algo12_lim = {}
        lim = QGridLayout()
        lim.setHorizontalSpacing(14)
        lim.setVerticalSpacing(2)
        for i, secs in enumerate(MLACC_LEVEL_SECS):
            gr, gc = divmod(i, 2)
            tag = QLabel(f"{secs}s")
            tag.setMinimumWidth(38)
            tag.setAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
            box = self._spin(0.0, 500000.0, 0, 500.0)
            box.setMaximumWidth(84)
            self.algo12_lim[i] = box
            lim.addWidget(tag, gr, gc * 2)
            lim.addWidget(box, gr, gc * 2 + 1)
        lim.setColumnStretch(4, 1)
        limw = QWidget(); limw.setLayout(lim)
        g.addWidget(limw, row, 0, 1, 6); row += 1

        # ---- actions -------------------------------------------------------
        acts = QHBoxLayout()
        read12 = QPushButton("Read all")
        read12.setToolTip("Ask the board for the algorithm-12 parameters and its limit table")
        read12.clicked.connect(self.read_algo12_params)
        acts.addWidget(read12)
        setlim = QPushButton("Send limits")
        setlim.setToolTip("Send the configured limit table, one MLP per level "
                          "(the table MF 1 uses). Takes effect at once; not saved "
                          "until Save (ES ALGO)")
        setlim.clicked.connect(self.apply_algo12_limits)
        acts.addWidget(setlim)
        listb = QPushButton("List (ML)")
        listb.setToolTip("Print every algorithm-12 parameter in the Raw monitor (ML)")
        listb.clicked.connect(lambda: self.worker.send("ML"))
        acts.addWidget(listb)
        saveb = QPushButton("Save (ES ALGO)")
        saveb.setToolTip("Save the algorithm group, algorithm 12's block included, to "
                         "the flash ring (ES ALGO) - asks first")
        saveb.clicked.connect(lambda: self.confirm_send(
            "ES ALGO", "Save the algorithm group, algorithm 12's block included, "
                       "to the flash ring?"))
        acts.addWidget(saveb)
        acts.addStretch(1)
        actw = QWidget(); actw.setLayout(acts)
        g.addWidget(actw, row, 0, 1, 6); row += 1

        note = QLabel(
            "Input is phase in nanoseconds from the LTIC detector, which is "
            "required — there is no fallback. gain=0 "
            "takes the scale from the CT calibration. run level forces a "
            "correction when reached, whatever the limits say. There is no time "
            "constant to set: the error picks its own averaging time.\n"
            "UNTUNED — only the 128 s limit was ever derived (125 ns, from "
            "10 MHz +/-0.01 Hz); Alan describes the rest as arbitrary.")
        note.setWordWrap(True)
        self._tone(note)
        g.addWidget(note, row, 0, 1, 6); row += 1

        g.setRowStretch(row, 1)
        return w

    def absorb_algo12_limit(self, line):
        """Fill one limit box from MLP's reply,
        'configured lim[6]=126ns (32350 units over 128s)'."""
        # The boxes hold the CONFIGURED table (build 79): MLP n prints a row of
        # it, MLP n v sets one and answers the same way, and builds before 78
        # printed "lim[6]=..." without "configured", which matches too. The
        # number taken is the first after the "=", the nanoseconds the boxes
        # hold. ML's rows, "     6:   128s    126 ns =   32350 units", are the
        # table IN USE - since build 78 the automatic one under MF 0, 2 and 3 -
        # and fill nothing: taken here, as they always were, so that no other
        # reader takes them, and left to the Raw monitor. Filled from them, the
        # boxes showed the automatic table, and Send limits copied it into the
        # configured one.
        m = re.search(r"\blim\[(\d+)\]\s*=\s*(\d+)", line)
        if not m:
            return bool(re.match(r"\s*\d+:\s*\d+s\s+\d+\s*ns\s*=\s*-?\d+", line))
        level, val = int(m.group(1)), int(m.group(2))
        box = self.algo12_lim.get(level)
        if box is None:
            return False
        box.blockSignals(True)
        box.setValue(float(val))
        box.blockSignals(False)
        return True

    def apply_algo12_limits(self):
        """Send the whole limit table, one MLP per level.

        One button rather than eleven: after changing a limit you almost always
        want to change its neighbours too, and eleven Set buttons cost the width
        that the plots need.
        """
        vals = {lv: int(b.value()) for lv, b in self.algo12_lim.items()}
        if any(v < 1 for v in vals.values()):
            # Zero means "never read back", not "set this to zero". Sending it
            # would be eleven rejected commands, or worse on a firmware that
            # accepted it.
            QMessageBox.information(
                self, "Limits not read",
                "Some rows are still zero, which means the table has not been "
                "read from the board yet.\n\nPress \u201cRead all\u201d first, "
                "then adjust and send.")
            return
        for level in sorted(vals):
            self.worker.send(f"MLP {level} {vals[level]}")

    def _tab_help(self):
        """Command reference, grouped the way the firmware's own H output is.
        Kept in sync with gpsdo_cli.cpp — if a verb changes there, change it
        here too, or the console starts lying to the operator."""
        w = QWidget()
        outer = QVBoxLayout(w)

        intro = QLabel(
            "Firmware CLI reference. Anything here can also be typed into the "
            "manual command box at the bottom of the window. Most parameter "
            "verbs READ when given no argument and WRITE when given one "
            "(e.g. <b>LG</b> shows the gain, <b>LG 0.3</b> sets it). "
            "Settings marked auto-saved are stored at once; the rest last until "
            "a reboot unless you run <b>ES</b>.")
        intro.setWordWrap(True)
        intro.setTextFormat(Qt.RichText)
        self._tone(intro)
        outer.addWidget(intro)

        body = QTextEdit()
        body.setReadOnly(True)
        body.setFont(QFont("Consolas" if os.name == "nt" else "Monospace", 9))

        sections = [
            ("General", [
                ("V",           "Version, authors and links - and the CRC-32 of"),
                ("",            "  the flash image, computed at boot from the flash"),
                ("",            "  itself. Unlike the compile timestamp it cannot be"),
                ("",            "  stale: the Arduino builder reuses object files, so"),
                ("",            "  a sketch that has not been edited keeps an older"),
                ("",            "  date. When a log and a memory disagree, this is"),
                ("",            "  the number to trust."),
                ("H / ?",       "Firmware help (H TZ for timezone details)"),
                ("SW",          "Stack watermarks, heap, uptime source, MCU ppm -"),
                ("",            "  and CPU load PER TASK, busiest first, averaged"),
                ("",            "  over a real 100 s window of one-second buckets."),
                ("",            "  Measured on the Cortex-M4 cycle counter at every"),
                ("",            "  context switch, so it is exact rather than"),
                ("",            "  sampled. Interrupt time lands on whichever task"),
                ("",            "  was interrupted: read it as 'the processor was"),
                ("",            "  here', not 'this task used this'."),
                ("RB",          "Reboot (warm — settings kept)"),
                ("CR YES",      "Cold restart: wipe the flash ring, factory defaults"),
                ("BL [%]",      "TFT backlight brightness, 30..100 percent — auto-saved."),
                ("",            "  100 (the default) is also the electrically quietest"),
                ("",            "  setting: the dimmer stage stops switching entirely"),
                ("",            "  and the 3V3 rail that feeds VDDA — the ADC"),
                ("",            "  reference, the phase reading, the Vctl monitor — is"),
                ("",            "  left alone. Dimming trades a little rail noise for"),
                ("",            "  load and heat in an enclosure coupled to the OCXO."),
                ("",            "  Compiled in with any TFT; bare BL reports it."),
            ]),
            ("Reporting", [
                ("RH / RD",     "Report format: human readable / tab delimited"),
                ("",            "  The plots and the CSV need RH."),
                ("RP / RR",     "Report pause / resume"),
                ("TL 0|1",      "Per-task CPU load on the telemetry line, as a"),
                ("",            "  TL: field at the end of the sensor row. Off at"),
                ("",            "  every boot and never stored - it is a bench"),
                ("",            "  diagnostic, not a setting. SW shows the same"),
                ("",            "  numbers once without turning the line on."),
                ("F",           "Flush the frequency ring buffers"),
                ("T [0|1|baud]", "GPS tunnel on USB for u-center: T, T 1 or T <baud>"),
                ("",            "  open it (baud: the GPS UART's rate, kept after"),
                ("",            "  it), T 0 closes it - over Bluetooth, or typed"),
                ("",            "  into the tunnel after a second's pause. Open"),
                ("",            "  until then (up to build 74: 300 s). Not while"),
                ("",            "  the receiver restarts (GR)"),
                ("CS",          "Correction statistics: RMS of the loop's own"),
                ("",            "  corrections over the last 100 / 1k / 10k / 100k"),
                ("",            "  CORRECTIONS - not seconds, because the rate"),
                ("",            "  depends on the algorithm (algo 11 steers once a"),
                ("",            "  second, algo 10 once per LIV). CS measures the"),
                ("",            "  interval and prints what the windows span."),
                ("",            "  Also in fractional frequency once CT has run."),
                ("",            "  Counted only while locked and not calibrating."),
                ("",            "  Says whether the LOOP IS SETTLED, not whether"),
                ("",            "  the OUTPUT IS GOOD - a noisy detector makes the"),
                ("",            "  loop chase noise and this reports it faithfully."),
            ]),
            ("Discipline mode", [
                ("MH / MD",     "Mode holdover / mode disciplined"),
                ("",            "  On algos 10-13 the holdover model may steer the DAC"),
                ("",            "  in a holdover instead of freezing it (HM, below)."),
                ("TEST [ON|OFF]", "Test mode: the loop off and the DAC yours (SP,"),
                ("",            "  up/dp), to find the span window and the like by"),
                ("",            "  hand. Nothing is written to the flash: ES, EE, EL,"),
                ("",            "  CR, the calibrations, LRN R, SPAN CLR and every"),
                ("",            "  setting that saves itself are refused until TEST"),
                ("",            "  OFF; bare, they still report. TEST OFF puts back"),
                ("",            "  the code the test began at and the loop takes over"),
                ("",            "  as after a holdover. Every display shows it."),
                ("",            "  Not during a calibration or the warm-up. RAM only:"),
                ("",            "  a reboot ends it. TEST alone: on or off, how long."),
                ("LA <0-13>",   "Loop algorithm select. 10 = LTIC 3-stage,"),
                ("",            "  11 = LTIC-Lars, 12 = LTIC-MLA-Alan (multi-level"),
                ("",            "  accumulator), 13 = LTIC-Kalman (phase, freq,"),
                ("",            "  aging). Make active on the PID and LTIC tabs"),
                ("",            "  sends it, after asking."),
                ("SP <n>",      "Set the PWM DAC directly (1-65535) — manual override."),
                ("",            "  A whole-LSB intent, so it clears the fine fraction"),
                ("",            "  (see DAC). CT, LC, the ramps and holdover do too."),
                ("up1 / up10",  "Raise the DAC code by 1 / 10 LSB (16-bit), by hand"),
                ("",            "  like SP; refused while a calibration runs"),
                ("dp1 / dp10",  "Lower the DAC code by 1 / 10 LSB, the same way"),
                ("DAC",         "No argument: report. Which path is driving the pin,"),
                ("",            "  the 24-bit code beside the 16-bit view the displays"),
                ("",            "  and the flash ring use, the fraction between them,"),
                ("",            "  one step in uHz and fractional frequency for both"),
                ("",            "  widths, and the commanded Vctl beside the measured"),
                ("",            "  one. They are compared: more than half a volt apart"),
                ("",            "  and it says so, because that is the only evidence"),
                ("",            "  the firmware has that the jumper and the setting"),
                ("",            "  disagree. It cannot see the jumper."),
                ("DAC PWM",     "Select the output path. All three are compiled in;"),
                ("DAC DITH",    "  the JUMPERS switch the signal and this tells the"),
                ("DAC EXT",     "  firmware which path it is steering, so the step"),
                ("",            "  size, the telemetry and the fine path describe what"),
                ("",            "  is actually connected. ES ALGO keeps it - it does"),
                ("",            "  not save itself (DV, AV and VS save the same group)."),
                ("",            "  Unset defaults to DITH. PWM and DITH share PB9, so"),
                ("",            "  choosing PWM does not tear the DMA down - it writes"),
                ("",            "  the same code with the low 8 bits cleared, which is"),
                ("",            "  the same voltage plain PWM gave. That makes a"),
                ("",            "  dither on/off comparison a command, not a reflash."),
                ("",            "  'fine: ACTIVE' means a correction smaller than one"),
                ("",            "  16-bit step is applied rather than truncated away."),
                ("",            "  That matters more than it sounds: the truncation it"),
                ("",            "  replaces discarded such a correction ENTIRELY, not"),
                ("",            "  partly, because rounding back to the same code also"),
                ("",            "  skipped the write. It follows the ACTIVE path -"),
                ("",            "  selecting PWM really does give the resolution up."),
                ("",            "  The Hz figures need CT — without it the resolution"),
                ("",            "  is real but its meaning in frequency is unknown,"),
                ("",            "  and the command says that instead of guessing."),
                ("DV <v>",      "Volts at full code, for the report's 'commanded'"),
                ("",            "  (2.50..5.50). 3.30 — the default — is the PWM model;"),
                ("",            "  set 4.096 on an AD5680 board (an ADR4540 reference)"),
                ("",            "  or the report flags a false MISMATCH. Three decimals"),
                ("",            "  are kept. Auto-saved (ES ALGO)."),
                ("AV <x>",      "Divide ratio of the divider before the ADC pin"),
                ("",            "  (1.00..10.00, default direct). Scales 'measured' and"),
                ("",            "  every Vctl display. With a 10k+10k sense divider at"),
                ("",            "  the DAC output: DV 4.096 + AV 2.00 make the check"),
                ("",            "  exact. Auto-saved (ES ALGO)."),
                ("VS [VCC|VREF]","What the PA0 divider is jumpered to — auto-saved"),
                ("",            "  (ES ALGO). VCC (the default) is the 5 V rail, as on"),
                ("",            "  every board before V3; VREF is the voltage"),
                ("",            "  reference, and the DAC report then checks the"),
                ("",            "  reading against DV and complains past 5 percent —"),
                ("",            "  a reference missing, sagging or simply not the part"),
                ("",            "  that was fitted."),
                ("SPAN",        "EFC span jumper on PB14 (GPSDO_SPAN_SENSE): which"),
                ("",            "  position it is in and the CT calibration each"),
                ("",            "  position carries - one K per position, because the"),
                ("",            "  reduced span is a different plant (3-4x on the V3"),
                ("",            "  prototype). Jumper fitted = PB14 to ground ="),
                ("",            "  REDUCED; open or unwired = FULL, so a board without"),
                ("",            "  the wire keeps its one calibration. When the jumper"),
                ("",            "  moves the loop takes that position's K and the code"),
                ("",            "  is remapped so the EFC pin keeps its voltage - once"),
                ("",            "  a code pair is known, which the firmware learns by"),
                ("",            "  itself from a move made while locked or from a CT -"),
                ("",            "  not from a code held in holdover, set by hand (SP,"),
                ("",            "  up/dp), or far from where CT found 10 MHz there."),
                ("",            "  A position with no CT of its own runs on the"),
                ("",            "  other's while CT starts by itself: with a GPS fix,"),
                ("",            "  never in holdover, up to four tries (at once, then"),
                ("",            "  10, 20 and 40 min after a failure). The DAC report"),
                ("",            "  prints the same lines. Auto-saved."),
                ("SPAN CLR <p>", "Forget one position's calibration, FULL or REDUCED -"),
                ("",            "  for one measured in the wrong place, typically a"),
                ("",            "  board calibrated before PB14 was wired. The first"),
                ("",            "  CT in the other position usually catches it alone."),
                ("AP",          "Arm picDIV (resync the divider to 1PPS)"),
            ]),
            ("Calibration", [
                ("C",           "Auto-calibration: centre the PWM"),
                ("CT",          "Calibrate + auto-tune: measures K, tunes PID (algos 3-9)"),
                ("",            "  and both LTIC loops (10 and 11)"),
                ("LC",          "LTIC self-calibrate: ns/V, zero offset, range"),
                ("LL",          "List all LTIC parameters and state"),
                ("LRM [0|1]",   "Phase read: 1 = a line through the burst, read at"),
                ("",            "  the PPS edge (default), 0 = the old median"),
                ("LB",          "Counts since boot - edges caught, lines read,"),
                ("",            "  bursts refused and why, readings kept, thirds"),
                ("",            "  left out, typical-bend moves - then the last"),
                ("",            "  burst, conversion by conversion"),
                ("LNV / LZO / LRN", "Calibration: ns per volt, zero-offset V, range ns"),
                ("LPOL [-1/0/1]", "PWM->phase polarity (0 = not set — the loop holds"),
                ("",            "  until it is; LC measures it, so run LC)"),
                ("SAW 0|1",     "Sawtooth (qErr) correction on/off. With no argument"),
                ("",            "  it also reports the receiver's own mode bit and how"),
                ("",            "  often the paired lookup found its pulse. A paired"),
                ("",            "  count near the total means TIM-TP arrives before"),
                ("",            "  the pulse it describes, as the datasheet says; near"),
                ("",            "  zero means the frames are late on that module and"),
                ("",            "  the correction is being SKIPPED, not misapplied."),
            ]),
            ("PID algorithms 3-9", [
                ("LP [n]",      "List PID parameters (algo n, or the current one)"),
                ("KP n val",    "Set Kp for algo n"),
                ("KI n val",    "Set Ki for algo n"),
                ("KD n val",    "Set Kd for algo n"),
                ("IL n val",    "Set I_LIMIT for algo n"),
                ("BC / BS",     "Algo 8 blend crossover / blend scale (Hz)"),
                ("NS [val]",    "Algo 9 neural-net max step (LSB)"),
            ]),
            ("Algorithm 10 — LTIC 3-stage", [
                ("AQP / AQL",   "ACQ stage: Kp and I_LIMIT — the two it reads"),
                ("AQI / AQD",   "ACQ Ki / Kd — STORED BUT INERT. The ACQ branch"),
                ("",            "  uses Kp only; the centring pull is ACG."),
                ("DPP/DPI/DPD/DPL", "DPLL stage PID: Kp / Ki / Kd / I_LIMIT"),
                ("LKP/LKI/LKD/LKL", "LOCK stage PID: Kp / Ki / Kd / I_LIMIT"),
                ("LAT / LDT / LIV", "ACQ threshold, DPLL->LOCK threshold, LOCK interval s"),
                ("FA / FAD / FAL", "Damping average window, seconds: both stages / DPLL"),
                ("",            "  only / LOCK only. 10, 100 or 1000; 100 is the"),
                ("",            "  default and is bit-for-bit the raw frequency"),
                ("",            "  error, so shortening one is a deliberate act."),
                ("LCV [V]",     "ACQ centring target (0 = range middle)"),
                ("ACG g [cap]", "ACQ centring drive: LSB per volt and max step"),
            ]),
            ("Algorithm 11 — LTIC-Lars", [
                ("LG [val]",    "Gain. 0 = auto from the CT calibration, else a manual scale"),
                ("LD [val]",    "Damping"),
                ("LTC [s]",     "Loop time constant (1-600 s)"),
                ("LFD [n]",     "Filter divisor — pre-filter constant = LTC / this"),
                ("LTO [V]",     "TIC offset: phase target, in VOLTS. Stored as ADC"),
                ("",            "  counts; the reply prints both. This is the same"),
                ("",            "  physical point as LZO on algo 10 — if the two"),
                ("",            "  disagree, the loops are aiming at different zeros."),
                ("LPL [ns]",    "Lock phase limit — the window width"),
                ("LPF [n]",     "Lock factor: window must hold for LPF x LTC seconds"),
                ("LTK [val]",   "Temperature coefficient feed-forward (0 = off)"),
                ("LTR [V]",     "Temperature reference, in VOLTS (stored as counts)"),
                ("",            "  Trend: ACQ = frequency-led, PLL = phase, LOCK = locked"),
            ]),
            ("LTIC-MLA-Alan (algo 12) — multi-level accumulator", [
                ("MG [v]",      "Gain, LSB per ns. 0 = derive it from the CT"),
                ("",            "  calibration, which is usually what you want."),
                ("",            "  NOT the same quantity as algo 11's LG, even"),
                ("",            "  though both print 'LSB per ns'. Copying LG"),
                ("",            "  here cost a 2.3 h limit cycle on 26.08"),
                ("",            "  (2.130 typed against a measured 31.3). The"),
                ("",            "  board now says so if the two disagree."),
                ("MR [n]",      "Force a correction once level n is reached,"),
                ("",            "  whatever the limits say (default 7 = 256 s)."),
                ("MM [0|1]",    "How a correction reaches the pin: 1 = calm,"),
                ("",            "  ramped (the default), 0 = the original path."),
                ("MLP <n> [ns]","Configured phase limit for level n: the"),
                ("",            "  table MF 1 uses, saved by ES ALGO. Without"),
                ("",            "  a value it prints the configured one; ML"),
                ("",            "  lists the table actually in use."),
                ("MF [0-3]",    "Where the limits come from, INDEPENDENTLY of MG:"),
                ("",            "  0 default (= 2), 1 stored table,"),
                ("",            "  2 sigma formula, 3 measured. The gain belongs"),
                ("",            "  to the oscillator, the limits to the site's"),
                ("",            "  phase noise. 0 used to mean 'follow MG', so"),
                ("",            "  typing a gain silently swapped the limit"),
                ("",            "  table too; that coupling is gone. Ask for the"),
                ("",            "  hand-edited MLP table with MF 1."),
                ("MFT [s]",     "MF 3 only: how long between corrections that"),
                ("",            "  noise alone triggers. Every per-level"),
                ("",            "  multiplier follows from it. Default 3600."),
                ("ML",          "List gain, run level, limit source and limits"),
                ("ES ALGO",     "Save the algo-12 block (with the algorithm group)"),
                ("",            ""),
                ("",  "After Alan Cashin (MIS42N). Input is phase in ns from"),
                ("",  "the LTIC detector — about 1 ns, against 100 ns for the"),
                ("",  "frequency counter this first used. That first version"),
                ("",  "was blind: a disciplined oscillator sits far below 1 Hz"),
                ("",  "of error, so the count read zero and nothing ever"),
                ("",  "accumulated. The detector is REQUIRED - LA 12 refuses"),
                ("",  "without it. The old fallback integrated quantisation"),
                ("",  "noise into a random walk and destroyed the lock."),
                ("",  ""),
                ("",  "Readings accumulate into levels: level n covers 2^n"),
                ("",  "seconds. A correction is applied at the LOWEST level"),
                ("",  "whose error exceeds that level's limit, so a large error"),
                ("",  "acts within 2 s and a small one waits for a longer"),
                ("",  "average. The error chooses its own time constant -"),
                ("",  "there is no LTC to set."),
                ("",  ""),
                ("",  "UNTUNED: only the 128 s limit was ever derived (125 ns,"),
                ("",  "from the 10 MHz +/-0.01 Hz specification). Alan calls the"),
                ("",  "rest arbitrary, so they are exposed for editing."),
                ("",  "Trend vocabulary: WAIT (no data yet), SYNC (5 s"),
                ("",  "settle after the divider arms), FLL (detector railed,"),
                ("",  "frequency pull-in), NOPH (no valid phase, PWM frozen),"),
                ("",  "NoPL (set LPOL first), NoCT (run CT first), ACQ, LOCK,"),
                ("",  "and CORR / ZC on the seconds a correction or a"),
                ("",  "zero-crossing cancellation is applied. Brief CORR and ZC"),
                ("",  "flashes are normal and healthy - a correcting loop is a"),
                ("",  "working loop."),
            ]),
            ("LTIC-Kalman (algo 13) — Kalman filter", [
                ("KL",          "List the filter state: the phase, frequency and"),
                ("",            "  aging it believes, how well it believes them,"),
                ("",            "  what R and Q it has measured, and how many"),
                ("",            "  readings the innovation gate threw away."),
                ("KR [ns]",     "Measurement noise. 0 = measure it from the"),
                ("",            "  detector's own first differences (the default,"),
                ("",            "  and what you want). Set it only to pin the"),
                ("",            "  filter for an experiment."),
                ("KQ [v]",      "Process noise, (ns/s)^2 per s. 0 = adapt it from"),
                ("",            "  the innovation sequence (the default)."),
                ("KT [s]",      "Phase horizon: how quickly the control nulls the"),
                ("",            "  estimated phase. Default 100 s. Shorter follows"),
                ("",            "  GPS harder, longer leans on the oscillator."),
                ("",            "  Also sets the patience of the stall check:"),
                ("",            "  five horizons far out and the picDIV is re-armed."),
                ("KC [s]",      "Controller horizon: how fast the phase is nulled."),
                ("",            "  0 = auto = KT/3 (33 s at the default KT 100)."),
                ("KF [s]",      "Horizon while a disturbance lasts (default 16 s,"),
                ("",            "  0 = off): from the moment the phase is plainly"),
                ("",            "  out until it has been home for two minutes."),
                ("",            "  KR/KQ/KT/KC/KF are saved on entry, in their own flash"),
                ("",            "  ring record — no ES needed."),
                ("",            "Holdover needs no setting: with no phase the"),
                ("",            "  filter stops updating and keeps steering from"),
                ("",            "  frequency and aging. The trend shows HOLD."),
                ("",            ""),
            ]),
            ("Holdover model — algorithms 10-13 (build 72)", [
                ("HM",          "No argument: report. State, what was learned (ageing"),
                ("",            "  per day, per hPa, per degree or mA), and this board's"),
                ("",            "  measured holdover: model against a frozen DAC after"),
                ("",            "  2, 6, 12 and 24 h. States: OFF, LEARN (under 24 h in"),
                ("",            "  lock), CHECK (learned, not yet shown to beat a frozen"),
                ("",            "  DAC), READY, STEER (steering a holdover now)."),
                ("HM 0|1|2",    "0 = every holdover frozen, as before build 72."),
                ("",            "  1 = auto (the default): the model steers a holdover"),
                ("",            "  once it has learned 24 h in lock AND its own virtual"),
                ("",            "  holdovers - one every 3 h, scored against the code"),
                ("",            "  the loop really wrote - have beaten a frozen DAC."),
                ("",            "  2 = steer as soon as 24 h are learned."),
                ("HM X <src>",  "The model's second input: BMP (default), AHT, LM75"),
                ("",            "  (temperatures), INA (oven current) or OFF. Pressure,"),
                ("",            "  the first, is always the BMP280's."),
                ("HM P 0|1",    "Pressure term on/off (default on)"),
                ("HM A 0|1",    "Ageing term on/off (default on)"),
                ("HM TAU <min>", "Lag of the inputs, 10..720 minutes (default 120)"),
                ("HM MEM <h>",  "Memory of the fit, 12..240 hours (default 48)"),
                ("HM RESET",    "Forget what was learned and start again. Changing X,"),
                ("",            "  P, A, TAU or MEM does the same, and so do a span"),
                ("",            "  jumper move and another DAC path."),
                ("",            "  All auto-saved (ES HM). The model itself lives in"),
                ("",            "  RAM: a reboot starts the 24 h again."),
                ("",            ""),
                ("",  "In lock the model only learns - it never touches the loop."),
                ("",  "In a holdover (MH, or automatic) it writes the DAC once a"),
                ("",  "minute and prints the expected time error at the start and"),
                ("",  "every hour; a holdover it does not steer says why. SP, a"),
                ("",  "sweep, a calibration, HM 0 or an input that jumps stops the"),
                ("",  "steering and leaves the DAC where it is. Without CT the"),
                ("",  "errors are in LSB*h, not us. Algorithm 9 keeps its own"),
                ("",  "thermal holdover; HM does not apply to it."),
            ]),
            ("Receiver: integrity, masks, delays, systems (build 72)", [
                ("GI",          "No argument: report. Antenna supervisor, jamming"),
                ("",            "  monitor and spoofing detector as the receiver states"),
                ("",            "  them, and its elevation mask, C/N0 floor, delays and"),
                ("",            "  systems beside the ones set here; what the receiver"),
                ("",            "  is (MON-VER), the survey-in and the last restart."),
                ("",            "  GE, GC, CD and GNSS without an argument print the"),
                ("",            "  same report. The GNSS tab reads it."),
                ("GI <faults>", "Faults that START A HOLDOVER, like a lost fix: any of"),
                ("",            "  ANT JAM SPOOF, or ALL; 0 (the default) = report"),
                ("",            "  only. A fault counts from the second report in a"),
                ("",            "  row until a minute after the last; the holdover ends"),
                ("",            "  after 10 s of reference without it. Jamming counts"),
                ("",            "  only in the receiver's CRITICAL state, which needs"),
                ("",            "  its interference monitor enabled (CFG-ITFM)."),
                ("GE <deg>|OFF", "Elevation mask, 0..60 degrees. OFF = the receiver's"),
                ("",            "  own (the firmware's boot configuration sets 5)."),
                ("GC <dBHz>|OFF", "Per-satellite C/N0 floor, 1..50 dBHz. OFF = the"),
                ("",            "  receiver's own."),
                ("CD <ns> [ns]", "Antenna cable delay (-20000..20000 ns) and, optional,"),
                ("",            "  user delay (+-1000000 ns). CD OFF = the receiver's"),
                ("",            "  own. They move the PPS, and the loop follows: set"),
                ("",            "  once, before a run. About 5 ns per metre of RG58."),
                ("GNSS <list>|OFF", "Constellations: any of GPS GAL GLO BDS QZSS SBAS,"),
                ("",            "  e.g. GNSS GPS,GAL,QZSS. GPS is always kept. An M8T"),
                ("",            "  runs at most three of GPS/GAL/GLO/BDS; a LEA-6T has"),
                ("",            "  no CFG-GNSS and refuses. The receiver may restart"),
                ("",            "  its tracking. OFF = what it had."),
                ("GSIG <list>|OFF", "Signals of a u-blox F9 module (CFG-SIGNAL): L1 -"),
                ("",            "  each system's L1 signal alone - L1L2 or L1L5 - a"),
                ("",            "  second band beside it - or by name: GPS L2C, GAL"),
                ("",            "  E5B (or GPS_L2C,GAL_E5B). Each system's L1 signal"),
                ("",            "  is always kept. Only the signals the module has"),
                ("",            "  are written, and the GNSS tab offers only those."),
                ("",            "  A change restarts its tracking. OFF = what it"),
                ("",            "  had; a u-blox 6, 7 or 8 has none."),
                ("",            "  All auto-saved (ES GNSS). Nothing is written to the"),
                ("",            "  receiver unless set; what is set goes to its RAM and"),
                ("",            "  again at every boot (CFG-NAV5/NAVX5/TP5/GNSS, or"),
                ("",            "  CFG-VALSET on an F9). A receiver that took no"),
                ("",            "  UBX command at boot - a clone - is sent nothing."),
                ("GR [start]",  "Restart the GNSS module: HOT (the default), WARM or"),
                ("",            "  COLD. A controlled software reset (UBX-CFG-RST);"),
                ("",            "  then it is set up again as at boot, GE GC CD GNSS"),
                ("",            "  GSIG are sent again and a new survey-in starts, with"),
                ("",            "  SVT / SVA - unless it kept Time Mode and they have"),
                ("",            "  not changed. The loop holds over until it is back."),
                ("",            "  Send and restart on the GNSS tab ends with it;"),
                ("",            "  the tab follows a GR typed here as well."),
                ("",            "  Refused during a calibration and while the GPS"),
                ("",            "  tunnel (T) is open; T is refused while it runs."),
            ]),
            ("Storage (flash ring)", [
                ("ES [obj]",    "Save settings. Group: TZ / PID / LTIC / FLAGS /"),
                ("",            "  ALGO / PO / HM / GNSS (ALGO: every algorithm,"),
                ("",            "  algorithm 12's block included; GNSS: GI GE GC CD"),
                ("",            "  GNSS SVT SVA)"),
                ("ER",          "Recall settings from the ring"),
                ("EE",          "Erase settings (back to defaults)"),
                ("EB",          "Backup: print the stored settings record (the"),
                ("",            "  Backup… button saves it to a file)"),
                ("EL <off> <hex>", "Restore a record printed by EB, line by line;"),
                ("",            "  then EL END <len> <crc32> (the Restore… button)"),
                ("EW",          "Flash wear stats: erase cycles and slots used"),
                ("FR",          "Flash ring status (always on since v0.96; see EW)"),
            ]),
            ("GPS and environment", [
                ("SV <0|1>",    "Survey-in / Time Mode on a timing receiver, from"),
                ("",            "  the next survey-in (GR, or a reboot). Auto-saved."),
                ("",            "  No argument: the survey-in now - on or off, its"),
                ("",            "  limits, where it stands - and the last GR."),
                ("SVT <s>|DEF", "Survey-in minimum time, 10..86400 s; DEF = the"),
                ("",            "  build's GPSDO_SVIN_MIN_SECS"),
                ("SVA <m>|DEF", "Survey-in accuracy limit, 0.01..100 m, to the mm"),
                ("",            "  (SVA 1.5); DEF = the build's GPSDO_SVIN_ACC_LIMIT."),
                ("",            "  A survey ends when both are met. New limits are"),
                ("",            "  for the next one (GR, or a reboot); one under way"),
                ("",            "  keeps its own. Auto-saved (ES GNSS). With no"),
                ("",            "  argument SVT and SVA report as SV does."),
                ("TZ <zone>",   "Timezone with DST, e.g. TZ Adelaide (see H TZ)"),
                ("TO <n|A>",    "Fixed UTC offset (h or h:mm), or A to guess from position"),
                ("LT 0|1",      "Show UTC or local time"),
                ("PO <f>",      "Pressure offset"),
                ("AO <f>",      "Altitude offset"),
            ]),
            ("Boot behaviour", [
                ("WU 0|1",      "OCXO warm-up on boot"),
                ("SPL 0|1",     "Boot animation: 1 = full show, 0 = static"),
                ("RUN",         "Only after FLASH CHECK FAILED at boot (build 72):"),
                ("",            "  start that firmware anyway, at your own risk. The"),
                ("",            "  board stops there before it drives anything and"),
                ("",            "  asks for the firmware to be uploaded again."),
            ]),
        ]

        self._help_sections = sections
        self._help_body = body
        body.setHtml(self._help_html())
        outer.addWidget(body, 1)
        return w

    def _help_html(self):
        """The command reference as HTML, in the theme's colours."""
        col = theme_colours(self)
        html = ["<style>"
                f"h3{{margin:10px 0 3px 0;color:{col['head']};font-size:12px;}}"
                "table{border-collapse:collapse;margin-bottom:4px;}"
                "td{padding:1px 10px 1px 0;vertical-align:top;font-size:11px;}"
                f"td.v{{color:{col['verb']};font-weight:bold;white-space:nowrap;}}"
                f"td.d{{color:{col['desc']};}}"
                "</style>"]
        for title, rows in self._help_sections:
            html.append(f"<h3>{title}</h3><table>")
            for verb, desc in rows:
                v = verb.replace("<", "&lt;").replace(">", "&gt;")
                d = desc.replace("<", "&lt;").replace(">", "&gt;")
                html.append(f"<tr><td class='v'>{v}</td><td class='d'>{d}</td></tr>")
            html.append("</table>")
        return "".join(html)

    def _tab_pid(self):
        """Algorithms 3-9 (build 72: each with its name and a few words, and only
        the settings it takes), picked at the top as on the LTIC tab. Picking
        fills the boxes from what the board said at connect (LP 3..9) and sends
        nothing."""
        w = QWidget()
        v = QVBoxLayout(w)
        bar, self.pid_algo, self.pid_make, self.pid_runs = self._algo_bar(
            [(n, name) for n, name, _d, _p in PID_FAMILY])
        v.addLayout(bar)

        self.pid_about_box = QGroupBox()
        al = QVBoxLayout(self.pid_about_box)
        self.pid_about = QLabel("")
        self.pid_about.setWordWrap(True)
        al.addWidget(self.pid_about)
        v.addWidget(self.pid_about_box)

        par = QGroupBox("Settings")
        g = QGridLayout(par)
        self.pid_rows = {}
        for r, (verb, (label, what, lo, hi, dec, step, key)) in enumerate(PID_PARAMS.items()):
            lab = QLabel(label)
            box = self._spin(lo, hi, dec, step)
            self.pid_boxes[key] = box
            btn = QPushButton(f"Apply {verb}")
            btn.setToolTip(f"Send {verb} for the algorithm shown. Takes effect at once; "
                           "kept over a reboot only after Save (ES PID)")
            btn.clicked.connect(lambda _, vv=verb: self.apply_pid(vv))
            hint = QLabel(what)
            self._tone(hint)
            g.addWidget(lab, r, 0)
            g.addWidget(box, r, 1)
            g.addWidget(btn, r, 2)
            g.addWidget(hint, r, 3)
            self.pid_rows[verb] = (lab, box, btn, hint)
        g.setColumnStretch(3, 1)
        btns = QHBoxLayout()
        readb = QPushButton("Read (LP)")
        readb.setToolTip("Ask the board again for the shown algorithm's settings (LP n)")
        readb.clicked.connect(lambda: self.worker.send(f"LP {self._pid_n()}"))
        btns.addWidget(readb)
        saveb = QPushButton("Save (ES PID)")
        saveb.setToolTip("Save algorithms 3-9 to the flash ring (ES PID) - asks first")
        saveb.clicked.connect(lambda: self.confirm_send(
            "ES PID", "Save the settings of algorithms 3-9 to the flash ring (ES PID)?"))
        btns.addWidget(saveb)
        btns.addStretch(1)
        g.addLayout(btns, len(PID_PARAMS), 0, 1, 4)
        v.addWidget(par)

        note = QLabel("Applied at once and kept until a reboot; Save (ES PID) stores "
                      "them. After CT there is little to touch here - that is what CT "
                      "is for. Algorithms 0-2 are diagnostic and have no settings.")
        note.setWordWrap(True)
        self._tone(note)
        v.addWidget(note)
        v.addStretch(1)
        self._pid_vals = {}
        self.pid_algo.currentIndexChanged.connect(self._pid_page)
        self._pid_page()
        return w

    def _pid_n(self):
        return int(self.pid_algo.currentData())

    def _pid_page(self, _i=None):
        """The picked algorithm: its words, its settings and nothing else, and
        the values the board last gave for it."""
        n = self._pid_n()
        _num, name, about, params = PID_FAMILY[[f[0] for f in PID_FAMILY].index(n)]
        self.pid_about_box.setTitle(f"{n} — {name}")
        self.pid_about.setText(about)
        for verb, widgets in self.pid_rows.items():
            for x in widgets:
                x.setVisible(verb in params)
        for key, val in self._pid_vals.get(n, {}).items():
            box = self.pid_boxes.get(key)
            if box is not None:
                box.setValue(val)
        self._algo_runs(self.pid_algo, self.pid_make, self.pid_runs)

    def _pid_store(self, algo, vals):
        """What the board said about one algorithm: kept, and shown if it is
        the one on the tab."""
        self._pid_vals.setdefault(algo, {}).update(vals)
        if algo == self._pid_n():
            for key, val in vals.items():
                box = self.pid_boxes.get(key)
                if box is not None:
                    box.setValue(val)

    def _pid_extra_line(self, line):
        """LP 8 and LP 9 answer in shapes of their own, and BC / BS / NS by
        name; read for the PID tab (build 72). True when the line was theirs."""
        st = line.strip()
        now = time.monotonic()
        if st.startswith("Algo 8 hybrid") or st.startswith("Algo 9 NN"):
            self._lp_x = 8 if st.startswith("Algo 8") else 9
            self._lp_x_until = now + 1.5
            return True
        if getattr(self, "_lp_x", None) and now <= self._lp_x_until:
            if self._lp_x == 8 and st.startswith(("FLL[6]", "PLL[7]")):
                return True
            m = re.search(r"BC=([-+]?[\d.]+)\s+BS=([-+]?[\d.]+)\s+IL=([-+]?[\d.]+)", st)
            if self._lp_x == 8 and m:
                self._lp_x = None
                self._pid_store(8, {"BC": float(m.group(1)), "BS": float(m.group(2)),
                                    "IL": float(m.group(3))})
                return True
            m = re.search(r"NS=([-+]?[\d.]+)\s+IL=([-+]?[\d.]+)", st)
            if self._lp_x == 9 and m:
                self._lp_x = None
                self._pid_store(9, {"NS": float(m.group(1)), "IL": float(m.group(2))})
                return True
        for prefix, algo, key in (("Blend crossover:", 8, "BC"), ("Blend scale:", 8, "BS"),
                                  ("NN max step:", 9, "NS")):
            if st.startswith(prefix):
                try:
                    self._pid_store(algo, {key: float(st[len(prefix):].split()[0])})
                except (ValueError, IndexError):
                    pass
                return True
        return False

    def _tab_cal(self):
        """LTIC detector calibration + polarity, and the EFC span jumper's
        calibration, read only (build 72)."""
        w = QWidget()
        g = QGridLayout(w)
        g.addWidget(QLabel("<b>LTIC detector calibration</b>"), 0, 0, 1, 3)
        row = 1
        for verb, (lbl, lo, hi, dec) in LTIC_CAL.items():
            g.addWidget(QLabel(f"{verb} — {lbl}"), row, 0)
            box = self._spin(lo, hi, dec, 0.001 if dec > 2 else 1.0)
            self.cal_boxes[verb] = box
            g.addWidget(box, row, 1)
            btn = QPushButton("Apply")
            btn.setToolTip(f"Send {verb} to the board. " + "Takes effect at once; not saved until Save (ES LTIC)")
            btn.clicked.connect(lambda _, vv=verb: self.apply_cal(vv))
            g.addWidget(btn, row, 2)
            row += 1

        g.addWidget(QLabel("LPOL — polarity"), row, 0)
        self.pol_combo = QComboBox()
        self.pol_combo.addItems(["-1", "0", "+1"])
        g.addWidget(self.pol_combo, row, 1)
        polb = QPushButton("Apply LPOL")
        polb.setToolTip("Send the detector polarity (LPOL). "
                        "Takes effect at once; not saved until Save (ES LTIC)")
        polb.clicked.connect(lambda: self.worker.send(
            f"LPOL {self.pol_combo.currentText().lstrip('+')}"))
        g.addWidget(polb, row, 2)
        row += 1

        readb = QPushButton("Read (LL)")
        readb.setToolTip("Ask the board for its calibration (LL) and fill these boxes")
        readb.clicked.connect(lambda: self.worker.send("LL"))
        g.addWidget(readb, row, 0)
        saveb = QPushButton("Save (ES LTIC)")
        saveb.setToolTip("Save the LTIC group, the calibration included, to the flash "
                         "ring (ES LTIC) - asks first")
        saveb.clicked.connect(lambda: self.confirm_send("ES LTIC",
                              "Commit calibration to EEPROM?"))
        g.addWidget(saveb, row, 1, 1, 2)
        row += 1
        g.addWidget(self._span_box(), row, 0, 1, 3)
        g.setRowStretch(row + 1, 1)
        return w

    # ---- the span box on the Calibration tab (build 72) ----------------------
    # What SPAN says, and the DAC report, which prints the same lines: the
    # position the EFC span jumper is in, and what CT measured in each, FULL
    # and REDUCED. Read only: CT measures the position the jumper is in and
    # SPAN CLR forgets one, both from the command box. Read at connect, and
    # again after every line that changes it (span_reread_wanted).
    def _span_box(self):
        box = QGroupBox("EFC span jumper (SPAN)")
        g = QGridLayout(box)
        g.setHorizontalSpacing(20)
        right = Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter
        g.addWidget(QLabel("Jumper:"), 0, 0)
        self.sp_jumper = QLabel("-")
        self.sp_jumper.setWordWrap(True)
        self.sp_jumper.setToolTip("Jumper fitted = PB14 to ground = REDUCED;\n"
                                  "open or unwired = FULL")
        g.addWidget(self.sp_jumper, 0, 1, 1, 4)
        for c, (head, tip) in enumerate((
                ("K mHz/LSB", "What CT measured in this position: how far one LSB\n"
                              "of the 16-bit code moves the frequency"),
                ("LSB/Hz", "The same, the other way round: LSB per hertz"),
                ("null", "The code CT found 10 MHz at in this position,\n"
                         "renewed by every code pair measured since")), start=1):
            h = QLabel(f"<b>{head}</b>")
            h.setToolTip(tip)
            h.setAlignment(right)
            g.addWidget(h, 1, c)
        self.sp_rows = {}
        for r, pos in enumerate(SPAN_POSITIONS, start=2):
            name = QLabel(pos)
            name.setToolTip("Jumper open (PB14 high)" if pos == "FULL"
                            else "Jumper fitted (PB14 to ground)")
            g.addWidget(name, r, 0)
            cells = []
            for c in range(1, 4):
                v = QLabel("-")
                v.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
                v.setAlignment(right)
                g.addWidget(v, r, c)
                cells.append(v)
            # "not calibrated - ..." over the three cells, shown instead of them
            status = QLabel("")
            status.setWordWrap(True)
            status.setVisible(False)
            g.addWidget(status, r, 1, 1, 4)
            self.sp_rows[pos] = (name, cells, status)
        g.addWidget(QLabel("Ratio:"), 4, 0)
        self.sp_ratio = QLabel("-")
        self.sp_ratio.setWordWrap(True)
        self.sp_ratio.setToolTip(
            "FULL's K over REDUCED's, and the code pair: a code in each position\n"
            "that puts the same voltage on the EFC - with it a move of the\n"
            "jumper keeps the frequency")
        g.addWidget(self.sp_ratio, 4, 1, 1, 4)
        rb = QPushButton("Read (SPAN)")
        rb.setToolTip("Ask the board for the span report (SPAN) and fill this box")
        rb.clicked.connect(lambda: self.worker.send("SPAN"))
        g.addWidget(rb, 5, 0)
        note = QLabel("Read only, as the board reports it. CT measures the position "
                      "the jumper is in; SPAN CLR FULL|REDUCED forgets one. Read at "
                      "connect, and again after a span message or a CT.")
        note.setWordWrap(True)
        self._tone(note)
        g.addWidget(note, 5, 1, 1, 4)
        g.setColumnStretch(4, 1)
        self._sp_lines = []
        self._sp_until = 0.0
        self._sp_reread = QTimer(self)
        self._sp_reread.setSingleShot(True)
        self._sp_reread.timeout.connect(self._span_reread)
        return box

    def _span_line(self, line):
        """Every received line, for the span box. True when it is one of the
        span report's lines: those are this box's, and no other window's."""
        if not hasattr(self, "sp_rows"):
            return False
        s = line.rstrip()
        kind = span_line_kind(s)
        if kind is None:
            if span_reread_wanted(s):
                self._sp_reread.start(2000)     # one read for a burst of them
            return False
        now = time.monotonic()
        if kind == "head":
            # A new report, so the replies before it are over: the GNSS
            # report's window and KL's, which take every indented line for a
            # moment after their first, close.
            self._sp_lines = [s]
            self._sp_until = now + 2.0
            self._gn_cap_until = 0.0
            self._kl_until = 0.0
        elif now <= self._sp_until:
            self._sp_lines.append(s)
        else:
            return True
        self._span_show()
        return True

    def _span_show(self):
        r = span_report_parse(self._sp_lines)
        if not r:
            return
        self.sp_jumper.setText(f"{r['active']} (PB14 {r['pin']})" if r["sense"] else r["note"])
        for pos, (name, cells, status) in self.sp_rows.items():
            name.setText(f"<b>{pos}</b>" if r.get("active") == pos else pos)
            d = r.get(pos, {})
            st = d.get("status")
            for v, key in zip(cells, ("k", "lsb_hz", "null")):
                v.setText(d.get(key) or "-")
                v.setVisible(st is None)
            status.setText(st or "")
            status.setVisible(st is not None)
        p = r.get("pair")
        self.sp_ratio.setText(
            "-" if "ratio" not in r else
            f"{r['ratio']}x, " + (f"pair FULL {p[0]} = REDUCED {p[1]}" if p else r["pair_note"]))

    def _span_reread(self):
        """Two seconds after the last line that changes what SPAN says: read
        it again - unless the board is not connected, the read at connect is
        still to come or under way (it reads SPAN too), or a backup or a
        restore is (their lines are their own)."""
        if (self.worker.isRunning() and not self._gate.armed and not self._sweep
                and self._bak_lines is None and self._rst is None):
            self.worker.send("SPAN")

    def _build_monitor(self):
        w = QWidget()
        v = QVBoxLayout(w)
        self.monitor = QTextEdit()
        self.monitor.setReadOnly(True)
        self.monitor.setFont(QFont("Consolas", 9))
        self.monitor.setLineWrapMode(QTextEdit.LineWrapMode.NoWrap)
        v.addWidget(self.monitor)
        row = QHBoxLayout()
        clear = QPushButton("Clear")
        clear.setToolTip("Empty this monitor (a log file being written is not touched)")
        clear.clicked.connect(self.monitor.clear)
        row.addWidget(clear)

        # Continuous logging rather than a buffer dump. The monitor keeps only the
        # last 2000 lines — under five minutes at the telemetry rate — so a "save
        # what is on screen" button would quietly hand back five minutes of a
        # week-long test. Writing each line as it arrives captures the whole
        # session, costs no memory, and leaves the data on disk if the tool or the
        # machine falls over mid-run.
        self.log_btn = QPushButton("Start logging")
        self.log_btn.setToolTip("Write every received line to a .log file next to this script")
        self.log_btn.clicked.connect(self.toggle_logging)
        row.addWidget(self.log_btn)

        # Redaction is a property of the FILE, so it is fixed when the file is
        # opened and the box is disabled until logging stops. Letting it change
        # mid-run would produce a log that is redacted in parts — which reads as
        # redacted at a glance and is not, and that is the worst of the three
        # possible states. Checked by default: a log with no coordinates in it
        # loses nothing anyone analysing a phase record needs, while the reverse
        # mistake cannot be undone once the file is sent.
        self.log_redact = QCheckBox("Redact position")
        self.log_redact.setChecked(True)
        self.log_redact.setToolTip(
            "Replace Lat / Lon / Alt with placeholders in the SAVED FILE.\n"
            "The Raw monitor and the plots are untouched — this only affects\n"
            "what goes to disk. Satellite count, HDOP and the TIME flag are\n"
            "kept; they are diagnostic and say nothing about where you are.\n"
            "Fixed when logging starts, so a file is wholly one or the other.")
        row.addWidget(self.log_redact)

        # What to write, not merely whether to write. A week of full telemetry
        # is about 217 MB and a week of the CSV about 60, and someone leaving a
        # seven-day capture running usually wants the columns rather than the
        # transcript. Making CSV a tick-box beside the log would have forced
        # them to take both. Latched with the file, like redaction, for the same
        # reason: a file that is one format in its first half and another in its
        # second is not a file anyone can load.
        self.log_mode = QComboBox()
        self.log_mode.addItems(["Full log", "CSV only", "Both"])
        self.log_mode.setToolTip(
            "Full log  - every received line, exactly as printed (~217 MB/week)\n"
            "CSV only  - one row per second, analysis columns only (~60 MB/week)\n"
            "Both      - the same capture written twice, .log and .csv\n\n"
            "The CSV carries no position at any setting: there is no column for\n"
            "it. Fixed when logging starts.")
        row.addWidget(self.log_mode)

        tzb = QPushButton("Generate gpsdo_tz_table.h")
        tzb.setToolTip("Rebuild the timezone table from this machine's IANA tzdata")
        tzb.clicked.connect(self.generate_tz_table)
        row.addWidget(tzb)

        self.log_lbl = QLabel("not logging")
        self.log_lbl.setStyleSheet("font-size:11px;")
        row.addWidget(self.log_lbl)
        row.addStretch(1)
        holder = QWidget(); holder.setLayout(row)
        v.addWidget(holder)
        return w

    def _build_command_row(self):
        row = QHBoxLayout()
        self.cmd_edit = QLineEdit()
        self.cmd_edit.setPlaceholderText("Type any firmware command (e.g. LL, FAL 10, ES LTIC) and Enter")
        self.cmd_edit.returnPressed.connect(self.send_manual)
        send = QPushButton("Send")
        send.setToolTip("Send the command typed on the left (Enter does the same)")
        send.clicked.connect(self.send_manual)
        # Build 79: H, and the report's pause and resume - a long reply reads
        # without a report between its lines. LL, FA, SAW and WU are a click
        # away on their own tabs, or typed.
        quick = {"H": "Print the firmware's command list (H)",
                 "RP": "Pause the 1 Hz report (RP): a long reply reads without\n"
                       "reports between its lines. Plots and panels stop until RR",
                 "RR": "Resume the 1 Hz report (RR)"}
        for q in ("H", "RP", "RR"):
            b = QPushButton(q)
            b.setToolTip(quick[q])
            b.setMaximumWidth(52)
            b.clicked.connect(lambda _, cc=q: self.worker.send(cc))
            row.addWidget(b)
        row.addWidget(self.cmd_edit, 1)
        row.addWidget(send)
        return row

    # ---- the GNSS tab (build 72) ------------------------------------------
    # The receiver's settings (GNSS, GE, GC, CD, GI) and the survey-in's (SV,
    # SVT, SVA), sent to the board; a restart of the module (GR) after them;
    # and what the module says of itself, from the receiver report (GI). Only
    # what changed is sent: each of those commands saves itself on the board,
    # and a flash write that changes nothing is wear for nothing. Never the
    # position: the report has none, and from the telemetry only the
    # satellite count and HDOP are read.
    def _tone(self, label, role="muted", extra="font-size:11px;"):
        """A label in one of theme_colours()'s colours, kept by _retheme()."""
        label.setProperty("tone", role)
        label.setProperty("tone_extra", extra)
        label.setStyleSheet(f"color:{theme_colours(self)[role]}; {extra}")
        return label

    def _tab_gnss(self):
        w = QWidget()
        v = QVBoxLayout(w)
        intro = QLabel(
            "The GNSS module's settings. <b>Send and restart</b> sends what has "
            "changed - each setting is saved on the board as it is set - and then "
            "restarts the module (GR): the loop holds over until it is back, it is "
            "set up again as at boot and a new survey-in starts - on a module that "
            "kept Time Mode, only when the survey limits have changed. The position "
            "is never shown here.")
        intro.setWordWrap(True)
        intro.setTextFormat(Qt.RichText)
        self._tone(intro)
        v.addWidget(intro)

        rx = QGroupBox("Module settings")
        g = QGridLayout(rx)
        r = 0
        g.addWidget(QLabel("Systems:"), r, 0, Qt.AlignmentFlag.AlignTop)
        sg = QGridLayout()
        gps = QCheckBox("GPS")
        gps.setChecked(True)
        gps.setEnabled(False)
        gps.setToolTip("GPS is always on")
        sg.addWidget(gps, 0, 0)
        self.gn_sys = {}
        for k, name in enumerate(GNSS_SYS_ORDER[1:], start=1):
            cb = QCheckBox(name)
            self.gn_sys[name] = cb
            sg.addWidget(cb, k // 3, k % 3)
        g.addLayout(sg, r, 1, 1, 3)
        r += 1
        self.gn_sys_own = QCheckBox("module's own")
        self.gn_sys_own.setToolTip("GNSS OFF: leave the systems as the module keeps them")
        g.addWidget(self.gn_sys_own, r, 1, 1, 3)
        self.gn_sys_own.toggled.connect(lambda on: [cb.setEnabled(not on) for cb in self.gn_sys.values()])
        r += 1

        def row(label, box, unit, own_text, tip):
            nonlocal r
            g.addWidget(QLabel(label), r, 0)
            g.addWidget(box, r, 1)
            g.addWidget(QLabel(unit), r, 2)
            own = QCheckBox(own_text)
            own.setToolTip(tip)
            own.toggled.connect(lambda on, b=box: b.setEnabled(not on))
            g.addWidget(own, r, 3)
            r += 1
            return own

        self.gn_elev = QSpinBox(); self.gn_elev.setRange(0, 60); self.gn_elev.setValue(10)
        self.gn_elev_own = row("Elevation mask:", self.gn_elev, "deg", "module's own",
                               "GE OFF: the module's own elevation mask")
        self.gn_cno = QSpinBox(); self.gn_cno.setRange(1, 50); self.gn_cno.setValue(20)
        self.gn_cno_own = row("C/N0 floor:", self.gn_cno, "dBHz", "module's own",
                              "GC OFF: the module's own per-satellite C/N0 floor")
        self.gn_cable = QSpinBox(); self.gn_cable.setRange(-20000, 20000); self.gn_cable.setValue(0)
        self.gn_cd_own = row("Cable delay:", self.gn_cable, "ns", "module's own",
                             "CD OFF: the module's own delays. A delay moves the PPS, and "
                             "the loop follows it: set it once, before a run")
        self.gn_user = QSpinBox(); self.gn_user.setRange(-1000000, 1000000); self.gn_user.setValue(0)
        g.addWidget(QLabel("User delay:"), r, 0)
        g.addWidget(self.gn_user, r, 1)
        g.addWidget(QLabel("ns"), r, 2)
        self.gn_cd_own.toggled.connect(lambda on: self.gn_user.setEnabled(not on))
        r += 1
        g.addWidget(QLabel("Holdover on:"), r, 0)
        gh = QHBoxLayout()
        self.gn_gi = {}
        for name, tip in (("ANT", "an open or shorted antenna"), ("JAM", "jamming in the critical state"),
                          ("SPOOF", "spoofing indicated by the module")):
            cb = QCheckBox(name)
            cb.setToolTip("GI: " + tip + " starts a holdover, as a lost fix does")
            self.gn_gi[name] = cb
            gh.addWidget(cb)
        gh.addStretch(1)
        g.addLayout(gh, r, 1, 1, 3)
        r += 1
        v.addWidget(rx)

        # The signals (GSIG, build 75): an F9's only. Each system's L1 signal
        # is always on; the boxes beside it are the module's other signals,
        # each one open only when the module has it. SBAS has no L1 kept: its
        # L1CA is such a box, sent only when ticked (build 76).
        sgb = QGroupBox("Signals (u-blox F9 modules)")
        gg = QGridLayout(sgb)
        self.gn_sig = {}
        for k, (name, first, others) in enumerate(GNSS_SIGNALS):
            gg.addWidget(QLabel(name), k, 0)
            if first:                 # SBAS keeps none (build 76)
                l1 = QCheckBox(first)
                l1.setChecked(True)
                l1.setEnabled(False)
                l1.setToolTip("Each system's L1 signal is always kept")
                gg.addWidget(l1, k, 1)
            for j, x in enumerate(others, start=2):
                cb = QCheckBox(x)
                self.gn_sig[f"{name}_{x}"] = cb
                gg.addWidget(cb, k, j)
        self.gn_sig_own = QCheckBox("module's own")
        self.gn_sig_own.setChecked(True)
        self.gn_sig_own.setToolTip("GSIG OFF: leave the signals as the module keeps them")
        self.gn_sig_own.toggled.connect(lambda _on: self._gnss_sig_enable())
        gg.addWidget(self.gn_sig_own, len(GNSS_SIGNALS), 1, 1, 4)
        sgn = QLabel("Each system's L1 signal stays on; the boxes beside it add its other "
                     "bands. Only the signals the module has can be ticked; a module that "
                     "reports none (a u-blox 6, 7 or 8) has no such settings. A change "
                     "restarts the module's tracking.")
        sgn.setWordWrap(True)
        self._tone(sgn)
        gg.addWidget(sgn, len(GNSS_SIGNALS) + 1, 0, 1, 6)
        gg.setColumnStretch(5, 1)
        self.gn_sig_box = sgb
        self._gn_sig_have = set()
        v.addWidget(sgb)
        self._gnss_sig_enable()

        sv = QGroupBox("Survey-in (timing modules)")
        gs = QGridLayout(sv)
        self.gn_sv = QCheckBox("Survey-in on (SV)")
        self.gn_sv.setChecked(True)
        self.gn_sv.setToolTip("SV 1: a survey-in, then Time Mode; SV 0: navigation mode")
        gs.addWidget(self.gn_sv, 0, 0, 1, 4)
        self.gn_svt = QSpinBox(); self.gn_svt.setRange(10, 86400); self.gn_svt.setValue(300)
        self.gn_svt.setSingleStep(60)
        gs.addWidget(QLabel("Minimum time:"), 1, 0)
        gs.addWidget(self.gn_svt, 1, 1)
        gs.addWidget(QLabel("s"), 1, 2)
        self.gn_svt_def = QCheckBox("build default")
        self.gn_svt_def.setToolTip("SVT DEF: GPSDO_SVIN_MIN_SECS from gpsdo_config.h")
        self.gn_svt_def.toggled.connect(lambda on: self.gn_svt.setEnabled(not on))
        gs.addWidget(self.gn_svt_def, 1, 3)
        self.gn_sva = QDoubleSpinBox(); self.gn_sva.setRange(0.01, 100.0); self.gn_sva.setDecimals(3)
        self.gn_sva.setSingleStep(0.5); self.gn_sva.setValue(5.0)
        gs.addWidget(QLabel("Accuracy limit:"), 2, 0)
        gs.addWidget(self.gn_sva, 2, 1)
        gs.addWidget(QLabel("m"), 2, 2)
        self.gn_sva_def = QCheckBox("build default")
        self.gn_sva_def.setToolTip("SVA DEF: GPSDO_SVIN_ACC_LIMIT from gpsdo_config.h")
        self.gn_sva_def.toggled.connect(lambda on: self.gn_sva.setEnabled(not on))
        gs.addWidget(self.gn_sva_def, 2, 3)
        svn = QLabel("A survey ends when both are met. New limits are used by the next "
                     "survey-in: the restart below starts one.")
        svn.setWordWrap(True)
        self._tone(svn)
        gs.addWidget(svn, 3, 0, 1, 4)
        self.gn_sv_box = sv
        v.addWidget(sv)

        bar = QHBoxLayout()
        rd = QPushButton("Read")
        rd.setToolTip("Ask the board for the receiver report (GI) and fill this tab from it")
        rd.clicked.connect(self.gnss_read)
        bar.addWidget(rd)
        bar.addStretch(1)
        v.addLayout(bar)
        bar = QHBoxLayout()
        self.gn_start = QComboBox()
        self.gn_start.addItems(["Hot start", "Warm start", "Cold start"])
        self.gn_start.setToolTip(
            "How the module restarts (GR):\n"
            "Hot  - keeps what it knows of the sky: back in seconds\n"
            "Warm - forgets the ephemerides: back in about half a minute\n"
            "Cold - forgets everything: u-blox's advice after switching a system OFF")
        bar.addWidget(self.gn_start)
        go = QPushButton("Send and restart")
        go.setToolTip("Send what has changed, then restart the module (GR) - asks first")
        go.clicked.connect(self.gnss_send_restart)
        bar.addWidget(go)
        only = QPushButton("Restart only")
        only.setToolTip("Restart the module (GR) without sending anything - asks first")
        only.clicked.connect(self.gnss_restart_only)
        bar.addWidget(only)
        bar.addStretch(1)
        v.addLayout(bar)
        self.gn_status = QLabel("")
        self.gn_status.setWordWrap(True)
        v.addWidget(self.gn_status)

        dg = QGroupBox("What the module says")
        gd = QGridLayout(dg)
        self.gn_facts = {}
        for k, (key, label) in enumerate((
                ("module", "Module:"), ("antenna", "Antenna:"), ("jamming", "Jamming:"),
                ("spoofing", "Spoofing:"), ("faults", "Faults now:"), ("running", "Running now:"),
                ("survey", "Survey-in:"), ("restart", "Last restart:"), ("sky", "Satellites:"))):
            gd.addWidget(QLabel(label), k, 0, Qt.AlignmentFlag.AlignTop)
            val = QLabel("-")
            val.setWordWrap(True)
            val.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
            gd.addWidget(val, k, 1)
            self.gn_facts[key] = val
        gd.setColumnStretch(1, 1)
        v.addWidget(dg)

        self.gn_text = QTextEdit()
        self.gn_text.setReadOnly(True)
        self.gn_text.setFont(QFont("Consolas" if os.name == "nt" else "Monospace", 8))
        self.gn_text.setLineWrapMode(QTextEdit.LineWrapMode.NoWrap)
        self.gn_text.setMinimumHeight(150)
        self.gn_text.setToolTip("The last receiver report, and what the board said "
                                "during the last restart")
        v.addWidget(self.gn_text, 1)

        self._gn_board = {}         # what the board holds: command name -> command
        self._gn_lines = []         # the receiver report being collected
        self._gn_cap_until = 0.0
        self._gn_fill = False       # fill the controls from the next report
        self._gn_restarting = False
        self._gn_log_lines = []
        self._gn_log_open = False   # the last line logged ends in a comma: more to come
        self._gn_sky = ""
        self._gn_refresh_due = False
        self._gn_watch = QTimer(self)
        self._gn_watch.setSingleShot(True)
        self._gn_watch.timeout.connect(self._gnss_restart_silent)
        return w

    def _gnss_controls(self):
        return {
            "sys_own": self.gn_sys_own.isChecked(),
            "sys": [n for n, cb in self.gn_sys.items() if cb.isChecked()],
            "elev_own": self.gn_elev_own.isChecked(), "elev": self.gn_elev.value(),
            "cno_own": self.gn_cno_own.isChecked(), "cno": self.gn_cno.value(),
            "cd_own": self.gn_cd_own.isChecked(), "cable": self.gn_cable.value(),
            "user": self.gn_user.value(),
            "gi": [n for n, cb in self.gn_gi.items() if cb.isChecked()],
            "timing": self.gn_sv_box.isEnabled(),
            "sv": self.gn_sv.isChecked(),
            "svt_def": self.gn_svt_def.isChecked(), "svt": self.gn_svt.value(),
            "sva_def": self.gn_sva_def.isChecked(), "sva": self.gn_sva.value(),
            "sig_fw": "GSIG" in self._gn_board,
            "sig_own": self.gn_sig_own.isChecked(),
            "sig": [n for n, cb in self.gn_sig.items() if cb.isChecked()],
        }

    def _gnss_sig_enable(self):
        """The signal boxes open only for the signals the module has, and not
        while the signals are left to it (build 75)."""
        have = self._gn_sig_have
        self.gn_sig_own.setEnabled(bool(have))
        own = self.gn_sig_own.isChecked()
        for n, cb in self.gn_sig.items():
            cb.setEnabled(bool(have) and not own and n in have)
            cb.setToolTip("" if n in have or not have else "This module has no such signal")
        self.gn_sig_box.setToolTip("" if have else
                                   "The module reports no signals: only a u-blox F9 has these settings "
                                   "(and a board from build 75 on)")

    def _gnss_fill(self, st, fx=None):
        """The controls from what the board holds - and the systems and the
        signals, when they are the module's own, from what the module uses now
        (build 75)."""
        if "GNSS" in st:
            self.gn_sys_own.setChecked(st["GNSS"] == "GNSS OFF")
            names = gnss_sys_shown(st, fx or {})
            for n, cb in self.gn_sys.items():
                cb.setChecked(n in names)
        if "GSIG" in st:
            self.gn_sig_own.setChecked(st["GSIG"] == "GSIG OFF")
            names = gnss_sig_shown(st, fx or {})
            for n, cb in self.gn_sig.items():
                cb.setChecked(n in names)
        for key, own_box, box in (("GE", self.gn_elev_own, self.gn_elev),
                                  ("GC", self.gn_cno_own, self.gn_cno)):
            if key in st:
                arg = st[key].split(" ", 1)[1]
                own_box.setChecked(arg == "OFF")
                if arg != "OFF":
                    box.setValue(int(arg))
        if "CD" in st:
            parts = st["CD"].split()
            self.gn_cd_own.setChecked(parts[1] == "OFF")
            if parts[1] != "OFF":
                self.gn_cable.setValue(int(parts[1]))
                self.gn_user.setValue(int(parts[2]))
        if "GI" in st:
            words = st["GI"].split()[1:]
            for n, cb in self.gn_gi.items():
                cb.setChecked(n in words)
        if "SV" in st:
            self.gn_sv.setChecked(st["SV"] == "SV 1")
        if "SVT" in st:
            arg = st["SVT"].split()[1]
            self.gn_svt_def.setChecked(arg == "DEF")
            if arg != "DEF":
                self.gn_svt.setValue(int(arg))
        if "SVA" in st:
            arg = st["SVA"].split()[1]
            self.gn_sva_def.setChecked(arg == "DEF")
            if arg != "DEF":
                self.gn_sva.setValue(float(arg))

    def _gnss_status(self, text, bad=False):
        self.gn_status.setText(text)
        self.gn_status.setStyleSheet("color:#c62828; font-weight:bold;" if bad else "")

    def _gnss_connected(self):
        if self.worker.isRunning():
            return True
        QMessageBox.information(self, "GNSS", "Connect to the board first.")
        return False

    def gnss_read(self):
        if not self._gnss_connected():
            return
        self._gn_fill = True
        self.worker.send("GI")

    def _gnss_start_word(self):
        return self.gn_start.currentText().split()[0].upper()       # HOT / WARM / COLD

    def gnss_send_restart(self):
        if not self._gnss_connected():
            return
        cmds = gnss_changes(self._gn_board, gnss_commands(self._gnss_controls()))
        start = self._gnss_start_word()
        what = ("\n".join("    " + c for c in cmds) if cmds else
                "    (nothing has changed - only the restart)")
        if not self._gn_board:
            what += "\n\n(Nothing has been read from the board yet, so all of them go.)"
        q = (f"Send to the board:\n\n{what}\n\nand restart the GNSS module "
             f"({start.lower()} start)?\n\nThe loop holds over until the module is "
             "back - about 10 to 20 s, then 10 s of clean reference - and a new "
             "survey-in starts, in navigation mode until it is done.")
        if QMessageBox.question(self, "Send and restart the GNSS module", q,
                                QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No
                                ) != QMessageBox.StandardButton.Yes:
            return
        for c in cmds:
            self.worker.send(c)
        self._gnss_restart(start)

    def gnss_restart_only(self):
        if not self._gnss_connected():
            return
        start = self._gnss_start_word()
        q = (f"Restart the GNSS module ({start.lower()} start)?\n\nThe loop holds over "
             "until it is back, and a new survey-in starts - unless the module kept "
             "Time Mode and the survey limits have not changed.")
        if QMessageBox.question(self, "Restart the GNSS module", q,
                                QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No
                                ) != QMessageBox.StandardButton.Yes:
            return
        self._gnss_restart(start)

    def _gnss_restart(self, start):
        self._gn_log_lines = []
        self._gn_restarting = True
        self.worker.send(f"GR {start}")
        self._gnss_status(f"Restarting the module ({start.lower()} start) - the loop holds over...")
        self._gn_watch.start(120000)

    def _gnss_restart_silent(self):
        if self._gn_restarting:
            self._gn_restarting = False
            self._gnss_status("No word from the board on the restart in two minutes - "
                              "see the Raw monitor", bad=True)

    def _gnss_log(self, line):
        self._gn_log_lines.append(redact_position(line))
        self._gn_log_lines = self._gn_log_lines[-60:]
        self._gn_log_open = line.endswith(",")
        self._gnss_refresh_soon()

    def _gnss_refresh_soon(self):
        if not self._gn_refresh_due:
            self._gn_refresh_due = True
            QTimer.singleShot(250, self._gnss_refresh)

    def _gnss_refresh(self):
        self._gn_refresh_due = False
        st, fx = gnss_report_parse(self._gn_lines)
        self._gn_board.update(st)
        if self._gn_fill and st:
            self._gn_fill = False
            self._gnss_fill(st, fx)
        else:
            # The boxes are the module's while it keeps its own systems, and
            # follow what it says, however the report's lines came in - and
            # its signals the same way (build 75).
            if self.gn_sys_own.isChecked() and fx.get("systems_now"):
                names = gnss_sys_shown({"GNSS": "GNSS OFF"}, fx)
                for n, cb in self.gn_sys.items():
                    cb.setChecked(n in names)
            if self.gn_sig_own.isChecked() and fx.get("signals_now"):
                names = gnss_sig_shown({"GSIG": "GSIG OFF"}, fx)
                for n, cb in self.gn_sig.items():
                    cb.setChecked(n in names)
        self._gn_sig_have = gnss_sig_have(fx)
        self._gnss_sig_enable()
        if "no_timing" in fx:
            self.gn_sv_box.setEnabled(False)
            self.gn_sv_box.setToolTip("This firmware is built without GPSDO_GPS_TIMING")
        def put(key, text, alarm=False):
            lbl = self.gn_facts[key]
            lbl.setText(text or "-")
            lbl.setStyleSheet("color:#c62828; font-weight:bold;" if alarm else "")
        mod = fx.get("module", "")
        if fx.get("software"):
            mod = (mod + "\n" if mod else "") + fx["software"]
        if fx.get("generation") and not mod:
            mod = fx["generation"]
        if fx:
            put("module", mod)
            ant = fx.get("antenna", "")
            put("antenna", ant + (f"  ({fx['rf_age']})" if fx.get("rf_age") else ""),
                alarm=ant.startswith(("OPEN", "SHORT")))
            jam = fx.get("jamming", "")
            put("jamming", jam + (f"; {fx['rf']}" if fx.get("rf") else ""),
                alarm=jam.startswith(("WARNING", "CRITICAL")))
            put("spoofing", fx.get("spoofing", ""), alarm="INDICATED" in fx.get("spoofing", ""))
            put("faults", fx.get("faults", ""), alarm=fx.get("faults", "none") != "none")
            put("running", "\n".join(x for x in (fx.get("systems_now", ""), fx.get("signals_now", ""),
                                                 fx.get("masks_now", ""), fx.get("delays_now", "")) if x))
            sv = fx.get("survey", "")
            if fx.get("limits"):
                sv += f"\nlimits {fx['limits']}"
            if fx.get("survey_limits"):
                sv += f"\nthis survey: {fx['survey_limits']} (new limits at the next)"
            put("survey", sv)
            put("restart", fx.get("restart", "") +
                (f"\nset up again (lost settings): {fx['resetup']}" if fx.get("resetup") else ""))
        put("sky", self._gn_sky)
        text = [redact_position(l) for l in self._gn_lines]
        if self._gn_log_lines:
            text += ["", "--- what the board has said since the last restart ---"] + self._gn_log_lines
        self.gn_text.setPlainText("\n".join(text))

    def _gnss_line(self, line):
        """Every received line, for the GNSS tab."""
        s = line.rstrip()
        st = s.strip()
        if not st:
            return
        # the rest of a "GNSS: signals ..." line the board broke after a comma
        # (build 75), under its first part
        if self._gn_log_open and s.startswith("      ") and self._gn_log_lines:
            self._gn_log_lines[-1] += " " + redact_position(st)
            self._gn_log_open = st.endswith(",")
            self._gnss_refresh_soon()
            return
        self._gn_log_open = False
        now = time.monotonic()
        # the receiver report: its first line starts a new one; the survey-in
        # and restart parts follow it, or come alone from SV / SVT / SVA
        if st.startswith(("GNSS integrity: receiver", "GNSS integrity: the receiver",
                          "GNSS integrity: needs")):
            self._gn_lines = [s]
            self._gn_cap_until = now + 2.5
            self._kl_until = 0.0        # KL's listing is over: not into its pane
            self._gnss_refresh_soon()
            return
        if st.startswith(("GNSS survey-in", "GNSS restart (GR)")):
            if now > self._gn_cap_until:
                self._gn_lines = [l for l in self._gn_lines if not l.strip().startswith(
                    ("GNSS survey-in", "GNSS restart (GR)", "limits:", "now:", "this survey",
                     "set up again"))]
            self._gn_lines.append(s)
            self._gn_cap_until = now + 2.5
            self._kl_until = 0.0
            self._gnss_refresh_soon()
            return
        if now <= self._gn_cap_until and s.startswith("  "):
            self._gn_lines.append(s)
            self._gnss_refresh_soon()
            return
        # what the board says while the module restarts, and the settings'
        # outcomes ("GNSS: ...") and integrity changes at any time
        if st.startswith(("GNSS restart:", "GR:", "GNSS:", "GNSS integrity:")) or (
                self._gn_restarting and (st.startswith(("GPS", "UBX:", "No GPS response"))
                                         or RX_LINE_RE.match(st))):
            g = GR_START_RE.match(st)
            if g and not self._gn_restarting:
                # a GR typed in the command box (build 75): followed as one
                # from the tab, its log starting here
                self._gn_log_lines = []
                self._gn_restarting = True
                self._gn_watch.start(120000)
                self._gnss_status(f"Restarting the module ({g.group(1).lower()} start) - "
                                  "the loop holds over...")
            self._gnss_log(st)
            if st.startswith("GNSS: setting the receiver up again"):
                # the board found that the module had lost its settings and
                # sets it up again by itself (build 72): followed as a restart
                self._gn_restarting = True
                self._gn_watch.start(120000)
                self._gnss_status("The module had lost its settings - the board is setting it "
                                  "up again; the loop holds over...")
            m = re.match(r"GNSS(?: restart: done|: set up again) in (\d+) s(.*)$", st)
            if m:
                self._gn_restarting = False
                self._gn_watch.stop()
                bad = "no UBX" in m.group(2)
                again = st.startswith("GNSS: set up again")
                self._gnss_status((f"The module is set up again after {m.group(1)} s" if again else
                                   f"The module is back after {m.group(1)} s")
                                  + (" - but it has taken no UBX command since" if bad else
                                     " - reading what it says...") , bad=bad)
                # after a GR the tab takes the board's settings again; after a
                # set-up the board made by itself, what is in the tab stays
                self._gn_fill = not again
                QTimer.singleShot(600, lambda: self.worker.send("GI"))
            elif st.startswith(("GR: a restart is under way", "GR: not ")):
                self._gn_restarting = False
                self._gn_watch.stop()
                self._gnss_status(st, bad=True)
            return
        m = re.match(r"Unknown command: (GR|SVT|SVA|GI)\b", st)
        if m:
            self._gn_restarting = False
            self._gn_watch.stop()
            self._gnss_status(f"This firmware does not know {m.group(1)}: the GNSS tab needs "
                              "build 72 of 19.11.2026 or later", bad=True)
            return
        # the sky, from the report's position line - its count and HDOP only
        if "Sat:" in s and "HDOP:" in s:
            m1 = re.search(r"Sat:\s*(\d+)", s)
            m2 = re.search(r"HDOP:\s*(\S+)", s)
            if m1 and m2:
                h = m2.group(1)
                sky = f"{m1.group(1)} in use, HDOP {h}" + (" - Time Mode" if h == "TIME" else "")
                if sky != self._gn_sky:
                    self._gn_sky = sky
                    self.gn_facts["sky"].setText(sky)

    def _retheme(self):
        """After a theme change: everything that took a colour when it was made."""
        col = theme_colours(self)
        # A widget with a style sheet of its own (a bold label, a smaller font)
        # took the palette when it was polished and keeps it: set again, it
        # reads the new one. Without this a Light after a Dark left the state
        # label and the span hint in the dark theme's light grey.
        for wdg in self.findChildren(QWidget):
            ss = wdg.styleSheet()
            if ss and not wdg.property("tone"):
                wdg.setStyleSheet("")
                wdg.setStyleSheet(ss)
        for lbl in self.findChildren(QLabel):
            role = lbl.property("tone")
            if role:
                lbl.setStyleSheet(f"color:{col[role]}; {lbl.property('tone_extra') or ''}")
        if getattr(self, "_help_body", None) is not None:
            self._help_body.setHtml(self._help_html())
        if getattr(self, "_tabs", None) is not None:
            self._tabs.restyle()
        set_dark_title_bar(self, self._theme.dark)

    def _on_theme_changed(self, choice):
        self._theme.apply(choice)
        try:
            s = tuner_settings()
            s.setValue("theme", choice)
            s.sync()
        except Exception:
            pass
        self._retheme()

    def _on_system_scheme(self, *_):
        """The desktop went light or dark: Auto follows it."""
        if self._theme.choice == "Auto":
            self._theme.apply("Auto")
            self._retheme()

    # ---- actions ----------------------------------------------------------
    def apply_ltic_stage(self, stage):
        verbs = LTIC_STAGE_VERBS[stage]
        for verb, k in zip(verbs, ("Kp", "Ki", "Kd", "IL")):
            val = self.ltic_boxes[(stage, k)].value()
            self.worker.send(f"{verb} {val:g}")

    def apply_pid(self, verb):
        n = self._pid_n()
        key = PID_PARAMS[verb][6]
        val = self.pid_boxes[key].value()
        if verb in ("BC", "BS", "NS"):              # one value each, not per algorithm
            self.worker.send(f"{verb} {val:g}")
        else:
            self.worker.send(f"{verb} {n} {val:g}")
        self._pid_vals.setdefault(n, {})[key] = val

    def apply_cal(self, verb):
        val = self.cal_boxes[verb].value()
        if verb == "LRN":
            # LRN is two commands in one: the words 0 and 1 switch the LRN
            # self-learning off and on, and any other number is the detector
            # range in ns. So a range below 2 is refused here, and the value
            # goes as plain decimals - {val:g} wrote 1e+06 for a million, which
            # firmware before build 58 read as 1 (learning on) with atoi().
            if val < 2.0:
                QMessageBox.information(
                    self, "LRN range",
                    "The detector range must be at least 2 ns.\n\n"
                    "LRN 0 and LRN 1 switch self-learning off and on - "
                    "type them in the console if that is what you want.")
                return
            self.worker.send(f"LRN {val:.2f}")
            return
        self.worker.send(f"{verb} {val:g}")

    def apply_lars_param(self, verb):
        """Write one algo 11 (LTIC-Lars) parameter live."""
        _, _, _, dec = LARS_PARAMS[verb]
        val = self.lars_boxes[verb].value()
        self.worker.send(f"{verb} {int(val) if dec == 0 else val:g}"
                         if dec == 0 else f"{verb} {val:g}")

    def read_lars_params(self):
        """Query every algo 11 parameter; each replies 'name=value' on one line."""
        for verb in LARS_PARAMS:
            self.worker.send(verb)

    def apply_algo12_param(self, verb):
        """Write one algo 12 (multi-level accumulator) scalar parameter live."""
        _, _, _, dec = MLACC_PARAMS[verb]
        val = self.algo12_boxes[verb].value()
        self.worker.send(f"{verb} {int(val) if dec == 0 else val:g}"
                         if dec == 0 else f"{verb} {val:g}")

    def read_algo12_params(self):
        """Query the algo 12 scalars and the whole limit table.

        The limits were missing from this, so their spin boxes sat at zero until
        somebody typed in them — and pressing Send would then have written eleven
        zeros over a table the firmware had defaults for. A control that shows a
        value the device does not hold is worse than one that shows nothing.

        `MLP n` with no value prints the current setting, so eleven of those fill
        the table.
        """
        for verb in MLACC_PARAMS:
            self.worker.send(verb)
        for level in range(len(MLACC_LEVEL_SECS)):
            self.worker.send(f"MLP {level}")

    def _set_active_algo(self, algo):
        """Track the active algorithm from telemetry and retitle the plots.

        Algorithms 10 and 11 have a phase detector; nothing else does. Leaving
        the phase and detector panes up under a PID algorithm gives two panes
        that stay empty for the whole session, so they are repointed at drift
        and Vctl instead and the titles follow."""
        if algo == self._active_algo:
            return
        self._active_algo = algo
        self._apply_plot_series()
        self._algo_follow(algo)

    def _plot_family(self):
        # 10 and 11 shared a family until 11 got its own overlay: the panes are
        # the same pair, but only 11 publishes a filtered phase to draw over
        # them, and the family is what selects the overlay.
        if self._active_algo == 10:        return "ltic"
        if self._active_algo == 11:        return "lars"
        if self._active_algo == 12:        return "mlacc"
        if self._active_algo == 13:        return "kalman"
        return "pid"

    def _apply_plot_series(self):
        """Point the two upper curves at the fields that suit the active family
        and relabel them. Clears the curves so a switch cannot leave the previous
        algorithm's trace on screen looking like current data."""
        if not hasattr(self, "curve_phase"):
            return
        fam = PLOT_SERIES[self._plot_family()]
        for (field, title, colour), plot, curve in (
                (fam[0], self.plot_phase, self.curve_phase),
                (fam[1], self.plot_vph,   self.curve_vph)):
            plot.setTitle(title)
            curve.setPen(pg.mkPen(colour, width=2))
            curve.setData([], [])
        self._series_top = fam[0][0]
        self._series_mid = fam[1][0]
        # The overlay follows the family. Cleared and hidden for every family
        # that has none, so a switch away from algorithm 13 cannot leave a stale
        # estimate lying across the next loop's measurement.
        ov = PLOT_OVERLAY.get(self._plot_family())
        self._series_over = ov
        if hasattr(self, "curve_over"):
            self.curve_over.setData([], [])
            self.curve_over.setVisible(ov is not None)
            if ov is not None:
                self.curve_over.setPen(pg.mkPen(ov[2], width=2))
        # One series needs no legend - the pane title already names it, and a
        # box saying "measured" over a single trace is furniture. It appears
        # only where there are two things to tell apart.
        if getattr(self, "phase_legend", None) is not None:
            try:
                self.phase_legend.setVisible(ov is not None)
            except Exception:
                pass
        # The Vphase band guides only mean anything against the detector trace,
        # so they come down when that pane is showing a control voltage instead.
        show_guides = (self._series_mid == "Vphase")
        for attr in ("vph_anchor", "vph_lo", "vph_hi"):
            ln = getattr(self, attr, None)
            if ln is not None:
                try:
                    ln.setVisible(show_guides)
                except Exception:
                    pass
        self.refresh_plots()

    def send_manual(self):
        txt = self.cmd_edit.text().strip()
        if txt:
            self.worker.send(txt)
            self.cmd_edit.clear()

    # ---- settings backup / restore (EB / EL) ------------------------------
    def _backup_busy(self):
        return self._bak_lines is not None or self._rst is not None

    def _fw_text(self):
        return " ".join(x for x in (self._fw_ver, self._fw_date, self._fw_time,
                                    ("build " + self._fw_build) if self._fw_build else "")
                        if x)

    def backup_settings(self):
        if not self.worker.isRunning():
            QMessageBox.information(self, "Backup settings", "Connect to the board first.")
            return
        if self._backup_busy():
            return
        self._bak_lines = []
        self._bak_timer.start(4000)      # before the send: the answer stops it
        self.worker.send("EB")

    def _later(self, box, title, text):
        """A message box, opened once the line handler has returned.

        A modal dialog runs an event loop of its own, and one opened from the
        handler of a line runs it INSIDE that handler: every line that arrives
        while it is open is handled - logged, shown, parsed - before the line
        that opened it, which reaches the log and the Raw monitor only when the
        dialog closes. Marek's capture of 11.11 had `EB: end` eight seconds and
        eight reports after the printout, the time the Save dialog was open.
        The flash warning in _on_line was opened this way from the start."""
        QTimer.singleShot(0, lambda: box(self, title, text))

    def _backup_line(self, line):
        """A line while an EB printout is being collected."""
        if line.startswith("EB: no settings record"):
            self._bak_timer.stop()
            self._bak_lines = None
            self._later(QMessageBox.information, "Backup settings",
                        "The board has no saved settings record yet.\n"
                        "Save one with ES, then back it up.")
            return
        self._bak_lines.append(line)
        if line != "EB: end":
            return
        self._bak_timer.stop()
        lines, self._bak_lines = self._bak_lines, None
        try:
            data, layout = settings_backup_parse("\n".join(lines))
        except ValueError as e:
            self._later(QMessageBox.warning, "Backup settings",
                        f"The printout did not arrive whole: {e}.\nTry again.")
            return
        # The Save dialog after this handler (see _later): "EB: end" is logged in its place.
        QTimer.singleShot(0, lambda: self._backup_save(lines, data, layout))

    def _backup_save(self, lines, data, layout):
        name = time.strftime("gpsdo_settings_%Y%m%d_%H%M.txt")
        path, _ = QFileDialog.getSaveFileName(
            self, "Save settings backup", name, "Settings backup (*.txt);;All files (*)")
        if not path:
            return
        try:
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write(settings_backup_file_text(
                    lines, self._fw_text(), time.strftime("%Y-%m-%d %H:%M")))
        except OSError as e:
            QMessageBox.warning(self, "Backup settings", f"Could not write the file: {e}")
            return
        self.monitor.append(f"*** settings backup: {len(data)} bytes, layout {layout} -> {path}")

    def restore_settings(self):
        if not self.worker.isRunning():
            QMessageBox.information(self, "Restore settings", "Connect to the board first.")
            return
        if self._backup_busy():
            return
        path, _ = QFileDialog.getOpenFileName(
            self, "Open settings backup", "", "Settings backup (*.txt);;All files (*)")
        if not path:
            return
        try:
            with open(path, "r", encoding="utf-8", errors="replace") as f:
                text = f.read()
            data, layout = settings_backup_parse(text)
        except (OSError, ValueError) as e:
            QMessageBox.warning(self, "Restore settings", f"Not a usable backup: {e}")
            return
        saved = re.search(r"^# firmware: (.*)$", text, re.M)
        r = QMessageBox.question(
            self, "Restore settings",
            f"Write this backup to the board's flash ring?\n\n"
            f"{os.path.basename(path)}: {len(data)} bytes, layout {layout}\n"
            f"saved from: {saved.group(1) if saved else 'unknown'}\n\n"
            "It replaces EVERY stored setting, the CT / LC / span calibration\n"
            "included, and the board recalls them at once. Back up the present\n"
            "settings first if you may want them again.",
            QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No,
            QMessageBox.StandardButton.No)
        if r != QMessageBox.StandardButton.Yes:
            return
        lines, end = settings_backup_el_lines(data)
        self._rst = {"lines": lines, "end": end, "i": 0, "n": len(data)}
        self._bak_timer.start(3000)
        self.worker.send(lines[0])

    def _restore_line(self, line):
        """An 'EL:' answer while a restore is in progress: send the next line
        only when the firmware has said it took the last one."""
        r = self._rst
        if "error" in line:
            self._bak_timer.stop()
            self._rst = None
            self._later(QMessageBox.warning, "Restore settings",
                        f"The board refused it; nothing was written.\n{line}")
            return
        if line.startswith("EL: restored"):
            self._bak_timer.stop()
            self._rst = None
            self.monitor.append(f"*** settings restored: {r['n']} bytes")
            QTimer.singleShot(0, self._restore_done)
            return
        m = re.match(r"EL: ([0-9A-Fa-f]{4}) ok$", line)
        if not m:
            return
        r["i"] += 1
        sent = min(r["i"] * SETTINGS_BACKUP_LINE, r["n"])
        if int(m.group(1), 16) != sent:
            self._bak_timer.stop()
            self._rst = None
            self.worker.send("EL END 0 0")       # closes the record on the board
            self._later(QMessageBox.warning, "Restore settings",
                        "The board lost a line; nothing was written. Try again.")
            return
        self._bak_timer.start(3000)
        self.worker.send(r["lines"][r["i"]] if r["i"] < len(r["lines"]) else r["end"])

    def _restore_done(self):
        """After `EL: restored`: offer the restart, then read the board again.
        With RB the read waits for the start-up that follows (the reset is seen,
        or the USB port comes back and is connected again); without it, for the
        recall's own lines to be over."""
        if QMessageBox.question(
                self, "Restore settings",
                "Restored and recalled.\n\nRestart the board now (RB), so that "
                "it starts cleanly from the restored settings?",
                QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No
                ) == QMessageBox.StandardButton.Yes:
            self.worker.send("RB")
        else:
            self._arm_read()

    def _backup_timeout(self):
        what = "Backup settings" if self._bak_lines is not None else "Restore settings"
        self._bak_lines = None
        self._rst = None
        QMessageBox.warning(
            self, what,
            "No answer from the board. The EB and EL commands need firmware\n"
            "build 72 or later (released as v1.10); nothing was written.")

    def confirm_send(self, cmd, question):
        r = QMessageBox.question(self, "Confirm", question,
                                 QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No)
        if r == QMessageBox.StandardButton.Yes:
            self.worker.send(cmd)

    # ---- serial plumbing --------------------------------------------------
    def refresh_ports(self):
        # This computer's ports, the network ports connected to before and the
        # entry that asks for a new one (build 79). What was chosen stays
        # chosen; a network port typed in is kept even before it is used -
        # losing it to a click on Refresh would mean typing it again.
        typed = self.port_combo.currentText().strip()
        if typed == NET_PORT_ENTRY:
            typed = self._port_prev
        cb = self.port_combo
        cb.blockSignals(True)
        cb.clear()
        for p in serial.tools.list_ports.comports():
            cb.addItem(p.device)
        for u in self._net_ports():
            if cb.findText(u) < 0:
                cb.addItem(u)
        if "://" in typed and cb.findText(typed) < 0:
            cb.insertItem(0, typed)
        cb.addItem(NET_PORT_ENTRY)
        i = cb.findText(typed) if typed else -1
        if i < 0 and cb.count() > 1:
            i = 0
        if i >= 0 and cb.itemText(i) != NET_PORT_ENTRY:
            cb.setCurrentIndex(i)
        else:
            cb.setCurrentIndex(-1)
            cb.setEditText("")
        cb.blockSignals(False)
        self._port_prev = cb.currentText().strip()

    def _net_ports(self):
        try:
            return net_port_history(tuner_settings().value("net_ports", ""))
        except Exception:
            return []

    def _remember_net_port(self, url):
        try:
            s = tuner_settings()
            s.setValue("net_ports", "\n".join(net_port_history(s.value("net_ports", ""), url)))
            s.sync()
        except Exception:
            pass

    def _port_picked(self, index):
        """An entry picked from the list: the one that asks opens the dialog,
        and what it gives is put on the list and chosen."""
        cb = self.port_combo
        if cb.itemText(index) != NET_PORT_ENTRY:
            self._port_prev = cb.itemText(index)
            return
        url = self._ask_net_port()
        cb.blockSignals(True)
        if url:
            if cb.findText(url) < 0:
                cb.insertItem(max(cb.count() - 1, 0), url)
            cb.setCurrentIndex(cb.findText(url))
        else:
            i = cb.findText(self._port_prev) if self._port_prev else -1
            cb.setCurrentIndex(i)
            if i < 0:
                cb.setEditText(self._port_prev)
        cb.blockSignals(False)
        self._port_prev = cb.currentText().strip()

    def _ask_net_port(self):
        """A port across the network, asked for: its URL, or None."""
        d = QDialog(self)
        d.setWindowTitle("Network port")
        form = QFormLayout(d)
        intro = QLabel("A serial port shared across the network: ser2net on another\n"
                       "computer, or an ESP serial bridge (esp-link, for one) wired\n"
                       "where the HC-06 goes.")
        form.addRow(intro)
        kind = QComboBox()
        kind.addItems(["raw TCP  (socket://)", "RFC 2217  (rfc2217://)"])
        host = QLineEdit()
        host.setPlaceholderText("192.168.1.50 or a name")
        port = QSpinBox()
        port.setRange(1, 65535)
        port.setValue(23)                      # esp-link's bridge
        last = next((p for p in map(net_port_parts, self._net_ports()) if p), None)
        if last:
            kind.setCurrentIndex(NET_PORT_KINDS.index(last[0]))
            host.setText(last[1])
            port.setValue(last[2])
        form.addRow("Protocol:", kind)
        form.addRow("Host:", host)
        form.addRow("TCP port:", port)
        note = QLabel("Over raw TCP the serial speed is set at the server: 57600\n"
                      "for the board's Bluetooth port (PA2/PA3). Over RFC 2217\n"
                      "the tuner sets it from Baud.")
        note.setStyleSheet("font-size:11px;")
        form.addRow(note)
        bb = QDialogButtonBox(QDialogButtonBox.StandardButton.Ok |
                              QDialogButtonBox.StandardButton.Cancel)
        bb.accepted.connect(d.accept)
        bb.rejected.connect(d.reject)
        form.addRow(bb)
        host.setFocus()
        while d.exec() == QDialog.DialogCode.Accepted:
            url = net_port_url(NET_PORT_KINDS[kind.currentIndex()], host.text(), port.value())
            if url:
                return url
            QMessageBox.warning(self, "Network port",
                                "Type the host: a name or an IP address, without spaces.")
        return None

    def toggle_connect(self):
        if self.worker.isRunning():
            self.worker.stop()
            self.worker.wait(1000)
            return
        port = self.port_combo.currentText().strip()
        if port == NET_PORT_ENTRY:
            self._port_picked(self.port_combo.currentIndex())
            port = self.port_combo.currentText().strip()
        if not port or port == NET_PORT_ENTRY:
            return
        # A QThread can't be restarted once its run() has returned, so make a
        # fresh worker for each connection rather than reusing the old object.
        self.worker = SerialWorker()
        self.worker.line_received.connect(self.on_line)
        self.worker.connection_changed.connect(self.on_conn)
        self.worker.configure(port, int(self.baud_combo.currentText()))
        self.worker.start()

    def on_conn(self, ok, msg):
        self.status_lbl.setText(msg if ok else f"disconnected ({msg})")
        self.connect_btn.setText("Disconnect" if ok else "Connect")
        if ok and "://" in str(self.worker.port or ""):
            self._remember_net_port(self.worker.port)   # listed next time
        if ok:
            # Pull the FULL device state so every panel starts populated, not just
            # the LTIC/FA tabs - once the board has finished starting.
            self._arm_read()
        else:
            self._stop_read()

    def _arm_read(self):
        """Read every parameter once the board has finished starting
        (StartupGate). A read already under way is dropped: it would reach a
        board that has just started again."""
        self._stop_read()
        self._gate.arm(time.monotonic())
        self._gate_timer.start()

    def _stop_read(self):
        self._gate.disarm()
        self._gate_timer.stop()
        self._sweep.clear()
        self._sweep_timer.stop()

    def _gate_tick(self):
        if self._gate.due(time.monotonic()):
            self._gate.disarm()
            self._gate_timer.stop()
            self._read_all_params()

    def _sweep_next(self):
        if not self.worker.isRunning():
            self._sweep.clear()
        if self._sweep:
            self.worker.send(self._sweep.popleft())
        if not self._sweep:
            self._sweep_timer.stop()

    def _read_all_params(self):
        """Query every parameter group the panels display, spaced over time.
        LL (LTIC algo 10), FA (damping), LP n (PID for each algo 3-9), the algo 11
        Lars params, the algo 12 multi-level scalars, and LL again for the
        calibration fields (which share LL); SPAN for the span box beside
        them (build 72)."""
        seq = []
        seq.append("V")                  # firmware version — checked against TOOL_VERSION
        seq.append("DV")                 # volts at full code, for the Vcmd plot
        seq.append("LL")                 # LTIC algo 10 + calibration fields
        seq.append("SPAN")               # the span jumper and each position's CT
        seq.append("FA")                 # FA damping
        for n in range(3, 10):           # PID algos 3-9, one reply block each
            seq.append(f"LP {n}")
        seq += list(LARS_PARAMS.keys())  # algo 11: LG/LD/LTC/LFD/LTO/LPL/LPF/LTK/LTR
        seq += list(MLACC_PARAMS.keys()) # algo 12: MG/MR
        # The limit boxes are the CONFIGURED table - the one MLP sets, MF 1 uses
        # and Send limits writes - so they are read with MLP n, as Read all on
        # the tab reads them (build 79). ML lists the table IN USE, which since
        # build 78 is the automatic one under MF 0, 2 and 3: filled from it, the
        # boxes showed that table, and Send limits right after connecting would
        # have copied it into the configured one. Eleven short queries instead
        # of one reply: about 1.5 s more of the sweep. Without them the table
        # showed zeros until somebody pressed Read all by hand.
        seq += [f"MLP {level}" for level in range(len(MLACC_LEVEL_SECS))]
        # Algorithm 13's settings and state, for its page on the LTIC tab.
        seq.append("KL")
        # The receiver report, for the GNSS tab (build 72).
        seq.append("GI")
        self._gn_fill = True
        # 150 ms between commands keeps the link unsaturated; the whole sweep
        # finishes in ~6 s, after which the panels reflect the device. From a
        # queue, so that a reset in the middle of it can drop the rest.
        self._sweep = deque(seq)
        self.monitor.append("*** reading the board's parameters")
        self._sweep_timer.start()

    def on_line(self, line):
        """Entry point for every received line.

        Wrapped, because a single exception in here stops the tuner receiving
        ANYTHING — not just the line that raised. That is how one misplaced
        attribute took down the LL calibration readback and the algo-12 limit
        table at the same time: the traceback fired on every telemetry line, so
        no reply ever reached its absorber, and the symptom looked like two
        unrelated parsing faults rather than one crash.

        A parse failure should cost one line, not the connection.
        """
        try:
            self._on_line(line)
        except Exception as e:                                  # noqa: BLE001
            self.monitor.append(f"*** line handler error: {e!r}")

    def _refresh_fw_status(self):
        """Compose the status line from whatever the board has told us so far.

        Three facts, and they answer different questions. The VERSION says which
        protocol this tuner is talking; the BUILD and compile time say which
        source tree it came from; the CRC says which binary is actually running,
        and it is the only one of the three that cannot be stale — the board
        computes it from its own flash at boot, so it stays honest even when the
        Arduino builder reuses an object file and the timestamp does not.

        Two captures from two different builds once carried the same timestamp
        and cost an hour of arguing with a log that was right, which is why the
        CRC is here at all and why all three are shown rather than one.

        Everything past the version is optional: an older firmware answers V with
        the name alone and the line simply says less."""
        if not self._fw_ver:
            return
        bits = [f"firmware v{self._fw_ver}"]
        # From build 56 the name carries the build ("v1.07.57rt"; build 56
        # itself wrote "v1.07-rt56") and the stamp still ends in "build N", for
        # tuners that predate the name. Once.
        b = self._fw_build
        if b and not (self._fw_ver.endswith(f".{b}rt") or
                      self._fw_ver.endswith(f"-rt{b}")):
            bits.append(f"build {b}")
        if self._fw_date:
            # Seconds are noise at a glance; the CRC settles any real ambiguity.
            bits.append(f"{self._fw_date} {self._fw_time[:5]}".strip())
        if self._fw_crc:
            bits.append(f"CRC {self._fw_crc}")
        if not self._fw_match:
            bits.append(f"tuner v{TOOL_VERSION} (MISMATCH)")
        self.status_lbl.setText("connected — " + "  ".join(bits))

    def _on_line(self, line):
        # Data arriving proves the link is live — if the status label somehow
        # missed the connect signal (e.g. a restarted worker), correct it here.
        if self.worker.isRunning() and self.connect_btn.text() == "Connect":
            self.connect_btn.setText("Disconnect")
            self.status_lbl.setText(self.worker.port or "connected")
            # A new board may be a different binary; forget the old identity so
            # a stale build number cannot survive a reconnect.
            self._fw_ver = self._fw_date = self._fw_time = ""
            self._fw_build = self._fw_crc = ""
            self._fw_match = True

        # When to read the board's parameters (StartupGate). A reset seen while
        # connected - over Bluetooth or a UART adapter the link survives one,
        # and RB is one - means another start-up, and perhaps other settings:
        # the read is armed again, to wait for that start-up to be over.
        if StartupGate.is_boot(line):
            self._arm_read()
        else:
            self._gate.feed(line, time.monotonic())

        # The firmware's flash check at boot (build 72) stopped the board: the
        # program in its flash is not the one that was uploaded. It says so
        # every 15 s on the console, which here is the Raw monitor tab - easy
        # not to see while the plots simply stay still. Once per session, and
        # after this handler returns, so the line still reaches the monitor.
        if "FLASH CHECK FAILED" in line and not getattr(self, "_flash_warned", False):
            self._flash_warned = True
            QTimer.singleShot(0, lambda: QMessageBox.critical(
                self, "Flash check failed",
                "The board has stopped at boot: the program in its flash is not\n"
                "the one that was uploaded (a flash fault, or something wrote\n"
                "over it).\n\n"
                "Upload the firmware again. An upload leaves the settings in\n"
                "sector 7 as they are.\n\n"
                "The Raw monitor has the details. Typing RUN there starts the\n"
                "firmware anyway, at your own risk."))

        # A settings backup or restore in progress takes its own lines first;
        # they still go on to the monitor and the log below.
        s = line.strip()
        if self._bak_lines is not None and s.startswith("EB"):
            self._backup_line(s)
        elif self._rst is not None and s.startswith("EL:"):
            self._restore_line(s)

        if self._logfile is not None:
            try:
                # Only the file is redacted. The monitor below and every plot
                # still see the real line — the operator is looking at their own
                # screen and wants their own fix on it.
                self._logfile.write(
                    (redact_position(line) if self._log_redacting else line) + "\n")
                self._log_lines += 1
            except OSError as e:
                self._stop_logging()
                self.monitor.append(f"*** logging failed, stopped: {e}")
        if self._csvfile is not None:
            # One row per telemetry block, emitted when the NEXT block starts —
            # so the file always trails real time by one second. That is the
            # price of not guessing where a block ends, and a second of lag in a
            # week-long capture is not a price.
            try:
                r = self._csv.feed(line)
                if r is not None:
                    self._csvfile.write(",".join(r) + "\n")
                    self._csv_rows += 1
            except OSError as e:
                self._stop_logging()
                self.monitor.append(f"*** CSV write failed, stopped: {e}")

        # raw monitor — keep it bounded without touching cursor enums (which
        # differ between Qt5/Qt6 bindings). Once it grows past the cap, drop the
        # oldest lines by rewriting from the retained tail.
        self.monitor.append(line)
        self._monitor_lines += 1
        # Trim in blocks, not on every line. Rebuilding the document costs O(n),
        # so doing it once per line past the cap meant several full rebuilds per
        # second — over a week that is six hundred thousand of them. Letting it
        # overshoot to 2500 before cutting back to 1500 does the same job for a
        # fraction of the work, and the operator cannot see the difference.
        if self._monitor_lines > 2500:
            text = self.monitor.toPlainText()
            kept = text.split("\n")[-1500:]
            self.monitor.setPlainText("\n".join(kept))
            self._monitor_lines = len(kept)
            # scroll to the bottom after the rewrite
            sb = self.monitor.verticalScrollBar()
            sb.setValue(sb.maximum())

        # The Calibration tab's span box (build 72): the span report, from SPAN
        # or the DAC report. Its lines are its own - the GNSS report's window
        # and KL's take every indented line for a moment after their first,
        # and the read at connect sends SPAN among them.
        if not self._span_line(line):
            # The GNSS tab (build 72): the receiver report, a restart, the sky.
            self._gnss_line(line)
            # The LTIC tab's algo-13 page (build 72): KL, and KR / KQ / KT / KC / KF.
            self._kalman_line(line)

        # live numeric fields
        #
        # ONE TIME SAMPLE PER TELEMETRY SECOND, not one per line that happened to
        # carry a field. The old rule appended to the shared time buffer whenever
        # any field parsed, which is four of the six lines in a block — so the
        # time axis filled about four times as fast as any individual series, and
        # series() paired the newest 1725 phase samples with the newest 1725
        # TIMESTAMPS, which covered only the last quarter of that span. Every
        # plot in this tool has therefore been squashed 4:1 along X, and the
        # "30 h" buffer was 30 h of phase against 7.5 h of clock. Measured on the
        # 21.08 capture: 1725 telemetry seconds, 6872 time samples.
        #
        # The Up: line is printed exactly once a second by every algorithm, so it
        # is the tick. Fields are then padded forward to it, which keeps every
        # series the same length as the axis by construction rather than by
        # coincidence.
        if line.startswith("Up:"):
            self.tbuf.append(time.time() - self.t0)
            self._rd_mode = False
        elif not self._rd_mode and is_tab_report(line):
            # THE BOARD IS IN RD. Its reports keep coming, so nothing else here
            # would ever say why the plots stay empty. Nothing is sent back: RD
            # may be wanted, by a logger on the other port. The next Up: line
            # clears this, and the state word comes back with that block.
            self._rd_mode = True
            self.last_state = "RD"
            self.state_lbl.setText("state: RD  (tab-delimited report - type RH for the plots)")
            self.state_lbl.setStyleSheet("font-weight: bold; color: #c62828;")
        for field in ("Vphase", "Vctl", "dph", "PWM", "drift", "damp", "qErr",
                      "scale", "phase", "ph", "level", "corr", "arm", "sig", "zc",
                      # CPU load, appended to the sensor line by the firmware.
                      # Kept in the same buffer machinery as everything else so
                      # it can be picked as a plot series without special cases.
                      "CPU"):
            v = self.parser.extract(line, field)
            if v is not None:
                self._push(field, v)
        f = self.parser.parse_freq(line)
        if f is not None:
            self._push("freq_err", f - 10_000_000.0)

        # The control voltage the loop commands, from the code rather than the
        # noisy ADC read-back (see PLOT_SERIES). DV comes from the DV reply, the
        # DAC report or a DV change; until one arrives the firmware default holds.
        m_dv = re.search(r"DV:\s*([\d.]+)\s*V at full code|commanded (?:now scaled )?at\s*([\d.]+)\s*V", line)
        if m_dv:
            self.dac_fullscale = float(m_dv.group(1) or m_dv.group(2))
        if line.startswith("PWM:"):
            pv = self.parser.extract(line, "PWM")
            if pv is not None:
                self._push("Vcmd", pv / 65536.0 * self.dac_fullscale)


        # `is not None`, not a truth test: parse_state returns "" for the
        # firmware's "___" — the loop saying it has nothing to report — and that
        # is a state change to show, not a line to ignore. Treating it as falsy
        # left the label on the previous word, which is the same stale-display
        # bug in a different place.
        st = self.parser.parse_state(line)
        if st is not None:
            self.last_state = st
            hint = self.parser.STATE_HINT.get(st, "")
            self.state_lbl.setText(f"state: {st or '-'}" + (f"  ({hint})" if hint else ""))
            # RAILS asks for the operator, and TEST says nothing steers: in red.
            self.state_lbl.setStyleSheet("font-weight: bold;" + (" color: #c62828;" if st in ("RAILS", "TEST") else ""))

        # Track the active algorithm from the Learn line so the LTIC tab can show
        # the algo-10 stage PID or the algo-11 Lars params as appropriate. The
        # Both LTIC loops now share the ACQ/LOCK labels, so only the middle state
        # tells them apart: DPLL is algo 10, PLL is algo 11. The "algo=N" field on
        # the Learn line stays the primary and unambiguous source.
        m_algo = re.search(r"algo=(\d+)", line)
        if m_algo:
            self._set_active_algo(int(m_algo.group(1)))
        elif st == "PLL":
            self._set_active_algo(11)
        elif st == "DPLL":
            self._set_active_algo(10)

        # Read-back blocks are accumulated from the header until the block ends,
        # then parsed whole. The LL block starts at "LTIC ... parameters:" and
        # ends at "state="; the LP block is the "Algo N" line - the whole PID
        # on it from build 72, plus Ki/Kd/IL followers from older firmware,
        # which ended a line after every number.
        if "parameters:" in line and "LTIC" in line:
            self._ll_buf = [line]
            self._ll_active = True
            return
        if getattr(self, "_ll_active", False):
            self._ll_buf.append(line)
            if "state=" in line:               # end of the LL block
                self._ll_active = False
                self._absorb_ll_block("\n".join(self._ll_buf))
            return
        if self._pid_extra_line(line):
            return
        if line.strip().startswith("Algo ") and "Kp=" in line:
            if "IL=" in line:                  # build 72 on: all on this line
                self._lp_active = False
                self._absorb_lp_block(line)
                return
            self._lp_buf = [line]
            self._lp_active = True
            return
        if getattr(self, "_lp_active", False):
            # Ki/Kd/IL follow the Algo line; stop at the first non-matching line
            if re.match(r"\s*(Ki|Kd|IL)=", line):
                self._lp_buf.append(line)
                if "IL=" in line:
                    self._lp_active = False
                    self._absorb_lp_block("\n".join(self._lp_buf))
                return
            else:
                self._lp_active = False
                self._absorb_lp_block("\n".join(self._lp_buf))
                # fall through to handle this line normally
        # Firmware version banner, e.g. "GPSDO v1.07.57rt compiled 2026-09-23
        # 11:02:37  build 57" - the build is in the name from build 56 on
        # (build 56 itself wrote "v1.07-rt56"); before that it read
        # "GPSDO v1.06-rtos ...  build 27". Whatever follows the release is
        # kept as the suffix, so all three forms parse, and only the release
        # (1.07) is compared against the one this tuner was written for; the
        # third number in "v1.07.57rt" is the build, not part of the release.
        # A mismatch is reported once and not treated as fatal,
        # because an older board is still worth talking to — the operator just
        # needs to know why something might read oddly.
        #
        # The compile stamp and the build serial are optional on purpose: an
        # older firmware answers V with the name and version alone, and this has
        # to keep working against it. Everything past the version is captured
        # only if the board offered it.
        m_ver = re.match(r"\s*GPSDO\s+v(\d+\.\d+)(\S*)"
                         r"(?:\s+compiled\s+(\d{4}-\d{2}-\d{2})\s+(\d{2}:\d{2}:\d{2}))?"
                         r"(?:\s+build\s+(\d+))?", line)
        if m_ver:
            fw = m_ver.group(1)
            self._fw_ver   = fw + (m_ver.group(2) or "")
            self._fw_date  = m_ver.group(3) or ""
            self._fw_time  = m_ver.group(4) or ""
            self._fw_build = m_ver.group(5) or ""
            self._fw_match = (fw == TOOL_VERSION)
            self._refresh_fw_status()
            if not self._fw_match:
                self.monitor.append(
                    f"*** Version mismatch: firmware v{fw}, tuner v{TOOL_VERSION}."
                    f" Some fields may read wrong or some commands may be"
                    f" rejected. Use the matching pair.")
            return

        # "image CRC32 78B08D26  (267156 bytes)" — the identity that cannot be
        # stale, since the board computes it from its own flash at boot. The
        # banner writes "bytes of flash", V writes "bytes"; both are taken, and
        # "image CRC32 unavailable" matches neither, so no bogus value is shown.
        m_crc = re.match(r"\s*image CRC32\s+([0-9A-Fa-f]{8})", line)
        if m_crc:
            self._fw_crc = m_crc.group(1).upper()
            self._refresh_fw_status()
            return

        # Algo 11 (LTIC-Lars) single-line readbacks: "gain=0.300", "damping=3.000",
        # "time_const_s=60", etc. Map the firmware field name back to its verb and
        # drop the value into the matching spinbox without echoing a write.
        # The pattern tolerates a trailing unit and a parenthesised gloss, for
        # the reason spelled out under the algo-12 block below: LTO and LTR now
        # answer "tic_offset=2.1104 V (2620 counts)" — volts at the face, ADC
        # counts still in the settings block — and an end-anchored pattern would
        # have dropped every one of those replies in silence, leaving the box
        # empty while the board was answering perfectly well.
        for verb, fname in LARS_FIELD_NAMES.items():
            m = re.match(rf"\s*{fname}=([-+]?\d+(?:\.\d+)?)\s*[A-Za-z/]*\s*(?:\(.*\))?\s*$", line)
            if m and verb in self.lars_boxes:
                self.lars_boxes[verb].blockSignals(True)
                self.lars_boxes[verb].setValue(float(m.group(1)))
                self.lars_boxes[verb].blockSignals(False)
                return

        # Algo 12 (multi-level accumulator) single-line readbacks:
        #   m_gain=0.000 (auto from CT)      m_run_level=9
        #   m_thr_src=3 (measured)           m_thr_tgt=3600s (default)
        # Same mechanism as Lars, but the pattern has to tolerate a trailing
        # unit and a parenthesised gloss. Anchoring hard at the value — which is
        # what this did — meant every annotated reply was silently dropped: the
        # gain box stayed empty for the whole of MG 0, which is the default, and
        # MF/MFT would never have filled at all. A control that shows nothing
        # while the board is answering is the same failure as one that shows a
        # value the board does not hold.
        for verb, fname in MLACC_FIELD_NAMES.items():
            m = re.match(rf"\s*{fname}=([-+]?\d+(?:\.\d+)?)\s*[A-Za-z/]*\s*(?:\(.*\))?\s*$", line)
            if m and verb in self.algo12_boxes:
                self.algo12_boxes[verb].blockSignals(True)
                self.algo12_boxes[verb].setValue(float(m.group(1)))
                self.algo12_boxes[verb].blockSignals(False)
                return

        # Limit table: MLP's "configured lim[6]=126ns (32350 units over 128s)"
        # fills its box; ML's rows of the table in use are taken and fill
        # nothing (build 79).
        if self.absorb_algo12_limit(line):
            return

        if "DPLL=" in line and "LOCK=" in line:
            d, l = self.parser.parse_fa(line)
            if d:
                self.fa_dpll.setCurrentText(str(d))
            if l:
                self.fa_lock.setCurrentText(str(l))

    def _absorb_ll_block(self, block):
        """Populate LTIC PID + calibration panels from a full LL block."""
        parsed = self.parser.parse_ll(block)
        for stage in ("ACQ", "DPLL", "LOCK"):
            for k in ("Kp", "Ki", "Kd", "IL"):
                if (stage, k) in self.ltic_boxes and k in parsed[stage]:
                    self.ltic_boxes[(stage, k)].setValue(parsed[stage][k])
        cal = parsed["cal"]
        for verb in LTIC_CAL:
            if verb in cal and verb in self.cal_boxes:
                self.cal_boxes[verb].setValue(cal[verb])
        # LPOL combo (stored as -1/0/1)
        if "LPOL" in cal:
            self.pol_combo.setCurrentText(
                {-1: "-1", 0: "0", 1: "+1"}.get(int(cal["LPOL"]), "0"))
        # Vphase band guides from the ramp geometry
        if "LZO" in cal:
            anchor = cal["LZO"]
            self.vph_anchor.setPos(anchor)
            vsat = anchor / 0.63212 if anchor > 0 else 0
            if vsat:
                self.vph_lo.setPos(0.15 * vsat)
                self.vph_hi.setPos(0.85 * vsat)

    def _absorb_lp_block(self, block):
        """Populate the PID panel from a full 'Algo N ...' block."""
        algo, vals = self.parser.parse_lp(block)
        if vals:
            self._pid_store(algo, vals)

    # ---- gpsdo_tz_table.h generation ------------------------------------------
    # Absorbed from the former tools/gen_tz_table.py so the tuner is the only
    # script anyone has to keep. The logic is unchanged; what is new is that the
    # zone data is looked for in several places rather than assuming
    # /usr/share/zoneinfo, which does not exist on Windows — where this tool
    # mostly runs. Python's own zoneinfo module knows where to look, and the
    # tzdata PyPI package is the usual answer on Windows.

    @staticmethod
    def _tz_pkg_dir():
        """Directory of the tzdata package, or "" if it is not installed."""
        try:
            import tzdata
            d = os.path.join(os.path.dirname(tzdata.__file__), "zoneinfo")
            return d if os.path.isdir(d) else ""
        except Exception:
            return ""

    @staticmethod
    def _tz_iana_version():
        """Which IANA release the data came from, when it can be established.

        The tzdata package states it directly. A system zoneinfo directory
        usually cannot: TZif files carry no version field, which is a known gap
        in the format, so an OS-supplied database is stamped as unknown rather
        than guessed at."""
        try:
            import tzdata
            return getattr(tzdata, "IANA_VERSION", "") or ""
        except Exception:
            return ""

    @staticmethod
    def _tz_sources():
        """Directories that may hold TZif files, best candidate first."""
        paths = []
        try:
            import zoneinfo
            paths.extend(str(x) for x in zoneinfo.TZPATH)
        except Exception:
            pass
        try:
            import tzdata
            paths.append(os.path.join(os.path.dirname(tzdata.__file__), "zoneinfo"))
        except Exception:
            pass
        for p in ("/usr/share/zoneinfo", "/usr/lib/zoneinfo", "/etc/zoneinfo"):
            paths.append(p)
        seen, out = set(), []
        for p in paths:
            if p and p not in seen and os.path.isdir(p):
                seen.add(p); out.append(p)
        return out

    @staticmethod
    def _tz_collect(base):
        """Zones as (name, posix_rule). The final line of a TZif file is the
        POSIX TZ string for the CURRENT rule, which is all a GPSDO needs."""
        zones = []
        for root, dirs, files in os.walk(base):
            dirs[:] = [d for d in dirs if d not in ("posix", "right")]
            for f in files:
                fp = os.path.join(root, f)
                if os.path.islink(fp):          # aliases: US/Eastern -> America/New_York
                    continue
                name = os.path.relpath(fp, base).replace(os.sep, "/")
                if name.endswith((".tab", ".list")) or "/" not in name:
                    continue
                if name.startswith("Etc/"):     # GMT+N aliases with inverted signs
                    continue
                try:
                    data = open(fp, "rb").read()
                except OSError:
                    continue
                if not data.startswith(b"TZif"):
                    continue
                parts = data.split(b"\n")
                if len(parts) >= 2 and parts[-2]:
                    zones.append((name, parts[-2].decode("ascii", "ignore")))
        return zones

    @staticmethod
    def _tz_verify(zones):
        """Does each rule describe the era the table will actually live in?

        WHY THIS EXISTS, and why it asks about the FUTURE rather than the
        present. The rule for each zone is the POSIX string at the end of its
        TZif file, which is the rule that applies AFTER the last transition the
        file stores - not necessarily the rule in force on the day the table is
        generated. For a zone with a legislated change ahead of it the two
        differ, and whether that is a fault depends entirely on which question
        you ask.

        Asked as "is this rule right for calendar year 2026?", six zones look
        broken: British Columbia and Alberta stop observing DST on 1 November
        2026 (IANA 2026d), so their footers read MST7 and CST6 while the first
        ten months of the year still had PDT and MDT. Asked as "is it right for
        the years this table will be in flash?", all six are correct and the
        footer is exactly the right choice. The second question is the one that
        matters, and this check asks it: it compares each rule against the
        zone's behaviour a full two to three years out.

        Returns a list of complaints, empty when everything agrees. The check is
        an offset comparison rather than a second POSIX evaluator on purpose - a
        reimplementation of the firmware's rule engine could be wrong in the
        same place and agree with itself."""
        try:
            import datetime, re
            from zoneinfo import ZoneInfo, available_timezones
        except Exception:
            return ["(zoneinfo unavailable - rules not verified)"]
        avail = available_timezones()
        UTC   = datetime.timezone.utc

        def _off(v):
            """A POSIX offset field -> minutes EAST of UTC. The field is
            west-positive, which is the opposite of every other convention in
            this project and the reason for the minus."""
            sign = -1 if v.startswith("-") else 1
            v = v.lstrip("+-")
            h, _, mm = v.partition(":")
            return -(sign * (int(h) * 60 + int(mm or 0)))

        NAME = r"(?:<[^>]+>|[A-Za-z]+)"
        OFF  = r"[+-]?\d+(?::\d+)*"

        def rule_offsets(rule):
            """The set of offsets a rule can produce, in minutes east of UTC.

            BOTH of them, not just the standard one - and that is not pedantry.
            Ireland writes its zone as IST-1GMT0: IST is the STANDARD and GMT is
            a negative summer-time, which is backwards from everywhere else and
            entirely legal POSIX. A check that reads only the first offset calls
            Dublin broken every single time, and a check that cries wolf on a
            correct zone is worse than no check at all - it is how a real
            complaint gets scrolled past."""
            m = re.match(rf"^({NAME})({OFF})(?:({NAME})({OFF})?)?", rule)
            if not m:
                return None
            std = _off(m.group(2))
            if not m.group(3):
                return {std}
            return {std, _off(m.group(4)) if m.group(4) else std + 60}

        out  = []
        base = datetime.datetime.now(UTC) + datetime.timedelta(days=730)
        for name, rule in zones:
            if name not in avail:
                continue
            try:
                tz = ZoneInfo(name)
            except Exception:
                continue
            offs, dst = set(), False
            for k in range(0, 366, 7):            # a whole year, two years out
                t = (base + datetime.timedelta(days=k)).astimezone(tz)
                offs.add(int(t.utcoffset().total_seconds() // 60))
                if (t.dst() or datetime.timedelta()).total_seconds():
                    dst = True
            ro  = rule_offsets(rule)
            has = "," in rule
            if ro is None:
                out.append(f"{name}: rule {rule!r} not understood")
            elif has != dst:
                out.append(f"{name}: rule {rule!r} says DST={has}, tzdata says {dst}")
            elif ro != offs:
                out.append(f"{name}: rule {rule!r} -> {sorted(ro)} min, "
                           f"tzdata {sorted(offs)}")
        return out

    def generate_tz_table(self):
        """Write gpsdo_tz_table.h next to this script from the machine's own tzdata."""
        sources = self._tz_sources()
        zones = []
        used = ""
        for base in sources:
            zones = self._tz_collect(base)
            if zones:
                used = base
                break
        if not zones:
            self.monitor.append(
                "*** tz_table: no zone data on this machine. Run:  pip install tzdata")
            self.monitor.append(
                "*** (IANA publishes source that needs the zic compiler; the tzdata "
                "package is the same data already compiled, and Windows ships none "
                "of its own.)")
            return

        # The lookup in gpsdo_tz.cpp bisects on the city name, so the table must
        # be sorted exactly the way it compares and must not contain duplicates.
        # Both are checked here rather than debugged on the bench.
        # Resolve city-name collisions before sorting. On Linux the legacy zone
        # names (US/Eastern, America/Buenos_Aires) are symlinks and were already
        # skipped above; the tzdata package stores them as real files, so the same
        # zone arrives twice under two names and the bisect would be ambiguous.
        # Rather than guess which entry is an alias, keep the most specific path —
        # America/Argentina/Buenos_Aires over America/Buenos_Aires — and drop the
        # rest. Deterministic, and a no-op on a system zoneinfo tree, which has no
        # collisions left to resolve.
        by_city = {}
        for n, r in zones:
            by_city.setdefault(n.split("/")[-1], []).append((n, r))
        zones, dropped = [], []
        for ent in by_city.values():
            if len(ent) == 1:
                zones.append(ent[0])
                continue
            ent.sort(key=lambda e: (-e[0].count("/"), e[0]))
            zones.append(ent[0])
            dropped.extend(e[0] for e in ent[1:])

        zones.sort(key=lambda z: z[0].split("/")[-1].lower())
        cities = [n.split("/")[-1] for n, _ in zones]
        if len(set(cities)) != len(cities):
            self.monitor.append("*** tz_table: internal, collisions unresolved")
            return
        if cities != sorted(cities, key=str.lower):
            self.monitor.append("*** tz_table: internal sort mismatch, aborted")
            return

        rules = sorted({s for _, s in zones})
        regions = sorted({n.split("/")[0] for n, _ in zones})
        if len(rules) > 255 or len(regions) > 255:
            self.monitor.append("*** tz_table: rule/region count exceeds uint8_t")
            return
        rule_id = {s: i for i, s in enumerate(rules)}
        reg_id = {r: i for i, r in enumerate(regions)}

        blob, offs = bytearray(), []
        for n, _ in zones:
            offs.append(len(blob))
            blob += n.split("/")[-1].encode("ascii") + b"\0"
        if len(blob) > 65535:
            self.monitor.append("*** tz_table: string blob exceeds uint16 offsets")
            return

        out = []
        w = out.append
        # Only claim an IANA release when the data actually came from the tzdata
        # package, which states its version. A system zoneinfo tree carries no
        # version field, so quoting the installed package's number against it
        # would be asserting something we have not checked.
        iana = self._tz_iana_version() if used == self._tz_pkg_dir() else ""
        w("/* AUTO-GENERATED by the GPSDO Tuner (Raw monitor tab) -- do not edit.\n"
          f" * IANA release: {iana or 'unknown (system zoneinfo carries no version)'}\n"
          f" * Generated:    {time.strftime('%Y-%m-%d %H:%M:%S')}\n"
          " * Zone data comes from this machine. To refresh it:\n"
          " *   pip install -U tzdata      (any OS; zic-compiled IANA data)\n"
          " * then press the button again. */\n")
        # GPSDO_TZ_TABLE_H, not TZ_TABLE_H. The file was renamed with the
        # gpsdo_ prefix in the v1.07 restructure and its guard renamed with it;
        # this line was missed, so every regeneration quietly put the old,
        # generic guard back - and "TZ_TABLE_H" is exactly the kind of name a
        # second library picks too.
        w("#ifndef GPSDO_TZ_TABLE_H\n#define GPSDO_TZ_TABLE_H\n\n"
          "#include <stdint.h>\n\n")
        w(f"#define TZ_NZONES   {len(zones)}\n")
        w(f"#define TZ_NRULES   {len(rules)}\n")
        w(f"#define TZ_NREGIONS {len(regions)}\n\n")
        w("/* POSIX TZ rule strings, deduplicated across zones. */\n")
        w("static const char *const tz_rule_str[TZ_NRULES] = {\n")
        for s in rules:
            w(f'    "{s}",\n')
        w("};\n\n")
        w("static const char *const tz_region_str[TZ_NREGIONS] = {\n")
        for r in regions:
            w(f'    "{r}",\n')
        w("};\n\n")
        w("/* City names, NUL-separated, sorted case-insensitively. */\n")
        w("static const char tz_city_blob[] =\n")
        line = ""
        for n, _ in zones:
            piece = f'"{n.split("/")[-1]}\\0"'
            if len(line) + len(piece) > 72:
                w(f"    {line}\n"); line = ""
            line += piece
        if line:
            w(f"    {line}\n")
        w(";\n\n")
        w("static const uint16_t tz_city_off[TZ_NZONES] = {\n")
        for i in range(0, len(offs), 12):
            w("    " + ",".join(f"{x:5d}" for x in offs[i:i + 12]) + ",\n")
        w("};\n\n")
        w("static const uint8_t tz_zone_region[TZ_NZONES] = {\n")
        ids = [reg_id[n.split("/")[0]] for n, _ in zones]
        for i in range(0, len(ids), 20):
            w("    " + ",".join(f"{x:3d}" for x in ids[i:i + 20]) + ",\n")
        w("};\n\n")
        w("static const uint8_t tz_zone_rule[TZ_NZONES] = {\n")
        ids = [rule_id[s] for _, s in zones]
        for i in range(0, len(ids), 20):
            w("    " + ",".join(f"{x:3d}" for x in ids[i:i + 20]) + ",\n")
        w("};\n\n")
        w("#endif /* GPSDO_TZ_TABLE_H */\n")

        path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "gpsdo_tz_table.h")
        try:
            with open(path, "w", encoding="utf-8") as fh:
                fh.write("".join(out))
        except OSError as e:
            self.monitor.append(f"*** tz_table: cannot write {path}: {e}")
            return

        approx = (len(blob) + len(zones) * 4
                  + sum(len(s) + 1 for s in rules)
                  + sum(len(r) + 1 for r in regions))
        self.monitor.append(
            f"*** gpsdo_tz_table.h written: {len(zones)} zones, {len(rules)} rules, "
            f"{len(regions)} regions, ~{approx / 1024:.1f} KB flash")
        # And then check it, rather than hoping. See _tz_verify for what it asks
        # and why it asks about two years out instead of today.
        problems = self._tz_verify(zones)
        if not problems:
            self.monitor.append(
                "*** rules verified against this machine's tzdata, two years out: "
                "all agree")
        else:
            self.monitor.append(
                f"*** rules verified: {len(problems)} zone(s) disagree with tzdata")
            for p in problems[:12]:
                self.monitor.append(f"***   {p}")
            if len(problems) > 12:
                self.monitor.append(f"***   ... and {len(problems) - 12} more")
        self.monitor.append(
            f"*** source: {used}"
            + (f"  (IANA {iana})" if iana
               else "  (system tree — carries no version field)"))
        self.monitor.append(f"*** file:   {path}")
        if dropped:
            self.monitor.append(
                f"*** {len(dropped)} legacy alias(es) dropped in favour of their "
                f"canonical names, e.g. {', '.join(sorted(dropped)[:3])}")

    def toggle_logging(self):
        """Start or stop writing the capture to disk.

        Files are created next to this script as gpsdo_YYYY-MM-DD_HH-MM-SS with
        a .log and/or .csv extension, and opened line-buffered, so a run that
        ends badly still leaves usable data behind rather than an empty file
        full of unflushed buffers. Which of the two appears is the write-mode
        setting, read once here and then frozen until logging stops."""
        if self._logfile is not None or self._csvfile is not None:
            self._stop_logging()
            return

        mode = self.log_mode.currentText()
        want_log = mode in ("Full log", "Both")
        want_csv = mode in ("CSV only", "Both")
        stem = time.strftime("gpsdo_%Y-%m-%d_%H-%M-%S")
        base = os.path.join(os.path.dirname(os.path.abspath(__file__)), stem)
        self._log_redacting = self.log_redact.isChecked()

        opened = []
        if want_log:
            try:
                self._logfile = open(base + ".log", "w", encoding="utf-8",
                                     errors="replace", buffering=1)
            except OSError as e:
                self._logfile = None
                self.log_lbl.setText(f"cannot open log: {e}")
                return
            self._log_path = base + ".log"
            self._log_lines = 0
            # The file states its own provenance. Someone opening it a year from
            # now, or receiving it second-hand, should not have to infer from the
            # absence of coordinates whether they were removed or never present.
            try:
                self._logfile.write(
                    "# gpsdo_tuner %s — capture started %s\n" % (
                        TOOL_VERSION, time.strftime("%Y-%m-%d %H:%M:%S")))
                self._logfile.write(
                    "# GPS position: %s\n#\n" % (
                        "REDACTED at capture (Lat/Lon/Alt replaced; Sat/HDOP kept)"
                        if self._log_redacting else "present, not redacted"))
            except OSError:
                pass
            opened.append(stem + ".log")

        if want_csv:
            try:
                self._csvfile = open(base + ".csv", "w", encoding="utf-8",
                                     errors="replace", buffering=1)
            except OSError as e:
                self._csvfile = None
                if self._logfile is not None:
                    self._stop_logging()
                self.log_lbl.setText(f"cannot open csv: {e}")
                return
            self._csv_path = base + ".csv"
            self._csv_rows = 0
            self._csv = CsvRowBuilder()
            # Two comment lines and then the header. Comment lines start with #
            # so pandas, numpy and gnuplot all skip them with their default
            # settings, and the provenance travels with the data rather than in
            # a covering note that gets lost.
            try:
                self._csvfile.write(
                    "# gpsdo_tuner %s — capture started %s\n" % (
                        TOOL_VERSION, time.strftime("%Y-%m-%d %H:%M:%S")))
                self._csvfile.write(
                    "# one row per second; empty cell = field absent from that "
                    "second's telemetry; no position columns exist\n")
                self._csvfile.write(",".join(CSV_COLUMNS) + "\n")
            except OSError:
                pass
            opened.append(stem + ".csv")

        self.log_redact.setEnabled(False)          # fixed for the life of the file
        self.log_mode.setEnabled(False)
        self.log_btn.setText("Stop logging")
        tag = ("  [position redacted]" if self._log_redacting or want_csv else "")
        self.log_lbl.setText("logging to " + " + ".join(opened) + tag)
        self.monitor.append("*** logging started: " + ", ".join(
            os.path.join(os.path.dirname(base), n) for n in opened) + tag)

    def _stop_logging(self):
        if self._logfile is None and self._csvfile is None:
            return
        saved = []
        if self._logfile is not None:
            try:
                self._logfile.close()
            except OSError:
                pass
            saved.append(f"{os.path.basename(self._log_path)} "
                         f"({self._log_lines} lines)")
            self._logfile = None
        if self._csvfile is not None:
            # The row in hand belongs to the last second received and would
            # otherwise be dropped, because a row is only closed by the arrival
            # of the next one.
            try:
                r = self._csv.flush()
                if r is not None:
                    self._csvfile.write(",".join(r) + "\n")
                    self._csv_rows += 1
                self._csvfile.close()
            except OSError:
                pass
            saved.append(f"{os.path.basename(self._csv_path)} "
                         f"({self._csv_rows} rows)")
            self._csvfile = None
        self.log_redact.setEnabled(True)
        self.log_mode.setEnabled(True)
        self.log_btn.setText("Start logging")
        tag = "  [position redacted]" if self._log_redacting else ""
        self.log_lbl.setText("saved " + " + ".join(saved) + tag)
        self.monitor.append("*** logging stopped: " + ", ".join(saved) + tag)

    def clear_plots(self):
        """Drop every buffered sample and restart the time axis at zero.

        The Raw monitor has always had a Clear; the plots did not, so the only
        way to get a clean trace after a false start was to restart the script
        and lose the connection with it. Buffers, curves and the time origin all
        go together — resetting t0 as well keeps the axis starting from 0 rather
        than resuming at whatever the session clock had reached."""
        for d in self.data.values():
            d.clear()
        self.tbuf.clear()
        self.t0 = time.time()
        for curve in (self.curve_phase, self.curve_vph, self.curve_freq):
            curve.setData([], [])
        if hasattr(self, "follow_chk"):
            self.follow_chk.setChecked(True)
        self._update_span_hint()

    def show_about(self):
        """Replay the boot animation on demand. Purely for the pleasure of it."""
        self._about = SplashScreen(lambda: None)
        self._about.show()
        self._about.raise_()
        self._about.activateWindow()

    def _on_span_changed(self, _label):
        """Changing the span is an explicit request to see that window live."""
        if hasattr(self, "follow_chk"):
            self.follow_chk.setChecked(True)
        self.refresh_plots()

    def _on_follow_toggled(self, on):
        if on:
            self.refresh_plots()          # snap back to the live window
        else:
            for plot in (self.plot_phase, self.plot_vph, self.plot_freq):
                plot.enableAutoRange(axis="x", enable=False)
        self._update_span_hint()

    def _on_manual_range(self, *_):
        """Mouse-driven pan or zoom: hand the axis over to the operator."""
        if hasattr(self, "follow_chk") and self.follow_chk.isChecked():
            self.follow_chk.blockSignals(True)
            self.follow_chk.setChecked(False)
            self.follow_chk.blockSignals(False)
            for plot in (self.plot_phase, self.plot_vph, self.plot_freq):
                plot.enableAutoRange(axis="x", enable=False)
        self._update_span_hint()

    def _update_span_hint(self):
        if not hasattr(self, "span_hint"):
            return
        held = len(self.tbuf)
        if hasattr(self, "follow_chk") and not self.follow_chk.isChecked():
            self.span_hint.setText(
                f"paused — {held} s held, drag/zoom to explore, tick Follow to resume")
        else:
            self.span_hint.setText(f"{held} s held")

    def _plot_span(self):
        """Seconds of history the plots should show, 0 for everything held."""
        label = self.span_combo.currentText() if hasattr(self, "span_combo") \
                else PLOT_SPAN_DEFAULT
        for name, secs in PLOT_SPANS:
            if name == label:
                return secs
        return 300

    def _push(self, name, value):
        """Append one sample to a series, keeping it aligned to the time axis.

        Every series must end up exactly as long as tbuf, or the pairing in
        series() is off by however many samples the two have diverged. A field
        that only starts appearing partway through a session — level and zc when
        the operator switches to algorithm 12, say — is padded with NaN back to
        the tick where it started, so the curve begins where the data does
        instead of being dragged back to t0. The curves are drawn with
        connect="finite", so a NaN is a gap rather than a line to nowhere.
        """
        # Samples GIVEN, not held: len() stops at MAXPTS, so a week into a
        # session it made every new sample look like one already held and the
        # plots froze while the axis ran on (build 72). See RingBuffer.
        target = self.tbuf.total
        if target == 0:
            return                       # nothing yet to hang a sample on
        buf = self.data[name]
        n = buf.total
        if n >= target:
            return                       # already have this tick; keep the first
        if n < target - 1:
            buf.pad(target - 1 - n, float("nan"))
        buf.append(value)

    def refresh_plots(self):
        if not self.tbuf:
            return
        now = self.tbuf[-1]
        span = self._plot_span()

        # Trim to the visible span and pin the X axis to it, so the trace scrolls
        # leftwards at a constant scale instead of the axis stretching to cover
        # the whole buffer. Sending every held point and letting the view
        # auto-range is what made an hour of acquisition collapse into an
        # unreadable band with no apparent motion.
        following = (not hasattr(self, "follow_chk")) or self.follow_chk.isChecked()

        # While paused the whole buffer is drawn, so panning and zooming reach
        # every sample held rather than stopping at the edge of the live window.
        if span > 0 and following:
            # Binary search, not a scan. The linear count was fine over 30 h and
            # is 604 800 comparisons a second over a week, for a number that
            # changes by one each time.
            keep = max(self.tbuf.count_since(now - span), 2)
        else:
            keep = len(self.tbuf)

        # Decimate for display. Paused on a full buffer this would otherwise push
        # 604 800 points per curve into the view once a second, which pyqtgraph
        # will draw but not quickly. No plot pane is more than a couple of
        # thousand pixels wide, so beyond that the extra points cost time and show
        # nothing; stepping through the data keeps panning responsive.
        MAX_DRAW = 4000
        t = None
        def series(name):
            nonlocal t
            buf = self.data[name]
            n = min(len(buf), len(self.tbuf), keep)
            if t is None or len(t) != n:
                t = self.tbuf.tail(n)
            xs, ys = t, buf.tail(n)
            if n > MAX_DRAW:
                step = (n // MAX_DRAW) + 1
                xs, ys = xs[::step], ys[::step]
            return xs, ys

        top = getattr(self, "_series_top", "dph")
        mid = getattr(self, "_series_mid", "Vphase")
        tx, a = series(top);         self.curve_phase.setData(tx, a)
        tx, b = series(mid);         self.curve_vph.setData(tx, b)
        tx, fe = series("freq_err"); self.curve_freq.setData(tx, fe)

        # The overlay, drawn against the second it actually describes. The shift
        # is applied to the INDICES before decimation, not by subtracting a
        # second from the x values: the telemetry tick is one second by
        # construction but the timestamps are wall clock, so pairing sample i+1
        # of the estimate with sample i of the axis is exact where arithmetic on
        # the clock would only be close. See PLOT_OVERLAY for the measurement
        # that fixes the shift at one.
        ov = getattr(self, "_series_over", None)
        if ov is not None and hasattr(self, "curve_over"):
            field, _name, _col, lag = ov
            buf = self.data[field]
            n = min(len(buf), len(self.tbuf), keep)
            if n > lag + 1:
                xs = self.tbuf.tail(n)[:n - lag]      # the older timestamps
                ys = buf.tail(n)[lag:]                # ...paired with the later estimates
                if len(xs) > MAX_DRAW:
                    step = (len(xs) // MAX_DRAW) + 1
                    xs, ys = xs[::step], ys[::step]
                self.curve_over.setData(xs, ys)
            else:
                self.curve_over.setData([], [])

        # Left edge is clamped to the oldest sample we actually hold, so a fresh
        # session grows from t0 to the full width and only then starts sliding.
        # Pinning it to now-span from the start would put the axis into negative
        # time and squeeze the first minutes into the right-hand edge.
        if following:
            oldest = self.tbuf[0]
            left = max(oldest, now - span) if span > 0 else oldest
            for plot in (self.plot_phase, self.plot_vph, self.plot_freq):
                if span > 0:
                    plot.setXRange(left, max(now, left + 1.0), padding=0)
                else:
                    plot.enableAutoRange(axis="x")
        self._update_span_hint()

    def closeEvent(self, ev):
        self._stop_logging()
        if self.worker.isRunning():
            self.worker.stop()
            self.worker.wait(1000)
        ev.accept()


class SplashScreen(QWidget):
    """Five-second animated splash mirroring the firmware's TFT boot screen:
    two phase-shifted sine waves (blue and amber) that drift into agreement and
    merge into a single green trace — GPS and OCXO pulling into phase lock.

    Timeline over ~5 s: fade the waves up, converge them, then hold the merged
    green wave briefly before closing. Purely cosmetic."""

    # Colours chosen to match the TFT splash constants (RGB565 0x3D7F / 0xFD80).
    COL_BG    = QColor(12, 14, 20)
    COL_UPPER = QColor(60, 172, 255)    # blue  — the GPS reference
    COL_LOWER = QColor(255, 176, 0)     # amber — the free-running OCXO
    COL_MERGE = QColor(64, 224, 128)    # green — locked
    COL_TEXT  = QColor(220, 226, 235)
    COL_DIM   = QColor(120, 132, 150)

    DURATION_MS = 5000
    FRAME_MS    = 25
    CYCLES      = 5.0        # sine cycles across the width
    PHASE0      = 2.5        # initial phase offset [rad]

    def __init__(self, on_done):
        super().__init__(None, Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint)
        self._on_done = on_done
        self.resize(560, 320)
        self._t = 0.0                     # 0..1 progress
        self._timer = QTimer(self)
        self._timer.timeout.connect(self._tick)
        self._timer.start(self.FRAME_MS)
        # centre on the primary screen
        scr = QApplication.primaryScreen()
        if scr:
            geo = scr.availableGeometry()
            self.move(geo.center().x() - self.width() // 2,
                      geo.center().y() - self.height() // 2)

    def _tick(self):
        self._t += self.FRAME_MS / self.DURATION_MS
        if self._t >= 1.0:
            self._timer.stop()
            self.close()
            self._on_done()
            return
        self.update()

    def mousePressEvent(self, ev):
        """Let an impatient user skip the animation."""
        self._timer.stop()
        self.close()
        self._on_done()

    def paintEvent(self, ev):
        p = QPainter(self)
        p.setRenderHint(QPainter.Antialiasing, True)
        w, h = self.width(), self.height()
        p.fillRect(0, 0, w, h, self.COL_BG)

        t = max(0.0, min(1.0, self._t))
        # Stage weights: fade in (0..0.30), converge (0.30..0.80), hold (0.80..1)
        fade    = min(1.0, t / 0.30)
        if t <= 0.30:
            conv = 0.0
        else:
            conv = min(1.0, (t - 0.30) / 0.50)
        merged  = conv >= 0.999

        # Wave geometry: the two traces start apart and close on the midpoint.
        yc      = int(h * 0.56)
        amp     = h * 0.085
        gap_top = h * 0.10
        gap_bot = h * 0.16
        meet    = (gap_bot - gap_top) / 2.0
        off_top = -gap_top * (1.0 - conv) + meet * conv
        off_bot = +gap_bot * (1.0 - conv) + meet * conv
        # Phase converges alongside position, so they truly coincide at the end.
        ph_top  = self.PHASE0 * (1.0 - conv)

        def wave_points(y_off, phase):
            pts = []
            for x in range(0, w + 1, 3):
                y = yc + y_off + amp * math.sin(x / w * 2.0 * math.pi
                                                * self.CYCLES + phase)
                pts.append((x, y))
            return pts

        def draw_wave(pts, colour, alpha, width_px):
            c = QColor(colour)
            c.setAlphaF(max(0.0, min(1.0, alpha)))
            pen = QPen(c, width_px)
            pen.setCapStyle(Qt.RoundCap)
            p.setPen(pen)
            for i in range(1, len(pts)):
                p.drawLine(int(pts[i-1][0]), int(pts[i-1][1]),
                           int(pts[i][0]),   int(pts[i][1]))

        if merged:
            # Single thicker green trace once the two have coincided.
            draw_wave(wave_points(meet, 0.0), self.COL_MERGE, 1.0, 3.0)
        else:
            # As they converge, blend each toward green so the merge looks earned
            # rather than abrupt.
            def blend(a, b, f):
                return QColor(int(a.red()   + (b.red()   - a.red())   * f),
                              int(a.green() + (b.green() - a.green()) * f),
                              int(a.blue()  + (b.blue()  - a.blue())  * f))
            f = conv ** 2
            draw_wave(wave_points(off_top, ph_top),
                      blend(self.COL_UPPER, self.COL_MERGE, f), fade, 2.0)
            draw_wave(wave_points(off_bot, 0.0),
                      blend(self.COL_LOWER, self.COL_MERGE, f), fade, 2.0)

        # ---- text ----------------------------------------------------------
        title = QFont(); title.setPointSize(19); title.setBold(True)
        p.setFont(title)
        p.setPen(self.COL_TEXT)
        p.drawText(0, int(h * 0.16), w, 34, Qt.AlignHCenter, "GPSDO Tuner")

        sub = QFont(); sub.setPointSize(10)
        p.setFont(sub)
        p.setPen(self.COL_DIM)
        p.drawText(0, int(h * 0.16) + 34, w, 22, Qt.AlignHCenter,
                   f"v{TOOL_VERSION}  —  GPS Disciplined OCXO tuning console")

        # About replays this splash, so it is the only place a user is shown
        # who the loops come from. Three lines, small, under the subtitle.
        cred = QFont(); cred.setPointSize(8)
        p.setFont(cred)
        p.drawText(0, int(h * 0.16) + 58, w, 18, Qt.AlignHCenter,
                   "firmware J. M. Niewiński (jmnlabs) · after André Balsa v0.06c")
        p.drawText(0, int(h * 0.16) + 74, w, 18, Qt.AlignHCenter,
                   "algo 11 Lars Walenius · algo 12 Alan Cashin (MIS42N) · logger lucido")
        p.drawText(0, int(h * 0.16) + 90, w, 18, Qt.AlignHCenter,
                   "measurements & testing Dan Wiering — invaluable help, patience and persistence")
        p.setFont(sub)

        # status line fades in with the merge, echoing the firmware's metaphor
        if conv > 0.55:
            lock = QFont(); lock.setPointSize(10); lock.setBold(True)
            p.setFont(lock)
            c = QColor(self.COL_MERGE)
            c.setAlphaF(min(1.0, (conv - 0.55) / 0.45))
            p.setPen(c)
            p.drawText(0, int(h * 0.84), w, 22, Qt.AlignHCenter,
                       "PHASE LOCKED" if merged else "acquiring…")
        p.end()


def _minimise_spawned_console():
    """Double-clicking a .py file on Windows spawns a console window that then
    sits behind the GUI doing nothing. Send it to the taskbar — minimised rather
    than hidden, so a traceback is still reachable if something goes wrong.

    Only a console this process owns is touched. If the tuner was started from a
    terminal the operator already had open, that window is theirs and minimising
    it would be rude; GetConsoleProcessList reporting exactly one attached
    process is what distinguishes the two cases. Cosmetic throughout, so every
    failure path is silent — this must never stop the tuner from starting."""
    if os.name != "nt":
        return
    try:
        import ctypes
        from ctypes import wintypes
        k32 = ctypes.windll.kernel32
        hwnd = k32.GetConsoleWindow()
        if not hwnd:
            return                      # no console at all (e.g. run as .pyw)
        buf = (wintypes.DWORD * 8)()
        if k32.GetConsoleProcessList(buf, 8) != 1:
            return                      # shared terminal — leave it alone
        ctypes.windll.user32.ShowWindow(hwnd, 6)   # SW_MINIMIZE
    except Exception:
        pass


def main():
    app = QApplication(sys.argv)
    _minimise_spawned_console()

    # Light or dark, as chosen last time (build 72) - before the window, whose
    # colours are taken as it is built.
    theme = ThemeKeeper(app)
    try:
        theme.apply(str(tuner_settings().value("theme", "Auto")))
    except Exception:
        theme.apply("Auto")

    # The main window goes up first and maximised, with the splash laid over it,
    # so the animation plays against the console it is introducing rather than
    # against the desktop — and there is no jarring resize when it clears.
    win = GpsdoTuner(theme)
    win.showMaximized()
    set_dark_title_bar(win, theme.dark)

    def splash_done():
        win.raise_()
        win.activateWindow()

    splash = SplashScreen(splash_done)
    splash.show()
    splash.raise_()
    splash.activateWindow()

    sys.exit(app.exec())


if __name__ == "__main__":
    main()
