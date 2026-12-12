# GPSDO Tuner

[English](README_TUNER_EN.md) | [Polski](README_TUNER_PL.md) | **Español**

📄 PDF: [English](README_TUNER_EN.pdf) · [Polski](README_TUNER_PL.pdf) · [Español](README_TUNER_ES.pdf)

📖 [Inicio del proyecto](../README.md) · [README](README_ES.md) · Manual: [MD](MANUAL_ES.md) · [PDF](MANUAL_ES.pdf)

Una consola de escritorio para ajustar el lazo en vivo y observar lo que hace:
tres gráficas que se desplazan, una pestaña por grupo de parámetros y un cuadro
de comandos manuales para todo lo que las pestañas no cubren.

Es una **ayuda al ajuste**, no un instrumento de medida — lee *Limitaciones*
más abajo antes de sacar conclusiones de lo que muestra.

---

## Requisitos

**Python** 3.9 o posterior, más cuatro paquetes:

```
pip install PySide6 pyqtgraph pyserial tzdata
```

| Paquete | Para qué |
|---------|----------|
| PySide6 | la interfaz de usuario Qt |
| pyqtgraph | las gráficas en vivo |
| pyserial | la comunicación con la placa |
| tzdata | solo el botón **Generate gpsdo_tz_table.h** |

`tzdata` es opcional si nunca pulsas ese botón, y en Linux o macOS el sistema ya
proporciona los mismos datos de zonas. En Windows es la única fuente, ya que el
sistema no incluye base IANA. Actualízalo después con `pip install -U tzdata`.

Ejecuta con `python gpsdo_tuner.py`, o haz doble clic en Windows: la ventana de
consola que se abre se minimiza automáticamente a la barra de tareas y sigue
disponible por si hay que leer un traceback.

---

## Un puerto a través de la red (build 79)

El tuner puede llegar a la placa por un puerto serie compartido en la red: con
ser2net en un ordenador al que está conectada la placa, o con un puente serie en
un módulo ESP (esp-link, por ejemplo) cableado donde va el HC-06. Elige
**Network port (ser2net, ESP bridge)…** al final de la lista de puertos, indica
el host, el puerto TCP y cómo habla el servidor —TCP en bruto (`socket://`) o
RFC 2217 (`rfc2217://`)— y pulsa **Connect**. La URL también se puede escribir
directamente en la casilla del puerto: `socket://host:port` o
`rfc2217://host:port`. Un puerto de red con el que ya se conectó una vez aparece
desde entonces en la lista tras los puertos de este ordenador, el más reciente
primero, y una URL escrita se queda en la casilla tras **Refresh**.

Con TCP en bruto, la velocidad del puerto serie se ajusta en el servidor: 57600
8N1 para el puerto Bluetooth de la placa (PA2/PA3); el puerto USB acepta
cualquiera. Con RFC 2217 el tuner la ajusta según **Baud**. Si el servidor no
está, la barra de estado dice por qué, como con un puerto que no se puede abrir.
Los puertos de red vienen del fork de Zsolt Zsiros (ZsZs73).

---

## Correspondencia de versiones

El tuner lleva un `TOOL_VERSION` que sigue la versión de firmware para la que se
escribió. Al conectar lee la versión de la propia placa y compara:

**Coinciden** — la barra de estado muestra toda la identidad de la placa, en la
medida en que la haya ofrecido:

```
connected — firmware v1.10.77rt  2026-12-01 10:59  CRC 6BF4FFFE
```

Los tres datos responden a preguntas distintas. La **versión** dice con qué
protocolo habla el afinador. El **build** — dentro del nombre desde el build 56,
`.73rt` (el propio build 56 escribía `-rt56`); un firmware anterior
(`v1.07-rtos`) lo envía aparte y la línea muestra `build N` — y la hora de
compilación dicen de qué árbol de fuentes salió. El **CRC** dice qué binario
está corriendo realmente, y es el único que no puede quedarse obsoleto: la placa
lo calcula de su propia flash al arrancar, así que sigue siendo honesto aunque
el compilador de Arduino reutilice un objeto y la marca de tiempo no lo refleje.
Todo lo que va después de la versión es opcional: un firmware antiguo responde a
`V` solo con el nombre y la línea simplemente dice menos.

