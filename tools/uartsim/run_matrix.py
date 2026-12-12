#!/usr/bin/env python3
"""Drive the firmware's own rx_talks() with simulated UART streams.

For every pair of (transmit baud, listen baud) among the five candidates, take
real NMEA text - and (build 72) a receiver's UBX answer to the probe - put it
through an 8N1 transmitter at the first rate and a bit-sampling receiver at
the second, and hand the resulting bytes to the C function compiled from
gpsdo_gps.cpp. Twice: with the bytes a framing error spoils dropped, as a
textbook receiver does, and kept, as the STM32 core does.

Expected: a full diagonal - the stream's own kind, a sentence or a frame - and
nothing else. Anything off the diagonal is a baud rate the firmware would
adopt wrongly, which is the bug this test exists for.
"""
import subprocess, sys, os
from uart import tx_bits, rx_uart, nmea_burst, ubx_answer

BASE  = 921600
RATES = [9600, 19200, 38400, 57600, 115200]
CHK   = os.environ.get("NMEACHK", "/tmp/nmeachk")

def firmware_says(data: bytes) -> int:
    """0 nothing, 1 a whole NMEA sentence, 2 a whole UBX frame."""
    r = subprocess.run([CHK], input=data, capture_output=True)
    return int(r.stdout.strip() or b"-1")

def firmware_says_nmea(data: bytes) -> bool:
    return firmware_says(data) == 1

def matrix(title, make, want, keep_fe):
    print(title)
    hdr = "tx \\ rx"
    print(f"{hdr:>10} " + " ".join(f"{r:>10}" for r in RATES))
    bad = []
    for tx in RATES:
        row = []
        for rx in RATES:
            hits = wrong = trials = 0
            for seed in range(4):
                payload = make(tx, seed)
                os_tx = BASE // tx
                for shift in range(0, os_tx, max(1, os_tx // 3)):
                    level = [1]*shift + tx_bits(payload, os_tx)
                    got   = bytes(rx_uart(level, BASE // rx, keep_fe))
                    trials += 1
                    k = firmware_says(got)
                    if k == want: hits += 1
                    elif k != 0: wrong += 1
            row.append(f"{hits}/{trials}" + (f"+{wrong}" if wrong else ""))
            if (tx == rx and hits != trials) or (tx != rx and hits) or wrong:
                bad.append((tx, rx, hits, wrong, trials))
        print(f"{tx:>10} " + " ".join(f"{c:>10}" for c in row))
    print()
    return bad

def main():
    print("Firmware rx_talks() vs symulowany UART")
    print("wiersz = baud modulu, kolumna = baud na ktorym firmware slucha")
    print("(+N: zla odpowiedz - NMEA wziete za UBX albo odwrotnie)\n")
    bad = []
    for keep_fe, how in ((False, "bajty z bledem ramki odrzucone"), (True, "bajty z bledem ramki zachowane (STM32)")):
        bad += matrix(f"NMEA, {how}:", lambda tx, seed: nmea_burst(seed=seed), 1, keep_fe)
        bad += matrix(f"odpowiedz UBX na sonde, {how}:", lambda tx, seed: ubx_answer(tx, seed=seed), 2, keep_fe)
    if bad:
        print("BLEDY:")
        for tx, rx, h, w, t in bad:
            kind = "przegapiony prawdziwy strumien" if tx == rx and h != t else "FALSZYWA detekcja"
            print(f"   tx {tx} / rx {rx}: {h}/{t} (+{w})  <- {kind}")
        return 1
    print("przekatne pelne, poza przekatnymi pusto — brak falszywych detekcji")

    # Why the criterion changed, kept as a live check rather than a comment:
    # the case that broke the previous "one '$' arrived" rule.
    payload = nmea_burst(seed=0)
    level   = tx_bits(payload, BASE // 38400)
    got     = bytes(rx_uart(level, BASE // 57600))
    print()
    print("Kontrola regresji — modul 38400 nasluchiwany na 57600:")
    print(f"   bajt '$' w smieciach       : {'JEST' if 0x24 in got else 'brak'}"
          f"  <- stare kryterium by tu klamalo")
    print(f"   pelne zdanie z suma kontr. : {'JEST' if firmware_says_nmea(got) else 'brak'}"
          f"  <- nowe kryterium odrzuca")
    if 0x24 not in got:
        print("   UWAGA: przypadek regresji nie odtworzyl sie — sprawdz symulator")
    if firmware_says_nmea(got):
        print("   BLAD: nowe kryterium tez to przepuszcza")
        return 1

    # And build 72's: the active probe and the check after the switch to 38400
    # took any byte for an answer. A receiver at another rate gives bytes.
    print()
    print("Kontrola regresji — sonda (build 72): odpowiedz z innej predkosci, nasluch na 38400:")
    for tx in (9600, 115200):
        level = tx_bits(ubx_answer(tx, seed=0), BASE // tx)
        got   = bytes(rx_uart(level, BASE // 38400, True))
        print(f"   z {tx:>6}: bajtow {len(got):>3}  <- stare kryterium (dowolny bajt) "
              f"{'by tu klamalo' if got else '- brak bajtow'}; cala ramka: "
              f"{'JEST' if firmware_says(got) else 'brak'}")
        if not got:
            print("   UWAGA: przypadek regresji nie odtworzyl sie — sprawdz symulator")
        if firmware_says(got):
            print("   BLAD: nowe kryterium to przepuszcza")
            return 1
    return 0

if __name__ == "__main__":
    sys.exit(main())
