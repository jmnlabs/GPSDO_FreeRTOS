# GPSDO Tuner

[English](README_TUNER_EN.md) | **Polski** | [Español](README_TUNER_ES.md)

📄 PDF: [English](README_TUNER_EN.pdf) · [Polski](README_TUNER_PL.pdf) · [Español](README_TUNER_ES.pdf)

📖 [Strona projektu](../README.md) · [README](README_PL.md) · Instrukcja: [MD](MANUAL_PL.md) · [PDF](MANUAL_PL.pdf)

Konsola na PC do strojenia pętli na żywo i obserwowania, co robi: trzy
przewijające się wykresy, po jednej zakładce na grupę parametrów oraz pole
komend ręcznych na wszystko, czego zakładki nie obejmują.

To **narzędzie do strojenia**, nie przyrząd pomiarowy — przed wyciąganiem
wniosków z tego, co pokazuje, przeczytaj *Ograniczenia* poniżej.

---

## Wymagania

**Python** 3.9 lub nowszy oraz cztery pakiety:

```
pip install PySide6 pyqtgraph pyserial tzdata
```

| Pakiet | Do czego |
|--------|----------|
| PySide6 | interfejs użytkownika Qt |
| pyqtgraph | wykresy na żywo |
| pyserial | komunikacja z płytką |
| tzdata | wyłącznie przycisk **Generate gpsdo_tz_table.h** |

`tzdata` jest opcjonalne, jeśli nigdy nie używasz tego przycisku, a na Linuksie
i macOS system dostarcza te same dane stref. Na Windows to jedyne źródło, bo
system nie zawiera bazy IANA. Późniejsza aktualizacja: `pip install -U tzdata`.

Uruchom przez `python gpsdo_tuner.py` albo dwuklikiem w Windows: otwierające się
okno konsoli jest automatycznie minimalizowane na pasek zadań i pozostaje
dostępne, gdyby trzeba było odczytać komunikat błędu.

---

## Port przez sieć (build 79)

Tuner może połączyć się z płytką przez port szeregowy udostępniony w sieci:
przez ser2net na komputerze, do którego płytka jest podłączona, albo przez
mostek szeregowy na module ESP (np. esp-link) podłączony w miejsce HC-06.
Wybierz **Network port (ser2net, ESP bridge)…** na końcu listy portów, podaj
hosta, port TCP i to, jak mówi serwer — surowe TCP (`socket://`) albo RFC 2217
(`rfc2217://`) — i naciśnij **Connect**. URL można też wpisać wprost w polu
portu: `socket://host:port` albo `rfc2217://host:port`. Port sieciowy, z którym
raz się połączono, jest odtąd na liście za portami tego komputera, najnowszy
pierwszy, a wpisany URL zostaje w polu po **Refresh**.

Przy surowym TCP prędkość portu szeregowego ustawia się na serwerze: 57600 8N1
dla portu Bluetooth płytki (PA2/PA3), a port USB przyjmie każdą. Przy RFC 2217
tuner ustawia ją sam według **Baud**. Jeśli serwera nie ma, pasek stanu podaje
przyczynę, jak dla portu, którego nie da się otworzyć. Porty sieciowe pochodzą
z forka Zsolta Zsirosa (ZsZs73).

---

## Zgodność wersji

Tuner ma `TOOL_VERSION` śledzące wydanie firmware, dla którego powstał. Przy
połączeniu odczytuje wersję z płytki i porównuje:

**Zgodność** — pasek stanu pokazuje całą tożsamość płytki, na ile ją podała:

```
connected — firmware v1.10.77rt  2026-12-01 10:59  CRC 6BF4FFFE
```