**Discrepan** — la barra de estado y el monitor en bruto lo indican.

Una discrepancia no es fatal y el tuner seguirá hablando con la placa, pero es
de esperar que algunos campos se lean raro o que se rechacen comandos: un tuner
antiguo no conoce la telemetría nueva, y uno nuevo puede enviar verbos que la
placa nunca ha oído. Usa el par que se distribuyó junto.

---

## Pestañas

| Pestaña | Función |
|---------|---------|
| **PID algo 3-9** | Una página por algoritmo, elegido arriba como en la pestaña LTIC (build 72), con su nombre, unas palabras sobre lo que hace y solo los ajustes que admite: Kp / Ki / Kd / I_LIMIT para 3-7, I_LIMIT y los `BC` / `BS` de la mezcla para 8, I_LIMIT y `NS` para 9. Lo que la placa dio al conectar rellena los campos al elegir un algoritmo |
| **LTIC (algo 10-13)** | Una página por algoritmo, elegido arriba (build 72). 10: PID por etapa del lazo de fase de tres etapas, más la calibración del detector y la ventana de promediado de amortiguación (`FAD` / `FAL`, por etapa); 11: los parámetros del PI continuo (`LG`, `LD`, `LTC`, …); 12: los dos escalares (`MG`, `MR`) y los once límites de fase por nivel; 13: `KR`, `KQ`, `KT`, `KC` y `KF` del filtro de Kalman, y lo que dice `KL`. Elegir una página no envía nada y sigue a la placa cuando esta cambia de algoritmo; **Make active** envía `LA`, tras preguntar |
| **Calibration** | Las constantes del detector (`LNV`, `LZO`, `LRN`, `LCV`, `LAT`, `LIV`, `LPOL`): Read (`LL`), Save (`ES LTIC`). Debajo, solo de lectura (build 72), el puente de span del EFC tal como lo da `SPAN`: la posición en que está y, para FULL y REDUCED, lo que `CT` midió allí — K en mHz/LSB y en LSB/Hz, y el punto nulo — con su cociente y el par de códigos; se lee al conectar, y de nuevo tras un mensaje `SPAN:` o el final de un `CT` |
| **GNSS** | El receptor y su survey-in (build 72): sistemas, señales (build 75), máscaras, retardos, los fallos que inician un holdover, `SV` / `SVT` / `SVA`; **Send and restart**; lo que dice el módulo |
| **Raw monitor** | Todo lo que envía la placa, sin analizar |
| **Help** | La referencia completa de comandos del firmware |

Las pestañas se reparten en filas (build 72), tantas como necesite el ancho de
la ventana, así que una pestaña nueva nunca se esconde tras unas flechas de
desplazamiento; cada una se queda en su sitio cuando eliges otra — las filas no
se intercambian, como hacen las de las pestañas del propio Windows. `Ctrl+Tab`
y `Ctrl+Shift+Tab` pasan de una a otra.

Bajo las pestañas, una línea de órdenes envía cualquier orden del firmware tal
como se escribe. Los tres botones junto a ella (build 79) envían `H` —la lista
de órdenes del firmware— y `RP` y `RR`, que pausan y reanudan el informe de cada
segundo: una respuesta larga se lee entonces sin líneas del informe entre las
suyas, y los gráficos y paneles se quedan quietos hasta `RR`.

Todos los grupos de parámetros se leen al conectar, así que los paneles arrancan
poblados en vez de vacíos — una vez que la placa ha terminado de arrancar. Una
placa recién reiniciada (su puerto USB vuelve con el reinicio, y el firmware
espera al PC hasta 3 s) se lee cuando ha llegado su primer informe y durante
1,5 s no ha llegado ninguna línea de arranque (sin ningún informe, p. ej. aún
sin PPS, tras 8 s sin ellas), para que las respuestas no caigan entre sus
líneas de arranque; una que ya está en marcha, 1,5 s después de conectar. Un
reinicio visto durante la conexión (por Bluetooth o un adaptador UART la
conexión lo sobrevive) la vuelve a leer del mismo modo. Las pestañas siguen los
números de los algoritmos.
Los comandos que describen la placa y no al lazo — las escalas del camino de
salida (`DV`, `AV`, `VS`), la retroiluminación (`BL`) — no tienen pestaña
propia: van por la caja de comandos, y la pestaña **Help** los documenta con el
resto. El puente de span del EFC se coloca en la propia placa: la pestaña
**Calibration** muestra lo que `SPAN` dice de él (build 72), y `SPAN CLR` va por
la caja de comandos.

