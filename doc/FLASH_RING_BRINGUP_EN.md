# Flash Ring Buffer — Hardware Bring-Up Procedure

**English** | [Polski](FLASH_RING_BRINGUP_PL.md) | [Español](FLASH_RING_BRINGUP_ES.md)

📄 PDF: [English](FLASH_RING_BRINGUP_EN.pdf) · [Polski](FLASH_RING_BRINGUP_PL.pdf) · [Español](FLASH_RING_BRINGUP_ES.pdf)

📖 [Project home](../README.md) · [Manual](README_EN.md)

The wear-levelled ring buffer stores both "live" data (learned drift/damping, LC
calibration, last PWM) and the settings block in flash **sector 7** (0x08060000,
128 KB) — the last sector, chosen so firmware keeps the maximum contiguous space
below it. Records are typed, so settings and live data share one ring without
colliding. The ring is always on from v0.96: there is no switch, `FR` only says
so, and `EW` reports wear.

The core logic is unit-tested on a PC (`tools/flashring/run.sh`: the firmware's
own ring core against a sector in RAM, wraps and failed writes included). Bring
the flash side up deliberately, with a backup, the first time.

## 0. Backup first (recommended)

With the J-Link (or ST-Link), dump the whole flash so you can restore if needed:

```
JLinkExe -device STM32F411CE -if SWD -speed 4000
> savebin backup_full.bin 0x08000000 0x80000
> exit
```

To restore later: `loadbin backup_full.bin 0x08000000`.

## 1. Confirm firmware fits below sector 7

Check the compile size line: `Sketch uses NNNNNN bytes ...`

`NNNNNN` must stay **below 393216** (0x08060000 - 0x08000000) — that is where
sector 7 and the ring begin. Build 73 of v1.10 measures 346 224 B (338 KB);
against the 384 KB available that leaves ~46 KB of head-room. The banner's own
figure is a few hundred bytes higher (the manual, 1.8): go by the larger. If a
future build nears 384 KB, trim the firmware **before** flashing.

Ignore the percentage the IDE prints. It reports against the full 512 KB, so a
338 KB build shows as "66%" — but sector 7 is spoken for by the ring, and
against the 384 KB firmware may actually use, the real figure is ~88%.

## 2. Check the ring with `EW`

`FR` answers `flash_ring: always on (settings + live data in sector 7)`. Then
`EW`. Expect on a virgin sector:

```
Flash ring: erase cycles=1  slots used=0/255  (sector 7, 0x08060000)
```

`erase cycles=1` is normal: the first `begin` finds no valid header, erases
once, and lays down a fresh one. `slots used=0` because nothing has been saved
yet.

## 3. Force a save, confirm it persists

Run a successful `LC` (which saves at once) or an `ES`, or let the live store
save on its own (the drift moved by more than 8 LSB, at most once in 20 min).
Then `EW` shows one slot more. Power-cycle the unit. On boot you should see:

```
Flash ring: sector 7 ready
Settings: recalled from flash ring
Live store: LRN + LC applied from flash ring
```

The second line comes once an `ES` has saved the settings, the third once `LC`
has saved its calibration. Run `EW` again — the same slot count, and the saved
values are back. This proves the write survived a reboot — the whole point.

## 4. Garbage/erase safety (optional, thorough)

Erase only sector 7 with the J-Link and reboot:

```
> erase 0x08060000 0x0807FFFF
```

On boot the firmware must detect the blank sector
(`Flash ring: sector 7 blank/formatted (defaults)`), lay down a fresh ring and
start from defaults — no hang, no garbage. `EW` counts `erase cycles=1` again:
the count lived in the sector you erased. Verifies the robustness path.

## 5. Back to defaults

There is no switch to turn the ring off: the settings live in it too. `CR YES`
wipes the settings and the learned data and restarts from compile-time defaults
(the firmware's own erase, which keeps the erase count); erasing sector 7 as in
step 4 does the same from outside.

## 6. Flashing new firmware later (important)

- **Bootloader / DFU / Arduino IDE upload**: writes only the firmware sectors
  (0-6). The ring in sector 7 survives, and with it the settings, the
  calibration and the learned data.
- **J-Link/ST-Link "Erase Chip" / full-chip erase**: wipes everything, including
  learned data and calibration. To keep them, erase only sectors 0-6:

```
> erase 0x08000000 0x0805FFFF
> loadbin firmware.bin 0x08000000
```

- If the ring is wiped, the firmware simply relearns/recalibrates from
  defaults — nothing breaks, you just lose the accumulated tuning.

## Rollback

If anything misbehaves, `CR YES` (or step 4) starts from defaults without a
reflash. Restore `backup_full.bin` if flash contents were disturbed.