Te trzy fakty odpowiadają na różne pytania. **Wersja** mówi, jakim protokołem
tuner rozmawia. **Build** — od builda 56 w samej nazwie, `.73rt` (sam build 56
pisał `-rt56`); starszy firmware (`v1.07-rtos`) podaje go osobno i linia
pokazuje `build N` — i czas kompilacji mówią, z którego drzewa źródeł to
pochodzi. **CRC** mówi, który binarny obraz naprawdę działa, i jako jedyne nie
może być nieaktualne — płytka liczy je z własnego flasha przy starcie, więc
pozostaje uczciwe nawet wtedy, gdy builder Arduino użyje ponownie starego pliku
obiektowego, a znacznik czasu tego nie odnotuje. Wszystko poza wersją jest
opcjonalne: starszy firmware odpowiada na `V` samą nazwą i linia po prostu mówi
mniej.

**Niezgodność** — pasek stanu i monitor surowy mówią o tym wprost.

Niezgodność nie jest błędem krytycznym i tuner nadal rozmawia z płytką, ale
należy się spodziewać dziwnie czytanych pól albo odrzucanych komend: starszy
tuner nie zna nowszej telemetrii, a nowszy może wysyłać komendy, których płytka
nigdy nie widziała. Używaj pary, która przyszła razem.

---

## Zakładki

| Zakładka | Przeznaczenie |
|----------|---------------|
| **PID algo 3-9** | Strona dla każdego algorytmu, wybieranego u góry jak na zakładce LTIC (build 72), z jego nazwą, kilkoma słowami o tym, co robi, i tylko jego ustawieniami: Kp / Ki / Kd / I_LIMIT dla 3-7, I_LIMIT i `BC` / `BS` mieszania dla 8, I_LIMIT i `NS` dla 9. To, co płytka podała przy połączeniu, wypełnia pola przy wyborze algorytmu |
| **LTIC (algo 10-13)** | Strona dla każdego algorytmu, wybieranego u góry (build 72). 10: PID per stan trójstopniowej pętli fazowej, kalibracja detektora oraz okno uśredniania członu tłumiącego (`FAD` / `FAL`, per stan); 11: parametry ciągłej pętli PI (`LG`, `LD`, `LTC`, …); 12: dwa skalary (`MG`, `MR`) i jedenaście limitów fazy per poziom; 13: `KR`, `KQ`, `KT`, `KC` i `KF` filtra Kalmana oraz to, co mówi `KL`. Wybór strony niczego nie wysyła i idzie za płytką, gdy ta zmieni algorytm; **Make active** wysyła `LA`, po pytaniu |
| **Calibration** | Stałe detektora (`LNV`, `LZO`, `LRN`, `LCV`, `LAT`, `LIV`, `LPOL`): Read (`LL`), Save (`ES LTIC`). Pod nimi, tylko do odczytu (build 72), zworka zakresu EFC tak, jak podaje ją `SPAN`: położenie, w którym jest, i dla FULL i REDUCED to, co zmierzył tam `CT` — K w mHz/LSB i w LSB/Hz oraz punkt zerowy — z ich stosunkiem i parą kodów; odczytywane przy połączeniu i ponownie po komunikacie `SPAN:` albo po zakończeniu `CT` |
| **GNSS** | Odbiornik i jego survey-in (build 72): systemy, sygnały (build 75), maski, opóźnienia, usterki, które uruchamiają holdover, `SV` / `SVT` / `SVA`; **Send and restart**; to, co mówi moduł |
| **Raw monitor** | Wszystko, co wysyła płytka, bez parsowania |
| **Help** | Pełny wykaz komend firmware |

Zakładki układają się w rzędach (build 72), w tylu, ilu wymaga szerokość okna,
więc nowa zakładka nigdy nie chowa się za strzałkami przewijania; każda zostaje
na swoim miejscu, gdy wybierasz inną — rzędy nie zamieniają się miejscami, jak
w wielorzędowych zakładkach samego Windowsa. `Ctrl+Tab` i `Ctrl+Shift+Tab`
przechodzą między nimi.

Pod zakładkami wiersz poleceń wysyła dowolne polecenie firmware'u tak, jak je
wpisano. Trzy przyciski obok niego (build 79) wysyłają `H` — listę poleceń
firmware'u — oraz `RP` i `RR`, które wstrzymują i wznawiają raport co sekundę:
długą odpowiedź czyta się wtedy bez wierszy raportu między jej wierszami,
a wykresy i panele stoją aż do `RR`.