Los comandos van a la placa de uno en uno, con al menos 150 ms entre ellos,
tanto desde un botón como desde la caja de comandos (build 72): una serie —
**Read all** en la página algo 12 son 15 comandos — tarda dos o tres segundos,
y la placa responde a cada uno antes de que llegue el siguiente. Enviados de
golpe, como antes, los últimos de una serie podían quedarse sin respuesta.

### La pestaña GNSS (build 72)

El receptor, desde el tuner: los ajustes de la sección 4.8 del manual — los
sistemas (`GNSS`), la máscara de elevación y el umbral de C/N0 (`GE`, `GC`),
los retardos del cable y del usuario (`CD`) y los fallos que inician un
holdover (`GI`) — y los del survey-in (`SV`, `SVT`, `SVA`). Una casilla
*module's own* o *build default* junto a un ajuste envía su `OFF` o su `DEF`.
La pestaña necesita el firmware del build 72 o posterior (publicado como v1.10);
uno anterior responde `Unknown command`, y la pestaña lo indica.

Con los sistemas dejados al módulo (*module's own*), sus casillas muestran los
que usa, tal como los informa `GI` (build 75; hasta entonces solo GPS).
**Signals** (build 75) tiene una fila para cada sistema: su señal L1, siempre
activa, y una casilla para cada una de sus otras señales — L2C, L5, E5a, E5b,
B2, B2a, L1S de QZSS — abierta solo si el módulo tiene esa señal. SBAS
(build 76) no tiene L1 conservada: su L1CA es una casilla como L1S de QZSS, que
solo se envía si se marca — un módulo de tiempo viene con SBAS desactivado. Un
módulo que no informa ninguna (un u-blox 6, 7 u 8, o una placa anterior al
build 75) las deja todas cerradas. *module's own* envía ahí `GSIG OFF`; si no,
las casillas van como `GSIG`, p. ej. `GSIG GPS_L2C,GAL_E5B` (manual, 4.8). Un
cambio de señales reinicia el seguimiento del módulo.

Se rellena sola con el informe que imprime `GI`: al conectar, con **Read** y
tras un reinicio. **Send and restart** muestra lo que va a enviar — solo los
ajustes que difieren de los que tiene la placa, porque cada uno se guarda en la
placa al fijarlo —, pregunta, los envía y reinicia el módulo (`GR`) con el
arranque elegido al lado: **Hot start** conserva lo que el módulo sabe del
cielo y vuelve en segundos, **Warm start** olvida las efemérides,
**Cold start** lo olvida todo (el consejo de u-blox tras desactivar un
sistema). El lazo está en holdover hasta que el módulo vuelve; se configura de
nuevo como al arrancar y empieza un survey-in nuevo con los límites de la
pestaña, en modo de navegación hasta que termina, salvo que el módulo haya
conservado el Time Mode a través del reinicio y los límites no hayan cambiado
(build 74). **Restart only** reinicia el módulo sin enviar nada. La línea de
estado dice cuándo ha vuelto el módulo, y lo que la placa ha dicho entretanto
está bajo el informe. Un `GR` escrito en la caja de comandos se sigue igual
(build 75; antes, solo los reinicios de la pestaña).

Cuando la placa ve que el módulo ha perdido sus ajustes por sí solo y lo vuelve
a configurar (build 72, manual 4.8), la pestaña lo sigue como sigue un reinicio:
la línea de estado lo dice, lo que la placa dice entretanto va bajo el informe,
y `GI` se vuelve a leer después; los ajustes de la pestaña quedan como estaban,
incluidos los cambios aún no enviados. **Last restart** dice también cuándo
ocurrió por última vez y por qué.

**What the module says** muestra el módulo, su firmware y su protocolo
(`MON-VER`), la antena, los estados de interferencia y de spoofing, los fallos
activos, con qué funciona ahora el módulo, el survey-in, el último reinicio y
los satélites en uso. La posición no se muestra nunca: los satélites son solo
el número y el HDOP de la telemetría, y cada línea de la pestaña pasa por el
filtro de **Redact position**, marque lo que marque esa casilla.

---

## Gráficas

Tres paneles, actualizados una vez por segundo. Lo que muestran los dos
superiores depende del algoritmo que reporte la placa:

| | Algoritmos 10 / 11 (LTIC) | Algoritmo 12 | Algoritmo 13 | Algoritmos 0-9 |
|---|---|---|---|---|
| Superior | Fase `dph` (ns) | Error de fase `ph` (ns) | **Estimación** de fase `ph` (ns) | Deriva aprendida (LSB) |
| Central | `Vphase` del detector (V), con guías de banda | Tensión de control ordenada `Vcmd` (V) | `Vphase` del detector (V), con guías de banda | Tensión de control ordenada `Vcmd` (V) |
| Inferior | Error de frecuencia (Hz) | Error de frecuencia (Hz) | Error de frecuencia (Hz) | Error de frecuencia (Hz) |

Solo los lazos LTIC tienen detector de fase, así que bajo cualquier otro
algoritmo esos dos paneles quedarían vacíos toda la sesión. En su lugar se
reorientan a otras magnitudes y los títulos se ajustan solos — no hay nada que
configurar.

El algoritmo 12 recibe su propia pareja en lugar de tomar prestada ninguna de las
otras: no usa la realimentación anticipativa autoaprendida, así que la traza de
deriva saldría plana, y su fase viene directamente del detector y no a través de
un filtro de lazo, de modo que no es la misma magnitud que dibuja `dph`. Las
guías de banda del detector desaparecen siempre que el panel central muestra en
su lugar una tensión de control.

La tensión de control dibujada es la **ordenada**: `Vcmd` = código PWM / 65536
× `DV`, con `DV` leído de la placa al conectar. La lectura del ADC (`Vctl`)
lleva cerca de 1 mV de ruido — unos veinte LSB del código — mientras que un
lazo asentado mueve el código en uno o dos, así que un panel de `Vctl`
mostraba el ADC y no el lazo. `Vctl` sigue en los campos en vivo y en el log.

El algoritmo 13 dibuja lo que el filtro de Kalman CREE que es la fase, no la
lectura de este segundo — esa estimación es justamente el sentido de tener un
filtro — y pone `Vphase` debajo, porque la pregunta que este lazo plantea más a
menudo es si el detector está vivo. Al principio caía en la pareja 0-9, así que
el panel superior se titulaba "Deriva aprendida" sobre una serie que el
algoritmo 13 nunca envía.

### Span y Follow

**Span** fija cuánta historia se ve: 1 min, 5 min, 15 min, 1 h o *all*. Con un
span seleccionado la traza se desplaza hacia la izquierda a escala constante, en
lugar de que el eje se estire para cubrir todo el búfer.

**Follow live** mantiene la ventana anclada a la muestra más reciente. Arrastra
o usa la rueda sobre cualquier gráfica y se desmarca sola, cediendo el eje al
ratón para poder recorrer todo el búfer; vuelve a marcarla — o cambia el Span —
para saltar de nuevo al modo en vivo.

**Clear plots** descarta todas las muestras almacenadas y reinicia el eje de
tiempo a cero — útil tras un arranque fallido y más rápido que reiniciar la
herramienta, lo que además cortaría la conexión. Borra los búferes además de las
trazas, así que después no vuelve a aparecer nada.

**About** reproduce la animación de arranque, sin más motivo que el placer.

### Claro y oscuro (build 72)

**Theme**, al final de la misma barra, fija los colores de la ventana. **Auto**
sigue el modo de aplicación predeterminado del sistema, claro u oscuro;
**Light** y **Dark** valen diga lo que diga el sistema. Windows 11 le da al
tuner su modo oscuro por sí solo y Windows 10 no: allí el tuner dibuja el
oscuro por su cuenta, barra de título incluida. La elección se recuerda para el
siguiente arranque (en Windows, en `%APPDATA%\jmnlabs\gpsdo_tuner.ini`); las
gráficas son oscuras en ambos.

### Maximizar una gráfica

Haga clic en cualquier gráfica y ocupará toda la ventana: las otras dos
gráficas y el panel de control desaparecen. Otro clic sobre ella, o Esc, y
todo vuelve como estaba. Solo lo hace un clic — arrastrar sigue desplazando,
la rueda sigue ampliando y el botón derecho sigue abriendo el menú propio de
la gráfica.

### Cuando falla la comprobación del flash de la placa

Desde el firmware build 72 la placa comprueba su propio programa al arrancar
(manual, 2.6). Si la comprobación falla, la placa se detiene antes de poner
nada en marcha y el tuner muestra un aviso, una vez: grabe el firmware de
nuevo. Los detalles están en el Raw monitor, donde escribir `RUN` pone el
firmware en marcha de todos modos, bajo su responsabilidad.

### Copia y restauración de ajustes

**Backup…** y **Restore…**, junto a Connect, guardan los ajustes de la placa
en un archivo. Necesitan el firmware del build 72 o posterior, publicado como
v1.10 (los comandos `EB` y `EL`).

**Backup…** pide a la placa su registro de ajustes guardado — todos los
ajustes, incluida la calibración de `CT`, `LC` y span — y lo guarda como un
pequeño archivo de texto: unas líneas de comentario y después el registro tal
como lo imprimió la placa, con su longitud y CRC. Es lo que está *guardado*
en la placa; un cambio que no se haya guardado (`ES`) no está en él. La deriva
aprendida y el último código del DAC son datos vivos, no ajustes, y tampoco
están.

**Restore…** lee un archivo así, lo comprueba entero (un archivo dañado se
rechaza antes de enviar un solo byte), muestra qué es y pregunta. Cada línea
se envía solo cuando la placa ha confirmado la anterior, y la placa no escribe
nada si al final no coinciden la longitud y el CRC. Después recuerda los
ajustes, con el código del DAC guardado con `ES` incluido — un salto para un
lazo en marcha, así que restaure cuando no se esté midiendo nada — y el tuner
ofrece un reinicio (`RB`); si se rechaza, vuelve a leer los parámetros de la
placa cuando ésta ha terminado de recordarlos. El registro contiene la
calibración de la placa de la que salió: restaurado en otra placa, ejecute
allí `CT` y `LC`.

---

## Limitaciones

**El historial está limitado a una semana.** El tuner guarda 604 800 muestras al
ritmo de telemetría de 1 Hz. Todo lo más antiguo se descarta a medida que llegan
datos nuevos y no se puede recuperar; nada de las gráficas se escribe en disco.
Los búferes son arrays de dobles y no listas de floats de Python, así que una
semana completa de todas las series cuesta unos 82 MB de RAM en vez de 406 — y
nada se reserva por adelantado, de modo que una sesión de cinco minutos sigue
costando kilobytes.

**Las gráficas no son un registrador.** Los datos graficados viven solo en
memoria y se pierden al cerrar la ventana. Para lo que quieras conservar usa
**Start logging** (pestaña Raw monitor) — véase más abajo.

### Qué escribe el registro

El desplegable junto a **Start logging** elige el formato, y queda fijado
mientras el archivo esté abierto:

| Ajuste | Escribe | Aprox. una semana |
|---|---|---|
| **Full log** | cada línea recibida, tal cual se imprimió, en `gpsdo_AAAA-MM-DD_HH-MM-SS.log` | ~217 MB |
| **CSV only** | una fila por segundo de telemetría, sólo columnas de análisis, en `…​.csv` | ~65 MB |
| **Both** | la misma captura escrita en ambos archivos | ~282 MB |

Ambos se abren junto al script con búfer por líneas, de modo que una ejecución
que termine mal deja datos utilizables y no un archivo vacío de búferes sin
volcar.

El **log completo** es el texto crudo de telemetría — todo lo que dijo la placa,
incluidas las respuestas de la CLI y los banners de arranque. Es el formato para
quien va a *mirar* el ensayo, no a calcular sobre él, y el único que conserva
cualquier cosa para la que el CSV no tenga columna.

El **CSV** es para calcular: `pandas.read_csv` y `numpy.loadtxt` lo leen con sus
ajustes por defecto, porque las dos líneas de procedencia empiezan por `#`. Las
columnas son lo que todo análisis de estos registros ha necesitado realmente, no
todo lo que imprime el firmware:

```
utc, up_s, algo, state, dph_ns, cpu_pct, qerr_ns, vphase_v, pwm, f10, f100,
ph_ns, level, corr, sig_ns, zc, est_ns, bmp_c, sat, hdop,
bmp_hpa, aht_c, ina_ma, lm75_c
```

`ph_ns`, `level`, `corr`, `sig_ns`, `zc` y `est_ns` vienen de la línea Learn del
lazo: el algoritmo 12 las rellena todas, el algoritmo 13 solo `ph_ns` y `sig_ns`
(su estimación de la fase y su incertidumbre), y con cualquier otro algoritmo
quedan vacías; `f100` está vacío hasta que se llena la ventana de 100 s. Una
celda vacía significa siempre *ese campo no estaba en la telemetría de ese
segundo*, nunca cero.

Tres columnas merecen una nota:

- **`up_s` sólo es fiable a partir del firmware v1.06.** Medido sobre 75 055
  bloques capturados con v1.05: UTC avanzó exactamente un segundo todas y cada
  una de las veces, mientras que el contador de uptime repitió o saltó un
  segundo 118 veces (0,16 %) y ganó 12 s en 20,8 h. Se contaba con un
  temporizador libre del MCU que va unos 159 ppm rápido; v1.06 lo cuenta con el
  PPS. El sintonizador escribe ambas columnas tal como llegaron y no repara
  ninguna — un registrador que arregla su entrada en silencio no sirve para
  encontrar cosas así —, así que en una captura de v1.05 o anterior usa `utc`.
- **`hdop` no siempre es un número.** Un LEA-T que ha completado el survey-in
  imprime `HDOP:TIME`, y esa bandera es el más útil de los dos datos — es el modo
  en que el 1PPS merece confianza. Analiza la columna con `errors="coerce"` si la
  quieres numérica.
- **`vphase_v`** es la tensión cruda de la rampa del detector, y la única columna
  que revela un detector contra el tope. Un `dph_ns` calculado desde una rampa
  topada parece un número corriente.

Omitido a propósito: `Vctl` (es `pwm` a través de una red RC, y `pwm` es la
cifra exacta), la humedad y la tensión del INA (en todas las capturas hasta
ahora nunca se han movido lo bastante como para explicar nada). Las cuatro
últimas columnas están desde el build 72, porque el modelo de holdover aprende
de ellas: `bmp_hpa` es la presión del BMP280 tal como se imprime (con tu
corrección `PO`), y `aht_c`, `ina_ma` y `lm75_c` son los sensores que `HM X`
puede tomar como segunda entrada. Un sensor que no está montado imprime ceros,
así que una lectura toda en ceros entra como celda vacía —también `bmp_c`—, y
`lm75_c` queda vacía donde no responde ningún LM75. **No hay columnas de
posición en absoluto**, así que un CSV está redactado por construcción diga lo
que diga la casilla.

**Redact position** (junto al botón de registro, activado por defecto) se aplica
al **log completo** — el CSV no tiene columnas de posición que redactar.
Sustituye `Lat` / `Lon` / `Alt` del receptor por marcadores **sólo en el archivo
guardado** — el Raw monitor y las gráficas siguen mostrando tu fix real. El
número de satélites, el HDOP y el indicador TIME se conservan: son diagnósticos
y no dicen nada sobre dónde estás.

Desde el build 67 atrapa también una línea de posición dañada por el camino —
sin sus primeros caracteres o pegada a la siguiente (el enlace serie pierde a
veces un byte, y dos líneas así pasaron una vez enteras): cualquier número tras
una etiqueta `Lat:` o `Lon:`, aunque haya perdido sus cifras enteras, los
números justo antes de `Lon:` y de `Alt:`, etiquetas pegadas a la línea
anterior y, en una línea con las palabras del propio informe, todo número con
forma de coordenada (de cuatro a siete decimales). Lo comprueba
`tools/redact_test.py`, junto con que nada más de la telemetría cambie.

Un registro de telemetría es justo lo que acaba en un foro o en manos de quien
se ofreció a medir tu placa, y cada segundo lleva una posición con seis
decimales — unos diez centímetros. Limpiarlo después funciona, pero depende de
acordarse, y la única vez que se olvida es la vez en que el archivo ya se envió.
El ajuste queda fijado al abrir el archivo y la casilla se deshabilita hasta que
el registro termina, de modo que un log está entero redactado o entero sin
redactar; uno redactado a medias parece seguro de un vistazo y no lo es. En
cualquier caso el propio log lo dice, en su segunda línea.

**Generate gpsdo_tz_table.h** reconstruye la tabla de zonas horarias del firmware a
partir de los datos IANA de esta máquina y escribe `gpsdo_tz_table.h` junto al script.
Sustituye al antiguo `gen_tz_table.py`, así que el tuner es ya el único script
que mantener.

Los datos de zonas provienen de la base del sistema en Linux/macOS, o del
paquete `tzdata` de Python — que es como funciona en Windows, donde el sistema
no incluye base IANA alguna. Si el botón informa de que no hay datos, ejecuta
`pip install tzdata`; para actualizarlos después, `pip install -U tzdata`. La
cabecera generada anota de qué versión de IANA procede, cuando puede
determinarse.

> La propia IANA publica *fuentes* que requieren el compilador `zic`, así que
> descargar directamente de ellos no ayudaría — el paquete `tzdata` son los
> mismos datos ya compilados.

**El panel Raw monitor guarda solo las últimas ~2500 líneas** (menos de cinco
minutos al ritmo de telemetría). Es un límite de visualización, no de registro:
una vez iniciado el registro el archivo recibe todo, independientemente de lo que
el panel siga mostrando.

**La resolución es el ritmo de telemetría.** Una muestra por segundo, así que
cualquier cosa más rápida que unos 2 s es invisible: un ciclo límite rápido o el
jitter pulso a pulso no aparecerán, y lo que ves ya viene promediado desde el
firmware.

**Las gráficas necesitan el informe legible.** El informe delimitado por
tabuladores (`RD`) ni se grafica ni se escribe en el CSV. Una placa cambiada a
él sigue informando cada segundo, así que el tuner parece conectado y no dibuja
nada; la etiqueta de estado muestra entonces `RD`, en rojo. Escribe `RH` para
las gráficas. Para graficar y registrar a la vez, quédate en `RH` y usa **Start
logging**: el log completo guarda cada línea que imprime la placa.

**Modo de prueba.** Mientras la placa está en modo de prueba (`TEST ON`,
firmware build 72: el lazo apagado, el DAC a mano, nada escrito en la flash), la
etiqueta de estado muestra `TEST`, en rojo, y la placa rechaza todo lo que
escribiría la flash — un Save, una calibración, un ajuste que se guarda solo —
hasta `TEST OFF` (manual, 4.10).

**Una conexión cada vez.** El puerto serie es exclusivo. Cierra antes cualquier
otro terminal sobre el mismo puerto, y recuerda que el tuner lo retiene mientras
está abierto.

**Las gráficas se fían de la placa.** Los valores se extraen del texto de
telemetría tal como llega. Si el firmware reporta una cifra obsoleta o errónea,
el tuner la dibuja fielmente — no verifica nada de forma cruzada.

**Las escrituras no son persistentes.** Fijar un parámetro lo cambia solo en
RAM. Los parámetros de ajuste del lazo requieren un `ES` explícito (la respuesta
nombra el comando exacto); las preferencias se guardan solas y lo indican.

---

*Parte de GPSDO FreeRTOS — [manual del firmware](README_ES.md) · [changelog](CHANGELOG_ES.md) · [repositorio](https://github.com/jmnlabs/GPSDO_FreeRTOS)*
