# GPSDO v1.10 — Kompletna instrukcja obsługi (od zera do synchronizacji)

[English](MANUAL_EN.md) | **Polski** | [Español](MANUAL_ES.md)

📄 PDF: [English](MANUAL_EN.pdf) · [Polski](MANUAL_PL.pdf) · [Español](MANUAL_ES.pdf)

📖 [Strona projektu](../README.md) · [README](README_PL.md) · [Lista zmian](CHANGELOG_PL.md) · [Tuner](README_TUNER_PL.md)

**Firmware:** GPSDO v1.10.79rt, autor jmnlabs (na podstawie oryginalnego GPSDO
André Balsy, pętli PI Larsa Waleniusa, akumulatora wielopoziomowego Alana
Cashina oraz autorskiego filtru Kalmana)
**Płytka:** WeAct BlackPill STM32F411CE · **OCXO:** 10 MHz (np. Vectron C4550)
**GPS:** odbiornik u-blox na Serial1 (LEA-M8T / NEO-M8T / ZED-F9T lub NEO-6M/7M)


**Autor:** Jarosław Marek Niewiński (jmnlabs)
**Asystenci:** Claude Opus 5 (Anthropic) · GLM-5.3 Max (Z.ai) · Qwen3.8-Max —
polską i hiszpańską wersję tego podręcznika przetłumaczył GLM-5.3 Max,
a poprawił Claude

Ta instrukcja niczego nie zakłada. Jeśli nigdy nie kompilowałeś firmware'u,
nie programowałeś mikrokontrolera ani nie korzystałeś z terminala szeregowego,
zacznij od Części 1 i wykonuj po kolei dokładnie to, co tam opisano. Przy
każdym kroku podano, co wpisać i co powinno się pojawić. Nic ważnego nie
zostało „jako ćwiczenie dla czytelnika”.

> **Streszczenie w 60 sekund:** zainstaluj Arduino IDE z pakietem STM32
> (w wersji innej niż 3.0.0), otwórz szkic, wybierz wyświetlacz
> w `gpsdo_config.h`, skompiluj z biblioteką *Newlib Nano + Float
> Printf/Scanf* i wgraj firmware przez ST-Link albo DFU. **Nigdy nie wymazuj
> całego układu (Erase Chip)** — ustawienia i kalibracja są zapisane
> w sektorze 7 pamięci flash i tylko pełne wymazanie może je zniszczyć.
> Następnie przez port szeregowy z prędkością 115200 bodów: `CT`, poczekaj,
> `LC`, poczekaj, `LA 12`, `SAW 1`, `ES`. Obserwuj, jak faza utrzymuje się
> blisko zera. Gotowe.

---

## Spis treści