Każda grupa parametrów jest odczytywana przy połączeniu, więc panele startują
wypełnione, a nie puste — gdy płytka skończy start. Płytka tuż po resecie (jej
port USB wraca razem z nim, a firmware czeka na PC do 3 s) jest odczytywana,
gdy przyjdzie jej pierwszy raport i przez 1,5 s nie pojawi się żadna linia
startowa (bez żadnego raportu, np. jeszcze bez PPS, po 8 s bez takiej linii),
więc odpowiedzi nie mieszają się z liniami startu; płytka już pracująca — 1,5 s
po połączeniu. Reset zauważony w trakcie połączenia (przez Bluetooth albo
przejściówkę UART połączenie go przeżywa) oznacza ponowny odczyt w ten sam
sposób. Zakładki idą wg numerów algorytmów. Komendy opisujące płytkę, nie
pętlę — skale toru wyjściowego (`DV`, `AV`, `VS`), podświetlenie (`BL`) — nie
mają własnej zakładki: przechodzą przez pole komend, a zakładka **Help**
dokumentuje je razem z resztą. Zworkę zakresu EFC przestawia się na samej
płytce: zakładka **Calibration** pokazuje, co mówi o niej `SPAN` (build 72),
a `SPAN CLR` przechodzi przez pole komend.

Komendy idą do płytki pojedynczo, co najmniej 150 ms jedna po drugiej, tak samo
z przycisku, jak z pola komend (build 72): seria — **Read all** na stronie
algo 12 to 15 komend — trwa dwie, trzy sekundy, a płytka odpowiada na każdą,
zanim przyjdzie następna. Wysłane naraz, jak wcześniej, ostatnie komendy serii
mogły zostać bez odpowiedzi.

### Zakładka GNSS (build 72)

Odbiornik z poziomu tunera: ustawienia z sekcji 4.8 instrukcji — systemy
(`GNSS`), maska elewacji i próg C/N0 (`GE`, `GC`), opóźnienia kabla
i użytkownika (`CD`) oraz usterki, które uruchamiają holdover (`GI`) —
i ustawienia survey-in (`SV`, `SVT`, `SVA`). Pole *module's own* albo
*build default* obok ustawienia wysyła jego `OFF` albo `DEF`. Zakładka wymaga
firmware'u z buildu 72 lub nowszego (wydanego jako v1.10); starszy odpowiada
`Unknown command` i zakładka to sygnalizuje.

