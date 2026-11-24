# Bufor pierścieniowy Flash — procedura uruchomienia na sprzęcie

[English](FLASH_RING_BRINGUP_EN.md) | **Polski** | [Español](FLASH_RING_BRINGUP_ES.md)

📄 PDF: [English](FLASH_RING_BRINGUP_EN.pdf) · [Polski](FLASH_RING_BRINGUP_PL.pdf) · [Español](FLASH_RING_BRINGUP_ES.pdf)

📖 [Strona projektu](../README.md) · [Instrukcja](README_PL.md)

Bufor pierścieniowy z równoważeniem zużycia przechowuje dane „żywe” (nauczony
dryf/tłumienie, kalibracja LC, ostatni PWM) i blok ustawień w **sektorze 7**
Flasha (0x08060000, 128 KB) — ostatni sektor, wybrany tak, by firmware zachował
maksymalną ciągłą przestrzeń poniżej. Rekordy są typowane, więc ustawienia
i dane live dzielą jeden pierścień bez kolizji. Od v0.96 pierścień jest zawsze
włączony: nie ma przełącznika, `FR` tylko to mówi, a `EW` podaje zużycie.

Rdzeń logiki jest przetestowany na PC (`tools/flashring/run.sh`: rdzeń
pierścienia z firmware na sektorze w RAM, z zawinięciami i nieudanymi zapisami).
Za pierwszym razem uruchamiaj świadomie, z kopią zapasową.

## 0. Najpierw kopia zapasowa (zalecane)

J-Linkiem (lub ST-Linkiem) zrzuć cały Flash, by móc przywrócić w razie potrzeby:

```
JLinkExe -device STM32F411CE -if SWD -speed 4000
> savebin backup_full.bin 0x08000000 0x80000
> exit
```

Przywrócenie później: `loadbin backup_full.bin 0x08000000`.

## 1. Potwierdź, że firmware mieści się poniżej sektora 7

Sprawdź linię rozmiaru: `Sketch uses NNNNNN bytes ...`

`NNNNNN` musi pozostać **poniżej 393216** (0x08060000 − 0x08000000) — tam
zaczyna się sektor 7 i pierścień. Build 73 wersji v1.10 mierzy 346 224 B
(338 KB), czyli ~46 KB zapasu względem dostępnych 384 KB. Liczba z banera jest
o kilkaset bajtów większa (podręcznik, 1.8): bierz większą. Jeśli przyszły build
zbliży się do 384 KB, odchudź firmware **przed** wgraniem.

Nie sugeruj się procentem z IDE. Liczy on od pełnych 512 KB, więc build 338 KB
pokazuje „66%” — ale sektor 7 jest zajęty przez pierścień, a względem 384 KB,
których firmware naprawdę może użyć, prawdziwa liczba to ~88%.

## 2. Sprawdź pierścień przez `EW`

`FR` odpowiada `flash_ring: always on (settings + live data in sector 7)`.
Następnie `EW`. Na dziewiczym sektorze spodziewaj się:

```
Flash ring: erase cycles=1  slots used=0/255  (sector 7, 0x08060000)
```

`erase cycles=1` jest normalne: pierwszy `begin` nie znajduje ważnego nagłówka,
kasuje raz i zakłada świeży. `slots used=0`, bo nic jeszcze nie zapisano.

## 3. Wymuś zapis, potwierdź trwałość

Puść udaną kalibrację `LC` (zapisuje od razu) albo `ES`, albo poczekaj, aż dane
live zapiszą się same (dryf zmienił się o więcej niż 8 LSB, nie częściej niż raz
na 20 min). Wtedy `EW` pokaże o jeden slot więcej. Zresetuj zasilanie. Przy
starcie powinieneś zobaczyć:

```
Flash ring: sector 7 ready
Settings: recalled from flash ring
Live store: LRN + LC applied from flash ring
```

Druga linia pojawia się, gdy `ES` zapisał ustawienia, trzecia, gdy `LC` zapisało
kalibrację. Ponownie `EW` — ta sama liczba slotów, a zapisane wartości wróciły.
To dowód, że zapis przeżył restart — o to właśnie chodzi.

## 4. Bezpieczeństwo śmieci/kasowania (opcjonalne, dokładne)

Skasuj J-Linkiem tylko sektor 7 i zresetuj:

```
> erase 0x08060000 0x0807FFFF
```

Przy starcie firmware musi wykryć pusty sektor
(`Flash ring: sector 7 blank/formatted (defaults)`), założyć świeży pierścień
i wystartować od wartości domyślnych — bez zawieszenia, bez śmieci. `EW` znów
pokaże `erase cycles=1`: licznik był w skasowanym sektorze. To weryfikuje
ścieżkę odporności.

## 5. Powrót do wartości domyślnych

Pierścienia nie da się wyłączyć: są w nim też ustawienia. `CR YES` kasuje
ustawienia i dane nauczone i startuje od wartości domyślnych z kompilacji
(własne kasowanie firmware, licznik kasowań zostaje); skasowanie sektora 7 jak
w kroku 4 robi to samo z zewnątrz.

## 6. Wgrywanie nowego firmware później (ważne)

- **Bootloader / DFU / Arduino IDE** zapisuje tylko sektory firmware (0–6);
  pierścień w sektorze 7 przetrwa, a z nim ustawienia, kalibracja i dane
  nauczone.
- **Pełne kasowanie układu J-Link/ST-Link** czyści wszystko. By zachować
  kalibrację i uczenie, kasuj tylko sektory 0–6:

```
> erase 0x08000000 0x0805FFFF
> loadbin firmware.bin 0x08000000
```

- Jeśli pierścień zostanie wyczyszczony, firmware uczy się/kalibruje od nowa —
  nic się nie psuje, tracisz tylko nagromadzone dostrojenie.

## Wycofanie

Jeśli coś się psuje, `CR YES` (albo krok 4) startuje od wartości domyślnych bez
ponownego wgrywania. Przywróć `backup_full.bin`, jeśli zawartość Flasha została
naruszona.
