# GPSDO v1.10 — The Complete Manual (from zero to locked)

**English** | [Polski](MANUAL_PL.md) | [Español](MANUAL_ES.md)

📄 PDF: [English](MANUAL_EN.pdf) · [Polski](MANUAL_PL.pdf) · [Español](MANUAL_ES.pdf)

📖 [Project home](../README.md) · [README](README_EN.md) · [Changelog](CHANGELOG_EN.md) · [Tuner](README_TUNER_EN.md)

**Firmware:** GPSDO v1.10.79rt by jmnlabs (after André Balsa's original GPSDO,
Lars Walenius' PI loop, Alan Cashin's multi-level accumulator, and the author's
own Kalman filter) **Board:** WeAct
BlackPill STM32F411CE · **OCXO:** 10 MHz (e.g. Vectron C4550) **GPS:** u-blox
receiver on Serial1 (LEA-M8T / NEO-M8T / ZED-F9T or NEO-6M/7M)


**Author:** Jarosław Marek Niewiński (jmnlabs)
**Assistants:** Claude Opus 5 (Anthropic) · GLM-5.3 Max (Z.ai) · Qwen3.8-Max —
the Polish and Spanish translations of this manual were drafted by GLM-5.3 Max
and revised by Claude

This manual assumes **nothing**. If you have never built firmware, never flashed
a microcontroller, and never used a serial terminal, start at Part 1 and do
exactly what it says, in order. Every step tells you what to type and what you
should see. Nothing important is left as an exercise.

> **The 60-second summary:** install Arduino IDE with the STM32 core (not
> 3.0.0), open the sketch, pick your display in `gpsdo_config.h`, compile
> with *Newlib Nano + Float Printf/Scanf*, flash with ST-Link or DFU. **Never do a
> full-chip erase** — your settings and calibration live in flash sector 7
> and only a full-chip erase can destroy them. Then, over serial at 115200
> baud: run `CT`, wait, run `LC`, wait, run `LA 12`, run `SAW 1`, run `ES`.
> Watch the phase stay near zero. Done.

---

## Table of contents