Przy systemach zostawionych modułowi (*module's own*) ich pola pokazują te,
których moduł używa, tak jak zgłasza je `GI` (build 75; wcześniej sam GPS).
**Signals** (build 75) ma wiersz na każdy system: jego sygnał L1, zawsze
włączony, i pole na każdy z pozostałych sygnałów — L2C, L5, E5a, E5b, B2, B2a,
L1S QZSS — otwarte tylko wtedy, gdy moduł ma ten sygnał. SBAS (build 76) nie ma
zachowywanego L1: jego L1CA to pole jak L1S QZSS, wysyłane tylko po
zaznaczeniu — moduł czasowy ma SBAS fabrycznie wyłączony. Moduł, który nie
zgłasza żadnego (u-blox 6, 7 albo 8 albo płytka sprzed builda 75), zostawia je
wszystkie zamknięte. *module's own* wysyła tam `GSIG OFF`; w przeciwnym razie
pola idą jako `GSIG`, np. `GSIG GPS_L2C,GAL_E5B` (instrukcja, 4.8). Zmiana
sygnałów restartuje śledzenie w module.

Zakładka wypełnia się sama z raportu, który drukuje `GI`: przy połączeniu, po
**Read** i po restarcie. **Send and restart** pokazuje, co wyśle — tylko
ustawienia różniące się od tych, które ma płytka, bo każde zapisuje się na
płytce w chwili ustawienia — pyta, wysyła je i restartuje moduł (`GR`) ze
startem wybranym obok: **Hot start** zachowuje to, co moduł wie o niebie,
i wraca po kilku sekundach, **Warm start** zapomina efemerydy, **Cold start**
zapomina wszystko (to zalecenie u-bloksa po wyłączeniu któregoś systemu). Pętla
jest w holdoverze, dopóki moduł nie wróci; jest on konfigurowany od nowa jak
przy starcie i rozpoczyna się nowy survey-in z limitami z zakładki, w trybie
nawigacyjnym aż do jego końca — chyba że moduł zachował Time Mode przez restart,
a limity się nie zmieniły (build 74). **Restart only** restartuje moduł, niczego
nie wysyłając. Linia stanu podaje, kiedy moduł wrócił, a to, co płytka mówiła
w międzyczasie, jest pod raportem. Tak samo śledzony jest `GR` wpisany w polu
komend (build 75; wcześniej tylko restarty z zakładki).

Gdy płytka stwierdzi, że moduł sam stracił ustawienia, i skonfiguruje go od nowa
(build 72, instrukcja 4.8), zakładka śledzi to tak jak restart: linia stanu
o tym mówi, to, co płytka mówi w międzyczasie, trafia pod raport, a po wszystkim
`GI` jest czytane ponownie — ustawienia na zakładce zostają, jakie były, łącznie
ze zmianami jeszcze niewysłanymi. **Last restart** podaje też, kiedy to było
ostatnio i dlaczego.

**What the module says** pokazuje moduł, jego firmware i protokół (`MON-VER`),
antenę, stan zakłóceń i spoofingu, aktywne usterki, to, z czym moduł teraz
pracuje, survey-in, ostatni restart i satelity w użyciu. Pozycja nie jest
pokazywana nigdy: satelity to wyłącznie ich liczba i HDOP z telemetrii, a każda
linia na zakładce przechodzi przez filtr **Redact position**, niezależnie od
stanu tego pola.

---

## Wykresy

Trzy okna, odświeżane raz na sekundę. To, co pokazują dwa górne, zależy od tego,
jaki algorytm zgłasza płytka:

| | Algorytmy 10 / 11 (LTIC) | Algorytm 12 | Algorytm 13 | Algorytmy 0-9 |
|---|---|---|---|---|
| Górne | Faza `dph` (ns) | Błąd fazy `ph` (ns) | **Estymata** fazy `ph` (ns) | Wyuczony dryf (LSB) |
| Środkowe | `Vphase` detektora (V), z liniami pasma | Zadane napięcie sterujące `Vcmd` (V) | `Vphase` detektora (V), z liniami pasma | Zadane napięcie sterujące `Vcmd` (V) |
| Dolne | Błąd częstotliwości (Hz) | Błąd częstotliwości (Hz) | Błąd częstotliwości (Hz) | Błąd częstotliwości (Hz) |

Tylko pętle LTIC mają detektor fazy, więc przy każdym innym algorytmie te dwa
okna stałyby puste przez całą sesję. Zamiast tego są przekierowane na inne
wielkości, a tytuły zmieniają się automatycznie — nie ma czego przestawiać.

Algorytm 12 dostaje własną parę, a nie pożycza żadnej z pozostałych: nie używa
samouczącego się sprzężenia w przód, więc wykres dryfu byłby płaski, a jego faza
idzie prosto z detektora, a nie przez filtr pętli — to nie jest ta sama wielkość,
którą rysuje `dph`. Linie pasma detektora znikają zawsze wtedy, gdy środkowe
okno pokazuje zamiast niego napięcie sterujące.

Rysowane napięcie sterujące to napięcie **zadane**: `Vcmd` = kod PWM / 65536
× `DV`, z `DV` odczytanym z płytki przy połączeniu. Odczyt z ADC (`Vctl`) ma
ok. 1 mV szumu — jakieś dwadzieścia LSB kodu — a ustalona pętla rusza kodem o
jeden, dwa, więc okno `Vctl` pokazywało ADC, a nie pętlę. `Vctl` zostaje w
polach na żywo i w logu.

Algorytm 13 rysuje to, w co filtr Kalmana WIERZY, że jest fazą, a nie odczyt z
tej sekundy — ta estymata jest właśnie sensem posiadania filtru — a pod nią
`Vphase`, bo pytanie, które ta pętla stawia najczęściej, brzmi: czy detektor w
ogóle żyje. Na początku wpadał do pary 0-9, więc górne okno nosiło podpis
„Wyuczony dryf" nad serią, której algorytm 13 nigdy nie wysyła.

### Span i Follow

**Span** ustala, ile historii jest widoczne: 1 min, 5 min, 15 min, 1 h albo
*all*. Z wybranym oknem wykres przewija się w lewo ze stałą skalą, zamiast
rozciągać oś na cały bufor.

**Follow live** trzyma okno przypięte do najnowszej próbki. Przeciągnij wykres
lub przewiń kółkiem, a opcja sama się odznaczy, oddając oś myszy — wtedy można
przejrzeć cały bufor. Zaznacz ją ponownie (albo zmień Span), by wrócić na żywo.

**Clear plots** odrzuca wszystkie zbuforowane próbki i restartuje oś czasu od
zera — przydatne po nieudanym starcie i szybsze niż restart narzędzia, przy
którym traci się połączenie. Czyści bufory razem z krzywymi, więc nic nie wróci
później na wykres.

**About** odtwarza animację startową, bez powodu innego niż przyjemność.

### Jasny i ciemny (build 72)

**Theme** na końcu tego samego paska ustala kolory okna. **Auto** idzie za
domyślnym trybem aplikacji ustawionym w systemie, jasnym albo ciemnym;
**Light** i **Dark** obowiązują niezależnie od systemu. Windows 11 sam daje
tunerowi ciemny tryb, a Windows 10 nie: tam tuner rysuje ciemny tryb sam, razem
z paskiem tytułu. Wybór jest zapamiętywany na następne uruchomienie (w Windows
w `%APPDATA%\jmnlabs\gpsdo_tuner.ini`); wykresy są ciemne w obu trybach.

### Maksymalizacja wykresu

Kliknij dowolny wykres, a zajmie całe okno: dwa pozostałe wykresy i panel
sterowania znikają. Kliknij go ponownie albo naciśnij Esc, a wszystko wraca
tak, jak było. Robi to tylko kliknięcie — przeciąganie nadal przesuwa, kółko
nadal powiększa, a prawy przycisk nadal otwiera własne menu wykresu.

### Gdy sprawdzenie flasha na płytce się nie uda

Od firmware'u build 72 płytka sprawdza przy starcie własny program (instrukcja,
2.6). Jeśli sprawdzenie się nie uda, płytka zatrzymuje się, zanim cokolwiek
uruchomi, a tuner raz pokazuje ostrzeżenie: wgraj firmware ponownie.
Szczegóły są w Raw monitor, gdzie wpisanie `RUN` mimo to uruchamia firmware,
na Twoje ryzyko.

