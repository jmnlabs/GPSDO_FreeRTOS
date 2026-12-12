# GPSDO v1.10 — El manual completo (de cero al enganche)

[English](MANUAL_EN.md) | [Polski](MANUAL_PL.md) | **Español**

📄 PDF: [English](MANUAL_EN.pdf) · [Polski](MANUAL_PL.pdf) · [Español](MANUAL_ES.pdf)

📖 [Inicio del proyecto](../README.md) · [README](README_ES.md) · [Changelog](CHANGELOG_ES.md) · [Tuner](README_TUNER_ES.md)

**Firmware:** GPSDO v1.10.79rt de jmnlabs (basado en el GPSDO original de André
Balsa, el lazo PI de Lars Walenius, el acumulador multinivel de Alan Cashin y el
filtro de Kalman propio del autor)
**Placa:** WeAct BlackPill STM32F411CE · **OCXO:** 10 MHz (p. ej. Vectron C4550)
**GPS:** receptor u-blox en Serial1 (LEA-M8T / NEO-M8T / ZED-F9T o NEO-6M/7M)


**Autor:** Jarosław Marek Niewiński (jmnlabs)
**Asistentes:** Claude Opus 5 (Anthropic) · GLM-5.3 Max (Z.ai) · Qwen3.8-Max —
las versiones polaca y española de este manual las preparó GLM-5.3 Max y las
revisó Claude

Este manual no presupone **nada**. Si nunca ha compilado un firmware, nunca ha
programado un microcontrolador ni ha usado un terminal serie, empiece por la
Parte 1 y haga exactamente lo que allí se indica, en orden. Cada paso le dice
qué escribir y qué debería ver. Nada importante se deja «como ejercicio para el
lector».

> **Resumen en 60 segundos:** instale Arduino IDE con el núcleo STM32 (no la
> versión 3.0.0), abra el sketch, elija su pantalla en `gpsdo_config.h`, compile
> con *Newlib Nano + Float Printf/Scanf* y grabe con ST-Link o DFU. **Nunca haga
> un borrado completo del chip (Erase Chip)**: sus ajustes y su calibración
> están en el sector 7 de la flash y solo un borrado completo puede destruirlos.
> Después, por el puerto serie a 115200 baudios: `CT`, espere, `LC`, espere,
> `LA 12`, `SAW 1`, `ES`. Observe cómo la fase se mantiene cerca de cero. Listo.

---

## Índice