- [Part 1 — Building the firmware](#part-1--building-the-firmware)
- [Part 2 — Flashing, and the sector 7 rule](#part-2--flashing-and-the-sector-7-rule)
- [Part 3 — First start: calibration, algorithm, save](#part-3--first-start-calibration-algorithm-save)
- [Part 4 — The fourteen algorithms (0–13) and their parameters](#part-4--the-fourteen-algorithms-013-and-their-parameters)
- [Part 5 — Displays: what every field means](#part-5--displays-what-every-field-means)
- [Part 6 — Serial telemetry (the 6-line report)](#part-6--serial-telemetry-the-6-line-report)
- [Part 7 — Command reference (every command)](#part-7--command-reference-every-command)
- [Part 8 — The PC tuner](#part-8--the-pc-tuner)
- [Part 9 — Settings, the flash ring, and wear](#part-9--settings-the-flash-ring-and-wear)
- [Part 10 — Troubleshooting](#part-10--troubleshooting)
- [Appendix A — How a GPSDO works, in plain words](#appendix-a--how-a-gpsdo-works-in-plain-words)
- [Appendix B — PID for the reluctant](#appendix-b--pid-for-the-reluctant)
- [Appendix C — Glossary](#appendix-c--glossary)
- [Appendix D — The Kalman filter in plain words](#appendix-d--the-kalman-filter-in-plain-words)
- [Appendix E — Cheat sheet: commands, messages, LEDs](#appendix-e--cheat-sheet-commands-messages-leds)
- [Appendix F — Cheat sheet: BlackPill pins](#appendix-f--cheat-sheet-blackpill-pins)

---

## Part 1 — Building the firmware

### 1.1 What you must install

1. **Arduino IDE** (1.8.x or 2.x — both work).
2. **The STM32duino core, version 2.2.0 through 2.12.0.** Boards Manager →
   search "stm32" → **STM32 MCU based boards by STMicroelectronics**. Install
   2.12.0 (the last supported).

> **WARNING — core 3.0.0 does not work.** It was released in July 2026 and
> breaks this project three ways: `ltoa()` no longer exists (compile error),
> `HardwareSerial Serial2(PA3, PA2)` no longer compiles, and TFT_eSPI stops
> driving the panel (permanent white screen). Stay on 2.12.0 or older until
> this project announces otherwise.

3. **Libraries** (Library Manager, install by exact name):

   | Library | Why |
   |---|---|
   | STM32duino FreeRTOS | the operating system |
   | TinyGPS++ | GPS sentence parsing |
   | U8g2 | OLED displays (only if you enable one) |
   | Adafruit AHTX0 | AHT10/AHT20 temperature/humidity sensor |
   | Adafruit BMP280 | BMP280 pressure/temperature sensor |
   | Adafruit INA219 | supply voltage/current monitor |
   | hd44780 | 20x4 character LCD (only if you enable it) |
   | TFT_eSPI | SPI TFT display |

4. Nothing else. There is no EEPROM library — settings live in on-chip flash
   (Part 2).

### 1.2 Open the sketch

Unzip the project. Open `GPSDO_FreeRTOS/GPSDO_FreeRTOS.ino` in Arduino IDE. The
folder must keep its name — Arduino requires the folder name to match the `.ino`
file.

### 1.3 Pick your hardware in `gpsdo_config.h`

This one file decides what gets compiled. Lines that are active start with
`#define`; lines that are off start with `//`. Uncomment exactly what your board
has, comment out what it does not. The shipped configuration is a fully
populated board (big TFT + all sensors); change it to match reality.

**Display — pick exactly one main display:**

| Flag | Hardware |
|---|---|
| `GPSDO_TFT_ILI9488` | 320x480 SPI TFT (shipped default, used in landscape 480x320) |
| `GPSDO_TFT_ST7789` | 240x320 SPI TFT |
| `GPSDO_TFT_ILI9341` | 240x320 SPI TFT |
| `GPSDO_OLED_SH1106` / `_SSD1306` / `_SSD1309` | 128x64 I2C OLED (one only) |
| `GPSDO_LCD_20x4` | HD44780 20x4 via PCF8574 I2C backpack |
| `GPSDO_TM1637` / `GPSDO_TM1637_6` | 4-digit / 6-digit LED clock (mutually exclusive, and not together with the LCD) |
| `GPSDO_HT16K33` | 4-digit I2C LED clock (shipped default ON; independent of the main display) |

**Sensors and extras (all shipped ON — comment out what you don't have):**

| Flag | Hardware |
|---|---|
| `GPSDO_AHT10` | AHT10/AHT20 on I2C |
| `GPSDO_BMP280_I2C` | BMP280 on I2C |
| `GPSDO_INA219` | INA219 on I2C |
| `GPSDO_LM75` | LM75-family thermometer on I2C — LM75A/B, PCT2075, TMP75/175, TMP1075 — at `GPSDO_LM75_ADDR` (0x48); no library needed. Its temperature follows `CPU:` on the `RH` report's sensor line (build 68). Another chip at 0x48 can pass for one (an ADS1x15, a PCF8591): move the address or leave this out |
| `GPSDO_VCC` / `GPSDO_VDD` | measure the 5 V rail / 3.3 V rail |
| `GPSDO_UBX_CONFIG` | configure the u-blox receiver with UBX (binary protocol) messages at boot |
| `GPSDO_FAKE_UBLOX` | Chinese u-blox **clone**: baud-rate probe only, no UBX configuration at all (see Part 3.2) |
| `GPSDO_GPS_TIMING` | timing-receiver support (LEA-6T/M8T/NEO-M8T/ZED-F9T): survey-in, qErr |
| `GPSDO_PICDIV` | picDIV divider arming output on PB3 |
| `GPSDO_LTIC` | **the phase detector hardware** (ramp TIC on PA1) — required for algorithms 10–13. Turn it on ONLY if the detector is physically fitted: without it PA1 floats and the loop disciplines the OCXO against ADC noise |
| `GPSDO_LTIC_ACTIVE_RESET` | discharge the detector's capacitor through PA1 right after each read (shipped ON; keep it on with either detector — the classic RC Kaashoek one and the current-source variant — see Part 3.3) |
| `GPSDO_PWM_DITHER` | 24-bit control voltage from a dithered 13-bit PWM (leave ON — this is the good DAC) |
| `GPSDO_DAC_EXT` | external AD5680 DAC, 18-bit, bit-banged SPI on PB4/PB0/PB2 — can be compiled together with `GPSDO_PWM_DITHER`; the `DAC` command picks the live path at runtime. Silently disables `GPSDO_TM1637`/`GPSDO_TM1637_6` and `GPSDO_GEN_2kHz_PB5` (PB4 is the DAC chip-select) |
| `GPSDO_SPAN_SENSE` | the EFC span jumper's second pole on **PB14** (shipped ON): one `CT` calibration per span position, switched when the jumper moves — see `SPAN` in Part 7. A board without the wire reads FULL on the internal pull-up and keeps its one calibration. Turn it off only if PB14 is wired to something else on your board |
| `GPSDO_GEN_2kHz_PB5` | 2 kHz test square wave on PB5 |
| `GPSDO_BLUETOOTH` | HC-06 Bluetooth module on PA2/PA3 |
| `GPSDO_BLUETOOTH_PARALLEL` | USB **and** Bluetooth at the same time (shipped ON) |

The file refuses to compile (on purpose) if you pick two displays of the same
kind or two things that claim the same pins. Read the `#error` message — it
names the conflict.

**Leave `GPSDO_LTIC` and `GPSDO_PWM_DITHER` on** unless you truly don't have the
detector hardware: without LTIC you lose algorithms 10–13, which are the whole
point of v1.10.

Which BlackPill pin each part takes, and which pins are still free, is in
Appendix F.

### 1.4 Configure TFT_eSPI (TFT users only)

TFT_eSPI is configured **inside the library**, not in the sketch. Find
`Arduino/libraries/TFT_eSPI/User_Setup.h` and make it contain the block for your
panel:

**240x320 (ST7789 or ILI9341):**
```c
#define ST7789_DRIVER          // or ILI9341_DRIVER
#define TFT_WIDTH  240
#define TFT_HEIGHT 320
#define TFT_MISO PA6      // required on STM32 even if the display has no MISO pin
#define TFT_MOSI PA7
#define TFT_SCLK PA5
#define TFT_CS   PB13
#define TFT_DC   PB12
#define TFT_RST  PB15
#define TFT_RGB_ORDER TFT_BGR
#define TFT_INVERSION_OFF       // fixes inverted colours on some ST7789 modules
#define LOAD_GLCD               // font 1 — frequency readout + splash
#define LOAD_FONT2              // font 2 — header + data grid
#define LOAD_FONT4              // font 4 — status bar, busy messages
#define SPI_FREQUENCY 40000000  // 40 MHz works; drop to 27 MHz for long wires
```

**320x480 (ILI9488 / ILI9486):**
```c
#define ILI9488_DRIVER          // works for both ILI9488 and ILI9486
#define TFT_WIDTH  320
#define TFT_HEIGHT 480
// same TFT_MISO/MOSI/SCLK/CS/DC/RST/RGB_ORDER lines as above
#define LOAD_GLCD               // font 1 — splash credits
#define LOAD_FONT4              // font 4 — splash subtitle path
#define LOAD_GFXFF              // REQUIRED on this panel — free fonts
#define SPI_FREQUENCY 40000000  // don't skimp: this panel pushes 2.4x the pixels
```

Wire the panel: SCK→PA5, SDI→PA7, RES→PB15, D/C→PB12, CS→PB13. `TFT_MISO PA6`
must be defined even if nothing is connected to it.

### 1.5 `build_opt.h` — leave it alone

The file contains three compiler flags and needs no action from you:

```
-DSERIAL_RX_BUFFER_SIZE=256 -DSERIAL_TX_BUFFER_SIZE=512
-DCDC_TRANSMIT_QUEUE_BUFFER_PACKET_NUMBER=16
```

The first line enlarges the serial buffers so GPS sentences are not dropped. The
second grows the USB-CDC transmit queue from 128 bytes to 1 KB so the 1 Hz
telemetry report (about 400 characters) always fits — without it, a host that
connects but doesn't read could stall the report for seconds. The file is picked
up automatically by the STM32 core. Do not delete it.

### 1.6 The Tools menu — board and runtime library

In Arduino IDE: **Tools** →

- **Board:** "Generic STM32F4 series" → **BlackPill F411CE**.
- **C Runtime Library:** **Newlib Nano + Float Printf/Scanf**. This one is
  mandatory. Without it the firmware compiles and runs, and its report looks
  right — it builds its own numbers — but `LB`, `CS`, `KR`/`KQ`, the Kalman
  report and a few other replies print blanks, `?` or garbage where their
  numbers belong. Since build 79 the board says so at boot:
  `WARNING: built without float printf - …`.

### 1.7 Turn on USB CDC (so the board gives you a serial console over USB)

**CDC is what makes `Serial` a virtual COM port on the USB cable.** The boot
banner, the command line, and the 1 Hz status report all travel through it.
Without CDC the board still runs — the display works, the loop disciplines the
oscillator — but over USB it looks completely dead: no banner, no prompt,
nothing.

1. **Tools → USB support (or "USB support (if available)") → "CDC (generic
   Serial supersedes U(S)ART)".** The exact entry name differs slightly between
   core versions; pick the one that mentions **CDC** and **generic Serial**.
2. Recompile and re-flash. Changing this setting changes the firmware — it is
   not a runtime switch.
3. After flashing, **press the board's RESET button** once. The chip
   re-enumerates from the DFU/upload USB device to the CDC serial device;
   without the reset some hosts keep talking to the old, now-gone device.
4. A new COM port appears (Windows: "STM32 Virtual COM Port", **VID 0483, PID
   5740**). If Windows shows it as "Unknown device" or "device descriptor
   request failed", install the driver once with [Zadig](https://zadig.akeo.ie)
   — see also Part 2.5.
5. Open the port at 115200. The firmware **waits up to 3 seconds** after reset
   for the host to open the port before printing the banner — so a slow driver
   does not swallow the first lines. If you open the terminal and see nothing,
   press RESET again with the terminal already open.

Three more things worth knowing:

- DFU (upload) mode and CDC (run) mode are **different USB devices** to Windows.
  The first few upload cycles may each trigger a driver installation round —
  that is normal, it settles.
- With `GPSDO_BLUETOOTH_PARALLEL` compiled in (the shipped default), everything
  USB shows is mirrored to the Bluetooth UART at **57600** — a ready-made
  fallback console if USB ever fights you. The 1 Hz report goes to each port on
  its own (build 68), so a USB host that is connected but not reading costs at
  most that report's USB copy — never the Bluetooth one — and never stalls the
  board.
- An **HC-06 leaves the factory at 9600**, so set it to 57600 once, or the phone
  shows garbage. With the module unpaired (LED blinking), wire it to a 3.3 V
  USB-serial adapter (TX to RX, RX to TX, GND, VCC as on the board), open a
  terminal at 9600 and send `AT` (it answers `OK`), then `AT+BAUD7` (`OK57600`);
  the module keeps it. The original HC-06 firmware wants each command with no
  line ending and in one go, not typed key by key; newer ones want CR+LF. If
  `AT` gets no answer, try the other line ending, then 38400 and 115200. An
  HC-05 takes `AT+UART=57600,0,0` instead, in its command mode (KEY held at
  power-up, terminal at 38400, CR+LF). The phone has no baud rate to set,
  because Bluetooth carries none: any Bluetooth serial terminal will do,
  PIN 1234 (on some modules 0000). Keep the firmware at 57600: its timing on
  that port — the 1 Hz report's slot, the quiet window before each PPS edge — is
  worked out for that speed.

### 1.8 Compile and check the size

Sketch → Verify/Compile. When it finishes, read the line
`Sketch uses NNNNNN bytes`.

> **NNNNNN must stay below 393216.** That is 384 KB — everything from there
> up belongs to the settings ring in sector 7 (Part 2). Ignore the
> percentage the IDE prints: it is calculated against the full 512 KB chip,
> so a build that "fits" by percentage can still overrun into sector 7.
> v1.10 builds about 338 KB (build 73 compiled on 22.11: 346 224 bytes; the last
> build of v1.08 was 303 364) — some 46 KB of headroom, just don't ignore a
> sudden jump. The banner's own figure (3.1) is a few hundred bytes higher —
> 346 712 for that compile — because the board counts the whole programmed
> region, from its vector table to the end of the data initialisers, while the
> IDE adds up a list of sections. Against the limit, go by the larger of the
> two.

> **Which binary is actually running?** The banner prints the compile time —
> and that time belongs to the **sketch**, not to the firmware. The Arduino
> builder does not recompile a translation unit whose sources have not changed,
> so editing `gpsdo_algorithms.cpp` and uploading leaves the sketch's object
> file untouched with an older date inside it. The banner also prints an
> `image CRC32`, computed at boot from the flash itself: it cannot come out of a
> build cache, it changes if any byte of any translation unit changed, and two
> boards flashed from the same file print the same number (the `.bin` and the
> `.hex` of one build differ in a few bytes of padding — see 2.6). When a log
> and a memory disagree, that is the one to trust. `V` prints it again at any
> time.
>
> If you want the timestamp to be right as well, run
> `python3 tools/bumpbuild.py GPSDO_FreeRTOS` before compiling — it touches
> `gpsdo_build_id.h`, which the sketch includes for no other reason, and that
> makes the builder recompile the sketch and nothing else. The serial appears
> in the banner as `build N`.

---

## Part 2 — Flashing, and the sector 7 rule

### 2.1 How the 512 KB of flash is divided

| Sectors | Address range | Contents |
|---|---|---|
| 0 – 6 | 0x08000000 – 0x0805FFFF | **Your firmware** (384 KB; build 73 fills about 339 KB of it, into sector 6) |
| **7** | **0x08060000 – 0x0807FFFF** | **the flash ring: settings + calibration + learned data** |

Sector 7 holds everything the device has learned about itself:

- your saved settings (algorithm choice, all loop parameters, timezone),
- the `CT` calibration of the oscillator's tuning sensitivity,
- the `LC` phase-detector calibration,
- the learned drift/damping model and the last operating point.

Rebuilding all of that takes an hour of bench time. Protecting sector 7 is
therefore **the single most important operational rule of this project**.

### 2.2 The golden rule

> **Normal uploads never touch sector 7. Full-chip erase destroys it.**
>
> - Arduino IDE upload, DFU, and the STM32duino bootloader reprogram only
>   the sectors the firmware occupies (0–6 at most). Your settings survive
>   every routine firmware update.
> - "Erase Chip" in ST-LINK Utility / STM32CubeProgrammer, or `erase`
>   without an address range in J-Link, wipes the whole chip **including
>   sector 7**. Never use it on a working, calibrated unit.

If you use ST-Link or J-Link tools to flash manually, erase **only** the
firmware range and then load:

```
> erase 0x08000000 0x0805FFFF
> loadbin firmware.bin 0x08000000

```

If sector 7 ever does get wiped: nothing breaks. On the next boot the firmware
detects a blank ring, formats it, and starts from defaults — you simply re-run
`CT`, `LC`, set your algorithm and timezone, and `ES`. You lose the tuning, not
the device.

**Before the very first flash of a finished unit, make a full backup** (J-Link
example; ST-LINK Utility has the equivalent "save" button):

```
> JLinkExe -device STM32F411CE -if SWD -speed 4000
> savebin backup_full.bin 0x08000000 0x80000
> exit

```

To restore: `loadbin backup_full.bin 0x08000000`.

### 2.3 Flashing method A — ST-Link (simplest)

1. Connect ST-Link V2 to the BlackPill SWD pins (SWDIO, SWCLK, GND, 3V3).
2. Arduino IDE → Tools → **Upload method: "STM32CubeProgrammer (SWD)"**.
3. Press Upload. Done. The programmer only writes what the sketch occupies.

### 2.4 Flashing method B — DFU over USB (no programmer)

> **Which BOOT0 do you have?** Older WeAct BlackPills carry a BOOT0 jumper;
> current boards (v3.1) have only a **BOOT0 push button**. Use the matching
> recipe below.

**Jumper boards:** put the BOOT0 jumper to **1**, press RESET — the board
enumerates as "STM32 BOOTLOADER". After the upload, return the jumper to
**0** and press RESET.

**Button boards (v3.1), the reliable way:** disconnect any external power;
**press and hold BOOT0**, plug the USB cable in **keeping the button
pressed**; after a few seconds release BOOT0 — Windows should raise no
"unrecognised device" alert and STM32CubeProgrammer sees the board. Upload,
then press RESET. (Holding BOOT0 while tapping NRST, as suggested elsewhere
on the internet, usually does *not* work — especially with the board already
mounted on a PCB.)

Windows may ask for a driver the first time — see the note below.

### 2.5 After any flash: the USB note

- After the IDE finishes, **press the board's RESET button** — the USB device
  re-enumerates cleanly from bootloader mode to the firmware's CDC serial.
- The firmware's USB serial is **VID 0483, PID 5740** ("STM32 Virtual COM
  Port"). If Windows refuses to open it, install the driver once with
  [Zadig](https://zadig.akeo.ie).

### 2.6 The flash check at boot

From build 72 the firmware checks, before it starts anything, that the
program in flash is still the one that was uploaded.

- **The first boot after an upload.** The image carries one word reserved
  for this, erased in the uploaded file, so every upload erases it again,
  whatever the tool. The firmware computes the image's CRC and writes it into
  that word: `Flash check: first boot after an upload - CRC32 6BF4FFFE
  recorded`. It is the only write this firmware makes outside sector 7, one
  word per upload.
- **Every boot after that.** It computes the CRC again, with that word read
  as erased, and compares: `Flash check: OK - image CRC32 6BF4FFFE, as
  recorded after the upload`.
- **When the two differ,** the program has changed since its first boot — a
  flash fault, or something that wrote over or erased part of it. Running it
  would be a gamble, so the firmware stops before it drives the DAC or
  anything else, flickers the blue LED, and prints this every 15 s:

```
================================================
FLASH CHECK FAILED - THE FIRMWARE HAS STOPPED
The program in flash is not the one that was uploaded:
  image CRC32 now 1A2B3C4D, recorded after the upload 6BF4FFFE
Upload the firmware again. An upload leaves the settings
in sector 7 as they are.
To start this image anyway, at your own risk: type RUN and Enter.
================================================
```

The tuner shows the same as a warning. Upload the firmware again; typing `RUN`
starts it anyway.

Two limits. An upload that was bad to begin with is recorded as it is on its
first boot: the uploading tool's own verify is what catches that. And once the
word is written, the flash differs from the `.bin` file in those four bytes,
so a programmer told only to *verify* against the file reports one word that
does not match; programming the file again erases it.

The CRC is that of the flash as it was programmed, padding included. Between
the vector table and the program the linker leaves a few bytes (8 in build
72): the `.bin` file carries them as zeros, the `.hex` does not carry them at
all, and a tool programming the `.hex` leaves them erased. So one build reads
one CRC flashed from its `.bin` and another flashed from its `.hex`: 460FD96D
and CF75AFD9 for build 72 as first compiled (11.11, 00:02:56). Both are right,
and either stays the same from boot to boot; compare CRCs between uploads made
from the same kind of file.

---

## Part 3 — First start: calibration, algorithm, save

You need a terminal program (PuTTY, Tera Term, the Arduino IDE serial monitor,
or the tuner from Part 8 — the tuner is the most comfortable).

### 3.1 Connect

1. Connect USB (and/or Bluetooth at 57600 — both work simultaneously in the
   shipped build).
2. Open the port at **115200, 8N1**. Line endings: either CR or LF works.
3. Press **Enter**. You should see a prompt or the 1 Hz report start.
4. Type `H` and Enter. The full command list scrolls by — that is Part 7 of this
   manual, live.

**The boot log, line by line.** The first ten seconds after reset print a fixed
sequence. Here is a typical one from a healthy, already-configured unit (exact
lines depend on your hardware), followed by what every line means:

```
================================================
GPSDO v1.10.77rt compiled 2026-12-01 10:59:23  build 77
image CRC32 6BF4FFFE  (346712 bytes of flash)
FreeRTOS port by J. M. Niewinski  with Claude, GLM-5.3 Max & Qwen3.8-Max AI
https://github.com/jmnlabs/GPSDO_FreeRTOS
Inspired by GPSDO v0.06c by Andre Balsa
https://github.com/AndrewBCN/STM32-GPSDO
Algos 0-2 original design by Andre Balsa
Algos 3-9 by J. M. Niewinski
Algo 10 (LTIC 3-stage) inspired by Dan Wiering's measurements
Algo 11 (LTIC-Lars) after Lars Walenius' PI loop
Algo 12 (multi-level accumulator) after Alan Cashin (MIS42N)
Algo 13 (Kalman filter) by J. M. Niewinski - original to this project
Type H = help  SW = stack diagnostics
================================================
Reset cause: PIN/NRST
Flash check: OK - image CRC32 6BF4FFFE, as recorded after the upload
Flash ring: sector 7 ready
Settings: recalled from flash ring
Live store: LRN + LC applied from flash ring
Initial PWM=44653 algo=12 time_offset_min=120
GPS init: probing baud rate...
GPS detected at 38400
GPS: disabling noisy NMEA at 38400 baud
GPS: 4/4 NMEA sentences disabled
GPS: sending UBX config at 38400 baud
UBX: CFG-NAV5 ACK
GPS: receiver LEA-M8T-0, firmware TIM 1.10 - u-blox M8, a timing receiver
LEA-M8T: receiver at boot: survey valid=1 active=0 dur=1220s acc=4997mm, fix time-only
LEA-M8T: already in Time Mode from an earlier survey (1220s, 4m) - not restarting it
Hardware configured, creating RTOS objects...
Timers started
Starting FreeRTOS scheduler
HW: AHT10/AHT20 sensor    OK  (I2C 0x38)
HW: BMP280 sensor         OK  (I2C 0x77)
HW: INA219 sensor         OK  (I2C 0x40)
HW: LM75 sensor           OK  (I2C 0x48)
HW: LTIC phase input      enabled (PA1) - needs the ramp detector hw
TFT: init start (SPI1 PA5/PA7, CS=PB13 DC=PB12 RST=PB15)
TFT: freq-band sprite (4-bit) created
TFT: header sprite (4-bit) created
TFT: data sprite (1-bit) created
```

After that the 1 Hz report starts (Part 6). What each line tells you:

| Line | Meaning |
|---|---|
| banner (`GPSDO v1.10.73rt` …) | firmware identity — version v1.10, build 73 (`.73rt`); the compile time, the CRC and the size are those of your own compilation. If you see garbage characters instead: wrong baud rate — use 115200 |
| `image CRC32 …` | a checksum of the program in flash, computed at boot: it names the binary that is actually running, even when the compile time above is stale (see 1.8) |
| `Reset cause:` | why the chip restarted. `PIN/NRST` = the reset button, or a programmer resetting the chip after an upload; `POWER-ON/BROWN-OUT PIN/NRST` = power-up. `SOFTWARE` = a reset commanded by firmware (`RB`, end of an upload). `INDEP-WDG`/`WINDOW-WDG` = a watchdog (this firmware runs none — treat as a fault signal). The extra line `-> supply dipped: check the 3V3 rail under load` appears after a brown-out: your 3V3 supply sagged under the OCXO load — fix the power supply, don't ignore it |
| `WARNING: built without float printf - …` | (build 79) the sketch was compiled without Tools → C Runtime Library → **Newlib Nano + Float Printf/Scanf** (1.6): the board runs and its report is right, but `LB`, `CS`, `KR`/`KQ` and the Kalman report print blanks where numbers belong. Set it, compile and upload again |
| `Flash check: OK …` | the program in flash is still the one that was uploaded (build 72). On the first boot after an upload it reads `first boot after an upload - CRC32 … recorded` instead. If the program has changed since — a flash fault, or something wrote over it — the firmware stops right here with `FLASH CHECK FAILED` (2.6) |
| `Flash ring: sector 7 ready` | the settings ring in sector 7 was found valid |
| `Flash ring: sector 7 blank/formatted (defaults)` | virgin or wiped ring — **normal on the very first flash**; the firmware formats it and uses compile-time defaults |
| `Settings: recalled from flash ring` | your saved settings (algorithm, loop params, timezone, flags) were applied |
| `Settings: none stored (compile-time defaults)` | nothing saved yet — expected on a new unit; run through Part 3 and `ES` |
| `Live store: LRN + LC applied from flash ring` | learned data (LC calibration, drift model, last operating point) applied — this line only appears once you have a calibrated unit |
| `Initial PWM=… algo=… time_offset_min=…` | the operating point chosen at boot: final PWM code (live data overrides settings when fresher), the restored algorithm, and your timezone offset in minutes |
| `GPS init: probing baud rate...` / `GPS: NMEA traffic at …` / `GPS detected at …` | the receiver is found and its baud rate detected: it is listened for at 38400, 9600, 19200, 57600 and 115200 in turn (`NMEA traffic`, or `UBX traffic` from one that sends only UBX) and, if nothing is heard, asked at each (`GPS detected at …`). A rate counts only with a whole sentence or UBX frame whose checksum agrees: until build 72 the asking took any byte for an answer, and a receiver talking at another rate gives bytes too. Then it is switched to 38400 (`GPS: now at 38400 baud`); one that refuses stays at its own rate (`GPS: baud switch failed, reverting`) |
| `GPS: no response to baud probe, defaulting to 9600` | **no receiver answered** — check wiring to the GPS module before anything else |
| `GPS: disabling noisy NMEA…` / `GPS: sending UBX config…` / `UBX: CFG-NAV5 ACK` | the NMEA sentences the firmware does not use are turned off and the receiver is set to the stationary dynamic model (CFG-NAV5); `NAK`/`no response` variants are survivable — the receiver just keeps its current configuration |
| `LEA-M8T: accepted CFG-TMODE2` | a timing receiver (LEA-M8T class) was configured into survey-in / Time Mode — appears only with `GPSDO_GPS_TIMING` and a timing receiver |
| `GPS: receiver LEA-M8T-0, firmware TIM 1.10 - u-blox M8, a timing receiver` | what the receiver says it is (`MON-VER`, build 72), asked before the survey-in: model, firmware, generation, and whether it takes a survey-in — which decides whether it is sent one at all, and in which message (4.8). `GPS: no MON-VER answer - the receiver's generation is not known` if it did not say: the survey-in then goes as before. From build 74 the lines about its survey-in and Time Mode start with the name it gives here, less a variant number — `LEA-M8T:`, `ZED-F9T:` — or with its generation where it names no model (`u-blox 6:` on a LEA-6T or a NEO-6), and with `GPS:` if it has not said what it is; up to build 73 they all started `LEA-T:` |
| `LEA-M8T: receiver at boot: …` | what the timing receiver reported before the firmware decided about the survey (build 72): its survey-in status (`valid`, `active`, duration, accuracy) and its fix, or `no survey status` / `no fix status` if it did not answer — until build 74 the fix always read `no fix status`: NAV-STATUS comes with the receiver's next navigation solution, up to a second after it is asked, and the firmware stopped listening at half a second. Never its position |
| `LEA-M8T: already in Time Mode … - not restarting it` | the receiver kept its surveyed position through the reset (`valid=1`, or a `time-only` fix), so no new survey is started. `LEA-M8T: starting survey-in (Time Mode)` in its place means one is needed: after a power loss, or with a receiver that restarted together with the board |
| `NEO-M8N: not a timing receiver - no survey-in is sent to it; navigation mode` | a navigation receiver — its firmware is not a timing one, or a u-blox 6 that refused Time Mode and reports no survey: it is sent no survey-in, and nothing is monitored (build 72) |
| `LEA-M8T: survey-in limits 300 s, 5000 mm` | the limits a new survey-in is started with (build 72): `SVT` and `SVA`, or the build's |
| `GNSS restart: …` | a restart of the receiver (`GR`, build 72), step by step, ending with `done in N s`; the loop holds over meanwhile (`GNSS receiver restart — auto-holdover engaged`) |
| `Hardware configured… / Timers started / Starting FreeRTOS scheduler` | internal bring-up; all three should always appear |
| `HW: <sensor> OK (I2C …)` / `HW: <sensor> not found` | the I2C bus scan: each sensor reports present or not. A "not found" sensor is not fatal — the unit runs without it, that field just stays empty in reports |
| `HW: LTIC phase input enabled (PA1)` | the firmware was BUILT with the phase detector path and PA1 is configured for it — it cannot tell a fitted detector from a floating pin, so this is not a hardware check (algorithms 10–13 depend on the real detector) |
| `TFT: init start (…)` | display bring-up begins. **If nothing follows this line**, the TFT wiring or `User_Setup.h` is wrong (Part 1.4) — that is the "white or dead screen, but the serial console works" case |
| `TFT: … sprite FAILED — direct-draw fallback` | the display works but with slower redraw (out of RAM for the flicker-free sprites) — cosmetic, not fatal |

Lines that appear **later**, while the unit runs, and what they mean:

| Line | Meaning |
|---|---|
| `LTIC: running UNCALIBRATED (run LC)` | algorithm 10 is active but `LC` has never run — the phase numbers are nominal, not measured. Run `LC` |
| `LTIC ACQ: polarity unset — run 'LPOL -1' (or +1)` | algorithm 10 refuses to steer until you set the polarity (it holds safely instead of guessing). Algorithms 11 and 12 used to assume **+1** and steer anyway; they now hold the same way |
| `picDIV: armed (output stopped, waiting for 1PPS sync)` | the divider was armed; a 1–1.2 s gap in its output is expected before it syncs to the next PPS edge |
| `picDIV: no GPS fix or no 1PPS - arming deferred until both are back` | an arm was asked for without a fix, or without a pulse in the last 1.5 s (build 68): the request waits, and is carried out once both are back |
| `GPS 1PPS lost — auto-holdover engaged` / `GPS fix lost — auto-holdover engaged` | the reference went — no pulse for 10 s, or the fix — and the loop froze itself (A.5); `GPS fix recovered — auto-holdover disengaged` follows once the fix is back with 10 s of unbroken pulses. Under `MH` the line ends `manual holdover kept` instead, and the holdover stays yours (build 68). `GNSS integrity fault — auto-holdover engaged` and `GNSS integrity fault gone — auto-holdover disengaged` are the same for a receiver fault chosen with `GI` (build 72, 4.8) |
| `PPS: … not counted since the last report - TIM2 …` | (build 79) seconds the counter could not use, said before the first report after them: how many intervals, their TIM2 counts and their lengths by the MCU clock. One long interval with about 10 000 000 counts for each second of it: pulses missing. Intervals of about 1000 ms with counts far from 10 000 000: the 10 MHz into the counter missing or disturbed (Part 6) |
| `LEA-M8T: … survey … %` / `s) — continuing anyway` | survey-in progress monitor; "continuing anyway" means the survey hit the time limit above the accuracy target — usually a blocked sky view |
| `!!! FreeRTOS …` (configASSERT / STACK OVERFLOW / MALLOC FAILED) | a firmware fault was caught, with file/line or task name — the blue LED blinks rapidly at the same time. Note both down and reset the unit — after a `configASSERT` with the reset button or the power, as the console no longer answers; after the other two `RB` may still work (E.2) |

A virgin unit automatically requests a calibration on the first boot — you may
see the calibration countdown before anything else.

### 3.2 Let the GPS settle

- Give the antenna a clear view of the sky. A window sill works; a geodetic
  antenna on a roof works better.
- With a timing receiver (M8T/F9T...) and `GPSDO_GPS_TIMING` compiled in,
  **survey-in** runs at boot: the receiver measures its own position for at
  least 300 s until the estimate is better than 5 m, then switches to
  fixed-position **Time Mode**. From then on the display shows `HDOP:TIME`
  instead of a number. Survey-in needs to complete only once; it re-runs when
  the receiver loses power. A reset of the board alone, with the receiver still
  powered, does not repeat it: the firmware asks the receiver first and leaves
  a finished survey alone (build 72; before, every boot started a new one).
  (`SV 0` disables it, `SV 1` re-enables, next boot.)

  **Your own limits.** The two limits are the build's (`GPSDO_SVIN_MIN_SECS` and
  `GPSDO_SVIN_ACC_LIMIT` in `gpsdo_config.h`) until you set your own with
  `SVT <s>` and `SVA <m>` (build 72). A survey ends when both are met; new
  limits apply from the next survey, and `GR` restarts the receiver and starts
  one (section 4.8).

  **Making a survey permanent.** The 300 s / 5 m survey the firmware runs at
  boot is a compromise: long enough to be useful, short enough that nobody
  waits for it. If you can leave the receiver running for hours, do the survey
  once in u-center and save it to the module's battery-backed configuration
  instead — u-center **V8.29** has the right commands (UBX-CFG-TMODE2 to run
  the survey, then UBX-CFG-CFG → *Save current configuration*). A long survey
  gives a better fixed position, and it survives power cycles: the firmware
  checks Time Mode at boot and skips its own survey when the receiver already
  reports one. Alan Cashin's recommendation, and the cheapest accuracy in the
  whole build.
- The OCXO warm-up takes 300 s (`WU 0` skips it; leave it on).
- The yellow LED is **off without a GPS fix, steady on with a fix** — glance
  there first when something looks wrong.

**Which GNSS module?** A genuine u-blox timing receiver (LEA-M8T class) is what
this firmware is built around: survey-in, Time Mode, the `qErr` sawtooth
correction. It will also discipline from cheap navigation modules — including
the Chinese u-blox clones common on eBay/AliExpress — because the 1PPS pulse and
the NMEA sentences are all the loop strictly needs. But clones ignore the binary
configuration: expect `0/4 NMEA sentences disabled`, unacknowledged CFG frames
and a ~15 s slower boot while the timeouts expire; there is no survey-in and no
`qErr`, the display shows a numeric HDOP forever, and the extra position wander
lands on the phase — the loose default algo-12 limits absorb exactly that. One
known clone quirk: after the failed configuration round some modules stop
sending data and the display stays on "acquiring" — the cure is to enter the
u-center tunnel (`T` with the module's baud rate, e.g. `T 9600`) and close it
again with `T 0`; the re-probe that follows restores operation. A firmware
switch covers all of it: define **`GPSDO_FAKE_UBLOX`** in `gpsdo_config.h` and
the firmware probes the baud rate and sends nothing else — one switch,
regardless of any other GPS options enabled. Not yet hardware-tested (no clone
module on the author's bench); field reports welcome.

### 3.3 Calibrate — `CT` first, then `LC`. The order matters.

These two commands teach the firmware two different physical facts, and the
second needs the first:

**Step 1 — `CT` (oscillator tuning sensitivity + loop gains, ~3 minutes; ~11 on
a gentle plant).** Type `CT` and Enter. The firmware drives the control voltage
to three points (1.5 V, 2.0 V, 2.5 V), measures the frequency at each, fits
a straight line, and computes **K — how many hertz one PWM step is worth on
*your* oscillator** (accepted range 0.01–2 mHz/LSB). From K it then derives
sensible PID gains for algorithms 3–9 and the LTIC loops, and **auto-saves the
PID group** to flash. On a gentle plant — a span-reduced EFC or an external DAC,
K below 0.12 mHz/LSB — a second pass re-measures around the 10 MHz point with
100-second averages, which adds about eight minutes. Do not power off while it
runs. On a board with the span jumper (PB14), run it in the position you use;
the other position gets its own `CT` by itself the first time the jumper goes
there.

**Step 2 — `LC` (phase detector calibration, ~5 minutes).** Type `LC` and Enter.
The firmware arms the picDIV divider, centres the detector, sweeps one capacitor
ramp, and measures the detector's **ns per volt**, **zero-offset volts** and
**range in ns**. On PASS it **auto-saves**. It refuses to be useful if `CT`
hasn't run — that is why the order matters. If the divider lands the phase
below the detector's band, `LC` waits for its own sweep to carry it in (build
68: up to two minutes, `LC: ramp wait … s` every 10 s, a second arm if that
runs out), so on such a board it takes a little longer. It arms only with a
GPS fix and a 1PPS pulse to sync the divider to: without them it stops with
`LC: ERROR no GPS fix or no 1PPS to sync the picDIV to — aborting.` and puts
the loop's code back — check the antenna and run it again.

**How `LC` measures the sweep (build 79).** The ns per volt is the rate of the
sweep divided by the slope of the ramp. The slope is the detector's; the rate
was, up to build 78, the frequency counter's 100 s average just before the arm,
good to 1 ns/s — ±8 % at the 6 ns/s `LC` aims for. `LC` now also notes the
counter at every pulse of the transit and takes the rate from those counts,
over exactly the seconds the ramp was read in: from the line through them when
the trace is complete and straight and the transit lasts 200 s or more, from
its two ends when the line fails a check, and from the 100 s average, as
before, when the trace has a hole or a jump in it or the transit lasts under
60 s. A line says which:
`LC: sweep rate -5.873 ns/s over 247 s, from the counter: the line through it; before the arm -6.00 ns/s`.
A rate from the counter counts as measured, so a run whose rate before the arm
could only be assumed (`LC: rate not verified in band …`,
`LC: no rate measurement — …`) no longer ends `WEAK` for that alone.
With `SAW 1`, a measured rate and a qErr for at least 9 readings in 10, `LC`
then takes the receiver's sawtooth out of the ramp. Each reading was made at a
pulse that the receiver put out up to some 10 ns off the true second, so it stands for a moment of the sweep that is off by qErr ÷ rate
— at 6 ns/s up to about a second and a half. `LC` fits the ramp again on a time
axis corrected by the qErr of each reading's own pulse, and keeps that fit if
it leaves less scatter about the curve than the same readings fitted as read:
`LC: sawtooth taken out of the ramp's time axis - 247 samples, scatter 7.74 -> 1.14 mV`.
Otherwise a line says why the ramp was fitted as read, and the `LC: Vsat=` line
ends with the scatter of the fit that is used. Both from Zsolt Zsiros's fork
of this firmware. An `LC` from an earlier build stays valid; run it again to
benefit from the counter's rate.

Sanity check: type `LL` and confirm the LTIC block shows non-zero `ns_per_volt`,
`zero_offset`, `range_ns`. Type `DAC` and it will even tell you the size of one
output step in microhertz.

**How a reading is made (build 62).** Just before each PPS edge the firmware
stops everything else on the chip — interrupts too, for some fifteen
microseconds around the edge — and from 5 µs after the edge takes 64 conversions
of the capacitor straight from the converter's registers, about 110 µs in all;
it fits a line through them against their times on TIM2 and reads the line at
the edge itself, before any of the charge has leaked. `LB` shows the last burst:
"taken at the edge", 64 falling codes, the line, the spread about it (2–3 codes
rms is normal), how fast it falls as a time constant (around 1.4 ms — that is
mostly the converter itself: each conversion takes about 0.12 % of the charge,
~3 codes; the leak alone is far slower) and its bend next to the board's typical
one (about −3 codes on the author's board). Every burst bends a little, the same
way each second; one is refused only if it bends 3.5 codes or more unlike the
board's. A conversion off the line by more than six codes (and four MADs) is
left out and the line refitted, up to twenty times since build 70 (twelve from
build 67, eight before): a detector that picks up a square wave gets a pair of
glitches at each of its edges — on Dan's board four or five pairs a burst, about
21 µs apart, from something outside the GPSDO switching at roughly 23 kHz (they
stay with the PWM pin held low and come and go with the time of day) — and with
twelve a burst carrying six pairs or more was refused. Many bursts refused as
"off the line" in `LB` point to such a disturbance on the detector (10.2 tells how Dan found where
it came in on his board, and what took it out). Since build
71 a burst with every third conversion off together has that third left out
whole first, before any single conversion is dropped: on some bursts the
conversions follow each other every 16⅔ periods of the 10 MHz (on others every
~17.7), so every third one meets it at the same point of its period, and
a detector that picks up its edges has one third of the burst off by the same
few codes — on Dan's board 17–30 codes high, or 7.5 low. Such a third pulled the
line several codes off, or had more than twenty conversions off the line one by
one, and the burst was refused. It is left out when it is more than 6 codes and
three times the burst's own noise from the other two, those two agree, and two
in three of its conversions are at least half that far out; the twenty drops
stay for the glitches. `LB` then says
`every third conversion from #0 left out: +29.6 codes off the other two`, and
otherwise how far the furthest third is
(`thirds kept: the furthest -0.5 codes off the other two`). The board's typical
bend is learned only from bursts whose line reads inside the band `LC` measured:
a detector against its rail (picDIV not yet synced, the phase out of the window)
gives bursts bent by some +70 codes, and in build 64 they taught it +20, after
which the board's own bursts were refused (fixed in build 65). And since build
71 it keeps up when the bend moves: on the author's board the bend grows as the
reading falls, about 0.19 codes per code, so a step that takes the phase 60–100
ns away for minutes bends every burst unlike the typical one, which followed at
a thirty-second of a code a second at most — 131 bursts refused as bent in 16
minutes of the two steps of 27.10. Now, when the median bend of the last 15
bursts in the band is more than 3.5 codes from the typical one, the typical one
moves there at once (in a model of those minutes, 14–21 refused instead of
270–290); a bend that stays put is followed as before. Right after the burst the
capacitor is discharged through PA1 (`GPSDO_LTIC_ACTIVE_RESET`), so the next
pulse charges it from 0 V whatever the temperature; the leak alone, slower on
a cold board, could leave part of one second's charge under the next reading.
Before the burst it prints counts since boot: whether the edge was caught,
whether the line stood (and if not, why), and how often the last reading was
kept — which it is, with the receiver's qErr that came with it, for up to 3 s
when the edge was not caught or the line was refused, and when the outlier gate
holds a jump back; since build 71 also how many bursts had a third left out and
how often the typical bend moved at once
(`every third conversion left out 12, typical bend moved 3`). `LRM 0` reads the
median of sixteen slower conversions instead, as builds up to 60 did (for
comparison; not saved). The two modes read the leak at different moments, so an
`LC` calibration belongs to the mode it ran in: after updating to build 62, run
`LC` once more.

While a burst is due — from 150 ms before each edge until 2 ms after it — the
command line holds its output: text going out on the Bluetooth port at the
edge put that second's reading up to ~20 ns high. A long listing such as `LB`
therefore comes out with a short pause each second; nothing is lost.

### 3.4 Choose the algorithm

- **`LA 12`** — the multi-level accumulator (after Alan Cashin). The proven
  choice: holds phase to a few ns RMS, corrects on average every few minutes.
  **Recommended line.**
- **`LA 11`** — Lars Walenius' continuous PI loop. The mature, gentle classic;
  excellent long-term behaviour with one knob (`LTC`).
- **`LA 13`** — the Kalman filter (Part 4.6). The newest: it decides how far to
  trust each reading from variances rather than from a constant, and takes every
  number it needs from `CT` and `LC`. Nothing to tune. **The simulator flattered
  it** — on the real bench it is limited by the detector's own slow zero wander
  and lands behind algorithm 11 on the phase-reading metric (see 4.6a for why
  that metric may be unfair to it, and what the open question is). Newer than
  12, fewer hours on hardware — the recommended line above stands; 13 is the one
  to watch.
- `LA 10` — three-stage phase loop (ACQ→DPLL→LOCK). Solid, more parameters.
- Algorithms 0–9 are the historical collection — they work, they are frozen, see
  Part 4.

`LA` alone shows the current algorithm. Selecting does **not** save — see step
3.6.

### 3.5 Recommended extras

- **`SAW 1`** — sawtooth correction. The GPS receiver's 1PPS quantisation error
  (±8…±25 ns, reported every second as `qErr`) is subtracted from the measured
  phase. With a timing receiver this is free accuracy; turn it on.
- **`TZ <city>`** — local time with DST (e.g. `TZ Warsaw`, `TZ Adelaide`), or
  `TO 1` for a fixed offset, `LT 1` to show local instead of UTC. `H TZ`
  explains the rule format if your zone is missing.
- **`PO <Pa>`** — offset added to the BMP280 pressure reading (−5000..5000).
- **`AO <m>`** — offset added to the **GPS altitude** at display/telemetry
  (−3000..3000 m). This corrects the displayed altitude to your real elevation,
  e.g. if the geoid model puts you 30 m off: `AO 30`.

### 3.6 Save everything — `ES`

Type `ES` and Enter. This writes **all** settings plus the live (learned) data
to the flash ring in sector 7. From this moment a power cut loses nothing.

A handful of preference commands save **themselves** the moment you set them and
tell you so — the reply says `[auto-saved: …]`. Among them: `TZ`, `TO`, `LT`
(timezone group), `WU`, `SPL`, `SV` (flags), `PO`, `AO` (offsets), plus `CT`
(auto-saves the PID group it just tuned) and a passing `LC` (saves itself to the
live ring); Part 7 lists them all.

Everything **loop-related** — gains (`KP/KI/KD/IL`), all LTIC and Lars
parameters, the algo-12 settings, and the `LA` algorithm selection itself —
lives in RAM only until you save it. Every such command answers with a hint like
`[not saved — run 'ES LTIC' to keep it]`: run the named group save, or just
remember: **after a tuning session, `ES`**.

### 3.7 What "healthy" looks like

- The trend word (display + `PWM:` report line) reaches **`LOCK`** and stays
  there — with algo 12, brief `CORR`/`ZC` flashes are *normal and healthy* (a
  correction is the algorithm self-testing on schedule; the display still counts
  them as locked).
- The phase (`dph:` in the report) wanders around zero within tens of ns and
  always comes back — it must not ramp away.
- The frequency windows close in: `100s:` in low millihertz, `1ks:` in
  microhertz, over an hour or two.
- `CS` (correction statistics) prints small, steady RMS numbers that don't grow
  hour over hour.
- On the TFT the big frequency number is **green**.

Expect, on a quiet bench with algo 12: phase 5–20 ns RMS, corrections of a few
LSB every few minutes, Allan deviation in the 1e-11…1e-12 class from 1000 s
upward. Near a heater, an openable door, or direct sun the numbers will be worse
— that is physics, not a bug.

---

## Part 4 — The fourteen algorithms (0–13) and their parameters

One idea underlies everything: the firmware counts the OCXO frequency with a
gated counter (TIM2), measures the GPS-vs-OCXO phase with the LTIC detector, and
adjusts the control voltage (PWM "DAC", 65536 steps, ~48.8 µV per step at 16
bit; with `GPSDO_PWM_DITHER` the effective resolution is 24 bit — about 0.2 µV
per step). Sign convention: measured error `e = freq − 10 MHz`; if `e > 0` the
oscillator is fast and the PWM must go **down** (for a positive-sensitivity EFC;
`LPOL` / polarity handling covers inverted EFCs).

> If phase, frequency error, or PID are new words to you, stop here and
> read [Appendix A](#appendix-a--how-a-gpsdo-works-in-plain-words) (what the
> loop is chasing and why it must be gentle) and
> [Appendix B](#appendix-b--pid-for-the-reluctant) (what the letters P, I
> and D actually do). Ten minutes there will make every parameter below
> readable.

The `Learn:` line in the report names the active algorithm; the tuner picks its
plot family from it automatically.

### 4.0 The menu

| # | Name (as shown) | One-liner | Status |
|---|---|---|---|
| 0 | primitive | André Balsa's original stepped controller, 429 s cycle | default on a fresh unit |
| 1 | forced-drift | +1 LSB per 1000 s — oscillator characterisation | diagnostic |
| 2 | random-walk | ±1 LSB noise every 5 s — noise-floor measurement | diagnostic |
| 3 | FLL-PID-man | PID on the 100 s frequency average | classic |
| 4 | PLL-PI-man | PI on phase, 10 s cycle | classic |
| 5 | PLL-PID-man | as 4 with its own tuning slot | classic |
| 6 | FLL-PID-gen | FLL PID, genetically-derived tuning | classic |
| 7 | PLL-PID-gen | the old workhorse PLL; its Kp stores the CT result | classic |
| 8 | hybrid-FLL-PLL | sigmoid blend of 6 and 7 by error size | classic |
| 9 | NN-MLP | small neural net + learned temperature steering in holdover | classic |
| 10 | LTIC-3stage | ACQ→DPLL→LOCK state machine on the phase detector | recommended line |
| 11 | LTIC-Lars | Lars Walenius' continuous PI on phase | recommended line |
| 12 | multi-level | Alan Cashin's multi-level accumulator | recommended line |
| 13 | kalman | three-state Kalman filter — phase, frequency, aging | newest |

Algorithms 0–9 are **frozen**: they remain because they work and because
algorithm 7's tuning slot doubles as the storage of the CT calibration. New
development is 10/11/12/13 only.

Select with `LA <n>` (persists via `ES ALGO`). A fresh unit always boots
algorithm 0 — select and save yours once, and it sticks forever after.

**Switching between 11, 12 and 13 (build 79).** `LA 12` or `LA 13` while
another of the three is locked hands the loop over warm; a switch to 11 starts
cold, as before. Algorithm 13 starts
from this second's phase and the counter's 100 s frequency, which the locked
loop has already filled, instead of from nothing: before, it took the first
seconds' ordinary motion for frequency and the DAC ramped after it — in a
simulation of a switch from a locked 11, the largest DAC move in the ten
minutes after fell from 20–46 LSB to 11–21. Algorithm 12 keeps the picDIV as
the outgoing loop left it, instead of arming it once when the phase it finds is
beyond its acquisition threshold. From a loop that is not locked, or from
another algorithm, the start is cold, as before, and so it is right after a
holdover, test mode or a calibration, when no loop has stepped. From Zsolt
Zsiros's fork of this firmware.

### 4.1 Algorithms 0–2 (diagnostic)

No parameters. 0 steps the PWM when frequency averages cross fixed thresholds. 1
ramps the PWM linearly (characterise the EFC). 2 injects noise (measure the
loop's floor). You will not need them for normal operation.

### 4.2 Algorithms 3–9 (the classics) — parameters via KP/KI/KD/IL

`KP <algo> <val>` / `KI` / `KD` set the gains (algos 3–7, value 0..100000);
`IL <algo> <val>` sets the integrator clamp (algos 3–9, 100..100000). `LP [n]`
lists. Defaults (also what `CT` derives from, then overwrites with
measurement-based values):

| algo | Kp | Ki | Kd | I_LIMIT |
|---|---|---|---|---|
| 3 | 70.0 | 0.70 | 175.0 | 9000 |
| 4 | 1000 | 0.020 | 2.0 | 7000 |
| 5 | 1000 | 0.020 | 2.0 | 10000 |
| 6 | 205 | 0.264 | 14950 | 13000 |
| 7 | 1000 | 0.020 | 2.0 | 10000 |
| 8 | — | — | — | 13000 |
| 9 | — | — | — | 450 |

Extras: algorithm 8 has `BC` (blend crossover, default 0.024 Hz) and `BS` (blend
scale, 0.012 Hz) — the sigmoid centre and width that decide how much FLL vs PLL
is mixed in at a given error; algorithm 9 has `NS` (max step, default 175 LSB).
Save any of this with `ES PID`. Honestly: after `CT` you should not need to
touch these — that is what CT is for.

### 4.3 Algorithm 10 — LTIC three-stage

A state machine on the phase detector: **ACQ** (frequency-led pull-in, also
re-centres the detector ramp) → **DPLL** (2 s cycle, frequency + phase) →
**LOCK** (corrections every `LIV` seconds using a two-window pair estimate).

Parameters (all `ES LTIC`; `LL` lists everything):

| Command | Meaning | Range / default |
|---|---|---|
| `LAT` | ACQ phase threshold | ns, default 100 |
| `LDT` | DPLL→LOCK drift threshold | 1e-13..1.0, default 5e-10 |
| `LIV` | LOCK correction interval | 1..600 s, default 300 |
| `AQP/AQI/AQD/AQL` | ACQ-stage PID | 0..100000 |
| `DPP/DPI/DPD/DPL` | DPLL-stage PID | 0..100000 |
| `LKP/LKI/LKD/LKL` | LOCK-stage PID | 0..100000 |
| `LPOL` | PWM→phase polarity, −1/0/+1 | 0 = not set: the loop holds |
| `LCV` | ACQ centring target volts | 0 (= auto mid-range) .. 3.3 |
| `ACG g [cap]` | centring drive gain [max step] | 50..20000 LSB/V [5..1000 LSB] |
| `FA`/`FAD`/`FAL` | damping frequency-average window (both / DPLL / LOCK) | 10, 100 or 1000 s |

`ltic_autotune` (part of CT/LC) fills the stage gains from the measured
sensitivity, so the shipped sequence already tunes this algorithm. If the loop
never leaves ACQ, check `LPOL` — the loop warns and holds until you set it.

### 4.4 Algorithm 11 — LTIC-Lars continuous PI

Lars Walenius' loop, ported faithfully. One PI controller evaluated every
second, with an adaptive pre-filter; lock when the filtered phase stays inside
`LPL` ns for `LTC × LPF` seconds. Railed detector → automatic frequency-led
pull-in, one picDIV re-arm allowed.

| Command | Meaning | Range / default |
|---|---|---|
| `LG` | loop gain. **0 = auto from CT** (recommended) | 0..10000 |
| `LD` | damping | >0..1000, default 3 |
| `LTC` | loop time constant — **the one knob** | 1..600 s, default 60 |
| `LFD` | pre-filter divisor (pre-filter = LTC/this) | 1..100, default 2 |
| `LTO` | phase target on the detector | 0..3.300 V, default 2.111 V |
| `LPL` | lock phase window | 1..10000 ns, default 100 |
| `LPF` | lock hold factor (hold = LPF × LTC) | 1..100, default 5 |
| `LTK` | temperature feed-forward, DAC steps per ADC step | −32000..32000, 0 = off |
| `LTR` | temperature reference | 0..3.300 V |

Tuning guidance in one sentence: leave `LG 0`, set `LTC` to how gently you want
the loop to steer (60 s is a good start; 240 s calms a noisy site; shorter only
makes it noisier), and let the rest default. All `ES LTIC`. The tuner's
**LTIC-Lars** tab exposes exactly these fields.

### 4.5 Algorithm 12 — the multi-level accumulator

Ported from Alan Cashin's (MIS42N) PIC GPSDO and refined during v1.04–v1.06. No
fixed cycle time at all: **the size of the error chooses the averaging time.**

**How it works, in plain words.** Every second the phase reading enters a ladder
of accumulators. Level *n* averages over 2^(n+1) seconds — the ladder runs 2, 4,
8, … 2048 s (11 levels). Each level holds a pair of values (A = older half, B =
newer half). When a pair completes, two numbers are computed: the **slope** (B −
A = frequency error over that span) and the **extrapolated phase** (3B − A =
phase right now). If the phase stays inside that level's limit, the pair is
summed and promoted one level up (twice the averaging). If it exceeds the limit,
a correction fires immediately, the ladder resets, and the correction is spread
gently over the span it came from (minimum 64 s — "a GPSDO wants a large error
corrected gently"; Alan's own floor is 16 s, chosen so that a warm-up correction
cannot demand a control voltage outside the DAC's range — a smaller floor means
bigger steps, a larger one means slower phase recovery). Independently, reaching
level `MR` (default 7 = 256 s) forces a correction even under every limit —
otherwise a slow drift would never be acted on.

Each correction has up to three parts, and this is deliberate: cancel the
measured **frequency** error, move the **phase** back to zero, and never one
without the other. Then a trick Alan calls essential: the deliberate slew is
remembered, and on the first phase reading that crosses zero in the expected
direction, exactly that slew is removed (**ZC**, zero-crossing cancellation) —
leaving the oscillator at the right frequency *and* no phase error.

The zero-crossing test is armed **only after a correction that a limit
triggered**, which is Alan's rule. A scheduled correction (the `MR` run level)
fires on a timer with the phase wherever it happens to be, so there is no
overshoot to wait for; and a ZC does not re-arm itself, because it *is* the
cancellation. Arming it in either case would let an unrelated crossing minutes
later pull a step out of a stale slope.

Trends specific to 12: `WAIT` (no data yet) → `SYNC` (5 s settle after the
divider arms) → `FLL` (detector railed, frequency pull-in) → `NOPH` (no valid
phase, PWM frozen) → `ACQ` → `LOCK` (>16 s of genuine quiet **and** frequency
home; corrections and ZC do *not* reset the quiet timer — they are health, not
noise). Transient `CORR` / `ZC` flashes are normal. `NoCT` means: gain is auto
but `CT` has never run — run `CT`. `NoPL` means the EFC polarity is unset —
the loop holds until you set `LPOL -1` or `1`.

**Parameters** (`ES ALGO`; `ML` lists everything including the live 1-sigma
noise estimate):

| Command | Meaning | Range / default |
|---|---|---|
| `MG` | gain, LSB per ns of phase. **0 = auto from CT** | 0..10000, default 0 (auto) |
| `MR` | level at which a correction is forced | 0..10, default 7 (256 s) |
| `MM` | how a correction reaches the pin: 1 = calm (below), 0 = the original path | 0..1, default 1 |
| `MF` | where the per-level limits come from: 0=default (the sigma formula), 1=stored table, 2=sigma formula, 3=measured fit | 0..3, default 0 |
| `MFT` | with MF 3: target seconds between noise-driven corrections | 0 (=3600) or 2048..65535 s |
| `MLP n v` | set one row of the stored 11-level limit table, the one `MF 1` uses (`MLP n` prints it, `ML` lists the table in use) | level 0..10, value in nanoseconds |

**Calm mode (`MM 1`, the default from build 60).** Once the phase is inside
`LAT`, two things change and the hierarchy's arithmetic does not: from the 128 s
level up the frequency term is taken whole instead of halved; and the output
moves toward a correction at no more than 1 LSB per second (a change over 32 LSB
— acquisition, the FLL, an arm — still goes at once), the zero-crossing taking
back exactly the slew it applied, fraction included. Build 60 also made the
levels under that boundary need three times their limit and tied the boundary to
`MR`. With both, the board logged 6.1 ns at `MR 7` and 9.5 at `MR 10`, against
2.7 for algorithm 11 the same week; in a replay calibrated against those runs,
dropping them gives 5.2 ns at `MR 7` and 5.1 at `MR 10` (`MM 0`: 6.1 and 5.6),
so build 61 dropped both. The PWM moves a fifth as much as under algorithm 11,
which still holds the phase about twice as tightly; pulses are how this
algorithm moves the phase. Below `MR 6` no correction reaches 128 s and the
frequency term stays halved. `MM 0` is the original path, unchanged, for an A/B
on one board.

The default limit table is Alan's own (scaled from his 25 ns detector to this ~1
ns one). In nanoseconds per span it is: L0 462, L1 400, L2 331, L3 264, L4 191,
L5 164, L6 126, L7 117, L8 108, L9 103, L10 63 ns. `ML` labels it **UNTUNED**
(only the 128 s row was ever derived from a spec) — treat it as the proven
starting point, not scripture. Its provenance, in Alan's own words, is a
**worst-case reception scenario**: the numbers were calculated for a NEO-6
with an indoor antenna, whose 1PPS can be out by ±100 ns for short stretches
(±30–40 ns on average). The table is loose on purpose — sized for the worst
receiver the design might face, not for the LEA-M8T-class hardware this
build usually has.

**Which MF should you use?** Field results from two boards:

- **Quiet site (indoor window antenna, stable temperature):** the sigma formula
  (`MF 2`) or measured (`MF 3`) works — the loop self-scales and corrects every
  few minutes.
- **Noisy site (workshop with a door, heater nearby, moving air):** the
  auto-scaling can hunt at level 0 (limits tighter than the environment's real
  wander). There, Alan's loose stored table (`MF 1`) was dramatically more
  stable. If you see constant level-0 corrections, switch to `MF 1`.

The stored table is the one `MLP` sets and `ES ALGO` saves, and from build 78
nothing else writes to it: the sigma formula and the measured fit keep their
tables in RAM, and `ML` lists whichever is in use. Up to build 77 they wrote
theirs into the stored table at every recalculation, so an `MLP` value did not
last, `ES ALGO` saved the automatic table as if it were set by hand, and
`MF 1` gave the last automatic table instead of Alan's. If `ES ALGO` was used
with `MF 0`, `2` or `3` before build 78, the stored table may still hold such
values: type Alan's table above back in with `MLP` before relying on `MF 1`.

Behind both results sits Alan's stated design intent, worth knowing before
you tune: *"we don't want the algorithm using limits, we want the algorithm
using scheduled corrections at defined intervals."* The run-level correction
(`MR`) is meant to be the workhorse and the limits only a safety net for
warm-up and reception excursions — which is exactly why his table is loose.
A tight table firing constantly is, by that philosophy, working against the
algorithm rather than with it.

The gain (`MG`) belongs to the **oscillator**; the limits belong to the **site
noise** — that is exactly why the two are set by different commands and why `MF`
lets you mix a measured gain with a hand-set table.

**In the tuner:** the algo 12 page of the **LTIC (algo 10-13)** tab has the four
scalars and the whole 11-row limit table with Send/Read/List buttons, and the
live plots switch to the algo-12 family (`ph` phase error, level, correction
count, sigma, ZC count) automatically. The table's boxes are the stored table,
the one `MF 1` uses, read with `MLP n` and sent back with it; **List** prints
`ML`, with the table in use (build 79).

### 4.6 Algorithm 13 — the Kalman filter (original to this project)

Algorithms 10, 11 and 12 all answer the same question — *how much of this
second's phase reading should I believe?* — with a number decided in advance: a
state machine's stage, a time constant, a level in a threshold table. This one
answers it from the variances instead, and re-answers it every second.

It carries three states — **phase**, **frequency**, **aging** — with a
covariance for each. It knows how noisy your detector is because it measures it,
and how fast your oscillator wanders because it measures that too, so the weight
it gives each reading is whatever those two numbers currently say. At short
averaging times, where the detector is noisy and the OCXO is quiet, it leans on
the oscillator; at long ones, where the OCXO walks, it yields to GPS.

**What it costs.** Three states and a *scalar* measurement, so the textbook
matrix inversion is a single division: about 140 multiply-adds and 36 bytes,
once a second — roughly a microsecond of the M4F. The claim that Kalman needs a
Cortex-A or an FPGA is about twenty-state GNSS filters, not this one.

**Holdover is free.** The state carries frequency and aging with their
covariances, so a lost phase is not a special case: it stops updating, keeps
predicting, keeps steering. The trend shows `NOPH`.

**It uses two measurements.** The phase from the LTIC detector, and the
frequency from the TIM2 gated counter. That second one is not a refinement: with
the picDIV unsynced there is no valid phase at all, and a filter with only a
phase measurement then has *no* measurement — it predicts from a state still at
zero and the oscillator walks away. TIM2 is also what makes the detector
checkable: phase and frequency are the same quantity differentiated, so over a
window the phase **must** move by the summed frequency error. A detector that
does not move when TIM2 says it must is not measuring anything, and the loop
re-arms the picDIV and steers on frequency alone until it behaves.

**Everything is derived from `CT` and `LC`.** Nothing in it is a constant
measured on somebody else's bench: the detector's own quantum
(`ns_per_volt × 3.3/4096`) sets the measurement-noise seed and its floor, half
the detector band sets the cold-start covariance, the band crossed in one
horizon sets the frequency one, and `R/KT³` seeds the process noise. Re-run `CT`
or `LC` and the numbers follow within a second. When the filter starts it prints
one line saying what it concluded:

```
KAL: from CT/LC  res 1.01ns  R0 2.52ns  Q0 0.000006600  P0 1500ns  lim 939LSB  arm<0.25Hz
```

**Two process noises, not one.** The clock model this filter implements carries
`Sf`, the white frequency noise that shows up as a random walk in phase, and
`Sg`, the frequency random walk — `Q = [[Sf·t + Sg·t³/3, Sg·t²/2], [Sg·t²/2,
Sg·t]]`. Until 01.09 only `Sg` existed here, and that single omission was the
whole of the over-actuation: with no `Sf`, the only way to explain a phase that
moved more than predicted is to decide the *frequency* is wandering, which raises
the gain that writes the frequency state, which is what the DAC follows. `Sf` is
now measured rather than adapted — the phase differences at lag 1 and at lag 16
carry `sigma_R² + Sf·k/2`, so two lags separate white noise from walk where one
cannot — and a difference that does not clear two sigma of its own estimator
noise is reported as zero, which on a clean detector is the right answer. `KL`
shows it beside `R` and `Q`.

**Q adapts, but it may not outrun its horizon.** The filter nudges the process
noise `Q` toward whatever makes its own innovations come out the size it
predicted. That has one systematic bias, and on the bench it bit: when the
detector's error is *correlated* — a zero that wanders over minutes — the
innovations are bigger than the filter expects for a reason that has nothing to
do with the oscillator, so `Q` ratchets up second after second until the
covariance has grown enough to explain them. It stops, but it stops high. On
30.08 the board was running with `Q` 195x its seed: a filter five times faster
than the horizon it was told to steer over, moving the DAC 1.80 LSB per second
against algorithm 11's 0.49 on the same night — and no better phase for it.

`(R/Q)^(1/3)` is a time, and it is the filter's own time constant; `Q = R/KT³`
is exactly the statement *run as fast as the horizon you were given*. So the
adaptation is now bounded there: **the filter may not run faster than `KT`**,
with `R` taken as measured rather than as seeded — which is what makes the rule
say the same thing on every board. Measured over two plants, five noise seeds
and three levels of detector wander: short-tau ADEV halved, DAC motion 2.4×
lower, at a cost of 7% in phase sd. Nothing is lost by refusing to let `Q`
absorb correlated detector error, because `R` already has it: `R` is measured
from differences taken at a sixteen-second lag, so a zero that wanders on those
scales is in the measurement noise where it belongs. Want a faster loop? Shorten
`KT` — that is now the only thing that moves it. A value you pin yourself with
`KQ` passes as given: the bound is on the adaptation, not on you. `KL` says
`[at ceiling]` when it is sitting against it. That alone does not say `KT` is
too long, though up to build 70 this manual and `KL` said so: what presses Q
up comes as often from the GPS side's slow wander, or the detector's, as from
the oscillator — and a faster loop copies it — and on Dan Wiering's board
(28–29.10) `KT 1000` sat at the ceiling and was still better than `KT 500`:
ADEV flat at 2.9·10⁻¹² from 40 to 400 s, against a 4·10⁻¹² hump at
100–150 s. Compare `KT` values by ADEV, a run at each.

**Parameters** — all four are optional and the defaults are the ones to use:

| Command | Default | Meaning |
|---|---|---|
| `KR [ns]` | `0` = measure | Measurement noise. Zero means "measure it from the detector's own differences at a sixteen-second lag" — white noise and slow zero wander together, which is what you want. Set it only to pin the filter for an experiment. |
| `KQ [v]` | `0` = adapt | Process noise, (ns/s)² per second. Zero means "adapt it from the innovation sequence". |
| `KT [s]` | `100` | Phase horizon: how quickly the control nulls the estimated phase. Shorter follows GPS harder, longer leans on the oscillator. It also sets the patience of the stall check — five horizons far out and the picDIV is re-armed. A cold start uses at most 100 s of it since build 67 (see `KT` below). |
| `KL` | — | List the state: phase, frequency and aging, how well each is believed, the R and Q in use, and how many readings the innovation gate threw away. `[at ceiling]` next to Q means the adaptation is against its bound. |

`KR`, `KQ` and `KT` are saved the moment you type them, in their own flash-ring
record — no `ES` needed, and an older firmware simply never asks for that record.

**The Learn line** reads

```
Learn: algo=13 (kalman) ph=-12.4ns f=-118.30ps/s sig=2.48ns R=2.64 rej=3 arm=1
```

— the phase and frequency the filter *believes* (not this second's reading,
which is the whole point of having a filter), how well it believes the phase,
the measurement noise it has measured, how many readings the innovation gate
rejected, and how many times it has re-armed the divider. `HOLD=<s>` appears
when it is running on the model alone, and `KF` while a disturbance is being
nulled at the `KF` horizon (build 69).

**In the tuner:** the top plot shows the filter's phase estimate with `Vphase`
and its band guides underneath — because the question this loop most often
raises is whether the detector is alive at all.

**Measured on the simulator** (`tools/loopsim`, five noise seeds, two plants,
white detector noise): phase sd **0.81 / 1.20 ns**, against 3.07 / 4.20 for
algorithm 12 and 3.62 / 7.39 for algorithm 11. **The bench disagrees, and the
bench is right**: replaying the same plants with slow detector-zero wander
reverses the order (11: 7.45 → 10.07 ns; 13: 1.22 → 7.23), and on real
hardware 29–30.08 the same board measured 2.96 ns (11) against 5.2–5.9 ns
(13) with a flat noise floor at mid averaging times — the level of the
detector's own wander, independent of loop bandwidth. The simulator's noise
was too white; treat its numbers as relative, never absolute (4.6a).

---

### 4.6a How a second of the loop goes — and what the knobs move

**One second, in order.** *Prediction*: the state (phase, frequency, aging)
rolls forward one second. Then up to two *measurements* correct it — the phase
from the LTIC detector (unless railed, frozen or out of band) and the frequency
from TIM2 (always; it keeps the loop alive when the detector is blind). Then the
*control*: `u = -(freq + phase/KC)` — cancel the estimated frequency error and
null the estimated phase over the **controller's** horizon `KC` (in force from
the loop's first settle; before that, during acquisition, at the gentler `KT`
pace), clamped to the detector band, sub-LSB remainder carried to the next
second. The correction may grow only gradually (its largest allowed size spread
over one horizon), so a restart does not kick the oscillator, but it may shrink
as fast as the filter asks — until build 65 it could not, and a pull-in from
half a hertz out swung the PWM from rail to rail (see the changelog). What
actually reached the pin is booked back into the frequency state. Around this
core: the 4σ innovation gate, the trust test (does the phase move the way TIM2
says it must? — ignoring wobbles smaller than the counter's own resolution),
four seconds of deliberate phase silence after a divider arm (ramp readings then
are the rail, not a phase), the start re-referencing arm, and holdover.

**The honest-R insight.** The R that `KL` reports (~2.9 ns on this bench) is
measured from the detector's own differences at a sixteen-second lag: the white
floor (~2.5 ns) plus the growth of the slow zero wander over those 16 s. The
**full** zero wander is a separate structure (~2.6 ns over ~45 s on this bench)
that the filter **deliberately does not chase** — it is why algorithm 13 refuses
to follow slow detector structure that algorithm 11 follows without question.
Measured: with the loop quiet, dph shows a flat 5–9 ns floor from 10 s to 600 s
averaging **regardless of loop bandwidth** — wide, adapted and stiff all landed
on the same level, the level of the detector's own wander. Whether following
that wander (11) or refusing it (13) gives the better *output* only an
independent reference can answer.

**`KR [ns]`** (default 0 = measure). Pinning to the white floor (`KR 2.5`)
makes the filter follow the detector completely: sd@600 improved ~30% in
quiet hours, but the 4σ gate narrows with R, so real GPS events (tens of
ns) get rejected — rejects rose from 163 to 5021 per night. Pin only to
bracket an experiment; `KR 0` is the better default.

**`KQ [v]`** (default 0 = adapt). The adaptation used to ratchet: correlated
detector error keeps the innovations larger than the covariance predicts, so **Q
climbed** — 195× the seed after one night, a filter five times faster than its
horizon moving the DAC 1.80 LSB/s against algorithm 11's 0.49. It is now bounded
at `R/KT³` — **the filter may not run faster than `KT`** — which cuts the DAC
motion 2.4× and halves short-tau ADEV (4.6). Dan Wiering's board, same firmware,
nothing touched, went the whole way to the old rail: `Q` 1000× its seed within
2h37m, the DAC moving 11.05 LSB/s, and ADEV at 20 s of 8.6e-11 against 3.1e-12
for algorithm 11 on the same board and the same rubidium. `KL` prints
`[at ceiling]` when the adaptation is against the bound. Pinning at the seed
(`KQ 0.000006359` — read the exact seed from the `KAL: from CT/LC` line)
stiffens the loop further and nearly freezes the PWM; a value you pin passes as
given, the bound is on the adaptation. **KQ saves when you type it** — put it
back with `KQ 0`.

**`KT [s]`** (default 100; 200 in build 60). Since build 36 this is the
**estimator's** horizon — the patience of the understanding, not the speed of
the hands. A shorter KT means a wider belief bandwidth (and a higher Q ceiling,
since the bound is `R/KT³`); a longer one leans on the oscillator's own
stability. It is also the stall-check patience — five horizons far out re-arms
the picDIV. The phase-nulling pace is `KC`'s job now. Which side of 100 s is
right depends on the oscillator: the author's walks fast and wants 100 s;
a quiet OCXO, measured against a rubidium, can want 300–1000 s, and the `KT`
command's note above 200 s says how to choose: by ADEV, a run at each value —
not by Q at its ceiling in `KL` (build 71; up to build 70 the note said to
shorten `KT` then, and on Dan's board `KT 1000` sat at the ceiling and beat
`KT 500`). Since build 67 the pull-in uses `KT` only up to 100 s — the
controller's horizon, the first guess at Q, the prior on the frequency, the arm
gate — so a long `KT` no longer costs a cold start: in the model of a quiet
board `KT 1000` locked in 28–41 minutes before and in 6–12 now, and `KT 100`
exactly as before.

**`KC [s]`** (default 0 = auto = KT/3, 33 s at the default `KT` — KT/6 in builds
61–67, KT in build 60, KT/3 before; **in force only from the loop's first
settle** — during acquisition and after an algorithm restart the control falls
back to KT, at most 100 s since build 67). How fast the *hands* null a phase
error the *understanding* already has: the estimate is already smoothed, so
nulling it quickly amplifies the correction, not the noise. Measured on
a 20-hour log: output ADEV ~23% better at tau 256–4096, with DAC dither rising
from 0.37 to 0.52 LSB/s — a budget, not a free lunch. **Judge it by the
oscillator, not by the logged phase.** The logged phase is the detector's
reading, and quick hands improve it by copying the detector's own slow wander
into the oscillator — which is what leaves the board. What the oscillator does
is the PWM integrated: its steps times the hertz per LSB, whose ADEV matched
Dan's measurement of his board against a rubidium (14.10) within a few per cent
from 4 to 400 s. On the author's board, in one session, `KC 16` for a night and
then `KC 33` for two nights and a day: the PWM moved 664–744 times an hour
instead of 1349, and that ADEV was 1.7 times lower at 4–16 s, a fifth lower at
64 s and the same at 256 s, for a fifth more logged phase (2.14–2.30 ns sd
against 1.83) — build 68's default. KT/6 (builds 61–67) had been chosen on the
logged phase alone: a night at `KC 16` against algorithm 11 the night before,
2.63 against 2.73 ns, with the PWM changing about 2.5 times as often, in 1–4 LSB
steps. Build 60's `KT 200` / `KC` = `KT` logged 5.62 ns: it was chosen on
a replay without the oscillator's own fast noise, and a controller that slow
lets that noise through. In the replay calibrated against the board, `KC 25`
gives about algorithm 11's phase at 1.4 times its DAC motion, and below ~15 s
the phase gains little while the DAC moves much more. (The earlier sweep that
found long `KC` unstable ran on a simulator that misread the fine DAC value —
see the build 60 changelog.) A board keeps what it saved, and typing any of
`KR`, `KQ`, `KT`, `KC` or `KF` saves all five — a board where one was typed
under build 60 comes up at `KT 200`; `KT 100` + `KC 0` restore the default. `KC`
with no argument prints the configured value and the one actually in force.

**`KF [s]`** (build 69; default 16 s, 10–250 s, `KF 0` = off). The horizon the
controller uses while a **disturbance** lasts. `KC` is a choice about noise;
a step of the oscillator's frequency — a supply sag, a knock, a jump of the
crystal — is not noise, and a slow controller lets it push the phase that much
further. On 21.10 a three-minute sag of the author's 5 V rail (to 4.37 V) moved
the OCXO by 2.7·10⁻⁹: at `KC 33` the phase went to +75 ns, swung to −51 ns when
the rail came back and was inside ±10 ns only after 12 minutes; replayed with
`KF 16`, +41/−29 ns and 5½ minutes. The mode goes on when the filter's phase
estimate passes 10 times the board's calm noise (20 ns on the author's board,
about 37 ns on a detector as noisy as Dan's) or when the gate gives way after
ten refused readings, and off after two minutes in a row under 3 times that
noise. It acts on the estimate, not the reading, never makes the controller
slower than `KC`, and after a start or a picDIV arm of its own waits until the
phase has settled (an `AP` typed at the console counts as a disturbance). The
log says when it moves the horizon
(`KAL: disturbance (|phase| 43 ns) - controller 33 -> 16 s`,
`KAL: calm for 120 s - controller 16 -> 33 s`), the `Learn:` line ends in `KF`
while it is on, and `KL` shows it. Calm operation never sees it. Measured on the
author's board (26–27.10, `SP` steps of +82 and +90 LSB): with `KF 16` the phase
peaked at −58 and −62 ns and was inside ±10 ns after 4.4 and 4.0 minutes; with
`KF 0`, −86 and −96 ns, first inside ±10 ns after 13 and 16 minutes, then +14
and +12 ns the other way, inside for good after 25–27 and 32 minutes. Each time
the gate gave way 18–26 s after the step.

**`KL` — read the state** before, during and after any experiment: estimates,
phase-belief sigma, the R and Q actually in use (`[at ceiling]` beside Q means
the adaptation has run into its bound of `R/KT³` — on a site with nonstop GPS
micro-events that is most of the night, a property of the sky rather than
a fault), last innovation, reject count, the **adaptation ratio** (innovations
larger than predicted, >1 presses Q up, <1 down — labelled `Q pushed up`,
`Q pushed down` or `consistent` since build 71; up to build 70 `wants more Q`
and `wants less`, which read like advice on `KT` and are not) and the **Q water
marks** since tracking started (`lo..hi` — did Q ever leave the ceiling
overnight). The most informative habit: `KL`, then `SW`, then a one-hour log.

**Trends:** `KAL` (normal), `REJ` (gate rejected a reading — singles and pairs
at GPS events are normal), `KEPT` (the detector repeated its last reading and
the filter took no phase from it — about one second in a thousand at lock,
a third of them during a pull-in; build 66), `ARM` (divider re-armed — start,
railed or stalled), `NOPH` (no phase, steering on the model; **four seconds of
NOPH right after `ARM` are deliberate silence** — the ramp then reads the rail,
and that is not a phase), `NoPL`/`NoCT` (calibration missing), `WAIT` (no data
yet). What a good night looks like — see [Appendix
D](#appendix-d--the-kalman-filter-in-plain-words).

### 4.7 Holdover steered by a model — `HM` (build 72, algorithms 10–13)

Until build 71 a holdover on algorithms 10–13 froze the DAC where the loop had
left it and let the OCXO coast (only algorithm 9 steered one, from its learned
tempco). From build 72 the firmware learns, while the loop is locked, how this
oscillator's control code moves with its surroundings, and in a holdover it
keeps writing what the code would have been. The idea is HP's SmartClock (three
days of learning, then steering from what was learned) and the automatic ageing
and temperature compensation of the Jackson Labs units; the inputs are the
board's own sensors.

**What it learns.** Each minute in lock it takes the mean of the code on the
pin, the BMP280's pressure (its own, without `PO`'s offset: a change of `PO` is
not weather) and one more input of your choice (`HM X`: the BMP280's
temperature by default, or the AHT, the LM75, the INA219's current — the oven's
heat loss — or nothing), and fits

    code = a + b·t + cP·P_lag + cX·X_lag

— an ageing slope, a pressure coefficient and a coefficient for the second
input, both inputs through a first-order lag (`HM TAU`, 120 min by default: an
oven answers its surroundings over hours, not seconds). The fit forgets with a
memory of `HM MEM` hours (48). A term whose input has not moved enough to be
measured (0.3 hPa, 0.2 °C or 1 mA) stays out, and so does a sensor that is not
fitted; once `CT` has given the gain per LSB, so does a term whose coefficient
no oscillator has (over 1e-8 per day, 1e-9 per hPa, 1e-8 per °C or mA). Without
`CT` — its gain still at the compiled value — the model has no gain: no such
bounds, a holdover's total move capped at 2000 LSB instead of 1e-8 of frequency,
and expected errors in LSB·h instead of µs. A minute in which an input jumps
more than weather can (2 hPa, 2 °C or 20 mA) is not used, and nothing at all is
learned in test mode (4.10), nor for half an hour after it or after a holdover:
until then the code is the loop taking the time error back, not the oscillator's
need.

**Why pressure.** On Dan Wiering's board (build 71, 95 h in lock) the code
followed the barometer more closely than anything else: r = −0.90, and −0.92
in the 8–16 h band, where the atmosphere's 12-hour tide lives and temperature
has little power — about −3…−6 LSB per hPa, of the order of 1e-11 per hPa. An
ageing line fitted without it did worse than a frozen DAC (4.1 against 2.1 µs
rms after 24 h): a straight line through one or two days of weather is not
ageing.

**When it steers.** `HM 1`, the default, steers a holdover only once the model
has learned 24 h in lock **and** its own virtual holdovers have beaten a frozen
DAC. Every 3 h in lock it starts one: the code it would have written and the
code the firmware used to hold are both integrated against the code the loop
actually wrote, and after 2, 6, 12 and 24 h each gives a time error. Those are
this board's measured holdover figures, and `HM` lists them. Whatever stops the
learning — a lost lock, a holdover (`MH` too), test mode, a calibration, another
algorithm — cuts a running one short; `HM` counts those. The test is the 6 h
figure, over at least four of them, and the 12 h and 24 h figures as soon as
there are three and two; the 2 h figure, where both are small and noisy, is not
part of it. `HM 2` steers as soon as 24 h are learned; `HM 0` freezes every
holdover on algorithms 10–13, as before (algorithm 9 keeps its own). A holdover
it does not steer says why:
`Holdover: DAC held where the loop left it (model still learning: 5.2 h of 24)`.

In a steered holdover the model writes the DAC once a minute, through the fine
path, and prints the expected time error at the start and every hour after. It
tells the loop of every move as it makes it, so that when the holdover ends
algorithms 10 and 11, whose targets are absolute codes, carry on from where the
model left the code instead of putting back the code from before the holdover.
(In `tools/loopsim`, a 6 h holdover on the 29.09 plant: without that hand-over,
algorithm 11's first second moved the DAC back by 6.1 LSB and doubled the worst
phase of the hour after.) Something else writing the DAC (`SP`, a sweep), a
calibration, `HM 0`, another algorithm, test mode (`TEST ON`, 4.10), or an input
that jumps in a minute (a sensor failed to a constant) stops the steering and
leaves the DAC where it is. A move of the span jumper or another DAC path makes
the model start again, because its codes meant something else; it lives in RAM,
so a reboot does too.

**What to expect.** Dan's log, replayed through the firmware's own model
(holdovers started every 30 min after 48 h of learning; time error in µs, rms
/ worst):

| after | frozen DAC (up to build 71) | the model |
|---|---|---|
| 2 h | 0.05 / 0.12 | 0.03 / 0.11 |
| 6 h | 0.30 / 0.57 | 0.20 / 0.58 |
| 12 h | 0.79 / 1.76 | 0.44 / 1.18 |
| 24 h | 2.09 / 4.79 | 0.87 / 1.96 |

For comparison, the data sheets: Trimble Thunderbolt ±1 µs in 2 h, HP 58503B
< 8.6 µs in 24 h, a Fury with a DOCXO < 7 µs in 24 h. The 24-hour starts
overlap, so this is in effect one independent day; your own board's figures
are in `HM` after two or three days.

**Measuring a holdover.** What counts is the time error against a reference
that does not drift itself. With a rubidium or a second GPSDO and TimeLab (or
any phase logger): lock for at least two days, note what `HM` expects, then
`MH` (or unplug the antenna) for 24 h with the phase logged, and `MD`. The
phase after 2 h and after 24 h is the number to put beside the table above and
beside the data sheets. `HM 0` before the `MH` gives the frozen-DAC figure on
the same board, for the A/B.

### 4.8 The receiver: integrity, masks, delays, systems — `GI` `GE` `GC` `CD` `GNSS` (build 72)

**Integrity.** Every 10 s the firmware asks the receiver for its antenna
supervisor (open or short), its jamming monitor (its CRITICAL state is the
fault; WARNING is only shown) and, where it has one, its spoofing detector
(`MON-HW`; on a ZED-F9T `MON-RF`, every RF block; `NAV-STATUS`). `GI` shows
what it said. A fault counts from the second report in a row that shows it
until a minute after the last one, and is announced:
`GNSS integrity: antenna fault (open or short) - reported only (GI to act on it)`.
With `GI ANT JAM SPOOF` — any of them, or `GI ALL` — the chosen faults also
**start a holdover**, exactly as a lost fix does, and it ends the same way: an
unbroken 10 s of fix and pulse without the fault
(`GNSS integrity fault gone — auto-holdover disengaged`). An open antenna, a
jammer or a spoofer can leave the fix and the pulse looking perfectly healthy.
`GI 0`, the default, reports and does nothing else.

What a receiver can tell depends on the receiver: the antenna supervisor needs
the detection circuit (on a LEA-M8T module it is there; a NEO-M8T needs it
outside), the jamming *state* comes from the receiver's interference monitor
(`CFG-ITFM` in u-center; where it is off, the state reads unknown — the
indicator works regardless), and a spoofing detector is in newer M8 firmware
and in the F9T. A receiver that cannot tell says "not supervised" or "no
monitor", and that is never a fault. A message a receiver never answers is
asked once in fifteen minutes after three tries.

**Masks.** `GE <deg>` sets the elevation mask (the boot configuration has
always set 5°); `GC <dBHz>` the C/N0 a satellite must reach to be used at all
(the receiver's `minCNO` — not NAV5's threshold, which only decides whether a
fix is attempted). Low and weak satellites are where multipath lives, and
multipath is what the GPS side contributes at 10⁴ s and beyond. 10–15° and
25–30 dBHz are reasonable places to start, but it is an experiment: compare the
ADEV at 10⁴ s over several days for each setting. `GE OFF` / `GC OFF` give the
receiver back the values it had at boot.

**Delays.** `CD <ns> [<user ns>]` sets the antenna cable delay (and a user
delay for the rest of your signal path). The receiver moves its pulse by it and
the loop follows, so it changes the time of the PPS, not its frequency: it
matters only if you use the PPS as time (NTP, time-stamping). Set it once,
before a run — a change is a phase step the loop then has to walk out. Coax
delays about 5 ns per metre (RG58, velocity factor 0.66). After the receiver
itself has lost power it gets them again only once its survey-in is over (the
firmware does not talk to it during one): the PPS then steps by them, once.
Section 4.9 shows how to put the picDIV's 1PPS on UTC with it.

**Systems.** `GNSS GPS,GAL,QZSS` (any of `GPS GAL GLO BDS QZSS SBAS`; GPS is
always kept) chooses the constellations. An M8T runs at most three of GPS,
Galileo, GLONASS and BeiDou at once and refuses more; a LEA-6T has no
`CFG-GNSS`, so `GNSS` is refused there. The receiver may restart its tracking
for it, and a survey-in may start again, so systems it already runs are not
sent a second time. `GNSS OFF` gives it back what it had.

**Signals (build 75).** An F9 tracks each system in two bands — L1 and L2 on a
ZED-F9T-00B, L1 and L5 on an L1/L5 one such as the ZED-F9T-10B — and `GSIG`
chooses the signals one by one. `GSIG L1` keeps every system's L1 signal alone;
`GSIG L1L2` adds the L2 band: GPS and QZSS L2C, Galileo E5b, BeiDou B2I, GLONASS
L2OF; `GSIG L1L5` the L5 band: GPS and QZSS L5, Galileo E5a, BeiDou B2a. Signals
can also be named as `GI` lists them — `GSIG GPS L2C, GAL E5B, QZSS L1S`, or
`GSIG GPS_L2C,GAL_E5B` — and added to a band: `GSIG L1L2 QZSS L1S`. Every
system's L1 signal (GPS and QZSS L1C/A, Galileo E1, BeiDou B1I, GLONASS L1OF) is
always kept: a band is never switched on without it. SBAS L1C/A and QZSS L1S,
which augment the others, are sent only when named, and otherwise stay as the
receiver has them — a timing receiver comes with SBAS off. The firmware reads
which of these keys the receiver has, a band at a time, and writes only those;
`GI` shows what the receiver runs and, under it, what it has but does not run.
Any change of a signal resets the receiver's GNSS subsystem — its tracking
starts again, and a survey-in may as well — so nothing is sent when nothing
differs. BeiDou B1C and NavIC L5, which `GSIG` does not name, stay as the
receiver has them; a u-blox 6, 7 or 8 has no per-signal keys and is sent none.
`GSIG OFF` gives the receiver back what it had.

Nothing is written to the receiver unless you set it: with none of these set,
it keeps exactly the configuration it had. What you set goes into the
receiver's RAM and is applied again at every boot. Legacy receivers (LEA-6T,
M8T) get `CFG-NAV5` (the elevation alone, through its mask) and `CFG-NAVX5` /
`CFG-TP5` / `CFG-GNSS`, read, changed and written back; a ZED-F9T, which
refuses those, gets `CFG-VALSET`. The firmware tries the first, falls back to
the second and says, setting by setting, which it used; `GI` shows the
receiver's values beside yours. All of it is auto-saved (`ES GNSS`), and `ER`
sends the receiver whatever the recalled settings change.

A receiver that took no UBX command at boot — a clone under
`GPSDO_FAKE_UBLOX`, or one that did not answer the baud probe — is sent nothing
at all from here, not even the polls, and `GI` says so. "The receiver's own" is
what it reported the first time after this boot: if the board restarts while
the receiver stays powered, the receiver still holds your values and they
become "its own" — power the whole board off and on, or restart the receiver
with `GR`, before an `OFF` to get its defaults back.

**Dual band.** A ZED-F9T receives L1 together with L2 or L5, and with both it
removes the ionosphere's delay itself — the largest single-frequency error
over a day, exactly where the GPS branch of the ADEV lies. `GI` says "2 RF
blocks: dual band" when that is what the receiver reports. On Dan's board the
thermal phase effect is of the same order, so change one thing at a time and
compare the ADEV over several days. (The holdover model is not one of those
things: it acts only in a holdover and leaves the locked loop alone.)

**Survey-in limits.** `SVT <s>` and `SVA <m>` (build 72) set the two limits a
survey-in runs to, which were compiled in until now: the minimum time, from 10 s
to a day (the build's `GPSDO_SVIN_MIN_SECS`, 300 s), and the 3D accuracy, from
1 cm to 100 m to the millimetre (`SVA 1.5`; the build's `GPSDO_SVIN_ACC_LIMIT`,
5 m). A u-blox receiver ends a survey when both are met; `DEF` goes back to the
build's value. A survey under way keeps the limits it was started with, and so
does the firmware's monitor of it: the new ones go to the receiver with the next
survey — a `GR`, or a boot after the receiver has lost power. A `GR` starts one
even on a receiver that kept Time Mode through the reset, once `SVT` or `SVA`
has changed since its survey (build 74). Without an argument `SV`, `SVT` and
`SVA` report the survey: on or off, the limits and whether they are the build's,
and where it stands (`now: surveying, 123 s, 7.210 m`,
`now: Time Mode (time-only fix)`). They are saved with the receiver group
(`ES GNSS`, auto-saved).

A longer survey gives a better fixed position, at a price: until it ends the
receiver is in navigation mode, its PPS is noisier, and the firmware does not
talk to it — the integrity polls and the settings above wait for its end, or for
the monitor's own limit of three times `SVT`, at least 10 minutes.

**Restart.** `GR` restarts the receiver and sets it up again: a hot start, or
with `GR WARM` without its ephemerides and with `GR COLD` without anything it
knew (u-blox's advice after switching a system off). It is a controlled software
reset (UBX-CFG-RST), after which the receiver runs the configuration it keeps in
its own storage, at its own baud rate, with nothing this firmware wrote to it.
So the GPS task does again what it does at boot — the baud probe, the NMEA,
stationary mode, 38400, TIM-TP — then reads the receiver and writes `GE` `GC`
`CD` `GNSS` back, asks for its integrity, and last starts a new survey-in (with
`SV 1`) with `SVT` and `SVA` as they are then: after the systems, whose change
can restart its tracking. What the receiver says after the reset decides whether
it needs one (build 74): a LEA-6T or LEA-M8T loses the Time Mode this firmware
set in its RAM and gets a survey; one that keeps Time Mode through the reset — a
ZED-F9T does, and so does any receiver with Time Mode saved in its own storage —
reports a time-only fix and keeps it
(`ZED-F9T: already in Time Mode (time-only fix) - not restarting it`), unless
`SVT` or `SVA` has changed since its survey: then it is surveyed to the new
limits, an F9 taken out of Time Mode first, and the new survey is followed once
the receiver shows it running: its first answers can still carry the finished
one's flags (build 75). Until build 74 the check also went by the GPS task's
flags, still at their state from before the reset, and took a receiver
navigating after it for one in Time Mode. The loop holds over from the moment
`GR` is typed (`GNSS receiver restart — auto-holdover engaged`) until the
receiver has been set up again, and comes back as after a lost fix, on 10 s of
clean reference. The console says each step and ends with
`GNSS restart: done in 9 s`; the frequency averages start again. `GR` is refused
during a calibration and while the GPS tunnel is open. A receiver that has taken
no UBX command since boot is set up again without the reset, which also finds
one that did not answer at boot.

**When the receiver loses its settings.** All of the above lives in the
receiver's RAM: the NMEA the firmware turns off, stationary mode, 38400, TIM-TP,
Time Mode, `GE` `GC` `CD` `GNSS`. A receiver that restarts by itself — a dip in
its supply, its own watchdog — comes back on what it keeps in its own storage,
and until build 72 nothing told the firmware so. On Jaroslaw's bench one did,
88 s after power-on, and the night ran in navigation mode without qErr, at five
times the phase noise of Time Mode. Three signs tell it now: the survey-in it
was running stops without a position; its uptime, asked every 10 s, goes back;
or no NMEA sentence comes for 10 s — it came back at the baud rate it keeps, or
it is gone. The console says which
(`GNSS: the receiver has lost its settings - …`), and the firmware sets it up
again as a `GR` does, without the reset: the baud probe, which finds it at
whichever of 9600, 19200, 38400, 57600 and 115200 it came back at, the NMEA,
stationary mode, 38400, TIM-TP, `GE` `GC` `CD` `GNSS`, and a new survey-in
unless it reports a time-only fix (changed `SVT` / `SVA` then wait for a `GR`),
the loop holding over meanwhile; then `GNSS: set up again in 21 s`. Not during a
calibration, which needs the pulses: it waits for the end. Not twice within
10 minutes: a receiver that keeps restarting is not kept in set-ups, and one
that has gone is looked for again 10 minutes later, and so on until it is back.
The report (`GI`, `SV`) says when it last happened and why
(`set up again (lost settings): last 3 min ago, …`). If you see it, look at the
receiver's supply first.

**Identity.** At boot — before the survey-in — and after a `GR` or a set-up the
firmware asks the receiver for `MON-VER`, and what it says decides the survey-in
(build 72). Only a receiver that takes one is sent it: a timing receiver
(firmware `TIM …`, or `FTS …` on a LEA-M8F), or a ZED-F9P (`HPG …`), which
surveys in for a base station; a u-blox 6 names no firmware, so it is sent
`CFG-TMODE`, and taken for a navigation receiver if it refuses that and reports
no survey. And only in its own generation's message: `CFG-TMODE` to a u-blox 6,
`CFG-TMODE2` to an M8, `CFG-VALSET` to an F9 or later; one that does not answer
`MON-VER` is sent the three in turn, as before. The boot says it in one line
(`GPS: receiver LEA-M8T-0, firmware TIM 1.10 - u-blox M8, a timing receiver`),
and `GI` shows the model, firmware and protocol
(`receiver LEA-M8T-0, firmware TIM 1.10, protocol 22.00`) with its software and
hardware versions. `GI` — and `GE`, `GC`, `CD` and `GNSS` without an argument —
ends with the survey-in, the last restart and the last set-up after lost
settings.

**In the tuner** the GNSS tab has all of this: the settings,
**Send and restart**, and what the module says (Part 8.3).

### 4.9 The build 72 commands by example — and the 1PPS output against UTC

Sections 4.7 and 4.8 say what the new commands do. This one shows what you
type and what comes back, and ends with the question the delays are there
for: is the picDIV's 1PPS a UTC second, and how is it made one.

The answers below are the firmware's own text, taken from its code running on
a PC against a simulated oscillator and a simulated LEA-M8T (the host tests in
`tools/hosttests`). The layout is what a board prints. The numbers are a
simulation's: its oscillator follows the model exactly, so the model's errors
are far smaller than a real board will show — Dan's replay in 4.7 is the
realistic picture. Lines you type are marked `>` here, `...` stands for lines
left out, and every command that changes a setting also answers
`[auto-saved: HM]` or `[auto-saved: GNSS]`.

**1. Watching the model learn — `HM`.** There is nothing to switch on: with
one of algorithms 10–13 in lock the model learns by itself. On the first day:

```
> HM
Holdover model: HM 1 (auto: steers once its virtual holdovers beat a frozen DAC)
  state LEARN - learned 6.0 h in lock (used after 24 h); memory 48 h, input lag 120 min
  inputs: ageing on, pressure on, second input BMP
  lagged now: pressure 1011.74 hPa, BMP 30.37 C
  fit (pressure), residual 0.66 LSB rms:
    pressure  -4.130 LSB/hPa  = -1.03e-11/hPa
  virtual holdovers: 0 started, 0 cut short (lost lock, holdover, test or calibration)
```

`LEARN` means fewer than 24 h in lock. A holdover now leaves the DAC where the
loop left it and says so: `Holdover: DAC held where the loop left it (model
still learning: 6.0 h of 24)`. The fit holds only the pressure term so far; a
term joins once its input has moved enough to be measured. After two or three
days:

```
> HM
Holdover model: HM 1 (auto: steers once its virtual holdovers beat a frozen DAC)
  state READY - learned 59.8 h in lock (used after 24 h); memory 48 h, input lag 120 min
  inputs: ageing on, pressure on, second input BMP
  lagged now: pressure 1006.58 hPa, BMP 26.69 C
  fit (ageing, pressure, BMP), residual 0.37 LSB rms:
    ageing    -9.527 LSB/day  = -2.38e-11/day
    pressure  -4.907 LSB/hPa  = -1.23e-11/hPa
    BMP       1.964 LSB/C  = +4.91e-12/C
  virtual holdovers: 12 started, 0 cut short (lost lock, holdover, test or calibration)
    after  2 h: model +-0.001 us, frozen DAC +-0.032 us  (12)
    after  6 h: model +-0.012 us, frozen DAC +-0.248 us  (10)
    after 12 h: model +-0.046 us, frozen DAC +-0.883 us  (8)
    after 24 h: model +-0.053 us, frozen DAC +-1.038 us  (4)
```

Read it from the top. `READY`: it has learned its 24 h and its virtual
holdovers have beaten a frozen DAC, so the next holdover is steered (`CHECK`
in that place means learned, but not yet shown to be better). The fit lines
give each coefficient in LSB and, once `CT` has run, as a fractional
frequency. The table is this board's own holdover record: after each horizon,
the time error the model would have left against the one a frozen DAC would
have, and in brackets how many virtual holdovers that is the rms of.

**2. A holdover the model steers — `MH` … `MD`.**

```
> MH
Switching to Holdover Mode (manual)
Holdover: the model steers the DAC (ageing, pressure, BMP; learned 59.8 h). Expected time error +-0.00 us at 2 h, +-0.05 us at 24 h (frozen DAC: +-1.04 us)
Holdover 1h00m: the model has moved the DAC -1.91 LSB; expected time error +-0.00 us
Holdover 2h00m: the model has moved the DAC -3.39 LSB; expected time error +-0.00 us
> HM
  ...
  IN HOLDOVER 2h29m, the model steering: moved -3.99 LSB so far
    expected time error now +-0.00 us (1 sigma)
> MD
Switching to Disciplined Mode
Holdover over after 2h30m: the model moved the DAC -3.99 LSB; the loop takes over from there
```

The first line says which terms steer and what to expect; one line an hour
follows; `HM` shows the holdover in progress, and the last line the total move
handed back to the loop. For half an hour after it `HM` shows
`learning paused for 29 min more: after a holdover or a test the loop is still taking the time error back`.
For an A/B on the same board, type `HM 0` before the next `MH`: that holdover
freezes the DAC, as every build before 72 did.

**3. Changing what the model learns from.** Each of these that changes a
value starts the learning again — 24 h before the next `READY`:

| You type | What it does | When |
|---|---|---|
| `HM X LM75` | takes the LM75 as the second input | it sits nearer the oscillator than the BMP280 |
| `HM X INA` | takes the INA219's current | it measures the oven's supply, and so the oven's own heat loss |
| `HM X OFF` | ageing and pressure only | no temperature input you trust |
| `HM TAU 180` | lags the inputs by 3 h instead of 2 | a heavy enclosure: the surroundings reach the oven slowly |
| `HM MEM 72` | remembers 72 h instead of 48 | a calmer fit, slower to follow a real change |
| `HM P 0` / `HM A 0` | leaves the pressure / the ageing term out | to see what that term is worth on your board |
| `HM RESET` | forgets everything | the board moved, or its enclosure or supply changed |

`HM 2` steers as soon as 24 h are learned, without waiting for the virtual
holdovers; `HM 1` goes back to the default.

**4. What the receiver says — `GI`.** With nothing set:

```
> GI
GNSS integrity: receiver u-blox 6/7/8 (CFG-NAV5/TP5)
  receiver LEA-M8T-0, firmware TIM 1.10, protocol 22.00
  software EXT CORE 3.01 (111141), hardware 00080000 (MON-VER)
  antenna OK (powered), jamming ok (indicator 9/255), noise 0, AGC 0/8191
  from MON-HW, 5 s ago
  spoofing: none indicated
  faults now: none
  start a holdover on (GI): nothing - report only
  masks (GE/GC): elevation receiver's own, C/N0 floor receiver's own
    the receiver now: elevation 5 deg, C/N0 floor 6 dBHz
  delays (CD): receiver's own
    the receiver now: cable 50 ns, user 0 ns
  systems (GNSS): receiver's own
    the receiver now: GPS+QZSS+SBAS
  signals (GSIG): receiver's own
```

The first line names the family of messages the receiver takes: from its
MON-VER, the two lines under it, or from its answer to the first setting; with
neither it reads `receiver generation not known yet`. Until you set something
the firmware writes nothing to the receiver. Under each of your settings stands
what the receiver holds now, so a setting that did not arrive shows at once.

**5. A holdover on an antenna fault — `GI ANT`.** Choose the fault, then
unscrew the antenna to see it work:

```
> GI ANT
  ...
  start a holdover on (GI): ANT
  ...
  [auto-saved: GNSS]
GNSS integrity: antenna fault (open or short) - starts a holdover (GI)
GNSS integrity fault — auto-holdover engaged
> GI
GNSS integrity: receiver u-blox 6/7/8 (CFG-NAV5/TP5)
  antenna OPEN (powered), jamming ok (indicator 9/255), noise 0, AGC 0/8191
  from MON-HW, 4 s ago
  spoofing: none indicated
  faults now: antenna
  ...
GNSS integrity: antenna fault (open or short) - gone for a minute
GNSS integrity fault gone — auto-holdover disengaged
```

The fault counts from the second report in a row and for a minute after the
last one; the holdover then ends as one after a lost fix does. `GI ALL` adds
jamming and spoofing; `GI 0` goes back to reporting only.

**6. Masks — `GE`, `GC`.**

```
> GE 12
GE: sending the elevation mask to the receiver
  [auto-saved: GNSS]
GNSS: elevation mask 12 deg - set (CFG-NAV5)
> GC 28
GC: sending the C/N0 floor to the receiver
  [auto-saved: GNSS]
GNSS: elevation mask 12 deg - set (CFG-NAV5)
GNSS: C/N0 floor 28 dBHz - set (CFG-NAVX5)
```

The two masks are sent together, so the second command confirms both. The
first line of each answer is the command's; the `GNSS:` lines come a moment
later, when the receiver has acknowledged, and say which message it took.
`GE OFF` and `GC OFF` give the receiver back what it had at boot.

**7. Constellations — `GNSS`.**

```
> GNSS GPS,GAL
GNSS: sending the systems to the receiver (an M8T runs at most three at once)
  [auto-saved: GNSS]
GNSS: systems GPS+GAL - set (CFG-GNSS)
GNSS: the receiver may restart its tracking for this; a survey-in may start again
```

Ask an M8T for four major systems and the answer is `GNSS: systems
GPS+GAL+GLO+BDS - the receiver did not take it`; it keeps what it had.

On a ZED-F9 the signals as well — `GSIG`. Its L1 band alone:

```
> GSIG L1
GSIG: sending the signals to the receiver (each system keeps its L1)
  [auto-saved: GNSS]
GNSS: signals GPS L1CA, GAL E1, GLO L1, BDS B1, QZSS L1CA - set (CFG-VALSET)
GNSS: the receiver restarts its tracking for this; a survey-in may start again
> GI
  ...
  signals (GSIG): GPS L1CA, GAL E1, GLO L1, BDS B1, QZSS L1CA
    the receiver now: GPS L1CA, GAL E1, GLO L1, BDS B1, QZSS L1CA, SBAS L1CA
    also on the receiver, off: GPS L2C, GAL E5B, GLO L2, BDS B2, QZSS L1S+L2C
```

A list too long for a line goes on under its start. `GSIG L1L2` puts the L2 band
back, `GSIG OFF` what the receiver had; on a LEA-6T or an M8T the answer is
`GNSS: signals (GSIG) - only a Gen9 receiver has them: nothing sent`.

**8. The 1PPS output and UTC — `CD`.** The picDIV's 1PPS is tied to UTC but
does not fall on it: it carries a constant offset of about a microsecond, and
`CD` can take it out. Where the offset comes from:

- **The detector.** On algorithms 10–13 the ramp charges from the receiver's
  PPS edge to the picDIV's, so the picDIV's edge has to come after the
  receiver's. The loop holds it at the detector's operating point
  (`zero_offset` in `LL`, about 1.85 V), and on a ramp with τ = R8 × C13 ≈ 1 µs
  that is about 1 µs later. The exact figure follows R8 × C13 on your board.
- **The antenna cable.** About 5 ns per metre, until you give it to `CD`.
- **The receiver.** Its own pulse keeps UTC to some tens of nanoseconds
  (u-blox quotes 30 ns rms for a LEA-6T), and nothing in the firmware improves
  on that. Whether its time pulse runs on the GPS or the UTC grid makes no
  difference to the edge: the two differ by whole seconds.

The loop holds the offset still, so it is a constant and not a wander. That is
true of the phase-detector algorithms only:

| Algorithms | The picDIV's 1PPS |
|---|---|
| 10–13 (phase detector) | a constant ≈ 1 µs after the receiver's PPS |
| 4, 5, 7 (PLL on the counter; 8 near lock) | stays where the arm landed it, somewhere in a window of about 450 ns |
| 0, 3, 6 (FLL; 8 on a large error) | drifts slowly away from GPS — re-arm with `AP` |

The detector itself cannot be set to zero, because the charge pulse needs a
width. So the offset is taken out in front of it: the receiver is told to send
its pulse early by the same amount, and the loop, following the pulse, puts
the picDIV's edge on the second.

1. **Find which way your receiver counts the user delay.** u-blox's interface
   description does not say, and its timing application note implies that a
   positive value makes the pulse *later*. With the loop locked, type
   `CD <cable> 200` and watch `Vphase` and `dph` in the report for the next few
   seconds. The ramp runs from the receiver's edge to the picDIV's: if they
   step **up**, the receiver's pulse moved earlier and positive is the sign
   you want; if they step down, you want negative. Put it back with
   `CD <cable> 0` and let the loop settle.
2. **Measure the offset.** In lock, with a two-channel scope or a time
   interval counter: from the rising edge of the receiver's PPS to the rising
   edge of the picDIV's 1PPS, both taken at the board. Without an instrument,
   R8 × C13 is the estimate (1.85 V is 63 % of the ramp's ceiling, one time
   constant), as good as the two parts' tolerance.
3. **Set it once.** `CD <cable ns> <user ns>`: the cable is its length × 5 ns,
   the user delay is the measured offset with the sign from step 1.
4. **Let it pull in again.** The step is a microsecond, off the detector's
   ramp, so expect the loop to lose lock, arm the picDIV again and pull in, as
   after any such step. The interval you measured in step 2 comes back
   unchanged, because it is the detector's; what has moved is both edges,
   together.

Step 3 for 5 m of RG58 and 1040 ns measured, on a receiver where positive is
earlier:

```
> CD 25 1040
CD: sending the delays to the receiver - the PPS moves by the change,
    and the loop follows it: set it once, not in the middle of a run
  [auto-saved: GNSS]
GNSS: antenna cable delay 25 ns, user delay 1040 ns - set (CFG-TP5)
```

`GI` then shows `delays (CD): cable 25 ns, user 1040 ns` and, under it, what
the receiver holds.

What is left afterwards is the receiver's own accuracy and the error of your
measurement. `CD OFF` gives the receiver back the delays it had at boot. On
the counter algorithms (0–9) only the cable delay means anything: there is no
fixed detector offset to take out.

### 4.10 Test mode — `TEST` (build 72)

Some measurements need the loop out of the way: the span of the EFC — how far
the DAC pulls the oscillator, and where 10 MHz sits in it — the frequency at a
few chosen codes, the detector's answer to a step watched on a scope. The loop
fights every one of them: whatever `SP` sets, its next steps pull the frequency
back to 10 MHz. `TEST ON` turns the loop off and gives you the DAC; `TEST OFF`
gives it back to the loop.

While test mode is on:

- **No loop steers** — neither the algorithm in use nor the holdover model,
  which prints `Holdover model: steering stopped (test mode); …` if it was
  steering a holdover; a holdover that begins during the test is held
  (`Holdover: DAC held where it is (model: test mode)`). The DAC stays on its
  code until you move it with `SP`, `up1`/`up10` or `dp1`/`dp10`, and each
  accepted `SP <n>` answers
  `[test mode - TEST OFF puts back the code the test began at]`.
- **Nothing is written to the flash.** A command that would write it is refused
  before it changes anything, with
  `…: not in test mode - it writes to the flash (TEST OFF first)`: `ES`, `EE`,
  `EL`, `CR`, `LRN R`, `SPAN CLR`, and every setting that saves itself when
  given a value — `TZ`, `TO`, `LT`, `WU`, `SPL`, `SV`, `SVT`, `SVA`, `PO`, `AO`,
  `DV`, `AV`, `VS`, `BL`, `HM` with any argument but `RESET`, `GI`, `GE`, `GC`,
  `CD`, `GNSS` and algorithm 13's `KR`, `KQ`, `KT`, `KC` and `KF`. Without an
  argument they report as always. The calibrations `C`, `CT` and `LC` are
  refused too, as they would take the DAC from you:
  `…: not in test mode - a calibration moves the DAC itself (TEST OFF first)`.
  What lives in RAM until `ES` — gains, `LA`, the loops' parameters, the output
  path — can still be changed and stays after the test; the reply then says
  `run 'ES …' after TEST OFF to keep it`. The live data are not saved, a
  calibration that asks to start by itself (a span move's `CT`) waits for the
  end of the test, and so does the move of the span jumper itself. Beneath all
  that, the flash ring refuses every write while the test lasts.
- **Every display says so.** The TFT's status bar turns magenta with
  `TEST MODE  LOOP OFF`, and the frequency digits never turn green — no loop, no
  lock; the OLED blinks `T` at the right edge of the PWM row, the LCD `TST`; the
  LED clock shows `tESt`; the report has `TEST` in the trend's place, and the
  tuner's state label reads `TEST`, in red. Only the board's LEDs show nothing
  of it.

`TEST OFF` puts back the code the test began at, to the last of its 24 bits, and
the loop takes over from it as after a holdover. The frequency averages start
again, and the loop's first step comes once the 100 s average is full of the
restored code; until then the trend shows nothing (`___`, the tuner's
`state: -`). In a holdover that goes on, the holdover model decides again
whether to steer, as at a holdover's start. The model learns nothing during the
test (`HM` says `learning off: test mode …`), nor for half an hour after it.
Test mode lives in RAM: a reboot ends it, and the board starts from its stored
code as always. `TEST ON` is refused while a calibration runs or waits to start
(`TEST: not during a calibration`), during the OCXO warm-up
(`TEST: not during the OCXO warm-up`) and in the moment a save asked for just
before is still under way
(`TEST: a save to the flash is under way - try again`). Test mode has no time
limit — it lasts until `TEST OFF`. `TEST` alone says whether it is on, for how
many minutes, and where the DAC is.

The EFC's span by hand, near the two ends of the DAC (the lines you type are
marked `>`, and `...` stands for the reports in between):

```
> TEST ON
TEST: test mode ON - the loop is off, the DAC holds 31850
  SP, up and dp move it, and nothing is written to the flash. TEST OFF
  puts this code back and turns the loop on again.
> SP 1000
PWM set: 1000
  [test mode - TEST OFF puts back the code the test began at]
> F
Ring buffers flush requested
...
> SP 64000
PWM set: 64000
  [test mode - TEST OFF puts back the code the test began at]
> F
Ring buffers flush requested
...
> ES
ES: not in test mode - it writes to the flash (TEST OFF first)
> TEST
TEST: on for 12 min - the DAC at 64000, 31850 before the test; nothing written to the flash
> TEST OFF
TEST: test mode OFF after 14 min - the DAC back at 31850, the loop on
```

`F` after each `SP` starts the averages again, so that the next `10s:` and
`100s:` figures (Part 6) are the new code's alone. Every minute away from 10 MHz
moves the 1PPS against GPS, so on algorithms 10–13 expect the loop to arm the
picDIV again and pull in after `TEST OFF`, as after any step.

## Part 5 — Displays: what every field means

Several displays can run at once (I2C + SPI don't conflict). All show the same
truth, at different levels of detail.

### 5.1 The TFT (480x320 or 320x240)

```
y=  0..23   header bar: "GPSDO v1.10"   CPU 58%   LMT 14:32:45 Thu
y= 30..62   FREQUENCY — big digits, colour-coded
y= 70..151  info grid, two columns
y=156..195  sensor row
y=204..239  status bar
```

The `CPU 58%` in the header bar is the total processor load, always on (the
measurement runs in the uptime task; `TL` on the serial line adds the
per-task breakdown). It appears from the second second after boot — the
100-second averaging window has no verdict yet.

**The big frequency number's colour is the one-glance health check:**

| Colour | Meaning |
|---|---|
| **green** | locked (for 10/11: trend `LOCK`; for 12 also during `CORR`/`ZC` — a correcting loop is a healthy loop) |
| white | adjusting — or test mode (4.10), where no loop runs |
| orange | holdover |
| red | no signal / no fix |

While boot procedures run, the number is replaced by orange countdowns:
`Survey <s> ±<m>`, `OCXO warmup <s>`, `Tune <s>` (CT), `LTIC cal <s>` (LC),
`Calibrate <s>`.

**Info grid:** left column — UTC time + weekday, date, uptime (counted from the
GPS 1PPS, so it doesn't drift), `Algo: n <trend>`, `PWM:` code + `Vct:` control
voltage. Right column — `Sat:` count + `HDOP:` (or `HDOP: TIME` after survey-in
— that word is *good*, it means fixed-position time mode), `Lat:`/`Lon:` (6
decimals), `Alt:` + `qErr:` (the sawtooth value being subtracted), `INA:` supply
volts and current. Sensor row: `BMP:` temperature + pressure, `AHT:` temperature
+ humidity, `Vph:`/`dph:` detector voltage and derived phase in ns (`ovf` = ramp
outside its valid band), `Vcc:`/`Vdd:` rails.

**Status bar (colour-coded background).** Green means one thing only: the
control loop has converged, on the same verdict that colours the frequency
digits above it — the band and the digits cannot disagree.

| bar | colour | what it means |
|---|---|---|
| `DISCIPLINED  FIX OK` | green | fix good, loop locked |
| `ACQUIRING  FIX OK` | orange | fix good, loop working but not there yet; after a reset also the first ~100 s, before any loop starts |
| `OCXO WARMUP` | orange | the oscillator is not yet worth judging |
| `CALIBRATING` | orange | `C`, `CT` or `LC` is deliberately moving the output |
| `HOLDOVER (manual)` | orange | frozen by `MH` |
| `HOLDOVER (fix lost)` | red | the fix went away, and the loop froze itself |
| `HOLDOVER (1PPS lost)` | red | the fix is there, but the 1PPS was missing for 10 s (build 68) |
| `HOLDOVER (integrity)` | red | a GNSS integrity fault, of those chosen with `GI` (build 72) |
| `HOLDOVER (GNSS restart)` | red | the receiver is being restarted (`GR`) or set up again after losing its settings; ` SURVEY` is not added to it |
| `HOLDOVER (fix back)` | red | all of it is back: the 10 s of clean reference before the loop takes it again |
| `WAITING FOR GPS FIX` | red | nothing to discipline against |
| `TEST MODE  LOOP OFF` | magenta | test mode (`TEST`, build 72 — 4.10): the loop is off and the DAC yours; outranks every other state |

An automatic holdover names its cause (build 74); up to build 73 the bar said
`HOLDOVER (fix lost)` for each of them, even during a `GR`.

` SURVEY` is appended while a survey-in goes on past the firmware's own wait for
it (`continuing anyway`, 3.1), until the receiver reaches Time Mode; before that
the frequency line shows `Survey …s +/-…m` (below a metre: `+/-…mm`) instead.
Green is deliberately slow to arrive and quick to leave: the loop's verdict is a
one-second thing that can flicker on a single count of counter wobble, so the
bar wants five consecutive seconds of lock before it turns green and two of loss
before it gives it up.

After a reset the bar stays orange for a while even with the OCXO warm and the
receiver already in Time Mode. No loop steers until the first 100 s frequency
average is in — the DAC holds the code recalled at boot meanwhile — and green
comes five seconds after the loop has locked: with algorithm 13, about 1 min
45 s after the reset.

### 5.2 The OLED (128x64) — two pages, flipping every 10 s

Page A (GPS): local time, frequency, Lat/Lon/Alt+Sats, uptime, UTC+AHT
temperature, PWM + trend (a blinking `H`/`A` at the right edge = manual/auto
holdover, `T` = test mode). Page B (sensors): BMP/AHT/INA rows, Sat+HDOP, UTC.
During procedures the frequency row shows `F SVIN <s>s <m>m`, `F WARMUP <s>s`,
`F CAL <s>s` instead.

### 5.3 The 20x4 LCD

Line 0 frequency; line 1 UTC + uptime days; line 2 rotates every 10 s
(coordinates / sats+HDOP / AHT / INA / BMP); line 3 PWM + Vctl + trend with
blinking holdover marker (`TST` in test mode).

### 5.4 The LED clock digits (TM1637 / HT16K33)

Local time HH:MM (colons blink on the second); the 6-digit TM1637 shows
HH.MM.SS, and the decimal points after the hours and the minutes blink instead
(the author's module has points and no colon). All dashes = boot/no data; `oooo`
= no fix; `tESt` = test mode (4.10). While a procedure runs, the clock gives its
name and a spinner on the fourth digit (build 73): `OuP` = the OCXO warm-up,
`Sur` = survey-in, `CAL` = `C`, `Ctu` = `CT`, `LC` = `LC`. A 6-digit TM1637
leaves its last two digits blank.

The spinner costs next to nothing since build 67: the display task wakes about
seven times a second to step it and, on those wakes, touches only the LED
digits; the TFT, OLED and LCD are redrawn once per PPS as at any other time.
Before, every wake redrew everything, and the `CPU` figure doubled through
warm-up and survey-in (55–56 % against 27 % on the author's board).

Brightness is a compile-time setting, one per display type, both in
`gpsdo_config.h`: `TM1637_BRIGHTNESS` (0-7) and `HT16K33_BRIGHTNESS` (0-15).
Neither has a CLI command — they are set once for the module you fitted and the
ambient light it sits in.

### 5.5 LEDs on the board

| LED | Meaning |
|---|---|
| **Yellow (PB8)** | OFF = no GPS fix *and* not in holdover · steady = fix OK · slow blink (1 s) = manual holdover, with or without a fix · fast blink (200 ms) = fix or 1PPS lost, auto holdover |
| **Blue (PC13)** | heartbeat: blinks once a second while the firmware runs (10.1) · **rapid** blinking = a firmware fault was caught or the flash check at boot failed (2.6), reason on serial · steady on or off = the board is not running |

---

## Part 6 — Serial telemetry (the 6-line report)

Once per second (once per PPS) the firmware prints a status block, in this shape
(human-readable mode, `RH`):

```
Up: 000d 02:15:33  UTC: 22/8/2026 14:32:45
Lat: 51.477928 Lon: -0.001531 Alt: 46.5m Sat:10 HDOP:TIME
Freq: 10000000.0000 Hz  10s:0.0  100s:0.02  1ks:0.000  10ks:0.0000
PWM:44653  Vctl:1.970V hit
Learn: algo=11 (LTIC-Lars) gain=auto scale=46 phase=12.3ns LOCK qErr=-8.2ns
BMP:23.4C 1013.2hPa  AHT:22.1C 45.3%rH  INA:12.05V 250mA  Vphase:3.077V dph:1390.5ns  CPU:31%

```

(The example position is the Royal Observatory, Greenwich — longitude zero by
definition, and a deliberately public place. Your unit will of course print its
own coordinates; if you share logs, remember the tuner's **Redact position**
option.)

Line by line:

| Line | Fields |
|---|---|
| 1 | uptime (PPS-counted, trustworthy from v1.06) + GPS UTC date/time |
| 2 | position (6 decimals), altitude (GPS altitude **plus your `AO`**), satellites, HDOP — or the word `TIME` when the timing receiver is in fixed-position mode; no fix → `GPS: no position fix yet` |
| 3 | raw counted frequency (or `---` before the first count) and the averaged error windows 10 s / 100 s / 1 ks / 10 ks — each appears only once its buffer has filled |
| 4 | 16-bit PWM code, measured control voltage, trend word (`hit`, `ACQ`, `DPLL`, `LOCK`, `PLL`, `CORR`, `ZC`, `NOPH`, `NoCT`, `ARM`, `NoPL`, …) — in holdover, `[HOLDOVER]` replaces the trend; `RAILS` replaces it while the loop is going from one end of the DAC to the other with no lock in between (build 65 — see Part 10); `TEST` replaces it in test mode, a holdover included (build 72 — 4.10) |
| 5 | algorithm-specific learn line (see below) + `qErr` when `SAW 1` is active: since build 79 the receiver's qErr for the pulse whose reading made this second's `dph` — the one subtracted from it — and `(wait)` while there is none. Up to build 78 it was the receiver's newest, often already the next pulse's |
| 6 | BMP280 temperature/pressure (**raw + your `PO`**), AHT temperature/humidity, INA voltage/current, LTIC detector voltage `Vphase`, derived phase `dph` in ns (sawtooth-subtracted like the loop itself), and `CPU:` — the share of the last second the processor did not spend idle. With an LM75 found at boot (build 68), `LM75:` follows it — the temperature in °C with three decimals, `LM75:---` once the sensor stops answering. With `TL 1` a `TL:` field follows, breaking the load down per task. |

The Learn line per family:

- algo 11: `gain=auto|<val> scale=<n> phase=<ns> LOCK|acq`
- algo 12: `ph=<ns> level=<n> corr=<n> arm=<n> sig=<ns> zc=<n> secs=<n>` —
  accumulated phase, last acting level, corrections, arms, live noise estimate,
  zero-crossings, seconds since start
- algo 13: `ph=<ns> f=<ps/s> sig=<ns> R=<ns> rej=<n> arm=<n>` and `HOLD=<s>` in
  holdover, `KF` during a disturbance (build 69) — the filter's own estimates,
  not this second's reading
- algo 10: `state=ACQ|DPLL|LOCK`
- algos 3–9: learned drift/slope/damping, algo 9 adds the learned tempco

**A line before a report (build 79).** A report goes out only for a second
whose TIM2 count came out within 500 of 10 000 000: a second without its pulse,
or without the 10 MHz into the counter, is not counted. A stretch of such
seconds used to leave nothing in a log but missing reports; now the first
report after it has a line before it:

```
PPS: 1 interval not counted since the last report - TIM2 60000004 counts in 6001 ms (expected 10000000 +-500 in about 1000 ms)
```

It gives how many intervals were left out, and their TIM2 counts and lengths
by the MCU's clock — a range when there were several. One long interval with
about 10 000 000 counts for each second of it: pulses missing from the
receiver — the antenna, the receiver, the 1PPS wiring to PB10. Intervals of
about 1000 ms with counts far from 10 000 000: the 10 MHz into the counter was
missing or disturbed — the oscillator, its supply, the wiring to PA15. Only in
`RH`: `RD` is read by programs and keeps its columns.

**Tab-delimited mode (`RD`)** prints one line per second with the same data as
columns (uptime, frequency windows, sats, HDOP, PWM, voltages, all sensors, raw
TIC) — the format choice for logging into a spreadsheet. A frequency-average
column is **left empty until its window has filled** — the first 10, 100, 1000,
10 000 and 20 000 seconds respectively — so a plot shows missing data rather
than an oscillator reading zero hertz. The field count never changes, so the
separators are still there and a parser counting columns is unaffected. The
fourth column is the counter's running total of 10 MHz cycles. Before build 79
it was printed wrong once it passed 2^32, about seven minutes after boot, and
jumped by 5 705 032 704 every 429.5 s; in an older log the true count is
⌊x / 10^10⌋ · 2^32 + (x mod 10^10).
`RP`/`RR` pause/resume. The report is non-blocking: if a host connects but
doesn't read, the firmware drops report tails rather than freeze the displays
(fixed in v1.06 — a full CDC queue used to wedge the display task for good).

---

## Part 7 — Command reference (every command)

Serial, 115200, case-insensitive, Enter-terminated. Commands with a `[val]`
argument **show the current value when called with no argument**. Two saving
regimes exist — the firmware always tells you in its reply which one you just
hit:

- **Settings that describe the board or your preferences save themselves** and
  print `[auto-saved: …]`: `TZ`, `TO`, `LT`, `WU`, `SPL`, `SV`, `SVT`, `SVA`,
  `PO`, `AO`, `DV`, `AV`, `VS`, `BL`, `HM`, the GNSS settings `GI`, `GE`, `GC`,
  `CD` and `GNSS`, and algorithm 13's `KR`, `KQ`, `KT`, `KC` and `KF` (these
  print `saved`) — plus `CT` (auto-saves the PID group it derives) and `LC`
  (auto-saves on PASS).
- **The loop's settings and the output path live in RAM until you save them** —
  gains, LTIC/Lars/algo-12 parameters, `LA`, `SP` and `DAC PWM|DITH|EXT`. The
  reply names the exact group to keep the change (`[not saved — run 'ES …']`).
- **In test mode** (`TEST ON`, 4.10) nothing is written: a setting that saves
  itself is refused before it changes anything, with
  `…: not in test mode - it writes to the flash (TEST OFF first)`, and the RAM
  settings' hint reads `… after TEST OFF to keep it`.

The cheat sheet in Appendix E has every command on one line, with every message
the board prints by itself and what the LEDs show.

### Version, help, state
| Command | What it does |
|---|---|
| `V` | version, authors, credits — and the **CRC-32 of the flash image**, computed at boot from the flash itself. Unlike the compile timestamp it cannot be stale: the Arduino builder reuses object files, so a sketch you have not edited keeps an older date. When a log and a memory disagree, trust the CRC. |
| `H` / `?` | command list · `H TZ` = timezone details |
| `SW` | stack watermarks, free heap, uptime + its source, MCU-vs-GPS ppm — and **CPU load per task**, busiest first, averaged over a real 100 s window of one-second buckets. Measured on the Cortex-M4 cycle counter at every context switch, so it is exact rather than sampled. Interrupt time lands on whichever task was interrupted, so read it as "the processor was here", not "this task used this". |
| `TL 0\|1` | put the same per-task figures on the telemetry line as a `TL:` field. Off at every boot and never stored — it is a bench diagnostic, not a setting. |
| (none) | `RP` / `RR` pause and resume the telemetry — a one-key TAB/ESC toggle was tried and removed: real terminals and the tuner send CR/LF-terminated lines and never a bare TAB or ESC, so it could not be reached from the tools people actually use. |

### Output (the DAC)
| Command | Range | What it does |
|---|---|---|
| `SP [n]` | 1..65535 (no arg = 32767, mid-scale ≈1.65 V) | set the control DAC directly — manual control during experiments |
| `up1`/`up10`/`dp1`/`dp10` | — | nudge PWM ±1/±10 (refused during a running calibration) |
| `DAC` | `PWM`/`DITH`/`EXT` | no argument: report — output path, 24-bit and 16-bit codes, commanded **and** measured Vctl, one step in µHz (needs CT), and on a span-jumper board which position the plant belongs to. With an argument: select the active output path — **not** saved by itself: `ES ALGO` keeps it, as the reply says, and so does an auto-saving `DV`, `AV` or `VS`, which write the same group. The jumper on the board switches the signal; this tells the firmware which path it is steering. Unset defaults to `DITH`. |
| `DV [v]` | 2.50..5.50 V | volts at full code, for the report's "commanded" — **auto-saved**. `3.30` (the default) is the PWM model; set `4.096` on an AD5680 board, whose reference is an ADR4540. Three decimals are kept. |
| `AV [x]` | 1.00..10.00 | divide ratio of the divider before the ADC pin, for "measured" and every Vctl display — **auto-saved**. `1.00` (the default) = direct. |
| `VS [VCC\|VREF]` | — | what the PA0 divider is jumpered to — **auto-saved**. `VCC` (the default) is the 5 V rail, as on every board before V3. `VREF` is the voltage reference, and the `DAC` report then checks the reading against `DV` and complains past 5 %. |
| `SPAN [CLR FULL\|REDUCED]` | — | the EFC span jumper on PB14 (`GPSDO_SPAN_SENSE`): no argument = the position the jumper is in and the `CT` calibration (K and null) each position carries. `CLR` forgets one position's calibration — for one measured in the wrong place. The `DAC` report prints the same lines. |

**Three paths, one node.** All three output paths can be compiled together; the
`DAC` command picks which one the firmware writes, and the board jumper decides
which signal reaches the EFC filter (there is no soft multiplexer — two drivers
on one node would be a hardware fault). At boot every compiled path is brought
up so a switch is glitch-free, but a control step writes **only the selected
path**: an unselected AD5680 holds its last code, and while `EXT` is live the
PWM pin is held low (since build 69; before that it went on replaying its last
code, a carrier on the PWM filter). `PWM` is the plain 16-bit PWM on PB9 (on
a build with the dither engine: that engine at whole-LSB granularity — same
voltage, no reconfiguration). `DITH` is the 13-bit carrier + 1-bit sigma-delta
dither on PB9/TIM4 CH4, an effective 24 bits in time-average (carrier ≈11.7 kHz
at the BlackPill's 96 MHz timer clock — `DAC` prints the board's own — DMA).
`EXT` is the AD5680 over bit-banged SPI on PB4/PB0/PB2, written about once per
second (~20 µs with interrupts masked).

Internally the control value is **one 24-bit code**; the 16-bit value on the
display, in the flash ring and in the logs is that number rounded — a view, not
a second variable. Fine corrections accumulate in the low byte (a 24-bit code
that is not a multiple of 256 is the proof the fine path is driving; the `DAC`
report marks it). On `EXT` the command is mapped onto the **18-bit** part by
scaling, not truncation: `code18 = code24 × 262143 / 16777215`. The AD5680's
SPI frame is 24 bits — `[0000][D17..D0][00]` — with 18 significant, so "24-bit
control voltage" in the docs means the command the loop carries (and which
`DITH` genuinely realises as a time-average); the part itself resolves 18 bits.
The scaling keeps 16-bit full scale landing exactly on the part's full scale,
which is why K and every coefficient measured on one path carry over to the
other unchanged. At 4.096 V (the ADR4540) one DAC LSB is 15.6 µV; on `EXT` the
reference *is* the control voltage, so its low-frequency drift maps 1:1 onto
frequency.

The report's commanded-against-measured check is honest only when the two
scales match the board: `DV` states what full code means at the output
(3.30 V = the PWM model, the default), `AV` states the divide ratio before
the ADC pin (1.00 = direct). On a 4.096 V external DAC with a divider at the
sense point, setting both turns the check from a PWM-board assumption into a
statement about this board — without them it will flag MISMATCH on every
reading. Both auto-save.

**Two spans, two calibrations (`GPSDO_SPAN_SENSE`, PB14).** A board with the EFC
level shifter can run the oscillator over the full control span or a reduced
one, and the two are different plants — on the V3 prototype K is about 3.5 times
smaller in the reduced position (3.3–3.6×, both measured on one reference). Wire
the span jumper's second pole to **PB14** (jumper fitted = PB14 to ground =
REDUCED; open or unwired = FULL) and the firmware keeps one `CT` calibration per
position:

- when the jumper moves (debounced, about half a second; in test mode, 4.10, at
  `TEST OFF`) the loop coefficients are re-derived from that position's K and
  the control code is remapped so the EFC pin keeps its voltage — the frequency
  before the move is the frequency after it. The remap needs one pair of codes
  known to give the same voltage in both positions; the firmware learns it by
  itself — the code the loop was locked at before a move, paired with the code
  it locks at afterwards or with the 10 MHz code `CT` finds there. Only a code
  that really is a null counts: not one held in holdover, not one set by hand
  (`SP`, `up`/`dp`) until the loop has unlocked and locked again, and not one
  far from where `CT` found 10 MHz in that position — it must lie within 5e-8 of
  that position's null and no nearer the other position's (within 5e-9 of its
  own null it always counts). The last test catches a loop locked on the wrong
  plant, which is what a hand-wired bench produces when the shifter goes in or
  out before PB14 follows. Every refusal is printed. Until there is a pair, a
  move keeps the code and the loop re-acquires;
- a position that has never been calibrated runs on the other position's
  coefficients — as a one-calibration board always did — while `CT` starts by
  itself as soon as there is a GPS fix (never in holdover or test mode), with up
  to three more attempts 10, 20 and 40 minutes after a failure;
- a jumper moved while the board was off is handled at power-on, before the
  loop starts. From build 65 the stored code is remapped from the span the
  live store's slot says it was written in, not from the span the settings
  record names — the two are separate writes, and a power cut between them
  after a move, or a record whose save failed, used to start the oscillator
  over 1e-7 off.

`SPAN` shows the state, and the `DAC` report prints it under the plant line.
A board calibrated before PB14 was wired has its one calibration filed under the
position the pin read the first time it booted with span sensing — FULL, if the
wire was not there yet. If that calibration was really made on REDUCED, the
first `CT` in the other position measures the same plant, says so, and forgets
the wrong one; `SPAN CLR` does the same by hand. Manual gains in LSB (`LG`,
`MG`, `LTK`) are not rescaled — a move warns about each one that is set.

`SPAN` also prints each position's **null** — the code `CT` found 10 MHz at,
kept current by the pairs measured since — which is what the test above
compares against. Nulls come only from `CT`, so a board calibrated before
build 58 has none: run `CT` once in each position and the test is on.
`SPAN CLR` forgets a position's K and null, and the pair.

### Calibration
| Command | Duration | What it does |
|---|---|---|
| `C` | ~2 min | older 2-point PWM centring |
| `CT` | ~3 min (+8 on gentle K) | **oscillator tuning sensitivity K + auto-tunes PID 3–9 and LTIC; auto-saves PID** — run this first. On a gentle plant (small Hz/LSB — span-reduced EFC, external DAC) a second pass re-measures around the fitted 10 MHz code: 0.8 Hz of swing whatever the span, each point a 100 s average, so K comes out to about 1 % |
| `LC` | ~5 min | **phase-detector calibration (ns/V, offset, range); auto-saves on PASS** — run this second |
| `ACG g [cap]` | — | ACQ centring drive: gain 50..20000 LSB/V, max step 5..1000 LSB |
| `AP` | — | arm the picDIV divider manually |

### Mode and reporting
| Command | What it does |
|---|---|
| `RH` / `RD` | human-readable / tab-delimited report |
| `RP` / `RR` | pause / resume the 1 Hz report |
| `TL 0\|1` | per-task CPU load on the telemetry line (`SW` shows it once; the TFT header shows the total CPU% always) |
| `MH` / `MD` | holdover (PWM frozen, fly alone — or, on algorithms 10–13, steered by the holdover model once it has earned it: 4.7) / disciplined |
| `TEST [ON\|OFF]` | test mode (build 72, 4.10): the loop off and the DAC yours (`SP`, `up`/`dp`), nothing written to the flash — every command that would is refused until `TEST OFF`, which puts the code back. Bare: on or off, and for how long. In RAM only |
| `F` | flush the frequency averaging ring buffers |
| `T [0\|1\|baud]` | transparent GPS tunnel on USB for u-center: `T`, `T 1` or `T <baud>` (4800..921600) open it, `T 0` closes it — over Bluetooth, or typed into the tunnel after a second's pause (build 75; up to build 74 it closed after 300 s) |

### Algorithm selection and classic PID (see Part 4)
| Command | Range | What it does |
|---|---|---|
| `LA [n]` | 0..13 | select / show the loop algorithm |
| `LP [n]` | algo 0..9 | list PID parameters |
| `KP/KI/KD n val` | algo 3..7, 0..100000 | set gains |
| `IL n val` | algo 3..9, 100..100000 | set integrator clamp |
| `BC` / `BS` | 0.0001..1.0 Hz | algo 8 blend crossover / scale |
| `NS` | 1..10000 LSB | algo 9 max step |

`ES PID` keeps the gains, the clamp, `BC`, `BS` and `NS`, and each of them says
so when it is set: `[not saved — run 'ES PID' to keep it]` (`KP`, `KI`, `KD` and
`IL` from build 73). `LA` is kept by `ES ALGO`.

### LTIC (algo 10) — save with `ES LTIC`, list with `LL`
| Command | Range / default | Meaning |
|---|---|---|
| `LNV` | 0..1e6 | detector slope, ns per volt (LC measures it) |
| `LZO` | 0..3.3 V | detector zero-offset volts |
| `LRN` | 2..1e9 ns, or `0`/`1`/`R` | detector range, ns (`LC` measures it; decimals and exponents are fine — `LRN 2500.7`, `LRN 1e3`). The same command also controls self-learning — the drift feed-forward and damping of algorithms 3–10: exactly `LRN 0` freezes it (what it has learned stays applied), `LRN 1` resumes it (default on), `LRN R` returns drift and damping to theory and saves that at once, bare `LRN` shows it. Anything else is refused. `LRN 0`/`LRN 1` are saved with `ES FLAGS` |
| `LAT` | 0.001..1e9 ns (100) | ACQ phase threshold |
| `LDT` | 1e-13..1.0 (5e-10) | DPLL→LOCK drift threshold |
| `LIV` | 1..600 s (300) | LOCK correction interval |
| `AQP/AQI/AQD/AQL`, `DPP/DPI/DPD/DPL`, `LKP/LKI/LKD/LKL` | 0..100000 | stage PIDs |
| `LPOL` | −1 / 0 / +1 | PWM→phase polarity (0 = not set: the loop holds and says so; run `LC` to measure it) |
| `LCV` | 0..3.3 V | ACQ centring target |
| `LRM` | 0 / 1 (1), not saved | how the detector burst is read: 1 = a line through 64 conversions, read at the edge itself; 0 = the median of 16, as up to build 60 |
| `LB` | — | counts since boot (edge caught, line refused and why, reading kept, a third left out and the typical bend moved — build 71), then the last burst: taken at the edge or late, why its line was refused, each conversion's time and code, the line, its spread, its bend and the board's typical one, how far its thirds are from each other, how fast it falls |
| `FA`/`FAD`/`FAL` | 10 / 100 / 1000 s | damping average window (both / DPLL / LOCK) |

### LTIC-Lars (algo 11) — save with `ES LTIC`
`LG` (0..10000, 0=auto), `LD` (default 3), `LTC` (1..600 s, default 60), `LFD`
(1..100, default 2), `LTO` (0..3.300 V, default 2.111 V), `LPL` (1..10000 ns,
default 100), `LPF` (1..100, default 5), `LTK` (±32000, 0=off), `LTR`
(0..3.300 V) — meanings in Part 4.4.

### Algo 12 (multi-level) — save with `ES ALGO`, list with `ML`
`MG` (0..10000 LSB/ns, 0=auto from CT), `MR` (0..10, default 7), `MM` (0..1,
default 1 = calm), `MF` (0..3 limits source, default 0), `MFT` (0=3600 s, or
2048..65535 s), `MLP <level> <ns>` (level 0..10) — meanings in Part 4.5.

### Algo 13 (Kalman) — saved on entry, no `ES` needed
`KR` (0..1000 ns, 0 = measure), `KQ` (0..1, 0 = adapt), `KT` (10..10000 s,
default 100), `KC` (10..10000 s, 0 = auto = KT/3; in force after the first
settle), `KF` (10..250 s, 0 = off, default 16: the horizon while a disturbance
lasts), `KL` (list the filter state) — meanings in Part 4.6.

### Holdover model and receiver (build 72) — auto-saved (`ES HM`, `ES GNSS`)
| Command | Range | What it does |
|---|---|---|
| `HM` | — | the holdover model: state, fit, virtual holdovers, a holdover in progress (4.7, examples in 4.9) |
| `HM 0\|1\|2` | — | steering off / auto (default: once its virtual holdovers beat a frozen DAC) / on (as soon as 24 h are learned) |
| `HM X BMP\|AHT\|INA\|LM75\|OFF` | — | the second input (pressure is always the BMP280's) — starts the learning again |
| `HM P 0\|1` / `HM A 0\|1` | — | the pressure / ageing term — starts the learning again |
| `HM TAU <min>` | 10..720 | the inputs' lag (120) — starts the learning again |
| `HM MEM <h>` | 12..240 | the model's memory (48) — starts the learning again |
| `HM RESET` | — | start the learning again |
| `GI` | — | GNSS integrity: antenna, jamming, spoofing; the masks, delays, systems and signals (4.8, examples in 4.9) |
| `GI 0\|ALL\|ANT JAM SPOOF` | — | which faults start a holdover (0 = report only, the default) |
| `GE <deg>\|OFF` | 0..60 | elevation mask (`OFF` = the receiver's own) |
| `GC <dBHz>\|OFF` | 1..50 | per-satellite C/N0 floor (`OFF` = the receiver's own) |
| `CD <ns> [<user ns>]\|OFF` | ±20000 / ±1000000 | antenna cable delay and user delay — moves the PPS (4.9: the 1PPS on UTC) |
| `GNSS <list>\|OFF` | GPS GAL GLO BDS QZSS SBAS | constellations (GPS is always kept; not on a LEA-6T) |
| `GSIG <list>\|OFF` | `L1` `L1L2` `L1L5`, or signals: GPS L2C L5, GAL E5A E5B, GLO L2, BDS B2 B2A, QZSS L1S L2C L5 | an F9's signals (build 75): each system's L1 signal always, and what is named beside it; only the signals the receiver has are written (`OFF` = the receiver's own; not on a LEA-6T or M8T) |
| `GR [HOT\|WARM\|COLD]` | — | restart the receiver and set it up again: as at boot, then `GE GC CD GNSS GSIG`, then a new survey-in — not on one that kept Time Mode, unless `SVT` / `SVA` have changed; the loop holds over meanwhile (4.8). Done by itself, without the reset, when the receiver has lost its settings |

### GPS, time, sensors
| Command | Range | What it does |
|---|---|---|
| `SV 0\|1` | — | survey-in / Time Mode off/on (from the next survey-in: `GR`, or a boot) — **auto-saved** |
| `SVT <s>\|DEF` | 10..86400 s | survey-in minimum time (`DEF` = the build's `GPSDO_SVIN_MIN_SECS`), from the next survey-in (4.8) — **auto-saved** (`ES GNSS`) |
| `SVA <m>\|DEF` | 0.01..100 m | survey-in accuracy limit (`DEF` = the build's `GPSDO_SVIN_ACC_LIMIT`); a survey-in ends when both are met — **auto-saved** (`ES GNSS`) |
| `TZ <city\|rule>` | e.g. `TZ Adelaide` | timezone with DST (`H TZ` for details) — **auto-saved** |
| `TO <h[:mm]\|A>` | −14..+14 | fixed UTC offset, or `A` = auto from GPS position (EU DST rule) — **auto-saved** |
| `LT 0\|1` | — | show UTC / local time — **auto-saved** |
| `PO <f>` | −5000..5000 Pa | pressure offset added to the BMP280 reading — **auto-saved** |
| `AO <f>` | −3000..3000 m | altitude offset added to the **GPS altitude** — **auto-saved** |
| `SAW 0\|1` | — | sawtooth (qErr) correction off/on — bare `SAW` shows status; recommended ON with a timing receiver (save with `ES FLAGS`) |
| `WU 0\|1` | — | OCXO warm-up on boot — **auto-saved** |
| `SPL 0\|1` | — | boot animation on/off — **auto-saved** |
| `BL [%]` | 30..100 | TFT backlight brightness — **auto-saved**. Bare `BL` reports it. |

**The backlight, and why 100 % is the quiet setting.** `BL` drives a P-channel
MOSFET on **PB5** (TIM3 CH2, 20 kHz) between the 3.3 V rail and the panel's LED
anode: gate through ~47 Ω, a 100 kΩ pull-down to ground, and 10–47 µF of bulk
at the drain. The stage **inverts** — a low gate is full brightness — so the
firmware writes the complement, and `BL 100` lands on a compare of zero: the
pin sits statically low and the stage does not switch at all. That matters
because it is the 3.3 V rail that feeds VDDA, and therefore the ADC reference,
the phase reading and the Vctl monitor. Full brightness is the quietest
setting, not the loudest; dimming costs a little rail noise and buys back load
and heat in an enclosure that is thermally coupled to the OCXO.

The floor is 30 % for a reason that is not electrical: below about a third the
panel stops being readable rather than becoming usefully dim, so a mistyped `3`
would leave you looking at what could equally be a dead board. On a board
without the MOSFET the pin simply carries a square wave and nothing happens.
`BL` is compiled in with any TFT, and **yields PB5 to the 2 kHz test generator**
if that has been explicitly enabled — a default must not take a pin from a
deliberate choice.

### Saving, recalling, resetting
| Command | What it does |
|---|---|
| `ES [obj]` | **save** everything (no argument) or one group: `TZ`, `PID`, `LTIC`, `FLAGS`, `ALGO`, `PO`, `HM`, `GNSS`. `ALGO` is the algorithm, the code and the output path, and algorithm 12's block with them (up to build 71 that block needed its own `ES ALGO12`, which is still accepted) |
| `ER` | **recall** — re-read settings from flash now (undo unsaved changes) |
| `EE` | **erase** the settings slot — defaults on next boot |
| `EB` | **backup** — print the stored settings record as text: a header with its length and CRC-32, then lines of hex. The tuner's **Backup…** button saves it to a file. It is what is *saved*, so `ES` first if a change is not |
| `EL <offset> <hex>` … `EL END <length> <crc32>` | **restore** a record printed by `EB`, line by line (the tuner's **Restore…** button). Nothing is written unless the length and the CRC match; then it is recalled at once — the DAC code saved with it by `ES` included, which a running loop takes as a step: restore while nothing is being measured, or restart (`RB`) afterwards. The record holds the CT / LC / span calibration, so it belongs to the board it came from |
| `EW` | flash-ring wear: erase cycles, slots used, sector/address |
| `FR` | read-only ring status (always on since v0.96) |
| `CS` | correction statistics: count, peak, RMS over the last 100/1k/10k/100k corrections — small and steady is good, growing is bad |
| `RB` | warm reboot (keeps settings — but does **not** auto-save first) |
| `CR YES` | cold restart: wipe settings + learned data, factory defaults (the YES is required because the learned model takes days to rebuild) |

### Known quirks in v1.10 (honest list)

None known at the time of writing. The two listed for v1.07 — `LRN` reading
its argument as a whole number (`LRN 1e3` switched learning on, `LRN ON`
switched it off) and `LRN R` suggesting an `ES FLAGS` that does not save the
reset — are fixed in build 58.

## Part 8 — The PC tuner

`tools/gpsdo_tuner.py` — a desktop console for watching and tuning. It does
everything a terminal does, plus live plots and CSV logging.

### 8.1 Install and start

Python 3.9 or newer, then:

```
pip install PySide6 pyqtgraph pyserial tzdata
```

(`tzdata` is only used by the *Generate tz_table.h* button; on Linux/macOS the
system provides it.)

Run: `python gpsdo_tuner.py` (on Windows you can double-click it).

### 8.2 Connect

Pick the port in the toolbar, baud 115200, Connect. A port shared across the
network — ser2net, or a serial bridge on an ESP module wired where the HC-06
goes — is picked as **Network port…** at the end of the port list, or typed into
the port box as `socket://host:port` or `rfc2217://host:port`; once connected,
it stays on the list (build 79, README_TUNER). The tuner immediately reads
the firmware version and **all** current parameters (`LL`, `SPAN`, `FA`,
`LP 3`–`LP 9`, every Lars and algo-12 command, `MLP 0`–`MLP 10`, `KL`, `GI`) and fills every
tab — you see the device's real state, not defaults. The state line shows
`state: LOCK (locked)` etc. — in red for `RAILS`, `RD` and test mode's `TEST`
(4.10); plot titles follow the active algorithm.

### 8.3 The tabs

| Tab | What it edits |
|---|---|
| **PID algo 3-9** | one page per algorithm, picked at the top as on the LTIC tab (build 72), with its name, a few words and only its settings: Kp/Ki/Kd/IL for 3-7, IL with `BC`/`BS` for 8 and with `NS` for 9; Read (`LP`) / Save (`ES PID`) |
| **LTIC (algo 10-13)** | one page per algorithm, picked at the top (build 72; picking sends nothing, **Make active** sends `LA` after asking): 10 — the three stage-PID quartets and the FA damping windows, Read (`LL`) / Save (`ES LTIC`) / Revert (`ER`); 11 — `LG LD LTC LFD LTO LPL LPF LTK LTR` with Set buttons; 12 — `MG MR MF MFT` + the whole 11-row limit table (`Send limits`, `Read all`, `List (ML)`, `Save (ES ALGO)`); 13 — `KR KQ KT KC KF`, saved as they are set, and what `KL` says |
| **Calibration** | `LNV LZO LRN LCV LAT LIV LPOL`; and, read only (build 72), the EFC span jumper as `SPAN` reports it — the position it is in and, for FULL and REDUCED, what `CT` measured there (K in mHz/LSB and LSB/Hz, the null), their ratio and the code pair; read at connect and again after a `SPAN:` message or the end of a `CT` |
| **GNSS** | the receiver's settings (`GNSS GE GC CD GI`) and the survey-in's (`SV SVT SVA`); **Send and restart** (what changed, then `GR`), **Restart only**, **Read** (`GI`); what the module says — never the position. It also follows a set-up the board makes by itself after the module lost its settings, and reads `GI` again after it |
| **Raw monitor** | everything the board says, unparsed; logging controls |
| **Help** | the firmware command reference |

Remember the firmware rule applies here too: **Set buttons change RAM only; the
tab's Save button runs the `ES ...` that persists.**

Under the tabs a command line sends any command as typed; the buttons beside it
send `H` (the command list), `RP` and `RR` (pause and resume the report: a long
reply then reads without report lines in it — build 79).

The tabs wrap onto as many rows as the pane needs (build 72) and keep their
places; `Ctrl+Tab` steps through them. **Theme**, in the bar above the plots —
Auto, Light or Dark — gives a dark window on Windows 10 too (Auto follows the
system's app mode) and is remembered for the next start.

### 8.4 The plots

Three panes, refreshed continuously from the 1 Hz telemetry. Top panes depend on
the algorithm family — phase (`dph`/`ph`) + detector voltage for 10/11/12 (with
grey anchor and red valid-band guide lines once calibration is known), drift +
control voltage for the classics. The bottom pane is always the frequency error
in Hz. Toolbar: time-span selector (1 min … all), Follow live, Clear. Resolution
is the telemetry rate — events faster than ~2 s are invisible, and the plots
trust the board.

### 8.5 Logging (the plots are not a logger)

Raw monitor → **Start logging**, format Full log / CSV only / Both:

- **Full log** `gpsdo_YYYY-MM-DD_HH-MM-SS.log` — every line as printed, ~217 MB
  per week at 1 Hz.
- **CSV** — parsed columns:
  `utc, up_s, algo, state, dph_ns, qerr_ns, vphase_v, pwm, f10, f100, ph_ns, level, corr, sig_ns, zc, bmp_c, sat, hdop`
  (~65 MB/week). Empty cell = field absent that second (never zero).
- **Redact position** (default ON) blanks Lat/Lon/Alt in the saved full log —
  share logs without publishing your rooftop.

---

## Part 9 — Settings, the flash ring, and wear

Everything persistent lives in one **wear-levelled ring** in flash sector 7:
255 slots of 512 bytes. Each save (an `ES`, a successful `LC`, or a
learned-data update) writes the next blank slot; the sector is erased only
when the ring wraps — once per 255 saves — and a wrap carries the newest
settings, Kalman and live records across the erase (from build 65; until then
it kept only the slot being written, and the next boot could come up on
defaults). At the rate this firmware saves (even a busy bench hits ~73
saves/day) that is an erase every ~3.5 days, and the F411's flash survives
~10 000 erases per sector: **roughly 96 years**. You will never wear it out.
`EW` shows the actual counts any time you're curious.

Two kinds of records share the ring:

- **Settings** (`ES` and friends) — everything you chose, saved only when you
  say so. Partial saves (`ES PID` etc.) write the *whole* settings block seeded
  from the last stored one, so saving one group can't clobber another.
- **Live data** — what the device learns by itself: the `LC` calibration, the
  learned drift/damping model, the last operating point. Saved automatically,
  but with hysteresis (only when something actually changed by a meaningful
  amount, and at most every 20 minutes); `LC`, `LRN R` and a span move save it
  at once. The operating point is saved on its own (from build 65) when it has
  moved more than 0.02 Hz from the saved one (in LSB through `CT`'s K; 64 LSB
  without a `CT`) and the loop has been locked for 20 minutes without a break
  and without a jump (a code typed with `SP`, `up` or `dp`, however small, or
  left by a calibration starts the 20 minutes again) — never in holdover, in
  test mode, during a calibration or while a span move is being settled;
  algorithms 0–9 have no lock and never save it this way. Up to build 64 it was
  written only with the drift model, which algorithms 11–13 do not move, so a
  cold start could begin half a hertz off. The slot also says which span its
  code belongs to; a slot written by build 64 still loads. A save the flash
  refuses is tried again 20 minutes later.

Firmware upgrades: settings written by v1.04/v1.05 are migrated on recall (v4→v5
adds the algo-12 block at its defaults); a settings block from a radically
different version, or a corrupt slot, is treated as "not there" — defaults, and
the firmware asks for a calibration on the next boot. The ring itself
self-heals: a slot half-written by a power cut fails its CRC and is simply
skipped; the previous good slot wins.

The practical checklist, one last time:

- routine re-flash: safe, settings survive (Part 2),
- after a tuning session: `ES`,
- before selling/gifting a unit: `CR YES`,
- when a unit behaves strangely after an experiment session: `ER` (reload the
  saved, known-good settings), and only then start diagnosing.

---

## Part 10 — Troubleshooting

| Symptom | Likely cause → fix |
|---|---|
| Won't compile, `ltoa` error | STM32 core 3.0.0 — downgrade to 2.12.0 (Part 1.1) |
| Compiles, prints `?`, garbage or blanks where numbers belong (`LB`, `CS`, `KR`/`KQ`); at boot `WARNING: built without float printf` | Tools → C Runtime Library → **Newlib Nano + Float Printf/Scanf**, then compile and upload again (1.6) |
| TFT white after core 3.0.0 build | same — core 2.12.0 |
| TFT white with 2.x core | `User_Setup.h` wrong driver or `TFT_MISO PA6` missing (Part 1.4) |
| Boot freezes right after `TFT: init start` | same as above — check wiring and the driver `#define` |
| USB serial missing after upload | press RESET; if still gone, Zadig driver for VID 0483/PID 5740 (Part 2.5) |
| Settings/calibration gone after flashing | someone used **Erase Chip** — that's the sector 7 rule (Part 2.2); re-run `CT`, `LC`, `ES` |
| Yellow LED off | no GPS fix and not in holdover — antenna, sky view, cable. In holdover it always blinks, so a dark LED never means "frozen output" |
| `HDOP:TIME` never appears | survey-in not finished (needs timing receiver + `SV 1` + good sky); it re-runs after each power loss. Since build 72 a receiver that is not a timing one is sent no survey-in at all (`NEO-M8N: not a timing receiver`, the receiver's name first) |
| `CT` fails / rejects K | EFC wiring or oscillator tuning sensitivity out of 0.01–2 mHz/LSB range — check the DAC buffer and EFC span |
| `LC` fails | run `CT` first; keep the unit still during the 5 minutes |
| Trend stuck `NoCT` (algo 12) | gain is auto but CT never ran → `CT` |
| Trend stuck `ACQ` / `NoPL`, algos 10–13 | `LPOL` unset (the loop prints a warning and holds) — set `LPOL -1` or `1`, then `ES LTIC` |
| Algo 12 corrects constantly at level 0 | noisy site — `MF 1` (Alan's stored table), see Part 4.5 |
| Phase ramps away after `SAW 1` | you don't have a timing receiver / qErr invalid — `SAW 0` |
| Report lines freeze when a program opens CDC but doesn't read | fixed in v1.06 (non-blocking writes + 1 KB queue); if you see it, you're on old firmware |
| Blue LED blinking rapidly | firmware fault caught (assert / stack overflow / heap) — read the serial message; report it |
| `FLASH CHECK FAILED` at boot, blue LED flickering | the program in flash has changed since it was uploaded — upload the firmware again; the settings are kept (Part 2.6) |
| Unit resets spontaneously | check the 3V3 rail under OCXO load; the boot banner prints the reset cause |
| `PPS: … not counted since the last report …` before a report | seconds the counter could not use (Part 6, build 79). One long interval: pulses missing — antenna, receiver, the 1PPS wiring. Intervals of about 1000 ms with counts far from 10 000 000: the 10 MHz into TIM2 — the oscillator, its supply, the wiring to PA15 |
| Spikes in `LB`'s bursts, many bursts refused as "off the line", `every third conversion … left out` often | pickup on the track into PA1: a 1 nF C0G capacitor from PA1 to the Black Pill's ground pin, right at the pins — best the detector's own hold capacitor, moved onto the pin — then `LC` again (10.2) |
| `GNSS: the receiver has lost its settings - …` on the console | the receiver restarted by itself — most often a dip in its supply: a new load on the rail it shares, a long thin wire. The firmware sets it up again (4.8), but find the cause; `GI` says how many times since boot |
| Display alive, no serial output | you're on Bluetooth only? 57600 on Serial2; or `RP` was typed — `RR` resumes |
| Garbled text on the Bluetooth terminal | the HC-06 is still at its factory 9600: set it to 57600 once with `AT+BAUD7` (1.7). The phone's own settings (baud, UTF-8, CR+LF) are not the cause |
| `LOOP: rail to rail with no lock …` on the console, trend `RAILS` | the loop took the PWM from one end of the DAC to the other without locking in between: it is diverging, not pulling in (build 64's algorithm 13 did this from half a hertz out; fixed in 65). `LA 11` pulls in from far off; if algorithm 11 itself does it, `CT` (K) or `LPOL` is wrong. Without the detector (no `GPSDO_LTIC`) the line ends "Check CT." instead. The warning clears on lock, on a change of algorithm, when something other than the loop sets the code (`SP`, `CT`, `LC`) or after 30 minutes without either end |
| `…: not in test mode - it writes to the flash (TEST OFF first)` | test mode is on (4.10), and the command would write the flash. `TEST OFF` first — it also puts back the code the test began at. A reboot ends test mode too |
| `…: not in test mode - a calibration moves the DAC itself (TEST OFF first)` | test mode is on (4.10), and a calibration would take the DAC from you. `TEST OFF` first, then the calibration |

If none of that helps: capture a full log with the tuner (Part 8.5), note the
`V` version string, and ask — with the log attached. A week of 1 Hz CSV is the
difference between guessing and knowing.

### 10.1 How to report a problem

Nearly every question about this firmware has been answered by four things, and
answering it without them takes days of guessing instead of minutes of reading.
Send all four:

1. **The boot log** — everything from reset down to `GPS init done`, copied as
   text rather than photographed. It names the board, the detected GPS baud
   rate, which sensors answered, which UBX frames were ACKed and what the reset
   cause was.
2. **Your compiled `gpsdo_config.h`** — or just the list of switches you
   changed. Most surprises are configuration differences, not faults: a board
   without the phase detector, a second display on the same pins, `SAW 1` on a
   navigation receiver.
3. **Which GNSS module** — a genuine u-blox timing receiver, a genuine
   navigation module, or a clone (see Part 3.2). Clones behave differently and
   knowing which you have removes half the possibilities immediately.
4. **The antenna and where it sees sky.** "Indoors on a window sill" is a
   perfectly good answer and often the whole explanation.

One check before you send: the banner must contain a `compiled <date> <time>`
line. If it does not, you are running a build from before v1.05 and the first
thing to try is a current one — several reports have turned out to be bugs that
were already fixed. The line is printed by the firmware itself, so it cannot be
out of date with the binary the way a remembered version number can.

If the board **freezes**, add one observation that costs nothing: is the blue
LED on PC13 still blinking? It is toggled in the 2 Hz timer interrupt and owes
nothing to any task, so blinking means the MCU is alive and a task is stuck —
a completely different fault from a board that is not running at all.

### 10.2 Noise on the detector — how Dan Wiering found it on his V3 (December 2026)

Spikes in the bursts `LB` shows, many bursts refused as "off the line" and
every third conversion often left out (3.3) all say one thing: something is
getting into the voltage the converter reads. On his V3 board Dan Wiering spent
three days finding where it came in. His notes are summarised here, with his
permission, because the same thing can happen on any board.

**What it looked like.** About eight spikes a burst, 15–35 codes high, roughly
every twelve conversions (~20 µs, ~50 kHz), on 5–7 codes of background; and on
17–30 % of the edges every third conversion was off as well, so conversions or
whole lines were thrown away. One code is about 0.8 mV — roughly 0.9 ns at his
calibration.

**What it was not.** He took away one possible source at a time, and none of
them removed the spikes. The PC's USB put a 31.6 kHz pattern on the Black Pill's
3V3 — a USB isolator lowered the background, not the spikes. The display draws
current in pulses at ~55 kHz that put a sawtooth on the supply rail, and the
GNSS module put a ~90 kHz ripple on its own rail — both real, both worth fixing,
neither the cause. A separate supply for the flip-flop, the Bluetooth module and
the backlight made no difference either. On the scope the hold capacitor itself
was clean: one small notch per conversion and nothing else. And with the
detector lifted and an AA cell fed to PA1 through 1 kΩ, with 1 nF to ground, the
converter read 1.7 codes rms, with no spikes and no every-third pattern: the
converter, its reference and the MCU were fine.

**Where it came in.** On the track between the hold capacitor and PA1. The
detector drives it only through a series resistor of a few hundred ohms, and at
the Black Pill end there is nothing but the pin's few picofarads, so signals
nearby couple into it — the 10 MHz among them: three conversions are exactly 50
of its cycles, which is where the every-third pattern comes from.

**The fix.** A 1 nF C0G capacitor from PA1 to the Black Pill's ground pin on the
same side of the module (pin 39), soldered right at the pins, with the series
resistor left in place. It worked as well fitted under the board:

| | Spikes over 12 codes a burst | Between spikes (codes) | All conversions, rms (codes) | Every third off |
|---|---|---|---|---|
| Before | 8 (up to 27) | 4.8 | 8.1 | 17 % |
| AA cell on PA1, detector lifted | 0 | 1.6 | 1.7 | 0 % |
| 1 nF at PA1 | 0 (one in 18 bursts) | 1.9 | 2.2 | 0 % |

With the capacitor 63 of the 64 conversions are used, and one burst in 32 was
refused as bent.

**Better still: one capacitor, on the pin.** Dan then took the hold capacitor
itself — the same 1 nF — from its place by the detector and soldered it straight
onto PA1 (pin 27 of the module), with a short wire to ground pin 39. Of the many
placements and orientations he tried, it is so far the only one that leaves
nothing out: every conversion of the burst is used (`used 64/64` in `LB`),
where the others still had some marked `(left out)`.

**After fitting it.** A capacitor added beside the hold capacitor, behind the
series resistor, shares each pulse's charge with it: the ramp is slower and
there are about half as many millivolts per nanosecond. Moving the hold
capacitor onto the pin changes the ramp too. Either way, run `LC` again. The
board's typical bend changes as well, and the firmware follows it by itself: it
moves there as soon as the last fifteen bursts bend, by their median, more than
3.5 codes away from it (3.3), and it is learned afresh at every boot.

**On a second board.** The author fitted a 1 nF capacitor at PA1 on his own
V3 as well. Locked under algorithm 13, the phase `ph` in the report went from
6.4 ns standard deviation (one night before, build 78) to 1.4 ns (28.6 hours
after, build 79), and the detector's sawtooth-corrected reading `dph` from 7.0
to 2.0 ns. The receiver's sawtooth and the satellites in view were the same
both times, so all of it was the detector. `LC` read the slower ramp as
1392 ns/V instead of 954.

**Then without the series resistor.** With the hold capacitor on the pin, the
series resistor is in the charging path, in series with the detector's 1 kΩ, and
all it still does is slow the ramp. Dan bridged it. `LC`'s slope at the anchor
(0.632 × Vsat, where the loop holds the detector) went from 1340 to 924 ns/V,
the ramp's time constant from about 1.5 to 1.03 µs, so one code is now 0.74 ns
instead of 1.08. Over two runs of 21.6 hours, his ADEV came out a little lower
between 20 s and 1000 s (1.87 against 2.19e-12 at 1000 s), and no conversion was
left out of any burst. The author's board, with the 1 nF on the pin and only the
1 kΩ, reads 983 ns/V (0.79 ns a code, against 1392 ns/V with two capacitors). In
Time Mode the noise of a single reading, from one second to the next, went down
by a quarter, from 1.31 to 0.98 ns, and the Kalman filter's measured R from 1.51
to 1.22 ns; the slower wander, over minutes and hours, is the receiver's and
went with the day. So: with the capacitor on the pin, bridge the series resistor
and run `LC` again; on a new board, put a 0 Ω link or a pair of pads in its
place.

**Compare in Time Mode.** While a survey-in is still running, `HDOP` shows a
number instead of `TIME` (3.2) and the PPS wanders over tens to hundreds of
seconds; any loop swings with it, each at its own period. The author's receiver,
its antenna on a windowsill in falling snow, could not finish its survey for the
first 17 hours after the change (its estimate grew from 5.2 to 9.6 m instead of
shrinking), and algorithms 13 and 11 both swung by ±5–10 ns until Time Mode
came. The detector's second-to-second noise was the same all along.

**Two more things he found.** One of the Black Pill's ground pins (pin 19) was
not connected on the V3; soldered to the ground plane, it cut the ground offset
between the module and the board from 16 to 6.5 mV rms and the background from
6.5 to 5.0 codes. Connect every ground pin of the module. And for a new board,
his conclusion: put the detector as close to PA1 as it will go, and its
capacitor on the pin itself.

---

## Appendix A — How a GPSDO works, in plain words

You can use this device without reading this appendix — but the day something
behaves oddly, these are the twenty paragraphs that will tell you *why*.

### A.1 The problem

You want a 10 MHz signal that is right **now** (second to second) and right
**forever** (over months and years). Two building blocks each deliver half of
that, and neither delivers both:

| | Short term (seconds) | Long term (months) |
|---|---|---|
| **OCXO alone** | excellent — a good one is steady to parts in 10¹¹ | drifts — aging and temperature pull it slowly off frequency |
| **GPS 1PPS alone** | noisy — each pulse lands within ~±25 ns of truth | excellent — it is steered by atomic clocks, forever |

The oven part of "OCXO" is half the story already: the crystal sits in a little
heated box held at one constant temperature (that's the 300-second warm-up at
boot), because temperature is the crystal's biggest enemy. What remains is aging
— a slow walk nobody can switch off.

The GPS pulse is the opposite: every individual second is only approximate (the
receiver quantises time, the signal slows in the ionosphere, bounces off
buildings), but the *average* over hours is nailed to atomic time, because the
satellites carry atomic clocks and GPS cannot work otherwise.

**A GPSDO is a division of labour: the OCXO handles the seconds, GPS handles the
months, and a control loop in between moves the first, in tiny steps, to keep it
anchored to the second.**

### A.2 The loop, piece by piece — and where each piece is on this board

```
 antenna → GPS receiver ──1PPS + qErr──┐
                                        ▼
              ┌────────────────────────────────────────┐
 10 MHz ─────►│  phase detector (LTIC, PA1, ~1 ns)     │
 OCXO out ───►│  "by how many nanoseconds are we off?" │
              └────────────────┬───────────────────────┘
                               ▼
                    the algorithm (LA — Part 4)
                  "how big a correction, how gently?"
                               ▼
              control voltage (PWM + dither = 24-bit DAC, PB9)
                               ▼
                    OCXO electronic frequency control (EFC)
                               ▼
                     10 MHz out — and back to the top
```

- **The phase detector answers "by how much are we late?"** once a second, in
  nanoseconds. That single number — the *phase* — is the scoreboard the whole
  game is played on.
- **The counter (TIM2) answers "are we fast or slow?"** by counting the actual
  10 MHz. It's coarse (0.01 Hz steps) but direct.
- **The algorithm** looks at those numbers and decides one thing: how much to
  nudge the control voltage, and over what time to spread the nudge.
- **The DAC**: 65536-step PWM, dithered to an effective 24 bits (steps of ~0.2
  µV — the oscillator notices far less than one PWM step, so the firmware
  remembers the fraction between steps).
- **The EFC pin of the OCXO**: volts in, frequency out — the whole adjustment
  range is only a few hertz wide, which is exactly why microvolts matter.

### A.3 Phase, frequency, and the one multiplication you need

Frequency error and phase drift are the same fact in two costumes. If the
oscillator is off by a fraction, its phase slips at exactly that rate:

| Frequency error at 10 MHz | Phase slips |
|---|---|
| 1 Hz | 100 ns every second |
| 0.01 Hz | 1 ns every second |
| 0.001 Hz (1 mHz) | 1 ns every 10 seconds |

Two consequences worth engraving:

1. **If the phase stops moving, the frequencies are equal** — whatever the phase
   value is. The loop's real goal is a *still* phase, parked near zero.
2. The errors worth chasing are absurdly small. One millihertz at 10 MHz is one
   part in 10¹⁰ — and the loop routinely resolves ten times better than that.
   This is why every wire, every microvolt and every degree matters more than in
   any other circuit you have built.

### A.4 Why corrections must be gentle (the heart of the whole subject)

Suppose the GPS pulse arrives 20 ns late because the signal bounced off a
building. The phase "error" you measure is 20 ns — but it isn't real: the
oscillator didn't move. If the loop corrects immediately at face value, it
**copies the GPS noise onto the oscillator** and the output ends up *worse* than
the free-running OCXO. That single mistake is what separates a GPSDO from a
GPS-flailing oscillator.

The defense is averaging: random noise shrinks by √N. Average 100 seconds →
noise ÷10; average 1000 s → ÷31. So the loop waits until the averaged GPS
numbers are quieter than the oscillator's own drift, and only then acts — with a
correction sized to what the long average actually proved, spread over a
comparable time. That is why:

- algorithm 11 has `LTC` (a time constant — "how patient is this loop"),
- algorithm 12 lets **the size of the error choose its own averaging time** (a
  big error is proven in seconds and acted on in seconds; a tiny one is proven
  over an hour and corrected over an hour),
- every correction in this firmware is dithered into sub-LSB steps rather than
  dumped at once.

One free lunch: **sawtooth correction (`SAW 1`)**. The receiver *knows* how far
it quantised each pulse (the `qErr` number) and confesses it every second.
Subtracting the confession turns ±25 ns of fake error into a few ns before any
averaging even starts.

### A.5 Holdover

When GPS disappears (antenna cut, receiver dead), the loop has nothing true to
steer by. The right move is to **freeze** the last good control voltage and let
the OCXO coast on its own stability — that's holdover (`MH` manual, or automatic
when the fix goes or the 1PPS has been missing for 10 s; the yellow LED blinks,
the display goes orange, `[HOLDOVER]` replaces the trend in the report). The
oscillator then drifts with aging and temperature — slowly, but unstoppably,
until GPS returns. The pulse is checked as well as the fix since build 68,
because a timing receiver in Time Mode reports its fixed position as valid with
no signal at all; and automatic holdover ends only when the fix is back with
10 s of unbroken pulses, so an antenna that comes and goes does not end it with
a pulse or two. A manual holdover stays manual through such a loss (build 68):
the loss is reported (`GPS fix lost — manual holdover kept`, or `GPS 1PPS lost
— …`), and the holdover is yours to end with `MD`, not the GPS's.

Freezing is not the only choice: algorithm 9 has long steered its holdover
from a learned tempco, and since build 72 algorithms 10–13 can steer one too. A
commercial unit learns how its oscillator drifts while it has GPS and keeps
steering from that when it has not; with algorithms 10–13 this firmware does
the same — by default (`HM 1`) once its model (ageing, air pressure and
temperature, learned in lock) has shown on this very board that it does better
than a frozen voltage (Part 4.7). And a holdover can now also start because the
receiver itself reports an open antenna, a jammer or a spoofer (`GI`,
Part 4.8).

### A.6 How results are judged: Allan deviation in one paragraph

People compare frequency standards with **Allan deviation (ADEV)**: roughly "how
much does the average disagree with itself, taken over τ seconds", plotted
against τ. A GPSDO plot falls from left to right: at τ = 1 s you see the
oscillator's own noise; as τ grows, averaging beats the noise down and the GPS
anchoring takes over (on the author's bench: ~3·10⁻⁹ at 1 s falling to ~5·10⁻¹²
at 3000 s). When someone posts "1e-12 at tau 10 000", that is the sentence they
are saying. A *hump* in the middle of the curve means the loop is fighting
itself — too fast for its own noise — and is the classic signature of a badly
tuned GPSDO.

---

## Appendix B — PID for the reluctant

You never *need* this appendix to use the device — `CT` tunes the loops for you.
This is for the day you open the **PID algo 3-9** tab in the tuner, or type
`KP`, and want to know which lever you are holding and which way it bites. No
mathematics beyond multiplication is used.

### B.1 The shower picture

Every control loop ever built does the same four things:

1. **Measure** where you are (water temperature).
2. **Compare** with where you want to be (comfortable).
3. The difference is the **error** (too cold by 5 degrees).
4. **Act** (open the hot tap), then wait and repeat.

The only question in the whole subject is step 4: *how much do you open the
tap?* PID — three letters, three answers — is the standard recipe.

### B.2 P — proportional: "react to now"

Open the tap in proportion to the error. Cold by a lot → open a lot. Cold by a
little → open a little.

- **P alone has a flaw:** it needs some error to produce any action at all, so
  it settles *near* the target, never at it — the last degree of cold isn't
  enough to hold the tap open. That residual is called **droop**.
- **Too much P:** you overshoot hot, then overcorrect cold, and oscillate
  between the two — the shower-from-hell.
- **Too little P:** takes forever to get anywhere.

### B.3 I — integral: "remember the past"

Watch the error *over time*. Even a tiny persistent coldness accumulates, in a
running sum, until the loop adds enough action to close it. **I is what kills
the droop** — it is the "eventually, exactly right" term.

- **Too much I:** the classic slow yo-yo. The sum builds up during the approach,
  then spends itself as overshoot, rebuilds the other way, and the loop swings
  gently for ages.
- **Windup:** if the tap is already fully open (the output is at a limit) the
  sum keeps growing uselessly and then takes forever to unwind. The fix is a
  clamp on the sum — that is exactly what `IL` (I_LIMIT) is.

### B.4 D — derivative: "anticipate"

React not to the error but to how *fast* it is changing. Warming quickly? Start
closing the tap *before* you arrive. **D is the damper** — the suspension that
stops the oscillations P and I would otherwise love.

- **D's vice:** it amplifies measurement noise (differentiating a jittery sensor
  produces spikes). That's why D terms are usually filtered, small, or both —
  and why a noisy phase measurement makes D-heavy tuning worse, not better.
- In the PLL algorithms (4/5/7) the `Kd` slot acts on the accumulated *phase*
  rather than a raw derivative — same damping duty, different wiring. Don't let
  the letter confuse you; think "the damping knob".

### B.5 The three letters, one table

| Knob | Reacts to | Cures | Too much → | Too little → |
|---|---|---|---|---|
| **P** | error right now | sluggishness | overshoot, fast oscillation | takes forever |
| **I** | error accumulated over time | standing offset (droop) | slow yo-yo oscillation, windup | settles near, never at, the target |
| **D** | how fast error changes | overshoot (damping) | nervous jitter chasing noise | overshoot rings |

### B.6 Where the knobs live in this firmware

| You are turning | Where | Which letter it really is |
|---|---|---|
| `KP n val` / `KI` / `KD` / `IL n val` | algorithms 3–9 (tuner tab **PID algo 3-9**) | literally P, I, D and the integrator clamp |
| `AQP…AQL`, `DPP…DPL`, `LKP…LKL` | algorithm 10's three stages (tab **LTIC**) | a full PID set per stage — the loop re-tunes itself as it settles |
| `LG` / `LD` / `LTC` | algorithm 11 (tab **LTIC-Lars**) | gain (how hard), damping (how it settles), time constant (how patient) — the same three knobs wearing Lars' clothes |
| `MG` and the limits | algorithm 12 (tab **Multi-level**) | no PID at all — see below |

Algorithm 12 deserves one honest paragraph: it has **no P, I or D**. Instead of
fixed gains it asks, each time, "how big is the error, how long did I average to
prove it?" and scales the correction to match — big errors get fast, firm
treatment; small ones get slow, gentle treatment. It is the same physics with
the tuning built in, which is why its only hand-knobs are the gain (`MG`, and
`CT` measures that for you) and the limits that decide what counts as "big".

### B.7 Why `CT` exists — the ruler problem

PID numbers live in units of "PWM steps per hertz of error". But one PWM step is
worth a *different number of hertz on every individual oscillator* — 0.32 mHz on
one of the author's Vectrons, nearly seven times less on a narrow-EFC build.
Without measuring your oscillator, the same `Kp = 1000` is a gentle nudge on one
board and a violent shove on another. **`CT` measures your oscillator's
volts-to-hertz response and rescales every gain to match**, so the shipped
tuning means the same physical thing on every unit. This is also why the
manual's calibration order is law: `CT` first, `LC` second, tuning (if ever)
last.

### B.8 Ten rules of thumb

1. Run `CT` and `LC` before touching any gain. In most lives, that's the end of
   tuning.
2. Change **one** knob at a time.
3. Halve or double — never ×10. Loop tuning reacts to ratios, not arithmetic.
4. Give every change an hour. These loops average over minutes; judging a change
   after thirty seconds is reading a book by one letter.
5. When in doubt, go **slower** (bigger `LTC`, smaller gains). Slow is merely
   unexciting; fast is unstable.
6. Oscillation → cut P first, then I.
7. An offset that never quite closes → more I — or, more likely, you skipped
   `CT`.
8. Output visibly chasing GPS noise → slower loop, `SAW 1`, better antenna view.
   Not bigger damping.
9. `ES` after every session; `ER` un-experiments a bad afternoon.
10. If it fights you for a whole day, suspect hardware before tuning: antenna
    sky view, temperature (heaters, doors, sunlight), EFC wiring. The loops in
    this firmware are hard to break and easy to blame.

---

## Appendix C — Glossary

Terms that appear throughout this manual, the telemetry and the changelog, in
the sense this project uses them. Suggested by Alan Cashin, who pointed out
that half of them are used differently elsewhere.

| Term | What it means here |
|---|---|
| **ADEV** | Allan deviation — the standard measure of oscillator stability: how much the fractional frequency changes between adjacent averaging windows of length τ. Read it as "at 100 s, this clock is good to 1e-11". |
| **ACQ / DPLL / LOCK** | The three stages of algorithm 10. ACQ pulls the frequency close using the counter; DPLL settles phase and frequency quickly; LOCK updates slowly and narrowly to approach minimum error. |
| **BBR** | Battery-backed RAM in a GNSS module — where a saved receiver configuration survives a power cut, if there is a backup cell. |
| **DAC** | Digital-to-analogue converter: the thing that turns a number into the control voltage. In this build it is usually not a chip at all — see PWM and dither. |
| **DAC code / LSB** | The number written to the control-voltage output, and one step of it. Every gain here is expressed per LSB, because that is the smallest move the loop can make. |
| **dither** | Deliberately varying the low bits of a PWM duty cycle from period to period so the *average* lands between two hardware steps. 13 hardware bits replayed over a 2048-entry table become about 24 effective bits. |
| **EFC** | Electronic frequency control — the OCXO's tuning input. Volts in, hertz out. |
| **holdover** | Running without GPS: the loop stops correcting and the OCXO free-runs on its last control voltage — unless the holdover model steers it (algorithms 10–13, from build 72: Part 4.7). |
| **LTIC** | Lars' time-interval counter — the ramp phase detector on PA1 (a capacitor charged between the PPS edge and the divided OCXO edge). "TIC" alone means the same detector. |
| **NMEA** | The plain-text sentences a GNSS module sends (`$GPRMC,…`): position, time, satellite count — everything except the binary configuration. |
| **OCXO** | Oven-controlled crystal oscillator: a crystal held at constant temperature, which is why it is stable and why it needs a warm-up. |
| **picDIV** | A small divider that turns 10 MHz into a 1 Hz edge for the phase detector. It must be *armed* (resynchronised) so its edge lands near the PPS. |
| **PID / PI** | The controller: **P** reacts to the error now, **I** to the error accumulated, **D** to how fast it is changing. Most loops here are PI — see Appendix B. |
| **PPS** | The one-pulse-per-second output of the GNSS receiver — the time reference everything is measured against. |
| **PWM** | Pulse-width modulation: a square wave whose duty cycle, after an RC filter, becomes the control voltage. Cheap, and with dither, better than most DAC chips. |
| **qErr / sawtooth** | The receiver's own estimate, in picoseconds, of how far its PPS edge missed true time. Timing receivers report it (`UBX-TIM-TP`); correcting for it removes a sawtooth-shaped error. |
| **survey-in** | A timing receiver measuring its own position for a long time so that it can then hold it fixed and spend all its solving on *time* instead. |
| **Time Mode** | The state a timing receiver enters after survey-in: position fixed, timing optimised. The display shows `HDOP:TIME`. |
| **trend** | The four-character word in the telemetry and on the display naming what the loop is doing right now: `ACQ`, `DPLL`, `LOCK`, `CORR`, `ZC`, `NOPH`, … |
| **Vctl / Vphase** | Vctl is the control voltage going *to* the oscillator; Vphase is the detector voltage coming *back* from the phase measurement. Two different pins, easy to confuse. |
| **ZC** | Zero-crossing cancellation (algorithm 12): removing a deliberate slew at the instant the phase crosses zero, leaving both frequency and phase correct at once. |

## Appendix D — The Kalman filter in plain words

Part 4.6 describes algorithm 13 by its knobs; this appendix describes it by
its intuition. No formulas — a few pictures, that is all.

### D.1 Three beliefs, and a pencil for each

The filter carries three beliefs: **how far the oscillator's phase is
displaced** (in nanoseconds), **how fast that displacement is growing**
(picoseconds per second), and **how that drift itself changes with age**
(aging). With each belief it also carries the **thickness of a pencil**:
the interval it knows it does not know. "Phase = 2 ns ± 1 ns" means:
certain to one nanosecond — and over a night that certainty grows and
shrinks on its own.

The pencils are half the filter. When a measurement arrives, the belief
moves **toward it, but only as far as the measurement's pencil allows
against the belief's own**. A confident measurement against a fuzzy belief
— a big step. A fuzzy measurement against a confident belief — a light
nudge. That is the whole "Kalman filter": belief with weights, renewed
every second.

### D.2 Two witnesses

- The **phase detector** is fresh but chatty: every second it reports the
  phase with ~2.5 ns of noise, and its zero wanders on its own (~2.6 ns
  over ~45 s). The filter measures that noise itself — from the
  differences between successive readings — and calls it R.
- The **TIM2 counter** is honest but blunt: it speaks frequency with a
  precision that only becomes useful after a hundred seconds. But it falls
  silent only when everything does — and it is what keeps the loop alive
  when the detector goes blind.

In short: over seconds the oscillator decides, over months GPS decides,
and the filter picks the proportions **anew every second** — instead of
once and forever, like algorithm 11's time constant.

### D.3 The understanding and the hands: KT and KC

Since build 36 these are two separate knobs, and the difference is worth
having:

- **KT** is the patience of the **understanding**: how widely the filter
  spreads belief across time, and how fast it may be allowed to conclude
  (it also sets the Q ceiling — the filter may not run faster than its
  horizon).
- **KC** is the speed of the **hands**: given that the filter already
  *knows* the phase sits 5 ns too far — over what time is that closed?
  Default KT/3 (KT/6 in builds 61–67), but only **after the first settle**:
  at a cold start the loop walks into band at the gentle KT pace (KT up to
  100 s since build 67), and the quick hands switch themselves on once there
  is something quick to close. Faster hands mean a smaller *logged* phase
  error (ADEV ~23% better at mid tau) but more DAC dither — a budget, not a
  free lunch.
- **KF** is the hands **in a hurry**: when something has knocked the phase
  well out — a supply sag, a step of the crystal — they close it at 16 s
  until it has been home for two minutes, then go back to KC (build 69).
  Calm operation never sees it.

### D.4 Healthy scepticism, or what the filter does when things go wrong

- **The 4σ gate.** A reading too wild for the filter's own predictions is
  refused — in singles and pairs at GPS events that is normal (the
  build 42 night: 320 rejects in 20 hours, longest run two). Ten in a row
  and the gate gives way: the state is wrong, not the data.
- **The trust test.** Phase and frequency are the same show seen from two
  sides: if the counter says frequency is being carried, the phase *must*
  be moving. A detector that does not move when it must is lying. The test
  ignores wobbles smaller than the counter's own resolution (so it cannot
  convict a healthy detector on the reference's own noise), and it asks
  what the frequency is doing *now*: the counter's average lags by up to a
  hundred seconds, so the loop adds back the corrections it has made since
  (build 65 — before that, a pull-in could convict a healthy detector on
  the motion of fifty seconds earlier). A convicted detector gets its
  voice back after half an hour, or at the next arm if its reading jumps
  with the divider, which a frozen one cannot do.
- **Silence after an arm.** Arming the divider stops it for a second,
  while the ramp keeps being sampled and reads the top rail (~1400 ns —
  it looks like a phase, but it is not one). For four seconds after an
  arm the filter simply does not hear the word "phase". Four seconds of
  `NOPH` right after `ARM` in a log are a sign of health, not a fault.
- **No phase without a reading.** After a restart or an arm, and after ten
  seconds without a reading, the filter keeps no phase of its own: it
  steers on frequency alone until the detector reads in band again. Until
  build 65 it carried a phase built from its own frequency estimate and
  steered to null it; on 07.10, started 0.48 Hz off with the detector
  against its rail, that drove the oscillator 0.8 Hz the other way. With
  no phase, a counter reading refused ten times in a row is believed
  rather than clipped — with nothing else to go on, a reading that keeps
  disagreeing is more likely right than the filter.
- **Below the window.** The detector's window is ±0.55 of `LC`'s span
  about its zero, and the display keeps to it. Algorithm 13 also reads
  below it, down to 0.9 of the span (never under 0.15 V): there the RC
  ramp is at its steepest and still single-valued, and that is where the
  divider lands after an arm. Such a reading is taken as fifteen times
  noisier than one at the zero (build 66 — before that, a landing below
  the window was no reading at all, and a re-arm lands where the last one
  did).
- **The edges count for less.** Past a quarter of the band from the zero,
  a reading is taken as noisier the further out it sits — ten times at the
  band's edge (build 66): out there the detector is noisier and its
  straight-line reading less true, and two readings 19 ns apart right
  after a landing once passed for a slope of 17 ns/s. A locked loop never
  sees this: it starts outside the band `LAT` sets.
- **A repeated reading.** When the firmware cannot read a burst at its
  edge it publishes the last reading again, and the trend says `KEPT`: the
  filter takes no phase from it, but the second is not a gap either. One
  second in a thousand at lock; a third of them during a pull-in is
  normal.
- **TIM2 silence after a restart.** For the first hundred seconds the
  counter's hundred-second average still carries the oscillator's warm-up;
  the filter waits for a clean measurement rather than believing history.

### D.5 What a good night looks like

Trend `KAL` for ~99% of the time. Single `REJ`s at GPS events. `NOPH` only
the four seconds after an `ARM`, `KEPT` about one second in a thousand. R
holds ~1.3 ns on the author's board (build 64's night; older bench nights
showed ~2.9), `sig` ~1 ns. `[at ceiling]` beside Q — on this bench the GPS
micro-events press on the adaptation all night, so Q spends it at the
ceiling; that is a property of the sky, not a fault. `KL` after the night
adds the adaptation ratio and the Q water marks (`lo..hi`) — from which
you can see whether Q ever left the ceiling.

### D.6 When not to touch anything

The KR/KQ/KT/KC defaults are **measured from the board itself** — R from
its detector, Q from its oscillator, the rest from the horizons. Pinning
(`KR` to the white floor, `KQ` at the seed) is for comparative
experiments, not daily work: every pin tells the filter it knows better
than the board — and the board usually does not lie. If you want to see
*whether* the filter is right, the best single habit remains: `KL`, `SW`,
a one-hour log — and Appendix A, to know what to watch.

## Appendix E — Cheat sheet: commands, messages, LEDs

Everything in one place, for the bench. Each line is short; the full story is in
the part it points to, and Part 7 has every command in full.

### E.1 Commands

Serial at 115200 baud, any letter case, end each line with Enter; a line is cut
at 63 characters. An argument in `[ ]` may be left out: a setting typed bare
shows its current value (`SP` excepted, see its line). **Kept** says what keeps
a change over a reboot: **auto** = it saves itself; **ES …** = that save keeps
it (`ES` alone saves everything); **no** = never stored, a reboot forgets it;
**—** = an action or a report. Test mode (4.10) refuses every command that would
write the flash, and the calibrations.

**General**

| Command | What it does | Kept |
|---|---|---|
| `V` | version, credits, CRC-32 of the running image | — |
| `H` / `?` | the command list · `H TZ` the timezone page | — |
| `SW` | stacks, heap, uptime, MCU ppm, CPU load per task | — |
| `TL 0\|1` | per-task CPU load on the telemetry line | no |
| `RB` | warm reboot — unsaved changes are lost | — |
| `CR YES` | cold restart: settings and learned data wiped | — |
| `RUN` | only while a failed flash check holds the board: start it anyway (2.6) | — |

**Report and mode**

| Command | What it does | Kept |
|---|---|---|
| `RH` / `RD` | report human-readable (the tuner needs it) / tab-delimited | no |
| `RP` / `RR` | pause / resume the report | no |
| `F` | flush the frequency averages | — |
| `CS` | correction statistics over 100 … 100k corrections | — |
| `T [0\|1\|baud]` | GPS tunnel on USB for u-center: 1 or a baud 4800..921600 opens it, 0 closes it | — |
| `MH` / `MD` | holdover by hand / disciplined again | no |
| `TEST [ON\|OFF]` | test mode: loop off, DAC by hand, no flash writes (4.10) | no |

**Output (the DAC)**

| Command | What it does | Kept |
|---|---|---|
| `SP [n]` | set the DAC code 1..65535; `SP` alone sets the default 32767 | ES ALGO |
| `up1` `up10` / `dp1` `dp10` | code +1, +10 / −1, −10 (not during a calibration) | ES ALGO |
| `DAC [PWM\|DITH\|EXT]` | report with the Vctl check, or choose the output path | ES ALGO |
| `DV [v]` | volts at full code, 2.50..5.50 (3.30 PWM, 4.096 AD5680) | auto |
| `AV [x]` | divider ratio before the ADC pin, 1.00..10.00 | auto |
| `VS [VCC\|VREF]` | what feeds the PA0 divider | auto |
| `SPAN [CLR FULL\|REDUCED]` | span jumper (PB14): K and null per position; `CLR` forgets one | auto |
| `BL [%]` | TFT backlight 30..100 % (TFT builds) | auto |

**Calibration**

| Command | What it does | Kept |
|---|---|---|
| `C` | old 2-point centring of the code, ~2 min | — |
| `CT` | measure K and tune every loop, ~3 min (+8 on a gentle plant) — run it first | auto |
| `LC` | calibrate the phase detector, ~5 min — run it second | auto on PASS |
| `AP` | arm the picDIV by hand (algorithms 10–13 do it themselves) | — |
| `ACG g [cap]` | ACQ centring drive: 50..20000 LSB/V, max step 5..1000 LSB | ES LTIC |

**Algorithm, classic PID, learning**

| Command | What it does | Kept |
|---|---|---|
| `LA [n]` | the loop algorithm, 0..13 (12 and 13 need the LTIC detector) | ES ALGO |
| `LP [n]` | list the PID parameters of algorithm n, 0..9 (bare: the current one) | — |
| `KP` `KI` `KD n val` | gains of algorithm 3..7 | ES PID |
| `IL n val` | integrator clamp of algorithm 3..9 | ES PID |
| `BC [v]` / `BS [v]` | algorithm 8 blend crossover / scale, 0.0001..1.0 Hz | ES PID |
| `NS [n]` | algorithm 9 max step, 1..10000 LSB | ES PID |
| `LRN 0\|1\|R` | self-learning of algorithms 3–10: off / on / back to theory | ES FLAGS · `R` auto |
| `SAW 0\|1` | sawtooth (qErr) correction | ES FLAGS |
| `WU 0\|1` | OCXO warm-up at boot | auto |
| `SPL 0\|1` | boot animation | auto |

**LTIC (algorithm 10; 4.3)**

| Command | What it does | Kept |
|---|---|---|
| `LL` | list the LTIC parameters and state | — |
| `LNV` `LZO` `LRN [v]` | detector ns per volt, zero offset in V, range in ns (2 and up) — `LC` measures them | ES LTIC |
| `LAT` `LDT` `LIV [v]` | ACQ threshold (ns), DPLL→LOCK threshold, LOCK interval 1..600 s | ES LTIC |
| `AQP` `AQI` `AQD` `AQL` | ACQ stage Kp, Ki, Kd, I limit (Ki and Kd are stored but unused) | ES LTIC |
| `DPP` `DPI` `DPD` `DPL` | DPLL stage Kp, Ki, Kd, I limit | ES LTIC |
| `LKP` `LKI` `LKD` `LKL` | LOCK stage Kp, Ki, Kd, I limit | ES LTIC |
| `LPOL [-1\|0\|1]` | DAC→phase polarity; 0 = not set, the loop holds | ES LTIC |
| `LCV [V]` | ACQ centring target, 0..3.3 V (0 = mid range) | ES LTIC |
| `FA` `FAD` `FAL n` | damping window 10, 100 or 1000 s: both / DPLL / LOCK | ES LTIC |
| `LRM [0\|1]` | how a detector burst is read: 1 = a line at the edge, 0 = median | no |
| `LB` | detector counts since boot, and the last burst | — |

**LTIC-Lars (algorithm 11; 4.4)**

| Command | What it does | Kept |
|---|---|---|
| `LG [v]` | gain, 0..10000 (0 = from `CT`) | ES LTIC |
| `LD [v]` | damping, 0..1000 | ES LTIC |
| `LTC [s]` | time constant, 1..600 s | ES LTIC |
| `LFD [n]` | pre-filter divisor, 1..100 | ES LTIC |
| `LTO [V]` | phase target, 0..3.300 V | ES LTIC |
| `LPL [ns]` | lock window, 1..10000 ns | ES LTIC |
| `LPF [n]` | lock factor: the window holds for LPF × LTC, 1..100 | ES LTIC |
| `LTK [v]` | temperature feed-forward, ±32000 (0 = off) | ES LTIC |
| `LTR [V]` | temperature reference, 0..3.300 V | ES LTIC |

**Multi-level accumulator (algorithm 12; 4.5)**

| Command | What it does | Kept |
|---|---|---|
| `ML` | list the algorithm-12 parameters | — |
| `MG [v]` | gain, 0..10000 LSB/ns (0 = from `CT`) | ES ALGO |
| `MR [n]` | the level at which a correction is forced, 0..10 | ES ALGO |
| `MM [0\|1]` | corrections: 1 = calm, ramped; 0 = original | ES ALGO |
| `MLP <n> [ns]` | stored phase limit of level n (0..10), used with `MF 1` | ES ALGO |
| `MF [0-3]` | where the limits come from: formula, stored, sigma formula, measured | ES ALGO |
| `MFT [s]` | for `MF 3`: target time between corrections, 0 (= 3600) or 2048..65535 s | ES ALGO |

**Kalman (algorithm 13; 4.6)**

| Command | What it does | Kept |
|---|---|---|
| `KL` | list the filter state and what it has measured | — |
| `KR [ns]` | measurement noise, 0..1000 ns (0 = measure) | auto |
| `KQ [v]` | process noise, 0..1 (0 = adapt) | auto |
| `KT [s]` | estimator horizon, 10..10000 s | auto |
| `KC [s]` | controller horizon, 10..10000 s (0 = KT/3) | auto |
| `KF [s]` | horizon while a disturbance lasts, 10..250 s (0 = off) | auto |

**Holdover model and receiver (4.7, 4.8)**

| Command | What it does | Kept |
|---|---|---|
| `HM` | the holdover model's report | — |
| `HM 0\|1\|2` | steering off / auto / on | auto |
| `HM X BMP\|AHT\|INA\|LM75\|OFF` | the second input (X, P, A, TAU and MEM start the learning again) | auto |
| `HM P 0\|1` / `HM A 0\|1` | the pressure / ageing term | auto |
| `HM TAU <min>` / `HM MEM <h>` | the inputs' lag 10..720 min / memory 12..240 h | auto |
| `HM RESET` | start the learning again | — |
| `GI [0\|ANT JAM SPOOF\|ALL]` | integrity report; the faults that start a holdover | auto |
| `GE [deg\|OFF]` | elevation mask, 0..60° | auto |
| `GC [dBHz\|OFF]` | per-satellite C/N0 floor, 1..50 dBHz | auto |
| `CD [ns [user]\|OFF]` | antenna cable delay ±20000 ns, user delay ±1000000 ns | auto |
| `GNSS [list\|OFF]` | constellations: GPS GAL GLO BDS QZSS SBAS (GPS always kept) | auto |
| `GSIG [L1\|L1L2\|L1L5\|list\|OFF]` | an F9's signals; each system's L1 always kept (build 75) | auto |
| `GR [HOT\|WARM\|COLD]` | restart the receiver and set it up again (HOT when not given) | — |
| `SV 0\|1` | survey-in on a timing receiver (timing builds) | auto |
| `SVT [s\|DEF]` / `SVA [m\|DEF]` | survey-in minimum time 10..86400 s / accuracy 0.01..100 m (timing builds) | auto |

**Time and sensors**

| Command | What it does | Kept |
|---|---|---|
| `TZ [zone\|rule]` | timezone with DST, e.g. `TZ Adelaide` (`H TZ`) | auto |
| `TO <h[:mm]\|A>` | fixed UTC offset, or `A` = from the position (EU rule) | auto |
| `LT 0\|1` | show UTC / local time | auto |
| `PO <Pa>` | pressure offset, −5000..5000 Pa | auto |
| `AO <m>` | altitude offset, −3000..3000 m | auto |

**Saving and the flash ring (Part 9)**

| Command | What it does | Kept |
|---|---|---|
| `ES [grp]` | save everything, or one group: TZ PID LTIC FLAGS ALGO PO HM GNSS | — |
| `ER` | recall the saved settings (undo unsaved changes) | — |
| `EE` | erase the settings — defaults at the next boot | — |
| `EB` | print the saved record, for a backup | — |
| `EL <off> <hex>` … `EL END <len> <crc32>` | restore a record printed by `EB` | — |
| `EW` | flash wear | — |
| `FR` | flash ring status | — |

### E.2 What the board says by itself

These lines come without a command. `…` stands for what varies; a `·` separates
lines of one kind. They are the firmware's own words, in English in every
language of this manual. Part 3.1 goes through a whole start-up.

**Start-up**

| Message | Meaning · what to do |
|---|---|
| `Reset cause: …` | why the chip restarted: `POWER-ON/BROWN-OUT` power, `PIN/NRST` the button or a programmer, `SOFTWARE` `RB` or an upload, `…-WDG` a watchdog (none runs here: a fault) |
| `-> supply dipped: check the 3V3 rail under load` | follows a power-on reset: normal after switching on; if the board was not switched off, the 3V3 rail sagged — fix the supply |
| `WARNING: built without float printf - …` | compiled without Tools → C Runtime Library → **Newlib Nano + Float Printf/Scanf** (1.6): `LB`, `CS`, `KR`/`KQ` and the Kalman report print blanks. Set it, compile and upload again (build 79) |
| `Flash check: OK - image CRC32 …, as recorded after the upload` | the program is the one uploaded |
| `Flash check: first boot after an upload - CRC32 … recorded` | normal, once after each upload |
| `Flash check: not done - …` | the check could not run (the reason follows); the board starts as usual |
| `FLASH CHECK FAILED - THE FIRMWARE HAS STOPPED` | the program has changed since the upload; said every 15 s, the blue LED flickering. Upload again (the settings stay), or type `RUN` to start it at your own risk (2.6) |
| `Flash check: RUN - starting a firmware that failed its flash check` | you typed `RUN` |
| `image CRC32 … (… bytes of flash)` · `image CRC32 unavailable (linker symbols absent)` | in the banner: the CRC of the running image (1.8) · none on this build |
| `Flash ring: sector 7 ready` · `Flash ring: sector 7 blank/formatted (defaults)` | the settings store is there · new or wiped (normal on a first flash) |
| `Settings: recalled from flash ring` · `Settings: none stored (compile-time defaults)` | your settings applied · nothing saved yet (Part 3) |
| `Kalman: KR/KQ/KT recalled from flash ring` | algorithm 13's settings applied |
| `Live store: LRN + LC applied from flash ring` | learned data and the last operating point applied |
| `Initial PWM=… algo=… time_offset_min=…` | the code, algorithm and time offset the board starts with |
| `HW: control-voltage output failed to start` | the AD5680 or the dither engine did not start — check the output options in `gpsdo_config.h` and the wiring |
| `Hardware configured, creating RTOS objects...` · `Timers started` · `Starting FreeRTOS scheduler` | internal bring-up; all three always appear |
| `HW: … OK (I2C 0x…)` · `HW: … not found` | a sensor or display found, or not; one not found is left out and the rest runs |
| `HW: … enabled (…)` | a part that cannot answer (TM1637, TFT) or the LTIC input: built in, not checked |
| `HW: OLED 128x64 … init failed (I2C mutex timeout)` · `HW: LCD 20x4 … not found (check I2C addr / wiring)` | the display did not start — check its wiring and address |
| `TFT: init start (…)` | TFT bring-up; nothing after it = the wiring or `User_Setup.h` (1.4) |
| `TFT: … sprite (…) created` · `TFT: … sprite FAILED — direct-draw fallback` | the TFT's buffers · out of RAM: slower redraw, harmless |

**Receiver and survey-in (4.8)**

| Message | Meaning · what to do |
|---|---|
| `GPS init: probing baud rate...` · `GPS: NMEA traffic at …` · `GPS: UBX traffic at …` · `GPS detected at …` · `No GPS response at …` | looking for the receiver's baud rate |
| `GPS baud detect failed, defaulting to 9600` · `GPS: no response to baud probe, defaulting to 9600` | no receiver answered — check its wiring and power first |
| `GPS: disabling noisy NMEA at … baud` · `GPS: …/4 NMEA sentences disabled` · `GPS: sending UBX config at … baud` · `GPS init done` | the receiver is set up |
| `GPS: attempting upgrade to 38400 baud...` · `GPS: now at 38400 baud` · `GPS: retrying UBX config at 38400` · `GPS: baud switch failed, reverting` | moving the receiver to 38400 baud |
| `GPS: running at … baud (no UBX config)` · `GPS: clone/compatible module — baud probe only, no UBX config` · `GPS init done (no UBX config applied)` | no UBX set-up: a build for clones (`GPSDO_FAKE_UBLOX`) or without `GPSDO_UBX_CONFIG`, or no answer to the probe — the receiver runs as it is, on NMEA |
| `UBX: sending CFG-NAV5 (stationary mode)...` · `UBX: CFG-NAV5 ACK` · `UBX: CFG-NAV5 (min mask) ACK` | the stationary model is set |
| `UBX: CFG-NAV5 … — retrying with dynModel-only mask` · `UBX: minimal mask also …` · `UBX: CFG-NAV5 skipped — firmware may have locked nav config` · `UBX: GPSDO operates normally without stationary mode` · `UBX: NAK received` | the receiver refused a setting; harmless, it keeps its own |
| `GPS: UBX-TIM-TP enabled (sawtooth qErr)` · `GPS: TIM-TP enable not ACKed (receiver may lack it)` | `SAW` has its data · this receiver has none |
| `GPS: receiver …` · `GPS: no MON-VER answer - the receiver's generation is not known` | what the receiver says it is, and whether it takes a survey-in. Its name heads the lines below (`…:`, build 74): `LEA-M8T:`, `ZED-F9T:`, `u-blox 6:` where it names no model, `GPS:` if it has not said what it is; `LEA-T:` for all up to build 73 |
| `…: receiver at boot: …` · `…: receiver now: …` | a timing receiver's survey status and fix (never its position) |
| `…: survey-in limits … s, … mm` | the limits of a new survey-in (`SVT`, `SVA`) |
| `…: already in Time Mode … - not restarting it` | the surveyed position survived the reset: no new survey |
| `…: in Time Mode, but SVT / SVA have changed - a new survey-in to them` · `…: Time Mode off first …` | a `GR` after `SVT` or `SVA` changed: a survey to them all the same; an F9 is taken out of Time Mode first (build 74) |
| `…: starting survey-in (Time Mode)` · `…: survey-in command accepted` · `…: accepted CFG-…` · `…: monitoring via TIM-SVIN` | a survey-in starts; the clock shows `Sur` |
| `…: svin dur=…s acc=…mm valid=… active=…` | survey-in progress |
| `…: survey-in complete (…) — time-only fix active` | done: Time Mode |
| `…: no new survey-in under way - only the last one's flags; navigation mode (GR to try again)` | a survey started over a finished one, and in a minute the receiver showed it neither running nor in Time Mode: it is navigating; `GR` tries again (build 75) |
| `…: survey-in safety timeout (…) — continuing anyway` | the time ran out before the accuracy was met — usually a poor view of the sky; the board goes on |
| `…: the receiver has stopped its survey-in without a position (at … s)` | the receiver gave up; the board sets it up again (below) |
| `…: no TIM-SVIN/NAV-SVIN response — not in survey mode, stopping monitor` · `…: no start command ACKed — module may already be timing` | no survey status: the receiver may already be in Time Mode |
| `…: not a timing receiver - no survey-in is sent to it; navigation mode` · `…: refused, and no survey status from it - not a timing receiver; navigation mode` | a navigation receiver: no survey-in |
| `…: survey-in DISABLED (SV 0) — staying in nav mode` | `SV 0` |
| `Entering tunnel mode...` · `GPS tunnel active on this USB port.` · `T 0, typed here after a second's pause, closes it.` · `Tunnel mode exited.` | `T`: the tunnel for u-center, open until `T 0` |
| `GNSS: elevation mask … - set (…)` · `GNSS: C/N0 floor … - set (…)` · `GNSS: antenna cable delay … ns, user delay … ns - set (…)` · `GNSS: systems … - set (…)` · `GNSS: signals … - set (…)` | a receiver setting written (`GE`, `GC`, `CD`, `GNSS`, `GSIG`; also at boot and after a restart) |
| `GNSS: … - the receiver did not take it` | refused; the receiver keeps its own |
| `GNSS: systems … - already what the receiver runs` · `GNSS: signals … - already what the receiver runs` | nothing sent |
| `GNSS: the receiver may restart its tracking for this; a survey-in may start again` | after a change of systems |
| `GNSS: the receiver restarts its tracking for this; a survey-in may start again` | after a change of signals (build 75) |
| `GNSS: signals (GSIG) - only a Gen9 receiver has them: nothing sent` · `GNSS: signals (GSIG) - no answer for any of their keys: nothing sent` | `GSIG` on a receiver without per-signal keys |
| `GNSS restart: … start - holdover first` · `GNSS restart: UBX-CFG-RST sent (controlled software reset)` · `GNSS restart: done in … s` | `GR`; the loop holds over meanwhile |
| `GNSS restart: the receiver has taken no UBX command - set up again, not reset` · `… - but the receiver has taken no UBX command since` | a receiver without UBX is only set up again |
| `GNSS: the receiver has lost its settings - …` | it restarted by itself, stopped its survey-in, or sent no NMEA for 10 s |
| `GNSS: setting the receiver up again as at boot - the loop holds over meanwhile` · `GNSS: set up again in … s` | the board sets it up again |
| `GNSS: it is set up again once the calibration is over` · `GNSS: it is set up again 10 min after the last time, in … min` | the set-up waits |
| `GNSS integrity: … - starts a holdover (GI)` · `GNSS integrity: … - reported only (GI to act on it)` | antenna fault, critical jamming or spoofing; with `GI` it starts a holdover |
| `GNSS integrity: … - gone for a minute` | the fault is over |

**Holdover (A.5, 4.7)**

| Message | Meaning · what to do |
|---|---|
| `GPS fix lost — auto-holdover engaged` · `GPS 1PPS lost — …` · `GNSS receiver restart — …` · `GNSS integrity fault — …` | the reference went; the board holds over by itself |
| `PPS: … interval… not counted since the last report - TIM2 … counts in … ms (expected 10000000 +-500 in about 1000 ms)` | seconds the counter could not use, said before the next report (`RH` only, build 79): one long interval = pulses missing; intervals of about 1000 ms with counts far off = the 10 MHz into TIM2 (Part 6) |
| `… — manual holdover kept` | the same during `MH` |
| `GPS fix recovered — auto-holdover disengaged` · `GNSS receiver back after the restart — …` · `GNSS integrity fault gone — …` | a fix and 10 s of unbroken pulses: the loop takes over again |
| `GPS fix acquired` | the first fix after boot, or one back during `MH` |
| `Holdover: the model steers the DAC (…). Expected time error … at 2 h, … at 24 h (frozen DAC: …)` | the holdover model steers this holdover |
| `Holdover: DAC held where the loop left it (model still learning: … h of 24)` · `Holdover: DAC held where … (model: …)` | the DAC stays frozen; the reason is in brackets |
| `expected time error of a frozen DAC on this board: … at 2 h, … at 24 h` | what a frozen DAC is expected to cost here |
| `Holdover …: the model has moved the DAC … LSB; expected time error …` · `Holdover … (DAC held): expected time error …` | once an hour in a holdover |
| `Holdover over after …: the model moved the DAC … LSB; the loop takes over from there` | the end of a steered holdover |
| `Holdover model: steering stopped (…); the DAC stays where it is (model move … LSB)` | steering ended early: another algorithm, a calibration, test mode, `HM 0`, an input that jumped, or the DAC moved by something else |
| `Holdover model: learning from scratch (…)` | the model starts again: `HM RESET`, its inputs changed, settings recalled, the DAC path changed, a span move |

**The picDIV and the loop (Part 4)**

| Message | Meaning · what to do |
|---|---|
| `picDIV: armed (output stopped, waiting for 1PPS sync)` · `picDIV: arm released - output syncs on next 1PPS edge` | the divider is re-armed; a gap of about a second in its output is expected |
| `picDIV: no GPS fix or no 1PPS - arming deferred until both are back` | the arm waits for the reference |
| `LTIC: running UNCALIBRATED (run LC). Using nominal V-based phase.` | run `LC` |
| `LTIC: polarity unset - run 'LPOL -1' (or +1) then 'ES'. Holding.` · `LTIC ACQ: polarity unset — run 'LPOL -1' (or +1) then 'ES'. Holding.` | the loop does not steer until `LPOL` is set (`LC` measures it) |
| `LTIC: runaway (… Hz, phase railed, not converging) — freezing; check LPOL / re-centre.` | algorithm 10 ran away and froze — most often a wrong `LPOL`: check it, then bring the code back to the centre (`CT` finds it) |
| `LTIC autotune: lsb/Hz=…  dpll Kd=… Ki=…  acq_thresh=… ns` | `CT` has set algorithm 10's gains |
| `MLA: phase not answering corrections - re-arming picDIV` · `KAL: detector not following - re-arming picDIV` | algorithm 12 / 13 re-arms the divider by itself |
| `MLA: MG … LSB/ns disagrees with CT (…) - corrections scale with it. 'MG 0' derives it.` | a hand-set `MG` is far from what `CT` measured |
| `KAL: from CT/LC  res …` | algorithm 13's starting values, once |
| `KAL: disturbance (\|phase\| … ns) - controller … -> … s` · `KAL: calm for … s - controller … -> … s` | a disturbance: the short horizon (`KF`) while it lasts, then back |
| `KAL: no evidence either way for 30 min - trusting the detector again` | the filter believes the detector again |
| `LOOP: rail to rail with no lock - PWM … -> … in … s (…): diverging, not pulling in. …` | the loop swings from one end of the DAC to the other without locking — the line says what to try: `CT`, `LPOL`, or `LA 11`, which pulls in from far off |

**Warm-up and calibrations**

| Message | Meaning · what to do |
|---|---|
| `OCXO warming up, …s` · `…s remaining` · `OCXO warmup done` | the warm-up at boot (`WU`); the clock shows `OuP` |
| `Calibration started` · `Vctl=…V, waiting …s` · `f1=…` · `f2=…` · `Calibrated PWM=…` · `Calibration done` · `Tip: arm picDIV (AP) once the loop reports lock` | `C`; the clock shows `CAL` |
| `CT: calibrate + auto-tune started (3 points)` · `CT: PWM=… settle …` · `CT: f…=…` · `CT: K small — second pass, …` · `CT: K=… mHz/LSB  PWM(10MHz)=…` · `CT: new coefficients —` | `CT` at work; the clock shows `Ctu` |
| `CT: done — coefficients auto-saved to flash ring.` | `CT` done and saved |
| `CT: done, but the auto-save FAILED — run 'ES PID' manually.` | run `ES PID` |
| `CT: ERROR no 100 s average - 1PPS missing? Params unchanged.` · `CT: ERROR K out of range (… mHz/LSB) — check GPS fix…` · `CT: ERROR singular fit — aborting, params unchanged` | `CT` failed and changed nothing — check the fix and the 1PPS, then run it again |
| `CT: the span jumper has just moved - waiting for the switch` · `CT: the span jumper moved during the measurement - discarded, params unchanged` | leave the span jumper alone during `CT` |
| `LC: LTIC self-calibration started` · `LC: arming picDIV…` · `LC: measuring phase rate at PWM …` · `LC: on the ramp — collecting transit.` · `LC: t=…s V=…V n=…` · `LC: ns_per_volt=…` | `LC` at work; the clock shows `LC` |
| `LC: sweep rate … ns/s over … s, from the counter: …; before the arm … ns/s` · `LC: the counter gave no sweep rate (…) - keeping the one from before the arm, … ns/s` | where the sweep's rate came from: the counter over the transit, or the 100 s average before the arm (build 79, 3.3) |
| `LC: sawtooth taken out of the ramp's time axis - … samples, scatter … -> … mV` | the ramp fitted with the receiver's sawtooth taken out (build 79, 3.3) |
| `LC: sawtooth correction off (SAW 0) - ramp fitted as read` · `LC: sweep rate not measured - ramp fitted as read` · `LC: only … of … samples have their qErr - ramp fitted as read` · `LC: the sawtooth correction left more scatter (… -> … mV) - ramp fitted as read` · `LC: the sawtooth-corrected fit failed - ramp fitted as read` | the ramp fitted as read, as up to build 78; the line says why |
| `LC: PASSED — clean ramp transit at a measured rate; auto-saved to flash ring.` | `LC` done and saved |
| `LC: WEAK result — …check detector/RC, then re-run LC (not auto-saved).` | doubtful and not saved — check the detector, run `LC` again |
| `LC: ERROR no GPS fix or no 1PPS to sync the picDIV to — aborting.` · `LC: ERROR the phase did not reach the ramp after two arms — check picARM / pulse path; aborting.` · `LC: ERROR too few points — aborting, params unchanged` | `LC` failed and changed nothing |
| `LC: falling transit (interval shrinks as frequency rises) — check LPOL sign` · `LC: anchor slope … ns/V is above what the ramp gives over this transit (at most …) — the local fit did not converge.` | check `LPOL` and the detector |
| `LC: anchor slope … ns/V is above the transit's average …, as the ramp gives when the transit ends near the anchor (x…) - kept.` | nothing to do: the sweep ended not far above the anchor, so its average lies lower on the ramp, where it rises faster; the anchor's own slope is the right one (build 79) |
| `LC: no GPS fix or no 1PPS — skipping picDIV arm (phase may be unsynced)` · `LC: rate not verified in band …` · `LC: no rate measurement — using commanded … ns/s` · `LC: no 100 s average yet — retrying.` | `LC` goes on with less to go on; a `WEAK` result may follow |

**The span jumper (Part 7, Output)**

| Message | Meaning · what to do |
|---|---|
| `SPAN: FULL -> REDUCED …` · `SPAN: REDUCED -> FULL …` | the jumper has moved (`moved while powered off` when it was done with the power off) |
| `SPAN: code … -> …  (… same voltage on the EFC pin)` | the code is remapped, so the frequency stays |
| `SPAN: ** the oscillator is outside the reach of this span.` | move the jumper back and let it settle first |
| `SPAN: no code pair known for these two positions yet - code kept,` | no remap yet: the loop re-acquires, and the pair is learned at the next lock |
| `SPAN: pair measured - …` · `SPAN: pair measured by CT` · `SPAN: no pair is measured …` | the two codes that give one voltage in both positions |
| `SPAN: … is … Hz from its null … - not a null` | a code refused as a null: the shifter and PB14 did not switch together, or the null is old |
| `SPAN: in holdover - the code is not a null; …` · `SPAN: the code was set by hand (SP/up/dp) - not a null; …` | no pair from a code that is not a null |
| `SPAN: no calibration for … yet - the loop runs on …'s until CT has measured it` · `SPAN: starting CT to calibrate …` · `SPAN: CT for … waits for …` | a new position calibrates itself as soon as it can |
| `SPAN: CT failed in … - again in … min; …` · `SPAN: CT failed … times in … - giving up until the next power-on; type CT to try again` | the automatic `CT` failed |
| `SPAN: ** CT in … measured the same plant as … (ratio …).` | the old calibration was made in the wrong position and is forgotten |
| `SPAN: K … mHz/LSB (CT in …)` · `SPAN: … has its own calibration now` · `SPAN: first run with span sensing - …` | a position's calibration |
| `SPAN: the stored code is already …'s …` · `SPAN: the stored code is …'s - the span record moved to … and the live store had not followed` | the stored code checked against the jumper |
| `SPAN: LG is a manual gain in LSB - set for the other span (LG 0 = auto from CT)` · the same for `MG` and `LTK` | a hand-set gain is not rescaled: set it again |
| `SPAN: auto-save FAILED - run 'ES' to keep the span state` | run `ES` |

**Firmware faults**

| Message | Meaning · what to do |
|---|---|
| `!!! FreeRTOS configASSERT failed` · `!!! file: …` · `!!! line: …` | the firmware has stopped; the blue LED flashes rapidly, then stops. Note the lines, press reset or cycle the power, report it (10.1) |
| `!!! FreeRTOS STACK OVERFLOW` · `!!! task: …` · `!!! FreeRTOS MALLOC FAILED (heap exhausted)` | the blue LED flashes rapidly. Note the lines, restart the board (reset, or `RB` if the console still answers), report it (10.1) |

### E.3 Replies to commands

A setting answers with its name and value (`lock_ns_lim=100`, `k_T=100 s`), then
one of the brackets below. The full answers of the reports — `LL`, `KL`, `HM`,
`GI`, `DAC` and the rest — are in Part 7 and in 4.9.

| Reply | Meaning · what to do |
|---|---|
| `[auto-saved: …]` · `saved` | written to the flash (`saved`: `KR` `KQ` `KT` `KC` `KF`) |
| `[not saved — run 'ES …' to keep it]` | in RAM until that save; a reboot forgets it |
| `[not saved — run 'ES …' after TEST OFF to keep it]` | the same, in test mode |
| `[not saved — value out of range; accepted range shown above]` | the value was refused; nothing changed |
| `LIV: 1..600 s (LOCK correction interval)` and the like | an argument refused: the command's name, what it takes, what it is |
| `[AUTO-SAVE FAILED — run 'ES ' manually: …]` | the flash write failed: run `ES`; if it fails again, look at `FR` and `EW` |
| `…: not in test mode - it writes to the flash (TEST OFF first)` · `…: not in test mode - a calibration moves the DAC itself (TEST OFF first)` | test mode refuses every flash write and the calibrations (4.10) |
| `Busy: calibration in progress — PWM change ignored (wait for LC/CT to finish).` | `SP`, `up` and `dp` wait for the end of the calibration |
| `TEST: busy - try again` · `TEST: a save to the flash is under way - try again` | type it again in a moment |
| `TEST: not during a calibration` · `TEST: not during the OCXO warm-up` | wait for the end |
| `T: not while the receiver restarts (GR) - try again when it is done` | wait for `GNSS restart: done` |
| `Switching to GPS tunnel mode (bridge on USB)` · `open until T 0 - here, or typed into the tunnel after a second's pause` · `T: closing the GPS tunnel` | `T` opens the tunnel, `T 0` closes it (build 75) |
| `T: the GPS tunnel is not open` · `T: the GPS tunnel is open already - T 0 closes it` | `T 0` with no tunnel open; `T` with one open |
| `Unknown command: …` · `Type H for help` | a typo, or the command of a feature not built in |
| `LA 12: needs the LTIC phase detector …` · `DAC: … is not compiled into this build` · `picDIV support not compiled in (GPSDO_PICDIV)` | not in this build (`gpsdo_config.h`) |
| `LC: WARNING — no CT calibration yet, …` | `LC` before `CT`: it goes on, but run `CT` first |
| `Saving …` · `Done.` · `Settings saved (flash ring).` · `ES usage: …` | `ES` · a group name it does not know |
| `Settings recalled (flash ring).` · `Settings: no valid slot in ring (defaults).` | `ER` |
| `Settings: ring erased — defaults on next boot.` · `Settings: ring erase FAILED (flash locked?).` | `EE`, `CR YES` |
| `Cold restart wipes settings (PWM, model, calibration, LTIC). Type 'CR YES' to confirm.` | `CR` without `YES` |

### E.4 The LED clock and the board LEDs

**The LED clock (TM1637, HT16K33; 5.4).** From the top, the first that applies:

| Shows | Meaning |
|---|---|
| `----` | the board is starting |
| `tESt` | test mode (4.10): the loop is off |
| `OuP` + spinner | the OCXO warm-up |
| `Sur` + spinner | survey-in |
| `CAL` + spinner | calibration `C` |
| `Ctu` + spinner | calibration `CT` |
| `LC` + spinner | calibration `LC` |
| `oooo` | no GPS fix |
| `HH:MM`, colon blinking | the time, UTC or local (`LT`, `TO`, `TZ`); a 6-digit TM1637 shows `HH.MM.SS`, its points blinking |

The spinner is one segment circling the lower half of the fourth digit, a step
every 200 ms. A 6-digit TM1637 leaves its last two digits blank while it shows a
word.

**The board LEDs (5.5).**

| LED | State | Meaning |
|---|---|---|
| yellow (PB8) | off | no GPS fix, and not in holdover |
| yellow (PB8) | steady | fix |
| yellow (PB8) | slow blink, 1 s | holdover by hand (`MH`), with or without a fix |
| yellow (PB8) | fast blink, 200 ms | fix or 1PPS lost: holdover by itself |
| blue (PC13) | once a second | the firmware runs |
| blue (PC13) | rapid | a firmware fault (E.2), or a failed flash check (2.6) |
| blue (PC13) | steady on or off | the firmware is not running |

## Appendix F — Cheat sheet: BlackPill pins

Which pin of the WeAct BlackPill STM32F411CE does what, in the groups you wire
them in; the names are the ones printed on the board. The definitions live in
`gpsdo_config.h` (`PIN_…`), the TFT's in TFT_eSPI's `User_Setup.h` (1.4) and the
external DAC's in `gpsdo_dac_ext.h`, whose header also holds the full audit: why
each pin that looks free is taken. The switches that bring each group in are in
1.3. The base design — the STM32, the GPS and the OCXO around them — is André
Balsa's, and his schematic is in
[his repository](https://github.com/AndrewBCN/STM32-GPSDO).

**Core (André Balsa's design)**

| Pin and function | Notes |
|---|---|
| **PA9** Serial1 TX → GPS RX | the GPS UART |
| **PA10** Serial1 RX ← GPS TX | |
| **PB10** GPS 1PPS | TIM2 CH3 input capture: the OCXO count is caught at each pulse |
| **PA15** OCXO 10 MHz | TIM2 external clock (ETR); a clean logic-level square wave |
| **PB9** control voltage, PWM | TIM4 CH4: PWM and the dither engine (`DAC PWM`, `DAC DITH`), through the RC filter to the EFC |
| **PB1** control voltage, read back | ADC, 3.3 V at most — behind a divider if the EFC swings higher (`AV`) |
| **PA0** 5 V rail ÷ 2, or the reference | ADC (`VS`) |
| **PB6** I2C1 SCL | sensors and I2C displays |
| **PB7** I2C1 SDA | AHT 0x38, BMP280 0x77, INA219 0x40, LM75 0x48, OLED 0x3C, HT16K33 0x70, the LCD's expander |
| **PC13** blue LED | on the BlackPill: the heartbeat (E.4) |
| **PB8** yellow LED | fix and holdover (E.4) |

**Phase detector and picDIV (`GPSDO_LTIC`, `GPSDO_PICDIV`)**

| Pin and function | Notes |
|---|---|
| **PA1** the detector's 1 nF ramp capacitor | ADC1 IN1, read at the PPS edge; then the same pin holds it at 0 V for 5 µs (`GPSDO_LTIC_ACTIVE_RESET`), so no reset transistor is needed |
| **PB3** picDIV ARM | the GPS 1PPS drives the picDIV's sync input directly |

**External DAC, AD5680 (`GPSDO_DAC_EXT`, bit-banged)**

| Pin and function | Notes |
|---|---|
| **PB0** SCLK | |
| **PB2** DIN | BOOT1: no pull-up on this trace |
| **PB4** SYNC | also the TM1637's DIO: with the DAC built in, the TM1637 is left out |

**SPI TFT (SPI1; set in `User_Setup.h`)**

| Pin and function | Notes |
|---|---|
| **PA5** SCLK | |
| **PA7** MOSI | |
| **PA6** MISO | TFT_eSPI takes it, though the panel is only written |
| **PB13** CS | |
| **PB12** DC | |
| **PB15** RST | |
| **PB5** backlight | P-MOSFET stage at 20 kHz (`BL`) |

**Optional**

| Pin and function | Notes |
|---|---|
| **PB14** span jumper sense | jumper to GND = REDUCED, open = FULL (`GPSDO_SPAN_SENSE`, on by default; `SPAN`) |
| **PA2** Serial2 TX → HC-06 RX | Bluetooth at 57600 (`GPSDO_BLUETOOTH`, `GPSDO_BLUETOOTH_PARALLEL`; 1.7) |
| **PA3** Serial2 RX ← HC-06 TX | |
| **PA8** TM1637 CLK | the LED clock (`GPSDO_TM1637`, `GPSDO_TM1637_6`) |
| **PB4** TM1637 DIO | not together with the AD5680 (above) |
| **PB5** 2 kHz test square wave | `GPSDO_GEN_2kHz_PB5`, off by default; takes PB5 from the backlight |

**Taken by the BlackPill itself**

| Pin and function | Notes |
|---|---|
| **PA11, PA12** USB D−, D+ | the console and the GPS tunnel (`T`) |
| **PA13, PA14** SWD | the ST-Link |
| **PC14, PC15** 32.768 kHz crystal | free when it is not fitted |

**Looks free, is not**

| Pin and function | Notes |
|---|---|
| **PA4** SPI1's NSS | keep it clear while the TFT is on SPI1 |
| **PA6** TFT MISO | see above |
| **PB6, PB7** I2C1 | `Wire.begin()` takes them |
| **PA9, PA10** Serial1 | the GPS |
| **PA8** I2C3 SCL and MCO1 | the core has been seen to reconfigure it: fine for a level that is set again before each use, poor for a clock or data line |

**Free for a new signal:** PC14 and PC15 first, when the crystal is not fitted;
PB14 only with `GPSDO_SPAN_SENSE` off; PB2 is BOOT1, and the AD5680's DIN when
that is built. **No ADC channel is free:** PA0–PA7, PB0 and PB1 are all taken,
so a new measurement shares a channel through a jumper, as `VS VREF` does on
PA0's divider.