### Backup i przywracanie ustawień

**Backup…** i **Restore…**, obok Connect, trzymają ustawienia płytki w pliku.
Wymagają firmware'u z buildu 72 lub nowszego, wydanego jako v1.10 (komendy `EB`
i `EL`).

**Backup…** prosi płytkę o jej zapisany rekord ustawień — wszystkie
ustawienia, łącznie z kalibracją `CT`, `LC` i span — i zapisuje go jako mały
plik tekstowy: kilka linii komentarza, a potem rekord tak, jak go wydrukowała
płytka, z długością i CRC. To jest to, co na płytce *zapisane*; zmiany, której
nie zapisałeś (`ES`), w nim nie ma. Nauczony dryf i ostatni kod DAC to dane
bieżące, nie ustawienia, i też ich w nim nie ma.

**Restore…** czyta taki plik, sprawdza go w całości (uszkodzony plik jest
odrzucany, zanim pójdzie choć jeden bajt), pokazuje, co to jest, i pyta. Każda
linia jest wysyłana dopiero wtedy, gdy płytka potwierdzi poprzednią, a płytka
nie zapisuje nic, dopóki na końcu nie zgodzą się długość i CRC. Potem
przywołuje ustawienia, razem z zapisanym przez `ES` kodem DAC — dla pracującej
pętli to skok, więc przywracaj, gdy nic nie jest mierzone — a tuner proponuje
restart (`RB`); bez restartu odczytuje parametry płytki od nowa, gdy
przywołanie się skończy. Rekord zawiera
kalibrację płytki, z której pochodzi: po przywróceniu na innej płytce
uruchom tam `CT` i `LC`.