- [Parte 1 — Compilación del firmware](#parte-1--compilación-del-firmware)
- [Parte 2 — Grabación del firmware y la regla del sector 7](#parte-2--grabación-del-firmware-y-la-regla-del-sector-7)
- [Parte 3 — Primer arranque: calibración, algoritmo, guardado](#parte-3--primer-arranque-calibración-algoritmo-guardado)
- [Parte 4 — Los catorce algoritmos (0–13) y sus parámetros](#parte-4--los-catorce-algoritmos-013-y-sus-parámetros)
- [Parte 5 — Pantallas: qué significa cada campo](#parte-5--pantallas-qué-significa-cada-campo)
- [Parte 6 — Telemetría por el puerto serie (el informe de 6 líneas)](#parte-6--telemetría-por-el-puerto-serie-el-informe-de-6-líneas)
- [Parte 7 — Referencia de comandos (todos)](#parte-7--referencia-de-comandos-todos)
- [Parte 8 — El tuner para PC](#parte-8--el-tuner-para-pc)
- [Parte 9 — Ajustes, el flash ring y el desgaste](#parte-9--ajustes-el-flash-ring-y-el-desgaste)
- [Parte 10 — Resolución de problemas](#parte-10--resolución-de-problemas)
- [Apéndice A — Cómo funciona un GPSDO, en palabras llanas](#apéndice-a--cómo-funciona-un-gpsdo-en-palabras-llanas)
- [Apéndice B — PID para reacios](#apéndice-b--pid-para-reacios)
- [Apéndice C — Glosario](#apéndice-c--glosario)
- [Apéndice D — El filtro de Kalman en palabras llanas](#apéndice-d--el-filtro-de-kalman-en-palabras-llanas)
- [Apéndice E — Chuleta: comandos, mensajes, LED](#apéndice-e--chuleta-comandos-mensajes-led)
- [Apéndice F — Chuleta: pines de la BlackPill](#apéndice-f--chuleta-pines-de-la-blackpill)

---

## Parte 1 — Compilación del firmware

### 1.1 Qué hay que instalar

1. **Arduino IDE** (1.8.x o 2.x; funcionan ambos).
2. **El núcleo STM32duino, versiones 2.2.0 a 2.12.0.** Boards Manager → busque
   «stm32» → **STM32 MCU based boards by STMicroelectronics**. Instale la 2.12.0
   (la última admitida).

> **AVISO — el núcleo 3.0.0 no funciona.** Se publicó en julio de 2026 y rompe
> este proyecto de tres maneras: `ltoa()` ya no existe (error de compilación),
> `HardwareSerial Serial2(PA3, PA2)` deja de compilar y TFT_eSPI deja de
> controlar la pantalla (pantalla blanca permanente). Quédese en la 2.12.0 o una
> anterior hasta que el proyecto indique lo contrario.

3. **Bibliotecas** (Library Manager; instálelas por su nombre exacto):

   | Biblioteca | Para qué |
   |---|---|
   | STM32duino FreeRTOS | el sistema operativo |
   | TinyGPS++ | análisis de las frases NMEA del GPS |
   | U8g2 | pantallas OLED (solo si activa una) |
   | Adafruit AHTX0 | sensor de temperatura y humedad AHT10/AHT20 |
   | Adafruit BMP280 | sensor de presión y temperatura BMP280 |
   | Adafruit INA219 | medida de la tensión y la corriente de alimentación |
   | hd44780 | LCD alfanumérico de 20x4 (solo si lo activa) |
   | TFT_eSPI | pantalla TFT por SPI |

4. Nada más. No hace falta la biblioteca EEPROM: los ajustes se guardan en la
   memoria flash interna del microcontrolador (Parte 2).

### 1.2 Abrir el sketch

Descomprima el proyecto. Abra `GPSDO_FreeRTOS/GPSDO_FreeRTOS.ino` en Arduino
IDE. No cambie el nombre de la carpeta: Arduino exige que coincida con el del
archivo `.ino`.

### 1.3 Elegir el hardware en `gpsdo_config.h`

Este único archivo decide qué se compila. Las líneas activas empiezan por
`#define`; las desactivadas, por `//`. Descomente exactamente lo que tiene su
placa y comente lo que no tiene. La configuración de serie corresponde a una
placa completamente equipada (TFT grande y todos los sensores); adáptela a su
hardware.

**Pantalla — elija exactamente una pantalla principal:**

| Opción | Hardware |
|---|---|
| `GPSDO_TFT_ILI9488` | TFT SPI de 320x480 (por defecto; se usa en horizontal, 480x320) |
| `GPSDO_TFT_ST7789` | TFT SPI de 240x320 |
| `GPSDO_TFT_ILI9341` | TFT SPI de 240x320 |
| `GPSDO_OLED_SH1106` / `_SSD1306` / `_SSD1309` | OLED de 128x64 por I2C (solo uno) |
| `GPSDO_LCD_20x4` | HD44780 de 20x4 mediante un adaptador I2C con PCF8574 |
| `GPSDO_TM1637` / `GPSDO_TM1637_6` | reloj LED de 4 / 6 dígitos (excluyentes entre sí y no compatibles con el LCD) |
| `GPSDO_HT16K33` | reloj LED de 4 dígitos por I2C (activado por defecto; independiente de la pantalla principal) |

**Sensores y extras (todos activados de serie; comente los que no tenga):**

| Opción | Hardware |
|---|---|
| `GPSDO_AHT10` | AHT10/AHT20 en I2C |
| `GPSDO_BMP280_I2C` | BMP280 en I2C |
| `GPSDO_INA219` | INA219 en I2C |
| `GPSDO_LM75` | termómetro de la familia LM75 en I2C — LM75A/B, PCT2075, TMP75/175, TMP1075 — en la dirección `GPSDO_LM75_ADDR` (0x48); no necesita biblioteca. Su temperatura aparece tras `CPU:` en la línea de sensores del informe `RH` (build 68). Otro chip en 0x48 puede confundirse con él (un ADS1x15, un PCF8591): en ese caso cambie la dirección o no active esta opción |
| `GPSDO_VCC` / `GPSDO_VDD` | medida del carril de 5 V / del de 3,3 V |
| `GPSDO_UBX_CONFIG` | configura el receptor u-blox al arrancar mediante mensajes UBX (protocolo binario) |
| `GPSDO_FAKE_UBLOX` | **clon** chino de u-blox: solo detección de la velocidad en baudios, ninguna configuración UBX (véase la Parte 3.2) |
| `GPSDO_GPS_TIMING` | soporte de receptores de temporización (LEA-6T/M8T/NEO-M8T/ZED-F9T): survey-in, qErr |
| `GPSDO_PICDIV` | salida de armado del divisor picDIV en PB3 |
| `GPSDO_LTIC` | **el detector de fase por hardware** (TIC de rampa en PA1), necesario para los algoritmos 10–13. Actívelo SOLO si el detector está montado físicamente: sin él, PA1 queda al aire y el lazo disciplina el OCXO con el ruido del ADC |
| `GPSDO_LTIC_ACTIVE_RESET` | descarga el condensador del detector a través de PA1 justo después de cada lectura (activada de serie; déjela activada con cualquiera de los dos detectores — el RC clásico de Kaashoek y la variante con fuente de corriente —, véase la Parte 3.3) |
| `GPSDO_PWM_DITHER` | tensión de control de 24 bits a partir de un PWM de 13 bits con dithering (déjela activada: este es el DAC bueno) |
| `GPSDO_DAC_EXT` | DAC externo AD5680 de 18 bits, por SPI emulado por software (bit-banging) en PB4/PB0/PB2; se puede compilar junto con `GPSDO_PWM_DITHER` y el comando `DAC` elige la ruta activa en funcionamiento. Desactiva sin avisar `GPSDO_TM1637`/`GPSDO_TM1637_6` y `GPSDO_GEN_2kHz_PB5` (PB4 es la selección de chip, CS, del DAC) |
| `GPSDO_SPAN_SENSE` | el segundo polo del puente de rango del EFC en **PB14** (activado de serie): una calibración `CT` para cada posición del puente, que se conmuta cuando el puente cambia de posición — véase `SPAN` en la Parte 7. Una placa sin ese cable lee FULL gracias a la resistencia de pull-up interna y conserva su única calibración. Desactívelo solo si en su placa PB14 está conectado a otra cosa |
| `GPSDO_GEN_2kHz_PB5` | onda cuadrada de prueba de 2 kHz en PB5 |
| `GPSDO_BLUETOOTH` | módulo Bluetooth HC-06 en PA2/PA3 |
| `GPSDO_BLUETOOTH_PARALLEL` | USB **y** Bluetooth a la vez (activado de serie) |

La compilación falla a propósito si elige dos pantallas del mismo tipo o dos
elementos que ocupan los mismos pines. Lea el mensaje `#error`: indica cuál es
el conflicto.

**Deje activados `GPSDO_LTIC` y `GPSDO_PWM_DITHER`**, salvo que realmente no
tenga el detector por hardware: sin LTIC pierde los algoritmos 10–13, que son la
razón de ser de la v1.10.

Qué pin de la BlackPill ocupa cada parte, y cuáles quedan libres, lo dice el
Apéndice F.

### 1.4 Configurar TFT_eSPI (solo pantallas TFT)

TFT_eSPI se configura **dentro de la propia biblioteca**, no en el sketch.
Busque `Arduino/libraries/TFT_eSPI/User_Setup.h` y ponga en él el bloque
correspondiente a su pantalla:

**240x320 (ST7789 o ILI9341):**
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
// mismas líneas TFT_MISO/MOSI/SCLK/CS/DC/RST/RGB_ORDER que arriba
#define LOAD_GLCD               // font 1 — splash credits
#define LOAD_FONT4              // font 4 — splash subtitle path
#define LOAD_GFXFF              // REQUIRED on this panel — free fonts
#define SPI_FREQUENCY 40000000  // don't skimp: this panel pushes 2.4x the pixels
```

Conexiones de la pantalla: SCK→PA5, SDI→PA7, RES→PB15, D/C→PB12, CS→PB13.
`TFT_MISO PA6` debe estar definido aunque no haya nada conectado a ese pin.

### 1.5 `build_opt.h` — no lo toque

El archivo contiene tres opciones del compilador y no requiere ninguna acción
por su parte:

```
-DSERIAL_RX_BUFFER_SIZE=256 -DSERIAL_TX_BUFFER_SIZE=512
-DCDC_TRANSMIT_QUEUE_BUFFER_PACKET_NUMBER=16
```

La primera línea amplía los búferes de los puertos serie para que no se pierdan
frases del GPS. La segunda amplía la cola de transmisión USB-CDC de 128 bytes
a 1 KB para que el informe de telemetría de 1 Hz (unos 400 caracteres) quepa
siempre; sin ella, un equipo que abre el puerto pero no lee podía retener el
informe durante segundos. El núcleo STM32 incluye el archivo automáticamente. No
lo borre.

### 1.6 El menú Tools — placa y biblioteca de ejecución de C

En Arduino IDE: **Tools** →

- **Board:** «Generic STM32F4 series» → **BlackPill F411CE**.
- **C Runtime Library:** **Newlib Nano + Float Printf/Scanf**. Es obligatorio.
  Sin ello el firmware compila y funciona, y su informe parece correcto, porque
  compone sus propios números, pero `LB`, `CS`, `KR`/`KQ`, el informe del
  filtro de Kalman y algunas otras respuestas imprimen huecos, `?` o basura
  donde deberían ir los números. Desde el build 79 la placa lo dice al
  arrancar: `WARNING: built without float printf - …`.

### 1.7 Activar USB CDC (para tener una consola serie por USB)

**CDC es lo que convierte `Serial` en un puerto COM virtual sobre el cable
USB.** El banner de arranque, la línea de comandos y el informe de estado de
1 Hz pasan por él. Sin CDC la placa sigue funcionando — la pantalla funciona
y el lazo disciplina el oscilador —, pero por USB parece completamente muerta:
ni banner, ni prompt, nada.

1. **Tools → USB support (o «USB support (if available)») → «CDC (generic Serial
   supersedes U(S)ART)».** El nombre exacto varía un poco entre versiones del
   núcleo; elija la opción que mencione **CDC** y **generic Serial**.
2. Vuelva a compilar y a grabar. Cambiar este ajuste cambia el firmware; no es
   un conmutador que se pueda cambiar en funcionamiento.
3. Tras grabar, **pulse una vez el botón RESET de la placa**. El chip vuelve
   a enumerarse en el USB: deja de ser el dispositivo DFU (de grabación) y pasa
   a ser el dispositivo CDC (puerto serie); sin el reset, algunos equipos siguen
   hablando con el dispositivo antiguo, que ya no existe.
4. Aparece un puerto COM nuevo (Windows: «STM32 Virtual COM Port», **VID 0483,
   PID 5740**). Si Windows lo muestra como «Unknown device» o «device descriptor
   request failed», instale una sola vez el controlador con
   [Zadig](https://zadig.akeo.ie); véase también la Parte 2.5.
5. Abra el puerto a 115200 baudios. Tras el reset, el firmware **espera hasta 3
   segundos** a que el equipo abra el puerto antes de imprimir el banner, para
   que un controlador lento no se pierda las primeras líneas. Si abre el
   terminal y no ve nada, pulse RESET otra vez con el terminal ya abierto.

Tres cosas más que conviene saber:

- El modo DFU (grabación) y el modo CDC (funcionamiento) son para Windows **dos
  dispositivos USB distintos**. En los primeros ciclos de grabación, cada uno
  puede desencadenar una nueva instalación de controladores; es normal y acaba
  estabilizándose.
- Con `GPSDO_BLUETOOTH_PARALLEL` compilado (la configuración de serie), todo lo
  que sale por USB se duplica en el UART del Bluetooth a **57600** baudios: una
  consola de reserva lista por si el USB da problemas. El informe de 1 Hz se
  envía a cada puerto por separado (build 68), así que un equipo USB conectado
  que no lee hace perder, como mucho, la copia del informe por USB — nunca la
  del Bluetooth — y nunca bloquea la placa.
- **Un HC-06 sale de fábrica a 9600 baudios**, así que hay que ponerlo a 57600
  una vez; si no, el teléfono muestra caracteres ilegibles. Con el módulo sin
  emparejar (LED parpadeando), conéctelo a un adaptador USB-serie de 3,3 V (TX a
  RX, RX a TX, GND, VCC como en la placa), abra un terminal a 9600 y envíe `AT`
  (responde `OK`) y después `AT+BAUD7` (`OK57600`); el módulo lo conserva. El
  firmware original del HC-06 quiere cada comando sin fin de línea y de una vez,
  no tecleado letra a letra; los más nuevos quieren CR+LF. Si `AT` no obtiene
  respuesta, pruebe el otro fin de línea y después 38400 y 115200. Un HC-05
  acepta en su lugar `AT+UART=57600,0,0` en su modo de comandos (KEY pulsado al
  dar alimentación, terminal a 38400, CR+LF). En el teléfono no hay velocidad
  que ajustar, porque el Bluetooth no la lleva: sirve cualquier terminal serie
  Bluetooth, PIN 1234 (en algunos módulos 0000). Deje el firmware a 57600: sus
  tiempos en ese puerto (el hueco del informe de 1 Hz, el silencio antes de cada
  flanco del PPS) están calculados para esa velocidad.

### 1.8 Compilar y comprobar el tamaño

Sketch → Verify/Compile. Al terminar, lea la línea `Sketch uses NNNNNN bytes`.

> **NNNNNN debe quedar por debajo de 393216.** Son 384 KB: todo lo que hay
> a partir de ahí pertenece al anillo de ajustes del sector 7 (Parte 2). No haga
> caso del porcentaje que muestra el IDE: se calcula sobre los 512 KB completos
> del chip, así que un programa que «cabe» según el porcentaje puede invadir el
> sector 7. La v1.10 ocupa unos 338 KB (el build 73 compilado el 22.11:
> 346 224 bytes; el último build de la v1.08 tenía 303 364), unos 46 KB de
> margen, pero no pase por alto un salto repentino. La cifra del banner (3.1) es
> unos cientos de bytes mayor — 346 712 en esa compilación — porque la placa
> cuenta toda la región programada, desde la tabla de vectores de interrupción
> hasta el final de los datos de inicialización, mientras que el IDE suma una
> lista de secciones. Para comparar con el límite, tome la mayor de las dos.

> **¿Qué firmware se está ejecutando realmente?** El banner muestra la hora de
> compilación, y esa hora pertenece al **sketch**, no al firmware completo. El
> sistema de compilación de Arduino no vuelve a compilar una unidad de
> compilación cuyas fuentes no han cambiado, así que editar
> `gpsdo_algorithms.cpp` y grabar deja intacto el archivo objeto del sketch, con
> una fecha anterior dentro. El banner muestra además `image CRC32`, calculado
> al arrancar a partir del contenido de la propia flash: no puede proceder de
> una caché de compilación, cambia si cambia un solo byte de cualquier unidad de
> compilación, y dos placas grabadas con el mismo archivo muestran el mismo
> número (el `.bin` y el `.hex` de un mismo build difieren en unos bytes de
> relleno; véase 2.6). Cuando un registro no coincide con lo que usted recuerda,
> fíese de este número. `V` lo vuelve a mostrar en cualquier momento.
>
> Si quiere que la marca de tiempo también sea correcta, ejecute
> `python3 tools/bumpbuild.py GPSDO_FreeRTOS` antes de compilar: actualiza
> `gpsdo_build_id.h`, que el sketch incluye solo para eso, y con ello el sistema
> de compilación vuelve a compilar el sketch y nada más. El número aparece en el
> banner como `build N`.

---

## Parte 2 — Grabación del firmware y la regla del sector 7

### 2.1 Cómo se reparten los 512 KB de memoria flash

| Sectores | Rango de direcciones | Contenido |
|---|---|---|
| 0 – 6 | 0x08000000 – 0x0805FFFF | **Su firmware** (384 KB; el build 73 ocupa unos 339 KB y llega al sector 6) |
| **7** | **0x08060000 – 0x0807FFFF** | **el flash ring: ajustes, calibraciones y datos aprendidos** |

El sector 7 guarda todo lo que el equipo ha aprendido sobre sí mismo:

- los ajustes guardados (algoritmo elegido, todos los parámetros del lazo, zona
  horaria),
- la calibración de la sensibilidad de sintonía del oscilador, hecha con `CT`,
- la calibración del detector de fase, hecha con `LC`,
- el modelo aprendido de deriva y amortiguamiento y el último punto de trabajo.

Reconstruir todo eso lleva una hora de trabajo en el banco. Por eso, proteger el
sector 7 es **la regla de funcionamiento más importante de todo el proyecto**.

### 2.2 La regla de oro

> **Una grabación normal nunca toca el sector 7. Un borrado completo del chip lo
> destruye.**
>
> - La grabación desde Arduino IDE, por DFU y con el bootloader de STM32duino
>   solo reprograma los sectores que ocupa el firmware (como mucho, 0–6). Sus
>   ajustes sobreviven a cualquier actualización normal del firmware.
> - «Erase Chip» en ST-LINK Utility / STM32CubeProgrammer, o `erase` sin rango
>   de direcciones en J-Link, borra el chip entero, **sector 7 incluido**. No lo
>   use nunca en un equipo en funcionamiento y calibrado.

Si graba manualmente con herramientas de ST-Link o J-Link, borre **solo** el
rango del firmware y después cargue el archivo:

```
> erase 0x08000000 0x0805FFFF
> loadbin firmware.bin 0x08000000

```

Si alguna vez se borra el sector 7, no se rompe nada. En el siguiente arranque
el firmware detecta un anillo vacío, lo formatea y arranca con los valores por
defecto: basta con repetir `CT` y `LC`, ajustar el algoritmo y la zona horaria
y ejecutar `ES`. Pierde los ajustes finos, no el equipo.

**Antes de grabar por primera vez un equipo ya terminado, haga una copia de
seguridad completa** (ejemplo con J-Link; ST-LINK Utility tiene el botón «save»
equivalente):

```
> JLinkExe -device STM32F411CE -if SWD -speed 4000
> savebin backup_full.bin 0x08000000 0x80000
> exit

```

Para restaurarla: `loadbin backup_full.bin 0x08000000`.

### 2.3 Grabación, método A — ST-Link (el más sencillo)

1. Conecte el ST-Link V2 a los pines SWD del BlackPill (SWDIO, SWCLK, GND, 3V3).
2. Arduino IDE → Tools → **Upload method: «STM32CubeProgrammer (SWD)»**.
3. Pulse Upload. Listo. El programador solo escribe lo que ocupa el sketch.

### 2.4 Grabación, método B — DFU por USB (sin programador)

> **¿Qué tipo de BOOT0 tiene su placa?** Las BlackPill de WeAct antiguas llevan
> un puente (jumper) BOOT0; las actuales (v3.1), solo un **pulsador BOOT0**.
> Siga el procedimiento que corresponda.

**Placas con puente:** ponga el puente BOOT0 en **1** y pulse RESET; la placa
aparece como «STM32 BOOTLOADER». Después de grabar, devuelva el puente a **0**
y pulse RESET.

**Placas con pulsador (v3.1), el método fiable:** desconecte cualquier
alimentación externa; **pulse y mantenga pulsado BOOT0** y conecte el cable USB
**sin soltar el pulsador**; al cabo de unos segundos suelte BOOT0: Windows no
debería avisar de «dispositivo no reconocido» y STM32CubeProgrammer verá la
placa. Grabe el firmware y pulse RESET. (Mantener BOOT0 pulsado mientras se
pulsa brevemente NRST, como se sugiere en otros sitios de internet, normalmente
*no* funciona, sobre todo con la placa ya montada en un circuito impreso.)

Windows puede pedir un controlador la primera vez; véase la nota siguiente.

### 2.5 Después de cualquier grabación: la nota sobre el USB

- Cuando el IDE termine, **pulse el botón RESET de la placa**: el dispositivo
  USB se vuelve a enumerar limpiamente y pasa del modo bootloader al puerto
  serie CDC del firmware.
- El puerto serie USB del firmware tiene **VID 0483, PID 5740** («STM32 Virtual
  COM Port»). Si Windows se niega a abrirlo, instale una sola vez el controlador
  con [Zadig](https://zadig.akeo.ie).

### 2.6 La comprobación de la flash al arrancar

Desde el build 72, el firmware comprueba, antes de poner nada en marcha, que el
programa de la flash sigue siendo el que se grabó.

- **El primer arranque tras una grabación.** La imagen contiene una palabra
  reservada para esto, que en el archivo grabado está borrada, de modo que cada
  grabación, con cualquier herramienta, la vuelve a borrar. El firmware calcula
  el CRC de la imagen y lo escribe en esa palabra:
  `Flash check: first boot after an upload - CRC32 6BF4FFFE recorded`. Es la
  única escritura que este firmware hace fuera del sector 7: una palabra por
  grabación.
- **Cada arranque posterior.** Vuelve a calcular el CRC, leyendo esa palabra
  como borrada, y compara:
  `Flash check: OK - image CRC32 6BF4FFFE, as recorded after the upload`.
- **Cuando no coinciden,** el programa ha cambiado desde su primer arranque: un
  fallo de la flash, o algo que ha sobrescrito o borrado parte de él. Ejecutarlo
  sería jugársela, así que el firmware se detiene antes de controlar el DAC
  o cualquier otra cosa, hace parpadear rápidamente el LED azul e imprime cada
  15 s:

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

El tuner muestra lo mismo como aviso. Vuelva a grabar el firmware; si escribe
`RUN`, arrancará de todos modos.

Dos limitaciones. Una grabación que ya era defectuosa desde el principio queda
registrada tal cual en su primer arranque: eso lo detecta la verificación de la
propia herramienta de grabación. Y una vez escrita la palabra, la flash difiere
del archivo `.bin` en esos cuatro bytes, así que un programador al que se le
pide solo *verificar* contra el archivo informará de una palabra que no
coincide; volver a programar el archivo la borra de nuevo.

El CRC es el de la flash tal como se programó, relleno incluido. Entre la tabla
de vectores y el programa, el enlazador deja unos bytes (8 en el build 72): el
archivo `.bin` los contiene como ceros, el `.hex` no los contiene en absoluto,
y una herramienta que programa desde el `.hex` los deja borrados. Así, un mismo
build da un CRC si se graba desde su `.bin` y otro si se graba desde su `.hex`:
460FD96D y CF75AFD9 en el build 72 tal como se compiló por primera vez (11.11,
00:02:56). Ambos son correctos y cada uno se mantiene igual en todos los
arranques; compare los CRC solo entre grabaciones hechas con el mismo tipo de
archivo.

---

## Parte 3 — Primer arranque: calibración, algoritmo, guardado

Necesita un programa de terminal (PuTTY, Tera Term, el monitor serie de Arduino
IDE o el tuner de la Parte 8; el tuner es el más cómodo).

### 3.1 Conexión

1. Conecte el USB (y/o el Bluetooth a 57600 baudios; en la configuración de
   serie ambos funcionan a la vez).
2. Abra el puerto a **115200, 8N1**. Fin de línea: CR o LF, sirven los dos.
3. Pulse **Intro**. Debería ver el prompt o el comienzo del informe de 1 Hz.
4. Escriba `H` y pulse Intro. Se desplaza la lista completa de comandos: es la
   Parte 7 de este manual, en directo.

**El registro de arranque, línea por línea.** Durante los primeros diez segundos
tras el reset se imprime una secuencia fija de mensajes. Esta es una secuencia
típica de un equipo en buen estado y ya configurado (las líneas exactas dependen
del hardware), seguida del significado de cada línea:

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

Después empieza el informe de 1 Hz (Parte 6). Qué indica cada línea:

| Línea | Significado |
|---|---|
| banner (`GPSDO v1.10.73rt` …) | identificación del firmware: versión v1.10, build 73 (`.73rt`); la hora de compilación, el CRC y el tamaño corresponden a su propia compilación. Si en su lugar ve caracteres sin sentido: velocidad incorrecta, use 115200 |
| `image CRC32 …` | suma de comprobación del programa en la flash, calculada al arrancar: identifica el binario que realmente se está ejecutando, aunque la hora de compilación de arriba esté desfasada (véase 1.8) |
| `Reset cause:` | por qué se reinició el chip. `PIN/NRST` = el botón de reset, o un programador que reinicia el chip tras una grabación; `POWER-ON/BROWN-OUT PIN/NRST` = encendido. `SOFTWARE` = reset ordenado por el firmware (`RB`, final de una grabación). `INDEP-WDG`/`WINDOW-WDG` = un watchdog (este firmware no usa ninguno: trátelo como señal de fallo). La línea adicional `-> supply dipped: check the 3V3 rail under load` aparece tras una caída de tensión (brown-out): la alimentación de 3V3 cayó bajo la carga del OCXO; arregle la fuente de alimentación, no lo ignore |
| `WARNING: built without float printf - …` | (build 79) el sketch se compiló sin Tools → C Runtime Library → **Newlib Nano + Float Printf/Scanf** (1.6): la placa funciona y su informe es correcto, pero `LB`, `CS`, `KR`/`KQ` y el informe del filtro de Kalman imprimen huecos donde deberían ir los números. Ajústelo, compile y grabe de nuevo |
| `Flash check: OK …` | el programa de la flash sigue siendo el que se grabó (build 72). En el primer arranque tras una grabación aparece en su lugar `first boot after an upload - CRC32 … recorded`. Si desde entonces el programa ha cambiado — un fallo de la flash, o algo lo ha sobrescrito —, el firmware se detiene justo aquí con `FLASH CHECK FAILED` (2.6) |
| `Flash ring: sector 7 ready` | el anillo de ajustes del sector 7 es válido |
| `Flash ring: sector 7 blank/formatted (defaults)` | anillo vacío o borrado: **normal en la primera grabación**; el firmware lo formatea y usa los valores por defecto de la compilación |
| `Settings: recalled from flash ring` | se aplicaron sus ajustes guardados (algoritmo, parámetros del lazo, zona horaria, indicadores) |
| `Settings: none stored (compile-time defaults)` | aún no hay nada guardado: es lo esperable en un equipo nuevo; siga la Parte 3 y ejecute `ES` |
| `Live store: LRN + LC applied from flash ring` | se aplicaron los datos aprendidos (calibración LC, modelo de deriva, último punto de trabajo); esta línea solo aparece en un equipo ya calibrado |
| `Initial PWM=… algo=… time_offset_min=…` | el punto de trabajo elegido al arrancar: el código PWM final (los datos en vivo prevalecen sobre los ajustes cuando son más recientes), el algoritmo restaurado y el desfase de su zona horaria en minutos |
| `GPS init: probing baud rate...` / `GPS: NMEA traffic at …` / `GPS detected at …` | se encontró el receptor y se detectó su velocidad en baudios: el firmware lo escucha por turno a 38400, 9600, 19200, 57600 y 115200 (`NMEA traffic`, o `UBX traffic` de uno que solo envía UBX) y, si no oye nada, pregunta a cada una (`GPS detected at …`). Una velocidad solo cuenta con una frase entera o una trama UBX entera cuya suma de control coincide: hasta el build 72 la pregunta tomaba cualquier byte por una respuesta, y un receptor que habla a otra velocidad también da bytes. Después se le pasa a 38400 (`GPS: now at 38400 baud`); uno que se niega se queda a su propia velocidad (`GPS: baud switch failed, reverting`) |
| `GPS: no response to baud probe, defaulting to 9600` | **ningún receptor respondió**: antes que nada, revise las conexiones con el módulo GPS |
| `GPS: disabling noisy NMEA…` / `GPS: sending UBX config…` / `UBX: CFG-NAV5 ACK` | se desactivan las frases NMEA que el firmware no usa y se configura el receptor con el modelo dinámico estacionario (CFG-NAV5); las variantes `NAK`/`no response` no son graves: el receptor simplemente conserva su configuración actual |
| `LEA-M8T: accepted CFG-TMODE2` | un receptor de temporización (clase LEA-M8T) quedó configurado para el survey-in / Time Mode; solo aparece con `GPSDO_GPS_TIMING` y un receptor de temporización |
| `GPS: receiver LEA-M8T-0, firmware TIM 1.10 - u-blox M8, a timing receiver` | lo que el receptor dice que es (`MON-VER`, build 72), preguntado antes del survey-in: modelo, firmware, generación y si admite un survey-in, lo que decide si se le envía uno y en qué mensaje (4.8). `GPS: no MON-VER answer - the receiver's generation is not known` si no lo dijo: el survey-in va entonces como antes. Desde el build 74 las líneas de su survey-in y su Time Mode empiezan con el nombre que da aquí, sin el número de variante — `LEA-M8T:`, `ZED-F9T:` —, o con su generación cuando no nombra el modelo (`u-blox 6:` en un LEA-6T o un NEO-6), y con `GPS:` si no ha dicho qué es; hasta el build 73 todas empezaban por `LEA-T:` |
| `LEA-M8T: receiver at boot: …` | lo que el receptor de temporización informó antes de que el firmware decidiera sobre el survey-in (build 72): el estado del survey-in (`valid`, `active`, duración, precisión) y su fix, o `no survey status` / `no fix status` si no respondió — hasta el build 74 el fix decía siempre `no fix status`: NAV-STATUS llega con la siguiente solución de navegación del receptor, hasta un segundo después de pedirlo, y el firmware dejaba de escuchar al medio segundo. Nunca su posición |
| `LEA-M8T: already in Time Mode … - not restarting it` | el receptor conservó su posición medida a través del reset (`valid=1`, o un fix `time-only`), así que no se inicia un survey-in nuevo. `LEA-M8T: starting survey-in (Time Mode)` en su lugar significa que hace falta uno: tras un corte de alimentación, o con un receptor que se reinició junto con la placa |
| `NEO-M8N: not a timing receiver - no survey-in is sent to it; navigation mode` | un receptor de navegación — su firmware no es de temporización, o un u-blox 6 que rechazó el Time Mode y no informa de ningún survey: no se le envía survey-in y no se vigila nada (build 72) |
| `LEA-M8T: survey-in limits 300 s, 5000 mm` | los límites con los que empieza un survey-in nuevo (build 72): `SVT` y `SVA`, o los de la compilación |
| `GNSS restart: …` | un reinicio del receptor (`GR`, build 72), paso a paso, terminado con `done in N s`; mientras tanto el lazo está en holdover (`GNSS receiver restart — auto-holdover engaged`) |
| `Hardware configured… / Timers started / Starting FreeRTOS scheduler` | inicialización interna; las tres líneas deben aparecer siempre |
| `HW: <sensor> OK (I2C …)` / `HW: <sensor> not found` | exploración del bus I2C: cada sensor indica si está presente o no. La ausencia de un sensor no es un fallo grave: el equipo funciona sin él y solo queda vacío el campo correspondiente en los informes |
| `HW: LTIC phase input enabled (PA1)` | el firmware se COMPILÓ con la ruta del detector de fase y PA1 está configurado para ella; no puede distinguir un detector montado de una entrada al aire, así que no es una comprobación del hardware (los algoritmos 10–13 dependen del detector real) |
| `TFT: init start (…)` | comienza la inicialización de la pantalla. **Si después de esta línea no aparece nada más**, el cableado del TFT o el `User_Setup.h` está mal (Parte 1.4): es el caso de «pantalla blanca o muerta, pero la consola serie funciona» |
| `TFT: … sprite FAILED — direct-draw fallback` | la pantalla funciona, pero se redibuja más despacio (no hubo RAM para los sprites que evitan el parpadeo): es estético, no un fallo |

Líneas que aparecen **más tarde**, durante el funcionamiento, y su significado:

| Línea | Significado |
|---|---|
| `LTIC: running UNCALIBRATED (run LC)` | el algoritmo 10 está activo pero `LC` no se ha ejecutado nunca: los valores de fase son nominales, no medidos. Ejecute `LC` |
| `LTIC ACQ: polarity unset — run 'LPOL -1' (or +1)` | el algoritmo 10 se niega a regular hasta que fije la polaridad (en lugar de adivinarla, se queda quieto con seguridad). Los algoritmos 11 y 12 antes suponían **+1** y regulaban de todos modos; ahora esperan igual |
| `picDIV: armed (output stopped, waiting for 1PPS sync)` | el divisor quedó armado; es normal un hueco de 1–1,2 s en su salida antes de que se sincronice con el siguiente flanco del PPS |
| `picDIV: no GPS fix or no 1PPS - arming deferred until both are back` | se pidió un armado sin fix, o sin pulso en los últimos 1,5 s (build 68): la petición queda en espera y se ejecuta cuando vuelven ambos |
| `GPS 1PPS lost — auto-holdover engaged` / `GPS fix lost — auto-holdover engaged` | se perdió la referencia — 10 s sin pulso, o el fix — y el lazo se congeló solo, pasando a holdover, es decir, al modo de retención (A.5); `GPS fix recovered — auto-holdover disengaged` aparece cuando el fix vuelve con 10 s de pulsos sin interrupción. Con `MH`, la línea termina en cambio en `manual holdover kept`, y el holdover sigue en sus manos (build 68). `GNSS integrity fault — auto-holdover engaged` y `GNSS integrity fault gone — auto-holdover disengaged` hacen lo mismo con un fallo del receptor elegido con `GI` (build 72, 4.8) |
| `PPS: … not counted since the last report - TIM2 …` | (build 79) segundos que el contador no pudo usar, indicados antes del primer informe tras ellos: cuántos intervalos, cuánto contó TIM2 en ellos y cuánto duraron según el reloj del MCU. Un intervalo largo con unos 10 millones de cuentas por cada segundo de duración: faltaron pulsos. Intervalos de unos 1000 ms con cuentas lejos de 10 000 000: los 10 MHz a la entrada del contador faltaron o llegaron perturbados (Parte 6) |
| `LEA-M8T: … survey … %` / `s) — continuing anyway` | seguimiento del survey-in; «continuing anyway» significa que el survey-in agotó su tiempo sin alcanzar la precisión objetivo; normalmente por un cielo tapado |
| `!!! FreeRTOS …` (configASSERT / STACK OVERFLOW / MALLOC FAILED) | se detectó un fallo del firmware, con el archivo y la línea o el nombre de la tarea; al mismo tiempo el LED azul parpadea rápidamente. Anote ambas cosas y reinicie el equipo: tras un `configASSERT`, con el botón de reset o cortando la alimentación, porque la consola ya no responde; tras los otros dos puede que aún funcione `RB` (E.2) |

Un equipo nuevo pide automáticamente una calibración en el primer arranque: es
posible que vea la cuenta atrás de la calibración antes que cualquier otra cosa.

### 3.2 Deje que el GPS se estabilice

- Dé a la antena una buena vista del cielo. Un alféizar sirve; una antena
  geodésica en el tejado, mejor.
- Con un receptor de temporización (M8T/F9T...) y `GPSDO_GPS_TIMING` compilado,
  al arrancar se ejecuta el **survey-in**: el receptor mide su propia posición
  durante al menos 300 s, hasta que la estimación es mejor que 5 m, y después
  pasa a **Time Mode** con la posición fija. A partir de ese momento la pantalla
  muestra `HDOP:TIME` en lugar de un número. El survey-in solo tiene que
  completarse una vez; se repite cuando el receptor se queda sin alimentación.
  Un reset de la placa sola, con el receptor alimentado, no lo repite: el
  firmware consulta antes al receptor y no toca un survey-in ya terminado (build
  72; antes, cada arranque iniciaba uno nuevo). (`SV 0` lo desactiva y `SV 1` lo
  vuelve a activar, a partir del siguiente arranque.)

  **Límites propios.** Los dos límites son los de la compilación
  (`GPSDO_SVIN_MIN_SECS` y `GPSDO_SVIN_ACC_LIMIT` en `gpsdo_config.h`) hasta que
  fije los suyos con `SVT <s>` y `SVA <m>` (build 72). Un survey-in termina
  cuando se cumplen los dos; los límites nuevos se aplican desde el siguiente, y
  `GR` reinicia el receptor y empieza uno (sección 4.8).

  **Cómo hacer permanente el survey-in.** El survey-in de 300 s / 5 m que el
  firmware ejecuta al arrancar es un compromiso: lo bastante largo para ser útil
  y lo bastante corto para que nadie tenga que esperarlo. Si puede dejar el
  receptor funcionando durante horas, haga el survey-in una vez en u-center
  y guárdelo en la configuración del módulo respaldada por batería: u-center
  **V8.29** tiene los comandos adecuados (UBX-CFG-TMODE2 para el survey-in
  y después UBX-CFG-CFG → *Save current configuration*). Un survey-in largo da
  una posición fija mejor y sobrevive a los cortes de alimentación: el firmware
  comprueba el Time Mode al arrancar y omite su propio survey-in cuando el
  receptor ya informa de uno. Es la recomendación de Alan Cashin, y la precisión
  más barata de todo el montaje.
- El calentamiento del OCXO dura 300 s (`WU 0` lo omite; déjelo activado).
- El LED amarillo está **apagado sin fix GPS y encendido fijo con fix**: cuando
  algo parezca ir mal, mírelo primero.

**¿Qué módulo GNSS?** Este firmware está construido en torno a un receptor de
temporización u-blox auténtico (clase LEA-M8T): survey-in, Time Mode, la
corrección de diente de sierra `qErr`. También disciplina el oscilador con
módulos de navegación baratos — incluidos los clones chinos de u-blox habituales
en eBay/AliExpress —, porque el lazo solo necesita estrictamente el pulso 1PPS
y las frases NMEA. Pero los clones ignoran la configuración binaria: espere
`0/4 NMEA sentences disabled`, tramas CFG sin confirmar y un arranque unos 15 s
más lento mientras vencen los tiempos de espera; no hay survey-in ni `qErr`, la
pantalla muestra siempre un HDOP numérico, y el desplazamiento adicional de la
posición se transmite a la fase: precisamente eso es lo que absorben los límites
holgados por defecto del algoritmo 12. Una peculiaridad conocida de los clones:
tras el intento fallido de configuración, algunos módulos dejan de enviar datos
y la pantalla se queda en «acquiring»; la solución es entrar en el túnel de
u-center (`T` con la velocidad del módulo, p. ej. `T 9600`) y volver a cerrarlo
con `T 0`: la nueva detección que sigue restablece el funcionamiento. Un único
conmutador del firmware lo resuelve todo: defina **`GPSDO_FAKE_UBLOX`** en
`gpsdo_config.h` y el firmware solo detecta la velocidad en baudios y no envía
nada más — un solo conmutador, al margen de las demás opciones de GPS activadas.
Aún no se ha probado en hardware (el autor no tiene ningún módulo clon); se
agradecen los informes de uso real.

### 3.3 Calibración — primero `CT`, después `LC`. El orden importa.

Estos dos comandos enseñan al firmware dos hechos físicos distintos, y el
segundo necesita el primero:

**Paso 1 — `CT` (sensibilidad de sintonía del oscilador + ganancias del lazo, ~3
minutos; ~11 con una planta de baja ganancia).** Escriba `CT` y pulse Intro. El
firmware lleva la tensión de control a tres puntos (1,5 V, 2,0 V, 2,5 V), mide
la frecuencia en cada uno, ajusta una recta y calcula **K: cuántos hercios
equivale un paso del PWM en *su* oscilador** (rango aceptado: 0,01–2 mHz/LSB).
A partir de K deduce unas ganancias PID razonables para los algoritmos 3–9
y para los lazos LTIC, y **guarda automáticamente el grupo PID** en la flash.
Con una planta de baja ganancia — un EFC de rango reducido o un DAC externo, con
K por debajo de 0,12 mHz/LSB —, una segunda pasada vuelve a medir alrededor del
punto de 10 MHz con promedios de 100 segundos, lo que añade unos ocho minutos.
No corte la alimentación mientras se ejecuta. En una placa con puente de rango
(PB14), ejecútelo en la posición que vaya a usar; la otra posición recibe
automáticamente su propio `CT` la primera vez que se coloque el puente en ella.

**Paso 2 — `LC` (calibración del detector de fase, ~5 minutos).** Escriba `LC`
y pulse Intro. El firmware arma el divisor picDIV, centra el detector, recorre
una rampa del condensador y mide los **ns por voltio**, el **offset del cero en
voltios** y el **rango en ns** del detector. Si el resultado es PASS, **se
guarda automáticamente**. Sin un `CT` previo no da un resultado útil: por eso
importa el orden. Si al armar el divisor la fase queda por debajo de la banda
del detector, `LC` espera a que su propio barrido la lleve a la banda (build 68:
como mucho dos minutos, `LC: ramp wait … s` cada 10 s, y un segundo armado si no
basta), así que en una placa así tarda algo más. Solo arma el divisor con fix
GPS y con un pulso 1PPS con el que sincronizarlo: sin ellos termina con
`LC: ERROR no GPS fix or no 1PPS to sync the picDIV to — aborting.` y restaura
el código del lazo; revise la antena y vuelva a ejecutarlo.

**Cómo mide `LC` el barrido (build 79).** Los ns por voltio son la velocidad
del barrido dividida por la pendiente de la rampa. La pendiente la da el
detector; la velocidad era, hasta el build 78, la media de 100 s del contador
de frecuencia justo antes del armado, con una resolución de 1 ns/s: ±8 % a los
6 ns/s que busca `LC`. Ahora `LC` anota además el contador en cada pulso del
tránsito y toma la velocidad de esas cuentas, justo en los segundos en que leyó
la rampa: de la recta que pasa por ellas cuando el registro está completo y es
recto y el tránsito dura 200 s o más; de sus dos extremos cuando la recta no
supera alguna comprobación; y de la media de 100 s, como antes, cuando el
registro tiene un hueco o un salto o el tránsito dura menos de 60 s. Una línea
dice cuál:
`LC: sweep rate -5.873 ns/s over 247 s, from the counter: the line through it; before the arm -6.00 ns/s`.
Una velocidad del contador cuenta como medida, así que una ejecución cuya
velocidad antes del armado solo se había supuesto
(`LC: rate not verified in band …`, `LC: no rate measurement — …`) ya no
termina en `WEAK` solo por eso. Con `SAW 1`, una velocidad medida y qErr en al
menos 9 de cada 10 lecturas, `LC` quita después de la rampa el diente de sierra
del receptor. Cada lectura se hizo en un pulso que el receptor emitió con un
desfase de hasta unos 10 ns respecto al segundo verdadero, así que corresponde a un momento del barrido desplazado en
qErr ÷ velocidad: a 6 ns/s, hasta un segundo y medio. `LC` ajusta la rampa otra
vez sobre un eje de tiempo corregido con el qErr del pulso de cada lectura, y
se queda con ese ajuste si deja menos dispersión alrededor de la curva que las
mismas lecturas ajustadas tal como se leyeron:
`LC: sawtooth taken out of the ramp's time axis - 247 samples, scatter 7.74 -> 1.14 mV`.
Si no, una línea dice por qué la rampa se ajustó tal como se leyó, y la línea
`LC: Vsat=` termina con la dispersión del ajuste que se usó. Ambas cosas vienen
del fork de Zsolt Zsiros. Un `LC` de un build anterior sigue siendo válido;
vuelva a ejecutarlo para aprovechar la velocidad medida por el contador.

Comprobación: escriba `LL` y confirme que el bloque LTIC muestra `ns_per_volt`,
`zero_offset` y `range_ns` distintos de cero. `DAC` incluso le dirá cuántos
microhercios vale un paso de salida.

**Cómo se obtiene una lectura (build 62).** Justo antes de cada flanco del PPS,
el firmware detiene todo lo demás en el microcontrolador — también las
interrupciones, durante unos quince microsegundos alrededor del flanco — y,
a partir de 5 µs después del flanco, toma 64 muestras de la tensión del
condensador directamente de los registros del convertidor, unos 110 µs en total;
ajusta una recta a esas muestras frente a sus instantes medidos con TIM2 y lee
la recta en el propio flanco, antes de que se haya fugado nada de la carga. `LB`
muestra la última ráfaga: «taken at the edge», 64 códigos decrecientes, la
recta, la dispersión alrededor de ella (2–3 códigos rms es lo normal), la
velocidad de caída expresada como constante de tiempo (unos 1,4 ms: se debe
sobre todo al propio convertidor, cada conversión se lleva alrededor del 0,12 %
de la carga, ~3 códigos; la fuga sola es mucho más lenta) y su curvatura (bend)
junto a la curvatura típica de la placa (unos −3 códigos en la placa del autor).
Toda ráfaga está un poco curvada, igual cada segundo; solo se rechaza la que se
curva 3,5 códigos o más de forma distinta a la típica de la placa. Una muestra
que se aparta de la recta más de seis códigos (y cuatro MAD) se descarta y la
recta se vuelve a ajustar, hasta veinte veces desde el build 70 (doce desde el
build 67, ocho antes): un detector que capta las interferencias de una onda
cuadrada recibe un par de picos en cada uno de sus flancos — en la placa de Dan,
cuatro o cinco pares por ráfaga, separados unos 21 µs, procedentes de algo ajeno
al GPSDO que conmuta a unos 23 kHz (persisten con el pin del PWM mantenido en
nivel bajo y aparecen y desaparecen según la hora del día) —, y con el límite de
doce se rechazaba toda ráfaga con seis pares o más. Muchas ráfagas rechazadas
como «off the line» en `LB` apuntan a una interferencia así en el detector (en
10.2, cómo la encontró Dan en su placa y qué la quitó).
Desde el build 71, en una ráfaga en la que una de cada tres muestras se aparta
de la misma manera, primero se descarta ese tercio entero, antes de descartar
ninguna muestra suelta: en algunas ráfagas las conversiones se suceden cada 16⅔
periodos de la señal de 10 MHz (en otras, cada ~17,7), así que una de cada tres
coincide con el mismo punto de su periodo, y un detector que capta sus flancos
tiene un tercio de la ráfaga desplazado los mismos pocos códigos: en la placa de
Dan, 17–30 códigos hacia arriba o 7,5 hacia abajo. Ese tercio desplazaba la
recta varios códigos, o más de veinte muestras quedaban fuera de la recta una
tras otra, y la ráfaga se rechazaba. Ahora el tercio se descarta cuando se
aparta de los otros dos más de 6 códigos y más de tres veces el ruido propio de
la ráfaga, esos dos coinciden entre sí y dos de cada tres de sus muestras se
apartan al menos la mitad de esa distancia; los veinte descartes quedan para los
picos sueltos. `LB` indica entonces
`every third conversion from #0 left out: +29.6 codes off the other two` y, si
no, a qué distancia está el tercio más alejado
(`thirds kept: the furthest -0.5 codes off the other two`). La curvatura típica
de la placa solo se aprende de ráfagas cuya recta cae dentro de la banda medida
por `LC`: un detector saturado (picDIV aún sin sincronizar, fase fuera de la
ventana) da ráfagas curvadas unos +70 códigos, y en el build 64 le enseñaron un
valor de +20, tras lo cual se rechazaban las ráfagas propias de la placa
(corregido en el build 65). Y desde el build 71 sigue los cambios de la
curvatura: en la placa del autor la curvatura crece cuando baja la lectura, unos
0,19 códigos por código, así que un salto que aleja la fase 60–100 ns durante
minutos curva cada ráfaga de forma distinta a la típica, y la típica la seguía
como mucho a un treintaidosavo de código por segundo: 131 ráfagas rechazadas por
curvatura en 16 minutos de los dos saltos del 27.10. Ahora, cuando la mediana de
la curvatura de las últimas 15 ráfagas dentro de la banda se aparta más de 3,5
códigos de la típica, la típica pasa a ese valor de inmediato (en un modelo de
esos minutos, 14–21 ráfagas rechazadas en lugar de 270–290); una curvatura que
no cambia se sigue como antes. Justo después de la ráfaga, el condensador se
descarga a través de PA1 (`GPSDO_LTIC_ACTIVE_RESET`), de modo que el siguiente
pulso lo carga desde 0 V sea cual sea la temperatura; la fuga sola, más lenta en
una placa fría, podría dejar parte de la carga de un segundo bajo la lectura del
siguiente. Antes de la ráfaga, `LB` imprime contadores desde el arranque: si se
captó el flanco, si la recta se aceptó (y, si no, por qué) y cuántas veces se
mantuvo la lectura anterior — que se mantiene, junto con el qErr del receptor
que le corresponde, hasta 3 s cuando no se captó el flanco o se rechazó la
recta, y también cuando la compuerta de valores atípicos retiene un salto —;
desde el build 71, también en cuántas ráfagas se descartó un tercio y cuántas
veces la curvatura típica se desplazó de inmediato
(`every third conversion left out 12, typical bend moved 3`). `LRM 0` lee en su
lugar la mediana de dieciséis conversiones más lentas, como hasta el build 60
(para comparar; no se guarda). Los dos modos leen la fuga en instantes
distintos, así que una calibración `LC` pertenece al modo en que se hizo: tras
actualizar al build 62, ejecute `LC` una vez más.

Mientras se espera una ráfaga — desde 150 ms antes de cada flanco hasta 2 ms
después —, la línea de comandos retiene su salida: el texto que salía por el
puerto Bluetooth en el instante del flanco elevaba la lectura de ese segundo
hasta ~20 ns. Por eso, un listado largo como el de `LB` sale con una breve pausa
cada segundo; no se pierde nada.

### 3.4 Elegir el algoritmo

- **`LA 12`** — el acumulador multinivel (según Alan Cashin). La opción probada:
  mantiene la fase en unos pocos ns RMS y corrige, de media, cada pocos minutos.
  **Línea recomendada.**
- **`LA 11`** — el lazo PI continuo de Lars Walenius. El clásico maduro y suave;
  excelente comportamiento a largo plazo con un solo mando (`LTC`).
- **`LA 13`** — el filtro de Kalman (Parte 4.6). El más nuevo: decide cuánto
  creer a cada lectura a partir de las varianzas y no de una constante, y toma
  de `CT` y `LC` todos los valores que necesita. No hay nada que ajustar. **El
  simulador lo sobrevaloró**: en el banco real lo limita la deriva lenta del
  cero de su propio detector y, en la métrica de lectura de fase, queda por
  detrás del algoritmo 11 (véase en 4.6a por qué esa métrica puede ser injusta
  con él y qué pregunta sigue abierta). Es más nuevo que el 12 y tiene menos
  horas de funcionamiento en hardware: la línea recomendada de arriba se
  mantiene; el 13 es el que conviene vigilar.
- `LA 10` — lazo de fase de tres etapas (ACQ→DPLL→LOCK). Sólido, con más
  parámetros.
- Los algoritmos 0–9 son la colección histórica: funcionan y están congelados;
  véase la Parte 4.

`LA` sin argumento muestra el algoritmo actual. Elegirlo **no lo guarda**: véase
el paso 3.6.

### 3.5 Extras recomendados

- **`SAW 1`** — corrección del diente de sierra. El error de cuantización del
  pulso 1PPS del receptor (±8…±25 ns, que se informa cada segundo como `qErr`)
  se resta de la fase medida. Con un receptor de temporización es precisión
  gratis; actívela.
- **`TZ <ciudad>`** — hora local con horario de verano (p. ej. `TZ Madrid`,
  `TZ Adelaide`), o `TO 1` para un desfase fijo, y `LT 1` para mostrar la hora
  local en lugar de UTC. `H TZ` explica el formato de las reglas si su zona no
  está en la lista.
- **`PO <Pa>`** — corrección que se suma a la lectura de presión del BMP280
  (−5000..5000).
- **`AO <m>`** — corrección que se suma a la **altitud del GPS** en la pantalla
  y en la telemetría (−3000..3000 m). Corrige la altitud mostrada para que
  coincida con su altitud real sobre el nivel del mar, p. ej. si el modelo del
  geoide se desvía 30 m: `AO 30`.

### 3.6 Guardar todo — `ES`

Escriba `ES` y pulse Intro. Así se escriben **todos** los ajustes y los datos en
vivo (aprendidos) en el anillo de ajustes del sector 7. A partir de ese momento,
un corte de corriente no hace perder nada.

Unos pocos comandos de preferencias se guardan **solos** en el momento de
fijarlos y se lo indican: la respuesta incluye `[auto-saved: …]`. Entre ellos:
`TZ`, `TO`, `LT` (grupo de zona horaria), `WU`, `SPL`, `SV` (indicadores), `PO`,
`AO` (correcciones), además de `CT` (guarda automáticamente el grupo PID que
acaba de ajustar) y un `LC` superado con éxito (se guarda en el anillo de datos
en vivo); la Parte 7 los enumera todos.

Todo lo relacionado con el **lazo** — ganancias (`KP/KI/KD/IL`), todos los
parámetros LTIC y de Lars, los ajustes del algoritmo 12 y la propia elección con
`LA` — permanece en RAM hasta que lo guarde. Cada uno de esos comandos responde
con una indicación del tipo `[not saved — run 'ES LTIC' to keep it]`: ejecute el
guardado del grupo indicado o, simplemente, recuerde: **después de una sesión de
ajuste, `ES`**.

### 3.7 Qué aspecto tiene un equipo en buen estado

- La palabra de tendencia (en la pantalla y en la línea `PWM:` del informe)
  llega a **`LOCK`** y se mantiene; con el algoritmo 12, los destellos breves de
  `CORR`/`ZC` son *normales y sanos* (una corrección es el algoritmo
  comprobándose a sí mismo según lo previsto; la pantalla los sigue contando
  como enganche).
- La fase (`dph:` en el informe) oscila en torno a cero dentro de unas decenas
  de ns y siempre vuelve: no debe alejarse cada vez más.
- Las ventanas de frecuencia se van cerrando: `100s:` en milihercios bajos,
  `1ks:` en microhercios, en una o dos horas.
- `CS` (estadística de correcciones) muestra valores RMS pequeños y estables que
  no crecen de una hora a otra.
- En el TFT, el número grande de frecuencia está en **verde**.

En un banco tranquilo y con el algoritmo 12, espere: fase de 5–20 ns RMS,
correcciones de unos pocos LSB cada pocos minutos y una desviación de Allan del
orden de 1e-11…1e-12 a partir de 1000 s. Cerca de un radiador, de una puerta que
se abre o al sol directo, los números serán peores: es física, no un fallo.

---

## Parte 4 — Los catorce algoritmos (0–13) y sus parámetros

Todo se basa en una sola idea: el firmware mide la frecuencia del OCXO con un
contador con tiempo de puerta (TIM2), mide la fase del GPS respecto al OCXO con
el detector LTIC y ajusta la tensión de control (el PWM, que hace de «DAC»:
65536 pasos, ~48,8 µV por paso con 16 bits; con `GPSDO_PWM_DITHER` la resolución
efectiva es de 24 bits, unos 0,2 µV por paso). Convenio de signos: error medido
`e = freq − 10 MHz`; si `e > 0`, el oscilador va rápido y el PWM debe **bajar**
(para un EFC de sensibilidad positiva; `LPOL` / la gestión de la polaridad cubre
los EFC invertidos).

> Si fase, error de frecuencia o PID son conceptos nuevos para usted, deténgase
> aquí y lea el [Apéndice
> A](#apéndice-a--cómo-funciona-un-gpsdo-en-palabras-llanas) (qué persigue el
> lazo y por qué debe ser suave) y el [Apéndice
> B](#apéndice-b--pid-para-reacios) (qué hacen realmente las letras P, I y D).
> Diez minutos de lectura harán comprensibles todos los parámetros que siguen.

La línea `Learn:` del informe indica el algoritmo activo; el tuner elige
a partir de ella, automáticamente, el conjunto de gráficas.

### 4.0 El menú

| # | Nombre (como se muestra) | En una frase | Estado |
|---|---|---|---|
| 0 | primitive | el regulador escalonado original de André Balsa, ciclo de 429 s | por defecto en un equipo nuevo |
| 1 | forced-drift | +1 LSB cada 1000 s — caracterización del oscilador | diagnóstico |
| 2 | random-walk | ruido de ±1 LSB cada 5 s — medida del nivel de ruido | diagnóstico |
| 3 | FLL-PID-man | PID sobre la media de frecuencia de 100 s | clásico |
| 4 | PLL-PI-man | PI sobre la fase, ciclo de 10 s | clásico |
| 5 | PLL-PID-man | como el 4, con su propio juego de parámetros | clásico |
| 6 | FLL-PID-gen | FLL PID, parámetros obtenidos con un algoritmo genético | clásico |
| 7 | PLL-PID-gen | el veterano PLL de siempre; su Kp guarda el resultado de CT | clásico |
| 8 | hybrid-FLL-PLL | mezcla sigmoidal del 6 y el 7 según el tamaño del error | clásico |
| 9 | NN-MLP | pequeña red neuronal + corrección térmica aprendida en holdover | clásico |
| 10 | LTIC-3stage | máquina de estados ACQ→DPLL→LOCK sobre el detector de fase | línea recomendada |
| 11 | LTIC-Lars | lazo PI continuo de Lars Walenius sobre la fase | línea recomendada |
| 12 | multi-level | acumulador multinivel de Alan Cashin | línea recomendada |
| 13 | kalman | filtro de Kalman de tres estados — fase, frecuencia, envejecimiento | el más nuevo |

Los algoritmos 0–9 están **congelados**: se mantienen porque funcionan y porque
el juego de parámetros del algoritmo 7 sirve además para guardar la calibración
CT. El desarrollo nuevo se centra solo en los algoritmos 10/11/12/13.

Selección: `LA <n>` (se guarda con `ES ALGO`). Un equipo nuevo arranca siempre
con el algoritmo 0: elija el suyo y guárdelo una vez, y se quedará para siempre.

**Cambiar entre 11, 12 y 13 (build 79).** Un `LA 12` o `LA 13` mientras otro
de los tres está enganchado hace el relevo en caliente; el cambio al 11 arranca
en frío, como antes. El algoritmo 13
arranca de la fase de este segundo y de la frecuencia de 100 s del contador,
que el lazo enganchado ya ha llenado, en vez de partir de cero: antes tomaba
el movimiento normal de los primeros segundos por frecuencia y el DAC lo
perseguía; en una simulación del cambio desde un 11 enganchado, el mayor
movimiento del DAC en los diez minutos siguientes bajó de 20–46 LSB a 11–21.
El algoritmo 12 deja el picDIV como lo dejó el lazo saliente, en vez de armarlo
una vez cuando la fase que encuentra está más allá de su umbral de
adquisición. Desde un lazo no enganchado, o desde otro algoritmo, el arranque es
en frío, como antes, y lo mismo justo después de un holdover, el modo de prueba
o una calibración, cuando ningún lazo ha dado pasos. Del fork de Zsolt Zsiros.

### 4.1 Algoritmos 0–2 (diagnóstico)

Sin parámetros. El 0 cambia el PWM a saltos cuando las medias de frecuencia
cruzan umbrales fijos. El 1 varía el PWM en rampa lineal (caracterización del
EFC). El 2 inyecta ruido (medida del nivel de ruido del lazo). No los necesitará
en el uso normal.

### 4.2 Algoritmos 3–9 (los clásicos) — parámetros con KP/KI/KD/IL

`KP <algo> <val>` / `KI` / `KD` fijan las ganancias (algoritmos 3–7, valor
0..100000); `IL <algo> <val>` fija el límite del integrador (algoritmos 3–9,
100..100000). `LP [n]` los lista. Valores por defecto (también el punto de
partida de `CT`, que después los sustituye por valores basados en la medida):

| algo | Kp | Ki | Kd | I_LIMIT |
|---|---|---|---|---|
| 3 | 70,0 | 0,70 | 175,0 | 9000 |
| 4 | 1000 | 0,020 | 2,0 | 7000 |
| 5 | 1000 | 0,020 | 2,0 | 10000 |
| 6 | 205 | 0,264 | 14950 | 13000 |
| 7 | 1000 | 0,020 | 2,0 | 10000 |
| 8 | — | — | — | 13000 |
| 9 | — | — | — | 450 |

Extras: el algoritmo 8 tiene `BC` (punto de cruce de la mezcla, por defecto
0,024 Hz) y `BS` (escala de la mezcla, 0,012 Hz): el centro y la anchura de la
sigmoide que deciden cuánto FLL y cuánto PLL se mezclan para un error dado; el
algoritmo 9 tiene `NS` (paso máximo, por defecto 175 LSB). Para guardarlo:
`ES PID`. Sinceramente: después de `CT` no debería necesitar tocarlos; para eso
está CT.

### 4.3 Algoritmo 10 — LTIC de tres etapas

Máquina de estados sobre el detector de fase: **ACQ** (captura guiada por la
frecuencia, que además recentra la rampa del detector) → **DPLL** (ciclo de 2 s,
frecuencia + fase) → **LOCK** (correcciones cada `LIV` segundos a partir de una
estimación con un par de ventanas).

Parámetros (todos se guardan con `ES LTIC`; `LL` los lista todos):

| Comando | Significado | Rango / por defecto |
|---|---|---|
| `LAT` | umbral de fase para ACQ | ns, por defecto 100 |
| `LDT` | umbral de deriva para pasar de DPLL a LOCK | 1e-13..1,0, por defecto 5e-10 |
| `LIV` | intervalo entre correcciones en LOCK | 1..600 s, por defecto 300 |
| `AQP/AQI/AQD/AQL` | PID de la etapa ACQ | 0..100000 |
| `DPP/DPI/DPD/DPL` | PID de la etapa DPLL | 0..100000 |
| `LKP/LKI/LKD/LKL` | PID de la etapa LOCK | 0..100000 |
| `LPOL` | polaridad PWM→fase, −1/0/+1 | 0 = sin fijar: el lazo se detiene |
| `LCV` | tensión objetivo del centrado en ACQ | 0 (= auto, centro del rango) .. 3,3 |
| `ACG g [cap]` | ganancia del centrado [paso máximo] | 50..20000 LSB/V [5..1000 LSB] |
| `FA`/`FAD`/`FAL` | ventana de la media de frecuencia del término de amortiguamiento (ambas / DPLL / LOCK) | 10, 100 o 1000 s |

`ltic_autotune` (parte de CT/LC) rellena las ganancias de las etapas a partir de
la sensibilidad medida, así que la secuencia de puesta en marcha ya ajusta este
algoritmo. Si el lazo no sale nunca de ACQ, compruebe `LPOL`: el lazo avisa y se
detiene hasta que lo fije.

### 4.4 Algoritmo 11 — LTIC-Lars, PI continuo

El lazo de Lars Walenius, portado fielmente. Un único regulador PI evaluado cada
segundo, con un prefiltro adaptativo; enganche cuando la fase filtrada se
mantiene dentro de `LPL` ns durante `LTC × LPF` segundos. Detector saturado →
captura automática guiada por la frecuencia, con un único rearmado del picDIV
permitido.

| Comando | Significado | Rango / por defecto |
|---|---|---|
| `LG` | ganancia del lazo. **0 = automática a partir de CT** (recomendado) | 0..10000 |
| `LD` | amortiguamiento | >0..1000, por defecto 3 |
| `LTC` | constante de tiempo del lazo: **el único mando** | 1..600 s, por defecto 60 |
| `LFD` | divisor del prefiltro (prefiltro = LTC/este valor) | 1..100, por defecto 2 |
| `LTO` | fase objetivo en el detector | 0..3,300 V, por defecto 2,111 V |
| `LPL` | ventana de fase para el enganche | 1..10000 ns, por defecto 100 |
| `LPF` | factor de mantenimiento del enganche (tiempo = LPF × LTC) | 1..100, por defecto 5 |
| `LTK` | compensación anticipativa de temperatura, pasos de DAC por paso de ADC | −32000..32000, 0 = desactivada |
| `LTR` | temperatura de referencia | 0..3,300 V |

Guía de ajuste en una frase: deje `LG 0`, fije `LTC` según la suavidad con que
quiera que actúe el lazo (60 s es un buen comienzo; 240 s calma un emplazamiento
ruidoso; un valor más corto solo añade ruido) y deje el resto por defecto. Todo
se guarda con `ES LTIC`. La pestaña **LTIC-Lars** del tuner muestra exactamente
estos campos.

### 4.5 Algoritmo 12 — el acumulador multinivel

Portado del GPSDO con PIC de Alan Cashin (MIS42N) y perfeccionado durante las
versiones v1.04–v1.06. No tiene ningún tiempo de ciclo fijo: **el tamaño del
error elige el tiempo de promediado.**

**Cómo funciona, en palabras llanas.** Cada segundo, la lectura de fase entra en
una escalera de acumuladores. El nivel *n* promedia durante 2^(n+1) segundos: la
escalera abarca 2, 4, 8, … 2048 s (11 niveles). Cada nivel guarda un par de
valores (A = mitad más antigua, B = mitad más reciente). Cuando se completa un
par, se calculan dos números: la **pendiente** (B − A = error de frecuencia en
ese intervalo) y la **fase extrapolada** (3B − A = fase en este momento). Si la
fase está dentro del límite de ese nivel, el par se suma y sube un nivel (el
doble de promediado). Si supera el límite, la corrección se aplica de inmediato,
la escalera se reinicia y la corrección se reparte suavemente a lo largo del
intervalo del que procede (mínimo 64 s: «un GPSDO quiere que un error grande se
corrija con suavidad»; el mínimo del propio Alan es de 16 s, elegido para que
una corrección durante el calentamiento no pueda exigir una tensión de control
fuera del rango del DAC; un mínimo menor significa pasos mayores, y uno mayor,
una recuperación de fase más lenta). Independientemente de ello, al llegar al
nivel `MR` (por defecto 7 = 256 s) se fuerza una corrección aunque no se haya
superado ningún límite; de lo contrario, una deriva lenta nunca recibiría
respuesta.

Cada corrección tiene hasta tres partes, y es deliberado: anular el error de
**frecuencia** medido, llevar la **fase** de vuelta a cero y no hacer nunca una
cosa sin la otra. Después, un truco que Alan considera esencial: el
desplazamiento deliberado (slew) se recuerda y, en la primera lectura de fase
que cruza el cero en la dirección esperada, se retira exactamente ese
desplazamiento (**ZC**, cancelación en el paso por cero), con lo que el
oscilador queda en la frecuencia correcta *y* sin error de fase.

La prueba del paso por cero se arma **solo después de una corrección provocada
por un límite**, que es la regla de Alan. Una corrección programada (el nivel
`MR`) se dispara por temporizador, con la fase donde esté en ese momento, así
que no hay ningún sobreimpulso que esperar; y un ZC no vuelve a armar la prueba,
porque él *es* la cancelación. Armarla en cualquiera de los dos casos permitiría
que un cruce sin relación, minutos después, retirara un paso calculado con una
pendiente obsoleta.

Tendencias propias del 12: `WAIT` (aún sin datos) → `SYNC` (5 s de
estabilización tras armar el divisor) → `FLL` (detector saturado, captura por
frecuencia) → `NOPH` (sin fase válida, PWM congelado) → `ACQ` → `LOCK` (>16 s de
calma real **y** frecuencia en su sitio; las correcciones y los ZC *no*
reinician el contador de calma: son señal de salud, no ruido). Los destellos
transitorios de `CORR` / `ZC` son normales. `NoCT` significa: la ganancia es
automática pero `CT` no se ha ejecutado nunca; ejecute `CT`. `NoPL` significa
que la polaridad del EFC no está fijada: el lazo se detiene hasta que fije
`LPOL -1` o `1`.

**Parámetros** (`ES ALGO`; `ML` lo lista todo, incluida la estimación actual del
ruido a 1 sigma):

| Comando | Significado | Rango / por defecto |
|---|---|---|
| `MG` | ganancia, LSB por ns de fase. **0 = automática a partir de CT** | 0..10000, por defecto 0 (auto) |
| `MR` | nivel en el que se fuerza una corrección | 0..10, por defecto 7 (256 s) |
| `MM` | cómo llega una corrección al pin: 1 = modo tranquilo (véase abajo), 0 = la ruta original | 0..1, por defecto 1 |
| `MF` | de dónde salen los límites de cada nivel: 0 = por defecto (la fórmula con sigma), 1 = tabla guardada, 2 = fórmula con sigma, 3 = ajuste a la medida | 0..3, por defecto 0 |
| `MFT` | con MF 3: segundos objetivo entre correcciones provocadas por el ruido | 0 (=3600) o 2048..65535 s |
| `MLP n v` | fija una fila de la tabla guardada de límites de 11 niveles, la que usa `MF 1` (`MLP n` la muestra, `ML` muestra la tabla en uso) | nivel 0..10, valor en nanosegundos |

**Modo tranquilo (`MM 1`, por defecto desde el build 60).** Una vez que la fase
está dentro de `LAT`, cambian dos cosas y la aritmética de la jerarquía no:
a partir del nivel de 128 s, el término de frecuencia se toma entero en lugar de
a la mitad; y la salida se acerca a una corrección a no más de 1 LSB por segundo
(un cambio de más de 32 LSB — adquisición, FLL, un armado — sigue aplicándose de
inmediato), y el paso por cero retira exactamente el desplazamiento que se
aplicó, fracción incluida. El build 60 hizo además que los niveles por debajo de
ese límite necesitaran el triple de su límite y ligó el límite a `MR`. Con ambas
cosas, la placa registró 6,1 ns con `MR 7` y 9,5 con `MR 10`, frente a 2,7 del
algoritmo 11 esa misma semana; en una simulación calibrada con esas ejecuciones,
quitarlas da 5,2 ns con `MR 7` y 5,1 con `MR 10` (`MM 0`: 6,1 y 5,6), así que el
build 61 quitó ambas. El PWM se mueve una quinta parte de lo que se mueve con el
algoritmo 11, que aun así mantiene la fase más o menos el doble de ajustada; los
impulsos son la forma en que este algoritmo mueve la fase. Por debajo de `MR 6`,
ninguna corrección llega a 128 s y el término de frecuencia sigue tomándose a la
mitad. `MM 0` es la ruta original, sin cambios, para una comparación A/B en una
misma placa.

La tabla de límites por defecto es la del propio Alan (escalada de su detector
de 25 ns a este de ~1 ns). En nanosegundos por intervalo es: L0 462, L1 400, L2
331, L3 264, L4 191, L5 164, L6 126, L7 117, L8 108, L9 103, L10 63 ns. `ML` la
marca como **UNTUNED** (solo la fila de 128 s se derivó alguna vez de una
especificación): tómela como un punto de partida probado, no como un dogma. Su
origen, en palabras del propio Alan, es un **escenario de recepción del peor
caso**: los números se calcularon para un NEO-6 con una antena de interior, cuyo
1PPS puede desviarse ±100 ns durante periodos cortos (±30–40 ns de media). La
tabla es holgada a propósito: está dimensionada para el peor receptor que el
diseño pueda encontrarse, no para el hardware de clase LEA-M8T que este montaje
suele llevar.

**¿Qué MF conviene usar?** Resultados reales de dos placas:

- **Emplazamiento tranquilo (antena de interior junto a una ventana, temperatura
  estable):** la fórmula con sigma (`MF 2`) o la medida (`MF 3`) funcionan: el
  lazo se escala solo y corrige cada pocos minutos.
- **Emplazamiento ruidoso (taller con una puerta, radiador cerca, corrientes de
  aire):** el escalado automático puede oscilar en el nivel 0 (límites más
  estrechos que el desplazamiento real causado por el entorno). Allí, la tabla
  holgada guardada de Alan (`MF 1`) resultó mucho más estable. Si ve
  correcciones constantes en el nivel 0, cambie a `MF 1`.

La tabla guardada es la que fija `MLP` y guarda `ES ALGO`, y desde el build 78
nada más escribe en ella: la fórmula con sigma y el ajuste a la medida guardan
sus tablas en la RAM, y `ML` muestra la que está en uso. Hasta el build 77
escribían las suyas en la tabla guardada en cada recálculo, así que un valor de
`MLP` no duraba, `ES ALGO` guardaba la tabla automática como si se hubiera
fijado a mano y `MF 1` daba la última tabla automática en lugar de la de Alan.
Si se usó `ES ALGO` con `MF 0`, `2` o `3` antes del build 78, la tabla guardada
puede contener todavía esos valores: vuelva a introducir con `MLP` la tabla de
Alan (más arriba) antes de confiar en `MF 1`.

Detrás de ambos resultados está la intención de diseño declarada por Alan, que
conviene conocer antes de ajustar: *«no queremos que el algoritmo funcione con
límites, queremos que funcione con correcciones programadas a intervalos
definidos»*. La corrección por nivel (`MR`) debe ser el mecanismo principal,
y los límites, solo una red de seguridad para el calentamiento y las anomalías
de recepción: precisamente por eso su tabla es holgada. Una tabla estrecha que
se dispara constantemente trabaja, según esa filosofía, en contra del algoritmo
y no a su favor.

La ganancia (`MG`) es propia del **oscilador**; los límites, del **ruido del
emplazamiento**: precisamente por eso se fijan con comandos distintos y por eso
`MF` permite combinar una ganancia medida con una tabla ajustada a mano.

**En el tuner:** la página algo 12 de la pestaña **LTIC (algo 10-13)** tiene los
cuatro parámetros escalares y la tabla completa de límites de 11 filas con
botones Send/Read/List, y las gráficas en vivo pasan automáticamente al conjunto
del algoritmo 12 (`ph`, error de fase; nivel; número de correcciones; sigma;
número de ZC). Las casillas de la tabla son la tabla guardada, la que usa
`MF 1`, leída con `MLP n` y enviada con él; **List** imprime `ML`, con la tabla
en uso (build 79).

### 4.6 Algoritmo 13 — el filtro de Kalman (original de este proyecto)

Los algoritmos 10, 11 y 12 responden a la misma pregunta — *¿cuánto debo creer
la lectura de fase de este segundo?* — con un número decidido de antemano: la
etapa de una máquina de estados, una constante de tiempo, un nivel en una tabla
de umbrales. Este la responde a partir de las varianzas y vuelve a responderla
cada segundo.

Lleva tres estados — **fase**, **frecuencia** y **envejecimiento** —, cada uno
con su covarianza. Sabe cuánto ruido tiene su detector porque lo mide, y con qué
rapidez deriva su oscilador porque también lo mide, así que el peso que da
a cada lectura es el que indiquen esos dos números en ese momento. Con tiempos
de promediado cortos, cuando el detector es ruidoso y el OCXO está tranquilo, se
apoya en el oscilador; con tiempos largos, cuando el OCXO deriva, cede ante el
GPS.

**Lo que cuesta.** Tres estados y una medida *escalar*, así que la inversión de
matrices de los libros de texto se reduce a una sola división: unas 140
multiplicaciones-acumulaciones y 36 bytes, una vez por segundo; aproximadamente
un microsegundo del núcleo M4F. La afirmación de que un filtro de Kalman exige
un Cortex-A o una FPGA se refiere a filtros GNSS de veinte estados, no a este.

**El holdover sale gratis.** El estado incluye la frecuencia y el envejecimiento
con sus covarianzas, así que perder la fase no es un caso especial: el filtro
deja de actualizar el estado, pero sigue prediciendo y sigue regulando. La
tendencia muestra `NOPH`.

**Usa dos medidas.** La fase del detector LTIC y la frecuencia del contador con
tiempo de puerta TIM2. Esta segunda no es un añadido: con el picDIV sin
sincronizar no hay ninguna fase válida, y un filtro con solo una medida de fase
se queda entonces *sin ninguna* medida: predice a partir de un estado que sigue
a cero y el oscilador se aleja. TIM2 es además lo que permite verificar el
detector: la frecuencia es la derivada de la fase, así que en una ventana la
fase **debe** moverse tanto como la suma de los errores de frecuencia. Un
detector que no se mueve cuando TIM2 dice que debería moverse no está midiendo
nada, y el lazo vuelve a armar el picDIV y regula solo con la frecuencia hasta
que el detector se comporta.

**Todo se deduce de `CT` y `LC`.** Nada en él es una constante medida en el
banco de otra persona: el cuanto propio del detector (`ns_per_volt × 3.3/4096`)
fija el valor inicial del ruido de medida y su mínimo, la mitad de la banda del
detector fija la covarianza en un arranque en frío, la banda recorrida en un
horizonte fija la de la frecuencia, y `R/KT³` fija el valor inicial del ruido de
proceso. Si vuelve a ejecutar `CT` o `LC`, los valores se ajustan en un segundo.
Al arrancar, el filtro imprime una línea con lo que ha deducido:

```
KAL: from CT/LC  res 1.01ns  R0 2.52ns  Q0 0.000006600  P0 1500ns  lim 939LSB  arm<0.25Hz
```

**Dos ruidos de proceso, no uno.** El modelo de reloj que implementa este filtro
incluye `Sf`, el ruido blanco de frecuencia, que se manifiesta como un camino
aleatorio de la fase, y `Sg`, el camino aleatorio de la frecuencia:
`Q = [[Sf·t + Sg·t³/3, Sg·t²/2], [Sg·t²/2, Sg·t]]`. Hasta el 01.09 solo existía
aquí `Sg`, y esa única omisión era toda la causa de la sobreactuación: sin `Sf`,
la única forma de explicar una fase que se movió más de lo previsto es decidir
que la que se desplaza es la *frecuencia*, lo que aumenta la ganancia que
escribe el estado de frecuencia, que es lo que sigue el DAC. `Sf` se mide ahora
en lugar de adaptarse: las diferencias de fase con retardo 1 y con retardo 16
contienen `sigma_R² + Sf·k/2`, así que dos retardos separan el ruido blanco del
camino aleatorio donde uno solo no puede; y una diferencia que no supera dos
sigmas del ruido de su propio estimador se informa como cero, que con un
detector limpio es la respuesta correcta. `KL` la muestra junto a `R` y `Q`.

**Q se adapta, pero no puede adelantarse a su horizonte.** El filtro ajusta el
ruido de proceso `Q` hacia el valor que hace que sus propias innovaciones tengan
el tamaño que predijo. Eso tiene un sesgo sistemático, y en el banco se
manifestó: cuando el error del detector está *correlacionado* — un cero que se
desplaza a lo largo de minutos —, las innovaciones son mayores de lo que el
filtro espera por una razón que no tiene nada que ver con el oscilador, así que
`Q` sube segundo a segundo hasta que la covarianza crece lo suficiente para
explicarlas. Se detiene, pero se detiene alto. El 30.08 la placa funcionaba con
`Q` 195 veces su valor inicial: un filtro cinco veces más rápido que el
horizonte con el que se le había pedido regular, que movía el DAC 1,80 LSB por
segundo frente a 0,49 del algoritmo 11 esa misma noche, sin una fase mejor
a cambio.

`(R/Q)^(1/3)` es un tiempo, y es la constante de tiempo propia del filtro;
`Q = R/KT³` es exactamente la orden *funciona tan rápido como el horizonte que
se te ha dado*. Así que ahora la adaptación está limitada ahí: **el filtro no
puede funcionar más rápido que `KT`**, tomando `R` tal como se mide y no como
valor inicial, que es lo que hace que la regla signifique lo mismo en todas las
placas. Medido con dos plantas, cinco semillas de ruido y tres niveles de
desplazamiento del detector: ADEV a tau cortos reducido a la mitad, movimiento
del DAC 2,4× menor, a costa de un 7 % más de desviación típica de la fase. No se
pierde nada al impedir que `Q` absorba el error correlacionado del detector,
porque `R` ya lo contiene: `R` se mide a partir de diferencias tomadas con un
retardo de dieciséis segundos, así que un cero que se desplaza a esas escalas
queda en el ruido de medida, que es donde debe estar. ¿Quiere un lazo más
rápido? Acorte `KT`: ahora es lo único que lo acelera. Un valor que fije usted
mismo con `KQ` se usa tal cual: el límite se aplica a la adaptación, no a usted.
`KL` muestra `[at ceiling]` cuando Q está contra ese límite. Eso por sí solo no
significa que `KT` sea demasiado largo, aunque hasta el build 70 este manual
y `KL` lo decían: lo que empuja Q hacia arriba procede tan a menudo del
desplazamiento lento del lado del GPS, o del detector, como del oscilador — y un
lazo más rápido lo copia —, y en la placa de Dan Wiering (28–29.10) `KT 1000`
estaba en el límite y aun así fue mejor que `KT 500`: ADEV plana en 2,9·10⁻¹² de
40 a 400 s, frente a una joroba de 4·10⁻¹² a 100–150 s. Compare los valores de
`KT` por su ADEV, con una ejecución para cada uno.

**Parámetros** — los cuatro son opcionales y los valores por defecto son los que
conviene usar:

| Comando | Por defecto | Significado |
|---|---|---|
| `KR [ns]` | `0` = medir | Ruido de medida. Cero significa «mídelo a partir de las diferencias del propio detector con un retardo de dieciséis segundos»: ruido blanco y desplazamiento lento del cero juntos, que es lo que se quiere. Fíjelo solo para inmovilizar el filtro en un experimento. |
| `KQ [v]` | `0` = adaptar | Ruido de proceso, (ns/s)² por segundo. Cero significa «adáptalo a partir de la secuencia de innovaciones». |
| `KT [s]` | `100` | Horizonte de fase: con qué rapidez el control anula la fase estimada. Más corto sigue más de cerca al GPS; más largo se apoya en el oscilador. Fija también la paciencia de la prueba de atasco: si la fase está lejos durante cinco horizontes, se vuelve a armar el picDIV. Desde el build 67, un arranque en frío usa como mucho 100 s de él (véase `KT` más abajo). |
| `KL` | — | Lista el estado: fase, frecuencia y envejecimiento, el grado de confianza en cada uno, la R y la Q en uso y cuántas lecturas descartó la compuerta de innovación. `[at ceiling]` junto a Q significa que la adaptación está contra su límite. |

`KR`, `KQ` y `KT` se guardan en el momento de escribirlos, en su propio registro
del anillo de ajustes: no hace falta `ES`, y un firmware anterior simplemente
nunca lee ese registro.

**La línea Learn** tiene este aspecto:

```
Learn: algo=13 (kalman) ph=-12.4ns f=-118.30ps/s sig=2.48ns R=2.64 rej=3 arm=1
```

— la fase y la frecuencia que el filtro *cree* (no la lectura de este segundo,
que es justamente para lo que sirve tener un filtro), cuánto cree en la fase, el
ruido de medida que ha medido, cuántas lecturas rechazó la compuerta de
innovación y cuántas veces ha vuelto a armar el divisor. `HOLD=<s>` aparece
cuando funciona solo con el modelo, y `KF` mientras se anula una perturbación
con el horizonte `KF` (build 69).

**En el tuner:** la gráfica superior muestra la estimación de fase del filtro
con `Vphase` y las guías de su banda debajo, porque la pregunta que este lazo
plantea con más frecuencia es si el detector está vivo.

**Medido con el simulador** (`tools/loopsim`, cinco semillas de ruido, dos
plantas, ruido blanco del detector): desviación típica de la fase **0,81 / 1,20
ns**, frente a 3,07 / 4,20 del algoritmo 12 y 3,62 / 7,39 del algoritmo 11. **El
banco no está de acuerdo, y el banco tiene razón**: repetir la simulación de las
mismas plantas con un desplazamiento lento del cero del detector invierte el
orden (11: 7,45 → 10,07 ns; 13: 1,22 → 7,23), y en el hardware real el 29–30.08
la misma placa midió 2,96 ns (11) frente a 5,2–5,9 ns (13), con un suelo de
ruido plano a tiempos de promediado intermedios: el nivel del desplazamiento
propio del detector, independiente del ancho de banda del lazo. El ruido del
simulador era demasiado blanco; tome sus números como relativos, nunca como
absolutos (4.6a).

---

### 4.6a Cómo transcurre un segundo del lazo — y qué mueven los mandos

**Un segundo, en orden.** *Predicción*: el estado (fase, frecuencia,
envejecimiento) avanza un segundo. Después, hasta dos *medidas* lo corrigen: la
fase del detector LTIC (salvo que el detector esté saturado, la lectura esté
congelada o fuera de banda) y la frecuencia del TIM2 (siempre; mantiene vivo el
lazo cuando el detector no ve nada). A continuación, el *control*:
`u = -(freq + phase/KC)`: anular el error de frecuencia estimado y llevar a cero
la fase estimada a lo largo del horizonte **del regulador** `KC` (vigente desde
la primera estabilización del lazo; antes, durante la adquisición, al ritmo más
suave de `KT`), limitado a la banda del detector, y el resto inferior a 1 LSB
pasa al segundo siguiente. La corrección solo puede crecer poco a poco (su
tamaño máximo permitido se reparte a lo largo de un horizonte), para que un
reinicio no dé un tirón al oscilador, pero puede reducirse tan rápido como pida
el filtro; hasta el build 65 no podía, y una captura desde medio hercio de
distancia llevaba el PWM de un extremo al otro (véase el registro de cambios).
Lo que realmente llegó al pin se vuelve a contabilizar en el estado de
frecuencia. Alrededor de este núcleo: la compuerta de innovación de 4σ, la
prueba de confianza (¿se mueve la fase como TIM2 dice que debe moverse?,
ignorando las oscilaciones menores que la propia resolución del contador),
cuatro segundos de silencio deliberado de la fase tras un armado del divisor
(las lecturas de la rampa son entonces la saturación, no una fase), el armado de
rereferencia al arrancar y el holdover.

**La idea de la R honesta.** La R que informa `KL` (~2,9 ns en este banco) se
mide a partir de las propias diferencias del detector con un retardo de
dieciséis segundos: el nivel de ruido blanco (~2,5 ns) más el crecimiento del
desplazamiento lento del cero en esos 16 s. El desplazamiento **completo** del
cero es una estructura aparte (~2,6 ns a lo largo de ~45 s en este banco) que el
filtro **deliberadamente no persigue**: por eso el algoritmo 13 se niega
a seguir la estructura lenta del detector que el algoritmo 11 sigue sin
rechistar. Medido: con el lazo tranquilo, dph muestra un suelo plano de 5–9 ns
desde 10 s hasta 600 s de promediado **independientemente del ancho de banda del
lazo**: anchos de banda amplio, adaptado y rígido acabaron todos en el mismo
nivel, el del desplazamiento propio del detector. Solo una referencia
independiente puede decir si da mejor *salida* seguir ese desplazamiento (11)
o negarse a seguirlo (13).

**`KR [ns]`** (por defecto 0 = medir). Fijarlo al nivel del ruido blanco
(`KR 2.5`) hace que el filtro siga por completo al detector: sd@600 mejoró ~30 %
en las horas tranquilas, pero la compuerta de 4σ se estrecha con R, así que los
sucesos reales del GPS (decenas de ns) se rechazan: los rechazos subieron de 163
a 5021 por noche. Fíjelo solo para acotar un experimento; `KR 0` es el mejor
valor por defecto.

**`KQ [v]`** (por defecto 0 = adaptar). La adaptación antes funcionaba como un
trinquete: el error correlacionado del detector mantiene las innovaciones por
encima de lo que predice la covarianza, así que **Q subía**: 195× su valor
inicial tras una noche, un filtro cinco veces más rápido que su horizonte, que
movía el DAC 1,80 LSB/s frente a 0,49 del algoritmo 11. Ahora está limitada
a `R/KT³` — **el filtro no puede funcionar más rápido que `KT`** —, lo que
reduce el movimiento del DAC 2,4× y reduce a la mitad la ADEV a tau cortos
(4.6). La placa de Dan Wiering, con el mismo firmware y sin tocar nada, llegó
hasta el antiguo límite: `Q` 1000× su valor inicial en 2h37m, el DAC moviéndose
11,05 LSB/s y una ADEV a 20 s de 8,6e-11, frente a 3,1e-12 del algoritmo 11 en
la misma placa y con el mismo rubidio. `KL` muestra `[at ceiling]` cuando la
adaptación está contra el límite. Fijarla en el valor inicial (`KQ 0.000006359`;
lea el valor exacto en la línea `KAL: from CT/LC`) hace el lazo aún más rígido
y casi congela el PWM; un valor fijado a mano se usa tal cual, el límite se
aplica a la adaptación. **KQ se guarda en cuanto lo escribe**: vuelva a la
adaptación con `KQ 0`.

**`KT [s]`** (por defecto 100; 200 en el build 60). Desde el build 36 es el
horizonte **del estimador**: la paciencia del entendimiento, no la velocidad de
las manos. Un KT más corto significa un ancho de banda más amplio del estimador
(y un límite de Q más alto, ya que el límite es `R/KT³`); uno más largo se apoya
en la estabilidad propia del oscilador. Es también la paciencia de la prueba de
atasco: cinco horizontes con la fase lejos vuelven a armar el picDIV. El ritmo
de anulación de la fase es ahora cosa de `KC`. Qué lado de los 100 s es el
correcto depende del oscilador: el del autor deriva deprisa y necesita 100 s; un
OCXO tranquilo, medido frente a un rubidio, puede necesitar 300–1000 s, y la
nota del comando `KT` por encima de 200 s explica cómo elegir: por la ADEV, con
una ejecución para cada valor, y no por Q en el límite en `KL` (build 71; hasta
el build 70 la nota decía que entonces se acortara `KT`, y en la placa de Dan
`KT 1000` estaba en el límite y superó a `KT 500`). Desde el build 67, la
captura usa `KT` solo hasta 100 s — el horizonte del regulador, la primera
estimación de Q, la hipótesis inicial sobre la frecuencia, la compuerta de
armado —, así que un `KT` largo ya no penaliza el arranque en frío: en el modelo
de una placa tranquila, `KT 1000` se enganchaba antes en 28–41 minutos y ahora
en 6–12, y `KT 100` exactamente igual que antes.

**`KC [s]`** (por defecto 0 = auto = KT/3, es decir, 33 s con el `KT` por
defecto; KT/6 en los builds 61–67, KT en el build 60 y KT/3 antes; **vigente
solo desde la primera estabilización del lazo**: durante la adquisición y tras
reiniciar el algoritmo, el control vuelve a KT, como mucho 100 s desde el build
67). Con qué rapidez las *manos* anulan un error de fase que el *entendimiento*
ya conoce: la estimación ya está suavizada, así que anularla deprisa amplifica
la corrección, no el ruido. Medido en un registro de 20 horas: ADEV de salida
~23 % mejor a tau 256–4096, con el dithering del DAC subiendo de 0,37 a 0,52
LSB/s: un presupuesto, no algo gratis. **Júzguelo por el oscilador, no por la
fase registrada.** La fase registrada es la lectura del detector, y unas manos
rápidas la mejoran copiando en el oscilador el desplazamiento lento del propio
detector, y lo que sale de la placa es el oscilador. Lo que hace el oscilador es
el PWM integrado: sus pasos multiplicados por los hercios por LSB, cuya ADEV
coincidió con la medida de Dan de su placa frente a un rubidio (14.10) con un
margen de pocos por ciento, de 4 a 400 s. En la placa del autor, en una sola
sesión, `KC 16` durante una noche y después `KC 33` durante dos noches y un día:
el PWM se movió 664–744 veces por hora en lugar de 1349, y esa ADEV fue 1,7
veces menor a 4–16 s, una quinta parte menor a 64 s e igual a 256 s, a cambio de
una quinta parte más de fase registrada (2,14–2,30 ns de desviación típica
frente a 1,83): el valor por defecto del build 68. KT/6 (builds 61–67) se había
elegido solo por la fase registrada: una noche con `KC 16` frente al algoritmo
11 la noche anterior, 2,63 frente a 2,73 ns, con el PWM cambiando unas 2,5 veces
más a menudo, en pasos de 1–4 LSB. El `KT 200` / `KC` = `KT` del build 60
registró 5,62 ns: se eligió con una simulación sin el ruido rápido propio del
oscilador, y un regulador tan lento deja pasar ese ruido. En la simulación
calibrada con la placa, `KC 25` da aproximadamente la fase del algoritmo 11 con
1,4 veces su movimiento del DAC, y por debajo de ~15 s la fase gana poco
mientras el DAC se mueve mucho más. (El barrido anterior que encontró inestable
un `KC` largo se hizo con un simulador que leía mal el valor fino del DAC; véase
el registro de cambios del build 60.) Una placa conserva lo que guardó,
y escribir cualquiera de `KR`, `KQ`, `KT`, `KC` o `KF` guarda los cinco: una
placa en la que se escribió uno con el build 60 arranca con `KT 200`; `KT 100` +
`KC 0` restauran los valores por defecto. `KC` sin argumento muestra el valor
configurado y el que está realmente en vigor.

**`KF [s]`** (build 69; por defecto 16 s, 10–250 s, `KF 0` = desactivado). El
horizonte que usa el regulador mientras dura una **perturbación**. `KC` es una
elección frente al ruido; un salto de la frecuencia del oscilador — una caída de
la alimentación, un golpe, un salto del cristal — no es ruido, y un regulador
lento deja que empuje la fase mucho más lejos. El 21.10, una caída de tres
minutos del carril de 5 V de la placa del autor (hasta 4,37 V) movió el OCXO
2,7·10⁻⁹: con `KC 33` la fase llegó a +75 ns, saltó a −51 ns cuando la tensión
volvió y no quedó dentro de ±10 ns hasta pasados 12 minutos; repetido con
`KF 16`: +41/−29 ns y 5½ minutos. El modo se activa cuando la estimación de fase
del filtro supera 10 veces el ruido de la placa en calma (20 ns en la placa del
autor, unos 37 ns con un detector tan ruidoso como el de Dan) o cuando la
compuerta cede tras diez lecturas rechazadas, y se desactiva tras dos minutos
seguidos por debajo de 3 veces ese ruido. Actúa sobre la estimación, no sobre la
lectura, nunca hace el regulador más lento que `KC`, y después de un arranque
o de un armado propio del picDIV espera a que la fase se haya estabilizado (un
`AP` escrito en la consola cuenta como perturbación). El registro indica cuándo
cambia el horizonte (`KAL: disturbance (|phase| 43 ns) - controller 33 -> 16 s`,
`KAL: calm for 120 s - controller 16 -> 33 s`), la línea `Learn:` termina en
`KF` mientras está activo y `KL` lo muestra. En funcionamiento tranquilo nunca
se activa. Medido en la placa del autor (26–27.10, saltos `SP` de +82
y +90 LSB): con `KF 16`, la fase llegó como máximo a −58 y −62 ns y quedó dentro
de ±10 ns tras 4,4 y 4,0 minutos; con `KF 0`, −86 y −96 ns, primero dentro de
±10 ns tras 13 y 16 minutos, después +14 y +12 ns en sentido contrario,
y definitivamente dentro tras 25–27 y 32 minutos. Cada vez, la compuerta cedió
18–26 s después del salto.

**`KL` — lea el estado** antes, durante y después de cualquier experimento:
estimaciones, sigma de la creencia sobre la fase, la R y la Q realmente en uso
(`[at ceiling]` junto a Q significa que la adaptación ha llegado a su límite de
`R/KT³`; en un emplazamiento con microsucesos del GPS continuos, eso ocurre la
mayor parte de la noche, y es una propiedad del cielo, no un fallo), la última
innovación, el número de rechazos, la **relación de adaptación** (innovaciones
mayores de lo previsto; >1 empuja Q hacia arriba, <1 hacia abajo; desde el build
71 se indica como `Q pushed up`, `Q pushed down` o `consistent`; hasta el build
70, como `wants more Q` y `wants less`, que parecían un consejo sobre `KT` y no
lo son) y los **mínimos y máximos de Q** desde que empezó el seguimiento
(`lo..hi`: si Q llegó a separarse del límite durante la noche). El hábito más
informativo: `KL`, luego `SW`, luego un registro de una hora.

**Tendencias:** `KAL` (normal), `REJ` (la compuerta rechazó una lectura; los
rechazos sueltos o de dos en dos en los sucesos del GPS son normales), `KEPT`
(el detector repitió su última lectura y el filtro no tomó de ella ninguna fase;
aproximadamente un segundo de cada mil en enganche, y uno de cada tres durante
una captura; build 66), `ARM` (divisor rearmado: arranque, saturación o atasco),
`NOPH` (sin fase, regulando con el modelo; **cuatro segundos de NOPH justo
después de `ARM` son un silencio deliberado**: la rampa lee entonces la
saturación, y eso no es una fase), `NoPL`/`NoCT` (falta una calibración), `WAIT`
(aún sin datos). Qué aspecto tiene una buena noche: véase el [Apéndice
D](#apéndice-d--el-filtro-de-kalman-en-palabras-llanas).

### 4.7 Holdover guiado por un modelo — `HM` (build 72, algoritmos 10–13)

Hasta el build 71, un holdover con los algoritmos 10–13 congelaba el DAC donde
lo había dejado el lazo y dejaba que el OCXO funcionara libremente (solo el
algoritmo 9 lo guiaba, a partir de su coeficiente térmico aprendido). Desde el
build 72, mientras el lazo está enganchado, el firmware aprende cómo varía el
código de control de este oscilador con su entorno y, durante un holdover, sigue
escribiendo el código que habría correspondido. La idea es la del SmartClock de
HP (tres días de aprendizaje y después guiado a partir de lo aprendido) y la de
la compensación automática del envejecimiento y la temperatura de los equipos de
Jackson Labs; las entradas son los propios sensores de la placa.

**Qué aprende.** Cada minuto en enganche toma la media del código en el pin, la
presión del BMP280 (la suya propia, sin la corrección de `PO`: un cambio de `PO`
no es el tiempo atmosférico) y una entrada más a elegir (`HM X`: por defecto la
temperatura del BMP280, o el AHT, el LM75, la corriente del INA219 — es decir,
las pérdidas de calor del horno — o ninguna), y ajusta

    código = a + b·t + cP·P_lag + cX·X_lag

— una pendiente de envejecimiento, un coeficiente de presión y un coeficiente
para la segunda entrada; ambas entradas pasan por un retardo de primer orden
(`HM TAU`, 120 min por defecto: un horno responde a su entorno en horas, no en
segundos). El ajuste olvida con una memoria de `HM MEM` horas (48). Un término
cuya entrada no se ha movido lo suficiente para poder medirse (0,3 hPa, 0,2 °C o
1 mA) queda fuera, igual que un sensor que no está montado; una vez que `CT` ha
dado la ganancia por LSB, también queda fuera un término con un coeficiente que
ningún oscilador tiene (más de 1e-8 por día, 1e-9 por hPa, 1e-8 por °C o por
mA). Sin `CT` — con su ganancia todavía en el valor de compilación —, el modelo
no conoce la ganancia: no hay esos límites, el movimiento total en un holdover
se limita a 2000 LSB en lugar de a 1e-8 de frecuencia, y los errores esperados
se dan en LSB·h en lugar de en µs. Un minuto en el que una entrada salta más de
lo que puede el tiempo atmosférico (2 hPa, 2 °C o 20 mA) no se usa, y no se
aprende nada en modo de prueba (4.10) ni durante la media hora que sigue a él o
a un holdover: hasta entonces, el código refleja al lazo recuperando el error de
tiempo, no lo que necesita el oscilador.

**Por qué la presión.** En la placa de Dan Wiering (build 71, 95 h en enganche)
el código siguió al barómetro más de cerca que a cualquier otra cosa: r = −0,90,
y −0,92 en la banda de 8–16 h, donde está la marea atmosférica de 12 horas y la
temperatura tiene poca potencia; unos −3…−6 LSB por hPa, del orden de 1e-11 por
hPa. Una recta de envejecimiento ajustada sin ella lo hacía peor que un DAC
congelado (4,1 frente a 2,1 µs rms tras 24 h): una recta a través de uno o dos
días de tiempo atmosférico no es envejecimiento.

**Cuándo guía.** `HM 1`, el valor por defecto, guía un holdover solo cuando el
modelo ha aprendido 24 h en enganche **y** sus propios holdovers virtuales han
superado a un DAC congelado. Cada 3 h en enganche inicia uno: el código que
escribiría y el código que el firmware mantenía antes se integran frente al
código que el lazo escribió realmente, y tras 2, 6, 12 y 24 h cada uno da un
error de tiempo. Esas son las cifras de holdover medidas en esta placa, y `HM`
las lista. Todo lo que detiene el aprendizaje — una pérdida del enganche, un
holdover (también `MH`), el modo de prueba, una calibración, otro algoritmo —
interrumpe el holdover virtual en curso; `HM` cuenta los interrumpidos. La
prueba es la cifra de 6 h, sobre al menos cuatro de ellas, y las de 12 h y 24 h
en cuanto haya tres y dos respectivamente; la cifra de 2 h, en la que ambas son
pequeñas y ruidosas, no forma parte de ella. `HM 2` guía en cuanto se han
aprendido 24 h; `HM 0` congela todo holdover con los algoritmos 10–13, como
antes (el algoritmo 9 conserva el suyo). Un holdover que no guía indica el
motivo:
`Holdover: DAC held where the loop left it (model still learning: 5.2 h of 24)`.

En un holdover guiado, el modelo escribe el DAC una vez por minuto, por la ruta
fina, e imprime el error de tiempo esperado al principio y después cada hora.
Informa al lazo de cada movimiento en el momento en que lo hace, de modo que,
cuando termina el holdover, los algoritmos 10 y 11, cuyos objetivos son códigos
absolutos, continúan desde donde el modelo dejó el código en lugar de volver a
poner el código de antes del holdover. (En `tools/loopsim`, un holdover de 6 h
con la planta del 29.09: sin ese traspaso, el primer segundo del algoritmo 11
hacía retroceder el DAC 6,1 LSB y duplicaba la peor fase de la hora siguiente.)
Cualquier otra cosa que escriba el DAC (`SP`, un barrido), una calibración,
`HM 0`, otro algoritmo, el modo de prueba (`TEST ON`, 4.10) o una entrada que
salta en un minuto (un sensor averiado que se ha quedado en un valor constante)
detiene el guiado y deja el DAC donde está. Mover el puente de rango o cambiar
de ruta del DAC hace que el modelo vuelva a empezar, porque sus códigos
significaban otra cosa; el modelo vive en RAM, así que un reinicio también lo
hace volver a empezar.

**Qué esperar.** El registro de Dan, reproducido con el propio modelo del
firmware (holdovers iniciados cada 30 min tras 48 h de aprendizaje; error de
tiempo en µs, rms / peor):

| tras | DAC congelado (hasta el build 71) | el modelo |
|---|---|---|
| 2 h | 0,05 / 0,12 | 0,03 / 0,11 |
| 6 h | 0,30 / 0,57 | 0,20 / 0,58 |
| 12 h | 0,79 / 1,76 | 0,44 / 1,18 |
| 24 h | 2,09 / 4,79 | 0,87 / 1,96 |

Como comparación, las hojas de datos: Trimble Thunderbolt ±1 µs en 2 h, HP
58503B < 8,6 µs en 24 h, un Fury con DOCXO < 7 µs en 24 h. Los inicios de 24
horas se solapan, así que en la práctica esto es un solo día independiente; las
cifras de su propia placa aparecen en `HM` al cabo de dos o tres días.

**Cómo medir un holdover.** Lo que cuenta es el error de tiempo frente a una
referencia que no derive por sí misma. Con un rubidio o un segundo GPSDO
y TimeLab (o cualquier registrador de fase): mantenga el enganche al menos dos
días, anote lo que espera `HM`, luego `MH` (o desconecte la antena) durante 24 h
con la fase registrada, y `MD`. La fase tras 2 h y tras 24 h es la cifra que hay
que poner junto a la tabla anterior y junto a las hojas de datos. `HM 0` antes
de `MH` da la cifra del DAC congelado en la misma placa, para la comparación
A/B.

### 4.8 El receptor: integridad, máscaras, retardos, sistemas — `GI` `GE` `GC` `CD` `GNSS` (build 72)

**Integridad.** Cada 10 s, el firmware consulta al receptor el estado de su
supervisión de antena (circuito abierto o cortocircuito), de su monitor de
interferencias (el fallo es su estado CRITICAL; WARNING solo se muestra) y, si
lo tiene, de su detector de suplantación (spoofing) (`MON-HW`; en un ZED-F9T,
`MON-RF`, para cada bloque de RF; `NAV-STATUS`). `GI` muestra lo que ha
informado. Un fallo cuenta desde el segundo informe consecutivo que lo muestra
hasta un minuto después del último, y se anuncia así:
`GNSS integrity: antenna fault (open or short) - reported only (GI to act on it)`.
Con `GI ANT JAM SPOOF` — cualquiera de ellos, o `GI ALL` —, los fallos elegidos
también **inician un holdover**, exactamente como la pérdida del fix, y este
termina de la misma manera: con 10 s ininterrumpidos de fix y pulsos sin el
fallo (`GNSS integrity fault gone — auto-holdover disengaged`). Una antena
abierta, un perturbador intencionado (jammer) o un suplantador (spoofer) pueden
dejar el fix y el pulso con un aspecto perfectamente sano. `GI 0`, el valor por
defecto, informa y no hace nada más.

Lo que puede indicar un receptor depende del receptor: la supervisión de antena
necesita el circuito de detección (en un módulo LEA-M8T está incorporado; un
NEO-M8T lo necesita externo), el *estado* de interferencia procede del monitor
de interferencias del receptor (`CFG-ITFM` en u-center; si está desactivado, el
estado aparece como desconocido, aunque el indicador funciona igualmente), y el
detector de suplantación está en el firmware M8 más reciente y en el F9T. Un
receptor que no puede saberlo indica «not supervised» o «no monitor», y eso
nunca es un fallo. Un mensaje al que el receptor no responde nunca se vuelve
a pedir una vez cada quince minutos, tras tres intentos.

**Máscaras.** `GE <grados>` fija la máscara de elevación (la configuración de
arranque siempre ha fijado 5°); `GC <dBHz>`, la C/N0 que debe alcanzar un
satélite para que se use (el `minCNO` del receptor, no el umbral de NAV5, que
solo decide si se intenta un fix). Los satélites bajos y débiles son donde vive
el multitrayecto, y el multitrayecto es lo que aporta el lado del GPS a 10⁴ s
y más. 10–15° y 25–30 dBHz son buenos puntos de partida, pero se trata de un
experimento: compare la ADEV a 10⁴ s durante varios días con cada ajuste.
`GE OFF` / `GC OFF` devuelven al receptor los valores que tenía al arrancar.

**Retardos.** `CD <ns> [<user ns>]` fija el retardo del cable de antena (y un
retardo de usuario para el resto de la cadena de señal). El receptor desplaza su
pulso en esa cantidad y el lazo lo sigue, así que cambia el instante del PPS, no
su frecuencia: solo importa si usa el PPS como referencia de tiempo (NTP,
marcado de tiempo). Fíjelo una vez, antes de una medida: un cambio es un salto
de fase que el lazo tiene que recuperar después. El cable coaxial retarda unos
5 ns por metro (RG58, factor de velocidad 0,66). Si el propio receptor se queda
sin alimentación, vuelve a recibir los retardos solo cuando termina su survey-in
(el firmware no se comunica con él durante el survey-in): el PPS salta entonces
en esa cantidad, una vez. La sección 4.9 muestra cómo usarlo para poner en UTC
el 1PPS del picDIV.

**Sistemas.** `GNSS GPS,GAL,QZSS` (cualquiera de `GPS GAL GLO BDS QZSS SBAS`;
GPS se mantiene siempre) elige las constelaciones. Un M8T usa como máximo tres
de GPS, Galileo, GLONASS y BeiDou a la vez y rechaza más; un LEA-6T no tiene
`CFG-GNSS`, así que en él se rechaza `GNSS`. El receptor puede reiniciar su
seguimiento por ello y puede volver a empezar un survey-in, así que los sistemas
que ya usa no se le vuelven a enviar. `GNSS OFF` le devuelve lo que tenía.

**Señales (build 75).** Un F9 sigue cada sistema en dos bandas — L1 y L2 en un
ZED-F9T-00B, L1 y L5 en uno L1/L5 como el ZED-F9T-10B — y `GSIG` elige las
señales una a una. `GSIG L1` deja solo la señal L1 de cada sistema; `GSIG L1L2`
añade la banda L2: L2C de GPS y QZSS, E5b de Galileo, B2I de BeiDou, L2OF de
GLONASS; `GSIG L1L5` la banda L5: L5 de GPS y QZSS, E5a de Galileo, B2a de
BeiDou. Las señales también pueden nombrarse como las lista `GI` —
`GSIG GPS L2C, GAL E5B, QZSS L1S`, o `GSIG GPS_L2C,GAL_E5B` — y añadirse a una
banda: `GSIG L1L2 QZSS L1S`. La señal L1 de cada sistema (L1C/A de GPS y QZSS,
E1 de Galileo, B1I de BeiDou, L1OF de GLONASS) se conserva siempre: nunca se
activa una banda sin ella. L1C/A de SBAS y L1S de QZSS, que complementan a las
demás, solo se envían si se nombran; si no, quedan como las tiene el receptor —
un receptor de tiempo viene con SBAS desactivado. El firmware lee qué claves de
estas tiene el receptor, banda a banda, y escribe solo esas; `GI` muestra lo que
el receptor sigue y, debajo, lo que tiene pero no sigue. Cualquier cambio de una
señal reinicia el subsistema GNSS del receptor — su seguimiento empieza de
nuevo, y puede que también un survey-in —, así que no se envía nada cuando nada
difiere. B1C de BeiDou y L5 de NavIC, que `GSIG` no nombra, quedan como las
tiene el receptor; un u-blox 6, 7 u 8 no tiene claves por señal y no recibe
ninguna. `GSIG OFF` le devuelve al receptor lo que tenía.

No se escribe nada en el receptor si no lo fija usted: si no fija ninguno de
estos ajustes, conserva exactamente la configuración que tenía. Lo que fije va
a la RAM del receptor y se vuelve a aplicar en cada arranque. Los receptores de
generaciones anteriores (LEA-6T, M8T) reciben `CFG-NAV5` (solo la elevación,
a través de su máscara) y `CFG-NAVX5` / `CFG-TP5` / `CFG-GNSS`, leídos,
modificados y escritos de nuevo; un ZED-F9T, que los rechaza, recibe
`CFG-VALSET`. El firmware prueba la primera vía, recurre a la segunda si hace
falta y dice, ajuste por ajuste, cuál ha usado; `GI` muestra los valores del
receptor junto a los suyos. Todo se guarda automáticamente (`ES GNSS`), y `ER`
envía al receptor lo que cambien los ajustes restaurados.

A un receptor que no aceptó ningún comando UBX al arrancar — un clon con
`GPSDO_FAKE_UBLOX`, o uno que no respondió a la detección de la velocidad en
baudios — no se le envía nada desde aquí, ni siquiera las consultas, y `GI` lo
indica. «Los valores propios del receptor» son los que informó la primera vez
tras este arranque: si la placa se reinicia mientras el receptor sigue
alimentado, el receptor conserva sus valores y estos pasan a ser «los suyos»;
apague y encienda toda la placa, o reinicie el receptor con `GR`, antes de un
`OFF` para recuperar los valores por defecto del receptor.

**Doble banda.** Un ZED-F9T recibe L1 junto con L2 o L5, y con ambas elimina por
sí mismo el retardo ionosférico: el mayor error de una sola frecuencia a lo
largo de un día, justo donde está la rama del GPS en la ADEV. `GI` indica «2 RF
blocks: dual band» cuando eso es lo que informa el receptor. En la placa de Dan,
el efecto térmico en la fase es del mismo orden, así que cambie una sola cosa
cada vez y compare la ADEV durante varios días. (El modelo de holdover no es una
de esas cosas: solo actúa en un holdover y no toca el lazo enganchado.)

**Límites del survey-in.** `SVT <s>` y `SVA <m>` (build 72) fijan los dos
límites hasta los que se ejecuta un survey-in, que hasta ahora venían
compilados: el tiempo mínimo, de 10 s a un día (`GPSDO_SVIN_MIN_SECS` de la
compilación, 300 s), y la exactitud 3D, de 1 cm a 100 m, al milímetro
(`SVA 1.5`; `GPSDO_SVIN_ACC_LIMIT` de la compilación, 5 m). Un receptor u-blox
termina un survey-in cuando se cumplen los dos; `DEF` vuelve al valor de la
compilación. Un survey-in en curso conserva los límites con los que empezó, y lo
mismo hace el monitor del firmware que lo sigue: los nuevos van al receptor con
el siguiente survey-in — un `GR`, o un arranque después de que el receptor se
quede sin alimentación. Un `GR` lo inicia incluso en un receptor que conservó el
Time Mode a través del reset, siempre que `SVT` o `SVA` hayan cambiado desde su
survey-in (build 74). Sin argumento, `SV`, `SVT` y `SVA` informan del survey-in:
activado o no, los límites y si son los de la compilación, y en qué punto está
(`now: surveying, 123 s, 7.210 m`, `now: Time Mode (time-only fix)`). Se guardan
con el grupo del receptor (`ES GNSS`, se guardan solos).

Un survey-in más largo da una posición fija mejor, a un precio: hasta que
termina, el receptor está en modo de navegación, su PPS tiene más ruido y el
firmware no habla con él — las consultas de integridad y los ajustes de arriba
esperan a que termine, o al límite del propio monitor, tres veces `SVT` y no
menos de 10 minutos.

**Reinicio.** `GR` reinicia el receptor y lo vuelve a configurar: con un
arranque en caliente, o con `GR WARM` sin sus efemérides y con `GR COLD` sin
nada de lo que sabía (el consejo de u-blox tras desactivar un sistema). Es un
reinicio controlado por software (UBX-CFG-RST), tras el cual el receptor
funciona con la configuración que guarda en su propia memoria, a su propia
velocidad en baudios, sin nada de lo que este firmware le escribió. Por eso la
tarea del GPS repite lo que hace al arrancar — la detección de la velocidad, el
NMEA, el modo estacionario, 38400, TIM-TP —, después lee el receptor y le vuelve
a escribir `GE` `GC` `CD` `GNSS`, le pregunta por su integridad y por último
inicia un survey-in nuevo (con `SV 1`) con `SVT` y `SVA` tal como estén
entonces: después de los sistemas, cuyo cambio puede reiniciar su seguimiento de
satélites. Lo que el receptor dice después del reset decide si lo necesita
(build 74): un LEA-6T o un LEA-M8T pierde el Time Mode que este firmware fijó en
su RAM y recibe un survey-in; uno que conserva el Time Mode a través del reset —
un ZED-F9T lo hace, y también cualquier receptor con el Time Mode guardado en su
propia memoria — informa de un fix time-only y lo conserva
(`ZED-F9T: already in Time Mode (time-only fix) - not restarting it`), salvo que
`SVT` o `SVA` hayan cambiado desde su survey-in: entonces recibe un survey-in
con los nuevos límites, y a un F9 se le saca antes del Time Mode, y el nuevo
survey-in se sigue cuando el receptor lo muestra en curso: sus primeras
respuestas pueden llevar aún las banderas del terminado (build 75). Hasta el
build 74 la comprobación miraba también las banderas de la tarea GPS, aún en su
estado de antes del reset, y tomaba a un receptor que navegaba después por uno
en Time Mode. El lazo pasa a holdover desde el momento en que se escribe `GR`
(`GNSS receiver restart — auto-holdover engaged`) hasta que el receptor vuelve a
estar configurado, y vuelve como tras perder el fix, con 10 s de referencia
limpia. La consola indica cada paso y termina con `GNSS restart: done in 9 s`;
los promedios de frecuencia empiezan de nuevo. `GR` se rechaza durante una
calibración y con el túnel GPS abierto. A un receptor que no ha aceptado ningún
comando UBX desde el arranque se le vuelve a configurar sin el reinicio, lo que
también encuentra uno que no respondió al arrancar.

**Cuando el receptor pierde sus ajustes.** Todo lo anterior vive en la RAM del
receptor: el NMEA que el firmware desactiva, el modo estacionario, 38400,
TIM-TP, el Time Mode, `GE` `GC` `CD` `GNSS`. Un receptor que se reinicia solo —
una caída de su alimentación, su propio watchdog — vuelve con lo que guarda en
su propia memoria, y hasta el build 72 nada se lo decía al firmware. En el banco
de Jaroslaw ocurrió 88 s después del encendido, y la noche pasó en modo de
navegación sin qErr, con cinco veces el ruido de fase del Time Mode. Ahora lo
delatan tres señales: el survey-in que estaba en marcha se detiene sin posición;
su tiempo de funcionamiento, preguntado cada 10 s, retrocede; o no llega ninguna
frase NMEA durante 10 s: volvió a la velocidad que guarda, o ya no está. La
consola dice cuál (`GNSS: the receiver has lost its settings - …`), y el
firmware lo vuelve a configurar como lo hace un `GR`, sin el reinicio: la
detección de la velocidad, que lo encuentra a la de 9600, 19200, 38400, 57600 y
115200 con la que volvió, el NMEA, el modo estacionario, 38400, TIM-TP, `GE`
`GC` `CD` `GNSS` y un survey-in nuevo salvo que informe de un fix time-only
(unos `SVT` / `SVA` cambiados esperan entonces a un `GR`), con el lazo en
holdover mientras tanto; luego `GNSS: set up again in 21 s`. No durante una
calibración, que necesita los pulsos: espera a que termine. No dos veces en
10 minutos: a un receptor que se reinicia una y otra vez no se le mantiene en
configuraciones, y a uno que ya no está se le vuelve a buscar 10 minutos
después, y así hasta que vuelva. El informe (`GI`, `SV`) dice cuándo fue la
última vez y por qué (`set up again (lost settings): last 3 min ago, …`). Si lo
ve, revise primero la alimentación del receptor.

**Identificación.** Al arrancar — antes del survey-in — y tras un `GR` o una
nueva configuración, el firmware pide al receptor `MON-VER`, y lo que dice
decide el survey-in (build 72). Solo se le envía a un receptor que lo admite:
uno de temporización (firmware `TIM …`, o `FTS …` en un LEA-M8F) o un ZED-F9P
(`HPG …`), que hace survey-in para una estación base; un u-blox 6 no nombra su
firmware, así que se le envía `CFG-TMODE`, y se le toma por uno de navegación si
lo rechaza y no informa de ningún survey. Y solo en el mensaje de su propia
generación: `CFG-TMODE` a un u-blox 6, `CFG-TMODE2` a un M8, `CFG-VALSET` a un
F9 o posterior; a uno que no responde a `MON-VER` se le envían los tres por
turno, como antes. El arranque lo dice en una línea
(`GPS: receiver LEA-M8T-0, firmware TIM 1.10 - u-blox M8, a timing receiver`), y
`GI` muestra su modelo, firmware y protocolo
(`receiver LEA-M8T-0, firmware TIM 1.10, protocol 22.00`) con sus versiones de
software y hardware. `GI` — y `GE`, `GC`, `CD` y `GNSS` sin argumento — termina
con el survey-in, el último reinicio y la última nueva configuración tras perder
los ajustes.

**En el tuner** está todo esto en la pestaña GNSS: los ajustes,
**Send and restart** y lo que dice el módulo (parte 8.3).

### 4.9 Los comandos del build 72 con ejemplos — y la salida 1PPS frente a UTC

Las secciones 4.7 y 4.8 explican qué hacen los comandos nuevos. Esta muestra qué
escribe usted y qué se obtiene, y termina con la pregunta para la que existen
los retardos: ¿es el 1PPS del picDIV un segundo UTC, y cómo se consigue que lo
sea?

Las respuestas que siguen son el texto del propio firmware, obtenido de su
código ejecutado en un PC con un oscilador simulado y un LEA-M8T simulado (las
pruebas en el ordenador de `tools/hosttests`). El formato es el que imprime una
placa. Los números son de una simulación: su oscilador sigue el modelo
exactamente, así que los errores del modelo son mucho menores de lo que mostrará
una placa real; la reproducción del registro de Dan en 4.7 da la imagen
realista. Las líneas que escribe usted aparecen marcadas con `>`, `...`
sustituye a las líneas omitidas, y todo comando que cambia un ajuste responde
además con `[auto-saved: HM]` o `[auto-saved: GNSS]`.

**1. Ver cómo aprende el modelo — `HM`.** No hay nada que activar: con uno de
los algoritmos 10–13 enganchado, el modelo aprende solo. El primer día:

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

`LEARN` significa menos de 24 h en enganche. Un holdover en este estado deja el
DAC donde lo dejó el lazo y lo indica:
`Holdover: DAC held where the loop left it (model still learning: 6.0 h of 24)`.
Por ahora el ajuste solo contiene el término de presión; un término se incorpora
cuando su entrada se ha movido lo suficiente para poder medirse. Al cabo de dos
o tres días:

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

Léalo de arriba abajo. `READY`: ha aprendido sus 24 h y sus holdovers virtuales
han superado a un DAC congelado, así que el próximo holdover será guiado
(`CHECK` en ese lugar significa aprendido, pero aún sin demostrar que sea
mejor). Las líneas del ajuste dan cada coeficiente en LSB y, una vez ejecutado
`CT`, como frecuencia relativa. La tabla es el historial de holdovers de esta
misma placa: para cada horizonte, el error de tiempo que habría dejado el modelo
frente al que habría dejado un DAC congelado y, entre paréntesis, de cuántos
holdovers virtuales se ha calculado ese valor rms.

**2. Un holdover guiado por el modelo — `MH` … `MD`.**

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

La primera línea dice qué términos guían y qué cabe esperar; después aparece una
línea por hora; `HM` muestra el holdover en curso, y la última línea, el
movimiento total que se devuelve al lazo. Durante la media hora siguiente, `HM`
muestra
`learning paused for 29 min more: after a holdover or a test the loop is still taking the time error back`.
Para una comparación A/B en la misma placa, escriba `HM 0` antes del siguiente
`MH`: ese holdover congela el DAC, como hacían todos los builds anteriores al
72.

**3. Cambiar de qué aprende el modelo.** Cada uno de estos comandos que cambia
un valor reinicia el aprendizaje: 24 h hasta el siguiente `READY`:

| Escribe | Qué hace | Cuándo |
|---|---|---|
| `HM X LM75` | toma el LM75 como segunda entrada | está más cerca del oscilador que el BMP280 |
| `HM X INA` | toma la corriente del INA219 | mide la alimentación del horno y, por tanto, sus propias pérdidas de calor |
| `HM X OFF` | solo envejecimiento y presión | no tiene ninguna entrada de temperatura de confianza |
| `HM TAU 180` | retarda las entradas 3 h en lugar de 2 | una caja pesada: el entorno llega lentamente al horno |
| `HM MEM 72` | recuerda 72 h en lugar de 48 | un ajuste más tranquilo, más lento para seguir un cambio real |
| `HM P 0` / `HM A 0` | deja fuera el término de presión / de envejecimiento | para ver cuánto vale ese término en su placa |
| `HM RESET` | lo olvida todo | la placa se ha trasladado o ha cambiado su caja o su alimentación |

`HM 2` guía en cuanto se han aprendido 24 h, sin esperar a los holdovers
virtuales; `HM 1` vuelve al valor por defecto.

**4. Lo que dice el receptor — `GI`.** Sin nada configurado:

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

La primera línea indica la familia de mensajes que acepta el receptor: por su
MON-VER (las dos líneas siguientes) o por su respuesta al primer ajuste; sin
ninguno de los dos dice `receiver generation not known yet`. Mientras no
configure nada, el firmware no le escribe nada al receptor. Bajo cada uno de sus
ajustes figura lo que el receptor tiene ahora, así que un ajuste que no ha
llegado se ve de inmediato.

**5. Un holdover por un fallo de antena — `GI ANT`.** Elija el fallo y luego
desenrosque la antena para ver cómo funciona:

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

El fallo cuenta desde el segundo informe consecutivo y hasta un minuto después
del último; el holdover termina entonces igual que después de una pérdida del
fix. `GI ALL` añade la interferencia y la suplantación; `GI 0` vuelve a solo
informar.

**6. Máscaras — `GE`, `GC`.**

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

Las dos máscaras se envían juntas, así que el segundo comando confirma ambas. La
primera línea de cada respuesta es la del comando; las líneas `GNSS:` llegan un
momento después, cuando el receptor ha confirmado, e indican qué mensaje aceptó.
`GE OFF` y `GC OFF` devuelven al receptor lo que tenía al arrancar.

**7. Constelaciones — `GNSS`.**

```
> GNSS GPS,GAL
GNSS: sending the systems to the receiver (an M8T runs at most three at once)
  [auto-saved: GNSS]
GNSS: systems GPS+GAL - set (CFG-GNSS)
GNSS: the receiver may restart its tracking for this; a survey-in may start again
```

Si pide a un M8T cuatro sistemas principales, la respuesta es
`GNSS: systems GPS+GAL+GLO+BDS - the receiver did not take it`; conserva lo que
tenía.

En un ZED-F9 también las señales — `GSIG`. Solo su banda L1:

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

Una lista demasiado larga para una línea sigue debajo de su comienzo.
`GSIG L1L2` devuelve la banda L2, y `GSIG OFF` lo que tenía el receptor; en un
LEA-6T o un M8T la respuesta es
`GNSS: signals (GSIG) - only a Gen9 receiver has them: nothing sent`.

**8. La salida 1PPS y UTC — `CD`.** El 1PPS del picDIV está ligado a UTC, pero
no coincide con él: lleva un desfase constante de aproximadamente un
microsegundo, que `CD` puede eliminar. De dónde viene el desfase:

- **El detector.** En los algoritmos 10–13, la rampa se carga desde el flanco
  del PPS del receptor hasta el del picDIV, así que el flanco del picDIV tiene
  que llegar después del del receptor. El lazo lo mantiene en el punto de
  trabajo del detector (`zero_offset` en `LL`, unos 1,85 V), y en una rampa con
  τ = R8 × C13 ≈ 1 µs eso equivale a ~1 µs de retraso. La cifra exacta depende
  de R8 × C13 en su placa.
- **El cable de antena.** Unos 5 ns por metro, hasta que se lo indique a `CD`.
- **El receptor.** Su propio pulso sigue a UTC con unas decenas de nanosegundos
  de precisión (u-blox indica 30 ns rms para un LEA-6T), y nada en el firmware
  lo mejora. Que su pulso de tiempo vaya en la escala de segundos del GPS o en
  la de UTC no cambia el flanco: las dos difieren en un número entero de
  segundos.

El lazo mantiene fijo el desfase, así que es una constante y no un
desplazamiento. Eso solo es cierto para los algoritmos con detector de fase:

| Algoritmos | El 1PPS del picDIV |
|---|---|
| 10–13 (detector de fase) | una constante ≈ 1 µs después del PPS del receptor |
| 4, 5, 7 (PLL sobre el contador; 8 cerca del enganche) | se queda donde lo dejó el armado, en algún punto de una ventana de unos 450 ns |
| 0, 3, 6 (FLL; 8 con un error grande) | se aleja lentamente del GPS: vuelva a armarlo con `AP` |

El propio detector no puede ajustarse a cero, porque el pulso de carga necesita
una anchura. Así que el desfase se elimina antes de él: se ordena al receptor
que envíe su pulso antes en esa misma cantidad, y el lazo, al seguir al pulso,
coloca el flanco del picDIV exactamente en el segundo.

1. **Averigüe en qué sentido cuenta su receptor el retardo de usuario.** La
   descripción de la interfaz de u-blox no lo dice, y su nota de aplicación
   sobre temporización da a entender que un valor positivo hace que el pulso
   llegue *más tarde*. Con el lazo enganchado, escriba `CD <cable> 200`
   y observe `Vphase` y `dph` en el informe durante los segundos siguientes. La
   rampa va del flanco del receptor al del picDIV: si suben de golpe, el pulso
   del receptor se adelantó y el signo positivo es el que necesita; si bajan,
   necesita el negativo. Vuelva atrás con `CD <cable> 0` y deje que el lazo se
   estabilice.
2. **Mida el desfase.** Con el lazo enganchado, con un osciloscopio de dos
   canales o un contador de intervalos de tiempo: desde el flanco de subida del
   PPS del receptor hasta el flanco de subida del 1PPS del picDIV, ambos medidos
   en la placa. Sin instrumento, R8 × C13 es la estimación (1,85 V es el 63 %
   del valor al que tiende la rampa, una constante de tiempo), tan buena como la
   tolerancia de esos dos componentes.
3. **Fíjelo una vez.** `CD <cable ns> <user ns>`: el cable es su longitud ×
   5 ns, y el retardo de usuario es el desfase medido con el signo del paso 1.
4. **Deje que vuelva a engancharse.** El salto es de un microsegundo, fuera de
   la rampa del detector, así que es de esperar que el lazo pierda el enganche,
   vuelva a armar el picDIV y se enganche de nuevo, como tras cualquier salto de
   este tipo. El intervalo que midió en el paso 2 vuelve sin cambios, porque
   pertenece al detector; lo que se ha movido son los dos flancos, a la vez.

El paso 3 para 5 m de RG58 y 1040 ns medidos, en un receptor en el que el signo
positivo adelanta el pulso:

```
> CD 25 1040
CD: sending the delays to the receiver - the PPS moves by the change,
    and the loop follows it: set it once, not in the middle of a run
  [auto-saved: GNSS]
GNSS: antenna cable delay 25 ns, user delay 1040 ns - set (CFG-TP5)
```

`GI` muestra entonces `delays (CD): cable 25 ns, user 1040 ns` y, debajo, lo que
tiene el receptor.

Lo que queda después es la precisión propia del receptor y el error de su
medida. `CD OFF` devuelve al receptor los retardos que tenía al arrancar. En los
algoritmos basados en el contador (0–9), solo tiene sentido el retardo del
cable: no hay ningún desfase fijo del detector que eliminar.

### 4.10 Modo de prueba — `TEST` (build 72)

Algunas medidas necesitan que el lazo no estorbe: el rango del EFC — cuánto
mueve el DAC al oscilador y dónde cae 10 MHz dentro de él —, la frecuencia con
unos cuantos códigos elegidos, la respuesta del detector a un salto vista en el
osciloscopio. El lazo lucha contra cada una de ellas: fije lo que fije `SP`, sus
pasos siguientes vuelven a llevar la frecuencia a 10 MHz. `TEST ON` apaga el
lazo y le deja a usted el DAC; `TEST OFF` se lo devuelve al lazo.

Mientras el modo de prueba está activo:

- **Ningún lazo regula**: ni el algoritmo en uso ni el modelo de holdover, que
  imprime `Holdover model: steering stopped (test mode); …` si estaba guiando un
  holdover; un holdover que empieza durante la prueba no se guía
  (`Holdover: DAC held where it is (model: test mode)`). El DAC se queda en su
  código hasta que usted lo mueva con `SP`, `up1`/`up10` o `dp1`/`dp10`, y cada
  `SP <n>` aceptado responde
  `[test mode - TEST OFF puts back the code the test began at]`.
- **No se escribe nada en la flash.** Un comando que la escribiría se rechaza
  antes de cambiar nada, con
  `…: not in test mode - it writes to the flash (TEST OFF first)`: `ES`, `EE`,
  `EL`, `CR`, `LRN R`, `SPAN CLR` y todo ajuste que se guarda solo cuando recibe
  un valor — `TZ`, `TO`, `LT`, `WU`, `SPL`, `SV`, `SVT`, `SVA`, `PO`, `AO`,
  `DV`, `AV`, `VS`, `BL`, `HM` con cualquier argumento salvo `RESET`, `GI`,
  `GE`, `GC`, `CD`, `GNSS` y `KR`, `KQ`, `KT`, `KC` y `KF` del algoritmo 13. Sin
  argumento informan como siempre. También se rechazan las calibraciones `C`,
  `CT` y `LC`, que le quitarían el DAC:
  `…: not in test mode - a calibration moves the DAC itself (TEST OFF first)`.
  Lo que vive en la RAM hasta `ES` — ganancias, `LA`, los parámetros de los
  lazos, la ruta de salida — se puede seguir cambiando y se conserva tras la
  prueba; la respuesta dice entonces `run 'ES …' after TEST OFF to keep it`. Los
  datos en vivo no se guardan, una calibración que pide arrancar sola (el `CT`
  de un cambio del puente de rango) espera al final de la prueba, y lo mismo el
  propio cambio del puente. Por debajo de todo ello, el flash ring rechaza
  cualquier escritura mientras dura la prueba.
- **Todas las pantallas lo dicen.** La barra de estado de la TFT se pone magenta
  con `TEST MODE  LOOP OFF` y los dígitos de la frecuencia nunca se ponen
  verdes — sin lazo no hay enganche; la OLED hace parpadear una `T` en el borde
  derecho de la fila del PWM, el LCD `TST`; el reloj LED muestra `tESt`; el
  informe lleva `TEST` en el lugar de la tendencia y la etiqueta de estado del
  tuner dice `TEST`, en rojo. Solo los LED de la placa no dicen nada de ello.

`TEST OFF` devuelve el código con el que empezó la prueba, hasta el último de
sus 24 bits, y el lazo retoma el control desde él como tras un holdover. Las
medias de frecuencia se reinician, y el primer paso del lazo llega cuando la
media de 100 s se ha llenado con el código devuelto; hasta entonces la tendencia
no muestra nada (`___`; en el tuner, `state: -`). En un holdover que continúa,
el modelo de holdover decide de nuevo si guiar, como al empezar un holdover. El
modelo no aprende nada durante la prueba (`HM` imprime
`learning off: test mode …`) ni en la media hora siguiente. El modo de prueba
vive en la RAM: un reinicio lo termina y la placa arranca, como siempre, con su
código guardado. No se puede activar mientras una calibración está en marcha o
espera para empezar (`TEST: not during a calibration`), durante el calentamiento
del OCXO (`TEST: not during the OCXO warm-up`) ni en el momento en que un
guardado pedido justo antes sigue en curso
(`TEST: a save to the flash is under way - try again`). No tiene límite de
tiempo: dura hasta `TEST OFF`. `TEST` a secas dice si está activo, desde hace
cuántos minutos y dónde está el DAC.

El rango del EFC a mano, cerca de los dos extremos del DAC (las líneas que usted
escribe van marcadas con `>`, y `...` sustituye a los informes intermedios):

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

Un `F` tras cada `SP` reinicia las medias, de modo que las siguientes cifras
`10s:` y `100s:` (Parte 6) son solo del nuevo código. Cada minuto lejos de
10 MHz desplaza el 1PPS respecto al GPS, así que con los algoritmos 10–13 cuente
con que, tras `TEST OFF`, el lazo vuelva a armar el picDIV y a engancharse, como
tras cualquier salto.

## Parte 5 — Pantallas: qué significa cada campo

Pueden funcionar varias pantallas a la vez (I2C y SPI no entran en conflicto).
Todas muestran el mismo estado, con distinto nivel de detalle.

### 5.1 La TFT (480x320 o 320x240)

```
y=  0..23   barra de título: "GPSDO v1.10"   CPU 58%   LMT 14:32:45 Thu
y= 30..62   FREQUENCY — dígitos grandes, con color según el estado
y= 70..151  rejilla de datos, dos columnas
y=156..195  fila de sensores
y=204..239  barra de estado
```

El `CPU 58%` de la barra de título es la carga total del procesador, que se
muestra siempre (la medida se hace en la tarea de uptime; `TL` en la consola
serie añade el desglose por tareas). Aparece a partir del segundo segundo tras
el arranque, cuando la ventana de promediado de 100 s todavía no tiene
resultado.

**El color del número grande de frecuencia es la comprobación de estado de un
vistazo:**

| Color | Significado |
|---|---|
| **verde** | enganchado (para 10/11: tendencia `LOCK`; para 12, también durante `CORR`/`ZC`: un lazo que corrige es un lazo sano) |
| blanco | ajustando, o modo de prueba (4.10), sin ningún lazo |
| naranja | holdover |
| rojo | sin señal / sin fix |

Mientras se ejecutan los procedimientos de arranque, el número se sustituye por
cuentas atrás en naranja: `Survey <s> ±<m>`, `OCXO warmup <s>`, `Tune <s>` (CT),
`LTIC cal <s>` (LC), `Calibrate <s>`.

**Rejilla de datos:** columna izquierda: hora UTC y día de la semana, fecha,
tiempo de funcionamiento (contado a partir del 1PPS del GPS, así que no deriva),
`Algo: n <tendencia>`, el código `PWM:` y la tensión de control `Vct:`. Columna
derecha: número de satélites `Sat:` y `HDOP:` (o `HDOP: TIME` tras el survey-in;
esa palabra es *buena*, significa modo de tiempo con posición fija),
`Lat:`/`Lon:` (6 decimales), `Alt:` y `qErr:` (el valor del diente de sierra que
se está restando), `INA:` tensión y corriente de alimentación. Fila de sensores:
`BMP:` temperatura y presión, `AHT:` temperatura y humedad, `Vph:`/`dph:`
tensión del detector y fase deducida en ns (`ovf` = rampa fuera de su banda
válida), `Vcc:`/`Vdd:` tensiones de alimentación.

**Barra de estado (fondo de color).** El verde significa una sola cosa: el lazo
de control ha convergido, según el mismo criterio que colorea los dígitos de
frecuencia de encima; la barra y los dígitos no pueden contradecirse.

| barra | color | qué significa |
|---|---|---|
| `DISCIPLINED  FIX OK` | verde | fix correcto, lazo enganchado |
| `ACQUIRING  FIX OK` | naranja | fix correcto, el lazo está trabajando pero aún no ha llegado; tras un reset, también durante los primeros ~100 s, antes de que arranque ningún lazo |
| `OCXO WARMUP` | naranja | el oscilador todavía no está en condiciones de ser evaluado |
| `CALIBRATING` | naranja | `C`, `CT` o `LC` está moviendo la salida a propósito |
| `HOLDOVER (manual)` | naranja | congelado con `MH` |
| `HOLDOVER (fix lost)` | rojo | el fix desapareció, y el lazo se congeló solo |
| `HOLDOVER (1PPS lost)` | rojo | hay fix, pero faltó el 1PPS durante 10 s (build 68) |
| `HOLDOVER (integrity)` | rojo | un fallo de integridad GNSS, de los elegidos con `GI` (build 72) |
| `HOLDOVER (GNSS restart)` | rojo | el receptor se está reiniciando (`GR`) o configurando de nuevo tras perder su configuración; no se le añade ` SURVEY` |
| `HOLDOVER (fix back)` | rojo | todo ha vuelto: los 10 s de referencia limpia antes de que el lazo la tome de nuevo |
| `WAITING FOR GPS FIX` | rojo | no hay nada respecto a lo que disciplinar |
| `TEST MODE  LOOP OFF` | magenta | modo de prueba (`TEST`, build 72 — 4.10): el lazo apagado y el DAC en sus manos; prevalece sobre cualquier otro estado |

Un holdover automático nombra su causa (build 74); hasta el build 73 la barra
decía `HOLDOVER (fix lost)` en todos los casos, también durante un `GR`.

` SURVEY` se añade mientras el survey-in sigue en marcha más allá de lo que el
firmware lo espera (`continuing anyway`, 3.1), hasta que el receptor llega a
Time Mode; antes de eso, la línea de frecuencia muestra en su lugar
`Survey …s +/-…m` (por debajo de un metro: `+/-…mm`). El verde tarda a propósito
en aparecer y desaparece rápido: el veredicto del lazo es cosa de un segundo y
puede cambiar por una sola cuenta de oscilación del contador, así que la barra
exige cinco segundos consecutivos de enganche antes de ponerse verde y dos de
pérdida antes de dejarlo.

Tras un reset, la barra sigue en naranja durante un tiempo aunque el OCXO esté
caliente y el receptor ya esté en Time Mode. Ningún lazo regula hasta que está
disponible la primera media de frecuencia de 100 s — mientras tanto, el DAC
mantiene el código recuperado al arrancar —, y el verde llega cinco segundos
después de que el lazo se haya enganchado: con el algoritmo 13, aproximadamente
1 min 45 s después del reset.

### 5.2 La OLED (128x64) — dos páginas que alternan cada 10 s

Página A (GPS): hora local, frecuencia, Lat/Lon/Alt y satélites, tiempo de
funcionamiento, UTC y temperatura del AHT, PWM y tendencia (una `H`/`A`
parpadeante en el borde derecho = holdover manual/automático, una `T` = modo de
prueba). Página B (sensores): filas BMP/AHT/INA, Sat y HDOP, UTC. Durante los
procedimientos, la fila de frecuencia muestra en su lugar `F SVIN <s>s <m>m`,
`F WARMUP <s>s`, `F CAL <s>s`.

### 5.3 El LCD de 20x4

Línea 0: frecuencia; línea 1: UTC y días de funcionamiento; la línea 2 rota cada
10 s (coordenadas / satélites y HDOP / AHT / INA / BMP); línea 3: PWM, Vctl
y tendencia, con un indicador de holdover parpadeante (`TST` en modo de prueba).

### 5.4 Los dígitos del reloj LED (TM1637 / HT16K33)

Hora local HH:MM (los dos puntos parpadean con cada segundo); el TM1637 de 6
dígitos muestra HH.MM.SS, y en su lugar parpadean los puntos decimales tras las
horas y los minutos (el módulo del autor tiene puntos decimales y no tiene dos
puntos). Todo guiones = arranque / sin datos; `oooo` = sin fix; `tESt` = modo de
prueba (4.10). Mientras corre un procedimiento, el reloj muestra su nombre y un
segmento giratorio en el cuarto dígito (build 73): `OuP` = el calentamiento del
OCXO, `Sur` = survey-in, `CAL` = `C`, `Ctu` = `CT`, `LC` = `LC`. Un TM1637 de 6
dígitos deja en blanco los dos últimos.

Desde el build 67, esta animación casi no cuesta nada: la tarea de la pantalla
se despierta unas siete veces por segundo para avanzarla y, en esos despertares,
solo actualiza los dígitos LED; la TFT, la OLED y el LCD se redibujan una vez
por PPS, como siempre. Antes, cada despertar lo redibujaba todo y la cifra de
`CPU` se duplicaba durante el calentamiento y el survey-in (55–56 % frente
a 27 % en la placa del autor).

El brillo es un ajuste de compilación, uno por tipo de pantalla, ambos en
`gpsdo_config.h`: `TM1637_BRIGHTNESS` (0-7) y `HT16K33_BRIGHTNESS` (0-15).
Ninguno tiene comando en la consola: se fijan una vez según el módulo montado
y la luz ambiente en la que trabaja.

### 5.5 Los LED de la placa

| LED | Significado |
|---|---|
| **Amarillo (PB8)** | APAGADO = sin fix GPS *y* sin holdover · fijo = fix correcto · parpadeo lento (1 s) = holdover manual, con o sin fix · parpadeo rápido (200 ms) = fix o 1PPS perdido, holdover automático |
| **Azul (PC13)** | latido (heartbeat): parpadea una vez por segundo mientras el firmware funciona (10.1) · parpadeo **rápido** = fallo del firmware o comprobación de la flash fallida al arrancar (2.6), con el motivo en la consola serie · sin parpadeo = la placa no funciona |

---

## Parte 6 — Telemetría por el puerto serie (el informe de 6 líneas)

Una vez por segundo (una vez por PPS), el firmware imprime un bloque de estado
con esta forma (modo legible, `RH`):

```
Up: 000d 02:15:33  UTC: 22/8/2026 14:32:45
Lat: 51.477928 Lon: -0.001531 Alt: 46.5m Sat:10 HDOP:TIME
Freq: 10000000.0000 Hz  10s:0.0  100s:0.02  1ks:0.000  10ks:0.0000
PWM:44653  Vctl:1.970V hit
Learn: algo=11 (LTIC-Lars) gain=auto scale=46 phase=12.3ns LOCK qErr=-8.2ns
BMP:23.4C 1013.2hPa  AHT:22.1C 45.3%rH  INA:12.05V 250mA  Vphase:3.077V dph:1390.5ns  CPU:31%

```

(La posición del ejemplo es el Real Observatorio de Greenwich: longitud cero por
definición y un lugar público a propósito. Su equipo imprimirá, por supuesto,
sus propias coordenadas; si comparte registros, recuerde la opción **Redact
position** del tuner.)

Línea por línea:

| Línea | Campos |
|---|---|
| 1 | tiempo de funcionamiento (contado con el PPS, fiable desde la v1.06) + fecha y hora UTC del GPS |
| 2 | posición (6 decimales), altitud (altitud del GPS **más su `AO`**), satélites, HDOP — o la palabra `TIME` cuando el receptor de temporización está en modo de posición fija; sin fix → `GPS: no position fix yet` |
| 3 | frecuencia contada en bruto (o `---` antes de la primera cuenta) y las ventanas promediadas del error de 10 s / 100 s / 1 ks / 10 ks; cada una aparece solo cuando su búfer se ha llenado |
| 4 | código PWM de 16 bits, tensión de control medida, palabra de tendencia (`hit`, `ACQ`, `DPLL`, `LOCK`, `PLL`, `CORR`, `ZC`, `NOPH`, `NoCT`, `ARM`, `NoPL`, …); en holdover, `[HOLDOVER]` sustituye a la tendencia; `RAILS` la sustituye mientras el lazo va de un extremo del DAC al otro sin engancharse por el camino (build 65; véase la Parte 10); en modo de prueba la sustituye `TEST`, también en holdover (build 72; véase 4.10) |
| 5 | línea Learn propia de cada algoritmo (véase abajo) + `qErr` cuando `SAW 1` está activo: desde el build 79, el qErr del receptor para el pulso cuya lectura dio el `dph` de este segundo (el que se le restó), y `(wait)` mientras no lo hay. Hasta el build 78 era el más reciente del receptor, a menudo ya el del pulso siguiente |
| 6 | temperatura y presión del BMP280 (**en bruto + su `PO`**), temperatura y humedad del AHT, tensión y corriente del INA, tensión del detector LTIC `Vphase`, fase deducida `dph` en ns (con el diente de sierra restado, igual que en el propio lazo) y `CPU:`: la parte del último segundo en la que el procesador no estuvo inactivo. Si al arrancar se encontró un LM75 (build 68), le sigue `LM75:`, la temperatura en °C con tres decimales, o `LM75:---` cuando el sensor deja de responder. Con `TL 1` sigue además un campo `TL:` que desglosa la carga por tareas. |

La línea Learn de cada familia:

- algoritmo 11: `gain=auto|<val> scale=<n> phase=<ns> LOCK|acq`
- algoritmo 12: `ph=<ns> level=<n> corr=<n> arm=<n> sig=<ns> zc=<n> secs=<n>`:
  fase acumulada, último nivel que actuó, correcciones, armados, estimación del
  ruido en vivo, pasos por cero, segundos desde el arranque
- algoritmo 13: `ph=<ns> f=<ps/s> sig=<ns> R=<ns> rej=<n> arm=<n>`, y `HOLD=<s>`
  en holdover, `KF` durante una perturbación (build 69): las estimaciones
  propias del filtro, no la lectura de este segundo
- algoritmo 10: `state=ACQ|DPLL|LOCK`
- algoritmos 3–9: deriva / pendiente / amortiguamiento aprendidos; el 9 añade el
  coeficiente térmico aprendido

**Una línea antes de un informe (build 79).** Un informe sale solo por un
segundo en el que TIM2 contó 10 000 000 con 500 de margen: un segundo sin su
pulso, o sin los 10 MHz a la entrada del contador, no se cuenta. Una racha de
tales segundos no dejaba en el registro más que informes ausentes; ahora el
primer informe tras ella lleva delante una línea:

```
PPS: 1 interval not counted since the last report - TIM2 60000004 counts in 6001 ms (expected 10000000 +-500 in about 1000 ms)
```

Da cuántos intervalos se dejaron fuera, y sus cuentas de TIM2 y duraciones según
el reloj del MCU: un rango cuando fueron varios. Un intervalo largo con unos
10 millones de cuentas por cada segundo de duración: faltaron pulsos del
receptor — la
antena, el receptor, la conexión del 1PPS a PB10. Intervalos de unos 1000 ms
con cuentas lejos de 10 000 000: los 10 MHz a la entrada del contador faltaron
o llegaron perturbados — el oscilador, su alimentación, la conexión a PA15.
Solo en `RH`: `RD` lo leen programas y conserva sus columnas.

**El modo con tabuladores (`RD`)** imprime una línea por segundo con los mismos
datos en columnas (tiempo de funcionamiento, ventanas de frecuencia, satélites,
HDOP, PWM, tensiones, todos los sensores, el TIC en bruto): es el formato para
registrar en una hoja de cálculo. Una columna de media de frecuencia **se deja
vacía hasta que su ventana se ha llenado** — los primeros 10, 100, 1000, 10 000
y 20 000 segundos, respectivamente —, de modo que una gráfica muestre datos
ausentes y no un oscilador que marca cero hercios. El número de campos no cambia
nunca, así que los separadores siguen ahí y un analizador que cuente columnas no
se ve afectado. La cuarta columna es el total acumulado de ciclos de 10 MHz del
contador. Antes del build 79 se imprimía mal en cuanto pasaba de 2^32, unos
siete minutos después del arranque, y saltaba 5 705 032 704 cada 429,5 s; en
un registro antiguo el valor real es ⌊x / 10^10⌋ · 2^32 + (x mod 10^10).
`RP`/`RR` pausan/reanudan el informe. El informe no es
bloqueante: si un equipo abre el puerto pero no lee, el firmware descarta el
final de los informes en lugar de congelar las pantallas (corregido en la v1.06:
una cola CDC llena llegaba a bloquear para siempre la tarea de la pantalla).

---

## Parte 7 — Referencia de comandos (todos)

Puerto serie, 115200 baudios, sin distinguir mayúsculas de minúsculas, cada
comando terminado con Intro. Los comandos con un argumento `[val]` **muestran el
valor actual si se llaman sin argumento**. Hay dos modos de guardado, y el
firmware siempre indica en su respuesta cuál se acaba de aplicar:

- **Los ajustes que describen la placa o sus preferencias se guardan solos** e
  imprimen `[auto-saved: …]`: `TZ`, `TO`, `LT`, `WU`, `SPL`, `SV`, `SVT`, `SVA`,
  `PO`, `AO`, `DV`, `AV`, `VS`, `BL`, `HM`, los ajustes GNSS `GI`, `GE`, `GC`,
  `CD` y `GNSS`, y los `KR`, `KQ`, `KT`, `KC` y `KF` del algoritmo 13 (estos
  imprimen `saved`), además de `CT` (guarda automáticamente el grupo PID que
  deduce) y `LC` (se guarda automáticamente con PASS).
- **Los ajustes del lazo y la ruta de salida permanecen en RAM hasta que los
  guarde**: ganancias, parámetros LTIC/Lars/algoritmo 12, `LA`, `SP` y
  `DAC PWM|DITH|EXT`. La respuesta indica el grupo exacto que hay que guardar
  para conservar el cambio (`[not saved — run 'ES …']`).
- **En modo de prueba** (`TEST ON`, 4.10) no se escribe nada: un ajuste que se
  guarda solo se rechaza antes de cambiar nada, con
  `…: not in test mode - it writes to the flash (TEST OFF first)`, y la
  indicación de los ajustes en RAM dice `… after TEST OFF to keep it`.

La chuleta del Apéndice E da cada comando en una línea, con cada mensaje que la
placa imprime por su cuenta y lo que muestran los LED.

### Versión, ayuda, estado
| Comando | Qué hace |
|---|---|
| `V` | versión, autores, créditos y el **CRC-32 de la imagen de la flash**, calculado al arrancar a partir de la propia flash. A diferencia de la marca de tiempo de compilación, no puede estar desfasado: el sistema de compilación de Arduino reutiliza los archivos objeto, así que un sketch que no ha editado conserva una fecha anterior. Cuando un registro no coincide con lo que usted recuerda, fíese del CRC. |
| `H` / `?` | lista de comandos · `H TZ` = detalles de las zonas horarias |
| `SW` | uso máximo de las pilas (watermarks), memoria dinámica libre, tiempo de funcionamiento y su origen, ppm del reloj del MCU frente al GPS y la **carga del procesador por tarea**, de mayor a menor, promediada en una ventana real de 100 s formada por intervalos de un segundo. Se mide con el contador de ciclos del Cortex-M4 en cada cambio de contexto, así que es exacta y no muestreada. El tiempo de las interrupciones se atribuye a la tarea interrumpida: léalo como «el procesador estuvo aquí», no como «esta tarea consumió esto». |
| `TL 0\|1` | las mismas cifras por tarea en la línea de telemetría, como campo `TL:`. Desactivado en cada arranque y nunca guardado: es un diagnóstico de banco, no un ajuste. |
| (ninguno) | `RP` / `RR` pausan y reanudan la telemetría; se probó y se eliminó un conmutador de una sola tecla TAB/ESC: los terminales reales y el tuner envían líneas terminadas en CR/LF y nunca un TAB o un ESC suelto, así que no se podía usar desde las herramientas que la gente usa realmente. |

### Salida (el DAC)
| Comando | Rango | Qué hace |
|---|---|---|
| `SP [n]` | 1..65535 (sin argumento = 32767, mitad de escala ≈1,65 V) | fija directamente el DAC de control: control manual durante los experimentos |
| `up1`/`up10`/`dp1`/`dp10` | — | mueve el PWM ±1/±10 (rechazado durante una calibración en curso) |
| `DAC` | `PWM`/`DITH`/`EXT` | sin argumento: informe — ruta de salida, códigos de 24 y 16 bits, Vctl **ordenada y medida**, un paso en µHz (requiere CT) y, en una placa con puente de rango, a qué posición pertenece la planta. Con argumento: selecciona la ruta de salida activa — **no** se guarda sola: la conserva `ES ALGO`, como indica la respuesta, y también un `DV`, `AV` o `VS` que se guardan solos, porque escriben el mismo grupo. El puente de la placa conmuta la señal; este comando indica al firmware qué ruta está controlando. Si no está fijado, `DITH`. |
| `DV [v]` | 2,50..5,50 V | tensión a fondo de escala, para la tensión «ordenada» del informe — **se guarda solo**. `3.30` (por defecto) es el modelo del PWM; en una placa con AD5680, cuya referencia es un ADR4540, fije `4.096`. Se conservan tres decimales. |
| `AV [x]` | 1,00..10,00 | relación de división del divisor situado antes del pin del ADC, para la tensión «medida» y toda presentación de Vctl — **se guarda solo**. `1.00` (por defecto) = conexión directa. |
| `VS [VCC\|VREF]` | — | a qué está conectado mediante puente el divisor de PA0 — **se guarda solo**. `VCC` (por defecto) es el carril de 5 V, como en todas las placas anteriores a la V3. `VREF` es la referencia de tensión, y entonces el informe `DAC` compara la lectura con `DV` y avisa si la diferencia supera el 5 %. |
| `SPAN [CLR FULL\|REDUCED]` | — | el puente de rango del EFC en PB14 (`GPSDO_SPAN_SENSE`): sin argumento = la posición en la que está el puente y la calibración `CT` (K y punto nulo) asociada a cada posición. `CLR` olvida la calibración de una posición: la que se midió en el lugar equivocado. El informe `DAC` imprime las mismas líneas. |

**Tres rutas, un nodo.** Las tres rutas de salida se pueden compilar juntas; el
comando `DAC` elige en cuál escribe el firmware, y el puente de la placa decide
qué señal llega al filtro del EFC (no hay ningún multiplexor por software: dos
excitadores en un mismo nodo serían un fallo de hardware). Al arrancar se
inicializan todas las rutas compiladas, para que un cambio de ruta no produzca
picos, pero cada paso de control escribe **solo en la ruta seleccionada**: un
AD5680 no seleccionado mantiene su último código, y mientras `EXT` está activa
el pin del PWM se mantiene en nivel bajo (desde el build 69; antes seguía
reproduciendo su último código, es decir, una portadora en el filtro del PWM).
`PWM` es el PWM simple de 16 bits en PB9 (en un build con el motor de dithering:
ese motor con resolución de LSB enteros, la misma tensión, sin reconfiguración).
`DITH` es la portadora de 13 bits + el dithering sigma-delta de 1 bit en
PB9/TIM4 CH4, con una resolución efectiva de 24 bits en media temporal
(portadora ≈11,7 kHz con el reloj de temporizadores de 96 MHz del BlackPill;
`DAC` imprime el valor de la placa; DMA). `EXT` es el AD5680 por SPI emulado por
software (bit-banging) en PB4/PB0/PB2, escrito aproximadamente una vez por
segundo (~20 µs con las interrupciones enmascaradas).

Internamente, el valor de control es **un único código de 24 bits**; el valor de
16 bits de la pantalla, del anillo de la flash y de los registros es ese número
redondeado: una vista, no una segunda variable. Las correcciones finas se
acumulan en el byte bajo (un código de 24 bits que no es múltiplo de 256 es la
prueba de que la ruta fina está actuando; el informe `DAC` lo señala). En `EXT`,
el valor ordenado se lleva a la parte de **18 bits** por escalado, no por
truncamiento: `code18 = code24 × 262143 / 16777215`. La trama SPI del AD5680 es
de 24 bits — `[0000][D17..D0][00]` —, con 18 significativos, así que «tensión de
control de 24 bits» en la documentación se refiere al valor que maneja el lazo
(y que `DITH` realiza de verdad como media temporal); el propio chip resuelve 18
bits. El escalado hace que el fondo de escala de 16 bits caiga exactamente en el
fondo de escala del chip, y por eso K y todos los coeficientes medidos en una
ruta valen sin cambios para la otra. A 4,096 V (el ADR4540), un LSB del DAC son
15,6 µV; en `EXT`, la referencia *es* la tensión de control, así que su deriva
lenta se traslada 1:1 a la frecuencia.

La comparación entre la tensión ordenada y la medida del informe solo es fiable
cuando las dos escalas corresponden a la placa: `DV` indica qué significa el
código a fondo de escala en la salida (3,30 V = el modelo del PWM, por defecto)
y `AV`, la relación de división antes del pin del ADC (1,00 = directo). Con un
DAC externo de 4,096 V y un divisor en el punto de medida, fijar ambos convierte
la comprobación, de una suposición de placa con PWM, en una afirmación sobre
esta placa concreta; sin ellos, marcará MISMATCH en cada lectura. Ambos se
guardan solos.

**Dos rangos, dos calibraciones (`GPSDO_SPAN_SENSE`, PB14).** Una placa con el
adaptador de nivel del EFC puede hacer funcionar el oscilador en todo el rango
de control o en uno reducido, y son dos plantas distintas: en el prototipo V3, K
es unas 3,5 veces menor en la posición reducida (3,3–3,6×, ambas medidas con la
misma referencia). Conecte el segundo polo del puente de rango a **PB14**
(puente colocado = PB14 a masa = REDUCED; abierto o sin cable = FULL) y el
firmware conservará una calibración `CT` para cada posición:

- cuando se cambia la posición del puente (con eliminación de rebotes,
  aproximadamente medio segundo; en modo de prueba, 4.10, al llegar `TEST OFF`),
  los coeficientes del lazo se recalculan a partir de la K de esa posición y el
  código de control se reasigna para que el pin del EFC mantenga su tensión: la
  frecuencia antes del cambio es la frecuencia después. La reasignación necesita
  un par de códigos que se sepa que dan la misma tensión en ambas posiciones; el
  firmware lo aprende solo: el código en el que estaba enganchado el lazo antes
  del cambio, emparejado con el código en el que se engancha después o con el
  código de 10 MHz que encuentra allí `CT`. Solo cuenta un código que sea
  realmente un punto nulo: no uno mantenido en holdover, no uno fijado a mano
  (`SP`, `up`/`dp`) hasta que el lazo haya perdido el enganche y lo haya
  recuperado, y no uno alejado del punto en el que `CT` encontró los 10 MHz en
  esa posición: debe estar a menos de 5e-8 del punto nulo de esa posición y no
  más cerca del de la otra (a menos de 5e-9 de su propio punto nulo siempre
  cuenta). La última prueba detecta un lazo enganchado con la planta equivocada,
  que es lo que produce un banco cableado a mano cuando el adaptador entra o
  sale antes de que PB14 lo siga. Cada rechazo se imprime. Mientras no haya un
  par, un cambio de posición conserva el código y el lazo vuelve a adquirir;
- una posición que no se ha calibrado nunca funciona con los coeficientes de la
  otra posición — como siempre ha hecho una placa con una sola calibración —,
  mientras `CT` se inicia solo en cuanto hay un fix GPS (nunca en holdover ni en
  modo de prueba), con hasta tres intentos más a los 10, 20 y 40 minutos de un
  fallo;
- un cambio del puente hecho con la placa apagada se gestiona al encenderla,
  antes de que arranque el lazo. Desde el build 65, el código guardado se
  reasigna a partir del rango en el que, según la ranura del almacén de datos en
  vivo, se escribió, y no a partir del rango que indica el registro de ajustes:
  son dos escrituras separadas, y un corte de corriente entre ellas tras un
  cambio de posición, o un registro cuyo guardado falló, llegaba a arrancar el
  oscilador con un error de más de 1e-7.

`SPAN` muestra el estado, y el informe `DAC` lo imprime bajo la línea de la
planta. Una placa calibrada antes de cablear PB14 tiene su única calibración
asignada a la posición que leyó el pin la primera vez que arrancó con detección
de rango: FULL, si el cable aún no estaba. Si esa calibración se hizo en
realidad en REDUCED, el primer `CT` en la otra posición mide la misma planta, lo
indica y olvida la calibración errónea; `SPAN CLR` hace lo mismo a mano. Las
ganancias manuales en LSB (`LG`, `MG`, `LTK`) no se reescalan: un cambio de
posición avisa de cada una que esté fijada.

`SPAN` también imprime el **punto nulo** de cada posición — el código en el que
`CT` encontró los 10 MHz, actualizado con los pares medidos desde entonces —,
que es con lo que compara la prueba anterior. Los puntos nulos solo proceden de
`CT`, así que una placa calibrada antes del build 58 no tiene ninguno: ejecute
`CT` una vez en cada posición y la prueba quedará activa. `SPAN CLR` olvida la K
y el punto nulo de una posición, y el par.

### Calibración
| Comando | Duración | Qué hace |
|---|---|---|
| `C` | ~2 min | el centrado del PWM de dos puntos, más antiguo |
| `CT` | ~3 min (+8 con una K pequeña) | **sensibilidad de sintonía K del oscilador + ajuste automático del PID 3–9 y LTIC; guarda el PID automáticamente**; ejecútelo primero. Con una planta de baja ganancia (pocos Hz/LSB: EFC de rango reducido, DAC externo), una segunda pasada vuelve a medir alrededor del código de 10 MHz ajustado: 0,8 Hz de excursión sea cual sea el rango, cada punto como media de 100 s, así que K se obtiene con un error de alrededor del 1 % |
| `LC` | ~5 min | **calibración del detector de fase (ns/V, offset, rango); se guarda sola con PASS**; ejecútela en segundo lugar |
| `ACG g [cap]` | — | centrado en ACQ: ganancia 50..20000 LSB/V, paso máximo 5..1000 LSB |
| `AP` | — | armar a mano el divisor picDIV |

### Modo e informes
| Comando | Qué hace |
|---|---|
| `RH` / `RD` | informe legible / con tabuladores |
| `RP` / `RR` | pausar / reanudar el informe de 1 Hz |
| `TL 0\|1` | carga del procesador por tarea en la línea de telemetría (`SW` la muestra una vez; la barra de título de la TFT muestra siempre el CPU% total) |
| `MH` / `MD` | holdover (PWM congelado, el oscilador funciona libre — o, en los algoritmos 10–13, guiado por el modelo de holdover cuando se lo ha ganado: 4.7) / disciplinado |
| `TEST [ON\|OFF]` | modo de prueba (build 72, 4.10): el lazo apagado y el DAC en sus manos (`SP`, `up`/`dp`), nada escrito en la flash — todo comando que la escribiría se rechaza hasta `TEST OFF`, que devuelve el código. Sin argumento: si está activo y desde cuándo. Solo en RAM |
| `F` | vaciar los búferes circulares del promediado de frecuencia |
| `T [0\|1\|baud]` | túnel GPS transparente por USB para u-center: `T`, `T 1` o `T <baud>` (4800..921600) lo abren, `T 0` lo cierra — por Bluetooth, o escrito en el túnel tras un segundo de pausa (build 75; hasta el build 74 se cerraba a los 300 s) |

### Selección de algoritmo y PID clásico (véase la Parte 4)
| Comando | Rango | Qué hace |
|---|---|---|
| `LA [n]` | 0..13 | elegir / mostrar el algoritmo del lazo |
| `LP [n]` | algo 0..9 | listar los parámetros PID |
| `KP/KI/KD n val` | algo 3..7, 0..100000 | fijar las ganancias |
| `IL n val` | algo 3..9, 100..100000 | fijar el límite del integrador |
| `BC` / `BS` | 0,0001..1,0 Hz | punto de cruce / escala de la mezcla del algoritmo 8 |
| `NS` | 1..10000 LSB | paso máximo del algoritmo 9 |

`ES PID` conserva las ganancias, el límite, `BC`, `BS` y `NS`, y cada uno lo
dice al fijarlo: `[not saved — run 'ES PID' to keep it]` (`KP`, `KI`, `KD` e
`IL` desde el build 73). `LA` lo conserva `ES ALGO`.

### LTIC (algo 10) — guardar con `ES LTIC`, listar con `LL`
| Comando | Rango / por defecto | Significado |
|---|---|---|
| `LNV` | 0..1e6 | pendiente del detector, ns por voltio (la mide LC) |
| `LZO` | 0..3,3 V | offset del cero del detector, en voltios |
| `LRN` | 2..1e9 ns, o `0`/`1`/`R` | rango del detector, en ns (lo mide `LC`; admite decimales y exponentes: `LRN 2500.7`, `LRN 1e3`). El mismo comando controla también el autoaprendizaje — la compensación anticipativa de la deriva y el amortiguamiento de los algoritmos 3–10 —: exactamente `LRN 0` lo congela (lo aprendido se sigue aplicando), `LRN 1` lo reanuda (activado por defecto), `LRN R` devuelve la deriva y el amortiguamiento a sus valores teóricos y lo guarda en el acto, y `LRN` sin argumento muestra el estado. Cualquier otra cosa se rechaza. `LRN 0`/`LRN 1` se guardan con `ES FLAGS` |
| `LAT` | 0,001..1e9 ns (100) | umbral de fase para ACQ |
| `LDT` | 1e-13..1,0 (5e-10) | umbral de deriva para pasar de DPLL a LOCK |
| `LIV` | 1..600 s (300) | intervalo entre correcciones en LOCK |
| `AQP/AQI/AQD/AQL`, `DPP/DPI/DPD/DPL`, `LKP/LKI/LKD/LKL` | 0..100000 | PID de cada etapa |
| `LPOL` | −1 / 0 / +1 | polaridad PWM→fase (0 = sin fijar: el lazo se detiene y lo indica; `LC` la mide) |
| `LCV` | 0..3,3 V | tensión objetivo del centrado en ACQ |
| `LRM` | 0 / 1 (1), no se guarda | cómo se lee la ráfaga del detector: 1 = una recta a través de 64 conversiones, leída en el propio flanco; 0 = la mediana de 16, como hasta el build 60 |
| `LB` | — | contadores desde el arranque (flanco captado, recta rechazada y por qué, lectura mantenida, un tercio descartado y curvatura típica desplazada — build 71) y después la última ráfaga: tomada en el flanco o tarde, por qué se rechazó su recta, el instante y el código de cada conversión, la recta, su dispersión, su curvatura y la típica de la placa, a qué distancia están sus tercios entre sí y la velocidad de caída |
| `FA`/`FAD`/`FAL` | 10 / 100 / 1000 s | ventana de la media del término de amortiguamiento (ambas / DPLL / LOCK) |

### LTIC-Lars (algo 11) — guardar con `ES LTIC`
`LG` (0..10000, 0=auto), `LD` (por defecto 3), `LTC` (1..600 s, por defecto 60),
`LFD` (1..100, por defecto 2), `LTO` (0..3,300 V, por defecto 2,111 V), `LPL`
(1..10000 ns, por defecto 100), `LPF` (1..100, por defecto 5), `LTK` (±32000,
0=desactivado), `LTR` (0..3,300 V) — significado en la Parte 4.4.

### Algo 12 (acumulador multinivel) — guardar con `ES ALGO`, listar con `ML`
`MG` (0..10000 LSB/ns, 0=auto a partir de CT), `MR` (0..10, por defecto 7), `MM`
(0..1, por defecto 1 = modo tranquilo), `MF` (0..3, origen de los límites, por
defecto 0), `MFT` (0=3600 s, o 2048..65535 s), `MLP <nivel> <ns>` (nivel 0..10)
— significado en la Parte 4.5.

### Algo 13 (Kalman) — se guarda al escribirlo, sin `ES`
`KR` (0..1000 ns, 0 = medir), `KQ` (0..1, 0 = adaptar), `KT` (10..10000 s, por
defecto 100), `KC` (10..10000 s, 0 = auto = KT/3; vigente tras la primera
estabilización del lazo), `KF` (10..250 s, 0 = desactivado, por defecto 16: el
horizonte mientras dura una perturbación), `KL` (lista el estado del filtro) —
significado en la Parte 4.6.

### Modelo de holdover y receptor (build 72) — guardado automático (`ES HM`, `ES GNSS`)
| Comando | Rango | Qué hace |
|---|---|---|
| `HM` | — | el modelo de holdover: estado, ajuste, holdovers virtuales, un holdover en curso (4.7, ejemplos en 4.9) |
| `HM 0\|1\|2` | — | guiado desactivado / automático (por defecto: cuando sus holdovers virtuales superan a un DAC congelado) / activado (en cuanto se han aprendido 24 h) |
| `HM X BMP\|AHT\|INA\|LM75\|OFF` | — | la segunda entrada (la presión es siempre la del BMP280); reinicia el aprendizaje |
| `HM P 0\|1` / `HM A 0\|1` | — | el término de presión / de envejecimiento; reinicia el aprendizaje |
| `HM TAU <min>` | 10..720 | el retardo de las entradas (120); reinicia el aprendizaje |
| `HM MEM <h>` | 12..240 | la memoria del modelo (48); reinicia el aprendizaje |
| `HM RESET` | — | reinicia el aprendizaje |
| `GI` | — | integridad GNSS: antena, interferencias, suplantación; las máscaras, los retardos, los sistemas y las señales (4.8, ejemplos en 4.9) |
| `GI 0\|ALL\|ANT JAM SPOOF` | — | qué fallos inician un holdover (0 = solo informar, por defecto) |
| `GE <grados>\|OFF` | 0..60 | máscara de elevación (`OFF` = la propia del receptor) |
| `GC <dBHz>\|OFF` | 1..50 | C/N0 mínima por satélite (`OFF` = la propia del receptor) |
| `CD <ns> [<user ns>]\|OFF` | ±20000 / ±1000000 | retardo del cable de antena y retardo de usuario: desplaza el PPS (4.9: el 1PPS en UTC) |
| `GNSS <lista>\|OFF` | GPS GAL GLO BDS QZSS SBAS | constelaciones (GPS se mantiene siempre; no disponible en un LEA-6T) |
| `GSIG <lista>\|OFF` | `L1` `L1L2` `L1L5`, o señales: GPS L2C L5, GAL E5A E5B, GLO L2, BDS B2 B2A, QZSS L1S L2C L5 | las señales de un F9 (build 75): siempre la señal L1 de cada sistema, y lo que se nombre junto a ella; solo se escriben las señales que tiene el receptor (`OFF` = las propias del receptor; no disponible en un LEA-6T ni un M8T) |
| `GR [HOT\|WARM\|COLD]` | — | reinicia el receptor y lo vuelve a configurar: como al arrancar, luego `GE GC CD GNSS GSIG`, luego un survey-in nuevo — no en uno que conservó el Time Mode, salvo que hayan cambiado `SVT` / `SVA`; mientras tanto el lazo está en holdover (4.8). Se hace por sí solo, sin el reinicio, cuando el receptor ha perdido sus ajustes |

### GPS, hora, sensores
| Comando | Rango | Qué hace |
|---|---|---|
| `SV 0\|1` | — | survey-in / Time Mode desactivado/activado (se aplica desde el siguiente survey-in: `GR` o un arranque) — **se guarda solo** |
| `SVT <s>\|DEF` | 10..86400 s | tiempo mínimo del survey-in (`DEF` = `GPSDO_SVIN_MIN_SECS` de la compilación), desde el siguiente survey-in (4.8) — **se guarda solo** (`ES GNSS`) |
| `SVA <m>\|DEF` | 0.01..100 m | límite de exactitud del survey-in (`DEF` = `GPSDO_SVIN_ACC_LIMIT` de la compilación); un survey-in termina cuando se cumplen los dos — **se guarda solo** (`ES GNSS`) |
| `TZ <ciudad\|regla>` | p. ej. `TZ Adelaide` | zona horaria con horario de verano (`H TZ` para los detalles) — **se guarda solo** |
| `TO <h[:mm]\|A>` | −14..+14 | desfase fijo respecto a UTC, o `A` = automático a partir de la posición GPS (regla de horario de verano de la UE) — **se guarda solo** |
| `LT 0\|1` | — | mostrar la hora UTC / local — **se guarda solo** |
| `PO <f>` | −5000..5000 Pa | corrección de presión que se suma a la lectura del BMP280 — **se guarda sola** |
| `AO <f>` | −3000..3000 m | corrección de altitud que se suma a la **altitud del GPS** — **se guarda sola** |
| `SAW 0\|1` | — | corrección del diente de sierra (qErr) desactivada/activada; `SAW` sin argumento muestra el estado; se recomienda activarla con un receptor de temporización (se guarda con `ES FLAGS`) |
| `WU 0\|1` | — | calentamiento del OCXO al arrancar — **se guarda solo** |
| `SPL 0\|1` | — | animación de arranque desactivada/activada — **se guarda sola** |
| `BL [%]` | 30..100 | brillo de la retroiluminación de la TFT — **se guarda solo**. `BL` sin argumento muestra el valor. |

**La retroiluminación, y por qué el 100 % es el ajuste más silencioso.** `BL`
controla un MOSFET de canal P en **PB5** (TIM3 CH2, 20 kHz) situado entre el
carril de 3,3 V y el ánodo de los LED de la pantalla: puerta a través de ~47 Ω,
una resistencia de 100 kΩ a masa y 10–47 µF de condensador de desacoplo en el
drenador. La etapa **invierte** — una puerta en nivel bajo es el brillo máximo
—, así que el firmware escribe el complemento, y `BL 100` corresponde a un valor
de comparación de cero: el pin queda estáticamente en nivel bajo y la etapa no
conmuta en absoluto. Esto importa porque es el carril de 3,3 V el que alimenta
VDDA y, con ello, la referencia del ADC, la lectura de la fase y la medida de
Vctl. El brillo máximo es el ajuste más silencioso, no el más ruidoso; atenuar
cuesta algo de ruido en el carril y, a cambio, reduce la carga y el calor en una
caja acoplada térmicamente al OCXO.

El mínimo del 30 % existe por una razón que no es eléctrica: por debajo de
aproximadamente un tercio, la pantalla deja de ser legible en lugar de atenuarse
de forma útil, así que un `3` escrito por error le dejaría mirando algo que bien
podría ser una placa muerta. En una placa sin el MOSFET, el pin simplemente
lleva una onda cuadrada y no ocurre nada. `BL` se compila con cualquier TFT
y **cede PB5 al generador de prueba de 2 kHz** si este se ha activado
explícitamente: un valor por defecto no debe quitarle un pin a una elección
deliberada.

### Guardar, restaurar, reiniciar
| Comando | Qué hace |
|---|---|
| `ES [obj]` | **guarda** todo (sin argumento) o un grupo: `TZ`, `PID`, `LTIC`, `FLAGS`, `ALGO`, `PO`, `HM`, `GNSS`. `ALGO` es el algoritmo, el código y la ruta de salida, y con ellos el bloque del algoritmo 12 (hasta el build 71 ese bloque necesitaba su propio `ES ALGO12`, que se sigue aceptando) |
| `ER` | **restaura**: vuelve a leer ahora los ajustes de la flash (deshace los cambios no guardados) |
| `EE` | **borra** la ranura de ajustes: valores por defecto en el siguiente arranque |
| `EB` | **copia de seguridad**: imprime como texto el registro de ajustes guardado: una cabecera con su longitud y su CRC-32 y después líneas en hexadecimal. El botón **Backup…** del tuner lo guarda en un archivo. Es lo que está *guardado*, así que, si hay un cambio sin guardar, ejecute antes `ES` |
| `EL <offset> <hex>` … `EL END <longitud> <crc32>` | **recupera** un registro impreso por `EB`, línea a línea (el botón **Restore…** del tuner). No se escribe nada a menos que coincidan la longitud y el CRC; entonces se carga de inmediato, incluido el código del DAC guardado con él por `ES`, que un lazo en marcha recibe como un salto: recupérelo mientras no se esté midiendo nada, o reinicie (`RB`) después. El registro contiene la calibración CT / LC / de rango, así que pertenece a la placa de la que procede |
| `EW` | desgaste del flash ring: ciclos de borrado, ranuras usadas, sector/dirección |
| `FR` | estado del anillo, de solo lectura (siempre disponible desde la v0.96) |
| `CS` | estadística de correcciones: número, pico, RMS de las últimas 100/1k/10k/100k correcciones; pequeño y estable es bueno, creciente es malo |
| `RB` | reinicio en caliente (conserva los ajustes, pero **no** guarda nada antes automáticamente) |
| `CR YES` | reinicio en frío: borra los ajustes y los datos aprendidos y vuelve a los valores de fábrica (el YES es obligatorio porque el modelo aprendido tarda días en reconstruirse) |

### Peculiaridades conocidas de la v1.10 (lista honesta)

Ninguna conocida en el momento de escribir esto. Las dos indicadas para la v1.07
— `LRN` interpretaba su argumento como un número entero (`LRN 1e3` activaba el
aprendizaje y `LRN ON` lo desactivaba) y `LRN R` sugería un `ES FLAGS` que no
guarda el restablecimiento — están corregidas en el build 58.

## Parte 8 — El tuner para PC

`tools/gpsdo_tuner.py` — una consola de escritorio para observar y ajustar. Hace
todo lo que hace un terminal y, además, muestra gráficas en vivo y registra en
CSV.

### 8.1 Instalación y arranque

Python 3.9 o posterior y, después:

```
pip install PySide6 pyqtgraph pyserial tzdata
```

(`tzdata` solo lo usa el botón *Generate tz_table.h*; en Linux/macOS ya lo
proporciona el sistema.)

Para ejecutarlo: `python gpsdo_tuner.py` (en Windows también con doble clic).

### 8.2 Conexión

Elija el puerto en la barra de herramientas, velocidad 115200, Connect. Un
puerto compartido en la red —con ser2net, o con un puente serie en un módulo ESP
cableado donde va el HC-06— se elige como **Network port…** al final de la
lista de puertos, o se escribe en la casilla del puerto como
`socket://host:port` o `rfc2217://host:port`; tras conectar una vez, queda en la
lista (build 79, README_TUNER). El tuner
lee de inmediato la versión del firmware y **todos** los parámetros actuales
(`LL`, `SPAN`, `FA`, `LP 3`–`LP 9`, todos los comandos de Lars y del
algoritmo 12, `MLP 0`–`MLP 10`, `KL`, `GI`) y rellena todas las pestañas: verá el estado
real del equipo, no los valores por defecto. La línea de estado muestra
`state: LOCK (locked)`, etc. — en rojo `RAILS`, `RD` y el `TEST` del modo de
prueba (4.10); los títulos de las gráficas siguen al algoritmo activo.

### 8.3 Las pestañas

| Pestaña | Qué edita |
|---|---|
| **PID algo 3-9** | una página por algoritmo, elegido arriba como en la pestaña LTIC (build 72), con su nombre, unas palabras y solo sus ajustes: Kp/Ki/Kd/IL para 3-7, IL con `BC`/`BS` para 8 y con `NS` para 9; Read (`LP`) / Save (`ES PID`) |
| **LTIC (algo 10-13)** | una página por algoritmo, elegido arriba (build 72; elegir no envía nada, **Make active** envía `LA` tras preguntar): 10 — los tres cuartetos de PID de las etapas y las ventanas de la media del término de amortiguamiento (FA), Read (`LL`) / Save (`ES LTIC`) / Revert (`ER`); 11 — `LG LD LTC LFD LTO LPL LPF LTK LTR` con botones Set; 12 — `MG MR MF MFT` + la tabla completa de límites de 11 filas (`Send limits`, `Read all`, `List (ML)`, `Save (ES ALGO)`); 13 — `KR KQ KT KC KF`, que la placa guarda al fijarlos, y lo que dice `KL` |
| **Calibration** | `LNV LZO LRN LCV LAT LIV LPOL`; y, solo de lectura (build 72), el puente de rango del EFC tal como lo da `SPAN`: la posición en que está y, para FULL y REDUCED, lo que `CT` midió allí (K en mHz/LSB y LSB/Hz, el punto nulo), su cociente y el par de códigos; se lee al conectar y de nuevo tras un mensaje `SPAN:` o el final de un `CT` |
| **GNSS** | los ajustes del receptor (`GNSS GE GC CD GI`) y del survey-in (`SV SVT SVA`); **Send and restart** (lo que cambió, luego `GR`), **Restart only**, **Read** (`GI`); lo que dice el módulo — nunca la posición. Sigue también la nueva configuración que la placa hace por sí misma cuando el módulo perdió sus ajustes, y lee `GI` otra vez tras ella |
| **Raw monitor** | todo lo que envía la placa, sin analizar; controles del registro |
| **Help** | la referencia de comandos del firmware |

Recuerde que la regla del firmware también se aplica aquí: **los botones Set
solo cambian la RAM; el botón Save de la pestaña ejecuta el `ES ...` que lo
guarda.**

Bajo las pestañas, una línea de órdenes envía cualquier orden tal como se
escribe; los botones junto a ella envían `H` (la lista de órdenes), `RP` y `RR`
(pausar y reanudar el informe: una respuesta larga se lee entonces sin líneas
del informe — build 79).

Las pestañas se reparten en tantas filas como necesite el ancho del panel
(build 72) y no cambian de sitio; `Ctrl+Tab` pasa de una a otra. **Theme**, en
la barra sobre las gráficas — Auto, Light o Dark —, da una ventana oscura
también en Windows 10 (Auto sigue el modo de las aplicaciones del sistema) y se
recuerda para el siguiente arranque.

### 8.4 Las gráficas

Tres paneles, actualizados continuamente con la telemetría de 1 Hz. Los paneles
superiores dependen de la familia del algoritmo: fase (`dph`/`ph`) y tensión del
detector para 10/11/12 (con la línea gris de referencia y las líneas rojas que
marcan la banda válida, cuando se conoce la calibración), y deriva y tensión de
control para los clásicos. El panel inferior muestra siempre el error de
frecuencia en Hz. Barra de herramientas: selector del intervalo de tiempo (1 min
… all), Follow live, Clear. La resolución es la de la telemetría: los sucesos de
menos de ~2 s no se ven, y las gráficas se fían de la placa.

### 8.5 Registro (las gráficas no son un registrador)

Raw monitor → **Start logging**, formato Full log / CSV only / Both:

- **Full log** `gpsdo_YYYY-MM-DD_HH-MM-SS.log`: cada línea tal como se imprimió,
  ~217 MB por semana a 1 Hz.
- **CSV**: columnas analizadas:
  `utc, up_s, algo, state, dph_ns, qerr_ns, vphase_v, pwm, f10, f100, ph_ns, level, corr, sig_ns, zc, bmp_c, sat, hdop`
  (~65 MB por semana). Celda vacía = ese campo no estaba en ese segundo (nunca
  cero).
- **Redact position** (activado por defecto) borra Lat/Lon/Alt del registro
  completo guardado: comparta registros sin publicar la ubicación de su tejado.

---

## Parte 9 — Ajustes, el flash ring y el desgaste

Todo lo persistente está en un único **anillo con nivelación del desgaste**
(wear levelling) en el sector 7 de la flash: 255 ranuras de 512 bytes. Cada
guardado (un `ES`, un `LC` superado o una actualización de los datos aprendidos)
escribe la siguiente ranura libre; el sector solo se borra cuando el anillo da
la vuelta — una vez cada 255 guardados —, y al dar la vuelta los registros más
recientes de ajustes, de Kalman y de datos en vivo se conservan a través del
borrado (desde el build 65; antes solo se conservaba la ranura que se estaba
escribiendo y el siguiente arranque podía hacerse con los valores por defecto).
Al ritmo al que guarda este firmware (incluso un banco con mucha actividad hace
unos 73 guardados al día), eso supone un borrado cada ~3,5 días, y la flash del
F411 soporta unos 10 000 borrados por sector: **unos 96 años**. No la desgastará
nunca. `EW` muestra los contadores reales cuando tenga curiosidad.

El anillo comparte dos tipos de registros:

- **Ajustes** (`ES` y similares): todo lo que ha elegido usted, guardado solo
  cuando lo pide. Los guardados parciales (`ES PID`, etc.) escriben el bloque de
  ajustes *completo*, partiendo del último guardado, así que guardar un grupo no
  puede sobrescribir otro.
- **Datos en vivo**: lo que el equipo aprende solo: la calibración `LC`, el
  modelo aprendido de deriva y amortiguamiento y el último punto de trabajo. Se
  guardan automáticamente, pero con histéresis (solo cuando algo ha cambiado
  realmente en una cantidad significativa, y como mucho cada 20 minutos); `LC`,
  `LRN R` y un cambio del puente de rango los guardan en el acto. El punto de
  trabajo se guarda por sí solo (desde el build 65) cuando se ha alejado más de
  0,02 Hz del guardado (en LSB a través de la K de `CT`; 64 LSB sin `CT`) y el
  lazo lleva enganchado 20 minutos sin interrupción y sin saltos (un código
  escrito con `SP`, `up` o `dp`, por pequeño que sea, o dejado por una
  calibración, vuelve a empezar los 20 minutos); nunca en holdover, en modo de
  prueba, durante una calibración ni mientras se está resolviendo un cambio del
  puente de rango; los algoritmos 0–9 no tienen enganche y nunca lo guardan de
  esta forma. Hasta el build 64 solo se escribía junto con el modelo de deriva,
  que los algoritmos 11–13 no modifican, así que un arranque en frío podía
  empezar con medio hercio de error. La ranura indica también a qué rango
  pertenece su código; una ranura escrita por el build 64 se sigue cargando. Un
  guardado que la flash rechaza se reintenta 20 minutos después.

Actualizaciones del firmware: los ajustes escritos por la v1.04/v1.05 se migran
al cargarlos (v4→v5 añade el bloque del algoritmo 12 con sus valores por
defecto); un bloque de ajustes de una versión radicalmente distinta, o una
ranura dañada, se trata como «inexistente»: valores por defecto, y el firmware
pide una calibración en el siguiente arranque. El propio anillo se repara solo:
una ranura escrita a medias por un corte de corriente no supera el CRC
y simplemente se omite; prevalece la ranura válida anterior.

La lista práctica, una última vez:

- regrabación rutinaria del firmware: segura, los ajustes se conservan (Parte
  2),
- después de una sesión de ajuste: `ES`,
- antes de vender o regalar un equipo: `CR YES`,
- cuando un equipo se comporta de forma extraña tras una sesión de experimentos:
  `ER` (recarga los ajustes guardados y probados), y solo después empiece
  a diagnosticar.

---

## Parte 10 — Resolución de problemas

| Síntoma | Causa probable → solución |
|---|---|
| No compila, error de `ltoa` | núcleo STM32 3.0.0: vuelva a la 2.12.0 (Parte 1.1) |
| Compila, pero imprime `?`, basura o huecos donde debería haber números (`LB`, `CS`, `KR`/`KQ`); al arrancar, `WARNING: built without float printf` | Tools → C Runtime Library → **Newlib Nano + Float Printf/Scanf**; después compile y grabe de nuevo (1.6) |
| TFT en blanco tras compilar con el núcleo 3.0.0 | lo mismo: núcleo 2.12.0 |
| TFT en blanco con un núcleo 2.x | controlador incorrecto en `User_Setup.h` o falta `TFT_MISO PA6` (Parte 1.4) |
| El arranque se cuelga justo después de `TFT: init start` | lo mismo que arriba: revise el cableado y el `#define` del controlador |
| No aparece el puerto serie USB tras grabar | pulse RESET; si sigue sin aparecer, controlador Zadig para VID 0483/PID 5740 (Parte 2.5) |
| Ajustes/calibración desaparecidos tras grabar | alguien usó **Erase Chip**: es la regla del sector 7 (Parte 2.2); repita `CT`, `LC`, `ES` |
| LED amarillo apagado | sin fix GPS y sin holdover: antena, vista del cielo, cable. En holdover siempre parpadea, así que un LED apagado nunca significa «salida congelada» |
| `HDOP:TIME` no aparece nunca | survey-in sin terminar (necesita un receptor de temporización + `SV 1` + buena vista del cielo); se repite tras cada corte de alimentación. Desde el build 72 un receptor que no es de temporización no recibe ningún survey-in (`NEO-M8N: not a timing receiver`, con el nombre del receptor delante) |
| `CT` falla / rechaza K | cableado del EFC o sensibilidad de sintonía del oscilador fuera del rango 0,01–2 mHz/LSB: revise el búfer del DAC y el rango del EFC |
| `LC` falla | ejecute primero `CT`; no mueva el equipo durante esos 5 minutos |
| Tendencia fija en `NoCT` (algo 12) | ganancia automática, pero CT no se ha ejecutado nunca → `CT` |
| Tendencia fija en `ACQ` / `NoPL`, algoritmos 10–13 | `LPOL` sin fijar (el lazo imprime un aviso y se detiene): fije `LPOL -1` o `1` y después `ES LTIC` |
| El algoritmo 12 corrige constantemente en el nivel 0 | emplazamiento ruidoso: `MF 1` (la tabla guardada de Alan), véase la Parte 4.5 |
| La fase se aleja cada vez más tras `SAW 1` | no tiene un receptor de temporización / qErr no es válido: `SAW 0` |
| Las líneas del informe se congelan cuando un programa abre el CDC y no lee | corregido en la v1.06 (escrituras no bloqueantes + cola de 1 KB); si le ocurre, tiene un firmware antiguo |
| LED azul parpadeando rápido | se detectó un fallo del firmware (assert / pila / memoria dinámica): lea el mensaje en la consola serie y comuníquelo |
| `FLASH CHECK FAILED` al arrancar, LED azul parpadeando rápido | el programa de la flash ha cambiado desde que se grabó: vuelva a grabar el firmware; los ajustes se conservan (Parte 2.6) |
| El equipo se reinicia solo | revise el carril de 3V3 bajo la carga del OCXO; el banner de arranque indica la causa del reset |
| `PPS: … not counted since the last report …` antes de un informe | segundos que el contador no pudo usar (Parte 6, build 79). Un intervalo largo: faltaron pulsos — antena, receptor, la conexión del 1PPS. Intervalos de unos 1000 ms con cuentas lejos de 10 000 000: los 10 MHz a la entrada de TIM2 — el oscilador, su alimentación, la conexión a PA15 |
| Picos en las ráfagas de `LB`, muchas ráfagas rechazadas como «off the line», `every third conversion … left out` a menudo | interferencias en la pista hacia PA1: un condensador de 1 nF C0G de PA1 al pin de masa de la Black Pill, junto a los pines —mejor el propio condensador de retención del detector, llevado al pin—, y luego `LC` de nuevo (10.2) |
| `GNSS: the receiver has lost its settings - …` en la consola | el receptor se reinició solo — casi siempre una caída de su alimentación: una carga nueva en el carril que comparte, un cable largo y fino. El firmware lo vuelve a configurar (4.8), pero busque la causa; `GI` dice cuántas veces desde el arranque |
| La pantalla funciona, pero no hay salida serie | ¿está usando solo el Bluetooth? 57600 en Serial2; o alguien escribió `RP`: `RR` lo reanuda |
| Caracteres ilegibles en el terminal Bluetooth | el HC-06 sigue a sus 9600 de fábrica: póngalo a 57600 una vez con `AT+BAUD7` (1.7). Los ajustes del teléfono (velocidad, UTF-8, CR+LF) no son la causa |
| `LOOP: rail to rail with no lock …` en la consola, tendencia `RAILS` | el lazo llevó el PWM de un extremo del DAC al otro sin engancharse por el camino: está divergiendo, no capturando (el algoritmo 13 del build 64 lo hacía desde medio hercio de error; corregido en el 65). `LA 11` captura desde muy lejos; si lo hace el propio algoritmo 11, `CT` (K) o `LPOL` están mal. Sin el detector (sin `GPSDO_LTIC`), la línea termina en cambio con «Check CT.». El aviso desaparece al engancharse, al cambiar de algoritmo, cuando otra cosa que no es el lazo fija el código (`SP`, `CT`, `LC`) o tras 30 minutos sin llegar a ninguno de los extremos |
| `…: not in test mode - it writes to the flash (TEST OFF first)` | está activo el modo de prueba (4.10) y el comando escribiría la flash. Primero `TEST OFF`, que además devuelve el código con el que empezó la prueba. Un reinicio también termina el modo de prueba |
| `…: not in test mode - a calibration moves the DAC itself (TEST OFF first)` | está activo el modo de prueba (4.10) y una calibración le quitaría el DAC. Primero `TEST OFF`, luego la calibración |

Si nada de esto ayuda: capture un registro completo con el tuner (Parte 8.5),
anote la cadena de versión de `V` y pregunte, con el registro adjunto. Una
semana de CSV a 1 Hz es la diferencia entre adivinar y saber.

### 10.1 Cómo informar de un problema

Casi todas las preguntas sobre este firmware se han resuelto con cuatro cosas,
y responderlas sin ellas lleva días de conjeturas en lugar de minutos de
lectura. Envíe las cuatro:

1. **El registro de arranque**: todo, desde el reset hasta `GPS init done`,
   copiado como texto y no fotografiado. Indica qué placa es, qué velocidad del
   GPS se detectó, qué sensores respondieron, qué tramas UBX se confirmaron
   y cuál fue la causa del reset.
2. **Su `gpsdo_config.h` compilado**, o al menos la lista de opciones que
   cambió. La mayoría de las sorpresas son diferencias de configuración, no
   fallos: una placa sin detector de fase, una segunda pantalla en los mismos
   pines, `SAW 1` con un receptor de navegación.
3. **Qué módulo GNSS**: un receptor de temporización u-blox auténtico, un módulo
   de navegación auténtico o un clon (véase la Parte 3.2). Los clones se
   comportan de otra manera, y saber cuál tiene elimina de entrada la mitad de
   las posibilidades.
4. **La antena y desde dónde ve el cielo.** «En interior, en el alféizar de una
   ventana» es una respuesta perfectamente válida, y a menudo toda la
   explicación.

Una comprobación antes de enviarlo: el banner debe contener una línea
`compiled <fecha> <hora>`. Si no la tiene, está usando un build anterior a la
v1.05, y lo primero que hay que probar es uno actual: varios informes resultaron
ser fallos ya corregidos. Esa línea la imprime el propio firmware, así que no
puede quedar desfasada respecto al binario, como sí puede ocurrir con un número
de versión que se recuerda.

Si la placa **se congela**, añada una observación que no cuesta nada: ¿sigue
parpadeando el LED azul de PC13? Lo conmuta la interrupción del temporizador de
2 Hz y no depende de ninguna tarea, así que, si parpadea, el MCU está vivo y lo
que se ha bloqueado es una tarea: un fallo completamente distinto del de una
placa que no funciona en absoluto.

### 10.2 Ruido en el detector: cómo lo encontró Dan Wiering en su V3 (diciembre de 2026)

Picos en las ráfagas que muestra `LB`, muchas ráfagas rechazadas como «off the
line» y una de cada tres muestras descartada a menudo (3.3) dicen lo mismo: algo
se cuela en la tensión que lee el convertidor. Dan Wiering pasó tres días
buscando por dónde entraba en su placa V3. Sus notas se resumen aquí, con su
permiso, porque lo mismo puede pasar en cualquier placa.

**Qué se veía.** Unos ocho picos por ráfaga, de 15–35 códigos, más o menos cada
doce muestras (~20 µs, ~50 kHz), sobre un fondo de 5–7 códigos; y en el 17–30 %
de los flancos, además, una de cada tres muestras desplazada, de modo que se
descartaban muestras o rectas enteras. Un código son unos 0,8 mV, más o menos
0,9 ns con su calibración.

**Qué no era.** Fue quitando una posible fuente cada vez, y ninguna eliminó los
picos. El USB del PC ponía un patrón de 31,6 kHz en los 3V3 de la Black Pill:
un aislador USB bajó el fondo, no los picos. La pantalla consume corriente a
impulsos de ~55 kHz que ponen un diente de sierra en el carril de alimentación,
y el módulo GNSS ponía un rizado de ~90 kHz en su propio carril: ambos reales,
ambos dignos de arreglar, ninguno la causa. Una alimentación aparte para el
biestable, el módulo Bluetooth y la retroiluminación tampoco cambiaron nada. En
el osciloscopio, el propio condensador de retención estaba limpio: una pequeña
muesca por muestra y nada más. Y con el detector desconectado y una pila AA
llevada a PA1 a través de 1 kΩ, con 1 nF a masa, el convertidor leía 1,7
códigos rms, sin picos ni patrón de una de cada tres: el convertidor, su
referencia y el MCU estaban bien.

**Por dónde entraba.** Por la pista entre el condensador de retención y PA1. El
detector la ataca solo a través de una resistencia en serie de unos cientos de
ohmios, y en el extremo de la Black Pill no hay más que los pocos picofaradios
del pin, así que las señales cercanas se acoplan a ella, entre ellas los 10 MHz:
tres muestras son exactamente 50 de sus ciclos, y de ahí el patrón de una de
cada tres.

**El arreglo.** Un condensador de 1 nF C0G de PA1 al pin de masa de la Black
Pill del mismo lado del módulo (pin 39), soldado junto a los pines, con la
resistencia en serie en su sitio. Funcionó igual de bien montado bajo la placa:

| | Picos de más de 12 códigos por ráfaga | Entre picos (códigos) | Todas las muestras, rms (códigos) | Una de cada tres desplazada |
|---|---|---|---|---|
| Antes | 8 (hasta 27) | 4,8 | 8,1 | 17 % |
| Pila AA en PA1, detector desconectado | 0 | 1,6 | 1,7 | 0 % |
| 1 nF en PA1 | 0 (uno en 18 ráfagas) | 1,9 | 2,2 | 0 % |

Con el condensador se usan 63 de las 64 muestras, y una ráfaga de cada 32 se
rechazó por curvarse distinto de la típica.

**Mejor aún: un solo condensador, en el pin.** Después Dan quitó el propio
condensador de retención —el mismo de 1 nF— de su sitio junto al detector y lo
soldó directamente sobre PA1 (el pin 27 del módulo), con un cable corto al pin
de masa 39. De las muchas posiciones y orientaciones que probó, es por ahora la
única que no deja nada fuera: se usan todas las muestras de la ráfaga
(`used 64/64` en `LB`), mientras que con las demás algunas seguían marcadas
`(left out)`.

**Después de montarlo.** Un condensador añadido junto al de retención, tras la
resistencia en serie, comparte con él la carga de cada pulso: la rampa es más
lenta y hay más o menos la mitad de milivoltios por nanosegundo. Llevar el
condensador de retención al pin también cambia la rampa. En ambos casos,
ejecute `LC` de nuevo. La curvatura típica de la placa también cambia, pero el
firmware la sigue por su cuenta: la mueve en cuanto la mediana de la curvatura
de las últimas quince ráfagas se aleja de ella más de 3,5 códigos (3.3), y la
aprende de nuevo en cada arranque.

**En una segunda placa.** El autor también puso un condensador de 1 nF en PA1
en su propia V3. Enganchado con el algoritmo 13, la fase `ph` del informe pasó
de 6,4 ns de desviación típica (una noche antes, build 78) a 1,4 ns (28,6 horas
después, build 79), y la lectura del detector con el diente de sierra restado,
`dph`, de 7,0 a 2,0 ns. El diente de sierra del receptor y los satélites a la
vista eran los mismos las dos veces, así que todo fue el detector. `LC` leyó la
rampa, más lenta, como 1392 ns/V en lugar de 954.

**Después, sin la resistencia en serie.** Con el condensador de retención en el
pin, la resistencia en serie queda en el camino de carga, en serie con la de 1
kΩ del detector, y lo único que hace ya es frenar la rampa. Dan la puenteó. La
pendiente de `LC` en el punto de anclaje (0,632 × Vsat, donde el lazo mantiene
el detector) bajó de 1340 a 924 ns/V, y la constante de tiempo de la rampa de
unos 1,5 a 1,03 µs, así que un código vale ahora 0,74 ns en lugar de 1,08. En
dos tandas de 21,6 horas, su ADEV salió algo más baja entre 20 y 1000 s (1,87
frente a 2,19e-12 a 1000 s), y no quedó fuera ninguna muestra de ninguna ráfaga.
La placa del autor, con el 1 nF en el pin y solo la de 1 kΩ, lee 983 ns/V (0,79
ns por código, frente a 1392 ns/V con dos condensadores). En Time Mode el ruido
de una sola lectura, de un segundo al siguiente, bajó una cuarta parte, de 1,31
a 0,98 ns, y la R medida por el filtro de Kalman de 1,51 a 1,22 ns; la deriva
más lenta, de minutos y horas, es del receptor y fue cosa del día. Así que: con
el condensador en el pin, puentee la resistencia en serie y ejecute `LC` de
nuevo; en una placa nueva, ponga en su lugar un puente de 0 Ω o un par de pads.

**Compare en Time Mode.** Mientras sigue un survey-in, `HDOP` muestra un número
en lugar de `TIME` (3.2) y el PPS deriva en escalas de decenas a cientos de
segundos; cualquier lazo oscila con él, cada uno a su propio periodo. El
receptor del autor, con la antena en el alféizar de una ventana mientras nevaba,
no pudo terminar su survey-in en las primeras 17 horas tras el cambio (su error
estimado creció de 5,2 a 9,6 m en lugar de bajar), y los algoritmos 13 y 11
oscilaron ±5–10 ns hasta que llegó el Time Mode. El ruido del detector de un
segundo al siguiente fue el mismo todo el tiempo.

**Dos cosas más que encontró.** Uno de los pines de masa de la Black Pill (el
19) no estaba conectado en la V3; soldado al plano de masa, el desfase de masa
entre el módulo y la placa bajó de 16 a 6,5 mV rms y el fondo de 6,5 a 5,0
códigos. Conecte todos los pines de masa del módulo. Y para una placa nueva, su
conclusión: el detector, lo más cerca posible de PA1, y su condensador, en el
propio pin.

---

## Apéndice A — Cómo funciona un GPSDO, en palabras llanas

Puede usar este equipo sin leer este apéndice, pero el día en que algo se
comporte de forma extraña, estos veinte párrafos le dirán *por qué*.

### A.1 El problema

Quiere una señal de 10 MHz que sea correcta **ahora** (de un segundo a otro)
y correcta **siempre** (a lo largo de meses y años). Hay dos elementos que
aportan cada uno la mitad de eso, y ninguno aporta las dos cosas:

| | Corto plazo (segundos) | Largo plazo (meses) |
|---|---|---|
| **Solo el OCXO** | excelente: uno bueno es estable hasta partes en 10¹¹ | deriva: el envejecimiento y la temperatura lo van apartando poco a poco de su frecuencia |
| **Solo el 1PPS del GPS** | ruidoso: cada pulso cae a unos ±25 ns del instante verdadero | excelente: está gobernado por relojes atómicos, indefinidamente |

El «horno» del nombre OCXO ya resuelve la mitad del problema: el cristal está
dentro de una pequeña caja calentada y mantenida a temperatura constante (de ahí
el calentamiento de 300 segundos al arrancar), porque la temperatura es el mayor
enemigo del cristal. Lo que queda es el envejecimiento: una deriva lenta que
nadie puede apagar.

El pulso del GPS es lo contrario: cada segundo por separado es solo aproximado
(el receptor cuantifica el tiempo, la señal se retrasa en la ionosfera y rebota
en los edificios), pero la *media* a lo largo de horas está anclada al tiempo
atómico, porque los satélites llevan relojes atómicos y sin ellos el GPS no
podría funcionar.

**Un GPSDO es un reparto de trabajo: el OCXO se encarga de los segundos, el GPS
de los meses, y un lazo de control entre ambos ajusta el primero, en pasos
diminutos, para mantenerlo anclado al segundo.**

### A.2 El lazo, pieza a pieza — y dónde está cada pieza en esta placa

```
 antena → receptor GPS ──1PPS + qErr──┐
                                        ▼
              ┌────────────────────────────────────────┐
 10 MHz ─────►│  detector de fase (LTIC, PA1, ~1 ns)   │
 salida OCXO ►│  «¿por cuántos nanosegundos difieren?» │
              └────────────────┬───────────────────────┘
                               ▼
                    el algoritmo (LA — Parte 4)
                  «¿qué corrección, con qué suavidad?»
                               ▼
              tensión de control (PWM + dither = DAC de 24 bits, PB9)
                               ▼
                    control electrónico de frecuencia del OCXO (EFC)
                               ▼
                     salida de 10 MHz — y de vuelta arriba
```

- **El detector de fase responde a «¿cuánto vamos retrasados?»** una vez por
  segundo, en nanosegundos. Ese único número — la *fase* — es el marcador sobre
  el que se juega todo el partido.
- **El contador (TIM2) responde a «¿vamos rápidos o lentos?»** contando la señal
  real de 10 MHz. Es grueso (pasos de 0,01 Hz), pero directo.
- **El algoritmo** analiza esos números y decide una sola cosa: cuánto ajustar
  la tensión de control y a lo largo de cuánto tiempo repartir ese ajuste.
- **El DAC**: un PWM de 65536 pasos, con dithering hasta una resolución efectiva
  de 24 bits (pasos de ~0,2 µV: el oscilador responde a cambios mucho menores
  que un paso del PWM, así que el firmware recuerda la fracción entre pasos).
- **La entrada EFC del OCXO**: entran voltios, salen hercios; todo el rango de
  sintonía mide apenas unos pocos hercios, y precisamente por eso importan los
  microvoltios.

### A.3 Fase, frecuencia y la única multiplicación que hace falta

El error de frecuencia y la deriva de la fase son el mismo hecho con dos
disfraces. Si el oscilador se desvía en una fracción, su fase se desplaza
exactamente a ese ritmo:

| Error de frecuencia a 10 MHz | La fase se desplaza |
|---|---|
| 1 Hz | 100 ns por segundo |
| 0,01 Hz | 1 ns por segundo |
| 0,001 Hz (1 mHz) | 1 ns cada 10 segundos |

Dos consecuencias que conviene grabarse:

1. **Si la fase deja de moverse, las frecuencias son iguales**, sea cual sea el
   valor de la fase. El verdadero objetivo del lazo es una fase *quieta*,
   aparcada cerca de cero.
2. Los errores que merece la pena perseguir son absurdamente pequeños. Un
   milihercio a 10 MHz es una parte en 10¹⁰, y el lazo resuelve habitualmente
   diez veces mejor. Por eso cada cable, cada microvoltio y cada grado importan
   más aquí que en cualquier otro circuito que haya construido.

### A.4 Por qué las correcciones deben ser suaves (el núcleo de todo el asunto)

Suponga que el pulso del GPS llega 20 ns tarde porque la señal rebotó en un
edificio. El «error» de fase que mide es de 20 ns, pero no es real: el oscilador
no se ha movido. Si el lazo lo corrige de inmediato tal cual, **copia el ruido
del GPS en el oscilador**, y la salida acaba siendo *peor* que la del OCXO
funcionando libremente. Ese único error es lo que separa un GPSDO de un
oscilador zarandeado por el GPS.

La defensa es promediar: el ruido aleatorio se reduce en √N. Promediando 100
segundos → ruido ÷10; promediando 1000 s → ÷31. Así que el lazo espera hasta que
las cifras promediadas del GPS son más tranquilas que la propia deriva del
oscilador, y solo entonces actúa, con una corrección del tamaño de lo que la
media larga ha demostrado realmente, repartida a lo largo de un tiempo
comparable. Por eso:

- el algoritmo 11 tiene `LTC` (una constante de tiempo: «cuán paciente es este
  lazo»),
- el algoritmo 12 deja que **el tamaño del error elija su propio tiempo de
  promediado** (un error grande se demuestra en segundos y se corrige en
  segundos; uno diminuto se demuestra a lo largo de una hora y se corrige a lo
  largo de una hora),
- toda corrección de este firmware se reparte con dithering en pasos menores que
  1 LSB, en lugar de aplicarse de golpe.

Algo gratis: **la corrección del diente de sierra (`SAW 1`)**. El receptor
*sabe* cuánto ha cuantificado cada pulso (el valor `qErr`) y lo confiesa cada
segundo. Restar esa confesión convierte ±25 ns de error ficticio en unos pocos
ns antes incluso de empezar a promediar.

### A.5 Holdover

Cuando desaparece el GPS (antena cortada, receptor averiado), el lazo no tiene
nada fiable con lo que guiarse. Lo correcto es **congelar** la última tensión de
control buena y dejar que el OCXO funcione con su propia estabilidad: eso es el
holdover, o modo de retención (`MH`, manual, o automático cuando se pierde el
fix o falta el 1PPS durante 10 s; el LED amarillo parpadea, la pantalla se pone
en naranja y `[HOLDOVER]` sustituye a la tendencia en el informe). El oscilador
deriva entonces con el envejecimiento y la temperatura — despacio, pero sin
remedio — hasta que vuelve el GPS. Desde el build 68 se comprueba el pulso
además del fix, porque un receptor de temporización en Time Mode informa de su
posición fija como válida sin ninguna señal; y el holdover automático solo
termina cuando el fix vuelve con 10 s de pulsos ininterrumpidos, así que una
antena que va y viene no lo termina con uno o dos pulsos. Un holdover manual
sigue siendo manual a través de esa pérdida (build 68): la pérdida se informa
(`GPS fix lost — manual holdover kept`, o `GPS 1PPS lost — …`), y es usted quien
termina el holdover con `MD`, no el GPS.

Congelar no es la única opción: el algoritmo 9 lleva tiempo guiando su holdover
a partir de un coeficiente térmico aprendido, y desde el build 72 los algoritmos
10–13 también pueden guiar uno. Un equipo comercial aprende cómo deriva su
oscilador mientras tiene GPS y sigue guiándolo con eso cuando no lo tiene; con
los algoritmos 10–13, este firmware hace lo mismo: por defecto (`HM 1`), una vez
que su modelo (envejecimiento, presión atmosférica y temperatura, aprendidos en
enganche) ha demostrado en esta misma placa que lo hace mejor que una tensión
congelada (Parte 4.7). Y ahora un holdover también puede empezar porque el
propio receptor informa de una antena abierta, un perturbador intencionado o un
suplantador (`GI`, Parte 4.8).

### A.6 Cómo se juzgan los resultados: la desviación de Allan en un párrafo

Los patrones de frecuencia se comparan con la **desviación de Allan (ADEV)**:
a grandes rasgos, «cuánto difiere la media de sí misma, tomada sobre τ
segundos», representada frente a τ. La gráfica de un GPSDO baja de izquierda
a derecha: a τ = 1 s se ve el ruido propio del oscilador; a medida que τ crece,
el promediado reduce el ruido y pasa a dominar el anclaje al GPS (en el banco
del autor: ~3·10⁻⁹ a 1 s, bajando hasta ~5·10⁻¹² a 3000 s). Cuando alguien
escribe «1e-12 a tau 10 000», eso es lo que está diciendo. Una *joroba* en el
centro de la curva significa que el lazo lucha contra sí mismo — es demasiado
rápido para su propio ruido —, y es la firma clásica de un GPSDO mal ajustado.

---

## Apéndice B — PID para reacios

Nunca *necesitará* este apéndice para usar el equipo: `CT` ajusta los lazos por
usted. Es para el día en que abra la pestaña **PID algo 3-9** del tuner,
o escriba `KP`, y quiera saber qué palanca tiene en la mano y hacia dónde actúa.
No se usan más matemáticas que la multiplicación.

### B.1 El ejemplo de la ducha

Todos los lazos de control que se han construido hacen las mismas cuatro cosas:

1. **Medir** dónde está (la temperatura del agua).
2. **Comparar** con dónde quiere estar (a gusto).
3. La diferencia es el **error** (5 grados demasiado fría).
4. **Actuar** (abrir el grifo del agua caliente), esperar y repetir.

La única pregunta de toda la materia es el paso 4: *¿cuánto abrir el grifo?* El
PID — tres letras, tres respuestas — es la receta estándar.

### B.2 P — proporcional: «reacciona al ahora»

Abra el grifo en proporción al error. Mucho frío → abra mucho. Un poco de frío →
abra un poco.

- **El P solo tiene un defecto:** necesita algo de error para producir cualquier
  acción, así que se estabiliza *cerca* del objetivo, nunca en él: el último
  grado de frío no basta para mantener el grifo abierto. Ese residuo se llama
  **error estacionario** (en inglés, droop).
- **Demasiado P:** se pasa de caliente, después corrige de más hacia el frío
  y oscila entre ambos: la ducha infernal.
- **Muy poco P:** tarda una eternidad en llegar a cualquier sitio.

### B.3 I — integral: «recuerda el pasado»

Observe el error *a lo largo del tiempo*. Incluso un frío pequeño pero
persistente se va acumulando en una suma continua hasta que el lazo añade la
acción suficiente para eliminarlo. **El I es lo que acaba con el error
estacionario**: es el término de «al final, exactamente correcto».

- **Demasiado I:** el clásico yoyó lento. La suma crece durante la aproximación,
  después se descarga en forma de sobreimpulso, vuelve a crecer en sentido
  contrario, y el lazo oscila suavemente durante mucho tiempo.
- **Saturación del integrador (windup):** si el grifo ya está abierto del todo
  (la salida está en un límite), la suma sigue creciendo inútilmente y después
  tarda una eternidad en deshacerse. La solución es limitar la suma, y eso es
  exactamente `IL` (I_LIMIT).

### B.4 D — derivativo: «anticipa»

Reaccione no al error, sino a la *rapidez* con que cambia. ¿Se calienta deprisa?
Empiece a cerrar el grifo *antes* de llegar. **El D es el amortiguador**: la
suspensión que frena las oscilaciones que P e I tanto tienden a producir.

- **El vicio del D:** amplifica el ruido de medida (derivar un sensor que
  tiembla produce picos). Por eso los términos D suelen estar filtrados, ser
  pequeños o ambas cosas, y por eso una medida de fase ruidosa empeora, en lugar
  de mejorar, un ajuste con mucho D.
- En los algoritmos PLL (4/5/7), la ranura `Kd` actúa sobre la *fase* acumulada
  en lugar de sobre una derivada en bruto: la misma función de amortiguamiento,
  con otro cableado. Que la letra no le confunda; piense en ella como «el mando
  del amortiguamiento».

### B.5 Las tres letras en una tabla

| Mando | Reacciona a | Corrige | Demasiado → | Demasiado poco → |
|---|---|---|---|---|
| **P** | el error en este momento | la lentitud | sobreimpulso, oscilación rápida | tarda una eternidad |
| **I** | el error acumulado en el tiempo | el error permanente (droop) | yoyó lento, saturación del integrador | se estabiliza cerca del objetivo, nunca en él |
| **D** | la rapidez con que cambia el error | el sobreimpulso (amortiguamiento) | nerviosismo persiguiendo el ruido | sobreimpulso con oscilaciones |

### B.6 Dónde están los mandos en este firmware

| Lo que gira | Dónde | Qué letra es en realidad |
|---|---|---|
| `KP n val` / `KI` / `KD` / `IL n val` | algoritmos 3–9 (pestaña **PID algo 3-9** del tuner) | literalmente P, I, D y el límite del integrador |
| `AQP…AQL`, `DPP…DPL`, `LKP…LKL` | las tres etapas del algoritmo 10 (pestaña **LTIC**) | un juego completo de PID por etapa: el lazo se reajusta solo a medida que se estabiliza |
| `LG` / `LD` / `LTC` | algoritmo 11 (pestaña **LTIC-Lars**) | ganancia (con cuánta fuerza), amortiguamiento (cómo se estabiliza), constante de tiempo (con cuánta paciencia): los mismos tres mandos con la ropa de Lars |
| `MG` y los límites | algoritmo 12 (pestaña **Multi-level**) | ningún PID: véase abajo |

El algoritmo 12 merece un párrafo honesto: **no tiene P, ni I, ni D**. En lugar
de ganancias fijas, se pregunta cada vez «¿qué tamaño tiene el error y durante
cuánto tiempo he promediado para demostrarlo?» y ajusta la corrección en
consecuencia: los errores grandes reciben un tratamiento rápido y firme; los
pequeños, uno lento y suave. Es la misma física con el ajuste incorporado, y por
eso sus únicos mandos manuales son la ganancia (`MG`, que `CT` mide por usted)
y los límites que deciden qué cuenta como «grande».

### B.7 Por qué existe `CT`: el problema de la regla de medir

Los números del PID se expresan en «pasos de PWM por hercio de error». Pero un
paso de PWM equivale a *un número de hercios distinto en cada oscilador
concreto*: 0,32 mHz en uno de los Vectron del autor, casi siete veces menos en
un montaje con un EFC de rango estrecho. Sin medir su oscilador, el mismo
`Kp = 1000` es un empujoncito suave en una placa y un empujón violento en otra.
**`CT` mide la respuesta de voltios a hercios de su oscilador y reescala todas
las ganancias en consecuencia**, de modo que el ajuste de serie signifique lo
mismo físicamente en cada equipo. Por eso también el orden de calibración del
manual es ley: primero `CT`, después `LC`, y el ajuste (si alguna vez hace
falta), al final.

### B.8 Diez reglas prácticas

1. Ejecute `CT` y `LC` antes de tocar ninguna ganancia. En la mayoría de los
   casos, el ajuste termina ahí.
2. Cambie **un** mando cada vez.
3. Reduzca a la mitad o duplique, nunca ×10. El ajuste de un lazo responde
   a proporciones, no a sumas.
4. Dé una hora a cada cambio. Estos lazos promedian a lo largo de minutos;
   juzgar un cambio tras treinta segundos es como leer un libro por una sola
   letra.
5. Ante la duda, vaya **más despacio** (`LTC` mayor, ganancias menores). Lo
   lento es simplemente poco emocionante; lo rápido es inestable.
6. Oscilación → reduzca primero P y después I.
7. Un error que nunca acaba de cerrarse → más I, o, lo más probable, se saltó
   `CT`.
8. Salida que persigue visiblemente el ruido del GPS → lazo más lento, `SAW 1`,
   mejor vista del cielo para la antena. No más amortiguamiento.
9. `ES` después de cada sesión; `ER` deshace una tarde de experimentos fallidos.
10. Si el lazo le hace frente durante un día entero, sospeche del hardware antes
    que del ajuste: la vista del cielo de la antena, la temperatura (radiadores,
    puertas, sol), el cableado del EFC. Los lazos de este firmware son difíciles
    de romper y fáciles de culpar.

---

## Apéndice C — Glosario

Términos que aparecen en todo este manual, en la telemetría y en el registro de
cambios, en el sentido en que los usa este proyecto. El glosario lo propuso Alan
Cashin, que señaló que la mitad de ellos se usan con otro sentido en otros
sitios.

| Término | Qué significa aquí |
|---|---|
| **ADEV** | Desviación de Allan: la medida estándar de la estabilidad de un oscilador, es decir, cuánto cambia la frecuencia relativa entre ventanas de promediado adyacentes de duración τ. Léala como «a 100 s, este reloj es bueno hasta 1e-11». |
| **ACQ / DPLL / LOCK** | Las tres etapas del algoritmo 10. ACQ acerca la frecuencia usando el contador; DPLL ajusta rápidamente fase y frecuencia; LOCK actualiza despacio y con un ancho de banda estrecho para acercarse al error mínimo. |
| **BBR** | RAM respaldada por batería en un módulo GNSS: donde una configuración guardada del receptor sobrevive a un corte de alimentación, si hay una pila de respaldo. |
| **DAC** | Convertidor digital-analógico: lo que convierte un número en la tensión de control. En este montaje normalmente no es un chip: véanse PWM y dithering. |
| **código DAC / LSB** | El número que se escribe en la salida de la tensión de control, y un paso de ese número. Todas las ganancias se expresan aquí por LSB, porque es el movimiento más pequeño que puede hacer el lazo. |
| **dithering** | Variar deliberadamente los bits bajos del ciclo de trabajo del PWM de un periodo a otro para que la *media* caiga entre dos pasos del hardware. 13 bits de hardware reproducidos a lo largo de una tabla de 2048 entradas equivalen a unos 24 bits efectivos. |
| **EFC** | Control electrónico de la frecuencia (electronic frequency control): la entrada de sintonía del OCXO. Entran voltios, salen hercios. |
| **holdover** | Modo de retención, el funcionamiento sin GPS: el lazo deja de corregir y el OCXO funciona libre con su última tensión de control, salvo que lo guíe el modelo de holdover (algoritmos 10–13, desde el build 72: Parte 4.7). |
| **LTIC** | El contador de intervalos de tiempo de Lars (Lars' time-interval counter): el detector de fase de rampa en PA1 (un condensador que se carga entre el flanco del PPS y el flanco del OCXO dividido). «TIC» a secas se refiere al mismo detector. |
| **NMEA** | Las frases de texto que envía un módulo GNSS (`$GPRMC,…`): posición, hora, número de satélites; todo salvo la configuración binaria. |
| **OCXO** | Oscilador de cristal controlado por horno (oven-controlled crystal oscillator): un cristal mantenido a temperatura constante; por eso es estable y por eso necesita un calentamiento. |
| **picDIV** | Un pequeño divisor que convierte los 10 MHz en un flanco de 1 Hz para el detector de fase. Hay que *armarlo* (resincronizarlo) para que su flanco caiga cerca del PPS. |
| **PID / PI** | El regulador: **P** reacciona al error actual, **I** al error acumulado y **D** a la rapidez con que cambia. La mayoría de los lazos de este firmware son PI; véase el Apéndice B. |
| **PPS** | La salida de un pulso por segundo del receptor GNSS: la referencia de tiempo con la que se mide todo. |
| **PWM** | Modulación por ancho de pulso: una onda cuadrada cuyo ciclo de trabajo, tras un filtro RC, se convierte en la tensión de control. Barata y, con dithering, mejor que la mayoría de los DAC integrados. |
| **qErr / diente de sierra** | La propia estimación del receptor, en picosegundos, de cuánto se apartó su flanco del PPS del instante verdadero. Los receptores de temporización la informan (`UBX-TIM-TP`); corregirla elimina un error con forma de diente de sierra. |
| **survey-in** | Un receptor de temporización que mide su propia posición durante mucho tiempo para poder después mantenerla fija y dedicar todo su cálculo al *tiempo*. |
| **Time Mode** | El estado en el que entra un receptor de temporización tras el survey-in: posición fija, funcionamiento optimizado para la temporización. La pantalla muestra `HDOP:TIME`. |
| **trend** | La palabra de cuatro caracteres de la telemetría y la pantalla que indica lo que está haciendo el lazo en ese momento: `ACQ`, `DPLL`, `LOCK`, `CORR`, `ZC`, `NOPH`, … |
| **Vctl / Vphase** | Vctl es la tensión de control que va *hacia* el oscilador; Vphase es la tensión del detector que *vuelve* de la medida de fase. Dos pines distintos, fáciles de confundir. |
| **ZC** | Cancelación en el paso por cero (zero-crossing, algoritmo 12): retirar un desplazamiento deliberado justo en el instante en que la fase cruza el cero, con lo que la frecuencia y la fase quedan correctas a la vez. |

## Apéndice D — El filtro de Kalman en palabras llanas

La Parte 4.6 describe el algoritmo 13 a través de sus mandos; este apéndice lo
describe desde la intuición. Sin fórmulas: unas pocas imágenes y nada más.

### D.1 Tres creencias, y un lápiz para cada una

El filtro mantiene tres creencias: **cuánto está desplazada la fase del
oscilador** (en nanosegundos), **con qué rapidez crece ese desplazamiento** (en
picosegundos por segundo) y **cómo cambia esa misma deriva con la edad**
(envejecimiento). Con cada creencia lleva también **el grosor de un lápiz**: el
intervalo que sabe que no conoce. «Fase = 2 ns ± 1 ns» significa: seguro con un
margen de un nanosegundo; y a lo largo de una noche esa certeza crece
y disminuye por sí sola.

Los lápices son la mitad del filtro. Cuando llega una medida, la creencia se
mueve **hacia ella, pero solo tanto como lo permite el lápiz de la medida frente
al de la propia creencia**. Una medida segura frente a una creencia difusa: un
paso grande. Una medida difusa frente a una creencia segura: un ligero empujón.
Eso es todo el «filtro de Kalman»: una creencia con pesos, renovada cada
segundo.

### D.2 Dos testigos

- El **detector de fase** es inmediato, pero charlatán: cada segundo informa de
  la fase con ~2,5 ns de ruido, y además su cero se desplaza por sí solo
  (~2,6 ns a lo largo de ~45 s). El filtro mide ese ruido por sí mismo —
  a partir de las diferencias entre lecturas sucesivas — y lo llama R.
- El **contador TIM2** es honrado, pero tosco: da la frecuencia con una
  precisión que solo es útil al cabo de cien segundos. Eso sí, solo se calla
  cuando se calla todo, y es lo que mantiene vivo el lazo cuando el detector se
  queda ciego.

En resumen: en la escala de los segundos decide el oscilador, en la de los meses
decide el GPS, y el filtro elige las proporciones **de nuevo cada segundo**, en
lugar de una vez para siempre, como hace la constante de tiempo del algoritmo
11.

### D.3 El entendimiento y las manos: KT y KC

Desde el build 36 son dos mandos separados, y conviene entender la diferencia:

- **KT** es la paciencia del **entendimiento**: lo ampliamente que el filtro
  reparte su creencia en el tiempo y lo rápido que se le permite sacar
  conclusiones (también fija el límite de Q: el filtro no puede funcionar más
  rápido que su horizonte).
- **KC** es la velocidad de las **manos**: si el filtro ya *sabe* que la fase
  está 5 ns demasiado lejos, ¿en cuánto tiempo se corrige? Por defecto KT/3
  (KT/6 en los builds 61–67), pero solo **tras la primera estabilización**: en
  un arranque en frío, el lazo entra en la banda al ritmo suave de KT (KT como
  máximo 100 s desde el build 67), y las manos rápidas se activan solas cuando
  hay algo rápido que corregir. Unas manos más rápidas significan un error de
  fase *registrado* menor (ADEV ~23 % mejor a tau intermedios), pero más
  dithering del DAC: un presupuesto, no un regalo.
- **KF** son las manos **con prisa**: cuando algo ha sacado la fase bastante de
  su sitio — una caída de la alimentación, un salto del cristal —, la corrigen
  con un horizonte de 16 s hasta que la fase lleva dos minutos en su sitio,
  y después vuelven a KC (build 69). En un funcionamiento tranquilo nunca llegan
  a actuar.

### D.4 Un escepticismo sano, o lo que hace el filtro cuando las cosas van mal

- **La compuerta de 4σ.** Una lectura demasiado alejada de las propias
  predicciones del filtro se rechaza; en los sucesos del GPS, los rechazos
  sueltos o de dos en dos son normales (la noche del build 42: 320 rechazos en
  20 horas, la racha más larga de dos). Diez seguidos y la compuerta cede: lo
  que está mal es el estado, no los datos.
- **La prueba de confianza.** Fase y frecuencia son el mismo espectáculo visto
  desde dos lados: si el contador dice que hay un error de frecuencia, la fase
  *tiene* que moverse. Un detector que no se mueve cuando debería miente. La
  prueba ignora las oscilaciones menores que la propia resolución del contador
  (para no condenar a un detector sano por el ruido de la propia referencia)
  y se pregunta qué está haciendo la frecuencia *ahora*: la media del contador
  va con hasta cien segundos de retraso, así que el lazo le vuelve a sumar las
  correcciones que ha hecho desde entonces (build 65; antes, una captura podía
  condenar a un detector sano por el movimiento de cincuenta segundos antes). Un
  detector condenado recupera la palabra al cabo de media hora, o en el
  siguiente armado si su lectura salta con el divisor, cosa que uno congelado no
  puede hacer.
- **Silencio tras un armado.** Armar el divisor lo detiene durante un segundo,
  mientras se sigue muestreando la rampa, que lee la saturación superior
  (~1400 ns: parece una fase, pero no lo es). Durante cuatro segundos tras un
  armado, el filtro simplemente no oye la palabra «fase». Cuatro segundos de
  `NOPH` justo después de `ARM` en un registro son una señal de salud, no un
  fallo.
- **Sin lectura no hay fase.** Tras un reinicio o un armado, y tras diez
  segundos sin lectura, el filtro no mantiene ninguna fase propia: regula solo
  con la frecuencia hasta que el detector vuelve a leer dentro de la banda.
  Hasta el build 65 llevaba una fase construida a partir de su propia estimación
  de frecuencia y regulaba para anularla; el 07.10, arrancando con 0,48 Hz de
  error y el detector saturado, eso llevó el oscilador 0,8 Hz en sentido
  contrario. Sin fase, una lectura del contador rechazada diez veces seguidas se
  acepta en lugar de recortarse: sin nada más en que basarse, es más probable
  que tenga razón una lectura que discrepa una y otra vez que el filtro.
- **Por debajo de la ventana.** La ventana del detector es de ±0,55 del rango
  medido por `LC` alrededor de su cero, y la pantalla se ciñe a ella. El
  algoritmo 13 también lee por debajo de ella, hasta 0,9 del rango (nunca por
  debajo de 0,15 V): ahí la rampa RC es más pronunciada y sigue siendo unívoca,
  y ahí es donde cae el divisor tras un armado. Esa lectura se considera quince
  veces más ruidosa que una en el cero (build 66; antes, si el divisor caía por
  debajo de la ventana no había ninguna lectura, y un rearmado cae donde cayó el
  anterior).
- **Los bordes cuentan menos.** Más allá de un cuarto de la banda desde el cero,
  una lectura se considera tanto más ruidosa cuanto más lejos está, hasta diez
  veces en el borde de la banda (build 66): ahí el detector es más ruidoso y su
  lectura lineal es menos fiel, y una vez, justo después de una caída del
  divisor, dos lecturas separadas 19 ns pasaron por una pendiente de 17 ns/s. Un
  lazo enganchado nunca lo nota: empieza fuera de la banda que fija `LAT`.
- **Una lectura repetida.** Cuando el firmware no puede leer una ráfaga en su
  flanco, vuelve a publicar la última lectura, y la tendencia indica `KEPT`: el
  filtro no toma de ella ninguna fase, pero el segundo tampoco es un hueco. Un
  segundo de cada mil en enganche; durante una captura es normal que lo sea uno
  de cada tres.
- **Silencio del TIM2 tras un reinicio.** Durante los primeros cien segundos, la
  media de cien segundos del contador todavía contiene el calentamiento del
  oscilador; el filtro espera a una medida limpia en lugar de creerse la
  historia.

### D.5 Qué aspecto tiene una buena noche

Tendencia `KAL` durante el ~99 % del tiempo. `REJ` sueltos en los sucesos del
GPS. `NOPH` solo los cuatro segundos posteriores a un `ARM`, `KEPT`
aproximadamente un segundo de cada mil. R se mantiene en ~1,3 ns en la placa del
autor (la noche del build 64; noches anteriores en el banco mostraban ~2,9),
`sig` ~1 ns. `[at ceiling]` junto a Q: en este banco, los microsucesos del GPS
empujan la adaptación toda la noche, así que Q pasa la noche en el límite; es
una propiedad del cielo, no un fallo. `KL` después de la noche añade la relación
de adaptación y los mínimos y máximos de Q (`lo..hi`), en los que se ve si Q
llegó a separarse del límite.

### D.6 Cuándo no tocar nada

Los valores por defecto de KR/KQ/KT/KC **se miden en la propia placa**: R
a partir de su detector, Q a partir de su oscilador, y el resto a partir de los
horizontes. Fijarlos a mano (`KR` en el nivel del ruido blanco, `KQ` en su valor
inicial) sirve para experimentos comparativos, no para el trabajo diario: cada
valor fijado le dice al filtro que usted sabe más que la placa, y la placa
normalmente no miente. Si quiere ver *si* el filtro tiene razón, el mejor hábito
sigue siendo: `KL`, `SW`, un registro de una hora, y el Apéndice A, para saber
qué observar.

## Apéndice E — Chuleta: comandos, mensajes, LED

Todo en un solo sitio, para el banco de trabajo. Cada línea es breve; la
explicación completa está en la parte a la que remite, y la Parte 7 describe
todos los comandos por extenso.

### E.1 Comandos

Puerto serie a 115200 baudios, sin distinguir mayúsculas de minúsculas, cada
línea terminada con Intro; una línea se corta a los 63 caracteres. Un argumento
entre `[ ]` puede omitirse: un ajuste escrito sin argumento muestra su valor
actual (salvo `SP`, véase su línea). **Se guarda** indica qué conserva un cambio
tras un reinicio: **auto** = se guarda solo; **ES …** = lo conserva ese guardado
(`ES` solo lo guarda todo); **no** = nunca se guarda, un reinicio lo pierde;
**—** = una acción o un informe. El modo de prueba (4.10) rechaza todo comando
que escribiría en la flash, y las calibraciones.

**General**

| Comando | Qué hace | Se guarda |
|---|---|---|
| `V` | versión, autores, CRC-32 de la imagen en ejecución | — |
| `H` / `?` | la lista de comandos · `H TZ` la página de zonas horarias | — |
| `SW` | pilas, heap, tiempo en marcha, ppm del MCU, carga de CPU por tarea | — |
| `TL 0\|1` | carga de CPU por tarea en la línea de telemetría | no |
| `RB` | reinicio en caliente — los cambios sin guardar se pierden | — |
| `CR YES` | reinicio en frío: borra los ajustes y lo aprendido | — |
| `RUN` | solo mientras una comprobación de la flash fallida retiene la placa: la arranca de todos modos (2.6) | — |

**Informe y modo**

| Comando | Qué hace | Se guarda |
|---|---|---|
| `RH` / `RD` | informe legible (lo necesita el tuner) / separado por tabuladores | no |
| `RP` / `RR` | pausar / reanudar el informe | no |
| `F` | vacía los promedios de frecuencia | — |
| `CS` | estadística de correcciones sobre 100 … 100k correcciones | — |
| `T [0\|1\|baud]` | túnel GPS por USB para u-center: 1 o 4800..921600 baudios lo abre, 0 lo cierra | — |
| `MH` / `MD` | holdover manual / disciplinado de nuevo | no |
| `TEST [ON\|OFF]` | modo de prueba: lazo apagado, DAC a mano, sin escrituras en la flash (4.10) | no |

**Salida (el DAC)**

| Comando | Qué hace | Se guarda |
|---|---|---|
| `SP [n]` | fija el código del DAC 1..65535; `SP` solo pone el valor por defecto 32767 | ES ALGO |
| `up1` `up10` / `dp1` `dp10` | código +1, +10 / −1, −10 (no durante una calibración) | ES ALGO |
| `DAC [PWM\|DITH\|EXT]` | informe con la comprobación de Vctl, o elegir la ruta de salida | ES ALGO |
| `DV [v]` | voltios a código máximo, 2,50..5,50 (3.30 PWM, 4.096 AD5680) | auto |
| `AV [x]` | relación del divisor antes del pin del ADC, 1,00..10,00 | auto |
| `VS [VCC\|VREF]` | qué alimenta el divisor de PA0 | auto |
| `SPAN [CLR FULL\|REDUCED]` | puente de rango (PB14): K y nulo por posición; `CLR` olvida una | auto |
| `BL [%]` | retroiluminación del TFT 30..100 % (compilaciones con TFT) | auto |

**Calibración**

| Comando | Qué hace | Se guarda |
|---|---|---|
| `C` | centrado antiguo del código en 2 puntos, ~2 min | — |
| `CT` | mide K y ajusta todos los lazos, ~3 min (+8 con una K pequeña) — primero | auto |
| `LC` | calibra el detector de fase, ~5 min — en segundo lugar | auto con PASS |
| `AP` | arma el picDIV a mano (los algoritmos 10–13 lo hacen solos) | — |
| `ACG g [cap]` | fuerza del centrado ACQ: 50..20000 LSB/V, paso máximo 5..1000 LSB | ES LTIC |

**Algoritmo, PID clásico, aprendizaje**

| Comando | Qué hace | Se guarda |
|---|---|---|
| `LA [n]` | el algoritmo del lazo, 0..13 (12 y 13 necesitan el detector LTIC) | ES ALGO |
| `LP [n]` | lista los parámetros PID del algoritmo n, 0..9 (sin argumento: el actual) | — |
| `KP` `KI` `KD n val` | ganancias de los algoritmos 3..7 | ES PID |
| `IL n val` | límite del integrador de los algoritmos 3..9 | ES PID |
| `BC [v]` / `BS [v]` | algoritmo 8: punto de cruce / escala de la mezcla, 0,0001..1,0 Hz | ES PID |
| `NS [n]` | algoritmo 9: paso máximo, 1..10000 LSB | ES PID |
| `LRN 0\|1\|R` | autoaprendizaje de los algoritmos 3–10: apagado / encendido / vuelta a la teoría | ES FLAGS · `R` auto |
| `SAW 0\|1` | corrección del diente de sierra (qErr) | ES FLAGS |
| `WU 0\|1` | calentamiento del OCXO al arrancar | auto |
| `SPL 0\|1` | animación de arranque | auto |

**LTIC (algoritmo 10; 4.3)**

| Comando | Qué hace | Se guarda |
|---|---|---|
| `LL` | lista los parámetros y el estado del LTIC | — |
| `LNV` `LZO` `LRN [v]` | detector: ns por voltio, desplazamiento del cero en V, rango en ns (desde 2) — los mide `LC` | ES LTIC |
| `LAT` `LDT` `LIV [v]` | umbral ACQ (ns), umbral DPLL→LOCK, intervalo de LOCK 1..600 s | ES LTIC |
| `AQP` `AQI` `AQD` `AQL` | etapa ACQ: Kp, Ki, Kd, límite I (Ki y Kd se guardan pero no se usan) | ES LTIC |
| `DPP` `DPI` `DPD` `DPL` | etapa DPLL: Kp, Ki, Kd, límite I | ES LTIC |
| `LKP` `LKI` `LKD` `LKL` | etapa LOCK: Kp, Ki, Kd, límite I | ES LTIC |
| `LPOL [-1\|0\|1]` | polaridad DAC→fase; 0 = sin fijar, el lazo espera | ES LTIC |
| `LCV [V]` | objetivo del centrado ACQ, 0..3,3 V (0 = mitad del rango) | ES LTIC |
| `FA` `FAD` `FAL n` | ventana de amortiguación de 10, 100 o 1000 s: ambas etapas / DPLL / LOCK | ES LTIC |
| `LRM [0\|1]` | cómo se lee una ráfaga del detector: 1 = una recta en el flanco, 0 = mediana | no |
| `LB` | contadores del detector desde el arranque, y la última ráfaga | — |

**LTIC-Lars (algoritmo 11; 4.4)**

| Comando | Qué hace | Se guarda |
|---|---|---|
| `LG [v]` | ganancia, 0..10000 (0 = de `CT`) | ES LTIC |
| `LD [v]` | amortiguación, 0..1000 | ES LTIC |
| `LTC [s]` | constante de tiempo, 1..600 s | ES LTIC |
| `LFD [n]` | divisor del prefiltro, 1..100 | ES LTIC |
| `LTO [V]` | objetivo de fase, 0..3,300 V | ES LTIC |
| `LPL [ns]` | ventana de enganche, 1..10000 ns | ES LTIC |
| `LPF [n]` | factor de enganche: la ventana dura LPF × LTC, 1..100 | ES LTIC |
| `LTK [v]` | compensación de temperatura, ±32000 (0 = apagada) | ES LTIC |
| `LTR [V]` | referencia de temperatura, 0..3,300 V | ES LTIC |

**Acumulador multinivel (algoritmo 12; 4.5)**

| Comando | Qué hace | Se guarda |
|---|---|---|
| `ML` | lista los parámetros del algoritmo 12 | — |
| `MG [v]` | ganancia, 0..10000 LSB/ns (0 = de `CT`) | ES ALGO |
| `MR [n]` | el nivel en que se fuerza una corrección, 0..10 | ES ALGO |
| `MM [0\|1]` | correcciones: 1 = suaves, en rampa; 0 = las originales | ES ALGO |
| `MLP <n> [ns]` | límite de fase guardado del nivel n (0..10), el que usa `MF 1` | ES ALGO |
| `MF [0-3]` | de dónde salen los límites: fórmula, guardados, fórmula con sigma, medidos | ES ALGO |
| `MFT [s]` | para `MF 3`: tiempo objetivo entre correcciones, 0 (= 3600) o 2048..65535 s | ES ALGO |

**Kalman (algoritmo 13; 4.6)**

| Comando | Qué hace | Se guarda |
|---|---|---|
| `KL` | lista el estado del filtro y lo que ha medido | — |
| `KR [ns]` | ruido de medida, 0..1000 ns (0 = se mide) | auto |
| `KQ [v]` | ruido de proceso, 0..1 (0 = se adapta) | auto |
| `KT [s]` | horizonte del estimador, 10..10000 s | auto |
| `KC [s]` | horizonte del controlador, 10..10000 s (0 = KT/3) | auto |
| `KF [s]` | horizonte mientras dura una perturbación, 10..250 s (0 = apagado) | auto |

**Modelo de holdover y receptor (4.7, 4.8)**

| Comando | Qué hace | Se guarda |
|---|---|---|
| `HM` | el informe del modelo de holdover | — |
| `HM 0\|1\|2` | guiado apagado / automático / encendido | auto |
| `HM X BMP\|AHT\|INA\|LM75\|OFF` | la segunda entrada (X, P, A, TAU y MEM reinician el aprendizaje) | auto |
| `HM P 0\|1` / `HM A 0\|1` | el término de presión / de envejecimiento | auto |
| `HM TAU <min>` / `HM MEM <h>` | retardo de las entradas 10..720 min / memoria 12..240 h | auto |
| `HM RESET` | reinicia el aprendizaje | — |
| `GI [0\|ANT JAM SPOOF\|ALL]` | informe de integridad; los fallos que inician un holdover | auto |
| `GE [deg\|OFF]` | máscara de elevación, 0..60° | auto |
| `GC [dBHz\|OFF]` | umbral de C/N0 por satélite, 1..50 dBHz | auto |
| `CD [ns [user]\|OFF]` | retardo del cable de antena ±20000 ns, retardo de usuario ±1000000 ns | auto |
| `GNSS [list\|OFF]` | constelaciones: GPS GAL GLO BDS QZSS SBAS (GPS siempre queda) | auto |
| `GSIG [L1\|L1L2\|L1L5\|list\|OFF]` | las señales de un F9; la L1 de cada sistema siempre queda (build 75) | auto |
| `GR [HOT\|WARM\|COLD]` | reinicia el receptor y lo configura de nuevo (HOT si no se indica) | — |
| `SV 0\|1` | survey-in en un receptor de tiempo (compilaciones con receptor de tiempo) | auto |
| `SVT [s\|DEF]` / `SVA [m\|DEF]` | survey-in: tiempo mínimo 10..86400 s / exactitud 0,01..100 m (compilaciones con receptor de tiempo) | auto |

**Hora y sensores**

| Comando | Qué hace | Se guarda |
|---|---|---|
| `TZ [zone\|rule]` | zona horaria con horario de verano, p. ej. `TZ Adelaide` (`H TZ`) | auto |
| `TO <h[:mm]\|A>` | desfase fijo respecto a UTC, o `A` = a partir de la posición (regla de la UE) | auto |
| `LT 0\|1` | mostrar hora UTC / local | auto |
| `PO <Pa>` | desplazamiento de presión, −5000..5000 Pa | auto |
| `AO <m>` | desplazamiento de altitud, −3000..3000 m | auto |

**Guardado y flash ring (Parte 9)**

| Comando | Qué hace | Se guarda |
|---|---|---|
| `ES [grp]` | guarda todo, o un grupo: TZ PID LTIC FLAGS ALGO PO HM GNSS | — |
| `ER` | recupera los ajustes guardados (deshace los cambios sin guardar) | — |
| `EE` | borra los ajustes — valores por defecto en el próximo arranque | — |
| `EB` | imprime el registro guardado, como copia de seguridad | — |
| `EL <off> <hex>` … `EL END <len> <crc32>` | restaura un registro impreso por `EB` | — |
| `EW` | desgaste de la flash | — |
| `FR` | estado del flash ring | — |

### E.2 Lo que la placa dice por su cuenta

Estas líneas llegan sin ningún comando. `…` representa lo que varía; un `·`
separa líneas de un mismo tipo. Son las palabras del propio firmware, en inglés
en todos los idiomas de este manual. La Parte 3.1 recorre un arranque completo.

**Arranque**

| Mensaje | Significado · qué hacer |
|---|---|
| `Reset cause: …` | por qué se reinició el chip: `POWER-ON/BROWN-OUT` alimentación, `PIN/NRST` el botón o un programador, `SOFTWARE` `RB` o una carga del firmware, `…-WDG` un watchdog (aquí no corre ninguno: un fallo) |
| `-> supply dipped: check the 3V3 rail under load` | sigue a un reset de encendido: normal al conectar la alimentación; si la placa no se apagó, la tensión de 3V3 cayó — corrija la alimentación |
| `WARNING: built without float printf - …` | compilado sin Tools → C Runtime Library → **Newlib Nano + Float Printf/Scanf** (1.6): `LB`, `CS`, `KR`/`KQ` y el informe del filtro de Kalman imprimen huecos. Ajústelo, compile y grabe de nuevo (build 79) |
| `Flash check: OK - image CRC32 …, as recorded after the upload` | el programa es el que se cargó |
| `Flash check: first boot after an upload - CRC32 … recorded` | normal, una vez después de cada carga |
| `Flash check: not done - …` | la comprobación no pudo hacerse (sigue el motivo); la placa arranca como siempre |
| `FLASH CHECK FAILED - THE FIRMWARE HAS STOPPED` | el programa ha cambiado desde la carga; se repite cada 15 s, con el LED azul parpadeando. Cárguelo de nuevo (los ajustes se conservan), o escriba `RUN` para arrancarlo bajo su propio riesgo (2.6) |
| `Flash check: RUN - starting a firmware that failed its flash check` | se escribió `RUN` |
| `image CRC32 … (… bytes of flash)` · `image CRC32 unavailable (linker symbols absent)` | en el encabezado: el CRC de la imagen en ejecución (1.8) · esta compilación no lo tiene |
| `Flash ring: sector 7 ready` · `Flash ring: sector 7 blank/formatted (defaults)` | el almacén de ajustes está · nuevo o borrado (normal en la primera grabación) |
| `Settings: recalled from flash ring` · `Settings: none stored (compile-time defaults)` | sus ajustes aplicados · aún no se ha guardado nada (Parte 3) |
| `Kalman: KR/KQ/KT recalled from flash ring` | aplicados los ajustes del algoritmo 13 |
| `Live store: LRN + LC applied from flash ring` | aplicados lo aprendido y el último punto de trabajo |
| `Initial PWM=… algo=… time_offset_min=…` | el código, el algoritmo y el desfase horario con que arranca la placa |
| `HW: control-voltage output failed to start` | no arrancó el AD5680 o el motor de dither — revise las opciones de salida en `gpsdo_config.h` y el cableado |
| `Hardware configured, creating RTOS objects...` · `Timers started` · `Starting FreeRTOS scheduler` | puesta en marcha interna; siempre aparecen las tres |
| `HW: … OK (I2C 0x…)` · `HW: … not found` | un sensor o pantalla encontrado, o no; el que falta se omite y el resto funciona |
| `HW: … enabled (…)` | una pieza que no puede responder (TM1637, TFT) o la entrada LTIC: compilada, sin comprobar |
| `HW: OLED 128x64 … init failed (I2C mutex timeout)` · `HW: LCD 20x4 … not found (check I2C addr / wiring)` | la pantalla no arrancó — revise su cableado y su dirección |
| `TFT: init start (…)` | puesta en marcha del TFT; si no sigue nada, el cableado o `User_Setup.h` (1.4) |
| `TFT: … sprite (…) created` · `TFT: … sprite FAILED — direct-draw fallback` | los búferes del TFT · sin RAM: redibujado más lento, inofensivo |

**Receptor y survey-in (4.8)**

| Mensaje | Significado · qué hacer |
|---|---|
| `GPS init: probing baud rate...` · `GPS: NMEA traffic at …` · `GPS: UBX traffic at …` · `GPS detected at …` · `No GPS response at …` | buscando la velocidad del receptor |
| `GPS baud detect failed, defaulting to 9600` · `GPS: no response to baud probe, defaulting to 9600` | ningún receptor respondió — revise primero su cableado y su alimentación |
| `GPS: disabling noisy NMEA at … baud` · `GPS: …/4 NMEA sentences disabled` · `GPS: sending UBX config at … baud` · `GPS init done` | se configura el receptor |
| `GPS: attempting upgrade to 38400 baud...` · `GPS: now at 38400 baud` · `GPS: retrying UBX config at 38400` · `GPS: baud switch failed, reverting` | pasando el receptor a 38400 baudios |
| `GPS: running at … baud (no UBX config)` · `GPS: clone/compatible module — baud probe only, no UBX config` · `GPS init done (no UBX config applied)` | sin configuración UBX: una compilación para clones (`GPSDO_FAKE_UBLOX`) o sin `GPSDO_UBX_CONFIG`, o sin respuesta al sondeo — el receptor funciona tal cual, con NMEA |
| `UBX: sending CFG-NAV5 (stationary mode)...` · `UBX: CFG-NAV5 ACK` · `UBX: CFG-NAV5 (min mask) ACK` | fijado el modelo estacionario |
| `UBX: CFG-NAV5 … — retrying with dynModel-only mask` · `UBX: minimal mask also …` · `UBX: CFG-NAV5 skipped — firmware may have locked nav config` · `UBX: GPSDO operates normally without stationary mode` · `UBX: NAK received` | el receptor rechazó un ajuste; inofensivo, conserva el suyo |
| `GPS: UBX-TIM-TP enabled (sawtooth qErr)` · `GPS: TIM-TP enable not ACKed (receiver may lack it)` | `SAW` tiene sus datos · este receptor no los da |
| `GPS: receiver …` · `GPS: no MON-VER answer - the receiver's generation is not known` | lo que el receptor dice ser, y si acepta un survey-in. Su nombre encabeza las líneas de abajo (`…:`, build 74): `LEA-M8T:`, `ZED-F9T:`, `u-blox 6:` si no nombra el modelo, `GPS:` si no ha dicho qué es; hasta el build 73, `LEA-T:` en todas |
| `…: receiver at boot: …` · `…: receiver now: …` | el estado del survey-in y el fix de un receptor de tiempo (nunca su posición) |
| `…: survey-in limits … s, … mm` | los límites de un nuevo survey-in (`SVT`, `SVA`) |
| `…: already in Time Mode … - not restarting it` | la posición medida sobrevivió al reset: sin nuevo survey-in |
| `…: in Time Mode, but SVT / SVA have changed - a new survey-in to them` · `…: Time Mode off first …` | un `GR` después de cambiar `SVT` o `SVA`: un survey-in con ellos pese al Time Mode; a un F9 se le saca antes del Time Mode (build 74) |
| `…: starting survey-in (Time Mode)` · `…: survey-in command accepted` · `…: accepted CFG-…` · `…: monitoring via TIM-SVIN` | empieza un survey-in; el reloj muestra `Sur` |
| `…: svin dur=…s acc=…mm valid=… active=…` | progreso del survey-in |
| `…: survey-in complete (…) — time-only fix active` | terminado: Time Mode |
| `…: no new survey-in under way - only the last one's flags; navigation mode (GR to try again)` | un survey-in iniciado sobre uno terminado, y en un minuto el receptor no lo mostró en curso ni entró en Time Mode: navega; `GR` lo intenta de nuevo (build 75) |
| `…: survey-in safety timeout (…) — continuing anyway` | se agotó el tiempo antes de alcanzar la exactitud — casi siempre una mala vista del cielo; la placa sigue |
| `…: the receiver has stopped its survey-in without a position (at … s)` | el receptor desistió; la placa lo configura de nuevo (abajo) |
| `…: no TIM-SVIN/NAV-SVIN response — not in survey mode, stopping monitor` · `…: no start command ACKed — module may already be timing` | sin estado de survey-in: puede que el receptor ya esté en Time Mode |
| `…: not a timing receiver - no survey-in is sent to it; navigation mode` · `…: refused, and no survey status from it - not a timing receiver; navigation mode` | un receptor de navegación: sin survey-in |
| `…: survey-in DISABLED (SV 0) — staying in nav mode` | `SV 0` |
| `Entering tunnel mode...` · `GPS tunnel active on this USB port.` · `T 0, typed here after a second's pause, closes it.` · `Tunnel mode exited.` | `T`: el túnel para u-center, abierto hasta `T 0` |
| `GNSS: elevation mask … - set (…)` · `GNSS: C/N0 floor … - set (…)` · `GNSS: antenna cable delay … ns, user delay … ns - set (…)` · `GNSS: systems … - set (…)` · `GNSS: signals … - set (…)` | escrito un ajuste del receptor (`GE`, `GC`, `CD`, `GNSS`, `GSIG`; también al arrancar y tras un reinicio) |
| `GNSS: … - the receiver did not take it` | rechazado; el receptor conserva el suyo |
| `GNSS: systems … - already what the receiver runs` · `GNSS: signals … - already what the receiver runs` | no se envía nada |
| `GNSS: the receiver may restart its tracking for this; a survey-in may start again` | tras un cambio de constelaciones |
| `GNSS: the receiver restarts its tracking for this; a survey-in may start again` | tras un cambio de señales (build 75) |
| `GNSS: signals (GSIG) - only a Gen9 receiver has them: nothing sent` · `GNSS: signals (GSIG) - no answer for any of their keys: nothing sent` | `GSIG` en un receptor sin claves por señal |
| `GNSS restart: … start - holdover first` · `GNSS restart: UBX-CFG-RST sent (controlled software reset)` · `GNSS restart: done in … s` | `GR`; mientras tanto el lazo está en holdover |
| `GNSS restart: the receiver has taken no UBX command - set up again, not reset` · `… - but the receiver has taken no UBX command since` | un receptor sin UBX solo se configura de nuevo |
| `GNSS: the receiver has lost its settings - …` | se reinició por su cuenta, abandonó su survey-in o no envió NMEA durante 10 s |
| `GNSS: setting the receiver up again as at boot - the loop holds over meanwhile` · `GNSS: set up again in … s` | la placa lo configura de nuevo |
| `GNSS: it is set up again once the calibration is over` · `GNSS: it is set up again 10 min after the last time, in … min` | la configuración espera |
| `GNSS integrity: … - starts a holdover (GI)` · `GNSS integrity: … - reported only (GI to act on it)` | fallo de antena, interferencia crítica o spoofing; con `GI` inicia un holdover |
| `GNSS integrity: … - gone for a minute` | el fallo ha pasado |

**Holdover (A.5, 4.7)**

| Mensaje | Significado · qué hacer |
|---|---|
| `GPS fix lost — auto-holdover engaged` · `GPS 1PPS lost — …` · `GNSS receiver restart — …` · `GNSS integrity fault — …` | la referencia se fue; la placa entra en holdover por su cuenta |
| `PPS: … interval… not counted since the last report - TIM2 … counts in … ms (expected 10000000 +-500 in about 1000 ms)` | segundos que el contador no pudo usar, indicados antes del informe siguiente (solo `RH`, build 79): un intervalo largo = faltaron pulsos; intervalos de unos 1000 ms con cuentas lejos de lo normal = los 10 MHz a la entrada de TIM2 (Parte 6) |
| `… — manual holdover kept` | lo mismo durante `MH` |
| `GPS fix recovered — auto-holdover disengaged` · `GNSS receiver back after the restart — …` · `GNSS integrity fault gone — …` | un fix y 10 s de pulsos sin interrupción: el lazo vuelve a mandar |
| `GPS fix acquired` | el primer fix tras el arranque, o uno que vuelve durante `MH` |
| `Holdover: the model steers the DAC (…). Expected time error … at 2 h, … at 24 h (frozen DAC: …)` | el modelo de holdover guía este holdover |
| `Holdover: DAC held where the loop left it (model still learning: … h of 24)` · `Holdover: DAC held where … (model: …)` | el DAC queda congelado; el motivo va entre paréntesis |
| `expected time error of a frozen DAC on this board: … at 2 h, … at 24 h` | lo que se espera que cueste aquí un DAC congelado |
| `Holdover …: the model has moved the DAC … LSB; expected time error …` · `Holdover … (DAC held): expected time error …` | una vez por hora durante un holdover |
| `Holdover over after …: the model moved the DAC … LSB; the loop takes over from there` | el final de un holdover guiado |
| `Holdover model: steering stopped (…); the DAC stays where it is (model move … LSB)` | el guiado terminó antes: otro algoritmo, una calibración, el modo de prueba, `HM 0`, un salto en una entrada, o el DAC movido por otra cosa |
| `Holdover model: learning from scratch (…)` | el modelo empieza de nuevo: `HM RESET`, cambiaron sus entradas, ajustes recuperados, cambio de la ruta del DAC, un cambio de rango |

**El picDIV y el lazo (Parte 4)**

| Mensaje | Significado · qué hacer |
|---|---|
| `picDIV: armed (output stopped, waiting for 1PPS sync)` · `picDIV: arm released - output syncs on next 1PPS edge` | el divisor se rearma; se espera un hueco de alrededor de un segundo en su salida |
| `picDIV: no GPS fix or no 1PPS - arming deferred until both are back` | el armado espera a la referencia |
| `LTIC: running UNCALIBRATED (run LC). Using nominal V-based phase.` | ejecute `LC` |
| `LTIC: polarity unset - run 'LPOL -1' (or +1) then 'ES'. Holding.` · `LTIC ACQ: polarity unset — run 'LPOL -1' (or +1) then 'ES'. Holding.` | el lazo no guía hasta que se fije `LPOL` (`LC` la mide) |
| `LTIC: runaway (… Hz, phase railed, not converging) — freezing; check LPOL / re-centre.` | el algoritmo 10 se escapó y se congeló — casi siempre por un `LPOL` equivocado: revíselo, y lleve el código de vuelta al centro (`CT` lo encuentra) |
| `LTIC autotune: lsb/Hz=…  dpll Kd=… Ki=…  acq_thresh=… ns` | `CT` ha fijado las ganancias del algoritmo 10 |
| `MLA: phase not answering corrections - re-arming picDIV` · `KAL: detector not following - re-arming picDIV` | el algoritmo 12 / 13 rearma el divisor por su cuenta |
| `MLA: MG … LSB/ns disagrees with CT (…) - corrections scale with it. 'MG 0' derives it.` | un `MG` puesto a mano está lejos de lo que midió `CT` |
| `KAL: from CT/LC  res …` | los valores de partida del algoritmo 13, una vez |
| `KAL: disturbance (\|phase\| … ns) - controller … -> … s` · `KAL: calm for … s - controller … -> … s` | una perturbación: el horizonte corto (`KF`) mientras dura, y después de vuelta |
| `KAL: no evidence either way for 30 min - trusting the detector again` | el filtro vuelve a creer al detector |
| `LOOP: rail to rail with no lock - PWM … -> … in … s (…): diverging, not pulling in. …` | el lazo va de un extremo del DAC al otro sin engancharse — la línea dice qué probar: `CT`, `LPOL` o `LA 11`, que engancha desde lejos |

**Calentamiento y calibraciones**

| Mensaje | Significado · qué hacer |
|---|---|
| `OCXO warming up, …s` · `…s remaining` · `OCXO warmup done` | el calentamiento al arrancar (`WU`); el reloj muestra `OuP` |
| `Calibration started` · `Vctl=…V, waiting …s` · `f1=…` · `f2=…` · `Calibrated PWM=…` · `Calibration done` · `Tip: arm picDIV (AP) once the loop reports lock` | `C`; el reloj muestra `CAL` |
| `CT: calibrate + auto-tune started (3 points)` · `CT: PWM=… settle …` · `CT: f…=…` · `CT: K small — second pass, …` · `CT: K=… mHz/LSB  PWM(10MHz)=…` · `CT: new coefficients —` | `CT` trabajando; el reloj muestra `Ctu` |
| `CT: done — coefficients auto-saved to flash ring.` | `CT` terminado y guardado |
| `CT: done, but the auto-save FAILED — run 'ES PID' manually.` | ejecute `ES PID` |
| `CT: ERROR no 100 s average - 1PPS missing? Params unchanged.` · `CT: ERROR K out of range (… mHz/LSB) — check GPS fix…` · `CT: ERROR singular fit — aborting, params unchanged` | `CT` falló y no cambió nada — revise el fix y el 1PPS, y vuelva a ejecutarlo |
| `CT: the span jumper has just moved - waiting for the switch` · `CT: the span jumper moved during the measurement - discarded, params unchanged` | no toque el puente de rango durante `CT` |
| `LC: LTIC self-calibration started` · `LC: arming picDIV…` · `LC: measuring phase rate at PWM …` · `LC: on the ramp — collecting transit.` · `LC: t=…s V=…V n=…` · `LC: ns_per_volt=…` | `LC` trabajando; el reloj muestra `LC` |
| `LC: sweep rate … ns/s over … s, from the counter: …; before the arm … ns/s` · `LC: the counter gave no sweep rate (…) - keeping the one from before the arm, … ns/s` | de dónde salió la velocidad del barrido: del contador durante el tránsito, o de la media de 100 s antes del armado (build 79, 3.3) |
| `LC: sawtooth taken out of the ramp's time axis - … samples, scatter … -> … mV` | la rampa se ajustó quitando el diente de sierra del receptor (build 79, 3.3) |
| `LC: sawtooth correction off (SAW 0) - ramp fitted as read` · `LC: sweep rate not measured - ramp fitted as read` · `LC: only … of … samples have their qErr - ramp fitted as read` · `LC: the sawtooth correction left more scatter (… -> … mV) - ramp fitted as read` · `LC: the sawtooth-corrected fit failed - ramp fitted as read` | la rampa se ajustó tal como se leyó, como hasta el build 78; la línea dice por qué |
| `LC: PASSED — clean ramp transit at a measured rate; auto-saved to flash ring.` | `LC` terminado y guardado |
| `LC: WEAK result — …check detector/RC, then re-run LC (not auto-saved).` | dudoso y sin guardar — revise el detector, ejecute `LC` de nuevo |
| `LC: ERROR no GPS fix or no 1PPS to sync the picDIV to — aborting.` · `LC: ERROR the phase did not reach the ramp after two arms — check picARM / pulse path; aborting.` · `LC: ERROR too few points — aborting, params unchanged` | `LC` falló y no cambió nada |
| `LC: falling transit (interval shrinks as frequency rises) — check LPOL sign` · `LC: anchor slope … ns/V is above what the ramp gives over this transit (at most …) — the local fit did not converge.` | revise `LPOL` y el detector |
| `LC: anchor slope … ns/V is above the transit's average …, as the ramp gives when the transit ends near the anchor (x…) - kept.` | nada que hacer: el barrido terminó poco por encima del punto de anclaje, así que su media cae más abajo en la rampa, donde sube más deprisa; la pendiente del propio punto es la correcta (build 79) |
| `LC: no GPS fix or no 1PPS — skipping picDIV arm (phase may be unsynced)` · `LC: rate not verified in band …` · `LC: no rate measurement — using commanded … ns/s` · `LC: no 100 s average yet — retrying.` | `LC` sigue con menos datos; puede acabar en un resultado `WEAK` |

**El puente de rango (Parte 7, Salida)**

| Mensaje | Significado · qué hacer |
|---|---|
| `SPAN: FULL -> REDUCED …` · `SPAN: REDUCED -> FULL …` | el puente se ha movido (`moved while powered off` cuando se hizo sin alimentación) |
| `SPAN: code … -> …  (… same voltage on the EFC pin)` | el código se recalcula, así que la frecuencia se mantiene |
| `SPAN: ** the oscillator is outside the reach of this span.` | vuelva a poner el puente donde estaba y deje que se asiente primero |
| `SPAN: no code pair known for these two positions yet - code kept,` | aún sin recálculo: el lazo vuelve a adquirir, y el par se aprende en el siguiente enganche |
| `SPAN: pair measured - …` · `SPAN: pair measured by CT` · `SPAN: no pair is measured …` | los dos códigos que dan la misma tensión en ambas posiciones |
| `SPAN: … is … Hz from its null … - not a null` | un código rechazado como nulo: el desplazador de nivel y PB14 no conmutaron juntos, o el nulo es viejo |
| `SPAN: in holdover - the code is not a null; …` · `SPAN: the code was set by hand (SP/up/dp) - not a null; …` | ningún par a partir de un código que no es un nulo |
| `SPAN: no calibration for … yet - the loop runs on …'s until CT has measured it` · `SPAN: starting CT to calibrate …` · `SPAN: CT for … waits for …` | una posición nueva se calibra sola en cuanto puede |
| `SPAN: CT failed in … - again in … min; …` · `SPAN: CT failed … times in … - giving up until the next power-on; type CT to try again` | el `CT` automático falló |
| `SPAN: ** CT in … measured the same plant as … (ratio …).` | la calibración antigua se hizo en la posición equivocada y se olvida |
| `SPAN: K … mHz/LSB (CT in …)` · `SPAN: … has its own calibration now` · `SPAN: first run with span sensing - …` | la calibración de una posición |
| `SPAN: the stored code is already …'s …` · `SPAN: the stored code is …'s - the span record moved to … and the live store had not followed` | el código guardado se coteja con el puente |
| `SPAN: LG is a manual gain in LSB - set for the other span (LG 0 = auto from CT)` · the same for `MG` and `LTK` | una ganancia puesta a mano no se reescala: vuelva a fijarla |
| `SPAN: auto-save FAILED - run 'ES' to keep the span state` | ejecute `ES` |

**Fallos del firmware**

| Mensaje | Significado · qué hacer |
|---|---|
| `!!! FreeRTOS configASSERT failed` · `!!! file: …` · `!!! line: …` | el firmware se ha detenido; el LED azul parpadea rápido y luego se para. Anote las líneas, pulse reset o desconecte y conecte la alimentación, e infórmelo (10.1) |
| `!!! FreeRTOS STACK OVERFLOW` · `!!! task: …` · `!!! FreeRTOS MALLOC FAILED (heap exhausted)` | el LED azul parpadea rápido. Anote las líneas, reinicie la placa (reset, o `RB` si la consola aún responde) e infórmelo (10.1) |

### E.3 Respuestas a los comandos

Un ajuste responde con su nombre y su valor (`lock_ns_lim=100`, `k_T=100 s`), y
luego con uno de los corchetes de abajo. Las respuestas completas de los
informes — `LL`, `KL`, `HM`, `GI`, `DAC` y los demás — están en la Parte 7 y en
4.9.

| Respuesta | Significado · qué hacer |
|---|---|
| `[auto-saved: …]` · `saved` | escrito en la flash (`saved`: `KR` `KQ` `KT` `KC` `KF`) |
| `[not saved — run 'ES …' to keep it]` | en RAM hasta ese guardado; un reinicio lo pierde |
| `[not saved — run 'ES …' after TEST OFF to keep it]` | lo mismo, en modo de prueba |
| `[not saved — value out of range; accepted range shown above]` | el valor se rechazó; no cambió nada |
| `LIV: 1..600 s (LOCK correction interval)` and the like | un argumento rechazado: el nombre del comando, qué admite y qué es |
| `[AUTO-SAVE FAILED — run 'ES ' manually: …]` | la escritura en la flash falló: ejecute `ES`; si vuelve a fallar, mire `FR` y `EW` |
| `…: not in test mode - it writes to the flash (TEST OFF first)` · `…: not in test mode - a calibration moves the DAC itself (TEST OFF first)` | el modo de prueba rechaza toda escritura en la flash y las calibraciones (4.10) |
| `Busy: calibration in progress — PWM change ignored (wait for LC/CT to finish).` | `SP`, `up` y `dp` esperan al final de la calibración |
| `TEST: busy - try again` · `TEST: a save to the flash is under way - try again` | escríbalo de nuevo dentro de un momento |
| `TEST: not during a calibration` · `TEST: not during the OCXO warm-up` | espere a que termine |
| `T: not while the receiver restarts (GR) - try again when it is done` | espere a `GNSS restart: done` |
| `Switching to GPS tunnel mode (bridge on USB)` · `open until T 0 - here, or typed into the tunnel after a second's pause` · `T: closing the GPS tunnel` | `T` abre el túnel, `T 0` lo cierra (build 75) |
| `T: the GPS tunnel is not open` · `T: the GPS tunnel is open already - T 0 closes it` | `T 0` sin túnel abierto; `T` con uno abierto |
| `Unknown command: …` · `Type H for help` | una errata, o el comando de una función que no está compilada |
| `LA 12: needs the LTIC phase detector …` · `DAC: … is not compiled into this build` · `picDIV support not compiled in (GPSDO_PICDIV)` | no está en esta compilación (`gpsdo_config.h`) |
| `LC: WARNING — no CT calibration yet, …` | `LC` antes que `CT`: sigue adelante, pero ejecute `CT` primero |
| `Saving …` · `Done.` · `Settings saved (flash ring).` · `ES usage: …` | `ES` · un nombre de grupo que no conoce |
| `Settings recalled (flash ring).` · `Settings: no valid slot in ring (defaults).` | `ER` |
| `Settings: ring erased — defaults on next boot.` · `Settings: ring erase FAILED (flash locked?).` | `EE`, `CR YES` |
| `Cold restart wipes settings (PWM, model, calibration, LTIC). Type 'CR YES' to confirm.` | `CR` sin `YES` |

### E.4 El reloj LED y los LED de la placa

**El reloj LED (TM1637, HT16K33; 5.4).** De arriba abajo, el primero que se
cumpla:

| Muestra | Significado |
|---|---|
| `----` | la placa está arrancando |
| `tESt` | modo de prueba (4.10): el lazo está apagado |
| `OuP` + segmento giratorio | el calentamiento del OCXO |
| `Sur` + segmento giratorio | survey-in |
| `CAL` + segmento giratorio | calibración `C` |
| `Ctu` + segmento giratorio | calibración `CT` |
| `LC` + segmento giratorio | calibración `LC` |
| `oooo` | sin fix GPS |
| `HH:MM`, los dos puntos parpadeando | la hora, UTC o local (`LT`, `TO`, `TZ`); un TM1637 de 6 dígitos muestra `HH.MM.SS`, con los puntos parpadeando |

El segmento giratorio es un solo segmento que recorre la mitad inferior del
cuarto dígito, un paso cada 200 ms. Un TM1637 de 6 dígitos deja en blanco los
dos últimos mientras muestra una palabra.

**Los LED de la placa (5.5).**

| LED | Estado | Significado |
|---|---|---|
| amarillo (PB8) | apagado | sin fix GPS, y sin holdover |
| amarillo (PB8) | fijo | fix |
| amarillo (PB8) | parpadeo lento, 1 s | holdover manual (`MH`), con o sin fix |
| amarillo (PB8) | parpadeo rápido, 200 ms | fix o 1PPS perdido: holdover automático |
| azul (PC13) | una vez por segundo | el firmware funciona |
| azul (PC13) | rápido | un fallo del firmware (E.2), o una comprobación de la flash fallida (2.6) |
| azul (PC13) | fijo encendido o apagado | el firmware no está funcionando |

## Apéndice F — Chuleta: pines de la BlackPill

Qué hace cada pin de la WeAct BlackPill STM32F411CE, en los grupos en que se
cablean; los nombres son los impresos en la placa. Las definiciones están en
`gpsdo_config.h` (`PIN_…`), las del TFT en el `User_Setup.h` de TFT_eSPI (1.4) y
las del DAC externo en `gpsdo_dac_ext.h`, cuyo encabezado recoge también la
revisión completa: por qué está ocupado cada pin que parece libre. Los
conmutadores que activan cada grupo están en 1.3. El diseño de base — el STM32,
el GPS y el OCXO a su alrededor — es de André Balsa, y su esquema está en
[su repositorio](https://github.com/AndrewBCN/STM32-GPSDO).

**Núcleo (diseño de André Balsa)**

| Pin y función | Notas |
|---|---|
| **PA9** Serial1 TX → GPS RX | la UART del GPS |
| **PA10** Serial1 RX ← GPS TX | |
| **PB10** 1PPS del GPS | captura de entrada TIM2 CH3: el contador del OCXO se captura en cada pulso |
| **PA15** OCXO 10 MHz | reloj externo de TIM2 (ETR); una onda cuadrada limpia con niveles lógicos |
| **PB9** tensión de control, PWM | TIM4 CH4: el PWM y el motor de dither (`DAC PWM`, `DAC DITH`), por el filtro RC hasta el EFC |
| **PB1** tensión de control, lectura | ADC, 3,3 V como máximo — tras un divisor si el EFC sube más (`AV`) |
| **PA0** línea de 5 V ÷ 2, o la referencia | ADC (`VS`) |
| **PB6** I2C1 SCL | sensores y pantallas I2C |
| **PB7** I2C1 SDA | AHT 0x38, BMP280 0x77, INA219 0x40, LM75 0x48, OLED 0x3C, HT16K33 0x70, el expansor de la LCD |
| **PC13** LED azul | en la BlackPill: el latido (E.4) |
| **PB8** LED amarillo | fix y holdover (E.4) |

**Detector de fase y picDIV (`GPSDO_LTIC`, `GPSDO_PICDIV`)**

| Pin y función | Notas |
|---|---|
| **PA1** el condensador de rampa del detector, 1 nF | ADC1 IN1, leído en el flanco del PPS; después el mismo pin lo mantiene a 0 V durante 5 µs (`GPSDO_LTIC_ACTIVE_RESET`), así que no hace falta un transistor de reset |
| **PB3** picDIV ARM | el 1PPS del GPS gobierna directamente la entrada de sincronización del picDIV |

**DAC externo, AD5680 (`GPSDO_DAC_EXT`, por software)**

| Pin y función | Notas |
|---|---|
| **PB0** SCLK | |
| **PB2** DIN | BOOT1: sin resistencia de pull-up en esa pista |
| **PB4** SYNC | también el DIO del TM1637: con el DAC compilado, el TM1637 queda fuera |

**TFT por SPI (SPI1; se fija en `User_Setup.h`)**

| Pin y función | Notas |
|---|---|
| **PA5** SCLK | |
| **PA7** MOSI | |
| **PA6** MISO | TFT_eSPI lo ocupa, aunque al panel solo se le escribe |
| **PB13** CS | |
| **PB12** DC | |
| **PB15** RST | |
| **PB5** retroiluminación | etapa con P-MOSFET a 20 kHz (`BL`) |

**Opcional**

| Pin y función | Notas |
|---|---|
| **PB14** lectura del puente de rango | puente a GND = REDUCED, abierto = FULL (`GPSDO_SPAN_SENSE`, activo por defecto; `SPAN`) |
| **PA2** Serial2 TX → HC-06 RX | Bluetooth a 57600 (`GPSDO_BLUETOOTH`, `GPSDO_BLUETOOTH_PARALLEL`; 1.7) |
| **PA3** Serial2 RX ← HC-06 TX | |
| **PA8** TM1637 CLK | el reloj LED (`GPSDO_TM1637`, `GPSDO_TM1637_6`) |
| **PB4** TM1637 DIO | no junto con el AD5680 (arriba) |
| **PB5** onda cuadrada de prueba de 2 kHz | `GPSDO_GEN_2kHz_PB5`, apagada por defecto; le quita PB5 a la retroiluminación |

**Ocupados por la propia BlackPill**

| Pin y función | Notas |
|---|---|
| **PA11, PA12** USB D−, D+ | la consola y el túnel GPS (`T`) |
| **PA13, PA14** SWD | el ST-Link |
| **PC14, PC15** cristal de 32,768 kHz | libres si no está montado |

**Parecen libres, no lo están**

| Pin y función | Notas |
|---|---|
| **PA4** NSS de SPI1 | déjelo libre mientras el TFT esté en SPI1 |
| **PA6** MISO del TFT | véase arriba |
| **PB6, PB7** I2C1 | los toma `Wire.begin()` |
| **PA9, PA10** Serial1 | el GPS |
| **PA8** I2C3 SCL y MCO1 | se ha visto al núcleo reconfigurarlo: sirve para un nivel que se vuelve a fijar antes de cada uso, mal para una línea de reloj o de datos |

**Libres para una señal nueva:** primero PC14 y PC15, si el cristal no está
montado; PB14 solo con `GPSDO_SPAN_SENSE` apagado; PB2 es BOOT1, y el DIN del
AD5680 cuando este se compila. **No queda ningún canal ADC libre:** PA0–PA7, PB0
y PB1 están ocupados, así que una medida nueva comparte un canal mediante un
puente, como hace `VS VREF` en el divisor de PA0.