- [Część 1 — Kompilacja firmware'u](#część-1--kompilacja-firmwareu)
- [Część 2 — Wgrywanie i zasada sektora 7](#część-2--wgrywanie-i-zasada-sektora-7)
- [Część 3 — Pierwsze uruchomienie: kalibracja, algorytm, zapis](#część-3--pierwsze-uruchomienie-kalibracja-algorytm-zapis)
- [Część 4 — Czternaście algorytmów (0–13) i ich parametry](#część-4--czternaście-algorytmów-013-i-ich-parametry)
- [Część 5 — Wyświetlacze: znaczenie każdego pola](#część-5--wyświetlacze-znaczenie-każdego-pola)
- [Część 6 — Telemetria przez port szeregowy (raport sześciowierszowy)](#część-6--telemetria-przez-port-szeregowy-raport-sześciowierszowy)
- [Część 7 — Wykaz poleceń (wszystkich)](#część-7--wykaz-poleceń-wszystkich)
- [Część 8 — Tuner na PC](#część-8--tuner-na-pc)
- [Część 9 — Ustawienia, flash ring i zużycie pamięci](#część-9--ustawienia-flash-ring-i-zużycie-pamięci)
- [Część 10 — Rozwiązywanie problemów](#część-10--rozwiązywanie-problemów)
- [Aneks A — Jak działa GPSDO, w prostych słowach](#aneks-a--jak-działa-gpsdo-w-prostych-słowach)
- [Aneks B — PID dla opornych](#aneks-b--pid-dla-opornych)
- [Aneks C — Słowniczek](#aneks-c--słowniczek)
- [Aneks D — Filtr Kalmana w prostych słowach](#aneks-d--filtr-kalmana-w-prostych-słowach)
- [Aneks E — Ściąga: polecenia, komunikaty, diody LED](#aneks-e--ściąga-polecenia-komunikaty-diody-led)
- [Aneks F — Ściąga: piny BlackPilla](#aneks-f--ściąga-piny-blackpilla)

---

## Część 1 — Kompilacja firmware'u

### 1.1 Co trzeba zainstalować

1. **Arduino IDE** (1.8.x lub 2.x — działają obie wersje).
2. **Pakiet STM32duino (tzw. core) w wersji od 2.2.0 do 2.12.0.** Boards Manager
   → wyszukaj „stm32” → **STM32 MCU based boards by STMicroelectronics**.
   Zainstaluj wersję 2.12.0 (ostatnią obsługiwaną).

> **UWAGA — pakiet w wersji 3.0.0 nie działa.** Ukazał się w lipcu 2026 r.
> i psuje ten projekt na trzy sposoby: funkcja `ltoa()` już nie istnieje (błąd
> kompilacji), deklaracja `HardwareSerial Serial2(PA3, PA2)` przestaje się
> kompilować, a TFT_eSPI przestaje sterować wyświetlaczem (ekran pozostaje
> biały). Zostań przy wersji 2.12.0 lub starszej, dopóki projekt nie ogłosi
> inaczej.

3. **Biblioteki** (Library Manager, instaluj według dokładnej nazwy):

   | Biblioteka | Do czego |
   |---|---|
   | STM32duino FreeRTOS | system operacyjny |
   | TinyGPS++ | analiza zdań NMEA z odbiornika GPS |
   | U8g2 | wyświetlacze OLED (tylko jeśli któryś włączysz) |
   | Adafruit AHTX0 | czujnik temperatury i wilgotności AHT10/AHT20 |
   | Adafruit BMP280 | czujnik ciśnienia i temperatury BMP280 |
   | Adafruit INA219 | pomiar napięcia i prądu zasilania |
   | hd44780 | znakowy wyświetlacz LCD 20x4 (tylko jeśli go włączysz) |
   | TFT_eSPI | wyświetlacz TFT na magistrali SPI |

4. Nic więcej. Biblioteka EEPROM nie jest potrzebna — ustawienia są
   przechowywane w wewnętrznej pamięci flash mikrokontrolera (Część 2).

### 1.2 Otwieranie szkicu

Rozpakuj archiwum projektu. Otwórz w Arduino IDE plik
`GPSDO_FreeRTOS/GPSDO_FreeRTOS.ino`. Nie zmieniaj nazwy folderu — Arduino
wymaga, by nazwa folderu była taka sama jak nazwa pliku `.ino`.

### 1.3 Wybór sprzętu w `gpsdo_config.h`

Ten jeden plik decyduje o tym, co zostanie skompilowane. Aktywne wiersze
zaczynają się od `#define`, wyłączone — od `//`. Odkomentuj dokładnie to, co
jest na Twojej płytce, i zakomentuj to, czego na niej nie ma. Konfiguracja
dostarczana z projektem odpowiada w pełni wyposażonej płytce (duży wyświetlacz
TFT i wszystkie czujniki); dopasuj ją do swojego sprzętu.

**Wyświetlacz — wybierz dokładnie jeden wyświetlacz główny:**

| Flaga | Sprzęt |
|---|---|
| `GPSDO_TFT_ILI9488` | TFT 320x480 na SPI (domyślny; używany poziomo jako 480x320) |
| `GPSDO_TFT_ST7789` | TFT 240x320 na SPI |
| `GPSDO_TFT_ILI9341` | TFT 240x320 na SPI |
| `GPSDO_OLED_SH1106` / `_SSD1306` / `_SSD1309` | OLED 128x64 na I2C (tylko jeden) |
| `GPSDO_LCD_20x4` | HD44780 20x4 przez konwerter I2C (backpack) z układem PCF8574 |
| `GPSDO_TM1637` / `GPSDO_TM1637_6` | 4-cyfrowy / 6-cyfrowy zegar LED (wykluczają się wzajemnie i nie mogą pracować razem z LCD) |
| `GPSDO_HT16K33` | 4-cyfrowy zegar LED na I2C (domyślnie włączony; niezależny od wyświetlacza głównego) |

**Czujniki i dodatki (wszystkie domyślnie włączone — zakomentuj to, czego nie
masz):**

| Flaga | Sprzęt |
|---|---|
| `GPSDO_AHT10` | AHT10/AHT20 na I2C |
| `GPSDO_BMP280_I2C` | BMP280 na I2C |
| `GPSDO_INA219` | INA219 na I2C |
| `GPSDO_LM75` | termometr z rodziny LM75 na I2C — LM75A/B, PCT2075, TMP75/175, TMP1075 — pod adresem `GPSDO_LM75_ADDR` (0x48); nie wymaga biblioteki. Jego temperatura jest podawana po `CPU:` w wierszu czujników raportu `RH` (build 68). Inny układ pod adresem 0x48 (ADS1x15, PCF8591) może zostać wzięty za termometr: zmień wtedy adres albo nie włączaj tej opcji |
| `GPSDO_VCC` / `GPSDO_VDD` | pomiar napięcia szyny 5 V / szyny 3,3 V |
| `GPSDO_UBX_CONFIG` | konfiguracja odbiornika u-blox komunikatami UBX (protokół binarny) przy starcie |
| `GPSDO_FAKE_UBLOX` | chiński **klon** odbiornika u-blox: tylko wykrycie prędkości transmisji, żadnej konfiguracji UBX (zob. Część 3.2) |
| `GPSDO_GPS_TIMING` | obsługa odbiorników czasowych (timing: LEA-6T/M8T/NEO-M8T/ZED-F9T): survey-in, qErr |
| `GPSDO_PICDIV` | wyjście uzbrajające (arm) dzielnik picDIV na PB3 |
| `GPSDO_LTIC` | **sprzętowy detektor fazy** (TIC z rampą na PA1) — wymagany przez algorytmy 10–13. Włączaj TYLKO wtedy, gdy detektor jest fizycznie zamontowany: bez niego wejście PA1 jest niepodłączone (pływa), a pętla dyscyplinuje OCXO według szumu przetwornika ADC |
| `GPSDO_LTIC_ACTIVE_RESET` | rozładowanie kondensatora detektora przez PA1 tuż po każdym odczycie (domyślnie włączone; zostaw włączone przy obu wersjach detektora — klasycznej RC Kaashoeka i wariancie ze źródłem prądowym — zob. Część 3.3) |
| `GPSDO_PWM_DITHER` | 24-bitowe napięcie sterujące z 13-bitowego PWM z ditheringiem (zostaw włączone — to jest ten dobry DAC) |
| `GPSDO_DAC_EXT` | zewnętrzny 18-bitowy przetwornik C/A AD5680, programowy SPI (bit-banging) na PB4/PB0/PB2 — można go skompilować razem z `GPSDO_PWM_DITHER`; polecenie `DAC` wybiera aktywną ścieżkę w czasie pracy. Po cichu wyłącza `GPSDO_TM1637`/`GPSDO_TM1637_6` i `GPSDO_GEN_2kHz_PB5` (PB4 to linia wyboru układu, CS, przetwornika) |
| `GPSDO_SPAN_SENSE` | drugi biegun zworki zakresu EFC na **PB14** (domyślnie włączone): osobna kalibracja `CT` dla każdego położenia zworki, przełączana po przestawieniu zworki — zob. `SPAN` w Części 7. Płytka bez tego połączenia odczytuje FULL dzięki wewnętrznemu rezystorowi podciągającemu i zachowuje swoją jedyną kalibrację. Wyłącz tę opcję tylko wtedy, gdy na Twojej płytce PB14 jest podłączony do czegoś innego |
| `GPSDO_GEN_2kHz_PB5` | testowy przebieg prostokątny 2 kHz na PB5 |
| `GPSDO_BLUETOOTH` | moduł Bluetooth HC-06 na PA2/PA3 |
| `GPSDO_BLUETOOTH_PARALLEL` | USB **i** Bluetooth jednocześnie (domyślnie włączone) |

Kompilacja celowo kończy się błędem, jeśli wybierzesz dwa wyświetlacze tego
samego rodzaju albo dwa elementy, które zajmują te same piny. Przeczytaj
komunikat `#error` — wskazuje, na czym polega konflikt.

**Zostaw włączone `GPSDO_LTIC` i `GPSDO_PWM_DITHER`**, chyba że naprawdę nie
masz sprzętowego detektora fazy: bez LTIC tracisz algorytmy 10–13, a to one
stanowią sedno wersji v1.10.

Który pin BlackPilla zajmuje każda część i które piny są jeszcze wolne, podaje
Aneks F.

### 1.4 Konfiguracja TFT_eSPI (tylko dla wyświetlaczy TFT)

TFT_eSPI konfiguruje się **w samej bibliotece**, a nie w szkicu. Znajdź plik
`Arduino/libraries/TFT_eSPI/User_Setup.h` i umieść w nim blok odpowiedni dla
swojego wyświetlacza:

**240x320 (ST7789 lub ILI9341):**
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

Połączenia wyświetlacza: SCK→PA5, SDI→PA7, RES→PB15, D/C→PB12, CS→PB13.
`TFT_MISO PA6` musi być zdefiniowane, nawet jeśli do tego pinu nic nie jest
podłączone.

### 1.5 `build_opt.h` — nie ruszaj tego pliku

Plik zawiera trzy flagi kompilatora i nie wymaga od Ciebie żadnych działań:

```
-DSERIAL_RX_BUFFER_SIZE=256 -DSERIAL_TX_BUFFER_SIZE=512
-DCDC_TRANSMIT_QUEUE_BUFFER_PACKET_NUMBER=16
```

Pierwszy wiersz powiększa bufory portów szeregowych, żeby nie ginęły zdania
z odbiornika GPS. Drugi zwiększa kolejkę nadawczą USB-CDC ze 128 bajtów do 1 KB,
dzięki czemu raport telemetryczny wysyłany co sekundę (1 Hz, ok. 400 znaków)
zawsze się w niej mieści — bez tego komputer, który otworzy port, ale nie
odbiera danych, mógłby wstrzymywać raport nawet na kilka sekund. Pakiet STM32
dołącza ten plik automatycznie. Nie usuwaj go.

### 1.6 Menu Tools — płytka i biblioteka uruchomieniowa C

W Arduino IDE: **Tools** →

- **Board:** „Generic STM32F4 series” → **BlackPill F411CE**.
- **C Runtime Library:** **Newlib Nano + Float Printf/Scanf**. To ustawienie
  jest obowiązkowe. Bez niego firmware się skompiluje i będzie działać, a jego
  raport będzie wyglądał dobrze — sam składa swoje liczby — ale `LB`, `CS`,
  `KR`/`KQ`, raport filtru Kalmana i kilka innych odpowiedzi wypisze puste
  miejsca, `?` albo śmieci tam, gdzie powinny być liczby. Od buildu 79 płytka
  mówi o tym przy starcie: `WARNING: built without float printf - …`.

### 1.7 Włącz USB CDC (aby płytka udostępniła konsolę szeregową przez USB)

**To CDC sprawia, że `Serial` staje się wirtualnym portem COM na kablu USB.**
Przez ten port przechodzą baner startowy, wiersz poleceń i raport stanu wysyłany
co sekundę (1 Hz). Bez CDC płytka nadal działa — wyświetlacz pracuje, pętla
dyscyplinuje oscylator — ale od strony USB wygląda na zupełnie martwą: nie ma
banera, nie ma znaku zachęty, nie ma nic.

1. **Tools → USB support (lub „USB support (if available)”) → „CDC (generic
   Serial supersedes U(S)ART)”.** Dokładna nazwa tej pozycji różni się nieco
   między wersjami pakietu; wybierz tę, w której występują słowa **CDC**
   i **generic Serial**.
2. Skompiluj firmware i wgraj go ponownie. Zmiana tego ustawienia zmienia sam
   firmware — nie jest to przełącznik działający w trakcie pracy.
3. Po wgraniu **naciśnij raz przycisk RESET na płytce**. Układ przechodzi
   ponowną enumerację USB: z urządzenia DFU (do wgrywania) staje się urządzeniem
   CDC (portem szeregowym); bez resetu niektóre komputery nadal komunikują się
   ze starym, już nieistniejącym urządzeniem.
4. Pojawi się nowy port COM (Windows: „STM32 Virtual COM Port”, **VID 0483, PID
   5740**). Jeśli Windows pokazuje go jako „Unknown device” albo „device
   descriptor request failed”, zainstaluj jednorazowo sterownik programem
   [Zadig](https://zadig.akeo.ie) — zob. też Część 2.5.
5. Otwórz port z prędkością 115200 bodów. Po resecie firmware **czeka do 3
   sekund**, aż komputer otworzy port, i dopiero wtedy wypisuje baner — dzięki
   temu wolny sterownik nie „połyka” pierwszych wierszy. Jeśli po otwarciu
   terminala nic nie widać, naciśnij RESET jeszcze raz przy otwartym terminalu.

Warto wiedzieć jeszcze trzy rzeczy:

- Tryb DFU (wgrywanie) i tryb CDC (praca) to dla Windows **dwa różne urządzenia
  USB**. Przy kilku pierwszych wgraniach każde może uruchomić kolejną instalację
  sterownika — to normalne, z czasem to ustaje.
- Gdy wkompilowano `GPSDO_BLUETOOTH_PARALLEL` (konfiguracja domyślna), wszystko,
  co pojawia się na USB, jest powielane na UART modułu Bluetooth z prędkością
  **57600** bodów — to gotowa zapasowa konsola, gdyby USB kiedyś sprawiało
  kłopoty. Raport 1 Hz trafia do każdego portu osobno (build 68), więc komputer
  podłączony przez USB, który nie odbiera danych, może co najwyżej spowodować
  utratę kopii raportu na USB — nigdy tej na Bluetooth — i nigdy nie zatrzymuje
  płytki.
- **HC-06 wychodzi z fabryki z prędkością 9600**, więc trzeba go raz przestawić
  na 57600 — inaczej telefon pokazuje nieczytelne znaki. Niesparowany moduł (LED
  miga) podłącz do przejściówki USB-UART 3,3 V (TX do RX, RX do TX, GND, VCC jak
  na płytce), otwórz terminal z prędkością 9600 i wyślij `AT` (odpowiedź `OK`),
  a potem `AT+BAUD7` (`OK57600`); moduł to zapamięta. Oryginalny firmware HC-06
  chce każdej komendy bez końca linii i w całości, a nie wpisywanej znak po
  znaku; nowsze wersje chcą CR+LF. Jeśli `AT` pozostaje bez odpowiedzi, spróbuj
  drugiego zakończenia linii, potem prędkości 38400 i 115200. HC-05 przyjmuje
  zamiast tego `AT+UART=57600,0,0` w trybie komend (KEY wciśnięty przy włączaniu
  zasilania, terminal 38400, CR+LF). W telefonie nie ma prędkości do ustawienia,
  bo Bluetooth jej nie przenosi: wystarczy dowolny terminal Bluetooth, PIN 1234
  (w niektórych modułach 0000). Firmware zostaw na 57600: jego czasy na tym
  porcie — okno raportu 1 Hz, cisza przed każdym zboczem PPS — są policzone pod
  tę prędkość.

### 1.8 Kompilacja i sprawdzenie rozmiaru

Sketch → Verify/Compile. Po zakończeniu kompilacji odczytaj wiersz
`Sketch uses NNNNNN bytes`.

> **NNNNNN musi być mniejsze niż 393216.** To 384 KB — wszystko od tego miejsca
> w górę należy do pierścienia ustawień w sektorze 7 (Część 2). Nie sugeruj się
> procentem, który podaje IDE: jest on liczony względem całych 512 KB pamięci
> układu, więc program, który „mieści się” według procentów, może mimo to wejść
> na sektor 7. Skompilowany v1.10 zajmuje ok. 338 KB (build 73 skompilowany
> 22.11: 346 224 bajty; ostatni build v1.08 miał 303 364) — to ok. 46 KB
> zapasu, ale nie lekceważ nagłego skoku. Wartość podawana w banerze (3.1) jest
> o kilkaset bajtów większa — 346 712 dla tej kompilacji — bo płytka liczy cały
> zaprogramowany obszar, od tablicy wektorów przerwań do końca danych
> inicjalizujących, a IDE sumuje rozmiary wybranych sekcji. Przy porównaniu
> z granicą bierz większą z tych dwóch liczb.

> **Który firmware naprawdę działa?** Baner podaje czas kompilacji — ale jest to
> czas kompilacji **szkicu**, a nie całego firmware'u. Arduino nie kompiluje
> ponownie jednostki kompilacji, której źródła się nie zmieniły, więc po zmianie
> `gpsdo_algorithms.cpp` i wgraniu plik obiektowy szkicu pozostaje nietknięty,
> ze starszą datą w środku. Baner podaje też sumę kontrolną `image CRC32`,
> obliczaną przy starcie z zawartości samej pamięci flash: tej wartości nie da
> się wziąć z pamięci podręcznej kompilacji, zmienia się ona, gdy zmieni się
> choćby jeden bajt dowolnej jednostki kompilacji, a dwie płytki zaprogramowane
> z tego samego pliku pokażą tę samą liczbę (pliki `.bin` i `.hex` tego samego
> buildu różnią się kilkoma bajtami wypełnienia — zob. 2.6). Gdy log nie zgadza
> się z tym, co pamiętasz, ufaj tej liczbie. Polecenie `V` wypisuje ją
> w dowolnej chwili.
>
> Jeśli chcesz, żeby również znacznik czasu był prawdziwy, przed kompilacją
> uruchom `python3 tools/bumpbuild.py GPSDO_FreeRTOS` — skrypt zmienia plik
> `gpsdo_build_id.h`, który szkic dołącza wyłącznie w tym celu, a to zmusza
> Arduino do ponownego skompilowania szkicu i niczego więcej. Numer buildu
> pojawia się w banerze jako `build N`.

---

## Część 2 — Wgrywanie i zasada sektora 7

### 2.1 Podział 512 KB pamięci flash

| Sektory | Zakres adresów | Zawartość |
|---|---|---|
| 0 – 6 | 0x08000000 – 0x0805FFFF | **Twój firmware** (384 KB; build 73 zajmuje z tego ok. 339 KB i sięga do sektora 6) |
| **7** | **0x08060000 – 0x0807FFFF** | **flash ring: ustawienia, kalibracje i dane wyuczone** |

Sektor 7 przechowuje wszystko, czego urządzenie nauczyło się o sobie samym:

- zapisane ustawienia (wybór algorytmu, wszystkie parametry pętli, strefę
  czasową),
- kalibrację czułości przestrajania oscylatora, wykonaną poleceniem `CT`,
- kalibrację detektora fazy, wykonaną poleceniem `LC`,
- wyuczony model dryfu i tłumienia oraz ostatni punkt pracy.

Odtworzenie tego wszystkiego to godzina pracy przy stole laboratoryjnym. Ochrona
sektora 7 jest więc **najważniejszą zasadą eksploatacji w całym tym projekcie**.

### 2.2 Złota zasada

> **Zwykłe wgrywanie nigdy nie narusza sektora 7. Wymazanie całego układu go
> niszczy.**
>
> - Wgrywanie z Arduino IDE, przez DFU i przez bootloader STM32duino programuje
>   tylko sektory zajmowane przez firmware (najwyżej 0–6). Ustawienia przetrwają
>   każdą zwykłą aktualizację firmware'u.
> - „Erase Chip” w ST-LINK Utility / STM32CubeProgrammer albo `erase` bez
>   zakresu adresów w J-Linku wymazuje cały układ **łącznie z sektorem 7**.
>   Nigdy nie używaj tego na działającym, skalibrowanym urządzeniu.

Jeśli programujesz ręcznie narzędziami ST-Link lub J-Link, wymaż **tylko**
zakres zajmowany przez firmware, a dopiero potem wgraj plik:

```
> erase 0x08000000 0x0805FFFF
> loadbin firmware.bin 0x08000000

```

Jeśli sektor 7 jednak zostanie wymazany, nic się nie zepsuje. Przy następnym
starcie firmware wykryje pusty pierścień, sformatuje go i wystartuje
z wartościami domyślnymi — wystarczy ponownie wykonać `CT` i `LC`, ustawić
algorytm i strefę czasową, a na koniec `ES`. Tracisz nastawy, a nie urządzenie.

**Przed pierwszym wgraniem firmware'u do gotowego urządzenia zrób pełną kopię
zapasową** (przykład dla J-Linka; ST-LINK Utility ma odpowiedni przycisk
„save”):

```
> JLinkExe -device STM32F411CE -if SWD -speed 4000
> savebin backup_full.bin 0x08000000 0x80000
> exit

```

Przywracanie: `loadbin backup_full.bin 0x08000000`.

### 2.3 Wgrywanie, metoda A — ST-Link (najprostsza)

1. Podłącz ST-Link V2 do wyprowadzeń SWD BlackPilla (SWDIO, SWCLK, GND, 3V3).
2. Arduino IDE → Tools → **Upload method: „STM32CubeProgrammer (SWD)”**.
3. Naciśnij Upload. Gotowe. Programator zapisuje tylko obszar zajmowany przez
   szkic.

### 2.4 Wgrywanie, metoda B — DFU przez USB (bez programatora)

> **Jaki BOOT0 ma Twoja płytka?** Starsze płytki WeAct BlackPill mają zworkę
> BOOT0, obecne (v3.1) — tylko **przycisk BOOT0**. Wybierz odpowiednią procedurę
> poniżej.

**Płytki ze zworką:** przestaw zworkę BOOT0 na **1** i naciśnij RESET — płytka
zgłosi się jako „STM32 BOOTLOADER”. Po wgraniu przestaw zworkę z powrotem na
**0** i naciśnij RESET.

**Płytki z przyciskiem (v3.1) — sposób niezawodny:** odłącz zewnętrzne
zasilanie; **naciśnij i przytrzymaj BOOT0**, podłącz kabel USB, **nie puszczając
przycisku**; po kilku sekundach zwolnij BOOT0 — Windows nie powinien zgłosić
„nierozpoznanego urządzenia”, a STM32CubeProgrammer zobaczy płytkę. Wgraj
firmware, a potem naciśnij RESET. (Przytrzymanie BOOT0 z jednoczesnym krótkim
naciśnięciem NRST, polecane w różnych miejscach w internecie, zwykle *nie*
działa — zwłaszcza gdy BlackPill jest już zamontowany na płytce drukowanej.)

Przy pierwszym podłączeniu Windows może poprosić o sterownik — zob. uwagę
poniżej.

### 2.5 Po każdym wgraniu: uwaga o USB

- Gdy IDE zakończy wgrywanie, **naciśnij przycisk RESET na płytce** — urządzenie
  USB przejdzie wtedy czysto ponowną enumerację: z trybu bootloadera na port
  szeregowy CDC firmware'u.
- Port szeregowy USB firmware'u ma identyfikatory **VID 0483, PID 5740** („STM32
  Virtual COM Port”). Jeśli Windows nie chce go otworzyć, zainstaluj jednorazowo
  sterownik programem [Zadig](https://zadig.akeo.ie).

### 2.6 Sprawdzanie pamięci flash przy starcie

Od buildu 72 firmware, zanim cokolwiek uruchomi, sprawdza, czy program w pamięci
flash jest nadal tym, który został wgrany.

- **Pierwszy start po wgraniu.** W obrazie firmware'u jest jedno słowo
  zarezerwowane do tego celu; we wgrywanym pliku jest ono wymazane, więc każde
  wgranie, niezależnie od narzędzia, wymazuje je ponownie. Firmware oblicza CRC
  obrazu i zapisuje je w tym słowie:
  `Flash check: first boot after an upload - CRC32 6BF4FFFE recorded`. To jedyny
  zapis, jaki ten firmware wykonuje poza sektorem 7 — jedno słowo na każde
  wgranie.
- **Każdy kolejny start.** Firmware ponownie oblicza CRC, traktując to słowo
  jako wymazane, i porównuje:
  `Flash check: OK - image CRC32 6BF4FFFE, as recorded after the upload`.
- **Gdy wartości się różnią,** program zmienił się od pierwszego startu — to
  usterka pamięci flash albo coś nadpisało lub wymazało jego część. Uruchamianie
  go byłoby hazardem, więc firmware zatrzymuje się, zanim zacznie sterować
  przetwornikiem DAC czy czymkolwiek innym, szybko miga niebieską diodą LED i co
  15 s wypisuje:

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

Tuner pokazuje to samo jako ostrzeżenie. Wgraj firmware ponownie; wpisanie `RUN`
uruchamia go mimo to.

Dwa ograniczenia. Jeśli wgranie było błędne od samego początku, przy pierwszym
starcie zostanie zapamiętane takie, jakie jest — taki błąd wykrywa weryfikacja
w narzędziu do wgrywania. Ponadto po zapisaniu tego słowa zawartość pamięci
flash różni się od pliku `.bin` tymi czterema bajtami, więc programator, któremu
zlecisz tylko *weryfikację* z plikiem, zgłosi jedno niezgodne słowo; ponowne
zaprogramowanie pliku znowu je wymaże.

CRC jest liczone z pamięci flash w takiej postaci, w jakiej ją zaprogramowano,
łącznie z wypełnieniem. Między tablicą wektorów a programem linker zostawia
kilka bajtów (w buildzie 72 jest ich 8): plik `.bin` zawiera je jako zera, plik
`.hex` nie zawiera ich wcale, a narzędzie programujące z pliku `.hex` pozostawia
je wymazane. Ten sam build ma więc jedno CRC, gdy zaprogramowano go z pliku
`.bin`, a inne, gdy z pliku `.hex`: 460FD96D i CF75AFD9 dla buildu 72
w pierwszej kompilacji (11.11, 00:02:56). Oba są poprawne i każde z nich
pozostaje takie samo przy kolejnych startach; porównuj CRC tylko między
wgraniami z tego samego rodzaju pliku.

---

## Część 3 — Pierwsze uruchomienie: kalibracja, algorytm, zapis

Potrzebny jest program terminalowy (PuTTY, Tera Term, monitor portu szeregowego
w Arduino IDE albo tuner z Części 8 — tuner jest najwygodniejszy).

### 3.1 Połączenie

1. Podłącz kabel USB (i/lub Bluetooth z prędkością 57600 — w domyślnej
   konfiguracji oba porty działają jednocześnie).
2. Otwórz port z parametrami **115200, 8N1**. Znak końca wiersza: CR albo LF —
   działają oba.
3. Naciśnij **Enter**. Powinien pojawić się znak zachęty albo zacznie się raport
   1 Hz.
4. Wpisz `H` i naciśnij Enter. Przewinie się pełna lista poleceń — to Część 7
   tej instrukcji, na żywo.

**Log startowy wiersz po wierszu.** Przez pierwsze dziesięć sekund po resecie
wypisywana jest stała sekwencja komunikatów. Oto typowa sekwencja z prawidłowo
działającego, już skonfigurowanego urządzenia (dokładna treść zależy od
sprzętu), a pod nią — znaczenie każdego wiersza:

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

Następnie rozpoczyna się raport 1 Hz (Część 6). Co oznacza każdy wiersz:

| Komunikat | Znaczenie |
|---|---|
| baner (`GPSDO v1.10.73rt` …) | identyfikacja firmware'u — wersja v1.10, build 73 (`.73rt`); czas kompilacji, CRC i rozmiar dotyczą Twojej własnej kompilacji. Jeśli zamiast tego widzisz przypadkowe znaki: zła prędkość transmisji — ustaw 115200 |
| `image CRC32 …` | suma kontrolna programu w pamięci flash, obliczana przy starcie: wskazuje plik binarny, który naprawdę działa, nawet gdy podany wyżej czas kompilacji jest nieaktualny (zob. 1.8) |
| `Reset cause:` | przyczyna ponownego uruchomienia układu. `PIN/NRST` = przycisk RESET albo programator, który zresetował układ po wgraniu; `POWER-ON/BROWN-OUT PIN/NRST` = włączenie zasilania. `SOFTWARE` = reset wywołany przez firmware (`RB`, koniec wgrywania). `INDEP-WDG`/`WINDOW-WDG` = watchdog (ten firmware nie używa żadnego — traktuj to jako sygnał usterki). Dodatkowy wiersz `-> supply dipped: check the 3V3 rail under load` pojawia się po spadku napięcia zasilania (brown-out): napięcie 3V3 zapadło się pod obciążeniem OCXO — napraw zasilanie, nie lekceważ tego |
| `WARNING: built without float printf - …` | (build 79) szkic skompilowano bez Tools → C Runtime Library → **Newlib Nano + Float Printf/Scanf** (1.6): płytka działa, a jej raport jest poprawny, ale `LB`, `CS`, `KR`/`KQ` i raport filtru Kalmana wypisują puste miejsca tam, gdzie powinny być liczby. Ustaw to, skompiluj i wgraj ponownie |
| `Flash check: OK …` | program w pamięci flash jest nadal tym, który został wgrany (build 72). Przy pierwszym starcie po wgraniu w tym miejscu jest `first boot after an upload - CRC32 … recorded`. Jeśli od tamtej pory program się zmienił — usterka pamięci flash albo coś go nadpisało — firmware zatrzymuje się właśnie tutaj z komunikatem `FLASH CHECK FAILED` (2.6) |
| `Flash ring: sector 7 ready` | pierścień ustawień w sektorze 7 jest poprawny |
| `Flash ring: sector 7 blank/formatted (defaults)` | pierścień pusty albo wymazany — **normalne przy pierwszym wgraniu**; firmware go formatuje i używa wartości domyślnych z kompilacji |
| `Settings: recalled from flash ring` | zastosowano zapisane ustawienia (algorytm, parametry pętli, strefa czasowa, flagi) |
| `Settings: none stored (compile-time defaults)` | nic jeszcze nie zapisano — tak ma być w nowym urządzeniu; wykonaj kroki z Części 3 i `ES` |
| `Live store: LRN + LC applied from flash ring` | zastosowano dane wyuczone (kalibrację LC, model dryfu, ostatni punkt pracy) — ten wiersz pojawia się dopiero w skalibrowanym urządzeniu |
| `Initial PWM=… algo=… time_offset_min=…` | punkt pracy wybrany przy starcie: końcowy kod PWM (dane bieżące mają pierwszeństwo przed ustawieniami, gdy są świeższe), przywrócony algorytm i przesunięcie strefy czasowej w minutach |
| `GPS init: probing baud rate...` / `GPS: NMEA traffic at …` / `GPS detected at …` | odbiornik został znaleziony i wykryto jego prędkość transmisji: firmware nasłuchuje kolejno na 38400, 9600, 19200, 57600 i 115200 (`NMEA traffic`, albo `UBX traffic` od odbiornika, który wysyła tylko UBX), a jeśli nic nie usłyszy, pyta na każdej z nich (`GPS detected at …`). Prędkość liczy się tylko z całym zdaniem albo całą ramką UBX o zgodnej sumie kontrolnej: do builda 72 zapytanie brało za odpowiedź dowolny bajt, a odbiornik nadający z inną prędkością też daje bajty. Potem odbiornik przechodzi na 38400 (`GPS: now at 38400 baud`); taki, który odmówi, zostaje przy swojej prędkości (`GPS: baud switch failed, reverting`) |
| `GPS: no response to baud probe, defaulting to 9600` | **żaden odbiornik nie odpowiedział** — zanim zrobisz cokolwiek innego, sprawdź połączenia z modułem GPS |
| `GPS: disabling noisy NMEA…` / `GPS: sending UBX config…` / `UBX: CFG-NAV5 ACK` | zdania NMEA, których firmware nie używa, zostają wyłączone, a odbiornik dostaje stacjonarny model dynamiki (CFG-NAV5); warianty `NAK`/`no response` nie są groźne — odbiornik po prostu zachowuje bieżącą konfigurację |
| `LEA-M8T: accepted CFG-TMODE2` | odbiornik czasowy (klasy LEA-M8T) został skonfigurowany do survey-in / Time Mode — pojawia się tylko z `GPSDO_GPS_TIMING` i odbiornikiem czasowym |
| `GPS: receiver LEA-M8T-0, firmware TIM 1.10 - u-blox M8, a timing receiver` | czym odbiornik jest według siebie (`MON-VER`, build 72), zapytany przed survey-in: model, firmware, generacja i to, czy przyjmuje survey-in — od tego zależy, czy w ogóle go dostanie i w jakiej wiadomości (4.8). `GPS: no MON-VER answer - the receiver's generation is not known`, jeśli nie odpowiedział: survey-in idzie wtedy jak dotąd. Od builda 74 wiersze o jego survey-in i Time Mode zaczynają się od nazwy, którą tu podaje, bez numeru wariantu — `LEA-M8T:`, `ZED-F9T:` — albo od generacji, gdy modelu nie podaje (`u-blox 6:` w LEA-6T i NEO-6), a od `GPS:`, gdy nie powiedział, czym jest; do builda 73 wszystkie zaczynały się od `LEA-T:` |
| `LEA-M8T: receiver at boot: …` | co odbiornik czasowy zgłosił, zanim firmware zdecydował o survey-in (build 72): stan survey-in (`valid`, `active`, czas trwania, dokładność) i rodzaj fixa albo `no survey status` / `no fix status`, jeśli nie odpowiedział — do builda 74 fix był zawsze `no fix status`: NAV-STATUS przychodzi z następnym rozwiązaniem nawigacyjnym odbiornika, do sekundy po zapytaniu, a firmware przestawał słuchać po pół sekundy. Nigdy jego pozycja |
| `LEA-M8T: already in Time Mode … - not restarting it` | odbiornik zachował wyznaczoną pozycję mimo resetu (`valid=1` albo fix `time-only`), więc nowy survey-in nie jest uruchamiany. `LEA-M8T: starting survey-in (Time Mode)` w tym miejscu oznacza, że jest potrzebny: po zaniku zasilania albo gdy odbiornik zrestartował się razem z płytką |
| `NEO-M8N: not a timing receiver - no survey-in is sent to it; navigation mode` | odbiornik nawigacyjny — jego firmware nie jest czasowy albo jest to u-blox 6, który odrzucił Time Mode i nie zgłasza survey-in: nie dostaje polecenia survey-in i nic nie jest monitorowane (build 72) |
| `LEA-M8T: survey-in limits 300 s, 5000 mm` | limity, z którymi rozpoczyna się nowy survey-in (build 72): `SVT` i `SVA` albo wartości z kompilacji |
| `GNSS restart: …` | restart odbiornika (`GR`, build 72) krok po kroku, zakończony linią `done in N s`; w tym czasie pętla jest w holdoverze (`GNSS receiver restart — auto-holdover engaged`) |
| `Hardware configured… / Timers started / Starting FreeRTOS scheduler` | wewnętrzna inicjalizacja; wszystkie trzy wiersze powinny pojawiać się zawsze |
| `HW: <czujnik> OK (I2C …)` / `HW: <czujnik> not found` | przeszukanie magistrali I2C: każdy czujnik zgłasza obecność albo jej brak. Brak czujnika nie jest błędem krytycznym — urządzenie działa bez niego, tylko odpowiednie pole w raportach pozostaje puste |
| `HW: LTIC phase input enabled (PA1)` | firmware SKOMPILOWANO ze ścieżką detektora fazy i PA1 jest do niej skonfigurowane — firmware nie odróżni zamontowanego detektora od niepodłączonego wejścia, więc nie jest to test sprzętu (algorytmy 10–13 wymagają rzeczywistego detektora) |
| `TFT: init start (…)` | początek inicjalizacji wyświetlacza. **Jeśli po tym wierszu nic nie następuje**, połączenia TFT albo `User_Setup.h` są błędne (Część 1.4) — to przypadek „ekran biały lub martwy, ale konsola szeregowa działa” |
| `TFT: … sprite FAILED — direct-draw fallback` | wyświetlacz działa, ale wolniej się odświeża (zabrakło pamięci RAM na sprite'y zapobiegające miganiu) — kwestia kosmetyczna, nie awaria |

Komunikaty pojawiające się **później**, w trakcie pracy, i ich znaczenie:

| Komunikat | Znaczenie |
|---|---|
| `LTIC: running UNCALIBRATED (run LC)` | aktywny jest algorytm 10, ale `LC` nigdy nie zostało wykonane — wartości fazy są nominalne, a nie zmierzone. Wykonaj `LC` |
| `LTIC ACQ: polarity unset — run 'LPOL -1' (or +1)` | algorytm 10 nie zacznie sterować, dopóki nie ustawisz polaryzacji (zamiast zgadywać, bezpiecznie wstrzymuje regulację). Algorytmy 11 i 12 dawniej zakładały **+1** i mimo to sterowały; teraz również czekają |
| `picDIV: armed (output stopped, waiting for 1PPS sync)` | dzielnik został uzbrojony; przerwa 1–1,2 s w jego sygnale wyjściowym jest normalna, zanim zsynchronizuje się z kolejnym zboczem PPS |
| `picDIV: no GPS fix or no 1PPS - arming deferred until both are back` | o uzbrojenie poproszono bez fixa albo bez impulsu w ciągu ostatnich 1,5 s (build 68): żądanie czeka i zostanie wykonane, gdy oba warunki wrócą |
| `GPS 1PPS lost — auto-holdover engaged` / `GPS fix lost — auto-holdover engaged` | zniknęło odniesienie — przez 10 s nie było impulsu albo utracono fix — i pętla sama się zamroziła, przechodząc w holdover, czyli tryb podtrzymania (A.5); `GPS fix recovered — auto-holdover disengaged` pojawia się, gdy fix wróci, a impulsy będą nieprzerwane przez 10 s. W trybie `MH` wiersz kończy się zamiast tego słowami `manual holdover kept`, a holdover pozostaje pod Twoją kontrolą (build 68). `GNSS integrity fault — auto-holdover engaged` i `GNSS integrity fault gone — auto-holdover disengaged` działają tak samo dla usterki odbiornika wybranej poleceniem `GI` (build 72, 4.8) |
| `PPS: … not counted since the last report - TIM2 …` | (build 79) sekundy, których licznik nie mógł użyć, podane przed pierwszym raportem po nich: ile było odcinków, ile zliczył w nich TIM2 i ile trwały według zegara MCU. Jeden długi odcinek z ok. 10 000 000 zliczeń na każdą jego sekundę: brakowało impulsów. Odcinki po ok. 1000 ms z liczbą zliczeń daleką od 10 000 000: do licznika nie docierało 10 MHz albo docierało zakłócone (Część 6) |
| `LEA-M8T: … survey … %` / `s) — continuing anyway` | podgląd postępu survey-in; „continuing anyway” oznacza, że survey-in osiągnął limit czasu, nie osiągnąwszy docelowej dokładności — zwykle z powodu przesłoniętego nieba |
| `!!! FreeRTOS …` (configASSERT / STACK OVERFLOW / MALLOC FAILED) | wykryto błąd firmware'u, z nazwą pliku i numerem wiersza albo nazwą zadania — jednocześnie szybko miga niebieska dioda LED. Zanotuj jedno i drugie i zresetuj urządzenie — po `configASSERT` przyciskiem reset albo wyłączając zasilanie, bo konsola już nie odpowiada; po pozostałych dwóch może jeszcze zadziałać `RB` (E.2) |

Nowe urządzenie przy pierwszym starcie samo zleca kalibrację — możesz zobaczyć
odliczanie kalibracji, zanim pojawi się cokolwiek innego.

### 3.2 Poczekaj, aż GPS się ustabilizuje

- Zapewnij antenie dobry widok nieba. Parapet wystarczy; antena geodezyjna na
  dachu sprawdzi się lepiej.
- Z odbiornikiem czasowym (M8T/F9T...) i wkompilowanym `GPSDO_GPS_TIMING` przy
  starcie wykonywany jest **survey-in**: odbiornik wyznacza własną pozycję przez
  co najmniej 300 s, aż jej estymata będzie dokładniejsza niż 5 m, a potem
  przechodzi w **Time Mode** ze stałą pozycją. Od tej chwili wyświetlacz
  pokazuje `HDOP:TIME` zamiast liczby. Survey-in musi zakończyć się tylko raz;
  jest powtarzany, gdy odbiornik straci zasilanie. Sam reset płytki przy
  zasilanym odbiorniku go nie powtarza: firmware najpierw pyta odbiornik
  i zostawia zakończony survey-in w spokoju (build 72; wcześniej każdy start
  rozpoczynał nowy). (`SV 0` go wyłącza, `SV 1` włącza z powrotem — od
  następnego startu.)

  **Własne limity.** Oba limity pochodzą z kompilacji (`GPSDO_SVIN_MIN_SECS`
  i `GPSDO_SVIN_ACC_LIMIT` w `gpsdo_config.h`), dopóki nie ustawisz własnych
  poleceniami `SVT <s>` i `SVA <m>` (build 72). Survey-in kończy się, gdy
  spełnione są oba; nowe limity obowiązują od następnego survey-in, a `GR`
  restartuje odbiornik i go rozpoczyna (sekcja 4.8).

  **Trwałe zapisanie wyniku survey-in.** Survey-in 300 s / 5 m, który firmware
  wykonuje przy starcie, to kompromis: wystarczająco długi, by był użyteczny,
  i wystarczająco krótki, by nikt nie musiał na niego czekać. Jeśli możesz
  zostawić odbiornik włączony na kilka godzin, wykonaj survey-in raz w programie
  u-center i zapisz wynik w podtrzymywanej bateryjnie konfiguracji modułu —
  u-center **V8.29** ma odpowiednie polecenia (UBX-CFG-TMODE2 do uruchomienia
  survey-in, potem UBX-CFG-CFG → *Save current configuration*). Długi survey-in
  daje dokładniejszą stałą pozycję i przetrwa wyłączenie zasilania: firmware
  sprawdza Time Mode przy starcie i pomija własny survey-in, gdy odbiornik już
  go zgłasza. To zalecenie Alana Cashina i najtańszy sposób na poprawę
  dokładności w całym projekcie.
- Nagrzewanie OCXO trwa 300 s (`WU 0` je pomija; zostaw je włączone).
- Żółta dioda LED **nie świeci bez fixa GPS i świeci ciągle, gdy jest fix** —
  gdy coś wygląda nie tak, najpierw spójrz na nią.

**Jaki moduł GNSS?** Firmware zbudowano wokół oryginalnego odbiornika czasowego
u-blox (klasy LEA-M8T): survey-in, Time Mode, korekta piły `qErr`. Dyscyplinuje
oscylator także z tanimi modułami nawigacyjnymi — również z chińskimi klonami
u-bloxa popularnymi na eBayu i AliExpress — bo pętli potrzebne są wyłącznie
impuls 1PPS i zdania NMEA. Klony ignorują jednak konfigurację binarną:
spodziewaj się `0/4 NMEA sentences disabled`, niepotwierdzonych ramek CFG
i startu dłuższego o ok. 15 s, zanim upłyną limity czasu; nie ma survey-in ani
`qErr`, wyświetlacz cały czas pokazuje liczbowe HDOP, a dodatkowe błądzenie
pozycji przenosi się na fazę — luźne domyślne limity algorytmu 12 pochłaniają
właśnie to. Znana przypadłość klonów: po nieudanej próbie konfiguracji niektóre
moduły przestają wysyłać dane, a wyświetlacz pozostaje na „acquiring” — pomaga
wejście w tunel u-center (`T` z prędkością modułu, np. `T 9600`) i zamknięcie go
z powrotem przez `T 0`; ponowne wykrywanie, które następuje potem, przywraca
normalną pracę. Wszystko to załatwia jeden przełącznik w firmware: zdefiniuj
**`GPSDO_FAKE_UBLOX`** w `gpsdo_config.h`, a firmware wykryje tylko prędkość
transmisji i nic więcej nie wyśle — jeden przełącznik, niezależnie od innych
włączonych opcji GPS. Nie zostało to jeszcze sprawdzone na sprzęcie (autor nie
ma modułu-klonu); relacje z praktyki mile widziane.

### 3.3 Kalibracja — najpierw `CT`, potem `LC`. Kolejność ma znaczenie.

Te dwa polecenia uczą firmware dwóch różnych faktów fizycznych, a drugie wymaga
pierwszego:

**Krok 1 — `CT` (czułość przestrajania oscylatora + wzmocnienia pętli, ok. 3
minuty; ok. 11 przy obiekcie o małym wzmocnieniu).** Wpisz `CT` i naciśnij
Enter. Firmware ustawia napięcie sterujące kolejno w trzech punktach (1,5 V,
2,0 V, 2,5 V), w każdym mierzy częstotliwość, dopasowuje prostą i oblicza **K —
ile herców daje jeden krok PWM na *Twoim* oscylatorze** (dopuszczalny zakres
0,01–2 mHz/LSB). Na podstawie K wyznacza rozsądne wzmocnienia PID dla algorytmów
3–9 i pętli LTIC oraz **samoczynnie zapisuje grupę PID** w pamięci flash. Przy
obiekcie o małym wzmocnieniu — zawężonym zakresie EFC albo zewnętrznym
przetworniku DAC, gdy K jest mniejsze niż 0,12 mHz/LSB — drugi przebieg mierzy
ponownie w pobliżu punktu 10 MHz, uśredniając po 100 s, co dodaje ok. ośmiu
minut. Nie wyłączaj zasilania w trakcie pomiaru. Na płytce ze zworką zakresu
(PB14) wykonaj kalibrację w tym położeniu zworki, którego używasz; drugie
położenie dostanie własne `CT` samo, gdy zworka po raz pierwszy zostanie w nie
przestawiona.

**Krok 2 — `LC` (kalibracja detektora fazy, ok. 5 minut).** Wpisz `LC`
i naciśnij Enter. Firmware uzbraja dzielnik picDIV, ustawia detektor w środku
zakresu, przeprowadza jedną rampę kondensatora i mierzy parametry detektora:
**ns na wolt**, **przesunięcie zera w woltach** i **zakres w ns**. Po pozytywnym
wyniku (PASS) **zapisuje się samoczynnie**. Bez wcześniejszego `CT` nie da
użytecznego wyniku — dlatego kolejność ma znaczenie. Jeśli po uzbrojeniu
dzielnika faza wypadnie poniżej pasma detektora, `LC` czeka, aż jego własne
przemiatanie wprowadzi ją w pasmo (build 68: do dwóch minut, komunikat
`LC: ramp wait … s` co 10 s, a gdy to nie wystarczy — ponowne uzbrojenie), więc
na takiej płytce trwa to nieco dłużej. Uzbrojenie następuje tylko przy fixie GPS
i obecności impulsu 1PPS, z którym można zsynchronizować dzielnik: bez nich `LC`
kończy się komunikatem
`LC: ERROR no GPS fix or no 1PPS to sync the picDIV to — aborting.` i przywraca
poprzedni kod pętli — sprawdź antenę i uruchom je ponownie.

**Jak `LC` mierzy przemiatanie (build 79).** Liczba ns na wolt to szybkość
przemiatania podzielona przez nachylenie rampy. Nachylenie daje detektor;
szybkość do buildu 78 była 100-sekundową średnią licznika częstotliwości tuż
przed uzbrojeniem, z rozdzielczością 1 ns/s — ±8 % przy 6 ns/s, do których
dąży `LC`. Teraz `LC` zapisuje też stan licznika przy każdym impulsie
przejścia i bierze szybkość z tych zliczeń, dokładnie z tych sekund, w których
czytał rampę: z prostej przez nie, gdy zapis jest pełny i prosty, a przejście
trwa co najmniej 200 s; z jego dwóch końców, gdy prosta nie przejdzie którejś
kontroli; a ze 100-sekundowej średniej, jak dotąd, gdy w zapisie jest dziura
albo skok albo przejście trwało krócej niż 60 s. Mówi o tym wiersz:
`LC: sweep rate -5.873 ns/s over 247 s, from the counter: the line through it; before the arm -6.00 ns/s`.
Szybkość z licznika liczy się jako zmierzona, więc przebieg, w którym szybkość
sprzed uzbrojenia była tylko założona (`LC: rate not verified in band …`,
`LC: no rate measurement — …`), nie kończy się już z tego jednego powodu
wynikiem `WEAK`. Przy `SAW 1`, zmierzonej szybkości i qErr dla co najmniej
9 odczytów na 10 `LC` usuwa potem z rampy piłę odbiornika. Każdy odczyt
powstał przy impulsie, który odbiornik wystawił z odchyłką do ok. 10 ns od
prawdziwej sekundy, więc odpowiada chwili przemiatania przesuniętej
o qErr ÷ szybkość — przy 6 ns/s do ok. półtorej sekundy. `LC` dopasowuje rampę
jeszcze raz, na osi czasu poprawionej o qErr impulsu każdego odczytu,
i zachowuje to dopasowanie, jeśli daje mniejszy rozrzut wokół krzywej niż te
same odczyty dopasowane tak, jak je odczytano:
`LC: sawtooth taken out of the ramp's time axis - 247 samples, scatter 7.74 -> 1.14 mV`.
W przeciwnym razie wiersz mówi, dlaczego rampę dopasowano bez korekty, a wiersz
`LC: Vsat=` kończy się rozrzutem dopasowania, którego użyto. Oba z forka
Zsolta Zsirosa. `LC` z wcześniejszego buildu pozostaje ważne; uruchom je
ponownie, by skorzystać z szybkości zmierzonej licznikiem.

Kontrola poprawności: wpisz `LL` i sprawdź, czy w bloku LTIC wartości
`ns_per_volt`, `zero_offset` i `range_ns` są niezerowe. Polecenie `DAC` poda
nawet, ile mikroherców wynosi jeden krok wyjścia.

**Jak powstaje odczyt (build 62).** Tuż przed każdym zboczem PPS firmware
wstrzymuje wszystko inne w mikrokontrolerze — także przerwania, na ok.
piętnaście mikrosekund wokół zbocza — i od 5 µs po zboczu pobiera 64 próbki
napięcia na kondensatorze, odczytując je bezpośrednio z rejestrów przetwornika,
łącznie w ok. 110 µs; dopasowuje do nich prostą względem czasów z licznika TIM2
i odczytuje jej wartość w samej chwili zbocza, zanim jakakolwiek część ładunku
zdąży upłynąć. `LB` pokazuje ostatnią serię: „taken at the edge”, 64 malejące
kody, prostą, rozrzut wokół niej (2–3 kody rms to norma), szybkość spadku
wyrażoną jako stała czasowa (ok. 1,4 ms — to głównie wpływ samego przetwornika:
każde przetworzenie pobiera ok. 0,12 % ładunku, ~3 kody; sam upływ jest znacznie
wolniejszy) oraz krzywiznę serii (bend) obok krzywizny typowej dla danej płytki
(na płytce autora ok. −3 kody). Każda seria jest nieco zakrzywiona, co sekundę
tak samo; odrzucana jest tylko taka, której krzywizna różni się od typowej dla
płytki o 3,5 kodu lub więcej. Próbka odchylona od prostej o więcej niż sześć
kodów (i cztery MAD) jest pomijana, a prosta dopasowywana od nowa — od buildu 70
do dwudziestu razy (od buildu 67 do dwunastu, wcześniej do ośmiu): detektor,
który zbiera zakłócenia od przebiegu prostokątnego, dostaje parę szpilek na
każdym jego zboczu — na płytce Dana cztery–pięć par na serię, odległych o ok.
21 µs, od czegoś poza GPSDO, co przełącza z częstotliwością ok. 23 kHz
(pozostają, gdy pin PWM jest utrzymywany w stanie niskim, i pojawiają się oraz
znikają zależnie od pory dnia) — a przy limicie dwunastu seria z sześcioma lub
więcej parami była odrzucana. Wiele serii odrzuconych w `LB` jako „off the line”
wskazuje na takie zakłócenia na detektorze (w 10.2 — jak Dan znalazł, którędy
wchodziły na jego płytce, i co je usunęło). Od buildu 71, jeśli co trzecia
próbka w serii odstaje w ten sam sposób, najpierw pomijana jest cała ta trzecia
część serii, zanim odrzucona zostanie jakakolwiek pojedyncza próbka: w części
serii kolejne przetworzenia następują co 16⅔ okresu sygnału 10 MHz (w innych co
~17,7), więc co trzecie trafia w ten sam punkt jego okresu, a detektor, który
zbiera zakłócenia od jego zboczy, ma jedną trzecią serii przesuniętą o tych
samych kilka kodów — na płytce Dana o 17–30 kodów w górę albo o 7,5 w dół. Taka
trzecia część odsuwała prostą o kilka kodów albo ponad dwadzieścia próbek
wypadało z prostej jedna po drugiej i seria była odrzucana. Trzecia część jest
pomijana, gdy odstaje od dwóch pozostałych o więcej niż 6 kodów i o więcej niż
trzykrotność własnego szumu serii, te dwie pozostałe są zgodne, a dwie trzecie
jej próbek odstają co najmniej o połowę tej odległości; limit dwudziestu
pominięć zostaje na pojedyncze szpilki. `LB` wypisuje wtedy
`every third conversion from #0 left out: +29.6 codes off the other two`,
a w przeciwnym razie — jak daleko odstaje najdalsza trzecia część
(`thirds kept: the furthest -0.5 codes off the other two`). Typowej krzywizny
płytki firmware uczy się wyłącznie z serii, których prosta wypada w paśmie
zmierzonym przez `LC`: detektor w nasyceniu (picDIV jeszcze niezsynchronizowany,
faza poza oknem) daje serie zakrzywione o ok. +70 kodów i w buildzie 64 nauczyły
go one wartości +20, po czym własne serie płytki były odrzucane (poprawione
w buildzie 65). A od buildu 71 firmware nadąża za zmianą krzywizny: na płytce
autora krzywizna rośnie, gdy odczyt spada — o ok. 0,19 kodu na kod — więc skok,
który na kilka minut wyprowadza fazę o 60–100 ns, zakrzywia każdą serię inaczej
niż typowa, a typowa podążała za tym najwyżej o jedną trzydziestą drugą kodu na
sekundę — 131 serii odrzuconych jako zakrzywione w ciągu 16 minut dwóch skoków
z 27.10. Teraz, gdy mediana krzywizny ostatnich 15 serii w paśmie odbiega od
typowej o więcej niż 3,5 kodu, typowa od razu przyjmuje tę wartość (w modelu
tamtych minut 14–21 serii odrzuconych zamiast 270–290); krzywizna, która się nie
zmienia, jest śledzona jak dotychczas. Zaraz po serii kondensator jest
rozładowywany przez PA1 (`GPSDO_LTIC_ACTIVE_RESET`), więc następny impuls ładuje
go od 0 V niezależnie od temperatury; sam upływ, wolniejszy na zimnej płytce,
mógłby zostawić część ładunku z jednej sekundy pod odczytem następnej. Przed
serią `LB` wypisuje liczniki od startu: czy zbocze zostało uchwycone, czy prosta
została przyjęta (a jeśli nie, to dlaczego) i ile razy zachowano poprzedni
odczyt — a zachowywany jest on, razem z należącym do niego qErr odbiornika,
przez maksymalnie 3 s, gdy zbocza nie udało się uchwycić albo prosta została
odrzucona, a także wtedy, gdy bramka wartości odstających zatrzymuje skok; od
buildu 71 także, w ilu seriach pominięto trzecią część i ile razy typowa
krzywizna została od razu przesunięta
(`every third conversion left out 12, typical bend moved 3`). `LRM 0` odczytuje
zamiast tego medianę szesnastu wolniejszych przetworzeń, jak buildy do 60 (do
porównania; ustawienie nie jest zapisywane). Oba tryby mierzą upływ w innej
chwili, więc kalibracja `LC` należy do trybu, w którym ją wykonano: po
aktualizacji do buildu 62 wykonaj `LC` jeszcze raz.

W czasie serii — od 150 ms przed każdym zboczem do 2 ms po nim — wiersz poleceń
wstrzymuje wypisywanie: tekst wysyłany przez port Bluetooth w chwili zbocza
zawyżał odczyt danej sekundy nawet o ~20 ns. Długi wydruk, np. z `LB`, pojawia
się więc z krótką przerwą co sekundę; nic nie ginie.

### 3.4 Wybór algorytmu

- **`LA 12`** — akumulator wielopoziomowy (wg Alana Cashina). Sprawdzony wybór:
  utrzymuje fazę w granicach kilku ns RMS, koryguje średnio co kilka minut.
  **Linia zalecana.**
- **`LA 11`** — ciągła pętla PI Larsa Waleniusa. Dojrzały, łagodny klasyk;
  znakomite zachowanie długoterminowe przy jednym pokrętle (`LTC`).
- **`LA 13`** — filtr Kalmana (Część 4.6). Najnowszy: o tym, na ile ufać każdemu
  odczytowi, decyduje na podstawie wariancji, a nie stałej, i wszystkie
  potrzebne liczby bierze z `CT` i `LC`. Nie ma czego stroić. **Symulator go
  przecenił** — na prawdziwym stanowisku ogranicza go powolne błądzenie zera
  samego detektora i w metryce odczytu fazy wypada gorzej niż algorytm 11 (w
  4.6a wyjaśniono, dlaczego ta metryka może być dla niego niesprawiedliwa
  i jakie pytanie pozostaje otwarte). Jest nowszy niż 12 i ma mniej godzin pracy
  na sprzęcie — linia zalecana powyżej pozostaje bez zmian; 13 to algorytm,
  który warto obserwować.
- `LA 10` — trzystopniowa pętla fazowa (ACQ→DPLL→LOCK). Solidna, ma więcej
  parametrów.
- Algorytmy 0–9 to kolekcja historyczna — działają, są zamrożone; zob. Część 4.

`LA` bez argumentu pokazuje bieżący algorytm. Sam wybór algorytmu **nie jest
zapisywany** — zob. krok 3.6.

### 3.5 Zalecane dodatki

- **`SAW 1`** — korekta piły. Błąd kwantyzacji impulsu 1PPS odbiornika GPS
  (±8…±25 ns, podawany co sekundę jako `qErr`) jest odejmowany od zmierzonej
  fazy. Z odbiornikiem czasowym to dokładność za darmo; włącz ją.
- **`TZ <miasto>`** — czas lokalny z uwzględnieniem czasu letniego (np.
  `TZ Warsaw`, `TZ Adelaide`) albo `TO 1` dla stałego przesunięcia oraz `LT 1`,
  aby wyświetlać czas lokalny zamiast UTC. `H TZ` objaśnia format reguły, jeśli
  Twojej strefy nie ma na liście.
- **`PO <Pa>`** — poprawka dodawana do odczytu ciśnienia z BMP280 (−5000..5000).
- **`AO <m>`** — poprawka dodawana do **wysokości z GPS** na wyświetlaczu
  i w telemetrii (−3000..3000 m). Pozwala doprowadzić wyświetlaną wysokość do
  rzeczywistej wysokości nad poziomem morza, np. gdy model geoidy myli się
  o 30 m: `AO 30`.

### 3.6 Zapisz wszystko — `ES`

Wpisz `ES` i naciśnij Enter. Polecenie zapisuje **wszystkie** ustawienia oraz
dane bieżące (wyuczone) w pierścieniu ustawień w sektorze 7. Od tej chwili zanik
zasilania niczego nie usunie.

Kilka poleceń dotyczących preferencji zapisuje się **samoczynnie** w chwili
ustawienia i informuje o tym — odpowiedź zawiera `[auto-saved: …]`. Należą do
nich: `TZ`, `TO`, `LT` (grupa strefy czasowej), `WU`, `SPL`, `SV` (flagi), `PO`,
`AO` (poprawki), a ponadto `CT` (samoczynnie zapisuje grupę PID, którą właśnie
dostroił) i zakończone powodzeniem `LC` (zapisuje się w pierścieniu danych
bieżących); wszystkie wymienia część 7.

Wszystko, co dotyczy **pętli** — wzmocnienia (`KP/KI/KD/IL`), wszystkie
parametry LTIC i pętli Larsa, ustawienia algorytmu 12, a nawet sam wybór
algorytmu `LA` — pozostaje tylko w RAM, dopóki tego nie zapiszesz. Każde takie
polecenie odpowiada podpowiedzią w rodzaju
`[not saved — run 'ES LTIC' to keep it]`: wykonaj wskazany zapis grupy albo po
prostu zapamiętaj: **po sesji strojenia — `ES`**.

### 3.7 Jak wygląda prawidłowa praca

- Słowo trendu (na wyświetlaczu i w wierszu `PWM:` raportu) dochodzi do
  **`LOCK`** i tam pozostaje — przy algorytmie 12 krótkie mignięcia `CORR`/`ZC`
  są *normalne i zdrowe* (korekta to zaplanowany autotest algorytmu; wyświetlacz
  nadal traktuje je jako stan synchronizacji).
- Faza (`dph:` w raporcie) błądzi wokół zera w granicach dziesiątek ns i zawsze
  wraca — nie może coraz bardziej odpływać.
- Okna częstotliwości stopniowo się zawężają: `100s:` do pojedynczych
  miliherców, `1ks:` do mikroherców — w ciągu godziny lub dwóch.
- `CS` (statystyka korekt) wypisuje małe, stabilne wartości RMS, które nie rosną
  z godziny na godzinę.
- Na TFT duża liczba częstotliwości jest **zielona**.

Na spokojnym stanowisku z algorytmem 12 spodziewaj się: fazy 5–20 ns RMS, korekt
rzędu kilku LSB co kilka minut, odchylenia Allana na poziomie 1e-11…1e-12 od
1000 s wzwyż. W pobliżu grzejnika, często otwieranych drzwi albo w pełnym słońcu
wyniki będą gorsze — to fizyka, a nie błąd.

---

## Część 4 — Czternaście algorytmów (0–13) i ich parametry

U podstaw wszystkiego leży jedna idea: firmware mierzy częstotliwość OCXO
licznikiem bramkowanym (TIM2), mierzy fazę sygnału GPS względem OCXO detektorem
LTIC i koryguje napięcie sterujące (PWM pełniący rolę przetwornika C/A, „DAC”:
65536 kroków, ok. 48,8 µV na krok przy 16 bitach; z `GPSDO_PWM_DITHER` efektywna
rozdzielczość wynosi 24 bity — ok. 0,2 µV na krok). Konwencja znaku: mierzony
błąd `e = freq − 10 MHz`; gdy `e > 0`, oscylator jest za szybki i PWM musi się
**zmniejszyć** (dla EFC o dodatniej czułości; odwrócone EFC obsługuje `LPOL` /
mechanizm polaryzacji).

> Jeśli faza, błąd częstotliwości albo PID to dla Ciebie nowe pojęcia, zatrzymaj
> się tutaj i przeczytaj [Aneks
> A](#aneks-a--jak-działa-gpsdo-w-prostych-słowach) (do czego dąży pętla
> i dlaczego musi działać łagodnie) oraz [Aneks B](#aneks-b--pid-dla-opornych)
> (co naprawdę robią człony P, I i D). Dziesięć minut lektury sprawi, że każdy
> parametr opisany poniżej stanie się zrozumiały.

Wiersz `Learn:` w raporcie podaje aktywny algorytm; tuner na tej podstawie sam
dobiera zestaw wykresów.

### 4.0 Przegląd

| # | Nazwa (jak wyświetlana) | W jednym zdaniu | Status |
|---|---|---|---|
| 0 | primitive | pierwotny regulator krokowy André Balsy, cykl 429 s | domyślny w nowym urządzeniu |
| 1 | forced-drift | +1 LSB na 1000 s — charakteryzacja oscylatora | diagnostyczny |
| 2 | random-walk | szum ±1 LSB co 5 s — pomiar poziomu szumów | diagnostyczny |
| 3 | FLL-PID-man | PID na 100-sekundowej średniej częstotliwości | klasyczny |
| 4 | PLL-PI-man | PI na fazie, cykl 10 s | klasyczny |
| 5 | PLL-PID-man | jak 4, z własnym zestawem nastaw | klasyczny |
| 6 | FLL-PID-gen | FLL PID, nastawy wyznaczone algorytmem genetycznym | klasyczny |
| 7 | PLL-PID-gen | dawny, sprawdzony PLL; jego Kp przechowuje wynik CT | klasyczny |
| 8 | hybrid-FLL-PLL | sigmoidalne mieszanie 6 i 7 zależnie od wielkości błędu | klasyczny |
| 9 | NN-MLP | mała sieć neuronowa + wyuczone sterowanie zależne od temperatury w trybie holdover | klasyczny |
| 10 | LTIC-3stage | maszyna stanów ACQ→DPLL→LOCK na detektorze fazy | linia zalecana |
| 11 | LTIC-Lars | ciągła pętla PI Larsa Waleniusa na fazie | linia zalecana |
| 12 | multi-level | akumulator wielopoziomowy Alana Cashina | linia zalecana |
| 13 | kalman | filtr Kalmana o trzech zmiennych stanu — faza, częstotliwość, starzenie | najnowszy |

Algorytmy 0–9 są **zamrożone**: pozostały, bo działają i bo zestaw nastaw
algorytmu 7 służy jednocześnie do przechowywania kalibracji CT. Rozwój dotyczy
wyłącznie algorytmów 10/11/12/13.

Wybór: `LA <n>` (trwale przez `ES ALGO`). Nowe urządzenie zawsze startuje
z algorytmem 0 — wybierz i zapisz swój raz, a zostanie już na stałe.

**Przełączanie między 11, 12 i 13 (build 79).** `LA 12` albo `LA 13`, gdy
zablokowany jest inny z tych trzech, przekazuje pętlę na ciepło; przejście na
11 jest zimne, jak dotąd. Algorytm 13
zaczyna od fazy z tej sekundy i od 100-sekundowej częstotliwości z licznika,
którą zablokowana pętla już wypełniła, a nie od zera: wcześniej brał zwykły
ruch pierwszych sekund za częstotliwość i DAC ruszał za nim — w symulacji
przełączenia z zablokowanego 11 największy ruch DAC w dziesięciu minutach po
nim spadł z 20–46 LSB do 11–21. Algorytm 12 zostawia picDIV tak, jak zostawiła
go odchodząca pętla, zamiast uzbroić go raz, gdy zastana faza jest dalej niż
jego próg akwizycji. Z pętli niezablokowanej albo z innego algorytmu start
jest zimny, jak dotąd, i tak samo tuż po holdoverze, trybie testowym albo
kalibracji, gdy żadna pętla nie wykonywała kroków. Z forka Zsolta Zsirosa.

### 4.1 Algorytmy 0–2 (diagnostyczne)

Bez parametrów. 0 zmienia PWM skokowo, gdy średnie częstotliwości przekraczają
stałe progi. 1 zmienia PWM liniowo (charakteryzacja EFC). 2 wprowadza szum
(pomiar poziomu szumów pętli). W normalnej pracy nie będą potrzebne.

### 4.2 Algorytmy 3–9 (klasyczne) — parametry przez KP/KI/KD/IL

`KP <algo> <val>` / `KI` / `KD` ustawiają wzmocnienia (algorytmy 3–7, wartość
0..100000); `IL <algo> <val>` ustawia ograniczenie integratora (algorytmy 3–9,
100..100000). `LP [n]` je wypisuje. Wartości domyślne (to także punkt wyjścia
dla `CT`, które potem zastępuje je wartościami wyznaczonymi z pomiaru):

| algorytm | Kp | Ki | Kd | I_LIMIT |
|---|---|---|---|---|
| 3 | 70,0 | 0,70 | 175,0 | 9000 |
| 4 | 1000 | 0,020 | 2,0 | 7000 |
| 5 | 1000 | 0,020 | 2,0 | 10000 |
| 6 | 205 | 0,264 | 14950 | 13000 |
| 7 | 1000 | 0,020 | 2,0 | 10000 |
| 8 | — | — | — | 13000 |
| 9 | — | — | — | 450 |

Dodatki: algorytm 8 ma `BC` (punkt przejścia mieszania, domyślnie 0,024 Hz)
i `BS` (skala mieszania, 0,012 Hz) — środek i szerokość sigmoidy, które
decydują, ile FLL, a ile PLL zostaje wmieszane przy danym błędzie; algorytm 9 ma
`NS` (maksymalny krok, domyślnie 175 LSB). Zapis: `ES PID`. Szczerze mówiąc: po
`CT` nie powinno być potrzeby ich zmieniać — od tego jest CT.

### 4.3 Algorytm 10 — trzystopniowy LTIC

Maszyna stanów oparta na detektorze fazy: **ACQ** (dochodzenie prowadzone po
częstotliwości, które dodatkowo centruje rampę detektora) → **DPLL** (cykl 2 s,
częstotliwość + faza) → **LOCK** (korekty co `LIV` sekund na podstawie
oszacowania z pary okien).

Parametry (wszystkie zapisuje `ES LTIC`; `LL` wypisuje wszystko):

| Polecenie | Znaczenie | Zakres / wartość domyślna |
|---|---|---|
| `LAT` | próg fazy dla stanu ACQ | ns, domyślnie 100 |
| `LDT` | próg dryfu dla przejścia DPLL→LOCK | 1e-13..1,0, domyślnie 5e-10 |
| `LIV` | odstęp między korektami w stanie LOCK | 1..600 s, domyślnie 300 |
| `AQP/AQI/AQD/AQL` | PID stopnia ACQ | 0..100000 |
| `DPP/DPI/DPD/DPL` | PID stopnia DPLL | 0..100000 |
| `LKP/LKI/LKD/LKL` | PID stopnia LOCK | 0..100000 |
| `LPOL` | polaryzacja PWM→faza, −1/0/+1 | 0 = nieustawiona: pętla wstrzymuje regulację |
| `LCV` | docelowe napięcie centrowania w ACQ, w woltach | 0 (= auto, środek zakresu) .. 3,3 |
| `ACG g [cap]` | wzmocnienie centrowania [maksymalny krok] | 50..20000 LSB/V [5..1000 LSB] |
| `FA`/`FAD`/`FAL` | okno średniej częstotliwości dla członu tłumiącego (oba / DPLL / LOCK) | 10, 100 albo 1000 s |

`ltic_autotune` (część CT/LC) ustala wzmocnienia stopni na podstawie zmierzonej
czułości, więc opisana wcześniej sekwencja startowa już stroi ten algorytm.
Jeśli pętla nigdy nie wychodzi ze stanu ACQ, sprawdź `LPOL` — pętla ostrzega
i wstrzymuje regulację, dopóki go nie ustawisz.

### 4.4 Algorytm 11 — LTIC-Lars, ciągła pętla PI

Pętla Larsa Waleniusa, wiernie przeniesiona. Jeden regulator PI obliczany co
sekundę, z adaptacyjnym filtrem wstępnym; synchronizacja (lock), gdy
przefiltrowana faza pozostaje w granicach `LPL` ns przez `LTC × LPF` sekund.
Detektor w nasyceniu → automatyczne dochodzenie prowadzone po częstotliwości,
z jednym dozwolonym ponownym uzbrojeniem picDIV.

| Polecenie | Znaczenie | Zakres / wartość domyślna |
|---|---|---|
| `LG` | wzmocnienie pętli. **0 = automatycznie z CT** (zalecane) | 0..10000 |
| `LD` | tłumienie | >0..1000, domyślnie 3 |
| `LTC` | stała czasowa pętli — **jedyne pokrętło** | 1..600 s, domyślnie 60 |
| `LFD` | dzielnik filtru wstępnego (filtr wstępny = LTC/ten dzielnik) | 1..100, domyślnie 2 |
| `LTO` | docelowa faza na detektorze | 0..3,300 V, domyślnie 2,111 V |
| `LPL` | okno fazy dla synchronizacji | 1..10000 ns, domyślnie 100 |
| `LPF` | współczynnik utrzymania synchronizacji (czas = LPF × LTC) | 1..100, domyślnie 5 |
| `LTK` | sprzężenie w przód od temperatury, kroki DAC na krok ADC | −32000..32000, 0 = wyłączone |
| `LTR` | temperatura odniesienia | 0..3,300 V |

Strojenie w jednym zdaniu: zostaw `LG 0`, ustaw `LTC` zależnie od tego, jak
łagodnie pętla ma sterować (60 s to dobry początek; 240 s uspokaja pracę
w zakłóconym miejscu; krótsza stała tylko zwiększa szum), a resztę zostaw
domyślnie. Wszystko zapisuje `ES LTIC`. Zakładka **LTIC-Lars** w tunerze
udostępnia dokładnie te pola.

### 4.5 Algorytm 12 — akumulator wielopoziomowy

Przeniesiony z GPSDO Alana Cashina (MIS42N), zbudowanego na mikrokontrolerze
PIC, i dopracowany w wersjach v1.04–v1.06. Nie ma tu w ogóle stałego cyklu: **o
czasie uśredniania decyduje wielkość błędu.**

**Jak to działa, w prostych słowach.** Co sekundę odczyt fazy trafia do drabiny
akumulatorów. Poziom *n* uśrednia po 2^(n+1) sekund — drabina obejmuje 2, 4, 8,
… 2048 s (11 poziomów). Każdy poziom przechowuje parę wartości (A = starsza
połowa, B = nowsza połowa). Gdy para się zapełni, obliczane są dwie liczby:
**nachylenie** (B − A = błąd częstotliwości w tym przedziale) i **faza
ekstrapolowana** (3B − A = faza w tej chwili). Jeśli faza mieści się w limicie
danego poziomu, para jest sumowana i przechodzi o poziom wyżej (dwa razy dłuższe
uśrednianie). Jeśli limit zostaje przekroczony, korekta następuje natychmiast,
drabina jest zerowana, a korekta zostaje łagodnie rozłożona na przedział,
z którego pochodzi (co najmniej 64 s — „GPSDO chce, żeby duży błąd był
korygowany łagodnie”; u Alana minimum wynosi 16 s i dobrano je tak, aby korekta
w czasie nagrzewania nie zażądała napięcia sterującego spoza zakresu DAC —
mniejsze minimum oznacza większe kroki, większe — wolniejszy powrót fazy).
Niezależnie od tego osiągnięcie poziomu `MR` (domyślnie 7 = 256 s) wymusza
korektę, nawet gdy żaden limit nie został przekroczony — inaczej powolny dryf
nigdy nie doczekałby się reakcji.

Każda korekta ma do trzech składników i jest to celowe: usunąć zmierzony błąd
**częstotliwości**, sprowadzić **fazę** z powrotem do zera i nigdy nie robić
jednego bez drugiego. Potem sztuczka, którą Alan uważa za kluczową: zamierzone
przestrojenie (slew) jest zapamiętywane, a przy pierwszym odczycie fazy, który
przejdzie przez zero w oczekiwanym kierunku, dokładnie to przestrojenie jest
odejmowane (**ZC**, kasowanie przy przejściu przez zero) — oscylator zostaje
z właściwą częstotliwością *i* bez błędu fazy.

Test przejścia przez zero jest uzbrajany **wyłącznie po korekcie wywołanej
przekroczeniem limitu** — taka jest reguła Alana. Korekta planowa (poziom `MR`)
następuje z zegara, przy fazie takiej, jaka akurat jest, więc nie ma
przeregulowania, na które trzeba by czekać; ZC również nie uzbraja testu
ponownie, bo samo *jest* tym kasowaniem. Uzbrojenie testu w którymkolwiek z tych
przypadków pozwoliłoby, by niezwiązane z korektą przejście przez zero kilka
minut później odjęło krok wyliczony z nieaktualnego nachylenia.

Trendy właściwe dla algorytmu 12: `WAIT` (jeszcze brak danych) → `SYNC` (5 s
stabilizacji po uzbrojeniu dzielnika) → `FLL` (detektor w nasyceniu, dochodzenie
po częstotliwości) → `NOPH` (brak ważnej fazy, PWM zamrożony) → `ACQ` → `LOCK`
(>16 s rzeczywistego spokoju **i** częstotliwość na swoim miejscu; korekty i ZC
*nie* zerują licznika spokoju — świadczą o zdrowiu, a nie o szumie). Krótkie
mignięcia `CORR` / `ZC` są normalne. `NoCT` oznacza: wzmocnienie jest
automatyczne, ale `CT` nigdy nie zostało wykonane — wykonaj `CT`. `NoPL`
oznacza, że polaryzacja EFC nie jest ustawiona — pętla wstrzymuje regulację,
dopóki nie ustawisz `LPOL -1` albo `1`.

**Parametry** (`ES ALGO`; `ML` wypisuje wszystko, łącznie z bieżącą estymatą
szumu 1-sigma):

| Polecenie | Znaczenie | Zakres / wartość domyślna |
|---|---|---|
| `MG` | wzmocnienie, LSB na ns fazy. **0 = automatycznie z CT** | 0..10000, domyślnie 0 (auto) |
| `MR` | poziom, na którym wymuszana jest korekta | 0..10, domyślnie 7 (256 s) |
| `MM` | jak korekta dociera do pinu: 1 = tryb spokojny (poniżej), 0 = pierwotna ścieżka | 0..1, domyślnie 1 |
| `MF` | skąd pochodzą limity poziomów: 0 = domyślnie (wzór z sigmą), 1 = zapisana tabela, 2 = wzór z sigmą, 3 = dopasowanie do pomiaru | 0..3, domyślnie 0 |
| `MFT` | przy MF 3: docelowy odstęp w sekundach między korektami wywołanymi szumem | 0 (=3600) albo 2048..65535 s |
| `MLP n v` | ustawia jeden wiersz zapisanej 11-poziomowej tabeli limitów, tej, której używa `MF 1` (`MLP n` ją pokazuje, `ML` pokazuje tabelę w użyciu) | poziom 0..10, wartość w nanosekundach |

**Tryb spokojny (`MM 1`, domyślny od buildu 60).** Gdy faza znajdzie się
w granicach `LAT`, zmieniają się dwie rzeczy, a arytmetyka hierarchii pozostaje
ta sama: od poziomu 128 s w górę składnik częstotliwościowy jest brany w całości
zamiast w połowie, a wyjście zmierza do wartości po korekcie nie szybciej niż
1 LSB na sekundę (zmiana większa niż 32 LSB — dochodzenie, FLL, uzbrojenie —
nadal następuje od razu), przy czym przejście przez zero odejmuje dokładnie to
przestrojenie, które zostało wprowadzone, łącznie z częścią ułamkową. Build 60
wymagał ponadto, by poziomy poniżej tej granicy przekroczyły trzykrotność
swojego limitu, i wiązał tę granicę z `MR`. Z obiema zmianami płytka dała 6,1 ns
przy `MR 7` i 9,5 przy `MR 10`, wobec 2,7 dla algorytmu 11 w tym samym tygodniu;
w symulacji skalibrowanej na tych przebiegach usunięcie obu daje 5,2 ns przy
`MR 7` i 5,1 przy `MR 10` (`MM 0`: 6,1 i 5,6), więc build 61 je usunął. PWM
zmienia się pięć razy mniej niż przy algorytmie 11, który nadal utrzymuje fazę
mniej więcej dwa razy ciaśniej; impulsy to sposób, w jaki ten algorytm przesuwa
fazę. Poniżej `MR 6` żadna korekta nie dochodzi do 128 s i składnik
częstotliwościowy nadal jest brany w połowie. `MM 0` to pierwotna, niezmieniona
ścieżka, do porównania A/B na jednej płytce.

Domyślna tabela limitów pochodzi od samego Alana (przeskalowana z jego detektora
25 ns do tutejszego, ok. 1 ns). W nanosekundach dla kolejnych przedziałów: L0
462, L1 400, L2 331, L3 264, L4 191, L5 164, L6 126, L7 117, L8 108, L9 103, L10
63 ns. `ML` oznacza ją jako **UNTUNED** (tylko wiersz 128 s wyprowadzono kiedyś
ze specyfikacji) — traktuj ją jako sprawdzony punkt wyjścia, a nie prawdę
objawioną. Jej pochodzenie, słowami samego Alana, to **najgorszy scenariusz
odbioru**: liczby obliczono dla NEO-6 z anteną w pomieszczeniu, którego 1PPS
przez krótkie okresy może odbiegać o ±100 ns (średnio o ±30–40 ns). Tabela jest
celowo luźna — dobrana do najgorszego odbiornika, z jakim ten projekt może się
zetknąć, a nie do sprzętu klasy LEA-M8T, który zwykle się w nim stosuje.

**Które MF wybrać?** Wyniki z praktyki, z dwóch płytek:

- **Spokojne miejsce (antena przy oknie w pomieszczeniu, stabilna
  temperatura):** wzór z sigmą (`MF 2`) albo pomiar (`MF 3`) sprawdzają się —
  pętla sama dobiera skalę i koryguje co kilka minut.
- **Zakłócone miejsce (warsztat z drzwiami, grzejnik w pobliżu, ruch
  powietrza):** automatyczne skalowanie może wpaść w kołysanie na poziomie 0
  (limity ciaśniejsze niż rzeczywiste błądzenie wywołane otoczeniem). Tam luźna,
  zapisana tabela Alana (`MF 1`) okazała się znacznie stabilniejsza. Jeśli
  widzisz ciągłe korekty na poziomie 0, przełącz na `MF 1`.

Zapisana tabela to ta, którą ustawia `MLP` i zapisuje `ES ALGO`, i od buildu 78
nic innego do niej nie pisze: wzór z sigmą i dopasowanie do pomiaru trzymają
swoje tabele w RAM, a `ML` pokazuje tę, która akurat działa. Do buildu 77
wpisywały swoje wartości do zapisanej tabeli przy każdym przeliczeniu, więc
wartość z `MLP` się nie utrzymywała, `ES ALGO` zapisywało tabelę automatyczną
tak, jakby ustawiono ją ręcznie, a `MF 1` dawało ostatnią tabelę automatyczną
zamiast tabeli Alana. Jeśli przed buildem 78 użyto `ES ALGO` przy `MF 0`, `2`
albo `3`, zapisana tabela może nadal zawierać takie wartości: zanim zaczniesz
polegać na `MF 1`, wpisz tabelę Alana (powyżej) ponownie przez `MLP`.

Za oboma wynikami stoi deklarowana intencja projektowa Alana, którą warto znać
przed strojeniem: *„nie chcemy, żeby algorytm działał przez limity, chcemy, żeby
działał przez planowe korekty w określonych odstępach”.* Korekta z poziomu `MR`
ma być głównym mechanizmem, a limity jedynie siatką bezpieczeństwa na czas
nagrzewania i zaburzeń odbioru — i właśnie dlatego jego tabela jest luźna.
Ciasna tabela, która ciągle wyzwala korekty, według tej filozofii działa przeciw
algorytmowi, a nie razem z nim.

Wzmocnienie (`MG`) jest cechą **oscylatora**, a limity — **szumu w miejscu
pracy**; właśnie dlatego ustawia się je różnymi poleceniami i właśnie dlatego
`MF` pozwala połączyć zmierzone wzmocnienie z ręcznie ustawioną tabelą.

**W tunerze:** strona algo 12 na zakładce **LTIC (algo 10-13)** zawiera cztery
parametry skalarne i całą 11-wierszową tabelę limitów z przyciskami
Send/Read/List, a wykresy na żywo same przełączają się na zestaw dla
algorytmu 12 (`ph` — błąd fazy, poziom, liczba korekt, sigma, liczba ZC).
Pola tabeli to tabela zapisana, ta, której używa `MF 1`, odczytywana przez
`MLP n` i nim odsyłana; **List** drukuje `ML` z tabelą w użyciu (build 79).

### 4.6 Algorytm 13 — filtr Kalmana (autorski)

Algorytmy 10, 11 i 12 odpowiadają na to samo pytanie — *na ile wierzyć odczytowi
fazy z tej sekundy?* — liczbą ustaloną z góry: stanem maszyny stanów, stałą
czasową, poziomem w tabeli progów. Ten algorytm odpowiada na nie na podstawie
wariancji i robi to od nowa co sekundę.

Ma trzy zmienne stanu — **fazę**, **częstotliwość** i **starzenie** — każdą
z jej kowariancją. Wie, jak bardzo zaszumiony jest Twój detektor, bo to mierzy,
i jak szybko błądzi Twój oscylator, bo to również mierzy, więc waga każdego
odczytu wynika z tego, co te dwie liczby aktualnie mówią. Przy krótkich czasach
uśredniania, gdy detektor jest zaszumiony, a OCXO spokojny, filtr opiera się na
oscylatorze; przy długich, gdy OCXO błądzi, ustępuje GPS.

**Ile to kosztuje.** Trzy zmienne stanu i pomiar *skalarny*, więc podręcznikowe
odwracanie macierzy sprowadza się do jednego dzielenia: ok. 140 mnożeń
z akumulacją i 36 bajtów, raz na sekundę — mniej więcej mikrosekunda pracy
rdzenia M4F. Twierdzenie, że filtr Kalmana wymaga procesora Cortex-A albo układu
FPGA, dotyczy dwudziestostanowych filtrów GNSS, a nie tego.

**Holdover za darmo.** Stan obejmuje częstotliwość i starzenie wraz z ich
kowariancjami, więc utrata fazy nie jest przypadkiem szczególnym: filtr
przestaje aktualizować stan, ale dalej przewiduje i dalej steruje. Trend
pokazuje `NOPH`.

**Korzysta z dwóch pomiarów.** Fazy z detektora LTIC i częstotliwości z licznika
bramkowanego TIM2. Ten drugi pomiar nie jest dodatkiem: przy
niezsynchronizowanym picDIV w ogóle nie ma poprawnej fazy, a filtr mający tylko
pomiar fazy nie ma wtedy *żadnego* pomiaru — przewiduje ze stanu, który wciąż
jest zerowy, a oscylator odpływa. TIM2 pozwala też sprawdzić sam detektor:
częstotliwość to pochodna fazy, więc w danym oknie faza **musi** zmienić się
o sumę błędów częstotliwości. Detektor, którego odczyt się nie zmienia, choć
według TIM2 powinien, niczego nie mierzy — pętla ponownie uzbraja wtedy picDIV
i steruje wyłącznie na podstawie częstotliwości, dopóki detektor nie zacznie
działać poprawnie.

**Wszystko jest wyprowadzane z `CT` i `LC`.** Nic w nim nie jest stałą zmierzoną
na cudzym stanowisku: własny kwant detektora (`ns_per_volt × 3.3/4096`) wyznacza
początkową wartość szumu pomiaru i jej dolne ograniczenie, połowa pasma
detektora — kowariancję przy zimnym starcie, pasmo przebyte w jednym horyzoncie
— kowariancję częstotliwości, a `R/KT³` — początkową wartość szumu procesu. Po
ponownym wykonaniu `CT` albo `LC` wartości dostosowują się w ciągu sekundy. Przy
starcie filtr wypisuje jeden wiersz z tym, co ustalił:

```
KAL: from CT/LC  res 1.01ns  R0 2.52ns  Q0 0.000006600  P0 1500ns  lim 939LSB  arm<0.25Hz
```

**Dwa szumy procesu, nie jeden.** Model zegara, który realizuje ten filtr,
zawiera `Sf` — biały szum częstotliwości, który objawia się jako błądzenie
przypadkowe fazy — oraz `Sg`, błądzenie przypadkowe częstotliwości:
`Q = [[Sf·t + Sg·t³/3, Sg·t²/2], [Sg·t²/2, Sg·t]]`. Do 01.09 istniał tu tylko
`Sg` i to jedno pominięcie było całą przyczyną nadmiernego sterowania: bez `Sf`
jedynym sposobem wyjaśnienia fazy, która zmieniła się bardziej, niż
przewidywano, jest uznanie, że błądzi *częstotliwość*, co zwiększa wzmocnienie
aktualizujące stan częstotliwości — a za tym stanem podąża DAC. `Sf` jest teraz
mierzone, a nie adaptowane: różnice fazy z opóźnieniem 1 i 16 zawierają
`sigma_R² + Sf·k/2`, więc dwa opóźnienia oddzielają szum biały od błądzenia tam,
gdzie jedno nie wystarcza — a różnica, która nie przekracza dwóch sigm szumu
własnego estymatora, jest podawana jako zero, co dla czystego detektora jest
właściwą odpowiedzią. `KL` pokazuje tę wartość obok `R` i `Q`.

**Q się adaptuje, ale nie może wyprzedzić swojego horyzontu.** Filtr dostraja
szum procesu `Q` tak, aby jego własne innowacje miały taką wielkość, jakiej się
spodziewa. Ma to jedno systematyczne obciążenie, które na stanowisku dało
o sobie znać: gdy błąd detektora jest *skorelowany* — zero błądzi w skali minut
— innowacje są większe, niż filtr oczekuje, z powodu, który nie ma nic wspólnego
z oscylatorem, więc `Q` rośnie sekunda po sekundzie, aż kowariancja wzrośnie na
tyle, by je wyjaśnić. Wzrost się zatrzymuje, ale na wysokim poziomie. 30.08
płytka pracowała z `Q` 195 razy większym od wartości początkowej: filtr był pięć
razy szybszy od horyzontu, w którym miał sterować, i zmieniał DAC o 1,80 LSB na
sekundę wobec 0,49 dla algorytmu 11 tej samej nocy — bez żadnej poprawy fazy.

`(R/Q)^(1/3)` ma wymiar czasu i jest własną stałą czasową filtru; `Q = R/KT³`
oznacza dokładnie: *działaj tak szybko, jak pozwala zadany horyzont*. Właśnie
tam adaptacja jest teraz ograniczona: **filtr nie może działać szybciej niż
`KT`**, przy czym `R` jest brane z pomiaru, a nie z wartości początkowej —
dzięki temu reguła znaczy to samo na każdej płytce. Zmierzono na dwóch
obiektach, pięciu ziarnach generatora szumu i trzech poziomach błądzenia
detektora: ADEV dla krótkich tau dwukrotnie mniejsze, ruch DAC 2,4× mniejszy,
kosztem 7% w odchyleniu standardowym (sd) fazy. Odmowa pochłaniania przez `Q`
skorelowanego błędu detektora niczego nie odbiera, bo `R` już go zawiera: `R`
jest mierzone z różnic branych z szesnastosekundowym opóźnieniem, więc zero
błądzące w tych skalach czasu trafia do szumu pomiaru, gdzie jest jego miejsce.
Chcesz szybszej pętli? Skróć `KT` — teraz tylko to ją przyspiesza. Wartość
ustawiona ręcznie przez `KQ` jest używana bez zmian: ograniczenie dotyczy
adaptacji, a nie Ciebie. `KL` wypisuje `[at ceiling]`, gdy `Q` opiera się o to
ograniczenie. Samo to nie oznacza, że `KT` jest za długie, choć do buildu 70 tak
twierdziły ta instrukcja i `KL`: to, co podnosi Q, równie często pochodzi
z powolnego błądzenia po stronie GPS albo detektora, co z oscylatora — a szybsza
pętla je powiela — i na płytce Dana Wieringa (28–29.10) `KT 1000` pracowało przy
ograniczeniu i mimo to wypadło lepiej niż `KT 500`: ADEV płaskie na poziomie
2,9·10⁻¹² od 40 do 400 s, wobec garbu 4·10⁻¹² przy 100–150 s. Wartości `KT`
porównuj na podstawie ADEV, z osobnym przebiegiem dla każdej.

**Parametry** — wszystkie cztery są opcjonalne, a wartości domyślne są tymi,
których należy używać:

| Polecenie | Wartość domyślna | Znaczenie |
|---|---|---|
| `KR [ns]` | `0` = pomiar | Szum pomiaru. Zero oznacza „zmierz go z różnic samego detektora z szesnastosekundowym opóźnieniem” — szum biały i powolne błądzenie zera razem, i właśnie tego chcesz. Ustawiaj go tylko po to, by na czas eksperymentu unieruchomić filtr. |
| `KQ [v]` | `0` = adaptacja | Szum procesu, (ns/s)² na sekundę. Zero oznacza „adaptuj go na podstawie ciągu innowacji”. |
| `KT [s]` | `100` | Horyzont fazy: jak szybko sterowanie zeruje estymatę fazy. Krótszy mocniej podąża za GPS, dłuższy bardziej opiera się na oscylatorze. Wyznacza też cierpliwość testu utknięcia — pięć horyzontów daleko od zera i picDIV zostaje ponownie uzbrojony. Od buildu 67 zimny start używa z niego najwyżej 100 s (zob. `KT` niżej). |
| `KL` | — | Wypisuje stan: fazę, częstotliwość i starzenie, na ile każda z tych wartości jest wiarygodna, używane R i Q oraz ile odczytów odrzuciła bramka innowacji. `[at ceiling]` przy Q oznacza, że adaptacja opiera się o swoje ograniczenie. |

`KR`, `KQ` i `KT` zapisują się w chwili wpisania, we własnym rekordzie
pierścienia ustawień — `ES` nie jest potrzebne, a starszy firmware po prostu
nigdy nie odczytuje tego rekordu.

**Wiersz Learn** wygląda tak:

```
Learn: algo=13 (kalman) ph=-12.4ns f=-118.30ps/s sig=2.48ns R=2.64 rej=3 arm=1
```

— faza i częstotliwość, w które filtr *wierzy* (a nie odczyt z bieżącej sekundy
— właśnie po to jest filtr), na ile wierzy w fazę, zmierzony szum pomiaru, ile
odczytów odrzuciła bramka innowacji i ile razy ponownie uzbroił dzielnik.
`HOLD=<s>` pojawia się, gdy filtr działa wyłącznie na modelu, a `KF` — gdy
zakłócenie jest usuwane z horyzontem `KF` (build 69).

**W tunerze:** górny wykres pokazuje estymatę fazy z filtru, a pod nią `Vphase`
z liniami granic pasma — bo pytanie, które ta pętla nasuwa najczęściej, brzmi:
czy detektor w ogóle działa.

**Wyniki z symulatora** (`tools/loopsim`, pięć ziaren generatora szumu, dwa
obiekty, biały szum detektora): sd fazy **0,81 / 1,20 ns**, wobec 3,07 / 4,20
dla algorytmu 12 i 3,62 / 7,39 dla algorytmu 11. **Stanowisko pomiarowe pokazuje
co innego i to ono ma rację**: powtórzenie symulacji tych samych obiektów
z powolnym błądzeniem zera detektora odwraca kolejność (11: 7,45 → 10,07 ns; 13:
1,22 → 7,23), a na prawdziwym sprzęcie 29–30.08 ta sama płytka dała 2,96 ns (11)
wobec 5,2–5,9 ns (13), z płaskim poziomem szumu przy średnich czasach
uśredniania — na poziomie błądzenia samego detektora, niezależnie od pasma
pętli. Szum w symulatorze był zbyt biały; traktuj jego wyniki jako względne,
nigdy jako bezwzględne (4.6a).

---

### 4.6a Jak przebiega jedna sekunda pętli — i na co wpływają pokrętła

**Jedna sekunda, po kolei.** *Predykcja*: stan (faza, częstotliwość, starzenie)
jest przesuwany o sekundę naprzód. Potem najwyżej dwa *pomiary* go korygują —
faza z detektora LTIC (chyba że detektor jest w nasyceniu, odczyt jest zamrożony
albo wypada poza pasmem) i częstotliwość z TIM2 (zawsze; utrzymuje pętlę przy
życiu, gdy detektor nic nie widzi). Następnie *sterowanie*:
`u = -(freq + phase/KC)` — usuń estymowany błąd częstotliwości i wyzeruj
estymowaną fazę w horyzoncie **regulatora** `KC` (obowiązującym od pierwszego
ustalenia się pętli; wcześniej, w fazie dochodzenia, w łagodniejszym tempie
`KT`), z ograniczeniem do pasma detektora, a reszta poniżej 1 LSB przechodzi na
następną sekundę. Korekta może rosnąć tylko stopniowo (jej największa
dopuszczalna wartość jest rozłożona na jeden horyzont), dzięki czemu restart nie
szarpie oscylatorem, ale maleć może tak szybko, jak zażąda filtr — do buildu 65
nie mogła i dochodzenie od odchyłki pół herca przerzucało PWM od jednej skrajnej
wartości do drugiej (zob. listę zmian). To, co faktycznie trafiło na pin, jest
wliczane z powrotem do stanu częstotliwości. Wokół tego rdzenia: bramka
innowacji 4σ, test wiarygodności (czy faza zmienia się tak, jak według TIM2
musi? — z pominięciem wahań mniejszych niż rozdzielczość samego licznika),
cztery sekundy celowego wstrzymania pomiaru fazy po uzbrojeniu dzielnika
(odczyty rampy pokazują wtedy nasycenie, a nie fazę), uzbrojenie na starcie
ustalające nowe odniesienie oraz holdover.

**Spostrzeżenie o uczciwym R.** R podawane przez `KL` (~2,9 ns na tym
stanowisku) jest mierzone z różnic samego detektora z szesnastosekundowym
opóźnieniem: biały poziom szumu (~2,5 ns) plus przyrost powolnego błądzenia zera
w ciągu tych 16 s. **Pełne** błądzenie zera to odrębna struktura (~2,6 ns
w skali ~45 s na tym stanowisku), za którą filtr **celowo nie podąża** — dlatego
algorytm 13 odmawia śledzenia powolnej struktury detektora, za którą algorytm 11
podąża bez zastrzeżeń. Zmierzono: przy spokojnej pętli dph wykazuje płaski
poziom 5–9 ns od 10 s do 600 s uśredniania **niezależnie od pasma pętli** —
pasmo szerokie, adaptowane i sztywne dały ten sam poziom: poziom błądzenia
samego detektora. Czy lepszy *sygnał wyjściowy* daje śledzenie tego błądzenia
(11), czy odmowa (13), rozstrzygnie tylko niezależny wzorzec.

**`KR [ns]`** (domyślnie 0 = pomiar). Ustawienie na sztywno wartości białego
szumu (`KR 2.5`) sprawia, że filtr w pełni podąża za detektorem: sd@600
poprawiło się o ~30% w spokojnych godzinach, ale bramka 4σ zwęża się razem z R,
więc rzeczywiste zdarzenia GPS (dziesiątki ns) są odrzucane — liczba odrzuceń
wzrosła ze 163 do 5021 na noc. Ustawiaj tę wartość na sztywno tylko na potrzeby
eksperymentu; `KR 0` jest lepszą wartością domyślną.

**`KQ [v]`** (domyślnie 0 = adaptacja). Adaptacja działała dawniej jak zapadka:
skorelowany błąd detektora utrzymuje innowacje większe, niż przewiduje
kowariancja, więc **Q rosło** — do 195× wartości początkowej po jednej nocy, co
dawało filtr pięć razy szybszy niż jego horyzont, zmieniający DAC o 1,80 LSB/s
wobec 0,49 dla algorytmu 11. Teraz Q jest ograniczone do `R/KT³` — **filtr nie
może działać szybciej niż `KT`** — co zmniejsza ruch DAC 2,4× i o połowę
zmniejsza ADEV dla krótkich tau (4.6). Płytka Dana Wieringa, z tym samym
firmware'em i bez żadnych zmian, doszła aż do dawnej granicy: `Q` 1000× wartości
początkowej w ciągu 2h37m, DAC zmieniający się o 11,05 LSB/s i ADEV przy 20 s
równe 8,6e-11 wobec 3,1e-12 dla algorytmu 11 na tej samej płytce i z tym samym
wzorcem rubidowym. `KL` wypisuje `[at ceiling]`, gdy adaptacja opiera się
o ograniczenie. Ustawienie Q na sztywno na wartości początkowej
(`KQ 0.000006359` — dokładną wartość odczytaj z wiersza `KAL: from CT/LC`)
jeszcze bardziej usztywnia pętlę i niemal zamraża PWM; wartość ustawiona ręcznie
jest używana bez zmian, ograniczenie dotyczy adaptacji. **KQ zapisuje się
w chwili wpisania** — adaptację przywrócisz przez `KQ 0`.

**`KT [s]`** (domyślnie 100; w buildzie 60 — 200). Od buildu 36 jest to horyzont
**estymatora** — cierpliwość rozumienia, a nie szybkość rąk. Krótszy KT oznacza
szersze pasmo estymatora (i wyższe ograniczenie Q, bo granica wynosi `R/KT³`);
dłuższy — większe oparcie na stabilności samego oscylatora. Wyznacza też
cierpliwość testu utknięcia — pięć horyzontów daleko od zera powoduje ponowne
uzbrojenie picDIV. Tempem zerowania fazy zajmuje się teraz `KC`. To, która
strona 100 s jest właściwa, zależy od oscylatora: oscylator autora błądzi szybko
i potrzebuje 100 s; spokojny OCXO, mierzony względem wzorca rubidowego, może
potrzebować 300–1000 s, a komunikat polecenia `KT` dla wartości powyżej 200 s
mówi, jak wybierać: na podstawie ADEV, z osobnym przebiegiem dla każdej wartości
— a nie na podstawie Q przy ograniczeniu w `KL` (build 71; do buildu 70
komunikat zalecał wtedy skrócenie `KT`, a na płytce Dana `KT 1000` pracowało
przy ograniczeniu i wypadło lepiej niż `KT 500`). Od buildu 67 dochodzenie używa
`KT` tylko do 100 s — w horyzoncie regulatora, pierwszym oszacowaniu Q,
założeniu wstępnym dla częstotliwości i bramce uzbrojenia — więc długie `KT` nie
wydłuża już zimnego startu: w modelu spokojnej płytki `KT 1000` osiągało
synchronizację wcześniej po 28–41 minutach, a teraz po 6–12, a `KT 100`
dokładnie tak jak przedtem.

**`KC [s]`** (domyślnie 0 = auto = KT/3, czyli 33 s przy domyślnym `KT` —
w buildach 61–67 KT/6, w buildzie 60 KT, wcześniej KT/3; **obowiązuje dopiero od
pierwszego ustalenia się pętli** — w fazie dochodzenia i po restarcie algorytmu
sterowanie wraca do KT, od buildu 67 najwyżej 100 s). Określa, jak szybko *ręce*
zerują błąd fazy, który *rozumienie* już zna: estymata jest już wygładzona, więc
szybkie jej zerowanie wzmacnia korektę, a nie szum. Zmierzono na 20-godzinnym
logu: ADEV wyjścia lepsze o ~23% dla tau 256–4096 przy wzroście ditheringu DAC
z 0,37 do 0,52 LSB/s — to koszt, a nie darmowy zysk. **Oceniaj to po
oscylatorze, a nie po zapisanej fazie.** Zapisana faza to odczyt detektora,
a szybkie ręce poprawiają go, przenosząc na oscylator powolne błądzenie samego
detektora — a to oscylator jest tym, co opuszcza płytkę. Zachowanie oscylatora
to scałkowane PWM: jego kroki pomnożone przez herce na LSB; ADEV tej wielkości
zgadzało się z pomiarem płytki Dana względem wzorca rubidowego (14.10)
z dokładnością do kilku procent w zakresie od 4 do 400 s. Na płytce autora,
w jednej sesji: noc z `KC 16`, potem dwie noce i dzień z `KC 33` — PWM zmieniał
się 664–744 razy na godzinę zamiast 1349, a to ADEV było 1,7 raza niższe przy
4–16 s, o jedną piątą niższe przy 64 s i takie samo przy 256 s, w zamian za
o jedną piątą większą zapisaną fazę (sd 2,14–2,30 ns wobec 1,83) — to wartość
domyślna buildu 68. KT/6 (buildy 61–67) wybrano wyłącznie na podstawie zapisanej
fazy: noc z `KC 16` wobec algorytmu 11 w poprzednią noc, 2,63 wobec 2,73 ns,
przy PWM zmieniającym się ok. 2,5 raza częściej, krokami 1–4 LSB. `KT 200` /
`KC` = `KT` z buildu 60 dało 5,62 ns: dobrano je na podstawie symulacji bez
szybkiego szumu samego oscylatora, a tak wolny regulator ten szum przepuszcza.
W symulacji skalibrowanej na płytce `KC 25` daje mniej więcej fazę algorytmu 11
przy 1,4 raza większym ruchu DAC, a poniżej ~15 s faza niewiele zyskuje, za to
DAC porusza się znacznie więcej. (Wcześniejsze przemiatanie parametrów,
z którego wynikało, że długie `KC` jest niestabilne, wykonano na symulatorze,
który błędnie odczytywał część ułamkową DAC — zob. listę zmian buildu 60.)
Płytka zachowuje to, co zapisała, a wpisanie któregokolwiek z `KR`, `KQ`, `KT`,
`KC` lub `KF` zapisuje wszystkie pięć — płytka, na której w buildzie 60 wpisano
którekolwiek z nich, uruchomi się z `KT 200`; `KT 100` + `KC 0` przywracają
wartości domyślne. `KC` bez argumentu wypisuje wartość ustawioną i tę, która
faktycznie obowiązuje.

**`KF [s]`** (build 69; domyślnie 16 s, 10–250 s, `KF 0` = wyłączone). Horyzont,
którego regulator używa, dopóki trwa **zakłócenie**. `KC` to wybór dotyczący
szumu; skok częstotliwości oscylatora — spadek napięcia zasilania, uderzenie,
skok kwarcu — szumem nie jest, a wolny regulator pozwala mu odepchnąć fazę
odpowiednio dalej. 21.10 trzyminutowy spadek napięcia na szynie 5 V płytki
autora (do 4,37 V) przesunął częstotliwość OCXO o 2,7·10⁻⁹: przy `KC 33` faza
doszła do +75 ns, po powrocie napięcia przeskoczyła do −51 ns i znalazła się
w granicach ±10 ns dopiero po 12 minutach; w powtórzeniu z `KF 16`: +41/−29 ns
i 5½ minuty. Tryb włącza się, gdy estymata fazy filtru przekroczy 10-krotność
szumu płytki w spokojnych warunkach (20 ns na płytce autora, ok. 37 ns na
detektorze tak zaszumionym jak u Dana) albo gdy bramka ustąpi po dziesięciu
odrzuconych odczytach, a wyłącza się po dwóch minutach nieprzerwanie poniżej
3-krotności tego szumu. Działa na estymacie, a nie na odczycie, nigdy nie czyni
regulatora wolniejszym niż `KC`, a po starcie albo po własnym uzbrojeniu picDIV
czeka, aż faza się ustabilizuje (`AP` wpisane w konsoli liczy się jako
zakłócenie). Log informuje o zmianie horyzontu
(`KAL: disturbance (|phase| 43 ns) - controller 33 -> 16 s`,
`KAL: calm for 120 s - controller 16 -> 33 s`), wiersz `Learn:` kończy się na
`KF`, dopóki tryb jest aktywny, a `KL` go pokazuje. W spokojnej pracy tryb się
nie włącza. Zmierzono na płytce autora (26–27.10, skoki `SP` o +82 i +90 LSB):
z `KF 16` faza osiągnęła najwyżej −58 i −62 ns i znalazła się w granicach ±10 ns
po 4,4 i 4,0 minuty; z `KF 0` — −86 i −96 ns, pierwszy raz w granicach ±10 ns po
13 i 16 minutach, potem +14 i +12 ns w drugą stronę, a na stałe w tych granicach
po 25–27 i 32 minutach. Za każdym razem bramka ustąpiła 18–26 s po skoku.

**`KL` — odczytaj stan** przed eksperymentem, w jego trakcie i po nim: estymaty,
sigma estymaty fazy, R i Q faktycznie używane (`[at ceiling]` przy Q oznacza, że
adaptacja doszła do swojego ograniczenia `R/KT³` — w miejscu z nieustannymi
mikrozdarzeniami GPS dzieje się tak przez większą część nocy i jest to
właściwość nieba, a nie usterka), ostatnia innowacja, liczba odrzuceń,
**współczynnik adaptacji** (innowacje większe od przewidywanych; >1 podnosi Q,
<1 je obniża — od buildu 71 opisany jako `Q pushed up`, `Q pushed down` albo
`consistent`; do buildu 70 jako `wants more Q` i `wants less`, co brzmiało jak
rada dotycząca `KT`, a nią nie jest) oraz **minimum i maksimum Q** od początku
śledzenia (`lo..hi` — czy Q w nocy choć raz odeszło od ograniczenia).
Najbardziej pouczający nawyk: `KL`, potem `SW`, potem godzinny log.

**Trendy:** `KAL` (normalna praca), `REJ` (bramka odrzuciła odczyt — pojedyncze
i podwójne odrzucenia przy zdarzeniach GPS są normalne), `KEPT` (detektor
powtórzył poprzedni odczyt i filtr nie wziął z niego fazy — przy synchronizacji
mniej więcej co tysięczna sekunda, w czasie dochodzenia co trzecia; build 66),
`ARM` (ponowne uzbrojenie dzielnika — start, nasycenie albo utknięcie), `NOPH`
(brak fazy, sterowanie na podstawie modelu; **cztery sekundy NOPH zaraz po `ARM`
to celowe wstrzymanie** — rampa pokazuje wtedy nasycenie, a to nie jest faza),
`NoPL`/`NoCT` (brak kalibracji), `WAIT` (jeszcze brak danych). Jak wygląda dobra
noc — zob. [Aneks D](#aneks-d--filtr-kalmana-w-prostych-słowach).

### 4.7 Holdover sterowany modelem — `HM` (build 72, algorytmy 10–13)

Do buildu 71 holdover w algorytmach 10–13 zamrażał DAC w położeniu, w którym
zostawiła go pętla, i pozwalał OCXO pracować swobodnie (tylko algorytm 9
sterował w holdoverze, na podstawie wyuczonego współczynnika temperaturowego).
Od buildu 72 firmware, gdy pętla jest zsynchronizowana, uczy się, jak kod
sterujący tego oscylatora zależy od warunków otoczenia, a w holdoverze dalej
wpisuje kod, jaki byłby wtedy potrzebny. Pomysł pochodzi z SmartClock firmy HP
(trzy doby nauki, potem sterowanie na podstawie tego, czego się nauczył)
i z automatycznej kompensacji starzenia i temperatury w urządzeniach Jackson
Labs; wejściami są czujniki samej płytki.

**Czego się uczy.** W każdej minucie synchronizacji oblicza średnią kodu na
pinie, ciśnienie z BMP280 (jego własne, bez poprawki `PO`: zmiana `PO` to nie
pogoda) i jedno dodatkowe wejście do wyboru (`HM X`: domyślnie temperatura
z BMP280, albo AHT, LM75, prąd z INA219 — czyli straty ciepła termostatu — albo
nic) i dopasowuje

    kod = a + b·t + cP·P_lag + cX·X_lag

— nachylenie starzenia, współczynnik ciśnienia i współczynnik drugiego wejścia;
oba wejścia przechodzą przez człon inercyjny pierwszego rzędu (`HM TAU`,
domyślnie 120 min: termostat reaguje na otoczenie w ciągu godzin, a nie sekund).
Dopasowanie zapomina dane z pamięcią `HM MEM` godzin (48). Człon, którego
wejście nie zmieniło się na tyle, by dało się go zmierzyć (0,3 hPa, 0,2 °C albo
1 mA), pozostaje poza modelem — podobnie jak czujnik, którego nie ma na płytce;
gdy `CT` wyznaczyło już wzmocnienie na LSB, poza modelem pozostaje też człon
o współczynniku, jakiego nie ma żaden oscylator (ponad 1e-8 na dobę, 1e-9 na
hPa, 1e-8 na °C albo mA). Bez `CT` — gdy jego wzmocnienie ma wciąż wartość
z kompilacji — model nie zna wzmocnienia: nie ma tych granic, całkowita zmiana
w holdoverze jest ograniczona do 2000 LSB zamiast 1e-8 częstotliwości,
a spodziewane błędy są podawane w LSB·h, a nie w µs. Minuta, w której wejście
skacze bardziej, niż potrafi to zrobić pogoda (2 hPa, 2 °C albo 20 mA), nie jest
wykorzystywana, a w trybie testowym (4.10) oraz przez pół godziny po nim i po
holdoverze model niczego się nie uczy: do tego czasu kod odzwierciedla pętlę
odrabiającą błąd czasu, a nie potrzeby oscylatora.

**Dlaczego ciśnienie.** Na płytce Dana Wieringa (build 71, 95 h synchronizacji)
kod podążał za barometrem wierniej niż za czymkolwiek innym: r = −0,90,
a w paśmie 8–16 h, w którym występuje 12-godzinny pływ atmosferyczny,
a temperatura ma małą moc, −0,92 — ok. −3…−6 LSB na hPa, czyli rzędu 1e-11 na
hPa. Prosta starzenia dopasowana bez tego członu wypadała gorzej niż zamrożony
DAC (4,1 wobec 2,1 µs rms po 24 h): prosta przeprowadzona przez dobę czy dwie
zmian pogody to nie starzenie.

**Kiedy steruje.** `HM 1`, ustawienie domyślne, steruje w holdoverze dopiero
wtedy, gdy model nauczył się 24 h synchronizacji **i** jego własne wirtualne
holdovery wypadły lepiej niż zamrożony DAC. Co 3 h synchronizacji model
rozpoczyna jeden taki holdover: kod, który by wpisał, i kod, który firmware
dotąd utrzymywał, są całkowane względem kodu, który pętla faktycznie wpisała,
i po 2, 6, 12 i 24 h każdy z nich daje błąd czasu. To zmierzone wartości
holdoveru tej płytki; `HM` je wypisuje. Wszystko, co wstrzymuje naukę — utrata
synchronizacji, holdover (także `MH`), tryb testowy, kalibracja, inny algorytm —
przerywa trwający wirtualny holdover; `HM` liczy przerwane. Kryterium to wynik
po 6 h, z co najmniej czterech prób, oraz wyniki po 12 h i 24 h, gdy tylko będą
odpowiednio trzy i dwa; wynik po 2 h, przy którym oba błędy są małe
i zaszumione, nie wchodzi do kryterium. `HM 2` steruje, gdy tylko model nauczy
się 24 h; `HM 0` zamraża każdy holdover w algorytmach 10–13, jak dawniej
(algorytm 9 zachowuje własny mechanizm). Holdover, w którym model nie steruje,
podaje przyczynę:
`Holdover: DAC held where the loop left it (model still learning: 5.2 h of 24)`.

W holdoverze sterowanym przez model DAC jest zapisywany raz na minutę, ścieżką
precyzyjną, a na początku i potem co godzinę wypisywany jest spodziewany błąd
czasu. O każdej zmianie model od razu informuje pętlę, więc gdy holdover się
kończy, algorytmy 10 i 11, których wartości docelowe są bezwzględnymi kodami,
kontynuują od miejsca, w którym model zostawił kod, zamiast przywracać kod
sprzed holdoveru. (W `tools/loopsim`, przy 6-godzinnym holdoverze na obiekcie
z 29.09: bez tego przekazania pierwsza sekunda algorytmu 11 cofała DAC o 6,1 LSB
i podwajała najgorszą fazę w następnej godzinie.) Inny zapis do DAC (`SP`,
przemiatanie), kalibracja, `HM 0`, zmiana algorytmu, tryb testowy (`TEST ON`,
4.10) albo wejście, które skacze w ciągu minuty (czujnik, który uległ awarii
i podaje stałą wartość), przerywa sterowanie i zostawia DAC tam, gdzie jest.
Przestawienie zworki zakresu albo zmiana ścieżki DAC powoduje, że model zaczyna
od nowa, bo jego kody znaczyły co innego; model jest przechowywany w RAM, więc
po restarcie również zaczyna od nowa.

**Czego się spodziewać.** Log Dana, przepuszczony przez model z firmware'u
(holdovery rozpoczynane co 30 min po 48 h nauki; błąd czasu w µs, rms /
najgorszy):

| po | zamrożony DAC (do buildu 71) | model |
|---|---|---|
| 2 h | 0,05 / 0,12 | 0,03 / 0,11 |
| 6 h | 0,30 / 0,57 | 0,20 / 0,58 |
| 12 h | 0,79 / 1,76 | 0,44 / 1,18 |
| 24 h | 2,09 / 4,79 | 0,87 / 1,96 |

Dla porównania dane katalogowe: Trimble Thunderbolt ±1 µs w ciągu 2 h, HP 58503B
< 8,6 µs w ciągu 24 h, Fury z DOCXO < 7 µs w ciągu 24 h. Starty 24-godzinnych
prób nakładają się na siebie, więc w praktyce jest to jedna niezależna doba;
wartości dla Twojej płytki pojawią się w `HM` po dwóch–trzech dobach.

**Pomiar holdoveru.** Liczy się błąd czasu względem wzorca, który sam nie
dryfuje. Z wzorcem rubidowym albo drugim GPSDO i programem TimeLab (albo
dowolnym rejestratorem fazy): utrzymuj synchronizację przez co najmniej dwie
doby, zanotuj, czego spodziewa się `HM`, potem włącz `MH` (albo odłącz antenę)
na 24 h z rejestracją fazy, a następnie `MD`. Faza po 2 h i po 24 h to liczby,
które należy zestawić z tabelą powyżej i z danymi katalogowymi. `HM 0` przed
`MH` daje wynik dla zamrożonego DAC na tej samej płytce, do porównania A/B.

### 4.8 Odbiornik: integralność, maski, opóźnienia, systemy — `GI` `GE` `GC` `CD` `GNSS` (build 72)

**Integralność.** Co 10 s firmware odpytuje odbiornik o stan nadzoru anteny
(rozwarcie albo zwarcie), monitora zakłóceń (usterką jest stan CRITICAL; stan
WARNING jest tylko wyświetlany) i — jeśli odbiornik go ma — detektora spoofingu
(`MON-HW`; w ZED-F9T `MON-RF`, dla każdego bloku RF; `NAV-STATUS`). `GI`
pokazuje, co odbiornik zgłosił. Usterka jest liczona od drugiego z kolei
raportu, który ją pokazuje, do minuty po ostatnim takim raporcie, i jest
ogłaszana komunikatem:
`GNSS integrity: antenna fault (open or short) - reported only (GI to act on it)`.
Z `GI ANT JAM SPOOF` — dowolnym z nich albo z `GI ALL` — wybrane usterki
dodatkowo **uruchamiają holdover**, dokładnie tak jak utrata fixa, a holdover
kończy się tak samo: po nieprzerwanych 10 s fixa i impulsów bez usterki
(`GNSS integrity fault gone — auto-holdover disengaged`). Rozwarta antena,
zagłuszarka czy spoofer mogą pozostawić fix i impuls wyglądające na całkowicie
poprawne. `GI 0`, ustawienie domyślne, tylko informuje i nic więcej nie robi.

Co odbiornik potrafi zgłosić, zależy od odbiornika: nadzór anteny wymaga układu
detekcji (w module LEA-M8T jest on wbudowany; NEO-M8T wymaga układu
zewnętrznego), *stan* zagłuszania pochodzi z monitora zakłóceń odbiornika
(`CFG-ITFM` w u-center; gdy monitor jest wyłączony, stan jest odczytywany jako
nieznany — wskaźnik działa niezależnie od tego), a detektor spoofingu mają
nowsze wersje firmware'u M8 i F9T. Odbiornik, który nie potrafi czegoś zgłosić,
podaje „not supervised” albo „no monitor” i nigdy nie jest to usterka.
O komunikat, na który odbiornik nigdy nie odpowiada, po trzech próbach firmware
pyta już tylko raz na kwadrans.

**Maski.** `GE <st>` ustawia maskę elewacji (konfiguracja startowa zawsze
ustawiała 5°); `GC <dBHz>` — minimalny stosunek C/N0, jaki satelita musi
osiągnąć, by w ogóle był używany (`minCNO` odbiornika — a nie próg z NAV5, który
decyduje jedynie o tym, czy odbiornik próbuje wyznaczyć fix). Nisko położone
i słabe satelity to główne źródło wielodrożności, a wielodrożność to wkład
strony GPS przy 10⁴ s i dłuższych czasach. 10–15° i 25–30 dBHz to rozsądne
wartości początkowe, ale to eksperyment: porównaj ADEV przy 10⁴ s z kilku dób
dla każdego ustawienia. `GE OFF` / `GC OFF` przywracają w odbiorniku wartości,
które miał przy starcie.

**Opóźnienia.** `CD <ns> [<user ns>]` ustawia opóźnienie kabla antenowego (oraz
opóźnienie użytkownika dla reszty toru sygnałowego). Odbiornik przesuwa o tę
wartość swój impuls, a pętla podąża za nim, więc zmienia to położenie PPS
w czasie, a nie jego częstotliwość: ma to znaczenie tylko wtedy, gdy używasz PPS
jako źródła czasu (NTP, znakowanie czasem). Ustaw to raz, przed pomiarem —
zmiana jest skokiem fazy, który pętla musi potem odrobić. Kabel koncentryczny
opóźnia sygnał o ok. 5 ns na metr (RG58, współczynnik skrócenia 0,66). Po zaniku
zasilania samego odbiornika dostaje on te wartości ponownie dopiero po
zakończeniu survey-in (w jego trakcie firmware się z odbiornikiem nie
komunikuje): impuls przeskakuje wtedy o nie jednorazowo. Sekcja 4.9 pokazuje,
jak za ich pomocą ustawić 1PPS z picDIV na UTC.

**Systemy.** `GNSS GPS,GAL,QZSS` (dowolne z `GPS GAL GLO BDS QZSS SBAS`; GPS
jest zawsze zachowywany) wybiera konstelacje. M8T obsługuje jednocześnie
najwyżej trzy spośród GPS, Galileo, GLONASS i BeiDou i odrzuca większą liczbę;
LEA-6T nie ma `CFG-GNSS`, więc tam polecenie `GNSS` jest odrzucane. Odbiornik
może z tego powodu zrestartować śledzenie satelitów, a survey-in może rozpocząć
się od nowa, dlatego systemy, które odbiornik już obsługuje, nie są wysyłane
ponownie. `GNSS OFF` przywraca to, co odbiornik miał.

**Sygnały (build 75).** F9 śledzi każdy system w dwóch pasmach — L1 i L2
w ZED-F9T-00B, L1 i L5 w odbiorniku L1/L5, takim jak ZED-F9T-10B — a `GSIG`
wybiera sygnały pojedynczo. `GSIG L1` zostawia sam sygnał L1 każdego systemu;
`GSIG L1L2` dodaje pasmo L2: L2C GPS i QZSS, E5b Galileo, B2I BeiDou, L2OF
GLONASS; `GSIG L1L5` pasmo L5: L5 GPS i QZSS, E5a Galileo, B2a BeiDou. Sygnały
można też podać tak, jak wypisuje je `GI` — `GSIG GPS L2C, GAL E5B, QZSS L1S`
albo `GSIG GPS_L2C,GAL_E5B` — i dodać do pasma: `GSIG L1L2 QZSS L1S`. Sygnał L1
każdego systemu (L1C/A GPS i QZSS, E1 Galileo, B1I BeiDou, L1OF GLONASS) zostaje
zawsze: pasmo nigdy nie jest włączane bez niego. L1C/A SBAS i L1S QZSS, które
wspomagają pozostałe, są wysyłane tylko wtedy, gdy się je wymieni, a poza tym
zostają takie, jak ma je odbiornik — odbiornik czasowy ma SBAS fabrycznie
wyłączony. Firmware czyta, które z tych kluczy ma odbiornik, pasmo po paśmie,
i zapisuje tylko te; `GI` pokazuje, co odbiornik śledzi, a pod tym, co ma, ale
nie śledzi. Każda zmiana sygnału resetuje podsystem GNSS odbiornika — śledzenie
zaczyna się od nowa, a survey-in może też — dlatego nic nie jest wysyłane, gdy
nic się nie różni. B1C BeiDou i L5 NavIC, których `GSIG` nie nazywa, zostają
takie, jakie ma je odbiornik; u-blox 6, 7 i 8 nie mają kluczy sygnałów i nie
dostają żadnego. `GSIG OFF` oddaje odbiornikowi to, co miał.

Nic nie jest zapisywane do odbiornika, jeśli tego nie ustawisz: gdy żadne z tych
ustawień nie zostało zmienione, odbiornik zachowuje dokładnie swoją
dotychczasową konfigurację. To, co ustawisz, trafia do pamięci RAM odbiornika
i jest wysyłane ponownie przy każdym starcie. Odbiorniki starszej generacji
(LEA-6T, M8T) dostają `CFG-NAV5` (samą elewację, przez jej maskę) oraz
`CFG-NAVX5` / `CFG-TP5` / `CFG-GNSS`, odczytane, zmienione i zapisane
z powrotem; ZED-F9T, który ich nie przyjmuje, dostaje `CFG-VALSET`. Firmware
próbuje pierwszej drogi, w razie niepowodzenia przechodzi do drugiej i dla
każdego ustawienia podaje, której użył; `GI` pokazuje wartości odbiornika obok
Twoich. Wszystko zapisuje się samoczynnie (`ES GNSS`), a `ER` wysyła do
odbiornika to, co zmieniają przywrócone ustawienia.

Odbiornik, który przy starcie nie przyjął żadnego polecenia UBX — klon
z `GPSDO_FAKE_UBLOX` albo taki, który nie odpowiedział przy wykrywaniu prędkości
transmisji — nie dostaje stąd niczego, nawet zapytań, i `GI` to sygnalizuje.
„Własne” wartości odbiornika to te, które zgłosił po raz pierwszy po bieżącym
starcie: jeśli płytka uruchamia się ponownie, a odbiornik nie traci zasilania,
nadal ma Twoje wartości i to one stają się „jego własnymi” — aby `OFF`
przywróciło jego wartości domyślne, najpierw wyłącz i włącz zasilanie całej
płytki albo zrestartuj odbiornik poleceniem `GR`.

**Dwa pasma.** ZED-F9T odbiera L1 razem z L2 albo L5 i przy dwóch pasmach sam
usuwa opóźnienie jonosferyczne — największy błąd pomiaru
jednoczęstotliwościowego w skali doby, dokładnie tam, gdzie leży gałąź GPS
w ADEV. `GI` podaje „2 RF blocks: dual band”, gdy tak raportuje odbiornik. Na
płytce Dana efekt termiczny w fazie jest tego samego rzędu, więc zmieniaj jedną
rzecz naraz i porównuj ADEV z kilku dób. (Model holdoveru do tych rzeczy nie
należy: działa tylko w holdoverze i nie wpływa na zsynchronizowaną pętlę.)

**Limity survey-in.** `SVT <s>` i `SVA <m>` (build 72) ustawiają dwa limity, do
których prowadzony jest survey-in, a które dotąd były wkompilowane: minimalny
czas, od 10 s do doby (`GPSDO_SVIN_MIN_SECS` z kompilacji, 300 s), i dokładność
3D, od 1 cm do 100 m, z rozdzielczością milimetra (`SVA 1.5`;
`GPSDO_SVIN_ACC_LIMIT` z kompilacji, 5 m). Odbiornik u-blox kończy survey-in,
gdy spełnione są oba; `DEF` przywraca wartość z kompilacji. Trwający survey-in
zachowuje limity, z którymi go rozpoczęto, i tak samo robi pilnujący go monitor
firmware'u: nowe trafiają do odbiornika z następnym survey-in — przy `GR` albo
przy starcie po zaniku zasilania odbiornika. `GR` rozpoczyna go także na
odbiorniku, który zachował Time Mode przez reset, o ile `SVT` lub `SVA` zmieniły
się od jego survey-in (build 74). Bez argumentu `SV`, `SVT` i `SVA` podają stan
survey-in: włączony czy nie, limity i to, czy pochodzą z kompilacji, oraz jego
etap (`now: surveying, 123 s, 7.210 m`, `now: Time Mode (time-only fix)`).
Zapisują się razem z grupą odbiornika (`ES GNSS`, zapis samoczynny).

Dłuższy survey-in daje dokładniejszą stałą pozycję, ale ma swoją cenę: do jego
końca odbiornik pracuje w trybie nawigacyjnym, jego PPS jest bardziej
zaszumiony, a firmware z nim nie rozmawia — zapytania o integralność i powyższe
ustawienia czekają na koniec survey-in albo na limit samego monitora,
trzykrotność `SVT`, nie mniej niż 10 minut.

**Restart.** `GR` restartuje odbiornik i konfiguruje go od nowa: z gorącym
startem, a z `GR WARM` bez efemeryd i z `GR COLD` bez niczego, co wiedział (to
zalecenie u-bloksa po wyłączeniu któregoś systemu). Jest to kontrolowany reset
programowy (UBX-CFG-RST), po którym odbiornik pracuje z konfiguracją zapisaną we
własnej pamięci, z własną prędkością transmisji, bez niczego, co zapisał w nim
ten firmware. Dlatego zadanie GPS robi ponownie to, co przy starcie — sprawdza
prędkość transmisji, ogranicza NMEA, ustawia tryb stacjonarny, 38400, TIM-TP —
potem odczytuje odbiornik i zapisuje z powrotem `GE` `GC` `CD` `GNSS`, pyta
o integralność, a na końcu rozpoczyna nowy survey-in (przy `SV 1`) z limitami
`SVT` i `SVA` z tej chwili: po systemach, bo ich zmiana może zrestartować
śledzenie satelitów. O tym, czy jest potrzebny, decyduje to, co odbiornik mówi
po resecie (build 74): LEA-6T i LEA-M8T tracą Time Mode, który ten firmware
ustawił w ich RAM, i dostają survey-in; odbiornik, który zachowuje Time Mode
przez reset — tak robi ZED-F9T, a także każdy odbiornik z Time Mode zapisanym we
własnej pamięci — zgłasza fix time-only i go zachowuje
(`ZED-F9T: already in Time Mode (time-only fix) - not restarting it`), chyba że
`SVT` lub `SVA` zmieniły się od jego survey-in: wtedy dostaje survey-in z nowymi
limitami, a F9 jest najpierw wyprowadzany z Time Mode, a nowe survey-in jest
śledzone, gdy odbiornik pokaże je w toku: jego pierwsze odpowiedzi mogą jeszcze
nieść flagi zakończonego (build 75). Do builda 74 sprawdzenie patrzyło też na
flagi zadania GPS, wciąż w stanie sprzed resetu, i brało odbiornik nawigujący po
nim za odbiornik w Time Mode. Pętla przechodzi w holdover od chwili wpisania
`GR` (`GNSS receiver restart — auto-holdover engaged`) do ponownego
skonfigurowania odbiornika i wraca jak po utracie fixa, po 10 s czystej
referencji. Konsola podaje każdy krok i kończy się linią
`GNSS restart: done in 9 s`; średnie częstotliwości zaczynają się od nowa. `GR`
jest odrzucane w czasie kalibracji i przy otwartym tunelu GPS. Odbiornik, który
od startu nie przyjął żadnego polecenia UBX, jest konfigurowany od nowa bez
resetu — co pozwala też znaleźć taki, który przy starcie nie odpowiedział.

**Gdy odbiornik traci ustawienia.** Wszystko powyższe jest w pamięci RAM
odbiornika: wyłączone przez firmware zdania NMEA, tryb stacjonarny, 38400,
TIM-TP, Time Mode, `GE` `GC` `CD` `GNSS`. Odbiornik, który zrestartuje się sam —
przy spadku napięcia zasilania, z powodu własnego watchdoga — wraca
z konfiguracją zapisaną we własnej pamięci, a do builda 72 nic o tym nie mówiło
firmware'owi. Na stole Jarosława tak się stało 88 s po włączeniu i noc minęła
w trybie nawigacyjnym bez qErr, z pięciokrotnie większym szumem fazy niż w Time
Mode. Teraz zdradzają to trzy objawy: survey-in, który trwał, zatrzymuje się bez
pozycji; czas pracy odbiornika, odczytywany co 10 s, cofa się; albo przez 10 s
nie przychodzi żadne zdanie NMEA — odbiornik wrócił z prędkością transmisji
zapisaną w sobie albo zniknął. Konsola podaje, który
(`GNSS: the receiver has lost its settings - …`), a firmware konfiguruje
odbiornik od nowa tak jak `GR`, tylko bez resetu: sprawdza prędkość transmisji,
znajdując go na tej z 9600, 19200, 38400, 57600 i 115200, z którą wrócił, potem
NMEA, tryb stacjonarny, 38400, TIM-TP, `GE` `GC` `CD` `GNSS` i nowy survey-in,
chyba że odbiornik zgłasza fix time-only (zmienione `SVT` / `SVA` czekają wtedy
na `GR`); pętla jest w tym czasie w holdoverze. Na końcu
`GNSS: set up again in 21 s`. Nie w czasie kalibracji, która potrzebuje
impulsów: czeka na jej koniec. Nie dwa razy w ciągu 10 minut: odbiornik, który
restartuje się raz za razem, nie jest bez końca konfigurowany, a taki, który
zniknął, jest szukany ponownie po 10 minutach i tak dalej, aż wróci. Raport
(`GI`, `SV`) podaje, kiedy to było ostatnio i dlaczego
(`set up again (lost settings): last 3 min ago, …`). Jeśli to zobaczysz,
najpierw sprawdź zasilanie odbiornika.

**Identyfikacja.** Przy starcie — przed survey-in — i po `GR` albo ponownej
konfiguracji firmware pyta odbiornik o `MON-VER`, a odpowiedź decyduje
o survey-in (build 72). Dostaje go tylko odbiornik, który go przyjmuje: czasowy
(firmware `TIM …` albo `FTS …` w LEA-M8F) albo ZED-F9P (`HPG …`), który robi
survey-in dla stacji bazowej; u-blox 6 nie podaje swojego firmware'u, więc
dostaje `CFG-TMODE` i zostaje uznany za nawigacyjny, jeśli je odrzuci i nie
zgłasza survey-in. I tylko w wiadomości swojej generacji: `CFG-TMODE` dla
u-bloksa 6, `CFG-TMODE2` dla M8, `CFG-VALSET` dla F9 i nowszych; odbiornik,
który nie odpowiada na `MON-VER`, dostaje wszystkie trzy po kolei, jak dotąd.
Start podaje to w jednej linii
(`GPS: receiver LEA-M8T-0, firmware TIM 1.10 - u-blox M8, a timing receiver`).
`GI` pokazuje model, firmware i protokół
(`receiver LEA-M8T-0, firmware TIM 1.10, protocol 22.00`) oraz wersje
oprogramowania i sprzętu. `GI` — a także `GE`, `GC`, `CD` i `GNSS` bez
argumentu — kończy się stanem survey-in, ostatnim restartem i ostatnią ponowną
konfiguracją po utracie ustawień.

**W tunerze** wszystko to jest na zakładce GNSS: ustawienia,
**Send and restart** i to, co mówi moduł (część 8.3).

### 4.9 Polecenia buildu 72 na przykładach — i wyjście 1PPS względem UTC

Sekcje 4.7 i 4.8 opisują, co robią nowe polecenia. Ta pokazuje, co wpisujesz
i co otrzymujesz w odpowiedzi, a kończy się pytaniem, dla którego w ogóle
istnieją opóźnienia: czy 1PPS z picDIV to sekunda UTC i jak sprawić, by nią był.

Poniższe odpowiedzi to oryginalny tekst firmware'u, uzyskany z jego kodu
uruchomionego na PC z symulowanym oscylatorem i symulowanym odbiornikiem LEA-M8T
(testy hostowe w `tools/hosttests`). Układ jest taki, jaki wypisuje płytka.
Liczby pochodzą z symulacji: jej oscylator zachowuje się dokładnie tak jak
model, więc błędy modelu są znacznie mniejsze, niż pokaże prawdziwa płytka —
realistyczny obraz daje powtórzenie logu Dana w 4.7. Wiersze, które wpisujesz,
są tu oznaczone `>`, `...` zastępuje pominięte wiersze, a każde polecenie
zmieniające ustawienie odpowiada też `[auto-saved: HM]` albo
`[auto-saved: GNSS]`.

**1. Jak model się uczy — `HM`.** Niczego nie trzeba włączać: gdy jeden
z algorytmów 10–13 jest zsynchronizowany, model uczy się sam. Pierwszego dnia:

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

`LEARN` oznacza mniej niż 24 h synchronizacji. Holdover w tym stanie zostawia
DAC tam, gdzie zostawiła go pętla, i informuje o tym:
`Holdover: DAC held where the loop left it (model still learning: 6.0 h of 24)`.
Dopasowanie zawiera na razie tylko człon ciśnienia; kolejny człon dochodzi, gdy
jego wejście zmieni się na tyle, by dało się to zmierzyć. Po dwóch–trzech
dobach:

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

Czytaj od góry. `READY`: model nauczył się swoich 24 h, a jego wirtualne
holdovery wypadły lepiej niż zamrożony DAC, więc następny holdover będzie
sterowany (`CHECK` w tym miejscu oznacza: nauczony, ale jeszcze nie wykazał, że
jest lepszy). Wiersze dopasowania podają każdy współczynnik w LSB oraz, po
wykonaniu `CT`, jako względną zmianę częstotliwości. Tabela to własny rejestr
holdoverów tej płytki: dla każdego horyzontu błąd czasu, jaki zostawiłby model,
obok błędu, jaki zostawiłby zamrożony DAC, a w nawiasie liczba wirtualnych
holdoverów, z których obliczono tę wartość rms.

**2. Holdover sterowany przez model — `MH` … `MD`.**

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

Pierwszy wiersz mówi, które człony sterują i czego się spodziewać; potem pojawia
się jeden wiersz na godzinę; `HM` pokazuje trwający holdover, a ostatni wiersz —
całkowitą zmianę przekazaną pętli. Przez pół godziny po holdoverze `HM` pokazuje
`learning paused for 29 min more: after a holdover or a test the loop is still taking the time error back`.
Aby porównać A/B na tej samej płytce, wpisz `HM 0` przed następnym `MH`: taki
holdover zamraża DAC, jak w każdym buildzie przed 72.

**3. Zmiana tego, z czego model się uczy.** Każde z tych poleceń, jeśli zmienia
wartość, rozpoczyna naukę od nowa — 24 h do następnego `READY`:

| Wpisujesz | Co robi | Kiedy |
|---|---|---|
| `HM X LM75` | bierze LM75 jako drugie wejście | LM75 jest bliżej oscylatora niż BMP280 |
| `HM X INA` | bierze prąd z INA219 | mierzy prąd zasilania termostatu, a więc jego własne straty ciepła |
| `HM X OFF` | tylko starzenie i ciśnienie | nie masz wejścia temperatury, któremu ufasz |
| `HM TAU 180` | opóźnia wejścia o 3 h zamiast 2 | masywna obudowa: zmiany otoczenia docierają do termostatu powoli |
| `HM MEM 72` | pamięta 72 h zamiast 48 | spokojniejsze dopasowanie, wolniej nadążające za rzeczywistą zmianą |
| `HM P 0` / `HM A 0` | pomija człon ciśnienia / starzenia | aby sprawdzić, ile ten człon jest wart na Twojej płytce |
| `HM RESET` | zapomina wszystko | płytka została przeniesiona albo zmieniła się jej obudowa lub zasilanie |

`HM 2` steruje, gdy tylko model nauczy się 24 h, bez czekania na wirtualne
holdovery; `HM 1` przywraca ustawienie domyślne.

**4. Co zgłasza odbiornik — `GI`.** Gdy nic nie jest ustawione:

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

Pierwszy wiersz podaje rodzinę komunikatów, które odbiornik przyjmuje: z jego
MON-VER (dwa wiersze niżej) albo z odpowiedzi na pierwsze ustawienie; bez
żadnego z nich brzmi `receiver generation not known yet`. Dopóki niczego nie
ustawisz, firmware niczego do odbiornika nie zapisuje. Pod każdym Twoim
ustawieniem widnieje to, co odbiornik ma teraz, więc ustawienie, które nie
dotarło, widać od razu.

**5. Holdover po usterce anteny — `GI ANT`.** Wybierz usterkę, a potem odkręć
antenę, żeby zobaczyć, jak to działa:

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

Usterka liczy się od drugiego z kolei raportu i jeszcze przez minutę po
ostatnim; holdover kończy się potem tak samo jak po utracie fixa. `GI ALL`
dodaje zagłuszanie i spoofing; `GI 0` przywraca samo informowanie.

**6. Maski — `GE`, `GC`.**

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

Obie maski są wysyłane razem, więc drugie polecenie potwierdza obie. Pierwszy
wiersz każdej odpowiedzi pochodzi od polecenia; wiersze `GNSS:` pojawiają się
chwilę później, gdy odbiornik potwierdzi odbiór, i podają, który komunikat
przyjął. `GE OFF` i `GC OFF` przywracają w odbiorniku to, co miał przy starcie.

**7. Konstelacje — `GNSS`.**

```
> GNSS GPS,GAL
GNSS: sending the systems to the receiver (an M8T runs at most three at once)
  [auto-saved: GNSS]
GNSS: systems GPS+GAL - set (CFG-GNSS)
GNSS: the receiver may restart its tracking for this; a survey-in may start again
```

Jeśli poprosisz M8T o cztery główne systemy, odpowiedź brzmi
`GNSS: systems GPS+GAL+GLO+BDS - the receiver did not take it`; odbiornik
zachowuje dotychczasowe ustawienia.

W ZED-F9 także sygnały — `GSIG`. Samo pasmo L1:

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

Lista za długa na jeden wiersz ciągnie się dalej pod swoim początkiem.
`GSIG L1L2` przywraca pasmo L2, a `GSIG OFF` to, co miał odbiornik; w LEA-6T
albo M8T odpowiedź brzmi
`GNSS: signals (GSIG) - only a Gen9 receiver has them: nothing sent`.

**8. Wyjście 1PPS a UTC — `CD`.** 1PPS z picDIV jest powiązany z UTC, ale nie
pokrywa się z nim: ma stałe przesunięcie rzędu mikrosekundy, które `CD` może
usunąć. Skąd się bierze to przesunięcie:

- **Detektor.** W algorytmach 10–13 rampa ładuje się od zbocza PPS odbiornika do
  zbocza picDIV, więc zbocze picDIV musi wypadać po zboczu odbiornika. Pętla
  utrzymuje je w punkcie pracy detektora (`zero_offset` w `LL`, ok. 1,85 V),
  a na rampie o τ = R8 × C13 ≈ 1 µs odpowiada to ok. 1 µs opóźnienia. Dokładna
  wartość zależy od R8 × C13 na Twojej płytce.
- **Kabel antenowy.** Ok. 5 ns na metr, dopóki nie podasz tej wartości w `CD`.
- **Odbiornik.** Jego własny impuls odwzorowuje UTC z dokładnością do
  kilkudziesięciu nanosekund (u-blox podaje 30 ns rms dla LEA-6T) i nic
  w firmware'ze tego nie poprawi. To, czy jego impuls czasu jest zgodny z siatką
  sekund GPS, czy UTC, nie zmienia położenia zbocza: obie siatki różnią się
  o całkowitą liczbę sekund.

Pętla utrzymuje to przesunięcie w miejscu, więc jest ono stałe, a nie błądzące.
Dotyczy to jednak tylko algorytmów z detektorem fazy:

| Algorytmy | 1PPS z picDIV |
|---|---|
| 10–13 (detektor fazy) | stałe ≈ 1 µs po PPS odbiornika |
| 4, 5, 7 (PLL na liczniku; 8 blisko synchronizacji) | pozostaje tam, gdzie ustawiło je uzbrojenie, gdzieś w oknie ok. 450 ns |
| 0, 3, 6 (FLL; 8 przy dużym błędzie) | powoli odpływa od GPS — uzbrój ponownie przez `AP` |

Samego detektora nie da się ustawić na zero, bo impuls ładowania musi mieć jakąś
szerokość. Przesunięcie usuwa się więc przed detektorem: odbiornik dostaje
polecenie, by wysyłał impuls wcześniej o tę samą wartość, a pętla, podążając za
impulsem, ustawia zbocze picDIV dokładnie na początku sekundy.

1. **Sprawdź, w którą stronę Twój odbiornik uwzględnia opóźnienie użytkownika.**
   Opis interfejsu u-blox tego nie mówi, a nota aplikacyjna u-blox
   o zastosowaniach czasowych sugeruje, że wartość dodatnia *opóźnia* impuls.
   Przy zsynchronizowanej pętli wpisz `CD <kabel> 200` i przez kilka następnych
   sekund obserwuj `Vphase` i `dph` w raporcie. Rampa biegnie od zbocza
   odbiornika do zbocza picDIV: jeśli wartości skoczą **w górę**, impuls
   odbiornika przesunął się wcześniej i właśnie dodatni znak jest Ci potrzebny;
   jeśli w dół — potrzebujesz ujemnego. Przywróć poprzedni stan przez
   `CD <kabel> 0` i pozwól pętli się ustabilizować.
2. **Zmierz przesunięcie.** W stanie synchronizacji, dwukanałowym oscyloskopem
   albo licznikiem odcinków czasu: od narastającego zbocza PPS odbiornika do
   narastającego zbocza 1PPS z picDIV, oba mierzone na płytce. Bez przyrządu
   oszacowaniem jest R8 × C13 (1,85 V to 63 % napięcia, do którego dąży rampa —
   jedna stała czasowa), z dokładnością wynikającą z tolerancji tych dwóch
   elementów.
3. **Ustaw raz.** `CD <kabel ns> <user ns>`: opóźnienie kabla to jego długość ×
   5 ns, opóźnienie użytkownika to zmierzone przesunięcie ze znakiem z kroku 1.
4. **Poczekaj, aż pętla ponownie się zsynchronizuje.** Skok wynosi mikrosekundę,
   czyli wychodzi poza rampę detektora, więc spodziewaj się, że pętla straci
   synchronizację, ponownie uzbroi picDIV i dojdzie do synchronizacji, jak po
   każdym takim skoku. Odstęp zmierzony w kroku 2 pozostaje bez zmian, bo należy
   do detektora; przesunęły się oba zbocza, razem.

Krok 3 dla 5 m kabla RG58 i zmierzonych 1040 ns, w odbiorniku, w którym wartość
dodatnia oznacza wcześniej:

```
> CD 25 1040
CD: sending the delays to the receiver - the PPS moves by the change,
    and the loop follows it: set it once, not in the middle of a run
  [auto-saved: GNSS]
GNSS: antenna cable delay 25 ns, user delay 1040 ns - set (CFG-TP5)
```

`GI` pokazuje potem `delays (CD): cable 25 ns, user 1040 ns`, a pod tym to, co
ma odbiornik.

Potem pozostaje już tylko własna dokładność odbiornika i błąd Twojego pomiaru.
`CD OFF` przywraca w odbiorniku opóźnienia, które miał przy starcie.
W algorytmach opartych na liczniku (0–9) znaczenie ma tylko opóźnienie kabla:
nie ma tam stałego przesunięcia detektora do usunięcia.

### 4.10 Tryb testowy — `TEST` (build 72)

Niektóre pomiary wymagają, by pętla nie przeszkadzała: zakres EFC — jak daleko
DAC przestraja oscylator i gdzie w tym zakresie leży 10 MHz — częstotliwość przy
kilku wybranych kodach, odpowiedź detektora na skok oglądana na oscyloskopie.
Pętla walczy z każdym z nich: cokolwiek ustawi `SP`, jej kolejne kroki ściągają
częstotliwość z powrotem do 10 MHz. `TEST ON` wyłącza pętlę i oddaje Ci DAC;
`TEST OFF` zwraca go pętli.

Gdy tryb testowy jest włączony:

- **Żadna pętla nie steruje** — ani używany algorytm, ani model holdoveru, który
  wypisuje `Holdover model: steering stopped (test mode); …`, jeśli sterował
  w holdoverze; holdover, który zacznie się w trakcie testu, nie jest sterowany
  (`Holdover: DAC held where it is (model: test mode)`). DAC zostaje na swoim
  kodzie, dopóki nie przestawisz go poleceniem `SP`, `up1`/`up10` albo
  `dp1`/`dp10`, a każde przyjęte `SP <n>` odpowiada
  `[test mode - TEST OFF puts back the code the test began at]`.
- **Nic nie jest zapisywane w pamięci flash.** Polecenie, które by do niej
  pisało, jest odrzucane, zanim cokolwiek zmieni, komunikatem
  `…: not in test mode - it writes to the flash (TEST OFF first)`: `ES`, `EE`,
  `EL`, `CR`, `LRN R`, `SPAN CLR` oraz każde ustawienie, które zapisuje się
  samoczynnie, gdy dostaje wartość — `TZ`, `TO`, `LT`, `WU`, `SPL`, `SV`, `SVT`,
  `SVA`, `PO`, `AO`, `DV`, `AV`, `VS`, `BL`, `HM` z każdym argumentem poza
  `RESET`, `GI`, `GE`, `GC`, `CD`, `GNSS` oraz `KR`, `KQ`, `KT`, `KC` i `KF`
  algorytmu 13. Bez argumentu raportują jak zawsze. Odrzucane są też kalibracje
  `C`, `CT` i `LC`, bo odebrałyby Ci DAC:
  `…: not in test mode - a calibration moves the DAC itself (TEST OFF first)`.
  To, co żyje w RAM-ie do `ES` — wzmocnienia, `LA`, parametry pętli, ścieżka
  wyjściowa — można nadal zmieniać i zostaje po teście; w odpowiedzi pojawia się
  wtedy `run 'ES …' after TEST OFF to keep it`. Dane bieżące nie są zapisywane,
  kalibracja, która chce ruszyć sama (`CT` po przestawieniu zworki zakresu),
  czeka do końca testu, podobnie jak obsługa samego przestawienia zworki. Pod
  tym wszystkim sam flash ring odrzuca każdy zapis, dopóki test trwa.
- **Mówi o tym każdy wyświetlacz.** Pasek stanu TFT przybiera kolor magenta
  z napisem `TEST MODE  LOOP OFF`, a cyfry częstotliwości nigdy nie zmieniają
  koloru na zielony — nie ma pętli, nie ma synchronizacji; na OLED przy prawej
  krawędzi wiersza PWM miga `T`, na LCD `TST`; zegar LED pokazuje `tESt`; raport
  ma `TEST` w miejscu trendu, a etykieta stanu w tunerze pokazuje `TEST`, na
  czerwono. Tylko diody LED na płytce niczego o tym nie mówią.

`TEST OFF` przywraca kod, od którego test się zaczął, co do ostatniego z jego
24 bitów, a pętla przejmuje od niego sterowanie jak po holdoverze. Średnie
częstotliwości liczą się od nowa, a pierwszy krok pętli przychodzi, gdy średnia
100 s wypełni się przywróconym kodem; do tego czasu trend niczego nie pokazuje
(`___`, w tunerze `state: -`). W holdoverze, który trwa dalej, model holdoveru
decyduje od nowa, czy sterować, jak na początku holdoveru. Model nie uczy się
niczego w trakcie testu (`HM` wypisuje `learning off: test mode …`) ani przez
pół godziny po nim. Tryb testowy żyje w RAM-ie: restart go kończy, a płytka
startuje jak zawsze z zapisanego kodu. Nie da się go włączyć, gdy kalibracja
trwa albo czeka na start (`TEST: not during a calibration`), w trakcie
nagrzewania OCXO (`TEST: not during the OCXO warm-up`) ani w chwili, gdy zapis
zamówiony tuż przed nim jeszcze trwa
(`TEST: a save to the flash is under way - try again`). Nie ma limitu czasu —
trwa do `TEST OFF`. Samo `TEST` podaje, czy jest włączony, od ilu minut i gdzie
jest DAC.

Zakres EFC ręcznie, przy obu końcach DAC (wiersze, które wpisujesz, są oznaczone
`>`, a `...` zastępuje raporty pomiędzy nimi):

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

`F` po każdym `SP` zaczyna średnie od nowa, więc następne wartości `10s:`
i `100s:` (Część 6) dotyczą już tylko nowego kodu. Każda minuta poza 10 MHz
przesuwa 1PPS względem GPS, więc w algorytmach 10–13 spodziewaj się, że po
`TEST OFF` pętla znów uzbroi picDIV i dojdzie do synchronizacji, jak po każdym
skoku.

## Część 5 — Wyświetlacze: znaczenie każdego pola

Kilka wyświetlaczy może działać jednocześnie (I2C i SPI ze sobą nie kolidują).
Wszystkie pokazują ten sam stan, tylko z różną szczegółowością.

### 5.1 TFT (480x320 albo 320x240)

```
y=  0..23   pasek nagłówka: "GPSDO v1.10"   CPU 58%   LMT 14:32:45 Thu
y= 30..62   FREQUENCY — duże cyfry, kolor zależny od stanu
y= 70..151  siatka informacji, dwie kolumny
y=156..195  wiersz czujników
y=204..239  pasek stanu
```

`CPU 58%` na pasku nagłówka to całkowite obciążenie procesora, wyświetlane
zawsze (pomiar odbywa się w zadaniu uptime; `TL` w konsoli szeregowej podaje
dodatkowo podział na zadania). Pojawia się już od drugiej sekundy po starcie,
gdy 100-sekundowe okno uśredniania nie ma jeszcze wyniku.

**Kolor dużej liczby częstotliwości to ocena stanu jednym spojrzeniem:**

| Kolor | Znaczenie |
|---|---|
| **zielony** | synchronizacja (dla 10/11: trend `LOCK`; dla 12 także w trakcie `CORR`/`ZC` — pętla, która koryguje, to zdrowa pętla) |
| biały | dostrajanie — albo tryb testowy (4.10), gdy żadna pętla nie działa |
| pomarańczowy | holdover |
| czerwony | brak sygnału / brak fixa |

W trakcie procedur startowych liczbę zastępują pomarańczowe odliczania:
`Survey <s> ±<m>`, `OCXO warmup <s>`, `Tune <s>` (CT), `LTIC cal <s>` (LC),
`Calibrate <s>`.

**Siatka informacji:** lewa kolumna — czas UTC i dzień tygodnia, data, czas
pracy (liczony z impulsów 1PPS GPS, więc nie dryfuje), `Algo: n <trend>`, kod
`PWM:` i napięcie sterujące `Vct:`. Prawa kolumna — liczba satelitów `Sat:`
i `HDOP:` (albo `HDOP: TIME` po survey-in — to słowo jest *dobre*, oznacza tryb
czasu ze stałą pozycją), `Lat:`/`Lon:` (6 miejsc po przecinku), `Alt:` i `qErr:`
(odejmowana właśnie wartość piły), `INA:` napięcie i prąd zasilania. Wiersz
czujników: `BMP:` temperatura i ciśnienie, `AHT:` temperatura i wilgotność,
`Vph:`/`dph:` napięcie detektora i wyznaczona z niego faza w ns (`ovf` = rampa
poza dopuszczalnym pasmem), `Vcc:`/`Vdd:` napięcia zasilające.

**Pasek stanu (kolor tła).** Zielony oznacza jedno i tylko jedno: pętla
regulacji osiągnęła zbieżność — według tego samego kryterium, które decyduje
o kolorze cyfr częstotliwości powyżej, więc pasek i cyfry nie mogą sobie
przeczyć.

| pasek | kolor | znaczenie |
|---|---|---|
| `DISCIPLINED  FIX OK` | zielony | fix poprawny, pętla zsynchronizowana |
| `ACQUIRING  FIX OK` | pomarańczowy | fix poprawny, pętla pracuje, ale jeszcze nie osiągnęła synchronizacji; po resecie także przez pierwsze ok. 100 s, zanim ruszy jakakolwiek pętla |
| `OCXO WARMUP` | pomarańczowy | oscylator nie nadaje się jeszcze do oceny |
| `CALIBRATING` | pomarańczowy | `C`, `CT` albo `LC` celowo zmienia sygnał wyjściowy |
| `HOLDOVER (manual)` | pomarańczowy | zamrożone poleceniem `MH` |
| `HOLDOVER (fix lost)` | czerwony | fix zniknął i pętla sama się zamroziła |
| `HOLDOVER (1PPS lost)` | czerwony | fix jest, ale przez 10 s nie było 1PPS (build 68) |
| `HOLDOVER (integrity)` | czerwony | błąd integralności GNSS, jeden z wybranych poleceniem `GI` (build 72) |
| `HOLDOVER (GNSS restart)` | czerwony | odbiornik jest restartowany (`GR`) albo ustawiany od nowa po utracie ustawień; ` SURVEY` nie jest do tego dopisywane |
| `HOLDOVER (fix back)` | czerwony | wszystko wróciło: 10 s czystej referencji, zanim pętla znów ją przejmie |
| `WAITING FOR GPS FIX` | czerwony | nie ma względem czego dyscyplinować |
| `TEST MODE  LOOP OFF` | magenta | tryb testowy (`TEST`, build 72 — 4.10): pętla wyłączona, DAC w Twoich rękach; ma pierwszeństwo przed każdym innym stanem |

Automatyczny holdover podaje swoją przyczynę (build 74); do builda 73 pasek
pokazywał `HOLDOVER (fix lost)` przy każdej z nich, także podczas `GR`.

` SURVEY` jest dopisywane, gdy survey-in trwa dłużej, niż firmware na niego
czeka (`continuing anyway`, 3.1), aż do przejścia odbiornika w Time Mode;
wcześniej w wierszu częstotliwości widać zamiast tego `Survey …s +/-…m` (poniżej
metra: `+/-…mm`). Kolor zielony celowo pojawia się powoli, a znika szybko:
werdykt pętli dotyczy jednej sekundy i może się zmienić od pojedynczego
zliczenia wahań licznika, więc pasek wymaga pięciu kolejnych sekund
synchronizacji, zanim zmieni kolor na zielony, i dwóch sekund jej utraty, zanim
z niego zrezygnuje.

Po resecie pasek przez pewien czas pozostaje pomarańczowy, nawet gdy OCXO jest
nagrzany, a odbiornik już w Time Mode. Żadna pętla nie steruje, dopóki nie
będzie pierwszej 100-sekundowej średniej częstotliwości — DAC utrzymuje w tym
czasie kod odczytany przy starcie — a zielony kolor pojawia się pięć sekund po
osiągnięciu synchronizacji przez pętlę: przy algorytmie 13 ok. 1 min 45 s po
resecie.

### 5.2 OLED (128x64) — dwie strony, przełączane co 10 s

Strona A (GPS): czas lokalny, częstotliwość, Lat/Lon/Alt i liczba satelitów,
czas pracy, UTC i temperatura z AHT, PWM i trend (migające `H`/`A` przy prawej
krawędzi = holdover ręczny/automatyczny, `T` = tryb testowy). Strona B
(czujniki): wiersze BMP/AHT/INA, Sat i HDOP, UTC. W trakcie procedur wiersz
częstotliwości pokazuje zamiast tego `F SVIN <s>s <m>m`, `F WARMUP <s>s`,
`F CAL <s>s`.

### 5.3 LCD 20x4

Wiersz 0: częstotliwość; wiersz 1: UTC i czas pracy w dniach; wiersz 2 zmienia
się co 10 s (współrzędne / satelity i HDOP / AHT / INA / BMP); wiersz 3: PWM,
Vctl i trend z migającym znacznikiem holdoveru (`TST` w trybie testowym).

### 5.4 Cyfry zegara LED (TM1637 / HT16K33)

Czas lokalny HH:MM (dwukropki migają co sekundę); sześciocyfrowy TM1637 pokazuje
HH.MM.SS, a zamiast dwukropka migają kropki dziesiętne po godzinach i po
minutach (moduł autora ma kropki, a nie ma dwukropka). Same kreski = start albo
brak danych; `oooo` = brak fixa; `tESt` = tryb testowy (4.10). Gdy trwa jakaś
procedura, zegar pokazuje jej nazwę i animację na czwartej cyfrze (build 73):
`OuP` = nagrzewanie OCXO, `Sur` = survey-in, `CAL` = `C`, `Ctu` = `CT`, `LC` =
`LC`. Sześciocyfrowy TM1637 zostawia dwie ostatnie cyfry puste.

Od buildu 67 ta animacja prawie nic nie kosztuje: zadanie wyświetlacza budzi się
ok. siedem razy na sekundę, by ją przesunąć, i przy tych wybudzeniach odświeża
tylko cyfry LED; TFT, OLED i LCD są odświeżane raz na impuls PPS, tak jak
zawsze. Wcześniej każde wybudzenie przerysowywało wszystko i wskaźnik `CPU`
podwajał się na czas nagrzewania i survey-in (55–56 % wobec 27 % na płytce
autora).

Jasność ustawia się przy kompilacji, osobno dla każdego typu wyświetlacza,
w `gpsdo_config.h`: `TM1637_BRIGHTNESS` (0-7) i `HT16K33_BRIGHTNESS` (0-15).
Żadna z nich nie ma polecenia w konsoli — ustawia się je raz, odpowiednio do
zamontowanego modułu i oświetlenia, w jakim pracuje.

### 5.5 Diody LED na płytce

| LED | Znaczenie |
|---|---|
| **Żółta (PB8)** | NIE ŚWIECI = brak fixa GPS *i* brak holdoveru · świeci ciągle = fix OK · wolne miganie (1 s) = ręczny holdover, z fixem albo bez · szybkie miganie (200 ms) = utrata fixa albo 1PPS, automatyczny holdover |
| **Niebieska (PC13)** | sygnalizacja pracy (heartbeat): miga raz na sekundę, dopóki działa firmware (10.1) · **szybkie** miganie = błąd firmware'u albo nieudane sprawdzenie pamięci flash przy starcie (2.6), przyczyna w konsoli szeregowej · bez migania = płytka nie pracuje |

---

## Część 6 — Telemetria przez port szeregowy (raport sześciowierszowy)

Raz na sekundę (raz na impuls PPS) firmware wypisuje blok stanu w takiej postaci
(tryb czytelny dla człowieka, `RH`):

```
Up: 000d 02:15:33  UTC: 22/8/2026 14:32:45
Lat: 51.477928 Lon: -0.001531 Alt: 46.5m Sat:10 HDOP:TIME
Freq: 10000000.0000 Hz  10s:0.0  100s:0.02  1ks:0.000  10ks:0.0000
PWM:44653  Vctl:1.970V hit
Learn: algo=11 (LTIC-Lars) gain=auto scale=46 phase=12.3ns LOCK qErr=-8.2ns
BMP:23.4C 1013.2hPa  AHT:22.1C 45.3%rH  INA:12.05V 250mA  Vphase:3.077V dph:1390.5ns  CPU:31%

```

(Pozycja w przykładzie to Królewskie Obserwatorium w Greenwich — z definicji
leżące na długości zerowej i celowo wybrane jako miejsce publiczne. Twoje
urządzenie wypisze oczywiście własne współrzędne; jeśli udostępniasz logi,
pamiętaj o opcji **Redact position** w tunerze.)

Wiersz po wierszu:

| Wiersz | Pola |
|---|---|
| 1 | czas pracy (liczony z impulsów PPS, wiarygodny od v1.06) + data i czas UTC z GPS |
| 2 | pozycja (6 miejsc po przecinku), wysokość (wysokość z GPS **plus Twoja poprawka `AO`**), liczba satelitów, HDOP — albo słowo `TIME`, gdy odbiornik czasowy pracuje w trybie stałej pozycji; bez fixa → `GPS: no position fix yet` |
| 3 | surowa zmierzona częstotliwość (albo `---` przed pierwszym pomiarem) i uśrednione okna błędu 10 s / 100 s / 1 ks / 10 ks — każde pojawia się dopiero wtedy, gdy jego bufor się zapełni |
| 4 | 16-bitowy kod PWM, zmierzone napięcie sterujące, słowo trendu (`hit`, `ACQ`, `DPLL`, `LOCK`, `PLL`, `CORR`, `ZC`, `NOPH`, `NoCT`, `ARM`, `NoPL`, …) — w holdoverze trend zastępuje `[HOLDOVER]`; `RAILS` zastępuje go, gdy pętla przechodzi od jednego końca zakresu DAC do drugiego, nie osiągając po drodze synchronizacji (build 65 — zob. Część 10); w trybie testowym zastępuje go `TEST`, także w holdoverze (build 72 — 4.10) |
| 5 | wiersz Learn zależny od algorytmu (zob. niżej) + `qErr`, gdy włączone jest `SAW 1`: od buildu 79 qErr odbiornika dla impulsu, z którego odczytu powstało `dph` tej sekundy — ten, który od niego odjęto — i `(wait)`, póki go nie ma. Do buildu 78 był to najnowszy qErr odbiornika, często już dla następnego impulsu |
| 6 | temperatura i ciśnienie z BMP280 (**surowe + Twoja poprawka `PO`**), temperatura i wilgotność z AHT, napięcie i prąd z INA, napięcie detektora LTIC `Vphase`, wyznaczona z niego faza `dph` w ns (z odjętą piłą, tak jak w samej pętli) oraz `CPU:` — część ostatniej sekundy, w której procesor nie był bezczynny. Gdy przy starcie wykryto LM75 (build 68), dalej następuje `LM75:` — temperatura w °C z trzema miejscami po przecinku, a `LM75:---`, gdy czujnik przestanie odpowiadać. Przy `TL 1` następuje jeszcze pole `TL:` z podziałem obciążenia na zadania. |

Wiersz Learn dla poszczególnych rodzin algorytmów:

- algorytm 11: `gain=auto|<wart> scale=<n> phase=<ns> LOCK|acq`
- algorytm 12: `ph=<ns> level=<n> corr=<n> arm=<n> sig=<ns> zc=<n> secs=<n>` —
  skumulowana faza, ostatni działający poziom, liczba korekt, liczba uzbrojeń,
  bieżąca estymata szumu, liczba przejść przez zero, sekundy od startu
- algorytm 13: `ph=<ns> f=<ps/s> sig=<ns> R=<ns> rej=<n> arm=<n>`,
  a w holdoverze `HOLD=<s>`, w czasie zakłócenia `KF` (build 69) — własne
  estymaty filtru, a nie odczyt z tej sekundy
- algorytm 10: `state=ACQ|DPLL|LOCK`
- algorytmy 3–9: wyuczony dryf / nachylenie / tłumienie; algorytm 9 dodaje
  wyuczony współczynnik temperaturowy

**Wiersz przed raportem (build 79).** Raport wychodzi tylko za sekundę, w której
TIM2 zliczył 10 000 000 z dokładnością do 500: sekunda bez swojego impulsu albo
bez 10 MHz na wejściu licznika nie jest liczona. Ciąg takich sekund nie
zostawiał w logu niczego poza brakiem raportów; teraz pierwszy raport po nim
poprzedza wiersz:

```
PPS: 1 interval not counted since the last report - TIM2 60000004 counts in 6001 ms (expected 10000000 +-500 in about 1000 ms)
```

Podaje, ile odcinków pominięto, ile zliczył w nich TIM2 i ile trwały według
zegara MCU — zakres, gdy było ich kilka. Jeden długi odcinek z ok. 10 000 000
zliczeń na każdą jego sekundę: brakowało impulsów z odbiornika — antena,
odbiornik, połączenie 1PPS do PB10. Odcinki po ok. 1000 ms z liczbą zliczeń
daleką od 10 000 000: 10 MHz na wejściu licznika zniknęło albo było zakłócone
— oscylator, jego zasilanie, połączenie do PA15. Tylko w `RH`: `RD` czytają
programy, więc zachowuje swoje kolumny.

**Tryb z tabulatorami (`RD`)** wypisuje jeden wiersz na sekundę z tymi samymi
danymi w kolumnach (czas pracy, okna częstotliwości, liczba satelitów, HDOP,
PWM, napięcia, wszystkie czujniki, surowy odczyt TIC) — to format do zapisu
w arkuszu kalkulacyjnym. Kolumna średniej częstotliwości **pozostaje pusta,
dopóki jej okno się nie zapełni** — odpowiednio przez pierwsze 10, 100, 1000,
10 000 i 20 000 sekund — dzięki czemu wykres pokazuje brak danych, a nie
oscylator o częstotliwości zero herców. Liczba pól nigdy się nie zmienia, więc
separatory pozostają na miejscu, a parser liczący kolumny działa bez zmian.
Czwarta kolumna to narastająca suma cykli 10 MHz z licznika. Przed buildem 79
była drukowana źle, gdy tylko przekroczyła 2^32, czyli ok. siedmiu minut po
starcie, i skakała o 5 705 032 704 co 429,5 s; w starszym logu prawdziwa
wartość to ⌊x / 10^10⌋ · 2^32 + (x mod 10^10).
`RP`/`RR` wstrzymują/wznawiają raport. Raport nie blokuje: jeśli komputer
otworzy port, ale nie odbiera danych, firmware pomija końcówki raportów, zamiast
zamrażać wyświetlacze (poprawione w v1.06 — pełna kolejka CDC potrafiła kiedyś
trwale zablokować zadanie wyświetlacza).

---

## Część 7 — Wykaz poleceń (wszystkich)

Port szeregowy, 115200 bodów, wielkość liter bez znaczenia, polecenie zatwierdza
się klawiszem Enter. Polecenia z argumentem `[val]` **wywołane bez argumentu
pokazują bieżącą wartość**. Istnieją dwa sposoby zapisu — firmware zawsze podaje
w odpowiedzi, z którym właśnie masz do czynienia:

- **Ustawienia opisujące płytkę i Twoje preferencje zapisują się samoczynnie**
  i wypisują `[auto-saved: …]`: `TZ`, `TO`, `LT`, `WU`, `SPL`, `SV`, `SVT`,
  `SVA`, `PO`, `AO`, `DV`, `AV`, `VS`, `BL`, `HM`, ustawienia GNSS `GI`, `GE`,
  `GC`, `CD` i `GNSS` oraz `KR`, `KQ`, `KT`, `KC` i `KF` algorytmu 13 (te
  wypisują `saved`) — a ponadto `CT` (samoczynnie zapisuje wyznaczoną grupę PID)
  i `LC` (zapisuje się samoczynnie po wyniku PASS).
- **Ustawienia pętli i ścieżka wyjściowa pozostają w RAM, dopóki ich nie
  zapiszesz** — wzmocnienia, parametry LTIC/Lars/algorytmu 12, `LA`, `SP`
  i `DAC PWM|DITH|EXT`. Odpowiedź podaje dokładną grupę, której zapis utrwali
  zmianę (`[not saved — run 'ES …']`).
- **W trybie testowym** (`TEST ON`, 4.10) nic nie jest zapisywane: ustawienie
  zapisujące się samoczynnie jest odrzucane, zanim cokolwiek zmieni, komunikatem
  `…: not in test mode - it writes to the flash (TEST OFF first)`, a podpowiedź
  przy ustawieniach w RAM-ie brzmi `… after TEST OFF to keep it`.

Ściąga w Aneksie E podaje każde polecenie w jednym wierszu, razem z każdym
komunikatem, który płytka wypisuje sama, i z tym, co pokazują diody LED.

### Wersja, pomoc, stan
| Polecenie | Co robi |
|---|---|
| `V` | wersja, autorzy, podziękowania — oraz **suma kontrolna CRC-32 obrazu pamięci flash**, obliczana przy starcie z zawartości samej pamięci. W odróżnieniu od znacznika czasu kompilacji nie może być nieaktualna: Arduino używa ponownie plików obiektowych, więc szkic, którego nie zmieniałeś, zachowuje starszą datę. Gdy log nie zgadza się z tym, co pamiętasz, ufaj CRC. |
| `H` / `?` | lista poleceń · `H TZ` = szczegóły dotyczące stref czasowych |
| `SW` | najwyższe zapełnienie stosów (watermarks), wolna sterta, czas pracy i jego źródło, odchyłka zegara MCU względem GPS w ppm — oraz **obciążenie procesora przez poszczególne zadania**, od największego, uśrednione w rzeczywistym oknie 100 s złożonym z jednosekundowych przedziałów. Mierzone licznikiem cykli rdzenia Cortex-M4 przy każdym przełączeniu kontekstu, więc dokładne, a nie próbkowane. Czas obsługi przerwań jest doliczany zadaniu, które zostało przerwane, więc czytaj to jako „tu był procesor”, a nie „tyle zużyło to zadanie”. |
| `TL 0\|1` | te same wartości dla poszczególnych zadań w wierszu telemetrii, jako pole `TL:`. Po każdym starcie wyłączone i nigdy nie zapisywane — to diagnostyka na stanowisku, a nie ustawienie. |
| (brak) | `RP` / `RR` wstrzymują i wznawiają telemetrię — przełącznik jednym klawiszem TAB/ESC był wypróbowany i usunięty: prawdziwe terminale i tuner wysyłają wiersze zakończone CR/LF i nigdy samego znaku TAB ani ESC, więc z narzędzi, których ludzie faktycznie używają, nie dało się go wywołać. |

### Wyjście (DAC)
| Polecenie | Zakres | Co robi |
|---|---|---|
| `SP [n]` | 1..65535 (bez argumentu = 32767, środek zakresu ≈1,65 V) | bezpośrednio ustawia DAC sterujący — ręczne sterowanie podczas eksperymentów |
| `up1`/`up10`/`dp1`/`dp10` | — | zmienia PWM o ±1/±10 (odrzucane w trakcie kalibracji) |
| `DAC` | `PWM`/`DITH`/`EXT` | bez argumentu: raport — ścieżka wyjściowa, kody 24- i 16-bitowe, Vctl **zadane i zmierzone**, wartość jednego kroku w µHz (wymaga CT), a na płytce ze zworką zakresu — do którego położenia należy obiekt. Z argumentem: wybiera aktywną ścieżkę wyjściową — **nie** zapisuje się samoczynnie: utrwala ją `ES ALGO`, jak mówi odpowiedź, a także samoczynnie zapisujące się `DV`, `AV` lub `VS`, które zapisują tę samą grupę. Sygnał przełącza zworka na płytce; to polecenie informuje firmware, którą ścieżką steruje. Gdy nie jest ustawione, domyślnie `DITH`. |
| `DV [v]` | 2,50..5,50 V | napięcie odpowiadające pełnemu kodowi, dla wartości „zadanej” w raporcie — **zapisuje się samoczynnie**. `3.30` (domyślnie) to model PWM; na płytce z AD5680, której odniesieniem jest ADR4540, ustaw `4.096`. Zachowywane są trzy miejsca po przecinku. |
| `AV [x]` | 1,00..10,00 | stopień podziału dzielnika przed wejściem ADC, dla wartości „zmierzonej” i każdego wyświetlenia Vctl — **zapisuje się samoczynnie**. `1.00` (domyślnie) = połączenie bezpośrednie. |
| `VS [VCC\|VREF]` | — | do czego zworką jest podłączony dzielnik na PA0 — **zapisuje się samoczynnie**. `VCC` (domyślnie) to szyna 5 V, jak na wszystkich płytkach przed V3. `VREF` to źródło napięcia odniesienia, a raport `DAC` sprawdza wtedy odczyt względem `DV` i zgłasza różnicę powyżej 5 %. |
| `SPAN [CLR FULL\|REDUCED]` | — | zworka zakresu EFC na PB14 (`GPSDO_SPAN_SENSE`): bez argumentu = położenie zworki i kalibracja `CT` (K i punkt zerowy) przypisana do każdego położenia. `CLR` usuwa kalibrację jednego położenia — wykonaną w niewłaściwym położeniu. Raport `DAC` wypisuje te same wiersze. |

**Trzy ścieżki, jeden węzeł.** Wszystkie trzy ścieżki wyjściowe można
skompilować razem; polecenie `DAC` wybiera, do której firmware zapisuje,
a zworka na płytce decyduje, który sygnał trafia do filtru EFC (nie ma
programowego multipleksera — dwa sterowniki na jednym węźle byłyby błędem
sprzętowym). Przy starcie inicjowana jest każda wkompilowana ścieżka, aby
przełączenie nie powodowało szpilek, ale krok sterujący zapisuje **tylko wybraną
ścieżkę**: niewybrany AD5680 utrzymuje ostatni kod, a gdy aktywna jest ścieżka
`EXT`, pin PWM jest utrzymywany w stanie niskim (od buildu 69; wcześniej nadal
odtwarzał swój ostatni kod, czyli podawał nośną na filtr PWM). `PWM` to zwykły
16-bitowy PWM na PB9 (w buildzie z mechanizmem ditheringu: ten mechanizm
z rozdzielczością całych LSB — to samo napięcie, bez rekonfiguracji). `DITH` to
13-bitowa nośna + 1-bitowy dithering sigma-delta na PB9/TIM4 CH4, dające
efektywnie 24 bity w średniej czasowej (nośna ≈11,7 kHz przy zegarze timerów
BlackPilla 96 MHz — `DAC` podaje wartość dla danej płytki — z DMA). `EXT` to
AD5680 sterowany programowym SPI (bit-banging) na PB4/PB0/PB2, zapisywany mniej
więcej raz na sekundę (~20 µs z zablokowanymi przerwaniami).

Wewnętrznie wartość sterująca to **jeden kod 24-bitowy**; wartość 16-bitowa na
wyświetlaczu, w pierścieniu ustawień i w logach to ta sama liczba po
zaokrągleniu — widok, a nie druga zmienna. Drobne korekty kumulują się
w młodszym bajcie (kod 24-bitowy, który nie jest wielokrotnością 256, dowodzi,
że steruje ścieżka precyzyjna; raport `DAC` to zaznacza). Na ścieżce `EXT`
wartość zadana jest odwzorowywana na **18-bitową** część przez skalowanie, a nie
obcinanie: `code18 = code24 × 262143 / 16777215`. Ramka SPI układu AD5680 ma 24
bity — `[0000][D17..D0][00]` — z czego 18 znaczących, więc „24-bitowe napięcie
sterujące” w dokumentacji oznacza wartość zadaną, którą przenosi pętla (i którą
`DITH` rzeczywiście realizuje jako średnią czasową); sam układ ma rozdzielczość
18 bitów. Skalowanie sprawia, że pełna skala 16-bitowa trafia dokładnie w pełną
skalę układu, dlatego K i wszystkie współczynniki zmierzone na jednej ścieżce
przenoszą się na drugą bez zmian. Przy 4,096 V (ADR4540) jeden LSB przetwornika
to 15,6 µV; na ścieżce `EXT` napięcie odniesienia *jest* napięciem sterującym,
więc jego wolnozmienny dryf przekłada się 1:1 na częstotliwość.

Porównanie wartości zadanej ze zmierzoną w raporcie jest miarodajne tylko wtedy,
gdy obie skale odpowiadają płytce: `DV` określa, co oznacza pełny kod na wyjściu
(3,30 V = model PWM, domyślnie), a `AV` — stopień podziału dzielnika przed
wejściem ADC (1,00 = połączenie bezpośrednie). Przy zewnętrznym przetworniku DAC
4,096 V z dzielnikiem w punkcie pomiarowym ustawienie obu zamienia to
sprawdzenie z założenia dotyczącego płytki z PWM w stwierdzenie o tej konkretnej
płytce — bez nich raport będzie zgłaszał MISMATCH przy każdym odczycie. Oba
zapisują się samoczynnie.

**Dwa zakresy, dwie kalibracje (`GPSDO_SPAN_SENSE`, PB14).** Płytka z układem
przesuwania poziomu napięcia EFC może przestrajać oscylator w pełnym zakresie
napięcia sterującego albo w zawężonym, a są to dwa różne obiekty — na prototypie
V3 w położeniu zawężonym K jest ok. 3,5 raza mniejsze (3,3–3,6×, oba zmierzone
względem tego samego wzorca). Podłącz drugi biegun zworki zakresu do **PB14**
(zworka założona = PB14 zwarte do masy = REDUCED; zdjęta albo niepodłączona =
FULL), a firmware będzie przechowywał osobną kalibrację `CT` dla każdego
położenia:

- gdy zworka zostanie przestawiona (po eliminacji drgań styków, ok. pół sekundy;
  w trybie testowym, 4.10, dopiero po `TEST OFF`), współczynniki pętli są
  wyznaczane od nowa z K dla danego położenia, a kod sterujący jest przeliczany
  tak, aby napięcie na wejściu EFC się nie zmieniło — częstotliwość przed
  przestawieniem jest taka sama jak po nim. Przeliczenie wymaga jednej pary
  kodów, o których wiadomo, że dają to samo napięcie w obu położeniach; firmware
  wyznacza ją sam — kod, przy którym pętla była zsynchronizowana przed
  przestawieniem, w parze z kodem, przy którym zsynchronizuje się potem, albo
  z kodem 10 MHz wyznaczonym w tym położeniu przez `CT`. Liczy się tylko kod,
  który rzeczywiście jest punktem zerowym: nie kod utrzymywany w holdoverze, nie
  kod ustawiony ręcznie (`SP`, `up`/`dp`), dopóki pętla nie straci
  synchronizacji i jej ponownie nie osiągnie, i nie kod odległy od miejsca,
  w którym `CT` znalazło 10 MHz w tym położeniu — musi leżeć w granicach 5e-8 od
  punktu zerowego tego położenia i nie bliżej punktu zerowego drugiego
  (w granicach 5e-9 od własnego punktu zerowego liczy się zawsze). Ostatni test
  wychwytuje pętlę zsynchronizowaną na niewłaściwym obiekcie, a do tego prowadzi
  stanowisko łączone przewodami, gdy układ przesuwania poziomu zostanie włączony
  do toru albo z niego wyłączony, zanim PB14 za tym nadąży. Każda odmowa jest
  wypisywana. Dopóki nie ma pary, przestawienie zachowuje kod, a pętla ponownie
  dochodzi do synchronizacji;
- położenie, które nigdy nie było kalibrowane, pracuje na współczynnikach
  drugiego położenia — tak jak zawsze pracowała płytka z jedną kalibracją —
  a `CT` uruchamia się samo, gdy tylko pojawi się fix GPS (nigdy w holdoverze
  ani w trybie testowym), z maksymalnie trzema dodatkowymi próbami 10, 20
  i 40 minut po niepowodzeniu;
- zworka przestawiona przy wyłączonym zasilaniu jest obsługiwana przy starcie,
  zanim ruszy pętla. Od buildu 65 zapisany kod jest przeliczany z zakresu,
  w którym według slotu pamięci danych bieżących (live store) został zapisany,
  a nie z zakresu podanego w rekordzie ustawień — to dwa osobne zapisy, a zanik
  zasilania między nimi po przestawieniu zworki albo rekord, którego zapis się
  nie powiódł, mogły uruchomić oscylator z odchyłką ponad 1e-7.

`SPAN` pokazuje stan, a raport `DAC` wypisuje go pod wierszem obiektu. Płytka
skalibrowana przed podłączeniem PB14 ma swoją jedyną kalibrację przypisaną do
położenia, które pin odczytał przy pierwszym starcie z wykrywaniem zworki —
FULL, jeśli przewodu jeszcze nie było. Jeśli ta kalibracja w rzeczywistości
została wykonana w położeniu REDUCED, pierwsze `CT` w drugim położeniu zmierzy
ten sam obiekt, zgłosi to i usunie błędną kalibrację; `SPAN CLR` robi to samo
ręcznie. Ręczne wzmocnienia w LSB (`LG`, `MG`, `LTK`) nie są przeskalowywane —
przy przestawieniu firmware ostrzega o każdym, które jest ustawione.

`SPAN` wypisuje też **punkt zerowy** każdego położenia — kod, przy którym `CT`
znalazło 10 MHz, aktualizowany przez pary zmierzone od tamtej pory — i właśnie
z nim porównuje opisany wyżej test. Punkty zerowe pochodzą wyłącznie z `CT`,
więc płytka skalibrowana przed buildem 58 nie ma żadnego: wykonaj `CT` raz
w każdym położeniu i test zacznie działać. `SPAN CLR` usuwa K i punkt zerowy
danego położenia oraz parę kodów.

### Kalibracja
| Polecenie | Czas | Co robi |
|---|---|---|
| `C` | ~2 min | starsze dwupunktowe centrowanie PWM |
| `CT` | ~3 min (+8 przy małym K) | **czułość przestrajania oscylatora K + automatyczne strojenie PID 3–9 i LTIC; samoczynnie zapisuje PID** — wykonaj je jako pierwsze. Przy obiekcie o małym wzmocnieniu (małe Hz/LSB — zawężony zakres EFC, zewnętrzny DAC) drugi przebieg mierzy ponownie wokół dopasowanego kodu 10 MHz: wychylenie 0,8 Hz niezależnie od zakresu, każdy punkt jako średnia ze 100 s, więc K jest wyznaczane z dokładnością ok. 1 % |
| `LC` | ~5 min | **kalibracja detektora fazy (ns/V, przesunięcie zera, zakres); samoczynnie zapisuje się po wyniku PASS** — wykonaj ją jako drugą |
| `ACG g [cap]` | — | centrowanie w stanie ACQ: wzmocnienie 50..20000 LSB/V, maks. krok 5..1000 LSB |
| `AP` | — | ręczne uzbrojenie dzielnika picDIV |

### Tryb pracy i raporty
| Polecenie | Co robi |
|---|---|
| `RH` / `RD` | raport czytelny dla człowieka / z tabulatorami |
| `RP` / `RR` | wstrzymanie / wznowienie raportu 1 Hz |
| `TL 0\|1` | obciążenie procesora przez poszczególne zadania w wierszu telemetrii (`SW` pokazuje je jednorazowo; nagłówek TFT zawsze pokazuje całkowite CPU%) |
| `MH` / `MD` | holdover (PWM zamrożony, oscylator pracuje swobodnie — albo, w algorytmach 10–13, sterowany przez model holdoveru, gdy na to zasłużył: 4.7) / dyscyplinowanie |
| `TEST [ON\|OFF]` | tryb testowy (build 72, 4.10): pętla wyłączona, DAC w Twoich rękach (`SP`, `up`/`dp`), nic nie jest zapisywane w pamięci flash — każde polecenie, które by zapisywało, jest odrzucane do `TEST OFF`, które przywraca kod. Bez argumentu: czy jest włączony i od ilu minut. Tylko w RAM-ie |
| `F` | opróżnia bufory pierścieniowe uśredniania częstotliwości |
| `T [0\|1\|baud]` | przezroczysty tunel GPS przez USB dla u-center: `T`, `T 1` albo `T <baud>` (4800..921600) go otwierają, `T 0` zamyka — przez Bluetooth albo wpisane w tunel po sekundzie ciszy (build 75; do builda 74 zamykał się po 300 s) |

### Wybór algorytmu i klasyczne PID (zob. Część 4)
| Polecenie | Zakres | Co robi |
|---|---|---|
| `LA [n]` | 0..13 | wybiera / pokazuje algorytm pętli |
| `LP [n]` | algorytm 0..9 | wypisuje parametry PID |
| `KP/KI/KD n val` | algorytmy 3..7, 0..100000 | ustawia wzmocnienia |
| `IL n val` | algorytmy 3..9, 100..100000 | ustawia ograniczenie integratora |
| `BC` / `BS` | 0,0001..1,0 Hz | punkt przejścia / skala mieszania algorytmu 8 |
| `NS` | 1..10000 LSB | maksymalny krok algorytmu 9 |

`ES PID` utrwala wzmocnienia, ogranicznik, `BC`, `BS` i `NS`, a każde z tych
poleceń mówi o tym przy ustawieniu: `[not saved — run 'ES PID' to keep it]`
(`KP`, `KI`, `KD` i `IL` od buildu 73). `LA` utrwala `ES ALGO`.

### LTIC (algorytm 10) — zapis przez `ES LTIC`, lista przez `LL`
| Polecenie | Zakres / domyślnie | Znaczenie |
|---|---|---|
| `LNV` | 0..1e6 | nachylenie charakterystyki detektora, ns na wolt (mierzy je LC) |
| `LZO` | 0..3,3 V | przesunięcie zera detektora w woltach |
| `LRN` | 2..1e9 ns albo `0`/`1`/`R` | zakres detektora w ns (mierzy go `LC`; dopuszczalne są ułamki i wykładniki — `LRN 2500.7`, `LRN 1e3`). To samo polecenie steruje też samouczeniem — kompensacją dryfu w przód i tłumieniem w algorytmach 3–10: dokładnie `LRN 0` je zamraża (to, czego się nauczyło, nadal jest stosowane), `LRN 1` je wznawia (domyślnie włączone), `LRN R` przywraca dryf i tłumienie do wartości teoretycznych i od razu to zapisuje, samo `LRN` pokazuje stan. Wszystko inne jest odrzucane. `LRN 0`/`LRN 1` zapisuje `ES FLAGS` |
| `LAT` | 0,001..1e9 ns (100) | próg fazy dla stanu ACQ |
| `LDT` | 1e-13..1,0 (5e-10) | próg dryfu dla przejścia DPLL→LOCK |
| `LIV` | 1..600 s (300) | odstęp między korektami w stanie LOCK |
| `AQP/AQI/AQD/AQL`, `DPP/DPI/DPD/DPL`, `LKP/LKI/LKD/LKL` | 0..100000 | PID poszczególnych stopni |
| `LPOL` | −1 / 0 / +1 | polaryzacja PWM→faza (0 = nieustawiona: pętla wstrzymuje regulację i to zgłasza; `LC` ją mierzy) |
| `LCV` | 0..3,3 V | docelowe napięcie centrowania w stanie ACQ |
| `LRM` | 0 / 1 (1), nie jest zapisywane | sposób odczytu serii z detektora: 1 = prosta przez 64 próbki, odczytana w chwili zbocza; 0 = mediana z 16, jak do buildu 60 |
| `LB` | — | liczniki od startu (zbocze uchwycone, prosta odrzucona i dlaczego, odczyt zachowany, pominięta trzecia część i przesunięta typowa krzywizna — build 71), potem ostatnia seria: pobrana w chwili zbocza czy później, dlaczego jej prosta została odrzucona, czas i kod każdej próbki, prosta, jej rozrzut, krzywizna serii i krzywizna typowa dla płytki, jak bardzo jej trzecie części odbiegają od siebie, szybkość spadku |
| `FA`/`FAD`/`FAL` | 10 / 100 / 1000 s | okno uśredniania dla członu tłumiącego (oba / DPLL / LOCK) |

### LTIC-Lars (algorytm 11) — zapis przez `ES LTIC`
`LG` (0..10000, 0=auto), `LD` (domyślnie 3), `LTC` (1..600 s, domyślnie 60),
`LFD` (1..100, domyślnie 2), `LTO` (0..3,300 V, domyślnie 2,111 V), `LPL`
(1..10000 ns, domyślnie 100), `LPF` (1..100, domyślnie 5), `LTK` (±32000,
0=wył.), `LTR` (0..3,300 V) — znaczenie w Części 4.4.

### Algorytm 12 (akumulator wielopoziomowy) — zapis przez `ES ALGO`, lista przez `ML`
`MG` (0..10000 LSB/ns, 0=auto z CT), `MR` (0..10, domyślnie 7), `MM` (0..1,
domyślnie 1 = tryb spokojny), `MF` (0..3, źródło limitów, domyślnie 0), `MFT`
(0=3600 s albo 2048..65535 s), `MLP <poziom> <ns>` (poziom 0..10) — znaczenie
w Części 4.5.

### Algorytm 13 (Kalman) — zapis w chwili wpisania, bez `ES`
`KR` (0..1000 ns, 0 = pomiar), `KQ` (0..1, 0 = adaptacja), `KT` (10..10000 s,
domyślnie 100), `KC` (10..10000 s, 0 = auto = KT/3; obowiązuje od pierwszego
ustalenia się pętli), `KF` (10..250 s, 0 = wyłączone, domyślnie 16: horyzont na
czas trwania zakłócenia), `KL` (wypisuje stan filtru) — znaczenie w Części 4.6.

### Model holdoveru i odbiornik (build 72) — zapis samoczynny (`ES HM`, `ES GNSS`)
| Polecenie | Zakres | Co robi |
|---|---|---|
| `HM` | — | model holdoveru: stan, dopasowanie, wirtualne holdovery, trwający holdover (4.7, przykłady w 4.9) |
| `HM 0\|1\|2` | — | sterowanie wyłączone / automatyczne (domyślnie: gdy jego wirtualne holdovery wypadną lepiej niż zamrożony DAC) / włączone (gdy tylko model nauczy się 24 h) |
| `HM X BMP\|AHT\|INA\|LM75\|OFF` | — | drugie wejście (ciśnienie zawsze z BMP280) — rozpoczyna naukę od nowa |
| `HM P 0\|1` / `HM A 0\|1` | — | człon ciśnienia / starzenia — rozpoczyna naukę od nowa |
| `HM TAU <min>` | 10..720 | opóźnienie wejść (120) — rozpoczyna naukę od nowa |
| `HM MEM <h>` | 12..240 | pamięć modelu (48) — rozpoczyna naukę od nowa |
| `HM RESET` | — | rozpoczyna naukę od nowa |
| `GI` | — | integralność GNSS: antena, zagłuszanie, spoofing; maski, opóźnienia, systemy i sygnały (4.8, przykłady w 4.9) |
| `GI 0\|ALL\|ANT JAM SPOOF` | — | które usterki uruchamiają holdover (0 = tylko informowanie, domyślnie) |
| `GE <st>\|OFF` | 0..60 | maska elewacji (`OFF` = wartość własna odbiornika) |
| `GC <dBHz>\|OFF` | 1..50 | minimalny C/N0 satelity (`OFF` = wartość własna odbiornika) |
| `CD <ns> [<user ns>]\|OFF` | ±20000 / ±1000000 | opóźnienie kabla antenowego i opóźnienie użytkownika — przesuwa PPS (4.9: 1PPS na UTC) |
| `GNSS <lista>\|OFF` | GPS GAL GLO BDS QZSS SBAS | konstelacje (GPS jest zawsze zachowywany; niedostępne w LEA-6T) |
| `GSIG <lista>\|OFF` | `L1` `L1L2` `L1L5` albo sygnały: GPS L2C L5, GAL E5A E5B, GLO L2, BDS B2 B2A, QZSS L1S L2C L5 | sygnały F9 (build 75): zawsze sygnał L1 każdego systemu i to, co podano obok niego; zapisywane są tylko sygnały, które odbiornik ma (`OFF` = własne odbiornika; niedostępne w LEA-6T i M8T) |
| `GR [HOT\|WARM\|COLD]` | — | restartuje odbiornik i konfiguruje go od nowa: jak przy starcie, potem `GE GC CD GNSS GSIG`, potem nowy survey-in — nie na odbiorniku, który zachował Time Mode, chyba że zmieniły się `SVT` / `SVA`; w tym czasie pętla jest w holdoverze (4.8). Robione samoczynnie, bez resetu, gdy odbiornik stracił ustawienia |

### GPS, czas, czujniki
| Polecenie | Zakres | Co robi |
|---|---|---|
| `SV 0\|1` | — | survey-in / Time Mode wył./wł. (obowiązuje od następnego survey-in: `GR` albo startu) — **zapisuje się samoczynnie** |
| `SVT <s>\|DEF` | 10..86400 s | minimalny czas survey-in (`DEF` = `GPSDO_SVIN_MIN_SECS` z kompilacji), od następnego survey-in (4.8) — **zapisuje się samoczynnie** (`ES GNSS`) |
| `SVA <m>\|DEF` | 0.01..100 m | próg dokładności survey-in (`DEF` = `GPSDO_SVIN_ACC_LIMIT` z kompilacji); survey-in kończy się, gdy spełnione są oba — **zapisuje się samoczynnie** (`ES GNSS`) |
| `TZ <miasto\|reguła>` | np. `TZ Adelaide` | strefa czasowa z czasem letnim (`H TZ` — szczegóły) — **zapisuje się samoczynnie** |
| `TO <h[:mm]\|A>` | −14..+14 | stałe przesunięcie względem UTC albo `A` = automatycznie z pozycji GPS (reguła czasu letniego UE) — **zapisuje się samoczynnie** |
| `LT 0\|1` | — | wyświetlanie czasu UTC / lokalnego — **zapisuje się samoczynnie** |
| `PO <f>` | −5000..5000 Pa | poprawka dodawana do odczytu ciśnienia z BMP280 — **zapisuje się samoczynnie** |
| `AO <f>` | −3000..3000 m | poprawka dodawana do **wysokości z GPS** — **zapisuje się samoczynnie** |
| `SAW 0\|1` | — | korekta piły (qErr) wył./wł. — samo `SAW` pokazuje stan; z odbiornikiem czasowym zalecane WŁ. (zapis przez `ES FLAGS`) |
| `WU 0\|1` | — | nagrzewanie OCXO przy starcie — **zapisuje się samoczynnie** |
| `SPL 0\|1` | — | animacja startowa wył./wł. — **zapisuje się samoczynnie** |
| `BL [%]` | 30..100 | jasność podświetlenia TFT — **zapisuje się samoczynnie**. Samo `BL` podaje bieżącą wartość. |

**Podświetlenie — i dlaczego 100 % to ustawienie najcichsze.** `BL` steruje
tranzystorem MOSFET z kanałem typu P na **PB5** (TIM3 CH2, 20 kHz), włączonym
między szynę 3,3 V a anodę diod LED wyświetlacza: bramka przez ~47 Ω, rezystor
100 kΩ ściągający do masy i 10–47 µF pojemności buforowej przy drenie. Stopień
**odwraca** sygnał — niski stan na bramce to pełna jasność — więc firmware
zapisuje wartość dopełnioną, a `BL 100` daje wartość porównania równą zeru: pin
jest statycznie w stanie niskim i stopień w ogóle nie przełącza. Ma to
znaczenie, ponieważ to właśnie szyna 3,3 V zasila VDDA, a więc napięcie
odniesienia ADC, odczyt fazy i pomiar Vctl. Pełna jasność jest ustawieniem
najcichszym, a nie najgłośniejszym; przyciemnianie kosztuje trochę szumu na
szynie, a w zamian zmniejsza obciążenie i ilość ciepła w obudowie sprzężonej
termicznie z OCXO.

Dolna granica wynosi 30 % z powodu, który nie jest elektryczny: poniżej mniej
więcej jednej trzeciej wyświetlacz przestaje być czytelny, zamiast stawać się
użytecznie przyciemniony, więc omyłkowo wpisane `3` zostawiłoby Cię przed czymś,
co równie dobrze mogłoby być martwą płytką. Na płytce bez tranzystora MOSFET na
pinie pojawia się po prostu przebieg prostokątny i nic się nie dzieje. `BL` jest
wkompilowywane przy każdym wyświetlaczu TFT i **oddaje PB5 generatorowi
testowemu 2 kHz**, jeśli ten został jawnie włączony — ustawienie domyślne nie
może odbierać pinu świadomemu wyborowi.

### Zapis, przywracanie, reset
| Polecenie | Co robi |
|---|---|
| `ES [obj]` | **zapisuje** wszystko (bez argumentu) albo jedną grupę: `TZ`, `PID`, `LTIC`, `FLAGS`, `ALGO`, `PO`, `HM`, `GNSS`. `ALGO` to algorytm, kod i ścieżka wyjściowa, a wraz z nimi blok algorytmu 12 (do buildu 71 ten blok wymagał osobnego `ES ALGO12`, które nadal jest przyjmowane) |
| `ER` | **przywraca** — od razu ponownie wczytuje ustawienia z pamięci flash (cofa niezapisane zmiany) |
| `EE` | **wymazuje** slot ustawień — wartości domyślne od następnego startu |
| `EB` | **kopia zapasowa** — wypisuje zapisany rekord ustawień jako tekst: nagłówek z długością i CRC-32, a potem wiersze w zapisie szesnastkowym. Przycisk **Backup…** w tunerze zapisuje go do pliku. To jest stan *zapisany*, więc jeśli jakaś zmiana nie została zapisana, najpierw wykonaj `ES` |
| `EL <offset> <hex>` … `EL END <długość> <crc32>` | **odtwarza** rekord wypisany przez `EB`, wiersz po wierszu (przycisk **Restore…** w tunerze). Nic nie jest zapisywane, dopóki długość i CRC się nie zgadzają; potem rekord jest od razu wczytywany — łącznie z zapisanym w nim przez `ES` kodem DAC, który dla pracującej pętli oznacza skok: odtwarzaj, gdy nic nie jest mierzone, albo potem zrestartuj płytkę (`RB`). Rekord zawiera kalibrację CT / LC / zakresu, więc należy do płytki, z której pochodzi |
| `EW` | zużycie pierścienia ustawień: cykle wymazywania, zajęte sloty, sektor/adres |
| `FR` | stan pierścienia, tylko do odczytu (zawsze dostępny od v0.96) |
| `CS` | statystyka korekt: liczba, wartość szczytowa, RMS z ostatnich 100/1k/10k/100k korekt — małe i stabilne wartości są dobre, rosnące — złe |
| `RB` | ciepły restart (zachowuje ustawienia — ale **nie** zapisuje ich wcześniej samoczynnie) |
| `CR YES` | zimny restart: wymazuje ustawienia i dane wyuczone, przywraca ustawienia fabryczne (YES jest wymagane, bo wyuczony model odbudowuje się przez kilka dni) |

### Znane osobliwości v1.10 (uczciwa lista)

W chwili pisania nie są znane żadne. Dwie wymienione dla v1.07 — `LRN`
interpretujące argument jako liczbę całkowitą (`LRN 1e3` włączało uczenie,
`LRN ON` je wyłączało) oraz `LRN R` podpowiadające `ES FLAGS`, które nie
zapisuje resetu — zostały poprawione w buildzie 58.

## Część 8 — Tuner na PC

`tools/gpsdo_tuner.py` — program okienkowy do obserwacji i strojenia. Potrafi
wszystko to co terminal, a dodatkowo rysuje wykresy na żywo i zapisuje log CSV.

### 8.1 Instalacja i uruchomienie

Python 3.9 lub nowszy, a następnie:

```
pip install PySide6 pyqtgraph pyserial tzdata
```

(`tzdata` jest używane tylko przez przycisk *Generate tz_table.h*; w systemach
Linux/macOS zapewnia je sam system.)

Uruchomienie: `python gpsdo_tuner.py` (w systemie Windows można też kliknąć plik
dwukrotnie).

### 8.2 Połączenie

Wybierz port na pasku narzędzi, prędkość 115200, Connect. Port udostępniony
w sieci — przez ser2net albo przez mostek szeregowy na module ESP podłączony
w miejsce HC-06 — wybiera się jako **Network port…** na końcu listy portów albo
wpisuje w polu portu jako `socket://host:port` lub `rfc2217://host:port`; po
pierwszym połączeniu zostaje na liście (build 79, README_TUNER). Tuner od razu
odczytuje wersję firmware'u i **wszystkie** bieżące parametry (`LL`, `SPAN`,
`FA`, `LP 3`–`LP 9`, wszystkie polecenia pętli Larsa i algorytmu 12, `MLP 0`–`MLP 10`, `KL`,
`GI`) i wypełnia każdą zakładkę — widzisz rzeczywisty stan urządzenia, a nie
wartości domyślne. Wiersz stanu pokazuje `state: LOCK (locked)` itp. — na
czerwono `RAILS`, `RD` i `TEST` trybu testowego (4.10); tytuły wykresów
zmieniają się zgodnie z aktywnym algorytmem.

### 8.3 Zakładki

| Zakładka | Co edytuje |
|---|---|
| **PID algo 3-9** | strona dla każdego algorytmu, wybieranego u góry jak na zakładce LTIC (build 72), z nazwą, kilkoma słowami i tylko jego ustawieniami: Kp/Ki/Kd/IL dla 3-7, IL z `BC`/`BS` dla 8 i z `NS` dla 9; Read (`LP`) / Save (`ES PID`) |
| **LTIC (algo 10-13)** | strona dla każdego algorytmu, wybieranego u góry (build 72; wybór niczego nie wysyła, **Make active** wysyła `LA` po pytaniu): 10 — trzy czwórki parametrów PID poszczególnych stopni i okna uśredniania członu tłumiącego (FA), Read (`LL`) / Save (`ES LTIC`) / Revert (`ER`); 11 — `LG LD LTC LFD LTO LPL LPF LTK LTR` z przyciskami Set; 12 — `MG MR MF MFT` + cała 11-wierszowa tabela limitów (`Send limits`, `Read all`, `List (ML)`, `Save (ES ALGO)`); 13 — `KR KQ KT KC KF`, zapisywane na płytce od razu, i to, co mówi `KL` |
| **Calibration** | `LNV LZO LRN LCV LAT LIV LPOL`; a także, tylko do odczytu (build 72), zworka zakresu EFC tak, jak podaje ją `SPAN` — położenie, w którym jest, i dla FULL i REDUCED to, co zmierzył tam `CT` (K w mHz/LSB i LSB/Hz, punkt zerowy), ich stosunek i para kodów; odczytywane przy połączeniu i ponownie po komunikacie `SPAN:` albo po zakończeniu `CT` |
| **GNSS** | ustawienia odbiornika (`GNSS GE GC CD GI`) i survey-in (`SV SVT SVA`); **Send and restart** (to, co się zmieniło, potem `GR`), **Restart only**, **Read** (`GI`); to, co mówi moduł — nigdy pozycja. Śledzi też konfigurację, którą płytka robi sama, gdy moduł stracił ustawienia, i po niej znowu czyta `GI` |
| **Raw monitor** | wszystko, co wysyła płytka, bez analizy; sterowanie zapisem logu |
| **Help** | wykaz poleceń firmware'u |

Pamiętaj, że reguła firmware'u obowiązuje także tutaj: **przyciski Set zmieniają
tylko RAM; dopiero przycisk Save na zakładce wysyła polecenie `ES ...`, które
utrwala zmiany.**

Pod zakładkami wiersz poleceń wysyła dowolne polecenie tak, jak je wpisano;
przyciski obok niego wysyłają `H` (listę poleceń), `RP` i `RR` (wstrzymanie
i wznowienie raportu: długą odpowiedź czyta się wtedy bez wierszy raportu —
build 79).

Zakładki układają się w tylu rzędach, ilu wymaga szerokość panelu (build 72),
i nie zmieniają miejsc; `Ctrl+Tab` przechodzi między nimi. **Theme** na pasku
nad wykresami — Auto, Light albo Dark — daje ciemne okno także w Windows 10
(Auto idzie za trybem aplikacji ustawionym w systemie) i jest zapamiętywany na
następne uruchomienie.

### 8.4 Wykresy

Trzy panele, odświeżane na bieżąco na podstawie telemetrii 1 Hz. Zawartość
górnych paneli zależy od rodziny algorytmu — faza (`dph`/`ph`) i napięcie
detektora dla 10/11/12 (z szarą linią odniesienia i czerwonymi liniami granic
dopuszczalnego pasma, gdy kalibracja jest znana), dryf i napięcie sterujące dla
algorytmów klasycznych. Dolny panel zawsze pokazuje błąd częstotliwości w Hz.
Pasek narzędzi: wybór zakresu czasu (1 min … all), Follow live, Clear.
Rozdzielczość odpowiada częstotliwości telemetrii — zdarzenia krótsze niż ~2 s
są niewidoczne, a wykresy pokazują to, co podaje płytka.

### 8.5 Zapis logu (wykresy to nie rejestrator)

Raw monitor → **Start logging**, format Full log / CSV only / Both:

- **Full log** `gpsdo_YYYY-MM-DD_HH-MM-SS.log` — każdy wiersz w postaci,
  w jakiej został wypisany, ~217 MB na tydzień przy 1 Hz.
- **CSV** — kolumny po analizie:
  `utc, up_s, algo, state, dph_ns, qerr_ns, vphase_v, pwm, f10, f100, ph_ns, level, corr, sig_ns, zc, bmp_c, sat, hdop`
  (~65 MB na tydzień). Pusta komórka = tego pola w danej sekundzie nie było
  (nigdy zero).
- **Redact position** (domyślnie WŁ.) usuwa Lat/Lon/Alt z zapisanego pełnego
  logu — możesz udostępniać logi, nie publikując położenia swojego dachu.

---

## Część 9 — Ustawienia, flash ring i zużycie pamięci

Wszystkie dane trwałe znajdują się w jednym **pierścieniu z równomiernym
rozkładem zużycia** (wear levelling) w sektorze 7 pamięci flash: 255 slotów po
512 bajtów. Każdy zapis (`ES`, zakończone powodzeniem `LC` albo aktualizacja
danych wyuczonych) trafia do kolejnego pustego slotu; sektor jest wymazywany
dopiero wtedy, gdy pierścień się zapełni i zaczyna od początku — raz na 255
zapisów — a przy takim przejściu najnowsze rekordy ustawień, filtru Kalmana
i danych bieżących są przenoszone przez wymazanie (od buildu 65; wcześniej
zachowywany był tylko zapisywany właśnie slot i następny start mógł się odbyć na
wartościach domyślnych). Przy tempie zapisów tego firmware'u (nawet intensywnie
używane stanowisko robi ok. 73 zapisy na dobę) daje to jedno wymazanie co ok.
3,5 doby, a pamięć flash układu F411 wytrzymuje ok. 10 000 cykli wymazywania na
sektor: **mniej więcej 96 lat**. Nie zużyjesz jej. `EW` pokazuje rzeczywiste
liczniki, gdybyś był ciekaw.

Pierścień przechowuje dwa rodzaje rekordów:

- **Ustawienia** (`ES` i pokrewne) — wszystko, co sam wybrałeś, zapisywane tylko
  na Twoje polecenie. Zapisy częściowe (`ES PID` itd.) zapisują *cały* blok
  ustawień, wypełniony na podstawie ostatnio zapisanego, więc zapis jednej grupy
  nie może nadpisać innej.
- **Dane bieżące (live)** — to, czego urządzenie nauczyło się samo: kalibracja
  `LC`, wyuczony model dryfu i tłumienia, ostatni punkt pracy. Zapisywane
  automatycznie, ale z histerezą (tylko wtedy, gdy coś naprawdę zmieniło się
  o istotną wartość, i najwyżej co 20 minut); `LC`, `LRN R` i przestawienie
  zworki zakresu zapisują je od razu. Punkt pracy jest zapisywany samodzielnie
  (od buildu 65), gdy odsunął się o ponad 0,02 Hz od zapisanego (w LSB przez K
  z `CT`; bez `CT` 64 LSB), a pętla jest zsynchronizowana od 20 minut bez
  przerwy i bez skoku (kod wpisany przez `SP`, `up` albo `dp`, choćby
  najmniejszy, albo pozostawiony przez kalibrację, rozpoczyna odliczanie
  20 minut od nowa) — nigdy w holdoverze, w trybie testowym, w trakcie
  kalibracji ani podczas obsługi przestawienia zworki zakresu; algorytmy 0–9 nie
  mają stanu synchronizacji i w ten sposób go nie zapisują. Do buildu 64 punkt
  pracy był zapisywany tylko razem z modelem dryfu, którego algorytmy 11–13 nie
  zmieniają, więc zimny start mógł się zaczynać z odchyłką pół herca. Slot
  podaje też, do którego zakresu należy zapisany w nim kod; slot zapisany przez
  build 64 nadal jest wczytywany. Zapis odrzucony przez pamięć flash jest
  ponawiany po 20 minutach.

Aktualizacje firmware'u: ustawienia zapisane przez v1.04/v1.05 są przy odczycie
migrowane (v4→v5 dodaje blok algorytmu 12 z wartościami domyślnymi); blok
ustawień z zupełnie innej wersji albo uszkodzony slot jest traktowany jak
„nieobecny” — wartości domyślne i prośba o kalibrację przy następnym starcie.
Sam pierścień naprawia się samoczynnie: slot zapisany do połowy z powodu zaniku
zasilania nie przechodzi kontroli CRC i jest po prostu pomijany; obowiązuje
poprzedni poprawny slot.

Praktyczna lista kontrolna, po raz ostatni:

- zwykłe ponowne wgranie firmware'u: bezpieczne, ustawienia przetrwają (Część
  2),
- po sesji strojenia: `ES`,
- przed sprzedażą albo przekazaniem urządzenia: `CR YES`,
- gdy urządzenie zachowuje się dziwnie po sesji eksperymentów: `ER` (wczytaj
  zapisane, sprawdzone ustawienia), a dopiero potem zacznij szukać przyczyny.

---

## Część 10 — Rozwiązywanie problemów

| Objaw | Prawdopodobna przyczyna → rozwiązanie |
|---|---|
| Nie kompiluje się, błąd `ltoa` | pakiet STM32 w wersji 3.0.0 — wróć do 2.12.0 (Część 1.1) |
| Kompiluje się, ale zamiast liczb wypisuje `?`, śmieci albo puste miejsca (`LB`, `CS`, `KR`/`KQ`); przy starcie `WARNING: built without float printf` | Tools → C Runtime Library → **Newlib Nano + Float Printf/Scanf**, potem skompiluj i wgraj ponownie (1.6) |
| Biały ekran TFT po kompilacji z pakietem 3.0.0 | to samo — pakiet 2.12.0 |
| Biały ekran TFT z pakietem 2.x | zły sterownik w `User_Setup.h` albo brak `TFT_MISO PA6` (Część 1.4) |
| Start zawiesza się zaraz po `TFT: init start` | jak wyżej — sprawdź połączenia i `#define` sterownika |
| Po wgraniu nie ma portu szeregowego USB | naciśnij RESET; jeśli nadal go nie ma — sterownik Zadig dla VID 0483/PID 5740 (Część 2.5) |
| Ustawienia/kalibracja zniknęły po wgraniu | ktoś użył **Erase Chip** — to zasada sektora 7 (Część 2.2); powtórz `CT`, `LC`, `ES` |
| Żółta dioda LED nie świeci | brak fixa GPS i brak holdoveru — antena, widok nieba, kabel. W holdoverze dioda zawsze miga, więc zgaszona dioda nigdy nie oznacza zamrożonego wyjścia |
| `HDOP:TIME` się nie pojawia | survey-in nie zakończył się (wymaga odbiornika czasowego + `SV 1` + dobrego widoku nieba); jest powtarzany po każdym zaniku zasilania. Od builda 72 odbiornik, który nie jest czasowy, nie dostaje survey-in wcale (`NEO-M8N: not a timing receiver`, na początku nazwa odbiornika) |
| `CT` kończy się niepowodzeniem / odrzuca K | połączenia EFC albo czułość przestrajania oscylatora poza zakresem 0,01–2 mHz/LSB — sprawdź bufor DAC i zakres EFC |
| `LC` kończy się niepowodzeniem | najpierw wykonaj `CT`; nie poruszaj urządzeniem przez te 5 minut |
| Trend stale `NoCT` (algorytm 12) | wzmocnienie automatyczne, ale CT nigdy nie zostało wykonane → `CT` |
| Trend stale `ACQ` / `NoPL`, algorytmy 10–13 | nieustawione `LPOL` (pętla wypisuje ostrzeżenie i wstrzymuje regulację) — ustaw `LPOL -1` albo `1`, potem `ES LTIC` |
| Algorytm 12 ciągle koryguje na poziomie 0 | zakłócone miejsce — `MF 1` (zapisana tabela Alana), zob. Część 4.5 |
| Faza systematycznie odpływa po `SAW 1` | nie masz odbiornika czasowego / qErr jest nieprawidłowy — `SAW 0` |
| Wiersze raportu zamierają, gdy program otwiera port CDC i nie odbiera danych | poprawione w v1.06 (zapisy nieblokujące + kolejka 1 KB); jeśli to widzisz, masz stary firmware |
| Niebieska dioda LED szybko miga | wykryto błąd firmware'u (asercja / przepełnienie stosu / sterta) — przeczytaj komunikat w konsoli szeregowej; zgłoś go |
| `FLASH CHECK FAILED` przy starcie, niebieska dioda szybko miga | program w pamięci flash zmienił się od wgrania — wgraj firmware ponownie; ustawienia zostaną zachowane (Część 2.6) |
| Urządzenie samo się resetuje | sprawdź szynę 3V3 pod obciążeniem OCXO; baner startowy podaje przyczynę resetu |
| `PPS: … not counted since the last report …` przed raportem | sekundy, których licznik nie mógł użyć (Część 6, build 79). Jeden długi odcinek: brakowało impulsów — antena, odbiornik, połączenie 1PPS. Odcinki po ok. 1000 ms z liczbą zliczeń daleką od 10 000 000: 10 MHz na wejściu TIM2 — oscylator, jego zasilanie, połączenie do PA15 |
| Szpilki w seriach w `LB`, wiele serii odrzuconych jako „off the line”, częste `every third conversion … left out` | zakłócenia na ścieżce do PA1: kondensator 1 nF C0G od PA1 do pinu masy Black Pilla, tuż przy pinach — najlepiej sam kondensator podtrzymujący detektora, przeniesiony na pin — potem `LC` od nowa (10.2) |
| `GNSS: the receiver has lost its settings - …` w konsoli | odbiornik zrestartował się sam — najczęściej przy spadku napięcia zasilania: nowe obciążenie na szynie, którą dzieli, długi cienki przewód. Firmware konfiguruje go od nowa (4.8), ale znajdź przyczynę; `GI` podaje, ile razy to było od startu |
| Wyświetlacz działa, w konsoli nic się nie pojawia | używasz tylko Bluetooth? 57600 na Serial2; albo wpisano `RP` — `RR` wznawia raport |
| Nieczytelne znaki w terminalu Bluetooth | HC-06 ma wciąż fabryczne 9600: przestaw go raz na 57600 komendą `AT+BAUD7` (1.7). Ustawienia telefonu (prędkość, UTF-8, CR+LF) nie są przyczyną |
| `LOOP: rail to rail with no lock …` w konsoli, trend `RAILS` | pętla przeprowadziła PWM od jednego końca zakresu DAC do drugiego, nie osiągając po drodze synchronizacji: rozbiega się, a nie dochodzi do synchronizacji (tak zachowywał się algorytm 13 w buildzie 64 przy odchyłce pół herca; poprawione w 65). `LA 11` dochodzi do synchronizacji z dużej odchyłki; jeśli robi to sam algorytm 11, błędne jest `CT` (K) albo `LPOL`. Bez detektora (brak `GPSDO_LTIC`) wiersz kończy się zamiast tego słowami „Check CT.”. Ostrzeżenie znika po osiągnięciu synchronizacji, po zmianie algorytmu, gdy kod ustawi coś innego niż pętla (`SP`, `CT`, `LC`), albo po 30 minutach bez dotarcia do któregokolwiek końca |
| `…: not in test mode - it writes to the flash (TEST OFF first)` | włączony jest tryb testowy (4.10), a polecenie zapisałoby coś w pamięci flash. Najpierw `TEST OFF` — przywraca ono też kod, od którego test się zaczął. Restart również kończy tryb testowy |
| `…: not in test mode - a calibration moves the DAC itself (TEST OFF first)` | włączony jest tryb testowy (4.10), a kalibracja odebrałaby Ci DAC. Najpierw `TEST OFF`, potem kalibracja |

Jeśli nic z tego nie pomaga: zapisz pełny log tunerem (Część 8.5), zanotuj
wersję podawaną przez `V` i zapytaj — z dołączonym logiem. Tydzień logu CSV
zapisywanego co sekundę to różnica między zgadywaniem a wiedzą.

### 10.1 Jak zgłosić problem

Prawie każde pytanie dotyczące tego firmware'u dało się rozstrzygnąć na
podstawie czterech rzeczy, a bez nich odpowiedź zajmuje dni zgadywania zamiast
minut lektury. Wyślij wszystkie cztery:

1. **Log startowy** — wszystko od resetu aż do `GPS init done`, skopiowane jako
   tekst, a nie sfotografowane. Pokazuje, jaka to płytka, jaką prędkość
   transmisji GPS wykryto, które czujniki odpowiedziały, które ramki UBX zostały
   potwierdzone i jaka była przyczyna resetu.
2. **Twój `gpsdo_config.h` użyty do kompilacji** — albo przynajmniej lista
   zmienionych przełączników. Większość niespodzianek to różnice w konfiguracji,
   a nie usterki: płytka bez detektora fazy, drugi wyświetlacz na tych samych
   pinach, `SAW 1` przy odbiorniku nawigacyjnym.
3. **Jaki moduł GNSS** — oryginalny odbiornik czasowy u-blox, oryginalny moduł
   nawigacyjny czy klon (zob. Część 3.2). Klony zachowują się inaczej i sama ta
   informacja od razu eliminuje połowę możliwości.
4. **Antena i miejsce, z którego widzi niebo.** „W pomieszczeniu, na parapecie”
   to całkowicie dobra odpowiedź i często całe wyjaśnienie.

Jedno sprawdzenie przed wysłaniem: baner musi zawierać wiersz
`compiled <data> <godzina>`. Jeśli go nie ma, używasz buildu sprzed v1.05
i najpierw warto wypróbować aktualny — kilka zgłoszeń okazało się błędami
poprawionymi już wcześniej. Ten wiersz wypisuje sam firmware, więc nie może
rozminąć się z plikiem binarnym, jak może się to zdarzyć z zapamiętanym numerem
wersji.

Jeśli płytka się **zawiesza**, dodaj jedną obserwację, która nic nie kosztuje:
czy niebieska dioda LED na PC13 nadal miga? Jest przełączana w przerwaniu timera
2 Hz i nie zależy od żadnego zadania, więc miganie oznacza, że mikrokontroler
działa, a zablokowało się któreś zadanie — to zupełnie inna usterka niż płytka,
która w ogóle nie pracuje.

### 10.2 Zakłócenia na detektorze — jak Dan Wiering znalazł ich źródło na swoim V3 (grudzień 2026)

Szpilki w seriach, które pokazuje `LB`, wiele serii odrzuconych jako „off the
line” i częste pomijanie co trzeciej próbki (3.3) mówią jedno: coś dostaje się
do napięcia, które czyta przetwornik. Dan Wiering przez trzy dni szukał,
którędy to wchodzi na jego płytce V3. Jego notatki są tu streszczone za jego
zgodą, bo to samo może się zdarzyć na każdej płytce.

**Jak to wyglądało.** Ok. ośmiu szpilek na serię, po 15–35 kodów, mniej więcej
co dwanaście próbek (~20 µs, ~50 kHz), na tle 5–7 kodów; a na 17–30 % zboczy
odstawała dodatkowo co trzecia próbka, więc odrzucane były próbki albo całe
proste. Jeden kod to ok. 0,8 mV — przy jego kalibracji mniej więcej 0,9 ns.

**Czym to nie było.** Usuwał po jednym możliwym źródle i żadne nie usunęło
szpilek. USB z komputera dawało wzór 31,6 kHz na 3V3 Black Pilla — izolator USB
obniżył tło, nie szpilki. Wyświetlacz pobiera prąd impulsami ~55 kHz, co daje
piłę na szynie zasilania, a moduł GNSS dawał tętnienia ~90 kHz na swojej
szynie — oba problemy prawdziwe i warte poprawienia, ale żaden nie był
przyczyną. Osobne zasilanie przerzutnika, moduł Bluetooth i podświetlenie też
nic nie zmieniły. Na oscyloskopie sam kondensator podtrzymujący był czysty:
jedno małe wcięcie na próbkę i nic więcej. A po odłączeniu detektora i podaniu
na PA1 napięcia z baterii AA przez 1 kΩ, z 1 nF do masy, przetwornik czytał
1,7 kodu rms, bez szpilek i bez wzoru co trzeciej: przetwornik, jego napięcie
odniesienia i MCU były w porządku.

**Którędy wchodziło.** Ścieżką między kondensatorem podtrzymującym a PA1.
Detektor steruje nią tylko przez rezystor szeregowy rzędu kilkuset omów, a na
końcu przy Black Pillu nie ma nic poza kilkoma pikofaradami pinu, więc
sprzęgają się do niej sygnały z okolicy — w tym 10 MHz: trzy próbki to
dokładnie 50 jego okresów i stąd wzór co trzeciej.

**Poprawka.** Kondensator 1 nF C0G od PA1 do pinu masy Black Pilla po tej samej
stronie modułu (pin 39), przylutowany tuż przy pinach; rezystor szeregowy
zostaje na miejscu. Tak samo dobrze działał zamontowany pod płytką:

| | Szpilki powyżej 12 kodów na serię | Między szpilkami (kody) | Wszystkie próbki, rms (kody) | Co trzecia odstaje |
|---|---|---|---|---|
| Przed | 8 (do 27) | 4,8 | 8,1 | 17 % |
| Bateria AA na PA1, detektor odłączony | 0 | 1,6 | 1,7 | 0 % |
| 1 nF przy PA1 | 0 (jedna na 18 serii) | 1,9 | 2,2 | 0 % |

Z kondensatorem używane są 63 z 64 próbek, a jedną serię na 32 odrzucono jako
zakrzywioną inaczej niż typowa.

**Jeszcze lepiej: jeden kondensator, na pinie.** Potem Dan przeniósł sam
kondensator podtrzymujący — ten sam 1 nF — z jego miejsca przy detektorze
i przylutował go wprost do PA1 (pin 27 modułu), z krótkim przewodem do pinu
masy 39. Ze wszystkich ułożeń i orientacji, które wypróbował, tylko to jak
dotąd niczego nie pomija: używana jest każda próbka serii (`used 64/64`
w `LB`), a przy pozostałych część wciąż była oznaczona `(left out)`.

**Po przeróbce.** Kondensator dołożony obok kondensatora podtrzymującego, za
rezystorem szeregowym, dzieli z nim ładunek każdego impulsu: rampa jest
wolniejsza, a miliwoltów na nanosekundę jest mniej więcej o połowę mniej.
Przeniesienie kondensatora podtrzymującego na pin też zmienia rampę. W obu
przypadkach uruchom `LC` ponownie. Zmienia się też typowa krzywizna płytki, ale
firmware nadąża za nią sam: przestawia ją, gdy tylko mediana krzywizny
ostatnich piętnastu serii odbiega od niej o więcej niż 3,5 kodu (3.3), a przy
każdym starcie uczy się jej od nowa.

**Na drugiej płytce.** Autor dołożył kondensator 1 nF przy PA1 także na swoim
V3. W zablokowanej pętli algorytmu 13 faza `ph` w raporcie spadła z 6,4 ns
odchylenia standardowego (noc przed zmianą, build 78) do 1,4 ns (28,6 godziny
po niej, build 79), a odczyt detektora z odjętą piłą, `dph`, z 7,0 do 2,0 ns.
Piła odbiornika i widoczne satelity były w obu przypadkach takie same, więc
całość to detektor. `LC` odczytało wolniejszą rampę jako 1392 ns/V zamiast 954.

**Potem bez rezystora szeregowego.** Gdy kondensator podtrzymujący siedzi na
pinie, rezystor szeregowy jest w torze ładowania, szeregowo z 1 kΩ detektora, i
jedyne, co jeszcze robi, to spowalnia rampę. Dan go zmostkował. Nachylenie z
`LC` w punkcie zakotwiczenia (0,632 × Vsat, gdzie pętla trzyma detektor) spadło
z 1340 do 924 ns/V, stała czasowa rampy z ok. 1,5 do 1,03 µs, więc jeden kod to
teraz 0,74 ns zamiast 1,08. W dwóch przebiegach po 21,6 godziny jego ADEV wyszło
trochę niżej między 20 a 1000 s (1,87 wobec 2,19e-12 przy 1000 s) i żadna próbka
żadnej serii nie została pominięta. Płytka autora, z 1 nF na pinie i samym 1 kΩ,
odczytuje 983 ns/V (0,79 ns na kod, wobec 1392 ns/V z dwoma kondensatorami). W
Time Mode szum pojedynczego odczytu, z sekundy na sekundę, spadł o jedną
czwartą, z 1,31 do 0,98 ns, a zmierzone przez filtr Kalmana R z 1,51 do 1,22 ns;
wolniejsze pływanie, w skali minut i godzin, należy do odbiornika i zależało od
dnia. Zatem: z kondensatorem na pinie zmostkuj rezystor szeregowy i uruchom `LC`
ponownie; na nowej płytce daj w jego miejsce zworkę 0 Ω albo parę padów.

**Porównuj w Time Mode.** Dopóki trwa survey-in, `HDOP` pokazuje liczbę zamiast
`TIME` (3.2), a PPS pływa w skali dziesiątek i setek sekund; każda pętla buja
się razem z nim, każda w swoim rytmie. Odbiornik autora, z anteną na parapecie w
padającym śniegu, przez pierwsze 17 godzin po zmianie nie mógł skończyć
survey-in (jego szacowany błąd rósł z 5,2 do 9,6 m zamiast maleć), a algorytmy
13 i 11 bujały się o ±5–10 ns, dopóki nie przyszedł Time Mode. Szum detektora z
sekundy na sekundę był przez cały czas taki sam.

**Jeszcze dwie rzeczy, które znalazł.** Jeden z pinów masy Black Pilla (pin 19)
nie był na V3 podłączony; po przylutowaniu go do płaszczyzny masy przesunięcie
masy między modułem a płytką spadło z 16 do 6,5 mV rms, a tło z 6,5 do 5,0
kodu. Podłącz każdy pin masy modułu. A dla nowej płytki jego wniosek: detektor
jak najbliżej PA1, a jego kondensator na samym pinie.

---

## Aneks A — Jak działa GPSDO, w prostych słowach

Możesz korzystać z urządzenia bez czytania tego aneksu — ale gdy coś zacznie
zachowywać się dziwnie, to właśnie tych dwadzieścia akapitów wyjaśni Ci
*dlaczego*.

### A.1 Problem

Potrzebujesz sygnału 10 MHz, który jest poprawny **teraz** (z sekundy na
sekundę) i poprawny **zawsze** (w skali miesięcy i lat). Dwa elementy składowe
zapewniają po połowie tego wymagania, a żaden nie zapewnia obu:

| | Krótkoterminowo (sekundy) | Długoterminowo (miesiące) |
|---|---|---|
| **Sam OCXO** | znakomity — dobry egzemplarz jest stabilny na poziomie części na 10¹¹ | dryfuje — starzenie i temperatura powoli odciągają go od częstotliwości nominalnej |
| **Sam 1PPS z GPS** | zaszumiony — każdy impuls trafia w przedziale ok. ±25 ns od prawdziwej chwili | znakomity — jest sterowany zegarami atomowymi, bezterminowo |

Termostat w nazwie OCXO (oven-controlled) to już połowa odpowiedzi: kryształ
znajduje się w małej, podgrzewanej obudowie utrzymywanej w stałej temperaturze
(stąd 300-sekundowe nagrzewanie przy starcie), bo temperatura to największy wróg
kryształu. Pozostaje starzenie — powolny dryf, którego nikt nie wyłączy.

Impuls GPS jest przeciwieństwem: każda pojedyncza sekunda jest tylko przybliżona
(odbiornik kwantyzuje czas, sygnał zwalnia w jonosferze i odbija się od
budynków), ale *średnia* z wielu godzin jest ściśle związana z czasem atomowym,
bo satelity mają na pokładzie zegary atomowe, a bez nich GPS nie mógłby działać.

**GPSDO to podział pracy: OCXO odpowiada za sekundy, GPS za miesiące, a pętla
regulacji między nimi drobnymi krokami przestraja pierwszy tak, by pozostawał
związany z drugim.**

### A.2 Pętla, element po elemencie — i gdzie każdy element jest na tej płytce

```
 antena → odbiornik GPS ──1PPS + qErr──┐
                                        ▼
              ┌────────────────────────────────────────┐
 10 MHz ─────►│  detektor fazy (LTIC, PA1, ~1 ns)      │
 wyjście OCXO►│  „o ile nanosekund się różnimy?”       │
              └────────────────┬───────────────────────┘
                               ▼
                    algorytm (LA — Część 4)
                  „jak duża korekta, jak łagodnie?”
                               ▼
              napięcie sterujące (PWM + dither = DAC 24-bit, PB9)
                               ▼
                    elektroniczne sterowanie częstotliwością OCXO (EFC)
                               ▼
                     wyjście 10 MHz — i z powrotem na górę
```

- **Detektor fazy odpowiada na pytanie „o ile się spóźniamy?”** raz na sekundę,
  w nanosekundach. Ta jedna liczba — *faza* — to tablica wyników, według której
  toczy się cała gra.
- **Licznik (TIM2) odpowiada na pytanie „czy jesteśmy za szybcy, czy za
  wolni?”**, zliczając rzeczywisty sygnał 10 MHz. Jest zgrubny (kroki 0,01 Hz),
  ale bezpośredni.
- **Algorytm** analizuje te liczby i decyduje tylko o jednym: o ile zmienić
  napięcie sterujące i na jaki czas rozłożyć tę zmianę.
- **DAC**: PWM o 65536 krokach, z ditheringiem do efektywnych 24 bitów (kroki
  ok. 0,2 µV — oscylator reaguje na zmiany znacznie mniejsze niż jeden krok PWM,
  więc firmware pamięta część ułamkową między krokami).
- **Wejście EFC oscylatora**: na wejściu wolty, na wyjściu herce — cały zakres
  przestrajania ma szerokość zaledwie kilku herców i właśnie dlatego liczą się
  mikrowolty.

### A.3 Faza, częstotliwość i jedno mnożenie, którego potrzebujesz

Błąd częstotliwości i przesuwanie się fazy to ten sam fakt w dwóch przebraniach.
Jeśli częstotliwość oscylatora odbiega od nominalnej o pewien ułamek, jego faza
przesuwa się dokładnie w tym tempie:

| Błąd częstotliwości przy 10 MHz | Przesuw fazy |
|---|---|
| 1 Hz | 100 ns na sekundę |
| 0,01 Hz | 1 ns na sekundę |
| 0,001 Hz (1 mHz) | 1 ns na 10 sekund |

Dwie konsekwencje warte zapamiętania:

1. **Jeśli faza przestaje się zmieniać, częstotliwości są równe** — bez względu
   na wartość samej fazy. Prawdziwym celem pętli jest *nieruchoma* faza,
   utrzymywana w pobliżu zera.
2. Błędy, z którymi warto walczyć, są absurdalnie małe. Jeden miliherc przy
   10 MHz to jedna część na 10¹⁰ — a pętla rutynowo rozróżnia wartości dziesięć
   razy mniejsze. Dlatego każdy przewód, każdy mikrowolt i każdy stopień mają tu
   większe znaczenie niż w jakimkolwiek innym układzie, który budowałeś.

### A.4 Dlaczego korekty muszą być łagodne (sedno całego zagadnienia)

Załóżmy, że impuls GPS dotarł o 20 ns za późno, bo sygnał odbił się od budynku.
Zmierzony „błąd” fazy wynosi 20 ns — ale nie jest rzeczywisty: oscylator się nie
zmienił. Jeśli pętla od razu skoryguje go w pełnej wysokości, **przeniesie szum
GPS na oscylator**, a sygnał wyjściowy będzie *gorszy* niż z OCXO pracującego
swobodnie. Właśnie ten jeden błąd odróżnia GPSDO od oscylatora szarpanego przez
GPS.

Obroną jest uśrednianie: szum losowy maleje jak √N. Uśrednianie przez 100 sekund
→ szum ÷10; przez 1000 s → ÷31. Pętla czeka więc, aż uśrednione wartości z GPS
będą mniej zaszumione niż dryf samego oscylatora, i dopiero wtedy działa —
korektą o wielkości wynikającej z tego, co rzeczywiście wykazało długie
uśrednianie, rozłożoną na porównywalny czas. Dlatego:

- algorytm 11 ma `LTC` (stałą czasową — „jak cierpliwa jest ta pętla”),
- algorytm 12 pozwala, by **wielkość błędu sama wybierała czas uśredniania**
  (duży błąd jest potwierdzany w ciągu sekund i korygowany w ciągu sekund; mały
  — potwierdzany przez godzinę i korygowany przez godzinę),
- każda korekta w tym firmware'ze jest rozkładana z ditheringiem na kroki
  mniejsze niż 1 LSB, zamiast być wprowadzana naraz.

Jedna rzecz za darmo: **korekta piły (`SAW 1`)**. Odbiornik *wie*, o ile
skwantyzował każdy impuls (wartość `qErr`), i co sekundę to zgłasza. Odjęcie tej
wartości zamienia ±25 ns pozornego błędu w kilka ns, zanim w ogóle zacznie się
jakiekolwiek uśrednianie.

### A.5 Holdover

Gdy sygnał GPS zniknie (przecięty kabel antenowy, uszkodzony odbiornik), pętla
nie ma niczego wiarygodnego, według czego mogłaby sterować. Właściwym działaniem
jest wtedy **zamrożenie** ostatniego dobrego napięcia sterującego
i pozostawienie OCXO pracy na własnej stabilności — to jest holdover, czyli tryb
podtrzymania (`MH` — ręczny, albo automatyczny, gdy zniknie fix albo przez 10 s
brakuje impulsów 1PPS; żółta dioda LED miga, wyświetlacz zmienia kolor na
pomarańczowy, a `[HOLDOVER]` zastępuje trend w raporcie). Oscylator dryfuje
wtedy w wyniku starzenia i zmian temperatury — powoli, ale nieuchronnie, aż do
powrotu GPS. Od buildu 68 sprawdzany jest nie tylko fix, ale też impuls, bo
odbiornik czasowy w Time Mode podaje swoją stałą pozycję jako ważną nawet bez
żadnego sygnału; a automatyczny holdover kończy się dopiero wtedy, gdy fix wróci
razem z 10 s nieprzerwanych impulsów, więc antena, która raz odbiera, a raz nie,
nie kończy go jednym czy dwoma impulsami. Ręczny holdover pozostaje ręczny także
przy takiej utracie (build 68): utrata jest zgłaszana
(`GPS fix lost — manual holdover kept` albo `GPS 1PPS lost — …`), a holdover
kończysz Ty, poleceniem `MD`, a nie powrót GPS.

Zamrożenie nie jest jedyną możliwością: algorytm 9 od dawna steruje w holdoverze
na podstawie wyuczonego współczynnika temperaturowego, a od buildu 72 mogą to
robić również algorytmy 10–13. Urządzenie komercyjne, dopóki ma GPS, uczy się,
jak dryfuje jego oscylator, a gdy GPS traci, steruje na tej podstawie;
w algorytmach 10–13 ten firmware robi to samo — domyślnie (`HM 1`) wtedy, gdy
jego model (starzenie, ciśnienie powietrza i temperatura, wyuczone w stanie
synchronizacji) wykaże na tej właśnie płytce, że radzi sobie lepiej niż
zamrożone napięcie (Część 4.7). Holdover może się teraz rozpocząć także dlatego,
że sam odbiornik zgłasza rozwartą antenę, zagłuszarkę albo spoofer (`GI`, Część
4.8).

### A.6 Jak ocenia się wyniki: odchylenie Allana w jednym akapicie

Wzorce częstotliwości porównuje się za pomocą **odchylenia Allana (ADEV)**:
w przybliżeniu jest to miara tego, „jak bardzo średnia z przedziału τ sekund
różni się od kolejnej takiej średniej”, przedstawiana w funkcji τ. Wykres dla
GPSDO opada od lewej do prawej: przy τ = 1 s widać własny szum oscylatora; gdy τ
rośnie, uśrednianie zmniejsza szum, a decydujące staje się powiązanie z GPS (na
stanowisku autora: ~3·10⁻⁹ przy 1 s, spadające do ~5·10⁻¹² przy 3000 s). Gdy
ktoś pisze „1e-12 przy tau 10 000”, ma na myśli właśnie to. *Garb* w środkowej
części krzywej oznacza, że pętla walczy sama ze sobą — jest za szybka w stosunku
do własnego szumu — i jest klasycznym objawem źle dostrojonego GPSDO.

---

## Aneks B — PID dla opornych

Ten aneks nie jest *potrzebny* do korzystania z urządzenia — `CT` stroi pętle za
Ciebie. Przyda się w dniu, w którym otworzysz w tunerze zakładkę **PID algo
3-9** albo wpiszesz `KP` i zechcesz wiedzieć, którą dźwignią poruszasz i w którą
stronę ona działa. Nie ma tu matematyki trudniejszej niż mnożenie.

### B.1 Przykład z prysznicem

Każda pętla regulacji, jaką kiedykolwiek zbudowano, robi te same cztery rzeczy:

1. **Mierzy**, gdzie jesteś (temperatura wody).
2. **Porównuje** to z tym, gdzie chcesz być (temperatura komfortowa).
3. Różnica to **uchyb**, czyli błąd regulacji (za zimno o 5 stopni).
4. **Działa** (odkręca kurek z gorącą wodą), po czym czeka i powtarza cykl.

Jedynym prawdziwym pytaniem całej tej dziedziny jest krok 4: *o ile odkręcić
kurek?* PID — trzy litery, trzy odpowiedzi — to standardowa recepta.

### B.2 P — człon proporcjonalny: „reaguj na to, co jest teraz”

Odkręcaj kurek proporcjonalnie do uchybu. Dużo za zimno → odkręć mocno. Trochę
za zimno → odkręć trochę.

- **Samo P ma wadę:** do wytworzenia jakiegokolwiek działania potrzebuje pewnego
  uchybu, więc ustala się *w pobliżu* celu, ale nigdy dokładnie na nim — ostatni
  stopień chłodu nie wystarcza, by utrzymać kurek otwarty. Ta resztka to **uchyb
  ustalony** (ang. droop).
- **Za duże P:** przegrzewasz, potem przesadnie korygujesz w stronę zimna
  i oscylujesz między jednym a drugim — prysznic z piekła.
- **Za małe P:** dojście do celu trwa w nieskończoność.

### B.3 I — człon całkujący: „pamiętaj przeszłość”

Obserwuj uchyb *w czasie*. Nawet niewielkie, ale utrzymujące się niedogrzanie
sumuje się na bieżąco, aż pętla doda tyle działania, by je usunąć. **I eliminuje
uchyb ustalony** — to człon „w końcu dokładnie tak, jak trzeba”.

- **Za duże I:** klasyczne powolne jo-jo. Suma narasta podczas dochodzenia,
  potem wyładowuje się w postaci przeregulowania, odbudowuje się w drugą stronę
  i pętla przez długi czas łagodnie się kołysze.
- **Nasycenie integratora (windup):** jeśli kurek jest już całkowicie odkręcony
  (wyjście osiągnęło ograniczenie), suma rośnie bezużytecznie, a potem bardzo
  długo się rozładowuje. Lekarstwem jest ograniczenie sumy — i dokładnie tym
  jest `IL` (I_LIMIT).

### B.4 D — człon różniczkujący: „przewiduj”

Reaguj nie na sam uchyb, ale na to, jak *szybko* się zmienia. Woda szybko się
ociepla? Zacznij przykręcać kurek, *zanim* osiągniesz cel. **D działa jak
amortyzator** — zawieszenie, które tłumi oscylacje, do których P i I bardzo
chętnie by doprowadziły.

- **Wada D:** wzmacnia szum pomiaru (różniczkowanie drgającego odczytu czujnika
  daje szpilki). Dlatego człony D są zwykle filtrowane, małe albo jedno i drugie
  — i dlatego zaszumiony pomiar fazy sprawia, że strojenie z dużym udziałem D
  pogarsza, a nie poprawia wynik.
- W algorytmach PLL (4/5/7) pozycja `Kd` działa na skumulowaną *fazę*, a nie na
  surową pochodną — ta sama rola tłumienia, inaczej zrealizowana. Nie daj się
  zmylić literze; myśl o nim jako o „pokrętle tłumienia”.

### B.5 Trzy litery w jednej tabeli

| Pokrętło | Reaguje na | Usuwa | Za dużo → | Za mało → |
|---|---|---|---|---|
| **P** | uchyb w tej chwili | ospałość | przeregulowanie, szybkie oscylacje | dojście trwa w nieskończoność |
| **I** | uchyb skumulowany w czasie | stały uchyb (droop) | powolne kołysanie (jo-jo), nasycenie integratora | ustala się w pobliżu celu, ale nigdy na nim |
| **D** | szybkość zmian uchybu | przeregulowanie (tłumienie) | nerwowe drgania za szumem | przeregulowanie i dzwonienie |

### B.6 Gdzie są pokrętła w tym firmware'ze

| Czym kręcisz | Gdzie | Którą literą jest to naprawdę |
|---|---|---|
| `KP n val` / `KI` / `KD` / `IL n val` | algorytmy 3–9 (zakładka **PID algo 3-9** w tunerze) | dosłownie P, I, D i ograniczenie integratora |
| `AQP…AQL`, `DPP…DPL`, `LKP…LKL` | trzy stopnie algorytmu 10 (zakładka **LTIC**) | pełny zestaw PID dla każdego stopnia — pętla sama zmienia nastawy w miarę ustalania się |
| `LG` / `LD` / `LTC` | algorytm 11 (zakładka **LTIC-Lars**) | wzmocnienie (jak mocno), tłumienie (jak się ustala), stała czasowa (jak cierpliwie) — te same trzy pokrętła w wersji Larsa |
| `MG` i limity | algorytm 12 (zakładka **Multi-level**) | w ogóle nie PID — zob. niżej |

Algorytm 12 zasługuje na jeden uczciwy akapit: **nie ma członów P, I ani D**.
Zamiast stałych wzmocnień za każdym razem zadaje pytanie: „jak duży jest uchyb
i jak długo uśredniałem, żeby to wykazać?”, i odpowiednio do tego dobiera
korektę — duże uchyby są usuwane szybko i zdecydowanie, małe — powoli
i łagodnie. To ta sama fizyka z wbudowanym strojeniem, dlatego jedynymi ręcznymi
pokrętłami są wzmocnienie (`MG`, które `CT` i tak mierzy za Ciebie) oraz limity
decydujące o tym, co uznaje się za „duże”.

### B.7 Po co jest `CT` — problem miarki

Nastawy PID wyraża się w jednostkach „kroki PWM na herc uchybu”. Ale jeden krok
PWM odpowiada *innej liczbie herców w każdym egzemplarzu oscylatora* — 0,32 mHz
w jednym z Vectronów autora, prawie siedem razy mniej w konstrukcji z wąskim
zakresem EFC. Bez pomiaru Twojego oscylatora to samo `Kp = 1000` jest delikatnym
muśnięciem na jednej płytce i gwałtownym pchnięciem na innej. **`CT` mierzy, jak
częstotliwość Twojego oscylatora zależy od napięcia sterującego, i odpowiednio
przeskalowuje każde wzmocnienie**, dzięki czemu dostarczone nastawy oznaczają
fizycznie to samo w każdym urządzeniu. Dlatego kolejność kalibracji w tej
instrukcji jest nienaruszalna: najpierw `CT`, potem `LC`, a strojenie (jeśli
w ogóle) na końcu.

### B.8 Dziesięć praktycznych zasad

1. Wykonaj `CT` i `LC`, zanim dotkniesz jakiegokolwiek wzmocnienia. W większości
   przypadków na tym strojenie się kończy.
2. Zmieniaj **jedno** pokrętło naraz.
3. Zmniejszaj o połowę albo podwajaj — nigdy ×10. Strojenie pętli reaguje na
   proporcje, a nie na różnice.
4. Daj każdej zmianie godzinę. Te pętle uśredniają w skali minut; ocenianie
   zmiany po trzydziestu sekundach to jak czytanie książki po jednej literze.
5. W razie wątpliwości wybierz **wolniejsze** działanie (większe `LTC`, mniejsze
   wzmocnienia). Wolna pętla jest po prostu mało efektowna; szybka —
   niestabilna.
6. Oscylacje → najpierw zmniejsz P, potem I.
7. Uchyb, który nigdy do końca nie znika → więcej I — albo, co bardziej
   prawdopodobne, pominąłeś `CT`.
8. Wyjście wyraźnie podąża za szumem GPS → wolniejsza pętla, `SAW 1`, lepszy
   widok nieba dla anteny. Nie większe tłumienie.
9. `ES` po każdej sesji; `ER` odwraca skutki nieudanego popołudnia
   eksperymentów.
10. Jeśli pętla walczy z Tobą przez cały dzień, zanim zaczniesz stroić,
    podejrzewaj sprzęt: widok nieba z anteny, temperaturę (grzejniki, drzwi,
    nasłonecznienie), połączenia EFC. Pętle w tym firmware'ze trudno zepsuć,
    a łatwo je obwinić.

---

## Aneks C — Słowniczek

Pojęcia, które pojawiają się w całej tej instrukcji, w telemetrii i w liście
zmian — w znaczeniu, w jakim używa ich ten projekt. Słowniczek zaproponował Alan
Cashin, który zwrócił uwagę, że połowa z nich gdzie indziej jest używana w innym
znaczeniu.

| Pojęcie | Znaczenie w tym projekcie |
|---|---|
| **ADEV** | Odchylenie Allana — standardowa miara stabilności oscylatora: jak bardzo zmienia się względna częstotliwość między sąsiednimi oknami uśredniania o długości τ. Czytaj to jako „przy 100 s ten zegar jest dokładny do 1e-11”. |
| **ACQ / DPLL / LOCK** | Trzy stany algorytmu 10. ACQ za pomocą licznika doprowadza częstotliwość w pobliże wartości docelowej; DPLL szybko ustala fazę i częstotliwość; LOCK koryguje rzadko i w wąskim paśmie, dążąc do minimalnego błędu. |
| **BBR** | Podtrzymywana bateryjnie pamięć RAM w module GNSS — przechowuje zapisaną konfigurację odbiornika przy zaniku zasilania, jeśli moduł ma ogniwo podtrzymujące. |
| **DAC** | Przetwornik cyfrowo-analogowy: element zamieniający liczbę na napięcie sterujące. W tej konstrukcji zwykle nie jest to w ogóle układ scalony — zob. PWM i dithering. |
| **kod DAC / LSB** | Liczba zapisywana na wyjście napięcia sterującego i jej najmniejszy krok. Wszystkie wzmocnienia podaje się tu na LSB, bo to najmniejsza zmiana, jaką pętla może wykonać. |
| **dithering** | Celowe zmienianie młodszych bitów wypełnienia PWM z okresu na okres, tak by *średnia* wypadła między dwoma krokami sprzętowymi. 13 bitów sprzętowych odtwarzanych według tablicy o 2048 pozycjach daje ok. 24 bity efektywne. |
| **EFC** | Elektroniczne przestrajanie częstotliwości (electronic frequency control) — wejście strojenia OCXO. Na wejściu wolty, na wyjściu herce. |
| **holdover** | Tryb podtrzymania, praca bez GPS: pętla przestaje korygować, a OCXO pracuje swobodnie przy ostatnim napięciu sterującym — chyba że steruje nim model holdoveru (algorytmy 10–13, od buildu 72: Część 4.7). |
| **LTIC** | Licznik odcinków czasu Larsa (Lars' time-interval counter) — detektor fazy z rampą na PA1 (kondensator ładowany między zboczem PPS a zboczem podzielonego sygnału OCXO). Samo „TIC” oznacza ten sam detektor. |
| **NMEA** | Zdania tekstowe wysyłane przez moduł GNSS (`$GPRMC,…`): pozycja, czas, liczba satelitów — wszystko oprócz konfiguracji binarnej. |
| **OCXO** | Generator kwarcowy z termostatem (oven-controlled crystal oscillator): kwarc utrzymywany w stałej temperaturze — dlatego jest stabilny i dlatego wymaga nagrzania. |
| **picDIV** | Niewielki dzielnik, który z 10 MHz wytwarza zbocze 1 Hz dla detektora fazy. Trzeba go *uzbroić* (ponownie zsynchronizować), aby jego zbocze wypadało blisko PPS. |
| **PID / PI** | Regulator: **P** reaguje na bieżący uchyb, **I** na uchyb skumulowany, **D** na szybkość jego zmian. Większość tutejszych pętli to regulatory PI — zob. Aneks B. |
| **PPS** | Wyjście odbiornika GNSS dające jeden impuls na sekundę — wzorzec czasu, względem którego mierzy się wszystko inne. |
| **PWM** | Modulacja szerokości impulsów: przebieg prostokątny, którego współczynnik wypełnienia po filtrze RC staje się napięciem sterującym. Tani, a z ditheringiem lepszy od większości scalonych przetworników DAC. |
| **qErr / piła** | Własne oszacowanie odbiornika, w pikosekundach, o ile jego zbocze PPS odbiega od prawdziwego czasu. Odbiorniki czasowe je podają (`UBX-TIM-TP`); jego uwzględnienie usuwa błąd w kształcie piły. |
| **survey-in** | Długotrwały pomiar własnej pozycji przez odbiornik czasowy, po którym odbiornik przyjmuje tę pozycję jako stałą i całą moc obliczeniową poświęca wyznaczaniu *czasu*. |
| **Time Mode** | Stan, w który odbiornik czasowy przechodzi po survey-in: pozycja ustalona, praca zoptymalizowana pod kątem czasu. Wyświetlacz pokazuje `HDOP:TIME`. |
| **trend** | Czteroznakowe słowo w telemetrii i na wyświetlaczu, określające, co pętla robi w danej chwili: `ACQ`, `DPLL`, `LOCK`, `CORR`, `ZC`, `NOPH`, … |
| **Vctl / Vphase** | Vctl to napięcie sterujące podawane *do* oscylatora; Vphase to napięcie detektora, *wracające* z pomiaru fazy. Dwa różne piny, łatwo je pomylić. |
| **ZC** | Kasowanie przy przejściu przez zero (zero-crossing, algorytm 12): usunięcie zamierzonego przestrojenia dokładnie w chwili, gdy faza przechodzi przez zero, dzięki czemu poprawne są jednocześnie i częstotliwość, i faza. |

## Aneks D — Filtr Kalmana w prostych słowach

Część 4.6 opisuje algorytm 13 od strony pokręteł; ten aneks — od strony
intuicji. Bez wzorów — tylko kilka obrazów.

### D.1 Trzy przekonania i ołówek do każdego

Filtr ma trzy przekonania: **o ile przesunięta jest faza oscylatora** (w
nanosekundach), **jak szybko to przesunięcie rośnie** (w pikosekundach na
sekundę) i **jak sam ten dryf zmienia się z wiekiem** (starzenie). Z każdym
przekonaniem wiąże się też **grubość ołówka**: przedział, o którym filtr wie, że
go nie zna. „Faza = 2 ns ± 1 ns” oznacza: pewność do jednej nanosekundy —
a w ciągu nocy ta pewność sama rośnie i maleje.

Ołówki to połowa filtru. Gdy nadchodzi pomiar, przekonanie przesuwa się **w jego
stronę, ale tylko na tyle, na ile pozwala grubość ołówka pomiaru w porównaniu
z grubością ołówka samego przekonania**. Pewny pomiar wobec niepewnego
przekonania — duży krok. Niepewny pomiar wobec pewnego przekonania — lekkie
przesunięcie. To cały „filtr Kalmana”: przekonanie z wagami, odnawiane co
sekundę.

### D.2 Dwaj świadkowie

- **Detektor fazy** dostarcza świeżych danych, ale jest gadatliwy: co sekundę
  podaje fazę z szumem ~2,5 ns, a do tego jego zero samo błądzi (~2,6 ns w skali
  ~45 s). Filtr sam mierzy ten szum — z różnic między kolejnymi odczytami —
  i nazywa go R.
- **Licznik TIM2** jest rzetelny, ale mało dokładny: podaje częstotliwość
  z precyzją, która staje się użyteczna dopiero po stu sekundach. Milknie jednak
  tylko wtedy, gdy milknie wszystko — i to on utrzymuje pętlę przy życiu, gdy
  detektor przestaje widzieć.

Krótko mówiąc: w skali sekund decyduje oscylator, w skali miesięcy GPS, a filtr
**co sekundę od nowa** dobiera proporcje — zamiast raz na zawsze, jak stała
czasowa algorytmu 11.

### D.3 Rozumienie i ręce: KT i KC

Od buildu 36 są to dwa osobne pokrętła i warto rozumieć różnicę:

- **KT** to cierpliwość **rozumienia**: jak szeroko w czasie filtr rozkłada
  swoje przekonanie i jak szybko wolno mu wyciągać wnioski (wyznacza też górną
  granicę adaptacji Q — filtr nie może działać szybciej niż jego horyzont).
- **KC** to szybkość **rąk**: skoro filtr już *wie*, że faza jest o 5 ns za
  daleko — w jakim czasie ma to zniwelować? Domyślnie KT/3 (w buildach 61–67
  KT/6), ale dopiero **po pierwszym ustaleniu się pętli**: po zimnym starcie
  pętla wchodzi w pasmo w łagodnym tempie KT (od buildu 67 KT najwyżej 100 s),
  a szybkie ręce włączają się same, gdy pojawi się coś, co trzeba szybko
  zniwelować. Szybsze ręce oznaczają mniejszy *zapisany* błąd fazy (ADEV lepsze
  o ~23% dla średnich tau), ale większy dithering DAC — to koszt, a nie darmowy
  zysk.
- **KF** to ręce **w pośpiechu**: gdy coś mocno wytrąci fazę — spadek napięcia
  zasilania, skok częstotliwości kwarcu — niwelują ją w 16 s, dopóki przez dwie
  minuty nie pozostanie na miejscu, a potem wracają do KC (build 69).
  W spokojnej pracy ten tryb się nie włącza.

### D.4 Zdrowy sceptycyzm, czyli co filtr robi, gdy coś idzie nie tak

- **Bramka 4σ.** Odczyt zbyt odległy od własnych przewidywań filtru jest
  odrzucany — pojedyncze i podwójne odrzucenia przy zdarzeniach GPS są normalne
  (noc z buildem 42: 320 odrzuceń w ciągu 20 godzin, najdłuższa seria — dwa).
  Dziesięć z rzędu i bramka ustępuje: błędny jest stan, a nie dane.
- **Test wiarygodności.** Faza i częstotliwość to ten sam spektakl oglądany
  z dwóch stron: jeśli licznik pokazuje odchyłkę częstotliwości, faza *musi* się
  zmieniać. Detektor, którego odczyt się nie zmienia, choć powinien — kłamie.
  Test pomija wahania mniejsze niż rozdzielczość samego licznika (żeby nie
  skazać zdrowego detektora z powodu szumu samego wzorca) i sprawdza, co
  częstotliwość robi *teraz*: średnia licznika jest opóźniona nawet o sto
  sekund, więc pętla dolicza do niej korekty wykonane od tamtej chwili (build 65
  — wcześniej dochodzenie mogło skazać zdrowy detektor za ruch sprzed
  pięćdziesięciu sekund). Skazany detektor odzyskuje głos po pół godzinie albo
  przy najbliższym uzbrojeniu, jeśli jego odczyt skoczy razem z dzielnikiem,
  czego zamrożony detektor nie potrafi.
- **Cisza po uzbrojeniu.** Uzbrojenie dzielnika zatrzymuje go na sekundę,
  a rampa jest nadal próbkowana i pokazuje wtedy górną szynę (~1400 ns — wygląda
  to jak faza, ale nią nie jest). Przez cztery sekundy po uzbrojeniu filtr po
  prostu nie słyszy słowa „faza”. Cztery sekundy `NOPH` zaraz po `ARM` w logu to
  oznaka zdrowia, a nie usterka.
- **Bez odczytu nie ma fazy.** Po restarcie albo uzbrojeniu, a także po
  dziesięciu sekundach bez odczytu, filtr nie utrzymuje własnej fazy: steruje
  wyłącznie na podstawie częstotliwości, dopóki detektor znowu nie zacznie
  podawać odczytów w paśmie. Do buildu 65 filtr utrzymywał fazę zbudowaną
  z własnej estymaty częstotliwości i sterował tak, by ją wyzerować; 07.10, przy
  starcie z odchyłką 0,48 Hz i detektorze w nasyceniu, odepchnęło to oscylator
  o 0,8 Hz w drugą stronę. Gdy nie ma fazy, odczyt licznika odrzucony dziesięć
  razy z rzędu jest przyjmowany, a nie obcinany — skoro nie ma innych danych,
  odczyt, który uparcie się nie zgadza, ma raczej rację niż filtr.
- **Poniżej okna.** Okno detektora to ±0,55 zakresu zmierzonego przez `LC` wokół
  jego zera i wyświetlacz się go trzyma. Algorytm 13 odczytuje też wartości
  poniżej okna, do 0,9 zakresu (nigdy poniżej 0,15 V): tam rampa RC jest
  najbardziej stroma i nadal jednoznaczna, i właśnie tam trafia dzielnik po
  uzbrojeniu. Taki odczyt jest traktowany jako piętnaście razy bardziej
  zaszumiony niż odczyt przy zerze (build 66 — wcześniej lądowanie poniżej okna
  nie dawało żadnego odczytu, a ponowne uzbrojenie trafia tam, gdzie
  poprzednie).
- **Brzegi ważą mniej.** Odczyt położony dalej niż o ćwierć pasma od zera jest
  traktowany jako tym bardziej zaszumiony, im dalej leży — na brzegu pasma
  dziesięć razy (build 66): tam detektor bardziej szumi, a jego odczyt z prostej
  jest mniej wiarygodny, i dwa odczyty różniące się o 19 ns tuż po lądowaniu
  zostały kiedyś uznane za nachylenie 17 ns/s. Zsynchronizowana pętla tego nie
  odczuwa: zaczyna się to poza pasmem wyznaczonym przez `LAT`.
- **Powtórzony odczyt.** Gdy firmware nie zdoła odczytać serii w chwili zbocza,
  publikuje ponownie poprzedni odczyt, a trend pokazuje `KEPT`: filtr nie bierze
  z niego fazy, ale nie jest to też przerwa w danych. Przy synchronizacji zdarza
  się to raz na tysiąc sekund; w trakcie dochodzenia normą jest co trzecia
  sekunda.
- **Cisza TIM2 po restarcie.** Przez pierwsze sto sekund 100-sekundowa średnia
  licznika zawiera jeszcze nagrzewanie oscylatora; filtr czeka na czysty pomiar,
  zamiast wierzyć historii.

### D.5 Jak wygląda dobra noc

Trend `KAL` przez ~99% czasu. Pojedyncze `REJ` przy zdarzeniach GPS. `NOPH`
tylko przez cztery sekundy po `ARM`, `KEPT` mniej więcej raz na tysiąc sekund. R
utrzymuje się na poziomie ~1,3 ns na płytce autora (noc z buildem 64;
w starszych nocnych pomiarach na stanowisku ~2,9), `sig` ~1 ns. Przy Q widać
`[at ceiling]` — na tym stanowisku mikrozdarzenia GPS przez całą noc podnoszą
adaptację, więc Q spędza ją przy ograniczeniu; to właściwość nieba, a nie
usterka. `KL` po nocy dodaje współczynnik adaptacji oraz minimum i maksimum Q
(`lo..hi`) — widać z nich, czy Q choć raz odeszło od ograniczenia.

### D.6 Kiedy niczego nie zmieniać

Domyślne wartości KR/KQ/KT/KC są **mierzone na samej płytce** — R z jej
detektora, Q z jej oscylatora, reszta z horyzontów. Ustawianie wartości na
sztywno (`KR` na poziomie białego szumu, `KQ` na wartości początkowej) służy
eksperymentom porównawczym, a nie codziennej pracy: każde takie ustawienie mówi
filtrowi, że wiesz lepiej niż płytka — a płytka zwykle nie kłamie. Jeśli chcesz
sprawdzić, *czy* filtr ma rację, najlepszym pojedynczym nawykiem pozostaje:
`KL`, `SW`, godzinny log — oraz Aneks A, żeby wiedzieć, na co patrzeć.

## Aneks E — Ściąga: polecenia, komunikaty, diody LED

Wszystko w jednym miejscu, do pracy przy stanowisku. Każdy wiersz jest krótki;
pełny opis jest w części, do której odsyła, a Część 7 opisuje wszystkie
polecenia w całości.

### E.1 Polecenia

Port szeregowy 115200 bodów, wielkość liter bez znaczenia, każdy wiersz
zatwierdza się klawiszem Enter; wiersz jest obcinany po 63 znakach. Argument
w `[ ]` można pominąć: ustawienie wpisane bez argumentu pokazuje bieżącą wartość
(poza `SP`, zob. jego wiersz). **Jak zapisać** mówi, co utrwala zmianę po
restarcie: **auto** = zapisuje się samoczynnie; **ES …** = utrwala ją ten zapis
(samo `ES` zapisuje wszystko); **nie** = nigdy nie jest zapisywane, po restarcie
przepada; **—** = czynność albo raport. Tryb testowy (4.10) odrzuca każde
polecenie, które zapisałoby coś do pamięci flash, a także kalibracje.

**Ogólne**

| Polecenie | Co robi | Jak zapisać |
|---|---|---|
| `V` | wersja, autorzy, CRC-32 działającego obrazu | — |
| `H` / `?` | lista poleceń · `H TZ` strona o strefach czasowych | — |
| `SW` | stosy, sterta, czas pracy, ppm MCU, obciążenie CPU przez każde zadanie | — |
| `TL 0\|1` | obciążenie CPU przez każde zadanie w wierszu telemetrii | nie |
| `RB` | ciepły restart — niezapisane zmiany przepadają | — |
| `CR YES` | zimny restart: kasuje ustawienia i wyuczone dane | — |
| `RUN` | tylko gdy płytkę zatrzymało nieudane sprawdzenie pamięci flash: uruchamia ją mimo to (2.6) | — |

**Raport i tryb pracy**

| Polecenie | Co robi | Jak zapisać |
|---|---|---|
| `RH` / `RD` | raport czytelny dla człowieka (potrzebuje go tuner) / rozdzielany tabulatorami | nie |
| `RP` / `RR` | wstrzymanie / wznowienie raportu | nie |
| `F` | czyści uśrednienia częstotliwości | — |
| `CS` | statystyka korekt z ostatnich 100 … 100k korekt | — |
| `T [0\|1\|baud]` | tunel GPS na USB dla u-center: 1 albo 4800..921600 bodów go otwiera, 0 zamyka | — |
| `MH` / `MD` | ręczny holdover / z powrotem dyscyplinowanie | nie |
| `TEST [ON\|OFF]` | tryb testowy: pętla wyłączona, DAC ręcznie, bez zapisów do pamięci flash (4.10) | nie |

**Wyjście (DAC)**

| Polecenie | Co robi | Jak zapisać |
|---|---|---|
| `SP [n]` | ustawia kod DAC 1..65535; samo `SP` ustawia domyślny 32767 | ES ALGO |
| `up1` `up10` / `dp1` `dp10` | kod +1, +10 / −1, −10 (nie w trakcie kalibracji) | ES ALGO |
| `DAC [PWM\|DITH\|EXT]` | raport ze sprawdzeniem Vctl albo wybór ścieżki wyjściowej | ES ALGO |
| `DV [v]` | napięcie przy pełnym kodzie, 2,50..5,50 (3.30 PWM, 4.096 AD5680) | auto |
| `AV [x]` | stopień podziału dzielnika przed wejściem ADC, 1,00..10,00 | auto |
| `VS [VCC\|VREF]` | co zasila dzielnik na PA0 | auto |
| `SPAN [CLR FULL\|REDUCED]` | zworka zakresu (PB14): K i zero dla każdej pozycji; `CLR` zapomina jedną | auto |
| `BL [%]` | podświetlenie TFT 30..100 % (kompilacje z TFT) | auto |

**Kalibracja**

| Polecenie | Co robi | Jak zapisać |
|---|---|---|
| `C` | stare dwupunktowe centrowanie kodu, ok. 2 min | — |
| `CT` | mierzy K i stroi wszystkie pętle, ok. 3 min (+8 przy małym K) — jako pierwsze | auto |
| `LC` | kalibruje detektor fazy, ok. 5 min — jako drugie | auto po PASS |
| `AP` | ręczne uzbrojenie picDIV (algorytmy 10–13 robią to same) | — |
| `ACG g [cap]` | siła centrowania ACQ: 50..20000 LSB/V, największy krok 5..1000 LSB | ES LTIC |

**Algorytm, klasyczne PID, uczenie**

| Polecenie | Co robi | Jak zapisać |
|---|---|---|
| `LA [n]` | algorytm pętli, 0..13 (12 i 13 wymagają detektora LTIC) | ES ALGO |
| `LP [n]` | lista parametrów PID algorytmu n, 0..9 (bez argumentu: bieżącego) | — |
| `KP` `KI` `KD n val` | wzmocnienia algorytmów 3..7 | ES PID |
| `IL n val` | ogranicznik całkowania algorytmów 3..9 | ES PID |
| `BC [v]` / `BS [v]` | algorytm 8: punkt przejścia / skala mieszania, 0,0001..1,0 Hz | ES PID |
| `NS [n]` | algorytm 9: największy krok, 1..10000 LSB | ES PID |
| `LRN 0\|1\|R` | samouczenie algorytmów 3–10: wyłączone / włączone / powrót do teorii | ES FLAGS · `R` auto |
| `SAW 0\|1` | korekcja piłokształtna (qErr) | ES FLAGS |
| `WU 0\|1` | nagrzewanie OCXO przy starcie | auto |
| `SPL 0\|1` | animacja przy starcie | auto |

**LTIC (algorytm 10; 4.3)**

| Polecenie | Co robi | Jak zapisać |
|---|---|---|
| `LL` | lista parametrów i stanu LTIC | — |
| `LNV` `LZO` `LRN [v]` | detektor: ns na wolt, przesunięcie zera w V, zakres w ns (od 2) — mierzy je `LC` | ES LTIC |
| `LAT` `LDT` `LIV [v]` | próg ACQ (ns), próg DPLL→LOCK, odstęp korekt LOCK 1..600 s | ES LTIC |
| `AQP` `AQI` `AQD` `AQL` | etap ACQ: Kp, Ki, Kd, ogranicznik I (Ki i Kd są zapisywane, ale nieużywane) | ES LTIC |
| `DPP` `DPI` `DPD` `DPL` | etap DPLL: Kp, Ki, Kd, ogranicznik I | ES LTIC |
| `LKP` `LKI` `LKD` `LKL` | etap LOCK: Kp, Ki, Kd, ogranicznik I | ES LTIC |
| `LPOL [-1\|0\|1]` | biegunowość DAC→faza; 0 = nieustawiona, pętla czeka | ES LTIC |
| `LCV [V]` | cel centrowania ACQ, 0..3,3 V (0 = środek zakresu) | ES LTIC |
| `FA` `FAD` `FAL n` | okno tłumienia 10, 100 albo 1000 s: oba etapy / DPLL / LOCK | ES LTIC |
| `LRM [0\|1]` | odczyt paczki pomiarów detektora: 1 = prosta przy zboczu, 0 = mediana | nie |
| `LB` | liczniki detektora od startu i ostatnia paczka pomiarów | — |

**LTIC-Lars (algorytm 11; 4.4)**

| Polecenie | Co robi | Jak zapisać |
|---|---|---|
| `LG [v]` | wzmocnienie, 0..10000 (0 = z `CT`) | ES LTIC |
| `LD [v]` | tłumienie, 0..1000 | ES LTIC |
| `LTC [s]` | stała czasowa, 1..600 s | ES LTIC |
| `LFD [n]` | dzielnik filtru wstępnego, 1..100 | ES LTIC |
| `LTO [V]` | cel fazy, 0..3,300 V | ES LTIC |
| `LPL [ns]` | okno zatrzaśnięcia, 1..10000 ns | ES LTIC |
| `LPF [n]` | współczynnik zatrzaśnięcia: okno trwa LPF × LTC, 1..100 | ES LTIC |
| `LTK [v]` | kompensacja temperatury, ±32000 (0 = wyłączona) | ES LTIC |
| `LTR [V]` | punkt odniesienia temperatury, 0..3,300 V | ES LTIC |

**Akumulator wielopoziomowy (algorytm 12; 4.5)**

| Polecenie | Co robi | Jak zapisać |
|---|---|---|
| `ML` | lista parametrów algorytmu 12 | — |
| `MG [v]` | wzmocnienie, 0..10000 LSB/ns (0 = z `CT`) | ES ALGO |
| `MR [n]` | poziom, na którym korekta jest wymuszana, 0..10 | ES ALGO |
| `MM [0\|1]` | korekty: 1 = łagodne, rozłożone w czasie; 0 = pierwotne | ES ALGO |
| `MLP <n> [ns]` | zapisany próg fazy poziomu n (0..10), używany przy `MF 1` | ES ALGO |
| `MF [0-3]` | skąd biorą się progi: wzór, zapisane, wzór z sigmą, zmierzone | ES ALGO |
| `MFT [s]` | dla `MF 3`: docelowy czas między korektami, 0 (= 3600) albo 2048..65535 s | ES ALGO |

**Kalman (algorytm 13; 4.6)**

| Polecenie | Co robi | Jak zapisać |
|---|---|---|
| `KL` | lista stanu filtru i tego, co zmierzył | — |
| `KR [ns]` | szum pomiaru, 0..1000 ns (0 = mierzony) | auto |
| `KQ [v]` | szum procesu, 0..1 (0 = dopasowywany) | auto |
| `KT [s]` | horyzont estymatora, 10..10000 s | auto |
| `KC [s]` | horyzont regulatora, 10..10000 s (0 = KT/3) | auto |
| `KF [s]` | horyzont na czas zakłócenia, 10..250 s (0 = wyłączony) | auto |

**Model holdoveru i odbiornik (4.7, 4.8)**

| Polecenie | Co robi | Jak zapisać |
|---|---|---|
| `HM` | raport modelu holdoveru | — |
| `HM 0\|1\|2` | sterowanie wyłączone / automatyczne / włączone | auto |
| `HM X BMP\|AHT\|INA\|LM75\|OFF` | drugie wejście (X, P, A, TAU i MEM zaczynają uczenie od nowa) | auto |
| `HM P 0\|1` / `HM A 0\|1` | składnik ciśnienia / starzenia | auto |
| `HM TAU <min>` / `HM MEM <h>` | opóźnienie wejść 10..720 min / pamięć 12..240 h | auto |
| `HM RESET` | zaczyna uczenie od nowa | — |
| `GI [0\|ANT JAM SPOOF\|ALL]` | raport integralności; usterki, które wywołują holdover | auto |
| `GE [deg\|OFF]` | maska elewacji, 0..60° | auto |
| `GC [dBHz\|OFF]` | próg C/N0 dla każdego satelity, 1..50 dBHz | auto |
| `CD [ns [user]\|OFF]` | opóźnienie kabla antenowego ±20000 ns, opóźnienie użytkownika ±1000000 ns | auto |
| `GNSS [list\|OFF]` | konstelacje: GPS GAL GLO BDS QZSS SBAS (GPS zawsze zostaje) | auto |
| `GSIG [L1\|L1L2\|L1L5\|list\|OFF]` | sygnały F9; L1 każdego systemu zawsze zostaje (build 75) | auto |
| `GR [HOT\|WARM\|COLD]` | restart odbiornika i ponowne ustawienie (bez argumentu HOT) | — |
| `SV 0\|1` | survey-in w odbiorniku czasowym (kompilacje z odbiornikiem czasowym) | auto |
| `SVT [s\|DEF]` / `SVA [m\|DEF]` | survey-in: najkrótszy czas 10..86400 s / dokładność 0,01..100 m (kompilacje z odbiornikiem czasowym) | auto |

**Czas i czujniki**

| Polecenie | Co robi | Jak zapisać |
|---|---|---|
| `TZ [zone\|rule]` | strefa czasowa z czasem letnim, np. `TZ Adelaide` (`H TZ`) | auto |
| `TO <h[:mm]\|A>` | stałe przesunięcie względem UTC albo `A` = z pozycji (reguła UE) | auto |
| `LT 0\|1` | czas UTC / lokalny | auto |
| `PO <Pa>` | przesunięcie ciśnienia, −5000..5000 Pa | auto |
| `AO <m>` | przesunięcie wysokości, −3000..3000 m | auto |

**Zapis i flash ring (Część 9)**

| Polecenie | Co robi | Jak zapisać |
|---|---|---|
| `ES [grp]` | zapisuje wszystko albo jedną grupę: TZ PID LTIC FLAGS ALGO PO HM GNSS | — |
| `ER` | przywraca zapisane ustawienia (cofa niezapisane zmiany) | — |
| `EE` | kasuje ustawienia — wartości domyślne od następnego startu | — |
| `EB` | wypisuje zapisany rekord, jako kopię zapasową | — |
| `EL <off> <hex>` … `EL END <len> <crc32>` | odtwarza rekord wypisany przez `EB` | — |
| `EW` | zużycie pamięci flash | — |
| `FR` | stan flash ringu | — |

### E.2 Co płytka mówi sama

Te wiersze pojawiają się bez żadnego polecenia. `…` oznacza to, co się zmienia;
`·` rozdziela wiersze jednego rodzaju. To własne słowa firmware'u, więc we
wszystkich językach tej instrukcji są po angielsku. Cały start płytki omawia
Część 3.1.

**Start**

| Komunikat | Znaczenie · co zrobić |
|---|---|
| `Reset cause: …` | dlaczego układ się zrestartował: `POWER-ON/BROWN-OUT` zasilanie, `PIN/NRST` przycisk albo programator, `SOFTWARE` `RB` albo wgranie programu, `…-WDG` watchdog (żaden tu nie działa: błąd) |
| `-> supply dipped: check the 3V3 rail under load` | po resecie przy włączeniu zasilania: zwykłe po włączeniu; jeśli płytka nie była wyłączana, zapadło się napięcie 3V3 — popraw zasilanie |
| `WARNING: built without float printf - …` | skompilowano bez Tools → C Runtime Library → **Newlib Nano + Float Printf/Scanf** (1.6): `LB`, `CS`, `KR`/`KQ` i raport filtru Kalmana wypisują puste miejsca. Ustaw to, skompiluj i wgraj ponownie (build 79) |
| `Flash check: OK - image CRC32 …, as recorded after the upload` | program jest tym, który wgrano |
| `Flash check: first boot after an upload - CRC32 … recorded` | zwykłe, raz po każdym wgraniu |
| `Flash check: not done - …` | sprawdzenie nie mogło się odbyć (przyczyna dalej w wierszu); płytka startuje jak zwykle |
| `FLASH CHECK FAILED - THE FIRMWARE HAS STOPPED` | program zmienił się od wgrania; komunikat co 15 s, niebieska dioda szybko miga. Wgraj program ponownie (ustawienia zostają) albo wpisz `RUN`, by go uruchomić na własne ryzyko (2.6) |
| `Flash check: RUN - starting a firmware that failed its flash check` | wpisano `RUN` |
| `image CRC32 … (… bytes of flash)` · `image CRC32 unavailable (linker symbols absent)` | w nagłówku: CRC działającego obrazu (1.8) · w tej kompilacji go nie ma |
| `Flash ring: sector 7 ready` · `Flash ring: sector 7 blank/formatted (defaults)` | magazyn ustawień jest na miejscu · nowy albo wyczyszczony (zwykłe przy pierwszym wgraniu) |
| `Settings: recalled from flash ring` · `Settings: none stored (compile-time defaults)` | Twoje ustawienia wczytane · niczego jeszcze nie zapisano (Część 3) |
| `Kalman: KR/KQ/KT recalled from flash ring` | ustawienia algorytmu 13 wczytane |
| `Live store: LRN + LC applied from flash ring` | wyuczone dane i ostatni punkt pracy wczytane |
| `Initial PWM=… algo=… time_offset_min=…` | kod, algorytm i przesunięcie czasu, z którymi płytka startuje |
| `HW: control-voltage output failed to start` | nie ruszył AD5680 albo układ ditheringu — sprawdź opcje wyjścia w `gpsdo_config.h` i połączenia |
| `Hardware configured, creating RTOS objects...` · `Timers started` · `Starting FreeRTOS scheduler` | wewnętrzne uruchamianie; zawsze pojawiają się wszystkie trzy |
| `HW: … OK (I2C 0x…)` · `HW: … not found` | czujnik albo wyświetlacz znaleziony albo nie; brakujący jest pomijany, reszta działa |
| `HW: … enabled (…)` | układ, który nie potrafi odpowiedzieć (TM1637, TFT), albo wejście LTIC: wkompilowane, niesprawdzane |
| `HW: OLED 128x64 … init failed (I2C mutex timeout)` · `HW: LCD 20x4 … not found (check I2C addr / wiring)` | wyświetlacz nie wystartował — sprawdź połączenia i adres |
| `TFT: init start (…)` | uruchamianie TFT; jeśli nic po nim nie następuje — połączenia albo `User_Setup.h` (1.4) |
| `TFT: … sprite (…) created` · `TFT: … sprite FAILED — direct-draw fallback` | bufory TFT · brak RAM-u: wolniejsze odświeżanie, nieszkodliwe |

**Odbiornik i survey-in (4.8)**

| Komunikat | Znaczenie · co zrobić |
|---|---|
| `GPS init: probing baud rate...` · `GPS: NMEA traffic at …` · `GPS: UBX traffic at …` · `GPS detected at …` · `No GPS response at …` | szukanie prędkości transmisji odbiornika |
| `GPS baud detect failed, defaulting to 9600` · `GPS: no response to baud probe, defaulting to 9600` | żaden odbiornik nie odpowiedział — najpierw sprawdź jego połączenia i zasilanie |
| `GPS: disabling noisy NMEA at … baud` · `GPS: …/4 NMEA sentences disabled` · `GPS: sending UBX config at … baud` · `GPS init done` | odbiornik jest ustawiany |
| `GPS: attempting upgrade to 38400 baud...` · `GPS: now at 38400 baud` · `GPS: retrying UBX config at 38400` · `GPS: baud switch failed, reverting` | przejście odbiornika na 38400 bodów |
| `GPS: running at … baud (no UBX config)` · `GPS: clone/compatible module — baud probe only, no UBX config` · `GPS init done (no UBX config applied)` | bez ustawiania przez UBX: kompilacja dla klonów (`GPSDO_FAKE_UBLOX`) albo bez `GPSDO_UBX_CONFIG`, albo brak odpowiedzi na próbę — odbiornik pracuje tak jak jest, na NMEA |
| `UBX: sending CFG-NAV5 (stationary mode)...` · `UBX: CFG-NAV5 ACK` · `UBX: CFG-NAV5 (min mask) ACK` | ustawiony model stacjonarny |
| `UBX: CFG-NAV5 … — retrying with dynModel-only mask` · `UBX: minimal mask also …` · `UBX: CFG-NAV5 skipped — firmware may have locked nav config` · `UBX: GPSDO operates normally without stationary mode` · `UBX: NAK received` | odbiornik odrzucił ustawienie; nieszkodliwe, zostaje przy własnym |
| `GPS: UBX-TIM-TP enabled (sawtooth qErr)` · `GPS: TIM-TP enable not ACKed (receiver may lack it)` | `SAW` ma swoje dane · ten odbiornik ich nie daje |
| `GPS: receiver …` · `GPS: no MON-VER answer - the receiver's generation is not known` | co odbiornik mówi o sobie i czy przyjmuje survey-in. Jego nazwa zaczyna wiersze poniżej (`…:`, build 74): `LEA-M8T:`, `ZED-F9T:`, `u-blox 6:`, gdy nie podaje modelu, `GPS:`, gdy nie powiedział, czym jest; do builda 73 wszędzie `LEA-T:` |
| `…: receiver at boot: …` · `…: receiver now: …` | stan survey-in i fixa odbiornika czasowego (nigdy jego pozycja) |
| `…: survey-in limits … s, … mm` | progi nowego survey-in (`SVT`, `SVA`) |
| `…: already in Time Mode … - not restarting it` | zmierzona pozycja przetrwała reset: bez nowego survey-in |
| `…: in Time Mode, but SVT / SVA have changed - a new survey-in to them` · `…: Time Mode off first …` | `GR` po zmianie `SVT` lub `SVA`: survey-in z nowymi limitami mimo Time Mode; F9 jest najpierw wyprowadzany z Time Mode (build 74) |
| `…: starting survey-in (Time Mode)` · `…: survey-in command accepted` · `…: accepted CFG-…` · `…: monitoring via TIM-SVIN` | zaczyna się survey-in; zegar pokazuje `Sur` |
| `…: svin dur=…s acc=…mm valid=… active=…` | postęp survey-in |
| `…: survey-in complete (…) — time-only fix active` | gotowe: Time Mode |
| `…: no new survey-in under way - only the last one's flags; navigation mode (GR to try again)` | survey-in uruchomione w miejsce zakończonego, a przez minutę odbiornik nie pokazał go w toku ani nie wszedł w Time Mode: nawiguje; `GR` próbuje jeszcze raz (build 75) |
| `…: survey-in safety timeout (…) — continuing anyway` | czas minął, zanim osiągnięto dokładność — zwykle słaby widok nieba; płytka pracuje dalej |
| `…: the receiver has stopped its survey-in without a position (at … s)` | odbiornik zrezygnował; płytka ustawia go od nowa (niżej) |
| `…: no TIM-SVIN/NAV-SVIN response — not in survey mode, stopping monitor` · `…: no start command ACKed — module may already be timing` | brak stanu survey-in: odbiornik może już być w Time Mode |
| `…: not a timing receiver - no survey-in is sent to it; navigation mode` · `…: refused, and no survey status from it - not a timing receiver; navigation mode` | odbiornik nawigacyjny: bez survey-in |
| `…: survey-in DISABLED (SV 0) — staying in nav mode` | `SV 0` |
| `Entering tunnel mode...` · `GPS tunnel active on this USB port.` · `T 0, typed here after a second's pause, closes it.` · `Tunnel mode exited.` | `T`: tunel dla u-center, otwarty do `T 0` |
| `GNSS: elevation mask … - set (…)` · `GNSS: C/N0 floor … - set (…)` · `GNSS: antenna cable delay … ns, user delay … ns - set (…)` · `GNSS: systems … - set (…)` · `GNSS: signals … - set (…)` | zapisano ustawienie odbiornika (`GE`, `GC`, `CD`, `GNSS`, `GSIG`; także przy starcie i po restarcie) |
| `GNSS: … - the receiver did not take it` | odrzucone; odbiornik zostaje przy własnym |
| `GNSS: systems … - already what the receiver runs` · `GNSS: signals … - already what the receiver runs` | nic nie wysłano |
| `GNSS: the receiver may restart its tracking for this; a survey-in may start again` | po zmianie konstelacji |
| `GNSS: the receiver restarts its tracking for this; a survey-in may start again` | po zmianie sygnałów (build 75) |
| `GNSS: signals (GSIG) - only a Gen9 receiver has them: nothing sent` · `GNSS: signals (GSIG) - no answer for any of their keys: nothing sent` | `GSIG` na odbiorniku bez kluczy sygnałów |
| `GNSS restart: … start - holdover first` · `GNSS restart: UBX-CFG-RST sent (controlled software reset)` · `GNSS restart: done in … s` | `GR`; pętla w tym czasie jest w holdoverze |
| `GNSS restart: the receiver has taken no UBX command - set up again, not reset` · `… - but the receiver has taken no UBX command since` | odbiornik bez UBX jest tylko ustawiany od nowa |
| `GNSS: the receiver has lost its settings - …` | odbiornik zrestartował się sam, przerwał survey-in albo przez 10 s nie wysłał NMEA |
| `GNSS: setting the receiver up again as at boot - the loop holds over meanwhile` · `GNSS: set up again in … s` | płytka ustawia go od nowa |
| `GNSS: it is set up again once the calibration is over` · `GNSS: it is set up again 10 min after the last time, in … min` | ustawianie czeka |
| `GNSS integrity: … - starts a holdover (GI)` · `GNSS integrity: … - reported only (GI to act on it)` | usterka anteny, krytyczne zagłuszanie albo spoofing; z `GI` wywołuje holdover |
| `GNSS integrity: … - gone for a minute` | usterka minęła |

**Holdover (A.5, 4.7)**

| Komunikat | Znaczenie · co zrobić |
|---|---|
| `GPS fix lost — auto-holdover engaged` · `GPS 1PPS lost — …` · `GNSS receiver restart — …` · `GNSS integrity fault — …` | zniknęło odniesienie; płytka sama przechodzi w holdover |
| `PPS: … interval… not counted since the last report - TIM2 … counts in … ms (expected 10000000 +-500 in about 1000 ms)` | sekundy, których licznik nie mógł użyć, podane przed następnym raportem (tylko `RH`, build 79): jeden długi odcinek = brakowało impulsów; odcinki po ok. 1000 ms z liczbą zliczeń daleką od normy = 10 MHz na wejściu TIM2 (Część 6) |
| `… — manual holdover kept` | to samo podczas `MH` |
| `GPS fix recovered — auto-holdover disengaged` · `GNSS receiver back after the restart — …` · `GNSS integrity fault gone — …` | fix i 10 s nieprzerwanych impulsów: pętla znów przejmuje sterowanie |
| `GPS fix acquired` | pierwszy fix po starcie albo fix, który wrócił podczas `MH` |
| `Holdover: the model steers the DAC (…). Expected time error … at 2 h, … at 24 h (frozen DAC: …)` | ten holdover steruje model holdoveru |
| `Holdover: DAC held where the loop left it (model still learning: … h of 24)` · `Holdover: DAC held where … (model: …)` | DAC zostaje zamrożony; przyczyna jest w nawiasie |
| `expected time error of a frozen DAC on this board: … at 2 h, … at 24 h` | ile według oczekiwań kosztuje tu zamrożony DAC |
| `Holdover …: the model has moved the DAC … LSB; expected time error …` · `Holdover … (DAC held): expected time error …` | co godzinę podczas holdoveru |
| `Holdover over after …: the model moved the DAC … LSB; the loop takes over from there` | koniec sterowanego holdoveru |
| `Holdover model: steering stopped (…); the DAC stays where it is (model move … LSB)` | sterowanie skończyło się wcześniej: inny algorytm, kalibracja, tryb testowy, `HM 0`, skok na wejściu albo DAC przestawiony przez coś innego |
| `Holdover model: learning from scratch (…)` | model zaczyna od nowa: `HM RESET`, zmiana wejść, wczytane ustawienia, zmiana ścieżki DAC, przestawienie zakresu |

**picDIV i pętla (Część 4)**

| Komunikat | Znaczenie · co zrobić |
|---|---|
| `picDIV: armed (output stopped, waiting for 1PPS sync)` · `picDIV: arm released - output syncs on next 1PPS edge` | dzielnik jest ponownie uzbrajany; przerwa w jego wyjściu, około sekundy, jest oczekiwana |
| `picDIV: no GPS fix or no 1PPS - arming deferred until both are back` | uzbrojenie czeka na odniesienie |
| `LTIC: running UNCALIBRATED (run LC). Using nominal V-based phase.` | wykonaj `LC` |
| `LTIC: polarity unset - run 'LPOL -1' (or +1) then 'ES'. Holding.` · `LTIC ACQ: polarity unset — run 'LPOL -1' (or +1) then 'ES'. Holding.` | pętla nie steruje, dopóki nie ustawisz `LPOL` (mierzy ją `LC`) |
| `LTIC: runaway (… Hz, phase railed, not converging) — freezing; check LPOL / re-centre.` | algorytm 10 uciekł i się zatrzymał — najczęściej przez złe `LPOL`: sprawdź je, potem sprowadź kod z powrotem na środek (znajduje go `CT`) |
| `LTIC autotune: lsb/Hz=…  dpll Kd=… Ki=…  acq_thresh=… ns` | `CT` ustawił wzmocnienia algorytmu 10 |
| `MLA: phase not answering corrections - re-arming picDIV` · `KAL: detector not following - re-arming picDIV` | algorytm 12 / 13 sam ponownie uzbraja dzielnik |
| `MLA: MG … LSB/ns disagrees with CT (…) - corrections scale with it. 'MG 0' derives it.` | ręcznie ustawione `MG` jest daleko od tego, co zmierzył `CT` |
| `KAL: from CT/LC  res …` | wartości startowe algorytmu 13, jednorazowo |
| `KAL: disturbance (\|phase\| … ns) - controller … -> … s` · `KAL: calm for … s - controller … -> … s` | zakłócenie: na czas jego trwania krótki horyzont (`KF`), potem powrót |
| `KAL: no evidence either way for 30 min - trusting the detector again` | filtr znów wierzy detektorowi |
| `LOOP: rail to rail with no lock - PWM … -> … in … s (…): diverging, not pulling in. …` | pętla przerzuca się od jednego końca zakresu DAC do drugiego i się nie zatrzaskuje — wiersz mówi, co wypróbować: `CT`, `LPOL` albo `LA 11`, który łapie z daleka |

**Nagrzewanie i kalibracje**

| Komunikat | Znaczenie · co zrobić |
|---|---|
| `OCXO warming up, …s` · `…s remaining` · `OCXO warmup done` | nagrzewanie przy starcie (`WU`); zegar pokazuje `OuP` |
| `Calibration started` · `Vctl=…V, waiting …s` · `f1=…` · `f2=…` · `Calibrated PWM=…` · `Calibration done` · `Tip: arm picDIV (AP) once the loop reports lock` | `C`; zegar pokazuje `CAL` |
| `CT: calibrate + auto-tune started (3 points)` · `CT: PWM=… settle …` · `CT: f…=…` · `CT: K small — second pass, …` · `CT: K=… mHz/LSB  PWM(10MHz)=…` · `CT: new coefficients —` | `CT` w toku; zegar pokazuje `Ctu` |
| `CT: done — coefficients auto-saved to flash ring.` | `CT` skończony i zapisany |
| `CT: done, but the auto-save FAILED — run 'ES PID' manually.` | wykonaj `ES PID` |
| `CT: ERROR no 100 s average - 1PPS missing? Params unchanged.` · `CT: ERROR K out of range (… mHz/LSB) — check GPS fix…` · `CT: ERROR singular fit — aborting, params unchanged` | `CT` się nie udał i niczego nie zmienił — sprawdź fix i 1PPS, potem uruchom go ponownie |
| `CT: the span jumper has just moved - waiting for the switch` · `CT: the span jumper moved during the measurement - discarded, params unchanged` | nie ruszaj zworki zakresu w trakcie `CT` |
| `LC: LTIC self-calibration started` · `LC: arming picDIV…` · `LC: measuring phase rate at PWM …` · `LC: on the ramp — collecting transit.` · `LC: t=…s V=…V n=…` · `LC: ns_per_volt=…` | `LC` w toku; zegar pokazuje `LC` |
| `LC: sweep rate … ns/s over … s, from the counter: …; before the arm … ns/s` · `LC: the counter gave no sweep rate (…) - keeping the one from before the arm, … ns/s` | skąd wzięto szybkość przemiatania: z licznika w trakcie przejścia albo ze 100-sekundowej średniej sprzed uzbrojenia (build 79, 3.3) |
| `LC: sawtooth taken out of the ramp's time axis - … samples, scatter … -> … mV` | rampę dopasowano po usunięciu piły odbiornika (build 79, 3.3) |
| `LC: sawtooth correction off (SAW 0) - ramp fitted as read` · `LC: sweep rate not measured - ramp fitted as read` · `LC: only … of … samples have their qErr - ramp fitted as read` · `LC: the sawtooth correction left more scatter (… -> … mV) - ramp fitted as read` · `LC: the sawtooth-corrected fit failed - ramp fitted as read` | rampę dopasowano tak, jak ją odczytano, jak do buildu 78; wiersz mówi dlaczego |
| `LC: PASSED — clean ramp transit at a measured rate; auto-saved to flash ring.` | `LC` skończony i zapisany |
| `LC: WEAK result — …check detector/RC, then re-run LC (not auto-saved).` | wynik wątpliwy i niezapisany — sprawdź detektor, uruchom `LC` ponownie |
| `LC: ERROR no GPS fix or no 1PPS to sync the picDIV to — aborting.` · `LC: ERROR the phase did not reach the ramp after two arms — check picARM / pulse path; aborting.` · `LC: ERROR too few points — aborting, params unchanged` | `LC` się nie udał i niczego nie zmienił |
| `LC: falling transit (interval shrinks as frequency rises) — check LPOL sign` · `LC: anchor slope … ns/V is above what the ramp gives over this transit (at most …) — the local fit did not converge.` | sprawdź `LPOL` i detektor |
| `LC: anchor slope … ns/V is above the transit's average …, as the ramp gives when the transit ends near the anchor (x…) - kept.` | nic do zrobienia: przejście skończyło się niedaleko nad punktem zakotwiczenia, więc jego średnia leży niżej na rampie, gdzie ta rośnie szybciej; nachylenie w samym punkcie jest właściwe (build 79) |
| `LC: no GPS fix or no 1PPS — skipping picDIV arm (phase may be unsynced)` · `LC: rate not verified in band …` · `LC: no rate measurement — using commanded … ns/s` · `LC: no 100 s average yet — retrying.` | `LC` pracuje dalej z mniejszą ilością danych; może skończyć się wynikiem `WEAK` |

**Zworka zakresu (Część 7, Wyjście)**

| Komunikat | Znaczenie · co zrobić |
|---|---|
| `SPAN: FULL -> REDUCED …` · `SPAN: REDUCED -> FULL …` | zworka została przestawiona (`moved while powered off`, gdy zrobiono to przy wyłączonym zasilaniu) |
| `SPAN: code … -> …  (… same voltage on the EFC pin)` | kod przeliczony tak, by częstotliwość została ta sama |
| `SPAN: ** the oscillator is outside the reach of this span.` | przestaw zworkę z powrotem i najpierw poczekaj, aż oscylator się ustabilizuje |
| `SPAN: no code pair known for these two positions yet - code kept,` | jeszcze bez przeliczenia: pętla łapie od nowa, a para kodów zostanie wyuczona przy następnym zatrzaśnięciu |
| `SPAN: pair measured - …` · `SPAN: pair measured by CT` · `SPAN: no pair is measured …` | dwa kody, które w obu pozycjach dają to samo napięcie |
| `SPAN: … is … Hz from its null … - not a null` | kod odrzucony jako zero: przesuwnik poziomu i PB14 nie przełączyły się razem albo zero jest stare |
| `SPAN: in holdover - the code is not a null; …` · `SPAN: the code was set by hand (SP/up/dp) - not a null; …` | bez pary z kodu, który nie jest zerem |
| `SPAN: no calibration for … yet - the loop runs on …'s until CT has measured it` · `SPAN: starting CT to calibrate …` · `SPAN: CT for … waits for …` | nowa pozycja kalibruje się sama, gdy tylko może |
| `SPAN: CT failed in … - again in … min; …` · `SPAN: CT failed … times in … - giving up until the next power-on; type CT to try again` | samoczynny `CT` się nie udał |
| `SPAN: ** CT in … measured the same plant as … (ratio …).` | stara kalibracja była zrobiona w złej pozycji i zostaje zapomniana |
| `SPAN: K … mHz/LSB (CT in …)` · `SPAN: … has its own calibration now` · `SPAN: first run with span sensing - …` | kalibracja pozycji |
| `SPAN: the stored code is already …'s …` · `SPAN: the stored code is …'s - the span record moved to … and the live store had not followed` | zapisany kod sprawdzony względem zworki |
| `SPAN: LG is a manual gain in LSB - set for the other span (LG 0 = auto from CT)` · the same for `MG` and `LTK` | ręcznie ustawione wzmocnienie nie jest przeliczane: ustaw je ponownie |
| `SPAN: auto-save FAILED - run 'ES' to keep the span state` | wykonaj `ES` |

**Błędy firmware'u**

| Komunikat | Znaczenie · co zrobić |
|---|---|
| `!!! FreeRTOS configASSERT failed` · `!!! file: …` · `!!! line: …` | firmware stanął; niebieska dioda szybko miga, potem przestaje. Zanotuj te wiersze, naciśnij reset albo wyłącz i włącz zasilanie, zgłoś to (10.1) |
| `!!! FreeRTOS STACK OVERFLOW` · `!!! task: …` · `!!! FreeRTOS MALLOC FAILED (heap exhausted)` | niebieska dioda szybko miga. Zanotuj te wiersze, zrestartuj płytkę (reset albo `RB`, jeśli konsola jeszcze odpowiada), zgłoś to (10.1) |

### E.3 Odpowiedzi na polecenia

Ustawienie odpowiada swoją nazwą i wartością (`lock_ns_lim=100`, `k_T=100 s`),
a potem jednym z nawiasów poniżej. Pełne odpowiedzi raportów — `LL`, `KL`, `HM`,
`GI`, `DAC` i pozostałych — są w Części 7 i w 4.9.

| Odpowiedź | Znaczenie · co zrobić |
|---|---|
| `[auto-saved: …]` · `saved` | zapisane do pamięci flash (`saved`: `KR` `KQ` `KT` `KC` `KF`) |
| `[not saved — run 'ES …' to keep it]` | w RAM-ie do tego zapisu; po restarcie przepada |
| `[not saved — run 'ES …' after TEST OFF to keep it]` | to samo w trybie testowym |
| `[not saved — value out of range; accepted range shown above]` | wartość odrzucona; nic się nie zmieniło |
| `LIV: 1..600 s (LOCK correction interval)` and the like | argument odrzucony: nazwa polecenia, co przyjmuje i czym jest |
| `[AUTO-SAVE FAILED — run 'ES ' manually: …]` | zapis do pamięci flash się nie udał: wykonaj `ES`; jeśli znów się nie uda, zajrzyj do `FR` i `EW` |
| `…: not in test mode - it writes to the flash (TEST OFF first)` · `…: not in test mode - a calibration moves the DAC itself (TEST OFF first)` | tryb testowy odrzuca każdy zapis do pamięci flash i kalibracje (4.10) |
| `Busy: calibration in progress — PWM change ignored (wait for LC/CT to finish).` | `SP`, `up` i `dp` czekają na koniec kalibracji |
| `TEST: busy - try again` · `TEST: a save to the flash is under way - try again` | wpisz to ponownie za chwilę |
| `TEST: not during a calibration` · `TEST: not during the OCXO warm-up` | poczekaj do końca |
| `T: not while the receiver restarts (GR) - try again when it is done` | poczekaj na `GNSS restart: done` |
| `Switching to GPS tunnel mode (bridge on USB)` · `open until T 0 - here, or typed into the tunnel after a second's pause` · `T: closing the GPS tunnel` | `T` otwiera tunel, `T 0` go zamyka (build 75) |
| `T: the GPS tunnel is not open` · `T: the GPS tunnel is open already - T 0 closes it` | `T 0` bez otwartego tunelu; `T` przy otwartym |
| `Unknown command: …` · `Type H for help` | literówka albo polecenie funkcji, której nie wkompilowano |
| `LA 12: needs the LTIC phase detector …` · `DAC: … is not compiled into this build` · `picDIV support not compiled in (GPSDO_PICDIV)` | nie ma tego w tej kompilacji (`gpsdo_config.h`) |
| `LC: WARNING — no CT calibration yet, …` | `LC` przed `CT`: działa dalej, ale najpierw wykonaj `CT` |
| `Saving …` · `Done.` · `Settings saved (flash ring).` · `ES usage: …` | `ES` · nieznana nazwa grupy |
| `Settings recalled (flash ring).` · `Settings: no valid slot in ring (defaults).` | `ER` |
| `Settings: ring erased — defaults on next boot.` · `Settings: ring erase FAILED (flash locked?).` | `EE`, `CR YES` |
| `Cold restart wipes settings (PWM, model, calibration, LTIC). Type 'CR YES' to confirm.` | `CR` bez `YES` |

### E.4 Zegar LED i diody na płytce

**Zegar LED (TM1637, HT16K33; 5.4).** Od góry — pierwszy, który pasuje:

| Pokazuje | Znaczenie |
|---|---|
| `----` | płytka startuje |
| `tESt` | tryb testowy (4.10): pętla wyłączona |
| `OuP` + animacja | nagrzewanie OCXO |
| `Sur` + animacja | survey-in |
| `CAL` + animacja | kalibracja `C` |
| `Ctu` + animacja | kalibracja `CT` |
| `LC` + animacja | kalibracja `LC` |
| `oooo` | brak fixa GPS |
| `HH:MM`, migający dwukropek | czas, UTC albo lokalny (`LT`, `TO`, `TZ`); sześciocyfrowy TM1637 pokazuje `HH.MM.SS` z migającymi kropkami |

Animacja to jeden segment krążący po dolnej połówce czwartej cyfry, krok co
200 ms. Sześciocyfrowy TM1637 zostawia dwie ostatnie cyfry puste, gdy pokazuje
słowo.

**Diody na płytce (5.5).**

| Dioda | Stan | Znaczenie |
|---|---|---|
| żółta (PB8) | nie świeci | brak fixa GPS i brak holdoveru |
| żółta (PB8) | świeci ciągle | fix |
| żółta (PB8) | wolno miga, 1 s | ręczny holdover (`MH`), z fixem albo bez |
| żółta (PB8) | szybko miga, 200 ms | utrata fixa albo 1PPS: samoczynny holdover |
| niebieska (PC13) | raz na sekundę | firmware działa |
| niebieska (PC13) | szybko | błąd firmware'u (E.2) albo nieudane sprawdzenie pamięci flash (2.6) |
| niebieska (PC13) | świeci albo nie świeci, bez migania | firmware nie działa |

## Aneks F — Ściąga: piny BlackPilla

Który pin płytki WeAct BlackPill STM32F411CE do czego służy, w grupach, w jakich
się je łączy; nazwy są takie, jak nadrukowane na płytce. Definicje są
w `gpsdo_config.h` (`PIN_…`), piny TFT w `User_Setup.h` biblioteki TFT_eSPI
(1.4), a piny zewnętrznego DAC w `gpsdo_dac_ext.h`, którego nagłówek zawiera też
pełny przegląd: dlaczego każdy pin, który wygląda na wolny, jest zajęty.
Przełączniki włączające każdą grupę są w 1.3. Projekt bazowy — STM32, GPS i OCXO
wokół nich — jest André Balsy, a jego schemat jest
w [jego repozytorium](https://github.com/AndrewBCN/STM32-GPSDO).

**Rdzeń (projekt André Balsy)**

| Pin i funkcja | Uwagi |
|---|---|
| **PA9** Serial1 TX → GPS RX | UART odbiornika GPS |
| **PA10** Serial1 RX ← GPS TX | |
| **PB10** 1PPS z GPS | przechwytywanie wejścia TIM2 CH3: przy każdym impulsie zapamiętuje stan licznika OCXO |
| **PA15** OCXO 10 MHz | zegar zewnętrzny TIM2 (ETR); czysta fala prostokątna o poziomach logicznych |
| **PB9** napięcie sterujące, PWM | TIM4 CH4: PWM i dithering (`DAC PWM`, `DAC DITH`), przez filtr RC do EFC |
| **PB1** napięcie sterujące, odczyt | ADC, najwyżej 3,3 V — za dzielnikiem, jeśli EFC wychodzi wyżej (`AV`) |
| **PA0** szyna 5 V ÷ 2 albo napięcie odniesienia | ADC (`VS`) |
| **PB6** I2C1 SCL | czujniki i wyświetlacze I2C |
| **PB7** I2C1 SDA | AHT 0x38, BMP280 0x77, INA219 0x40, LM75 0x48, OLED 0x3C, HT16K33 0x70, ekspander LCD |
| **PC13** niebieska dioda | na BlackPillu: sygnał pracy (E.4) |
| **PB8** żółta dioda | fix i holdover (E.4) |

**Detektor fazy i picDIV (`GPSDO_LTIC`, `GPSDO_PICDIV`)**

| Pin i funkcja | Uwagi |
|---|---|
| **PA1** kondensator rampy detektora, 1 nF | ADC1 IN1, odczyt przy zboczu PPS; potem ten sam pin trzyma go przez 5 µs na 0 V (`GPSDO_LTIC_ACTIVE_RESET`), więc tranzystor zerujący nie jest potrzebny |
| **PB3** picDIV ARM | 1PPS z GPS steruje wejściem synchronizacji picDIV bezpośrednio |

**Zewnętrzny DAC, AD5680 (`GPSDO_DAC_EXT`, programowe SPI)**

| Pin i funkcja | Uwagi |
|---|---|
| **PB0** SCLK | |
| **PB2** DIN | BOOT1: bez rezystora podciągającego na tej ścieżce |
| **PB4** SYNC | to także DIO zegara TM1637: z wkompilowanym DAC zegar TM1637 jest pomijany |

**TFT na SPI (SPI1; ustawiane w `User_Setup.h`)**

| Pin i funkcja | Uwagi |
|---|---|
| **PA5** SCLK | |
| **PA7** MOSI | |
| **PA6** MISO | TFT_eSPI go zajmuje, choć do panelu tylko się pisze |
| **PB13** CS | |
| **PB12** DC | |
| **PB15** RST | |
| **PB5** podświetlenie | stopień z tranzystorem P-MOSFET, 20 kHz (`BL`) |

**Opcjonalne**

| Pin i funkcja | Uwagi |
|---|---|
| **PB14** odczyt zworki zakresu | zworka do GND = REDUCED, rozwarta = FULL (`GPSDO_SPAN_SENSE`, domyślnie włączone; `SPAN`) |
| **PA2** Serial2 TX → HC-06 RX | Bluetooth, 57600 (`GPSDO_BLUETOOTH`, `GPSDO_BLUETOOTH_PARALLEL`; 1.7) |
| **PA3** Serial2 RX ← HC-06 TX | |
| **PA8** TM1637 CLK | zegar LED (`GPSDO_TM1637`, `GPSDO_TM1637_6`) |
| **PB4** TM1637 DIO | nie razem z AD5680 (wyżej) |
| **PB5** testowa fala prostokątna 2 kHz | `GPSDO_GEN_2kHz_PB5`, domyślnie wyłączona; zabiera PB5 podświetleniu |

**Zajęte przez samego BlackPilla**

| Pin i funkcja | Uwagi |
|---|---|
| **PA11, PA12** USB D−, D+ | konsola i tunel GPS (`T`) |
| **PA13, PA14** SWD | ST-Link |
| **PC14, PC15** kwarc 32,768 kHz | wolne, gdy go nie wlutowano |

**Wygląda na wolne, a nie jest**

| Pin i funkcja | Uwagi |
|---|---|
| **PA4** NSS interfejsu SPI1 | trzymaj go wolnym, dopóki TFT jest na SPI1 |
| **PA6** MISO dla TFT | zob. wyżej |
| **PB6, PB7** I2C1 | zajmuje je `Wire.begin()` |
| **PA9, PA10** Serial1 | GPS |
| **PA8** I2C3 SCL i MCO1 | rdzeń potrafi go przestawić: nadaje się na poziom ustawiany na nowo przed każdym użyciem, źle na linię zegara albo danych |

**Wolne na nowy sygnał:** najpierw PC14 i PC15, gdy kwarcu nie wlutowano; PB14
tylko z wyłączonym `GPSDO_SPAN_SENSE`; PB2 to BOOT1, a przy wkompilowanym AD5680
jego DIN. **Wolnego kanału ADC nie ma:** PA0–PA7, PB0 i PB1 są zajęte, więc nowy
pomiar dzieli kanał przez zworkę, tak jak `VS VREF` na dzielniku PA0.