---

## Ograniczenia

**Historia sięga tygodnia.** Tuner trzyma 604 800 próbek przy telemetrii 1 Hz.
Wszystko starsze jest odrzucane w miarę napływu nowych danych i nie da się tego
odzyskać; nic z wykresów nie trafia na dysk. Bufory to tablice liczb
podwójnej precyzji, a nie listy pythonowych floatów, więc pełny tydzień
wszystkich serii kosztuje około 82 MB RAM zamiast 406 — i nic nie jest
alokowane z góry, więc pięciominutowa sesja nadal kosztuje kilobajty.

**Wykresy nie są rejestratorem.** Dane wykresów żyją wyłącznie w pamięci i
znikają po zamknięciu okna. Do wszystkiego, co chcesz zachować, użyj **Start
logging** (zakładka Raw monitor) — patrz niżej.

### Co zapisuje logowanie

Lista rozwijana obok **Start logging** wybiera format i jest zamrożona na czas
życia pliku:

| Ustawienie | Zapisuje | Około tygodnia |
|---|---|---|
| **Full log** | każdą odebraną linię, dokładnie tak jak wypisana, do `gpsdo_RRRR-MM-DD_GG-MM-SS.log` | ~217 MB |
| **CSV only** | jeden wiersz na sekundę telemetrii, tylko kolumny analityczne, do `…​.csv` | ~65 MB |
| **Both** | ten sam przebieg zapisany do obu plików | ~282 MB |

Oba otwierane są obok skryptu z buforowaniem liniowym, więc przebieg zakończony
awarią zostawia użyteczne dane, a nie pusty plik niezrzuconych buforów.

**Pełny log** to surowy tekst telemetrii — wszystko, co powiedziała płytka,
łącznie z odpowiedziami CLI i banerami startowymi. To format dla kogoś, kto ma
na przebieg *popatrzeć*, a nie na nim liczyć, i jedyny, który zachowuje
cokolwiek, na co CSV nie ma kolumny.

**CSV** jest do liczenia: `pandas.read_csv` i `numpy.loadtxt` czytają go z
domyślnymi ustawieniami, bo dwie linie proweniencji zaczynają się od `#`.
Kolumny to to, czego każda dotychczasowa analiza tych logów faktycznie
potrzebowała, a nie wszystko, co firmware wypisuje:

```
utc, up_s, algo, state, dph_ns, cpu_pct, qerr_ns, vphase_v, pwm, f10, f100,
ph_ns, level, corr, sig_ns, zc, est_ns, bmp_c, sat, hdop,
bmp_hpa, aht_c, ina_ma, lm75_c
```

`ph_ns`, `level`, `corr`, `sig_ns`, `zc` i `est_ns` pochodzą z linii Learn
pętli: algorytm 12 wypełnia wszystkie sześć, algorytm 13 tylko `ph_ns`
i `sig_ns` (swoją ocenę fazy i jej niepewność), a przy każdym innym algorytmie
pozostają puste; `f100` jest puste, dopóki okno 100 s się nie wypełni. Pusta
komórka zawsze znaczy *tego pola nie było w telemetrii tej sekundy*, nigdy zero.

Trzy kolumny wymagają komentarza:

- **`up_s` jest wiarygodne dopiero od firmware'u v1.06.** Zmierzone na 75 055
  blokach z v1.05: UTC szło do przodu dokładnie o sekundę za każdym razem,
  podczas gdy licznik uptime powtórzył lub przeskoczył sekundę 118 razy (0,16 %)
  i zyskał 12 s w 20,8 h. Liczony był z wolnobieżnego timera MCU, który idzie o
  jakieś 159 ppm za szybko; v1.06 liczy go z PPS. Tuner zapisuje obie kolumny
  dokładnie tak, jak przyszły, i żadnej nie naprawia — rejestrator, który po
  cichu poprawia swoje wejście, nie nadaje się do znajdowania takich rzeczy —
  więc w zapisie z v1.05 lub starszego używaj `utc`.
- **`hdop` nie zawsze jest liczbą.** LEA-T po zakończonym survey-in wypisuje
  `HDOP:TIME`, a ta flaga jest ważniejszym z dwóch faktów — to tryb, w którym
  1PPS jest wart zaufania. Jeśli chcesz mieć kolumnę liczbową, parsuj ją z
  `errors="coerce"`.
- **`vphase_v`** to surowe napięcie rampy detektora i jedyna kolumna, która
  ujawnia detektor na ograniczniku. `dph_ns` policzone z rampy na ograniczniku
  wygląda jak zwyczajna liczba.

Świadomie pominięte: `Vctl` (to `pwm` przez RC, a `pwm` jest liczbą dokładną),
wilgotność i napięcie z INA (przez wszystkie dotychczasowe przebiegi nigdy nie
ruszyły się na tyle, żeby cokolwiek wyjaśnić). Cztery ostatnie kolumny są od
buildu 72, bo uczy się z nich model holdoveru: `bmp_hpa` to ciśnienie z BMP280
tak, jak je wypisano (z Twoją poprawką `PO`), a `aht_c`, `ina_ma` i `lm75_c` to
czujniki, które `HM X` może wziąć jako drugie wejście. Niezamontowany czujnik
wypisuje zera, więc odczyt z samych zer trafia do pliku jako pusta komórka —
dotyczy to też `bmp_c` — a `lm75_c` jest puste wszędzie tam, gdzie nie odpowiada
żaden LM75. **Kolumn z pozycją nie ma w ogóle**, więc CSV jest zanonimizowany
z konstrukcji, niezależnie od checkboxa.

**Redact position** (obok przycisku logowania, domyślnie włączone) dotyczy
**pełnego logu** — CSV nie ma kolumn z pozycją, więc nie ma tam czego
anonimizować. Zastępuje `Lat` / `Lon` / `Alt` odbiornika symbolami zastępczymi
**tylko w zapisywanym pliku** — Raw monitor i wykresy nadal pokazują prawdziwy fiks. Liczba satelitów,
HDOP i znacznik TIME zostają: są diagnostyczne i nie mówią nic o tym, gdzie
jesteś.

Od buildu 67 łapie też linię z pozycją uszkodzoną po drodze — bez pierwszych
znaków albo zlepioną z następną (łącze szeregowe czasem gubi bajt i dwie takie
linie przeszły kiedyś w całości): każdą liczbę po etykiecie `Lat:` lub `Lon:`,
także taką, która straciła cyfry całości, liczby tuż przed `Lon:` i `Alt:`,
etykiety przyklejone do poprzedniej linii, a w linii ze słowami z raportu
pozycji każdą liczbę o kształcie współrzędnej (od czterech do siedmiu miejsc
po przecinku). Sprawdza to `tools/redact_test.py` — razem z tym, że nic innego
w telemetrii się nie zmienia.

Log telemetrii to jest właśnie ten plik, który trafia na forum albo do kogoś,
kto zaproponował pomiar Twojej płytki, a każda jego sekunda niesie pozycję z
sześcioma miejscami po przecinku — czyli z dokładnością do kilkunastu
centymetrów. Czyszczenie po fakcie działa, ale zależy od pamiętania, a ten jeden
raz, kiedy się zapomni, jest tym razem, kiedy plik już poszedł. Ustawienie jest
zamrażane w chwili otwarcia pliku, a pole wyszarzone do końca logowania — więc
log jest albo w całości zanonimizowany, albo w całości nie; plik zanonimizowany
częściowo wygląda na bezpieczny, a nie jest. Tak czy inaczej log sam mówi, który
to przypadek, w swojej drugiej linii.

**Generate gpsdo_tz_table.h** przebudowuje tablicę stref czasowych firmware'u z danych
IANA na tej maszynie i zapisuje `gpsdo_tz_table.h` obok skryptu. Zastępuje dawny
`gen_tz_table.py`, więc tuner jest teraz jedynym skryptem do utrzymania.

Dane stref pochodzą z bazy systemowej na Linuksie/macOS albo z pakietu `tzdata`
Pythona — i tak to działa na Windows, gdzie system nie dostarcza żadnej bazy
IANA. Jeśli przycisk zgłosi brak danych, uruchom `pip install tzdata`; aby je
później odświeżyć, `pip install -U tzdata`. Wygenerowany nagłówek zapisuje, z
którego wydania IANA pochodzi, o ile da się to ustalić.

> Sama IANA publikuje *źródła* wymagające kompilatora `zic`, więc pobieranie
> bezpośrednio od nich nic by nie dało — pakiet `tzdata` to te same dane już
> skompilowane.

**Okno Raw monitor trzyma tylko ostatnie ~2500 linii** (niecałe pięć minut przy
tempie telemetrii). To ograniczenie wyświetlania, nie zapisu: po włączeniu
logowania plik dostaje wszystko, niezależnie od tego, co okno jeszcze pokazuje.

**Rozdzielczość to tempo telemetrii.** Jedna próbka na sekundę, więc cokolwiek
szybszego niż około 2 s jest niewidoczne: szybki cykl graniczny albo jitter na
pojedynczych pulsach się nie pojawi, a to, co widzisz, zostało już uśrednione
wewnątrz firmware.

**Wykresy potrzebują raportu czytelnego.** Raportu tabelarycznego (`RD`) tuner
nie rysuje ani nie zapisuje do CSV. Płytka przełączona na niego dalej raportuje
co sekundę, więc tuner wygląda na połączony i nic nie rysuje; etykieta stanu
pokazuje wtedy `RD`, na czerwono. Dla wykresów wpisz `RH`. Żeby rysować
i logować jednocześnie, zostań przy `RH` i użyj **Start logging**: pełny log
zachowuje każdą linię, którą wypisuje płytka.

**Tryb testowy.** Gdy płytka jest w trybie testowym (`TEST ON`, firmware
build 72: pętla wyłączona, DAC ręcznie, nic nie jest zapisywane we flashu),
etykieta stanu pokazuje `TEST`, na czerwono, a płytka odrzuca wszystko, co
zapisałoby flash — Save, kalibrację, ustawienie zapisujące się samo — aż do
`TEST OFF` (instrukcja, 4.10).

**Jedno połączenie naraz.** Port szeregowy jest na wyłączność. Zamknij najpierw
inny terminal na tym samym porcie i pamiętaj, że tuner trzyma go, dopóki jest
otwarty.

**Wykresy ufają płytce.** Wartości są parsowane z tekstu telemetrii tak, jak
przyszły. Jeśli firmware zgłosi nieaktualną lub błędną liczbę, tuner narysuje ją
wiernie — niczego nie weryfikuje krzyżowo.

**Zapisy nie są trwałe.** Ustawienie parametru zmienia go tylko w RAM.
Parametry strojenia pętli wymagają jawnego `ES` (odpowiedź podaje dokładną
komendę); preferencje zapisują się same i mówią o tym.

---

*Część GPSDO FreeRTOS — [instrukcja firmware](README_PL.md) · [changelog](CHANGELOG_PL.md) · [repozytorium](https://github.com/jmnlabs/GPSDO_FreeRTOS)*
