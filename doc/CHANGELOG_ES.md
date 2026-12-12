# Registro de cambios — GPSDO FreeRTOS

[English](CHANGELOG_EN.md) | [Polski](CHANGELOG_PL.md) | **Español**

📖 [Inicio del proyecto](../README.md) · Volver al [README](README_ES.md) · Manual: [MD](MANUAL_ES.md) · [PDF](MANUAL_ES.pdf)

Todos los cambios notables de este proyecto se documentan aquí.

Proyecto de **J. M. Niewiński** — <https://github.com/jmnlabs/GPSDO_FreeRTOS>
Basado en **GPSDO v0.06c** de André Balsa
(<https://github.com/AndrewBCN/STM32-GPSDO>), port a FreeRTOS y algoritmos
3–10 del autor, con **Claude Opus 5** (Anthropic), **GLM-5.3 Max** (Z.ai) y
**Qwen3.8-Max** como asistentes de programación, y diseño de PCB por Scrachi
(foro EEVBlog).

Desde el build 57 cada build se llama `GPSDO vX.YY.NNrt`: la versión, `NN` el
número de build (`BUILD_SERIAL` en `gpsdo_build_id.h`) y `rt` por el linaje
del port a FreeRTOS. El build 56, el primero con su número en el nombre, lo
escribía `GPSDO v1.07-rt56`. Las versiones anteriores llevaban el sufijo
`-rtos` — `v1.06-rtos` fue el build 42 — y conservan el nombre con que se
publicaron.

> **Nota sobre la traducción.** Las entradas desde v0.95 en adelante están
> íntegramente en español y se mantienen al día. Las anteriores están traducidas
> en su mayor parte, pero conservan pasajes en inglés: son párrafos técnicos
> detallados sobre defectos ya corregidos, y traducirlos mecánicamente produciría
> un texto peor que el original. Se dejan como están antes que estropearlos.
>
> Si algún pasaje antiguo resulta poco claro, la versión inglesa
> (`CHANGELOG_EN.md`) es la referencia completa.

---

## [v1.10] — publicado 2026-12-12 (build 79) · build 77 publicado 2026-12-01 · build 73 publicado 2026-11-24

Build 79, `GPSDO v1.10.79rt`, toma cuatro cosas del fork de Zsolt Zsiros y
corrige lo que sacaron a la luz los correos de Dan Wiering y un
registro de una noche del V3 del autor. `LC` toma la velocidad del barrido del
contador, de los segundos del propio tránsito, y quita de la rampa el diente de
sierra del receptor antes de ajustarla; el algoritmo 13, al tomar el relevo de
un 11 o un 12 enganchado, parte de lo que sabía ese lazo y no de cero, y el
algoritmo 12, al tomarlo de un 11 o un 13 enganchado, deja el divisor como
está; y el tuner abre un puerto serie a través de la red. El `qErr` del informe
es ahora aquel con el que se corrigió la lectura del detector, los segundos que
el contador no pudo usar ya no son un hueco mudo en el registro, y un build
compilado sin printf de coma flotante lo dice al arrancar. `LC` ya no
descarta una pendiente del anclaje correcta en una rampa lenta, las casillas de
límites del algoritmo 12 del tuner son la tabla configurada, y entran tres
retoques acordados con Zsolt Zsiros en sus pull requests #4 y #5. Publicado
el 2026-12-12.

Build 78, `GPSDO v1.10.78rt`, incorpora tres correcciones de Zsolt Zsiros, sus
pull requests #3 a #5. El algoritmo 12 ya no ajusta su frecuencia con un
recuento que aún contiene los segundos anteriores a su propio último paso, lo
que en simulación podía convertir un salto de fase en un lazo asentado en horas
de rearmes; su tabla de límites conserva lo que fija `MLP`; y la lectura del
reloj del MCU en `SW` ya no sale unos 1000 ppm alta tras un pulso PPS perdido.
Corrió en placas de prueba; su trabajo se publica en el build 79.

Build 75, `GPSDO v1.10.75rt`, sigue el survey-in hasta el final. El firmware
leía los campos del mensaje NAV-SVIN de un ZED-F9T desplazados 4 bytes, así que
toda respuesta que llegaba a tiempo parecía un survey terminado: minutos después
de un `GR` el firmware dejaba de seguir el survey mientras el receptor seguía
con él en modo de navegación, y al arrancar podía tomar un receptor que navegaba
por uno en Time Mode. Lo encontró Dan Wiering. Además esperaba solo medio
segundo el estado del survey, que llega con la siguiente solución de navegación
del receptor: tras un `GR` un LEA-M8T podía quedarse sin responder hasta que el
firmware renunciaba a su survey, y un TIM-TP que llegaba mientras esperaba se
perdía, con su corrección del diente de sierra. Los segundos de un survey ya no
vuelven a 0 tras 65535, las primeras respuestas tras un survey nuevo ya no
pueden terminarlo con las banderas del anterior, la pantalla de arranque del TFT
nombra el receptor, y la pestaña GNSS del tuner sigue también un `GR` escrito en
la caja de comandos. A petición del autor añade también las señales de un ZED-F9
(`GSIG`), cada una por separado, en la consola y en la pestaña GNSS del tuner,
mantiene el túnel GPS abierto hasta `T 0`, reproduce la animación de arranque
del tuner en la mitad de tiempo y da a cada sensor su propia fila en la pantalla
de arranque del TFT. Publicado en el build 77.

Build 74, `GPSDO v1.10.74rt`, corrige en v1.10 la comprobación del receptor tras
un reinicio: después de un `GR`, y después de configurar de nuevo un receptor
que se había reiniciado solo, un LEA-6T o un LEA-M8T que volvía navegando se
tomaba por uno en Time Mode y no recibía survey-in. La comprobación lee ahora el
NAV-STATUS del receptor, cosa que antes nunca llegaba a hacer a tiempo, y un
`GR` después de cambiar `SVT` o `SVA` inicia un survey-in también en un receptor
que conservó el Time Mode, como hace un ZED-F9T. La barra de estado del TFT
nombra la causa de un holdover automático, y las líneas del receptor empiezan
con su nombre en lugar de `LEA-T:`. El build 74 solo corrió en placas de prueba.

Build 73, `GPSDO v1.10.73rt`, lleva el trabajo del build 72 como v1.10. El
build 72 funcionó en placas de prueba como `GPSDO v1.09.72rt`; la v1.09 nunca se
publicó. El build 73 en sí cambia la versión, corrige una línea del informe de
`HM`, explica cómo poner un HC-06 a 57600, hace que los relojes LED digan qué
está en marcha y añade a los manuales dos chuletas: comandos, mensajes y LED, y
los pines de la BlackPill. Con la v1.10 el firmware entra en congelación de
funciones: desde ahora una versión corrige errores, ajusta los valores por
defecto y mantiene fiel la documentación.

Build 72: el algoritmo 11 se entera antes, en lock, de una excursión real de la
fase, y una lectura disparatada suelta sigue pasando sin dejar rastro. Lo
encontró Zsolt Zsiros. Y lo que este firmware no tenía de un equipo de tiempo
comercial: un holdover gobernado por un modelo aprendido en lock
(envejecimiento, presión del aire, temperatura) una vez que ha demostrado en la
placa que bate a un DAC congelado; los propios informes de integridad del
receptor, que pueden iniciar un holdover; y sus máscaras y retardos, ajustables
desde la línea de comandos en un LEA-6T, un M8T o un ZED-F9T, y sus
constelaciones en un M8T o un ZED-F9T. Los límites del survey-in pueden fijarse
en marcha, el receptor reiniciarse y volver a configurarse desde la consola, y
el tuner tiene una pestaña GNSS, sus pestañas en filas y un tema oscuro en
Windows 10. A un receptor que pierde sus ajustes por sí solo se le vuelve a
configurar, un survey-in solo va a un receptor que lo admite, en el mensaje de
su propia generación, y el receptor se encuentra a cada velocidad estándar por
sus propios datos.

### Añadido (build 79)

- **`LC` toma la velocidad del barrido del contador.** La velocidad que
  convierte la pendiente de la rampa en los ns/V del detector se leía una sola
  vez, de la media de frecuencia de 100 s de los 110 s anteriores al armado:
  una ventana que no es el tránsito, con una resolución de 1 ns/s, ±8 % a los
  6 ns/s que busca `LC`. Ahora `LC` anota el contador en cada pulso del
  tránsito, y las propias cuentas dicen cuánto ha avanzado el barrido: la recta
  que pasa por ellas cuando el registro está completo y es recto, sus dos
  extremos cuando la recta no supera alguna comprobación, y la cifra de 100 s,
  como antes, cuando el registro tiene un hueco o un salto o el tránsito dura
  menos de un minuto. Una línea nueva dice cuál usó y cuánto daba la cifra de
  100 s. Una velocidad del contador cuenta como medida, así que una ejecución
  cuya velocidad antes del armado solo se había supuesto ya no termina en
  `WEAK` solo por eso. Del fork de Zsolt Zsiros (ZsZs73), con un límite más
  estricto para el paso de una cuenta de un
  segundo al siguiente: el del fork dejaba pasar como barrido un salto de dos
  cuentas en mitad de un tránsito, y en la prueba en el host eso movía la
  velocidad una quinta parte.
- **`LC` quita de la rampa el diente de sierra del receptor.** Cada muestra de
  la rampa es la tensión en un pulso que el receptor emitió con un desfase de
  hasta diez nanosegundos respecto al segundo verdadero, así que el momento del
  barrido que representa está desplazado otro tanto: a 6 ns/s, alrededor de un
  segundo y medio, hacia un lado u otro, al azar. Con `SAW 1`, una velocidad
  medida y qErr en al menos 9 de cada 10 muestras, `LC` empareja cada lectura con el qErr retenido para el mismo
  pulso, ajusta la rampa con esas muestras dos veces —tal como se leyeron, y
  sobre un eje de tiempo corregido con el qErr— y se queda con el ajuste
  corregido si deja menos dispersión alrededor de la curva. Una línea nueva
  dice cuál. Del fork de Zsolt Zsiros.
- **El algoritmo 13 toma en caliente el relevo de un 11 o un 12 enganchado.**
  Elegido mientras el algoritmo 11 o el 12 estaba enganchado, el filtro de
  Kalman arrancaba como al encender, sin saber nada: tomaba entera la primera
  lectura de fase, pero interpretaba el movimiento normal de los segundos
  siguientes como frecuencia —en el registro de Zsolt, 13,5 ns de fase se
  convirtieron en −12,7 ns/s— y el DAC perseguía después un error de
  frecuencia que el contador nunca tuvo. Ahora arranca de la fase de este
  segundo y de la frecuencia de 100 s del contador, que el lazo enganchado ya
  ha llenado, y se salta la espera de 100 s antes de usar esa frecuencia; desde
  el segundo siguiente funciona como desde cualquier otro estado. Sin media
  completa, o sin lectura de fase, el arranque es en frío, como antes, y lo
  mismo desde un lazo que no dio su paso en el pulso anterior, como tras un
  holdover, el modo de prueba o una calibración, cuando su veredicto y la
  media son anteriores al cambio. Del fork de Zsolt Zsiros.
- **El algoritmo 12 toma el relevo de un 11 o un 13 enganchado sin armar el
  divisor.** Un arranque del algoritmo 12 arma el picDIV una vez si la fase que
  encuentra está más allá del umbral de adquisición (`acq_thresh`, 100 ns por
  defecto), para referenciar el divisor de nuevo. Al tomar el relevo de un lazo
  que estaba enganchado, ahora conserva el divisor que dejó ese lazo, que ya
  está referenciado: un armado nuevo solo daría un aterrizaje nuevo que el lazo
  tendría que corregir. Solo un lazo que dio su paso en el pulso anterior
  entrega en caliente, y cualquier otro reinicio —`CT`, `C`, el puente de
  rango— es en frío, como antes. Del fork de Zsolt Zsiros.
- **El tuner se conecta a través de la red.** La casilla del puerto acepta,
  además del nombre de un puerto, una URL: `socket://host:port` para un puerto
  serie que ser2net (u otro servidor parecido, como un puente serie en un
  módulo ESP cableado donde va el HC-06) comparte como TCP en bruto, y
  `rfc2217://host:port` para uno compartido con RFC 2217. La última entrada de
  la lista de puertos, **Network port (ser2net, ESP bridge)…**, pide el host,
  el puerto TCP y el protocolo, y un puerto de red con el que ya se conectó una
  vez aparece desde entonces en la lista, el más reciente primero. Del fork de
  Zsolt Zsiros; la entrada de la lista y los puertos recordados son de este
  build.
- **Los segundos que el contador no pudo usar ya no son un hueco mudo.** Un
  informe sale solo por un segundo en el que TIM2 contó 10 MHz con 500 de
  margen, así que una racha de segundos en que no fue así —faltó un pulso, o
  los 10 MHz a la entrada del contador— solo se notaba en el registro como
  informes ausentes. El primer informe tras una racha así lleva ahora delante
  una línea `PPS: … not counted since the last report` con las cuentas de los
  intervalos y su duración según el reloj del MCU: un intervalo de unos
  6000 ms y 60 000 000 cuentas son cinco pulsos que faltaron; varios de unos
  1000 ms con cuentas cercanas a cero: faltó la señal de 10 MHz. Solo en el
  informe legible (`RH`); `RD` lo leen programas. Lo motivaron dos
  huecos de cinco segundos en un registro de una noche del V3 del autor, cada
  uno justo antes de que el detector se saturara y hubiera que armar de nuevo
  el divisor.
- **Un build sin printf de coma flotante lo dice al arrancar.** Compilado sin
  Tools → C Runtime Library → Newlib Nano + Float Printf/Scanf, el firmware
  funciona y su informe parece correcto, porque compone sus propios números,
  pero las respuestas que imprimen números con printf —`LB`, `CS`,
  `KR`/`KQ`, el informe del filtro de Kalman— salen con huecos donde deberían
  ir los números. Al arrancar, el firmware prueba ahora una conversión y, si
  falla, imprime `WARNING: built without float printf` con el ajuste que hay
  que cambiar. Lo encontró Dan Wiering, cuyo `LB` imprimía columnas vacías.

### Corregido (build 79)

- **El `qErr` del informe es aquel con el que se corrigió la lectura.** A
  `dph` se le quita el diente de sierra del receptor con el qErr retenido para
  su propio pulso, pero el `qErr` impreso a su lado era el más reciente del
  receptor, y el TIM-TP del pulso siguiente suele llegar antes de que salga el
  informe: la columna iba entonces un pulso por delante de la fase de al lado,
  y un registro en el que ambas no casan no se puede comprobar. Se vio en
  registros del V3 del autor y de la placa de Dan Wiering. Ahora es el
  retenido. Sin el detector no hay retención, y se imprime el más reciente,
  como antes.
- **`LC` conserva la pendiente del anclaje que la rampa tiene de verdad.** En
  la rampa del detector la pendiente en ns/V crece hacia arriba, así que la
  del anclaje queda por debajo de la media del tránsito solo cuando el
  tránsito va mucho más allá del anclaje. Uno que termina poco por encima —en
  una rampa más lenta, desde un aterrizaje bajo— tiene la pendiente del
  anclaje por encima de la media, y `LC` lo tomaba por un ajuste que no había
  convergido y se quedaba con la media. Visto en la V3 de Dan Wiering después
  de llevar el condensador de retención al pin PA1: el registro de su `LC`
  es, muestra a muestra, una sola rampa (Vsat 3,04 V, τ 1,47 µs, un tránsito
  de 0,98 a 2,43 V en los 300 s), en la que la pendiente del
  anclaje, 1339,5 ns/V, es 1,14 veces la media, 1172,6; así que los ns/V del
  detector se tomaban un 12 % bajos, en cada ejecución. El límite es ahora lo
  que da la rampa sobre la banda barrida de verdad, con un 20 % de margen, y
  nunca por debajo de la media: una pendiente que pasaba antes pasa ahora, y
  una la mitad mayor que la de la rampa se sigue rechazando, el fallo para el
  que el build 45 añadió la comprobación. Cuando se conserva una pendiente por
  encima de la media, `LC` lo dice en una línea propia.
- **Las casillas de límites del algoritmo 12 del tuner son la tabla
  configurada.** Desde el build 78 el firmware tiene dos tablas: la
  configurada, que fija `MLP` y usa `MF 1`, y una automática con `MF 0`, `2`
  y `3`. El tuner llenaba sus casillas con `ML` al conectar —la tabla en uso,
  o sea la automática— y con `MLP n` en Read all, así que las casillas podían
  mostrar cualquiera de las dos, y Send limits justo después de conectar
  copiaba los valores automáticos en la tabla configurada. Ahora las casillas
  se leen con `MLP 0`…`MLP 10`, al conectar igual que en Read all, y las filas
  de `ML` no llenan nada; la lectura al conectar tarda unos 1,5 s más.
  Prometido en la revisión del PR #4 de Zsolt Zsiros.
- **El total acumulado del informe RD se imprime bien.** La cuarta columna del
  informe con tabuladores, el total de ciclos de 10 MHz del contador, se
  imprimía como la palabra alta y la baja de 32 bits una junto a otra:
  hi · 10^10 + lo en lugar de hi · 2^32 + lo. Bien solo por debajo de 2^32, y
  el total lo pasa unos siete minutos después del arranque; desde entonces
  saltaba 5 705 032 704 en cada desbordamiento de TIM2, cada 429,5 s.
  Encontrado en el registro del `LC` de Dan Wiering. Solo la impresión estaba
  mal: el propio contador, y todo lo que se apoya en él, incluida la velocidad
  del barrido de `LC` tomada del contador, nunca lo estuvo. En un registro
  antiguo el valor real es ⌊x / 10^10⌋ · 2^32 + (x mod 10^10) (manual, 6).

### Cambiado (build 79)

- **Las líneas de `LC` dicen más.** Durante el tránsito cada línea
  `LC: t=… V=… n=…` termina con ` q=…`, el qErr del pulso, cuando la lectura lo
  tiene, para poder ajustar de nuevo un registro fuera de la placa; la línea
  `Vsat` termina con la dispersión del ajuste alrededor de la curva, en mV.
- **La descarga del detector llega más tarde de lo que decía su comentario.**
  El comentario de la lectura del detector situaba la descarga de PA1 unos
  0,2 ms después del flanco; en el osciloscopio de Dan Wiering llega 0,65–0,88
  ms después, una vez hechos la lectura y su ajuste. Solo cambia el comentario.
- **La resolución de problemas del manual** dice que un build sin printf de
  coma flotante imprime también huecos, no solo `?` o basura, donde deberían ir
  los números, y nombra el aviso al arrancar.
- **Una búsqueda de ruido en el manual (10.2).** Cómo encontró Dan Wiering por
  dónde entraban en el detector de su V3 los picos y el patrón de una de cada
  tres muestras —por la pista hacia PA1, atacada a través de unos cientos de
  ohmios y con solo los picofaradios del pin en su extremo— y qué los quitó:
  1 nF de PA1 al pin de masa de la Black Pill, junto a los pines —mejor aún, el
  propio condensador de retención del detector llevado al pin, con el que no se
  descarta ninguna muestra—, y luego `LC` de nuevo. También de su búsqueda:
  conectar todos los pines de masa del módulo. Resumido con su permiso; el 3.3
  y la tabla de resolución de problemas remiten a ello. En la V3 del autor el
  mismo 1 nF en PA1 bajó el ruido de fase con el lazo enganchado de 6,4 a
  1,4 ns. Con el condensador en el pin, puentear la resistencia en serie deja
  solo la de 1 kΩ del detector: la rampa es un 45 % más empinada (de 1340 a 924
  ns/V en la V3 de Dan), y en la placa del autor el ruido de una lectura de un
  segundo al siguiente bajó una cuarta parte.
- **Los botones junto a la línea de órdenes del tuner** son `H`, `RP` y `RR`:
  la lista de órdenes del firmware, y el informe pausado y reanudado, para que
  una respuesta larga se lea sin líneas del informe entre las suyas. `LL`,
  `FA`, `SAW` y `WU`, que estaban ahí hasta ahora, se leen en sus pestañas o se
  escriben.
- **Dos retoques al PR #4 de Zsolt Zsiros y uno a su PR #5**, acordados en sus
  revisiones. Los límites por defecto del algoritmo 12 se escriben una sola
  vez (`MLACC_DEFAULT_LIMITS`) y de ellos parten las dos tablas, la
  configurada y la automática, así que no pueden separarse; los valores son
  los del build 78. `MLP n v` responde como `MLP n`: `configured lim[n]=…ns
  (… units over …s)`. Y `SW` conserva la cifra del reloj del MCU de su última
  ventana completa de 1024 s cuando falta un pulso o se atiende tarde: la
  ventana empieza de nuevo, pero `SW` ya no dice `measuring` durante los 17
  minutos siguientes; hasta el build 78 bastaba un pulso atendido 300 ms
  tarde, con la tarea de frecuencia retenida por un borrado de la flash.

### Verificación (build 79)

- `lcmaths_test` (nuevo, en `tools/hosttests`) ejecuta los cálculos nuevos de
  `LC`, extraídos de `gpsdo_control.cpp` tal como están, sobre registros del
  contador hechos como los hace TIM2 y sobre rampas RC leídas como las lee la
  placa. En un tránsito limpio de 250 s la velocidad de la recta queda como
  mucho a 0,077 ns/s de la verdadera, la de los extremos a 0,33 ns/s, y la media
  de 100 s que usaba el build 78 a 0,89 ns/s. Un segundo perdido de vez en
  cuando no estropea la recta; la falta de uno de cada diez segundos, un hueco
  de cinco segundos, un salto de dos cuentas en cualquier sentido, una cuenta
  no leída en un pulso validado, una velocidad que cambia a mitad y un
  tránsito demasiado corto para la recta se rechazan o pasan a la cifra de
  reserva como deben. La rampa ajustada tal como se leyó es el ajuste del
  build 78 bit a bit en las 30 rampas; con el diente de sierra quitado, la
  dispersión baja de 7,7 a 1,1 mV de media, y es menor en las 60. En un
  tránsito descendente, con el intervalo acortándose, baja de 8,4 a 1,1 mV, y
  con el signo de la velocidad al revés se duplicaría, hasta 16,8.
- `switch.sh` (nuevo, junto a `disturb.sh`) cambia de algoritmo en t = 20 000 s
  sobre la planta de la noche del 29.09 (`LOOPSIM_SWITCH`, nuevo en `loopsim`),
  con tres semillas por cambio, e informa de los diez minutos siguientes. De un
  11 enganchado al 13, el mayor movimiento del DAC es de 10,6–21,3 LSB frente a
  19,5–46,4 en el build 78, y la peor fase de 2,0–2,2 ns frente a 2,0–4,1; de un
  12 enganchado al 13, 10,7–22,2 LSB frente a 25,4–47,7, y 2,9–7,2 ns frente a
  2,9–9,2. Los cambios al 12 salen iguales en ambos builds: los lazos entregan
  una fase muy dentro del umbral de adquisición, donde el build 78 tampoco
  armaba.
- `tuner_url_test.py` (nuevo) ejecuta el hilo del puerto serie del tuner,
  extraído de `gpsdo_tuner.py`, sobre puertos simulados: `socket://` y
  `rfc2217://` se abren con el manejo de URL de pyserial, el nombre de un
  puerto como antes, por cada uno vuelve la línea de la placa y sale una
  orden, y una URL que pyserial rechaza o un puente que no está terminan en
  `disconnected` con el motivo. Las funciones auxiliares de la lista de
  puertos forman cada URL con lo que se dio en el cuadro de diálogo —también
  con un host escrito como host:port y con direcciones IPv6—, rechazan lo que
  no sirve, recuerdan los puertos con los que se conectó, el más reciente
  primero y cada uno una vez, y dan URL que el propio analizador de pyserial
  lee igual: 55 comprobaciones. La lista y el cuadro de diálogo se probaron en
  el propio tuner, con Qt sin pantalla.
- `lcmaths_test` tiene 14 comprobaciones más, para el límite de la pendiente
  del anclaje. En 24 rampas como la de Dan Wiering, seis de ellas
  descendentes, la pendiente ajustada queda a menos del 3 % de la de la
  propia rampa, está por encima de la media del tránsito en las 24 —donde el
  build 78 la rechazaba— y el límite la conserva en las 24, mientras sigue
  rechazando una la mitad mayor que la de la rampa. En un tránsito que va
  mucho más allá del anclaje el límite es la media, bit a bit, y sin Vsat por
  encima de la banda, o sin Vsat, también es la media. Sobre las muestras del
  registro del propio `LC` de Dan, las matemáticas del build 79 dan el límite
  en 1569 ns/V y conservan su pendiente; el contador de ese registro da la
  velocidad del barrido en 6,003 ns/s, frente a los 6,00 que usó LC.
- `uptime_test` (en `tools/`) sigue la cifra del reloj del MCU tras un pulso
  perdido y tras uno atendido 300 ms tarde: no desaparece, cuando con el
  código del build 78 desaparecía 1024 y 1023 s, y queda a menos de 2 ppm de
  la verdad todo el tiempo.
- `report_test` cubre también el `su64()` del informe: once valores, entre
  ellos 2^32 y 2^64 − 1, escritos como los escribe el propio `%llu` del host,
  y un segundo a través de un desbordamiento de TIM2 leído como 10 000 000
  cuentas. El `su64()` del build 78 acierta 4 de los 11.
- `tuner_limits_test.py` (nuevo) ejecuta el lector de las casillas de límites
  del tuner sobre líneas hechas con los formatos del propio firmware: la
  respuesta de `MLP` llena su casilla —la de este build y la de antes del build
  78—, las filas de `ML` se toman y no llenan nada, las demás líneas se dejan
  en paz, y la lectura al conectar pide `MLP 0`…`MLP 10`, no `ML`:
  30 comprobaciones. Probado también en el propio tuner, con Qt sin pantalla.
- La simulación del lazo de cada algoritmo por separado no cambia ni un bit, y
  tampoco `algoswitch`; la del algoritmo 12 en la noche del 27.09 da lo mismo
  antes y después de escribir una sola vez los límites por defecto.
- `spansim`, `livestore` y `railwatch` vuelven a enlazar: les faltaban cuatro
  variables globales que añadieron builds anteriores.
- Todas las configuraciones compilan limpias en la comprobación del host; las
  30 baterías de pruebas en el host pasan.
- Revisado antes de salir, el código y los documentos cada uno por su lado.
  La revisión encontró el búfer de 176 bytes de la línea nueva en la pila de
  la tarea de la pantalla —el marco al que veinte bytes ya tumbaron una vez—,
  ahora estático, así que ese marco no es mayor que en el build 78; un
  veredicto de enganche que tras un holdover, el modo de prueba o una
  calibración podía ser anterior al cambio: el relevo es ahora en caliente
  solo desde un lazo que dio su paso en el pulso anterior; y los barridos de
  Vsat de `LC` —de hasta segundos cada uno en una rampa que se queda baja, con
  prioridad mayor que la tarea del GPS—, tres donde el build 78 hacía uno:
  ahora uno menos cuando cada muestra tiene su qErr, con una pausa entre
  ellos. La memoria estática crece unos 3 KB, sobre todo por el registro del
  contador de `LC` y el qErr de sus lecturas, y el marco más profundo de la
  tarea de control en `LC`, unos 120 bytes, con holgura dentro de su pila.

### Corregido (build 78)

- **El algoritmo 12 ya no ajusta la frecuencia con un recuento viejo.** El
  ajuste por TIM2 corrige la frecuencia con la media de 100 s del contador,
  y tras un paso del control — una corrección, un cruce por cero, un paso del
  FLL, la rampa del modo tranquilo — esa media aún contiene hasta 100
  segundos anteriores a él. El ajuste corregía entonces otra vez lo que el
  paso ya había corregido. En simulación, con un lazo ya asentado, un salto
  de fase de 500 ns tardaba hasta 8 horas y 83 armados del picDIV en volver a
  asentarse, y un salto de 0,05–0,13 Hz en lo que necesita el oscilador, de
  6 minutos a más de 7 horas, y una vez nunca en las 13 horas que le quedaban
  a la ejecución. El ajuste espera ahora 101 s tras el último paso, para que
  su media contenga solo segundos posteriores. Lo encontró y corrigió Zsolt
  Zsiros (pull request #3).
- **La tabla de límites del algoritmo 12 conserva lo que fija `MLP`.** Con
  los límites de la fórmula con sigma (`MF 0`, `MF 2`) o del ajuste a la
  medida (`MF 3`), cada recálculo escribía la tabla automática en la que fija
  `MLP` y guarda `ES ALGO`: un valor fijado con `MLP` duraba cinco minutos
  como mucho, `ES ALGO` guardaba los valores automáticos como si se hubieran
  fijado a mano, y `MF 1` daba luego la última tabla automática en lugar de
  la guardada — así que el consejo del manual para un emplazamiento ruidoso,
  `MF 1` para la tabla holgada de Alan, no la recuperaba. Las tablas
  automáticas viven ahora en la RAM y parten de los valores por defecto
  originales; `MLP` y `ES ALGO` tratan solo con la tabla guardada, y `MF 1`
  la usa. `ML` muestra la tabla en uso (`effective`) y `MLP n` la guardada
  (`configured`). Una tabla guardada por un build anterior se toma como la
  guardada; si se guardó con los límites de la fórmula o del ajuste,
  contiene sus valores, y el manual (Parte 4.5) explica cómo recuperar la de
  Alan. Lo encontró y corrigió Zsolt Zsiros (pull request #4).
- **La lectura del reloj del MCU sobrevive a un pulso PPS perdido.** `SW`
  da el reloj del MCU frente al GPS a partir de 1024 pulsos, contados como
  1024 segundos; un pulso perdido dentro de esa ventana la convertía en 1025,
  y la lectura salía unos 977 ppm alta: +1135 ppm para un reloj que adelanta
  159 ppm. Un pulso que no llega entre 0,9 y 1,1 s después del anterior
  reinicia ahora la ventana, y hasta que se cierra una ventana limpia `SW`
  dice `measuring`. Lo encontró y corrigió Zsolt Zsiros (pull request #5).

### Cambiado (build 78)

- **La ayuda del tuner dice qué tabla fija `MLP`** — la guardada, la que usa
  `MF 1` y guarda `ES ALGO` — y que `ML` muestra la que está en uso.

### Verificación (build 78)

- `disturb.sh` (nuevo, junto a `coldstart.sh`) saca de su sitio un
  algoritmo 12 ya asentado — un salto de fase de ±500 o ±1000 ns, o un salto
  de ±150 o ±400 LSB en lo que necesita el oscilador (`LOOPSIM_JUMP`,
  `LOOPSIM_FSTEP`, nuevos en `loopsim`) — en la planta del 27.09, con el
  contador modelado tal como cuenta. El código del build 77 vuelve a
  asentarse tras 34 s a 8 horas, con hasta 134 armados del picDIV, y en una
  ejecución nunca; el del build 78, tras 33–58 s desde un salto de fase y
  26–56 minutos desde un salto de frecuencia, con tres armados como mucho.
  La noche tranquila no cambia ni un dígito, y tampoco las tablas de
  `run.sh`, cuyo contador nunca deja actuar al ajuste.
- El precio se paga en un arranque en frío cerca del punto de trabajo:
  `coldstart.sh` con `COLDSTART_ALGO=12` asienta todos los arranques, pero
  dentro de ±3000 LSB la mediana tarda 21 minutos frente a 9 (el más largo,
  65 frente a 21), porque un lazo que no deja de dar pasos deja al ajuste
  esperando. Desde ±6000 LSB es más rápido que antes: 11 minutos frente
  a 34, el más largo 36 minutos frente a 3,7 horas, y tres armados como
  mucho frente a 59.
- Una reproducción de la noche del 27.09 con `MF 0` y con `MF 3` deja en el
  build 78 la tabla guardada con los valores de Alan, mientras el lazo
  funciona con la misma tabla automática que en el build 77; en el build 77
  la tabla automática la había sustituido.
- `uptime_test` vuelve a funcionar con `tools/` junto al sketch y comprueba
  un pulso perdido: el código del build 77 publica +1135 ppm para un reloj
  que adelanta 159 ppm, el del build 78 nunca se desvía más de 2 ppm.
- Todas las configuraciones compilan limpias en el hostcheck; pasan todos
  los conjuntos de pruebas de host (27).

### Cambiado (build 77)

- **La TFT muestra la precisión del survey en milímetros por debajo de un
  metro.** El banner la redondeaba a metros enteros, así que un survey largo
  que había bajado a unos centímetros mostraba `Survey 76020s +/-0m`; por
  debajo de un metro muestra ahora, por ejemplo, `Survey 76020s +/-67mm`. Las
  pantallas de 16 y 20 columnas siguen en metros enteros: no tienen sitio. A
  petición del autor.

### Verificación (build 77)

- Todas las configuraciones compilan limpias en el hostcheck; pasan todos los
  conjuntos de pruebas de host (27).

### Corregido (build 76)

- **GSIG ya no activa SBAS.** La señal L1 de cada sistema sigue activa con
  cualquier ajuste de GSIG, y el build 75 contaba L1C/A de SBAS entre ellas,
  así que cualquier ajuste de GSIG activaba SBAS — también en un ZED-F9T, que
  viene con él desactivado. L1C/A de SBAS y L1S de QZSS, que complementan a
  las demás, ahora solo se envían si se nombran; si no, quedan como las tiene
  el receptor. Reportado por Dan Wiering.
- **Un GSIG rechazado muestra lo que llegó a la placa.** Bajo la lista de
  nombres imprime ahora el argumento tal como llegó, con cada byte fuera del
  ASCII simple escrito como `\xNN` — una comilla copiada de un correo, por
  ejemplo. Reportado por Dan Wiering.
- **La pestaña GNSS del tuner ya no conserva L1C/A de SBAS.** Sus casillas
  mostraban L1C/A de SBAS como una L1 siempre activa; ahora es una casilla
  como L1S de QZSS, que solo se envía si se marca, y la pestaña envía entonces
  `SBAS_L1CA`. Reportado por Dan Wiering.
- **GI ya no da al survey 0.000 m antes de que el receptor diga nada.** Justo
  después de `GR` la línea del survey decía `surveying, 0 s, 0.000 m`, que
  parece una precisión perfecta; hasta el primer NAV-SVIN dice ahora
  `no accuracy from the receiver yet`. Reportado por Dan Wiering.

### Cambiado (build 76)

- **El número de satélites pasa de 12 en un u-blox.** El campo de satélites
  usados de GGA se detiene en 12 en un receptor u-blox — el antiguo 00-12 de
  NMEA —, mientras que un M8T o un F9T suele usar muchos más. El receptor
  envía ahora también UBX-NAV-PVT, cuyo número no tiene ese límite, y cuando
  GGA dice 12 las pantallas y la línea de estado muestran el de NAV-PVT, si
  tiene menos de 3 s. Con menos satélites, o con un receptor sin NAV-PVT (un
  u-blox 6, otra marca), queda el número de GGA, así que una antena perdida
  sigue mostrando 0 al instante. A petición de Dan Wiering.

### Verificación (build 76)

- Todas las configuraciones compilan limpias en el hostcheck; pasan todos los
  conjuntos de pruebas de host (27).

### Añadido (build 75)

- **Las señales de un ZED-F9 (`GSIG`), cada una por separado.** `GNSS` elige
  las constelaciones; un F9 sigue además las señales de cada una en dos
  bandas, y no se podían elegir. `GSIG L1` deja solo la señal L1 de cada
  sistema, `GSIG L1L2` añade la banda L2 — L2C de GPS y QZSS, E5b de Galileo,
  B2I de BeiDou, L2OF de GLONASS — y `GSIG L1L5` la banda L5 de un F9 L1/L5;
  las señales también pueden nombrarse una a una, como las lista `GI`
  (`GSIG GPS L2C, GAL E5B`), entre ellas L1S de QZSS. La señal L1 de cada
  sistema se conserva siempre. El firmware lee qué claves de señal tiene el
  receptor, banda a banda, escribe solo esas, y no escribe nada cuando nada
  difiere: cualquier cambio reinicia el subsistema GNSS del receptor.
  `GSIG OFF` le devuelve lo que tenía. `GI` muestra el ajuste, lo que el
  receptor sigue y lo que tiene pero no sigue. El ajuste se guarda con el
  grupo del receptor (`ES GNSS`; el bloque de ajustes crece de 428 a
  432 bytes) y se envía de nuevo en cada arranque y tras un `GR`; a un u-blox
  6, 7 u 8, que no tiene esas claves, no se le envía ninguna. La pestaña GNSS
  del tuner tiene una casilla para cada señal, abierta solo si el módulo la
  tiene. A petición del autor.

### Corregido (build 75)

- **El survey-in de un ZED-F9T se lee donde lo pone su mensaje.** NAV-SVIN, el
  estado del survey que informa un ZED-F9T, empieza con un byte de versión y
  tres bytes reservados, y el firmware lo leía como si no estuvieran: tomaba
  el tiempo de la semana por la duración del survey, parte de la posición
  media por su precisión y el byte bajo del número de observaciones — casi
  nunca 0 — por `valid`. La mayoría de las respuestas llegaban con la
  siguiente solución de navegación del receptor, cuando el firmware ya había
  dejado de esperar, y se leían las de TIM-SVIN, así que las líneas del survey
  parecían correctas. La primera respuesta NAV-SVIN que llegaba a tiempo
  terminaba el survey (`survey-in complete (valid flag)`) mientras el receptor
  seguía con él en modo de navegación, y `GI` decía
  `now: no survey under way - navigation mode`: un survey a `SVT 86400`
  terminaba a los pocos minutos. Al arrancar, la misma respuesta podía dar
  `already in Time Mode from an earlier survey` para un receptor en modo de
  navegación, con una duración de unos 380 millones de segundos. Los campos se
  leen ahora en su sitio, y solo de una respuesta entera de 40 bytes. Un
  LEA-6T o un LEA-M8T responde a TIM-SVIN y no se veía afectado. Reportado por
  Dan Wiering.
- **El estado del survey-in se espera hasta que llega, y entretanto no se
  pierde nada más.** Un receptor responde a TIM-SVIN y NAV-SVIN con su
  siguiente solución de navegación, hasta un segundo después de la pregunta, y
  el firmware esperaba medio segundo: una pregunta en la primera mitad de un
  segundo se quedaba sin respuesta, y el punto del segundo en que caen las
  preguntas se mueve solo unos ms por segundo. Un LEA-M8T, al que solo se
  pregunta TIM-SVIN, podía quedarse minutos sin respuesta — al arrancar, una
  vez 242 s — y tras un `GR` en la placa del autor no recibió ninguna: tras 30
  preguntas el firmware decía `no TIM-SVIN/NAV-SVIN response` y dejaba sin
  vigilar el survey en curso. Y mientras una pregunta esperaba, al resto del
  firmware solo pasaba el NMEA: un TIM-TP que llegaba entretanto se perdía, y
  con él la corrección del diente de sierra — en un ZED-F9T, al que se
  pregunta dos veces por segundo, durante todo el survey (`qErr=(wait)` en 583
  de 587 líneas de estado). Las preguntas esperan ahora hasta 1,5 s, cada byte
  leído entretanto pasa a los lectores de NMEA, TIM-TP e integridad, y la
  siguiente pregunta va medio segundo después de una respuesta, para que la
  tarea del GPS no se quede esperando. Visto en el LEA-M8T del autor y en el
  registro de Dan Wiering.
- **Los segundos de un survey siguen contando tras 65535.** El firmware los
  guardaba en 16 bits, y `SVT` llega a 86400 s: pasadas 18,2 horas, el tiempo
  de un survey en las pantallas y en `GI` volvía a empezar desde 0. Ahora se
  guardan en 32 bits.
- **Las primeras respuestas tras un survey-in nuevo ya no lo terminan con las
  banderas del anterior.** Un receptor puede conservar los números de un
  survey terminado a través de un reinicio, y sus primeras respuestas tras
  enviar un survey nuevo podían llevarlos aún: `valid=1`, la duración y la
  precisión antiguas. El monitor lo tomaría por el final del nuevo survey y
  pararía, mientras el receptor seguiría con el survey-in en modo de
  navegación. Esas banderas y esos números cuentan ahora solo cuando el nuevo
  survey se ha visto en curso (activo, aún no válido), o cuando el NMEA desde
  el inicio muestra Time Mode; tras 60 respuestas sin lo uno ni lo otro, el
  firmware lo dice en la línea del receptor
  `no new survey-in under way - only the last one's flags`. Encontrado en
  simulación como primera explicación del informe de Dan Wiering, antes de dar
  con el fallo de NAV-SVIN de arriba.
- **Las casillas de sistemas del tuner muestran los sistemas propios del
  módulo.** Con los sistemas dejados al módulo (`GNSS OFF`) la pestaña GNSS
  marcaba solo GPS, usara el módulo lo que usara: el M8T del autor, con GPS y
  QZSS, parecía tener solo GPS. Las casillas siguen ahora los sistemas que
  según `GI` usa el módulo. Reportado por el autor.
- **La línea de comandos ya no lee el USB del túnel GPS.** Con el túnel
  abierto, en una placa sin Bluetooth y en una con USB y Bluetooth en
  paralelo, la línea de comandos seguía leyendo el USB junto al túnel: podía
  quitar bytes del flujo de u-center, y un CR entre ellos ejecutaba como
  comando lo que venía antes, con su respuesta escrita en el flujo. Con los
  dos puertos, las líneas del firmware — salvo el informe de cada segundo —
  iban también al USB. Ahora la línea de comandos se aparta del USB mientras
  el túnel está abierto, y con los dos puertos todo va solo al Bluetooth.
  Encontrado al hacer `T 0`.
- **Cerrar el túnel GPS ya no parece una pérdida del fix.** Con el túnel
  abierto, las líneas del receptor van a u-center y el analizador no ve
  ninguna, pero el temporizador de posición de 10 s del firmware seguía
  corriendo: un túnel abierto más tiempo terminaba en
  `GPS fix lost — auto-holdover engaged`, y el lazo seguía en holdover hasta
  que el fix llevaba 10 s de vuelta. Con el túnel abierto hasta `T 0` ocurría
  tras cada sesión. Ahora el temporizador vuelve a empezar al cerrarse el
  túnel. Encontrado en el log del autor.
- **Los PDF ya no enlazan con archivos del ordenador que los generó.** Las
  líneas al principio de cada documento — sus otros idiomas, sus PDF, el
  inicio del proyecto, el README, el changelog, el manual del tuner — apuntan
  a los otros archivos por rutas relativas, y Chromium, al imprimir el PDF,
  convertía cada una en una ruta completa en el ordenador donde se ejecutaba
  (`file:///C:/Users/…`): para cualquier otro, esos enlaces no abrían nada.
  `md2pdf.py` conserva ahora el texto de esas líneas y omite sus enlaces; los
  enlaces web y los enlaces dentro de un documento se mantienen. A petición
  del autor.

### Cambiado (build 75)

- **La pantalla de arranque del TFT nombra el receptor.** Su lista del
  hardware decía `GPS   LEA timing (SVIN)` en todo build de temporización,
  también con un ZED-F9T. Ahora da el nombre del receptor tal como empiezan
  sus líneas — `GPS   ZED-F9T timing (SVIN)`, `GPS   u-blox 6 timing (SVIN)`
  —, con `navigation` para uno que no acepta survey-in, `(SVIN off)` con
  `SV 0` y `GPS   timing receiver (SVIN)` mientras el receptor no ha dicho qué
  es. Reportado por Dan Wiering.
- **La pestaña GNSS del tuner sigue un `GR` escrito en la caja de comandos.**
  Hasta el build 74 solo seguía los reinicios iniciados con sus botones: un
  `GR` escrito dejaba las líneas del receptor — qué es, qué informó, el
  survey-in — fuera del registro de la pestaña, y la línea de estado no decía
  nada de él. La primera línea del reinicio,
  `GR: restarting the receiver, … start`, inicia ahora el registro y la espera
  como los botones.
- **El túnel GPS sigue abierto hasta `T 0`.** `T` se cerraba solo tras 300 s,
  hiciera lo que hiciera u-center en ese momento. Ahora `T`, `T 1` o
  `T <baud>` lo abren y `T 0` lo cierra: por Bluetooth, o escrito en el propio
  túnel tras un segundo de pausa — la única vía en una placa cuya línea de
  comandos está en el USB. Las tramas de u-center nunca empiezan por `T`, así
  que su flujo nunca se retiene. `TUNNEL_TIMEOUT_SECS` ya no está en
  `gpsdo_config.h`. A petición del autor.
- **La animación de arranque es la del tuner, en la mitad de tiempo.** Las dos
  ondas aparecen, se acercan mientras toman el verde del enganche y quedan
  como un solo trazo — 4,5 s, donde el fundido, la convergencia, el halo y la
  pausa duraban unos 9 s. Los créditos se quedan, y la lista de hardware que
  sigue no cambia. A petición del autor.
- **La pantalla de arranque del TFT lista cada sensor.** Una fila decía
  `Sensors AHT/BMP/INA`, `[x]` si respondía cualquiera de ellos, y el LM75 no
  tenía ninguna. Cada sensor del build — AHT10/20, BMP280, INA219, LM75 —
  tiene ahora su propia fila, `[x]` si respondió y `[ ]` si no; la lista se
  desplaza. A petición del autor.

### Verificación (build 75)

- `gpsrestart_test` (589 comprobaciones): sus receptores responden ahora a
  TIM-SVIN y NAV-SVIN con su siguiente solución de navegación, NAV-SVIN en la
  disposición de u-blox (pyubx2 tiene la misma), y envían un TIM-TP con el
  NMEA de cada segundo. Escenarios nuevos siguen hasta el final el survey de
  un ZED-F9T, uno con cada respuesta a tiempo y otro hasta el `SVT 86400` de
  Dan, con sus segundos pasados los 65535, y reinician diez veces un LEA-M8T,
  cada vez con sus preguntas en otro punto del segundo; durante un segundo
  tras un cambio de `CFG-TMODE-MODE` un F9 responde con el resultado del
  último survey, y otro confirma el survey tras MODE 0 y no inicia ninguno.
  Con el firmware del build 74 fallan 39 de las comprobaciones: termina un
  survey a `SVT 86400` en menos de 10 minutos, como en la placa de Dan, al
  arrancar toma un ZED-F9T que navega por uno en Time Mode, renuncia a cinco
  de los diez survey del LEA-M8T tras 30 preguntas y no lee ningún TIM-TP
  durante los otros cinco. `svinboot_test` (42 comprobaciones) lee un TIM-SVIN
  que llega 980 ms después de su pregunta y pasa cada byte leído entretanto, y
  `tuner_gnss_test` lee la primera línea del reinicio como el tuner.
- `gnssglue_test` (232 comprobaciones) prueba las señales con un ZED-F9T L1/L2
  y uno L1/L5, cada uno con sus claves, que rechazan una petición con una
  clave que no tienen y una banda sin su señal L1: leídas banda a banda,
  escritas solo donde difieren, con la señal L1 de cada sistema conservada,
  `GSIG OFF` y un `GR` devolviendo al receptor lo suyo, y nada a un M8T; y las
  palabras de `GSIG` leídas de vuelta de cada lista que imprime `GI`.
  `ubxmon_test` (66 comprobaciones) contrasta las dieciséis claves de señal y
  sus bits con pyubx2, `tunnel_test` (31 comprobaciones) cierra el túnel con
  `T 0` escrito en él, también a mano, y con nada más — `T 1`, una `T`
  demasiado pronto, las tramas de u-center, una `T` y luego nada — y
  `tuner_gnss_test` (71 comprobaciones) lee las listas de señales partidas en
  dos líneas y ofrece solo las casillas que el módulo admite.
- La pantalla de arranque se compiló para los dos paneles con los cuatro
  sensores, y `-Wall -Wextra` no encuentra en los archivos cambiados nada que
  no encontrara en los del build 74.
- Los nueve PDF generados por `md2pdf.py` antes y después del cambio tienen
  las mismas páginas con el mismo texto; los nuevos conservan sus enlaces web,
  y cada manual sus 19 enlaces internos, y en ninguno queda un enlace `file:`.
- Pasan los 27 conjuntos de pruebas de host, y `hostcheck.sh` compila limpias
  las 20 configuraciones para el Cortex-M4.

### Corregido (build 74)

- **Tras un reinicio, el receptor se juzga por lo que dice después.** La
  comprobación que decide si un receptor de tiempo conservó el Time Mode a
  través de un reset — un `GR`, o la configuración tras un reinicio propio del
  receptor (build 72) — miraba también las banderas de la tarea GPS, y la
  tarea GPS no las refresca mientras ejecuta el reinicio: seguían diciendo
  Time Mode desde antes del reset, hasta 10 s. Así,
  `LEA-T: already in Time Mode (time-only fix) - not restarting it` siguió a
  cada `GR` en el LEA-6T y el LEA-M8T de Jaroslaw el 25.11, aunque ambos
  habían perdido el Time Mode que el firmware fija en su RAM
  (`survey valid=0`): el M8T siguió navegando hasta el final de la captura,
  con el ruido de fase del modo de navegación. La configuración tras un
  reinicio propio del receptor podía acabar igual, y el ZED-F9T de Dan
  imprimió la misma línea en su primer `GR` del 22.11 mientras hacía un
  survey-in por su cuenta, que `GI` no mostraba. Ahora la comprobación toma el
  Time Mode del NMEA solo de frases recibidas desde el reinicio, y vuelve a
  pedir NAV-STATUS, hasta cuatro veces, mientras el receptor aún no tiene fix.
  Reportado por Dan Wiering.
- **Por fin se lee NAV-STATUS.** Todas las capturas hasta el 25.11 — LEA-6T,
  LEA-M8T, NEO-6 y ZED-F9T, al arrancar y tras un `GR` — dicen
  `no fix status`: la respuesta llega con la siguiente solución de navegación
  del receptor, hasta un segundo después de la petición, y la comprobación le
  daba 500 ms, contados desde justo después de que la petición del survey-in
  se respondiera con la solución anterior. Ahora espera hasta 2 s y termina
  con la respuesta. Al arrancar, eso trae también el fix solo de tiempo: un
  receptor en Time Mode por una posición fijada en u-center, con las banderas
  del survey-in bajadas, lo conserva en vez de recibir un survey-in encima,
  como pretendía el build 72. El arranque tarda alrededor de medio segundo
  más.
- **Un `GR` después de cambiar `SVT` o `SVA` inicia un survey-in con ellos.**
  Un receptor que conserva el Time Mode a través del reset — el ZED-F9T de Dan
  lo hace — se quedaba con el survey-in que tenía, fueran cuales fueran los
  límites desde entonces: `SVT 86400` y un `GR` no le dieron un survey-in de
  24 horas, aunque `SVT` y `SVA` responden «GR restarts the receiver and
  starts one». El firmware guarda ahora los límites en que se apoya el Time
  Mode del receptor — los del último survey-in que inició, o los vigentes al
  arrancar — y un `GR` después de que cambie cualquiera de ellos inicia un
  survey-in con los nuevos y lo dice:
  `SVT / SVA have changed - a new survey-in to them`. A un F9 se le saca antes
  del Time Mode (`CFG-TMODE-MODE` 0): no se sabe si un `CFG-VALSET` que deja
  el modo en survey-in inicia uno nuevo. Un reinicio propio del receptor no lo
  hace: su Time Mode se conserva y los nuevos límites esperan al siguiente
  `GR`. Lo dice la respuesta de `GR`, y también la ayuda del tuner, su pestaña
  GNSS y su pregunta antes del reinicio. Reportado por Dan Wiering.

### Cambiado (build 74)

- **El TFT dice para qué es un holdover automático.** Hasta el build 73 su
  barra de estado decía `HOLDOVER (fix lost)` en todo holdover automático —
  también durante un `GR`, mientras la consola hablaba del reinicio del
  receptor. Ahora nombra la causa: `HOLDOVER (fix lost)`;
  `HOLDOVER (1PPS lost)`, con fix pero sin pulso durante 10 s;
  `HOLDOVER (integrity)`, un fallo de integridad GNSS elegido con `GI`;
  `HOLDOVER (GNSS restart)` mientras el receptor se reinicia o se configura de
  nuevo; y `HOLDOVER (fix back)` durante los 10 s de referencia limpia que lo
  terminan. Durante un reinicio la barra no lleva ` SURVEY` (` SV` en el panel
  de 320×240): no hay survey-in en marcha, y en el panel pequeño tampoco hay
  sitio.
- **Las líneas del receptor llevan su nombre.** Las líneas del firmware sobre
  el survey-in y el Time Mode del receptor empezaban por `LEA-T:` en todo
  receptor, también en un ZED-F9T. Ahora empiezan con el nombre del receptor
  tal como lo da `MON-VER`, sin el número de variante — `LEA-M8T:`,
  `ZED-F9T:`, `NEO-M8N:` —, o con su generación cuando no nombra el modelo,
  como un u-blox 6 (`u-blox 6:`), y con `GPS:` mientras no ha dicho qué es. La
  pestaña GNSS del tuner las sigue durante un reinicio, igual que `LEA-T:` de
  un firmware anterior.

### Verificación (build 74)

- El receptor simulado de `gpsrestart_test` responde a NAV-STATUS 900 ms
  después de la petición, como los receptores del 25.11, envía en Time Mode un
  GGA con fix y HDOP 99,99, y puede conservar el Time Mode a través de un
  reset, con un `CFG-VALSET` de F9 que no cambia nada cuando el survey-in
  llega a uno que ya está en él — la peor de las dos lecturas. Escenarios
  nuevos: un `GR` con las banderas de la tarea GPS en Time Mode en un LEA-6T y
  en un LEA-M8T que vuelven navegando; uno cuyo NAV-STATUS no llega nunca; el
  ZED-F9T de Dan a través de cuatro `GR` (los límites sin cambios, `SVT`
  cambiado y devuelto, `SVT` cambiado, su survey-in en curso); y un ZED-F9T
  que se reinicia solo con `SVT` cambiado. `lost_uptime` empieza ahora también
  con las banderas en Time Mode. Con el firmware del build 73 fallan
  22 comprobaciones, como en las capturas — `no fix status`, luego
  `already in Time Mode` y ningún survey-in; con el build 74 pasan las 548.
- `svinboot_test`: un NAV-STATUS que llega 950 ms o 1,8 s después de la
  petición se lee, pasados 2 s no; al arrancar, banderas del survey-in bajadas
  y un fix solo de tiempo un segundo después de la respuesta del survey-in: el
  Time Mode se conserva. 39 comprobaciones, 4 de las cuales fallan con el
  firmware del build 73.
- `holdover_test` comprueba la causa que recibe el TFT en cada holdover — el
  pulso, el fix, un fallo de `GI`, un `GR` y los 10 s de la vuelta:
  158 comprobaciones, 14 de las cuales fallan con el firmware del build 73,
  que no la da. `gpsrestart_test` comprueba el nombre del receptor en sus
  escenarios — `LEA-M8T:`, `u-blox 6:`, `ZED-F9T:`, `GPS:` sin respuesta a
  `MON-VER` — y que no quede ningún `LEA-T:`: en total 552 comprobaciones, 57
  de las cuales fallan con el firmware del build 73. `tuner_gnss_test`
  reconoce los nombres como el tuner (43 comprobaciones), y `redact_test` los
  deja como están.
- Pasan los 27 conjuntos de pruebas de host, y `hostcheck.sh` compila limpias
  las 20 configuraciones para el Cortex-M4.

### Añadido (build 73)

- **Cómo poner un HC-06 a 57600** (manual 1.7, una fila en la tabla de la
  Parte 10 y la sección de comandos de los README). La placa habla con el
  módulo Bluetooth a 57600 y un HC-06 sale de fábrica a 9600, lo que en el
  teléfono se ve como caracteres ilegibles; el manual daba los 57600, pero no
  cómo llevar el módulo a esa velocidad. Ahora sí: `AT` y luego `AT+BAUD7`,
  desde un adaptador USB-serie a 9600 con el módulo sin emparejar; los fines
  de línea que quieren los dos firmwares del HC-06; `AT+UART=57600,0,0` para
  un HC-05; y por qué el firmware se queda en 57600 (sus tiempos en ese
  puerto). Pregunta de Dan Wiering.
- **Una chuleta en los manuales: el Apéndice E.** Cada comando en una línea,
  con lo que conserva un cambio tras un reinicio — se guarda solo, lo guarda
  un grupo de `ES`, o nada; cada línea que la placa imprime por su cuenta — al
  arrancar, del receptor, en un holdover, de los lazos, las calibraciones y el
  puente de rango, y los fallos del firmware — con lo que significa y qué
  hacer; las respuestas que recibe un comando (guardado, sin guardar,
  rechazado, no en modo de prueba, desconocido); y lo que muestran el reloj
  LED y los dos LED de la placa. La Parte 7 remite a ella. Los mensajes son
  las palabras del propio firmware, en inglés en los tres manuales.
  `cheatsheet_test` mantiene la chuleta fiel al firmware: está en ella cada
  verbo que acepta la consola y nada más, los tres manuales dan los mismos
  comandos y mensajes, y cada mensaje citado es texto que imprime el
  firmware — un comando nuevo no pasa la prueba hasta que la chuleta lo tenga.
- **Una segunda chuleta: los pines de la BlackPill (Apéndice F).** Cada pin
  que usa el firmware, en los grupos en que se cablea una placa — el núcleo
  del diseño de André Balsa, el detector de fase y el picDIV, el AD5680, el
  TFT por SPI, las partes opcionales — con lo que ocupa la propia BlackPill,
  los pines que solo parecen libres y por qué, y lo que aún queda libre
  (ningún canal ADC). Sigue la lista de pines escrita en el foro como
  respuesta a la pregunta, comprobada con las fuentes. La sección 1.3 y la
  tabla de pines de los README remiten a ella, y `cheatsheet_test` la mantiene
  fiel al firmware: está en ella cada pin que asignan `gpsdo_config.h`,
  `gpsdo_dac_ext.h`, el TM1637 y Serial2, igual en los tres manuales. Pregunta
  de Erry (Erry74) en el foro EEVblog.

### Corregido (build 73)

- **`HM` atribuía toda interrupción de un holdover virtual a una pérdida del
  enganche ("by a lost lock")**, aunque lo interrumpe todo lo que detiene el
  aprendizaje: un holdover (también `MH`), el modo de prueba, una calibración,
  otro algoritmo. Un `MH` antes de que el modelo se ganara el holdover parecía
  una pérdida del enganche. La línea dice ahora
  `N cut short (lost lock, holdover, test or calibration)`, y 4.7 explica qué
  lo interrumpe; el contador en sí era correcto. `holdglue_test` comprueba que
  un `MH`, `TEST` y una calibración interrumpen uno cada uno y que el informe
  los nombra.
- **La ayuda del propio firmware (`H`) y los README daban `LTO` y `LTR` en
  cuentas de ADC.** Los dos toman voltios desde la v1.06 y rechazan una cuenta
  indicando la conversión; la ayuda y los README dicen ahora voltios. La ayuda
  del tuner ya no describe, bajo `RP / RR`, una pausa con la tecla ESC que el
  firmware no tiene: cuatro líneas que quedaban de un conmutador ya retirado.
  Y la Parte 3.1 ya no remite un fallo del firmware detectado a `RB`: tras un
  `configASSERT` la consola no responde, y solo el botón de reset o la
  alimentación devuelven la placa.
- **`KP`, `KI`, `KD` e `IL` dicen cómo conservar lo que fijan**, como siempre
  hicieron `BC`, `BS`, `NS` y los demás ajustes del lazo:
  `[not saved — run 'ES PID' to keep it]` tras un valor, y un valor fuera de
  rango se rechaza con
  `[not saved — value out of range; accepted range shown above]`. Hasta el
  build 72 imprimían el valor y nada más, aunque la Parte 7 dice que la
  respuesta nombra el grupo que conserva un cambio; ahora la Parte 7 lo dice
  también bajo la tabla. `testmode_test` ejecuta el código real en lugar de
  uno de sustitución: cada uno de los cuatro fijado, rechazado, leído y en
  modo de prueba.
- **El TM1637 de 6 dígitos muestra HH.MM.SS, no HH:MM:SS.** En el módulo del
  autor, que tiene un punto decimal en cada dígito y no tiene dos puntos,
  parpadean con los segundos los puntos tras las horas y los minutos (máscara
  `0b01010000`). El código era correcto; el manual (5.4), los README y dos
  comentarios hablaban de dos puntos, y el que acompaña a la máscara daba por
  buena la otra (`0b00100100`), siguiendo un ejemplo del encabezado de la
  biblioteca TM1637 incluida que contradice su propia tabla de bits. Los
  comentarios y el ejemplo están corregidos; en la pantalla no cambia nada.
- **Los README situaban la captura del 1PPS en TIM3.** Es TIM2 CH3 en PB10 —
  el temporizador al que el OCXO da reloj por PA15, por eso una captura da los
  ciclos de un segundo GPS — y TIM3 solo gobierna la retroiluminación. La
  tabla de pines, el recorrido del lazo y la sección del dither lo dicen
  ahora.
- **La referencia de las placas con AD5680 es un ADR4540 de 4,096 V.** El
  manual, `H` y la ayuda del tuner decían que en esas placas se fije
  `DV 5.00`, y los comentarios del código y los README nombraban un REF5045 de
  4,5 V. Ahora todos dicen ADR4540 y `DV 4.096`; un paso del DAC son 15,6 µV.
- **`GI` daba por desconocida la generación del receptor bajo las líneas que
  la indican.** En un receptor al que no se había escrito nada, la primera
  línea decía para siempre `receiver generation not known yet`: solo la
  decidían el ACK de un ajuste o la respuesta a CFG-VALGET, mientras MON-VER,
  dos líneas más abajo, decía hardware 00080000, protocolo 22.00: un M8. Ahora
  la decide MON-VER mientras no lo haga una respuesta: un u-blox 5 a M8 acepta
  los mensajes de la generación anterior, un F9 o un M10, CFG-VALSET. Un
  receptor de la generación anterior que rechaza un ajuste, como un u-blox 6
  que rechaza CFG-GNSS, ya no lo recibe otra vez como CFG-VALSET.
- **Las notas del anillo Flash seguían describiendo el anillo de la v0.96.**
  Lo conmutaban con `FR 1` / `FR 0` + `ES` — desde entonces una orden de solo
  lectura, y en PL y ES incluso un interruptor en tiempo de ejecución —,
  ponían el firmware en los sectores 0–5 (llega al sector 6), una línea de
  arranque que ya no existe, los tamaños de la v0.95 y un contador de borrados
  que sube tras borrar el sector desde fuera (vuelve a empezar en 1). Ahora
  describen la v1.10: sin interruptor, `CR YES` o el sector 7 borrado para
  volver a los valores por defecto, y los sectores 0–6 para borrar a mano
  conservando el anillo.

### Cambiado (build 73)

- **La versión es v1.10:** `PROGRAM_VERSION`, el `TOOL_VERSION` del tuner (el
  tuner lo avisa cuando encuentra una placa con v1.09 o v1.08), los títulos de
  los PDF y las líneas de versión de los manuales y los README. La nota de
  tamaño de los manuales (1.8) da el build 72 compilado el 20.11, unos 12 KB
  más que la cifra que tenía. Donde algo necesita el build 72 o posterior, el
  README del tuner y el propio tuner (cuando una placa no responde a `EB` o
  `EL`) dicen ahora las dos cosas: el build 72 o posterior, publicado como
  v1.10. Solo los archivos del sketch que cambia el build 73 dicen
  `Part of GPSDO v1.10.73rt`; los demás conservan el build que los cambió por
  última vez.
- **Los relojes LED dicen qué está en marcha** (TM1637 y HT16K33): el nombre
  del procedimiento en los tres primeros dígitos y, en el cuarto, el segmento
  giratorio que `CAL` tuvo siempre — `OuP` en el calentamiento del OCXO, `Sur`
  en el survey-in, `CAL` en `C`, `Ctu` en `CT`, `LC` en `LC`. Hasta el
  build 72 el calentamiento y el survey-in hacían correr una ola por todos los
  dígitos y toda calibración decía `CAL`. Ahora una sola función,
  `led_busy_frame()`, dibuja el cuadro para ambos relojes; un TM1637 de 6
  dígitos deja en blanco los dos últimos. `ledbusy_test` lee las cinco
  palabras con una fuente de siete segmentos propia y comprueba el segmento
  giratorio y cuál gana cuando corren dos.
- **Nueve PDF con un solo `make_pdf_manuals.cmd`.** `tools/md2pdf.py` genera
  ahora, junto a los manuales, el manual del tuner y las notas del anillo
  Flash, en los tres idiomas, sin una página por sección en esos dos cortos;
  cada uno enlaza sus PDF arriba, como los manuales. La lista coinciden /
  discrepan del manual del tuner pasó a ser dos párrafos: Python-Markdown
  imprimía como texto la línea de código anidada en ella.

### Al publicar (2026-11-24)

- **La v1.10 es una congelación de funciones.** Lo dice una nueva sección
  Status del `README.md` raíz, y en los README la hoja de ruta, en lugar de
  Planeado. En las placas del autor el algoritmo 13 mantiene la fase filtrada
  dentro de 1,3–1,7 ns rms respecto al pulso del GPS, y lo que queda lo fija
  el hardware, no la ley de control. Desde ahora una versión corrige errores,
  cada uno con una prueba que lo reproduce, ajusta los valores por defecto
  según mediciones y mantiene fiel la documentación; un algoritmo o una
  función nueva espera a una medición que muestre un límite que fije el propio
  firmware.
- **Los README seguían dando el DAC externo por planeado.** Su sección sobre
  él decía que activar `GPSDO_DAC_EXT` da un error de compilación porque el
  driver es un esqueleto, la nota del dither que el DAC y el dither se
  excluyen, y la hoja de ruta ponía el AD5680 en Planeado. Nada de eso es
  cierto desde la v1.06, que trajo el driver y la elección de ruta en tiempo
  de ejecución, `DAC PWM|DITH|EXT`; el manual ya lo decía. Los tres sitios
  describen ahora lo que hay, y la tabla de órdenes da a `DAC` su argumento.
- El registro de arranque de los manuales muestra el rótulo del build 73, 1.8
  su tamaño (346 224 bytes según el IDE, 346 712 según la placa) y el ejemplo
  de la barra de estado del manual del tuner es del build 73. El firmware es
  el build 73 compilado el 22.11 (CRC de la imagen 6BF4FFFE en la placa del
  autor).
- La tabla de husos horarios viene ahora de IANA 2026f, regenerada después de
  esa imagen con el botón Generate `gpsdo_tz_table.h` del tuner. Manitoba
  mantiene UTC-5 todo el año desde el 2026-11-01, así que America/Winnipeg,
  con Canada/Central y America/Rainy_River, usa EST5 en lugar de CST6CDT; con
  2026d su hora local iba una hora atrasada. Solo cambiaron los datos de la
  tabla.

### Añadido (build 72)

- **Holdover gobernado por un modelo aprendido (`HM`, algoritmos 10–13).**
  Hasta ahora un holdover en los algoritmos 10–13 congelaba el DAC (sólo el
  algoritmo 9 lo gobernaba, con su coeficiente de temperatura aprendido).
  Mientras el lazo está en lock, el
  firmware ajusta ahora, minuto a minuto, el código en el pin contra una recta
  de envejecimiento, la presión del BMP280 y una segunda entrada (`HM X`: por
  defecto la temperatura del BMP280, el AHT, el LM75, la corriente del horno
  del INA219, o ninguna), ambas a través de un retardo de primer orden
  (`HM TAU`, 120 min), por mínimos cuadrados con peso exponencial y una memoria
  de `HM MEM` horas (48): no se guarda ningún historial. En un holdover escribe
  el código que predice el modelo, una vez por minuto por la ruta fina, y
  traspasa cada movimiento al lazo en cuanto lo hace
  (`algo_holdover_rebase()`), para que al terminar el holdover los algoritmos
  10 y 11, cuyos objetivos son códigos absolutos, sigan desde ahí. Un término
  cuya entrada no se ha movido queda fuera; también — una vez que `CT` ha dado
  la ganancia por LSB — uno cuyo coeficiente supera lo que tiene cualquier
  oscilador (1e-8/día, 1e-9/hPa, 1e-8 por grado o por mA), y una segunda
  entrada que se ha movido como la presión (r² por encima de 0,99); un sensor
  ausente nunca se ajusta. La presión es la propia del BMP280, sin el
  desplazamiento de `PO`. Un minuto en el que una entrada salta (2 hPa, 2 °C,
  20 mA) no se usa, y durante media hora tras un holdover, mientras el lazo
  recupera el error de tiempo, no se aprende nada. Mover el puente del span u
  otra ruta del DAC reinicia el aprendizaje; `SP`, un barrido, una
  calibración, `HM 0`, otro algoritmo o una entrada que salta detienen el
  gobierno. La presión está porque es lo que dice el log del build
  71 de Dan Wiering que su OCXO sigue más de cerca: r = −0,90 con el código,
  −0,92 en la banda de 8–16 h (la marea atmosférica de 12 horas), unos
  −3…−6 LSB por hPa. En RAM: un reinicio vuelve a aprender.
- **Holdovers virtuales: las cifras de holdover propias de cada placa.** Cada
  3 h en lock, una vez aprendidas 24 h, un holdover en la sombra integra tanto
  la predicción del modelo como un DAC congelado frente al código que el lazo
  escribió de verdad, y anota el error de tiempo tras 2, 6, 12 y 24 h. `HM 1`
  (por defecto) gobierna un holdover real sólo cuando estos han batido al DAC
  congelado a las 6 h (al menos cuatro), y a las 12 h y 24 h en cuanto haya
  tres y dos; la cifra de 2 h no entra en la prueba. `HM 2` gobierna en cuanto
  ha aprendido 24 h; `HM 0` nunca. El error de tiempo esperado se indica al
  empezar un holdover y cada hora del mismo, y `HM` lista las cifras.
- **Integridad GNSS (`GI`).** Cada 10 s se leen el supervisor de antena del
  receptor (abierta / en corto), su monitor de interferencias y su detector de
  spoofing (`MON-HW`, `MON-RF` en un ZED-F9T, `NAV-STATUS`); un fallo cuenta
  desde el segundo informe seguido hasta un minuto después del último, y se
  anuncia. Con `GI ANT JAM SPOOF` (o `ALL`) los fallos elegidos inician un
  holdover como la pérdida del fix
  (`GNSS integrity fault — auto-holdover engaged`), que termina tras 10 s
  ininterrumpidos de referencia sin ellos
  (`GNSS integrity fault gone — auto-holdover disengaged`). Por defecto: sólo
  informar. No se envía nada mientras corre el monitor del survey-in; no se
  envía ni se imprime nada en la ventana antes de un flanco del PPS en la que
  lee el detector de fase; a un mensaje que el receptor nunca responde se le
  pregunta una vez cada cuarto de hora tras tres intentos; y a un receptor que
  no aceptó ningún comando UBX al arrancar (un clon con `GPSDO_FAKE_UBLOX`, o
  sin respuesta a la prueba de velocidad) no se le envía nada, como antes de
  este build.
- **Las máscaras, retardos y constelaciones del receptor (`GE`, `GC`, `CD`,
  `GNSS`).** La máscara de elevación, el umbral de C/N0 por satélite
  (`minCNO`), el retardo del cable de antena con un retardo de usuario, y las
  constelaciones. Los receptores de la generación anterior reciben `CFG-NAV5`
  (sólo la elevación), `CFG-NAVX5` (sólo `minCNO`), `CFG-TP5` y `CFG-GNSS`, los
  tres últimos leídos, cambiados y devueltos (un LEA-6T no tiene `CFG-GNSS`:
  allí `GNSS` se rechaza); un ZED-F9T recibe lo mismo por `CFG-VALSET`, y sus
  valores se leen con `CFG-VALGET`. Cada ajuste informa de su propio resultado.
  No se escribe nada si no se fija; lo fijado va a la RAM del receptor y de
  nuevo en cada arranque; `OFF` devuelve lo que el receptor informó la primera
  vez tras este arranque (tras un reinicio de la placa sola eso sigue siendo lo
  fijado); `ER` envía lo que cambien los ajustes recuperados; los sistemas que
  el receptor ya tiene activos no se envían de nuevo, porque enviarlos puede
  reiniciar su seguimiento. `GI` muestra los valores del receptor junto a los
  del firmware y, en un ZED-F9T que informa de dos bloques de RF, "dual band".

- **Copia y restauración de ajustes: `EB`, `EL` y dos botones en el tuner.**
  `EB` imprime el registro de ajustes guardado en el flash ring - todos los
  ajustes, incluida la calibración CT / LC / span - como una cabecera con su
  longitud y CRC-32 y líneas de 24 bytes en hex. `EL <offset> <hex>` recibe
  las líneas de vuelta en orden, respondiendo a cada una con el offset que
  debe llevar la siguiente, y `EL END <longitud> <crc32>` escribe el registro
  y lo recuerda solo si ambos coinciden: una línea fuera de orden, hex
  incorrecto, un byte de más o un registro de otro formato no escriben nada.
  Es el registro guardado, no el estado en marcha, así que un cambio aún sin
  guardar no está en él; los datos vivos del ring (la deriva aprendida, el
  último código) no forman parte de él. Un registro de un build anterior de
  este formato (desde 376 bytes) se restaura, y lo que le falta se lee como
  no fijado. **Backup…** en el tuner guarda la salida en un archivo de texto
  bajo unas líneas de comentario; **Restore…** comprueba el archivo entero
  antes de enviar un byte, pregunta, envía cada línea solo cuando la anterior
  fue confirmada y ofrece `RB`.
- **El tuner: un clic en una gráfica la maximiza.** Las otras gráficas y el
  panel de control desaparecen; un segundo clic o Esc los devuelve. Arrastrar
  sigue desplazando, y el botón derecho sigue abriendo el menú de la gráfica.

- **Una comprobación del flash al arrancar.** Antes de poner nada en marcha,
  el firmware comprueba que el programa en el flash sigue siendo el que se
  grabó. La imagen lleva una palabra para ello, borrada en el archivo que se
  graba, de modo que cada grabación la vuelve a borrar; en el primer arranque
  tras una grabación el firmware escribe allí el CRC de la imagen (`Flash
  check: first boot after an upload - CRC32 ... recorded`), y en cada arranque
  posterior el CRC, calculado leyendo esa palabra como borrada, debe salir
  igual (`Flash check: OK ...`). Si no, el programa ha cambiado desde
  entonces - un fallo del flash, o algo que escribió encima - y el firmware
  se detiene antes de mover el DAC o cualquier otra cosa: `FLASH CHECK FAILED`
  cada 15 s con ambos CRC y la petición de grabar de nuevo, el LED azul
  parpadeando y `RUN` para ponerlo en marcha de todos modos. El tuner lo
  muestra como aviso. Es la única escritura de este firmware fuera del sector
  7, una palabra por grabación; no detecta una grabación que ya era mala; y
  un programador al que luego se pide solo verificar contra el `.bin` informa
  de esa palabra.
- **Los límites del survey-in en marcha: `SVT` y `SVA`.** Hasta ahora un
  survey-in se ejecutaba hasta los dos límites compilados en el build,
  `GPSDO_SVIN_MIN_SECS` (300 s) y `GPSDO_SVIN_ACC_LIMIT` (5 m). `SVT <s>` fija
  el tiempo mínimo, de 10 s a un día, y `SVA <m>` la exactitud 3D, de 1 cm a
  100 m, al milímetro (`SVA 1.5`); `DEF` devuelve el valor de la compilación,
  y sin ninguno fijado nada cambia. Los dos se guardan en el flash ring con el
  grupo del receptor (`ES GNSS`, se guardan solos) y van al receptor con el
  siguiente survey-in — en un `GR`, o en un arranque después de que el
  receptor se quede sin alimentación — por el mensaje que acepte de entre
  `CFG-TMODE2`, `CFG-TMODE` y `CFG-VALSET`. Un survey-in en curso conserva los
  límites con los que empezó, y lo mismo el monitor del firmware que lo sigue,
  cuyo propio límite de tiempo sigue siendo tres veces el tiempo mínimo, no
  menos de 10 minutos. Sin argumento, `SV`, `SVT` y `SVA` informan del
  survey-in: activado o no, los límites y si son los de la compilación, en qué
  punto está (`now: surveying, 123 s, 7.210 m`) y, cuando los límites han
  cambiado desde que empezó, los suyos. Un receptor u-blox termina un
  survey-in cuando se cumplen los dos límites; el README decía «o», y ahora
  dice «y».
- **`GR`: reiniciar el receptor y volver a configurarlo.** `GR`, `GR WARM` o
  `GR COLD` envía `UBX-CFG-RST`, un reinicio controlado por software: un
  arranque en caliente, uno sin las efemérides o uno sin nada de lo que sabía
  el receptor (el consejo de u-blox tras desactivar un sistema). Después, el
  receptor funciona con la configuración que guarda en su propia memoria, a su
  propia velocidad en baudios, sin nada de lo que este firmware le escribió,
  así que la tarea del GPS repite lo que hace al arrancar — la detección de la
  velocidad, el NMEA, el modo estacionario, 38400, TIM-TP —, luego deja que
  `gpsdo_gnss.cpp` lea el receptor y le vuelva a escribir `GE`, `GC`, `CD` y
  `GNSS`, le pregunta enseguida por su integridad e inicia por último un
  survey-in nuevo, con `SVT` y `SVA` tal como estén entonces: después de los
  sistemas, cuyo cambio puede reiniciar el seguimiento. El auto-holdover toma
  el reinicio por una pérdida de la referencia desde la orden hasta que el
  receptor vuelve a estar configurado
  (`GNSS receiver restart — auto-holdover engaged`), y el lazo vuelve como
  tras perder el fix, con 10 s de referencia limpia; los promedios de
  frecuencia empiezan de nuevo. La consola indica cada paso y termina con
  `GNSS restart: done in 9 s`. `GR` se rechaza durante una calibración y con
  el túnel GPS abierto, y `T` durante un reinicio. A un receptor que no ha
  aceptado ningún comando UBX se le vuelve a configurar sin el reinicio.
  Durante todo ello la tarea del GPS espera con `vTaskDelay()`: tiene más
  prioridad que la consola, los sensores y la pantalla, y un bucle en
  `delay()` los dejaría sin tiempo.
- **Qué receptor es, en el informe.** Al arrancar y tras un `GR` el firmware
  pide al receptor `MON-VER` y lee la respuesta con un analizador propio,
  porque es más larga que las demás tramas de monitor, y solo la acepta con
  una suma de comprobación correcta. `GI` muestra el modelo, el firmware y el
  protocolo (`receiver LEA-M8T-0, firmware TIM 1.10, protocol 22.00`) y las
  versiones de software y hardware; `GI`, y `GE`, `GC`, `CD` y `GNSS` sin
  argumento, terminan con el survey-in y el último reinicio
  (`GNSS restart (GR): last 2 min ago, hot start, took 9 s; 1 since boot`).
  Unos 250 bytes de RAM.
- **A un receptor que ha perdido sus ajustes se le vuelve a configurar.** Todo
  lo que el firmware ajusta en el receptor vive en su RAM, y un receptor que
  se reinicia solo vuelve con lo que guarda en su propia memoria. En la placa
  V3 de Dan el 19.11 (Jaroslaw; el build del 14-16.11) ocurrió 88 s después
  del encendido: cinco segundos sin pulsos, su survey-in congelado a los 89 s
  (`valid=0 active=0`) y ningún TIM-TP desde entonces. Nada se lo dijo al
  firmware, y la noche pasó en modo de navegación sin la corrección del diente
  de sierra: la fase del detector 11,4 ns rms y la del filtro 6,6 ns, frente a
  2,3 y 1,4 ns en la misma placa en Time Mode el 15-16.11. Ahora lo delatan
  tres señales: el survey-in que estaba en marcha se detiene sin posición
  (tres respuestas seguidas); su tiempo de funcionamiento — el `msss` de
  NAV-STATUS, preguntado con los sondeos de integridad cada 10 s — vuelve más
  corto que el reloj de la placa; o no llega ninguna frase NMEA durante 10 s,
  porque volvió a la velocidad que guarda o ya no está. La consola dice cuál
  (`GNSS: the receiver has lost its settings - …`), y la tarea del GPS lo
  vuelve a configurar como lo hace un `GR`, sin el reinicio — la detección de
  la velocidad, el NMEA, el modo estacionario, 38400, TIM-TP, después `GE`
  `GC` `CD` `GNSS` y los sondeos de integridad, y por último un survey-in
  nuevo, decidido como tras un reinicio: el `valid=1` del survey antiguo, que
  un receptor conserva a través de un reset aunque su Time Mode se haya
  perdido, no cuenta; un fix time-only sí. El lazo pasa a holdover mientras
  tanto, como en un `GR`, y la consola termina con
  `GNSS: set up again in 21 s`. No durante una calibración, que necesita los
  pulsos: espera a que termine. No a menos de 10 minutos de la anterior, para
  que un receptor que se reinicia una y otra vez no se quede en
  configuraciones, y a uno que ya no está se le busque otra vez 10 minutos
  después. Un `GR` pedido mientras tanto lo hace todo. Tras el túnel GPS, y
  tras un cambio de sistemas, que puede reiniciar el seguimiento de satélites,
  su tiempo de funcionamiento y su survey se toman de nuevo. El informe lo
  dice bajo la línea del reinicio
  (`set up again (lost settings): last 3 min ago, …`), y la pestaña GNSS del
  tuner lo sigue como sigue un `GR`: lo dice, registra lo que la placa dice
  mientras tanto y lee `GI` después, dejando los ajustes de la pestaña como
  estaban.
- **Un survey-in solo a un receptor que lo admite, en el mensaje de su propia
  generación.** Antes de iniciar un survey-in el firmware pregunta ahora al
  receptor qué es (`MON-VER`, leído también antes del planificador) y lo dice
  en una línea (`GPS: receiver LEA-M8T-0, firmware TIM 1.10 - u-blox M8, …`).
  A un receptor cuyo firmware no es de temporización (`SPG`, `ADR`, el `HPG`
  de un M8; un u-blox 7) no se le envía survey-in y no se vigila nada
  (`LEA-T: not a timing receiver - no survey-in is sent to it; …`); un ZED-F9P
  (`HPG` en un F9) hace survey-in para una estación base y se intenta; un
  u-blox 6, que no nombra su firmware, recibe `CFG-TMODE`, y se le toma por
  uno de navegación si lo rechaza y no informa de ningún survey. Los demás
  reciben solo el mensaje de su generación — `CFG-TMODE` un u-blox 6,
  `CFG-TMODE2` un M8, `CFG-VALSET` un F9 o posterior — en lugar de los tres
  por turno, y el estado del survey se pregunta con el mensaje al que responde
  la generación (`NAV-SVIN` primero en un F9). Sin respuesta a `MON-VER` todo
  va como antes.
- **El tuner: una pestaña GNSS, las pestañas en filas y un tema oscuro en
  Windows 10.** La pestaña GNSS fija lo que fijan `GNSS`, `GE`, `GC`, `CD`,
  `GI`, `SV`, `SVT` y `SVA`, y se rellena con el informe que imprime `GI`.
  **Send and restart** envía solo lo que difiere de lo que tiene la placa —
  cada ajuste se guarda en la placa al fijarlo, así que nada se escribe dos
  veces — y luego, tras preguntar, `GR` con el arranque elegido al lado;
  **Restart only** solo reinicia el módulo. Debajo, lo que dice el módulo: el
  módulo y su firmware, la antena, los estados de interferencia y de spoofing,
  los fallos, con qué funciona ahora, el survey-in, el último reinicio y los
  satélites en uso — nunca la posición: los satélites son solo el número y el
  HDOP de la telemetría, y cada línea que se muestra pasa por el filtro de
  **Redact position**. Las pestañas se reparten ahora en filas, tantas como
  necesite el ancho de la ventana, en vez de esconderse tras flechas de
  desplazamiento, cada una en un sitio que no cambia al elegir otra.
  **Theme** — Auto, Light o Dark, recordado en un archivo .ini en la carpeta
  de ajustes del usuario — da una ventana oscura en Windows 10, cuyo propio
  estilo de Qt dibuja controles claros sea cual sea la paleta: allí el tuner
  pasa a Fusion con una paleta oscura y oscurece la barra de título. Auto
  sigue el modo de las aplicaciones del sistema, como en Windows 11. Nueva
  prueba de host `tuner_gnss_test.py` (24 comprobaciones) sobre la lectura del
  informe y la elección de los comandos; la propia ventana, ejecutada sin
  pantalla, mantuvo todas las pestañas dentro de sus filas desde 1366 px hasta
  el panel más estrecho sin mover ninguna al elegir otra, rellenó la pestaña
  GNSS con el informe de una placa sin rastro de la posición, envió solo el
  ajuste cambiado y luego `GR HOT`, y pasó a Dark, Light y Auto, recordándolo.
- **Modo de prueba (`TEST`).** `TEST ON` apaga el lazo y deja el DAC al
  operador — `SP`, `up`/`dp` — para medidas contra las que el lazo lucharía,
  como el rango del EFC; `TEST OFF` devuelve el código con el que empezó la
  prueba, hasta el último de sus 24 bits, y el lazo retoma el control desde él
  como tras un holdover: las medias de frecuencia se reinician y su primer
  paso llega con medias solo del código devuelto. Mientras dura no se escribe
  nada en la flash: todo comando que lo haría — `ES`, `EE`, `EL`, `CR`,
  `LRN R`, `SPAN CLR` y todo ajuste que se guarda solo al recibir un valor —
  se rechaza antes de cambiar nada, y el propio flash ring rechaza cualquier
  escritura; también se rechazan las calibraciones, que le quitarían el DAC al
  operador. El modelo de holdover ni guía ni aprende, no aprende nada durante
  la media hora siguiente y, en un holdover que sigue tras `TEST OFF`, decide
  de nuevo si guiar; una calibración que pide arrancar sola y un cambio del
  puente de rango esperan al final, y las estadísticas de corrección (`CS`)
  dejan fuera los códigos del operador. Todas las pantallas lo dicen: una
  barra magenta `TEST MODE  LOOP OFF` en la TFT (los dígitos nunca en verde),
  una `T` parpadeante en la OLED y `TST` en el LCD, `tESt` en el reloj LED,
  `TEST` en la tendencia del informe y la etiqueta de estado del tuner en
  rojo. Solo en RAM, así que un reinicio lo termina; rechazado durante una
  calibración, el calentamiento o un guardado en curso; sin límite de tiempo.
  La nueva prueba de host `testmode_test.py` (136 comprobaciones) obliga a las
  listas de rechazos a cubrir cada manejador de la consola que guarda — uno
  nuevo la hace fallar hasta que se añade —, ejecuta `TEST` y `SP` como lo
  hace el despachador y lee las condiciones de los demás ficheros;
  `holdglue_test` tiene el modelo en modo de prueba, y la Ayuda del tuner
  incluye `TEST`.
- **El tuner: la calibración del puente de rango en la pestaña Calibration.**
  Bajo las constantes del detector, solo de lectura, lo que dice `SPAN` del
  puente de rango del EFC — el informe `DAC` imprime las mismas líneas, y
  cualquiera de los dos rellena el recuadro: la posición en que está el puente
  y, para FULL y para REDUCED, lo que `CT` midió allí, K en mHz/LSB y en
  LSB/Hz y el punto nulo, o por qué una posición aún no los tiene; luego su
  cociente y el par de códigos. Se lee al conectar, y de nuevo dos segundos
  después de un mensaje `SPAN:` o del final de un `CT`, que lo cambian — no
  mientras está en curso la lectura al conectar, una copia o una restauración.
  Las líneas del informe de rango son solo de este recuadro, y las ventanas
  que recogen el informe GNSS y el listado de `KL` se cierran cuando empieza
  otra respuesta. Nueva prueba de host `tuner_span_test.py`
  (80 comprobaciones) sobre informes hechos con los propios formatos de
  `span_report()`; la propia ventana, ejecutada sin pantalla, rellenó el
  recuadro con una respuesta de `SPAN` con un bloque de telemetría en medio,
  mostró una posición aún sin medir y volvió a leer `SPAN` una sola vez tras
  una ráfaga de mensajes del puente.

### Corregido (build 72)

- **El algoritmo 11 se enteraba tarde, en lock, de una excursión real.** Su
  prefiltro pasa a modo rápido (`filt` = 1) mientras la fase está fuera de la
  ventana, pero solo antes del lock, y `s_locked` es un cronómetro: en lock el
  lazo seguía suavizando hasta que la fase *filtrada* salía de la ventana, y
  hasta entonces el PI veía una excursión real a través de una media de
  `LTC`/`LFD` segundos. El comentario sobre esa condición decía que el
  cronómetro ya no decidía con qué fuerza el lazo mueve el EFC; en lock seguía
  decidiéndolo. Lo encontró Zsolt Zsiros (pull request bed742a), que propuso
  quitar `!s_locked`. Eso solo rompe lo otro que hace la condición: permite a
  un lazo en lock dejar pasar una lectura disparatada suelta. Suavizada, una
  lectura de 300 ns mueve la fase filtrada 15 ns con `LFD 3` y no pasa nada;
  sin suavizar llega al PI con toda la ganancia, saca la fase filtrada de la
  ventana y el LOCK cae durante al menos `LPF` × `LTC` segundos, y con él lo
  que depende del lock: el live store, el módulo span y `CS`.

  Ahora, en lock, el prefiltro pasa a modo rápido cuando la fase lleva **tres
  lecturas seguidas** fuera de la ventana. La puerta de valores atípicos
  delante de los lazos retiene un salto suelto de más de un cuarto de la banda
  del detector, pero deja pasar un par como dos lecturas seguidas, y por
  debajo de un cuarto de la banda (unos 400 ns en la placa del autor) lo deja
  pasar todo: tres es la cuenta más pequeña que no pueden producir ni una
  lectura disparatada suelta ni un par. Antes del lock no cambia nada, y el
  comentario dice ahora lo que hace el código.

- **De una revisión de todo el sketch en busca de defectos** (avisos del
  compilador, un analizador estático, sanitizers en las herramientas de host
  y lectura):
  - **El informe de texto podía escribir cuatro bytes más allá de su búfer.**
    `sa()` se detenía dos caracteres antes del final del búfer de 640 bytes,
    pero los finales de línea se escriben carácter a carácter, y un informe
    que había llenado el búfer aún escribía tres. Con todo activado - `TL 1`,
    el algoritmo 13 en holdover, todos los sensores - el informe llega a unos
    640 caracteres. El búfer tiene ahora 800 bytes y `sa()` deja 48 libres,
    más que todos los caracteres sueltos que escribe cualquiera de los dos
    informes (37 en el tabulado, 24 en el de texto).
  - **Un paso del lazo dado sin el estado de control.** La tarea de control
    reclamaba el paso y después leía el código, el algoritmo y el indicador
    de holdover; una pasada que no conseguía el mutex en 10 ms seguía con el
    código 0 y el algoritmo 0, lo que reinicia el lazo en marcha y, un
    segundo de cada 429, escribe un código calculado desde cero. Ahora el
    estado se lee primero, y sin él el paso espera a la pasada siguiente,
    200 ms después.
  - **`KP`, `KI`, `KD`, `IL`, `DV` y `AV` aceptaban `nan`.** Sus comprobaciones
    de rango estaban escritas como «rechazar si está por debajo o por
    encima», que un no-número supera, y la biblioteca C lee `nan` como tal.
    Una ganancia NaN entraba en el lazo.
  - `CT` reiniciaba las estadísticas de lock solo cuando el autoguardado
    salía bien; el paso tras una calibración es un salto en ambos casos.
  - La columna Vdd del informe tabulado dividía por una lectura de cero (un
    build sin `GPSDO_VDD`, la primera pasada tras el arranque) e imprimía el
    resultado; ahora es 0.000, como en las pantallas.
  - El tiempo límite del túnel GPS y la ráfaga de lectura de la tarea GPS
    comparaban con `millis()` + un tiempo, que da la vuelta una vez cada
    49,7 días: un túnel abierto en los últimos cinco minutos antes de eso se
    cerraba al instante.
  - `MLP` con un número cercano a 2^30 lo desplazaba fuera de la palabra y
    aceptaba lo que quedaba.

- **Las respuestas de los comandos se partían tras cada número.**
  `cli_putint()` y `cli_putfloat()` terminaban la línea ellas mismas, aunque
  casi cada respuesta sigue tras el número: `LL` salía en 30 líneas en vez de
  9, cada " LZO=", " Ki=" en una línea propia; igual `LP`, `FA`, `LRN`, `SAW`,
  `LPOL` y `MM`; y `LTO` / `LTR`, que terminan con texto, se pegaban a la
  respuesta siguiente (`counts)lock_ns_lim=100`). Ahora las dos dejan la
  línea abierta, y los 48 sitios donde un número sí termina su línea usan las
  nuevas `cli_putintln()` / `cli_putfloatln()`. Anterior a este build; lo
  mostró el primer registro de arranque de Jaroslaw. `SAW` imprimía además sus
  flags en decimal tras "0x"; ahora en hex.
- **El tuner lee las respuestas corregidas.** `LL` rellena Kp, Ki, Kd e IL de
  cada etapa desde una línea, y sigue leyendo el formato antiguo de firmware
  anterior; una respuesta `LP` en una línea se toma al instante y no al
  llegar la línea siguiente; y las ventanas FA por fin se rellenan - el tuner
  buscaba `DPLL=` y `LOCK=` en una línea, y nunca estaban en una.
- **El mapa del flash del manual (2.1, 2.2)** ponía el firmware en los
  sectores 0-5 (256 KB, no los 384 KB que decía) y llamaba reserva al sector
  6. El build 72 llega al sector 6, y el ejemplo de borrado del manual
  (`erase 0x08000000 0x0803FFFF`) lo dejaba sin borrar. Ambos dicen ahora 0-6.
- **Copia y Restaurar retenían su propia línea.** El diálogo de guardar tras
  `EB: end`, y los mensajes tras las respuestas `EL:` de la restauración, se
  abrían dentro del manejador de la línea que los pedía, y un diálogo modal
  ejecuta un bucle de eventos propio: cada línea que llegaba mientras estaba
  abierto se registraba y se mostraba antes. La captura de Jaroslaw del 11.11
  tiene `EB: end` ocho segundos y ocho informes después del volcado. Los
  diálogos se abren ahora una vez tratada la línea, como ya hacía el aviso
  de la comprobación del flash; el archivo de copia siempre estuvo entero.
- **El CRC del banner depende del archivo con que se grabó la placa.** El
  manual (1.8) decía que dos placas grabadas con el mismo binario imprimen el
  mismo CRC; solo desde el mismo tipo de archivo. El enlazador deja 8 bytes
  de relleno tras la tabla de vectores: el `.bin` los lleva como ceros, el
  `.hex` no los lleva en absoluto, así que una herramienta que graba el
  `.hex` los deja borrados. El build 72 del 11.11 da 460FD96D desde su
  `.bin` y CF75AFD9 - la placa de Jaroslaw - desde su `.hex`. El manual 1.8 y
  2.6 lo dicen ahora.
- **Cada arranque empezaba un survey-in nuevo.** Antes de empezar uno, el
  firmware pregunta al receptor de tiempo si ya está en Time Mode: un receptor
  que conservó la alimentación a través del reset conserva también su posición
  medida, y un survey nuevo la tira. En el receptor de Jaroslaw la comprobación
  no saltó nunca. Los cuatro arranques de sus capturas empezaron un survey,
  dos veces desde 3 s cuando el anterior había terminado horas antes, y cada
  vez el PPS funcionó en modo de navegación hasta el final del survey: de 6 a
  44 minutos, con un ruido de fase del detector de 7,5 ns rms frente a 2,2 ns
  en Time Mode. Lo que respondía el receptor no se imprimía, así que las
  capturas no dicen por qué. La comprobación cubre ahora las tres causas
  probables. Le basta `valid`, como al monitor del survey desde siempre; antes
  quería además `active` bajado, y algunos firmware de receptor lo dejan
  subido tras el survey. Pregunta TIM-SVIN una segunda vez cuando la primera
  pregunta queda 500 ms sin respuesta. Y pregunta también NAV-STATUS: un fix
  solo de tiempo (time-only) es Time Mode, digan lo que digan las banderas del
  survey. Imprime la respuesta antes de actuar,
  `LEA-T: receiver at boot: survey valid=… active=… dur=…s acc=…mm, fix …`
  (nunca la posición), así que se verá un receptor que se reinicia junto con
  la placa y que por eso sí necesita un survey nuevo.
- **El tuner escribía una serie de comandos de golpe.** **Read all** en la
  pestaña algo 12 son 15 comandos y **Send limits** 11, y el hilo del puerto
  del tuner escribía de una vez todo lo que había en la cola. El 13.11 el
  segundo de dos Read all con 3 s de diferencia no recibió respuesta a sus
  tres últimos comandos (`MLP 8`–`10`). Los comandos van ahora de uno en uno,
  con al menos 150 ms entre ellos: una serie tarda dos o tres segundos, un
  comando escrito en la caja de comandos sigue saliendo enseguida y se
  mantiene el orden. La lectura tras el arranque ya iba así.
- **Las gráficas del tuner se congelaban a la semana.** Guardan una semana de
  telemetría (`MAXPTS`, 604 800 segundos) en búferes circulares que, una vez
  llenos, descartan el segundo más antiguo, pero `_push()` decidía si una
  serie ya tenía el segundo actual comparando su longitud con la del eje de
  tiempo, y ambas dejan de crecer en 604 800: a partir de ahí tomaba cada
  muestra nueva por una ya guardada y la descartaba. Las gráficas se quedaban
  como estaban al cumplirse la semana mientras el eje de tiempo seguía
  avanzando; el registro en archivo no se veía afectado. Anterior a este build
  (el tuner del build 71 también lo tiene); encontrado al revisar el aviso de
  Dan Wiering sobre un tuner que llevaba mucho tiempo en marcha y había
  perdido las trazas. Cada búfer cuenta ahora las muestras que ha recibido (un
  número que el búfer no limita), `_push()` compara esas cuentas, y un hueco
  más largo que el búfer se rellena con un búfer de NaN en lugar de con todo
  el hueco. **Clear plots** siempre fue una salida. Nueva prueba
  `tuner_history_test.py`, 118 comprobaciones; la propia ventana, ejecutada
  sin pantalla con un búfer de 20 segundos, dibujó 60 segundos de 60, mientras
  que la del build 71 se congeló a los 20.
- **El manual describía el LED azul al revés.** Según 5.5, el LED de PC13 solo
  indicaba fallos, no era un latido y un LED azul apagado era el estado bueno,
  mientras que 10.1 y el código lo conmutan en la interrupción del
  temporizador de 2 Hz: parpadea una vez por segundo mientras el firmware
  funciona, un parpadeo rápido significa un fallo detectado o una comprobación
  fallida de la memoria flash, y un LED azul que ha dejado de parpadear
  significa que la placa no funciona. 5.5 lo dice ahora, y también las tablas
  de LED y de pines de los README, según las cuales parpadeaba con el 1PPS: lo
  hace con el temporizador de 2 Hz, haya GPS o no. Una revisión de todo el
  manual inglés encontró más errores (corregidos en los tres idiomas): el
  párrafo sobre la carga de la CPU de 5.1 estaba dentro del bloque de código
  de la pantalla; cinco celdas `0|1` de la Parte 7 tenían una barra vertical
  sin escapar, que GitHub divide en una celda más; a la línea del algoritmo 13
  en 3.4 le faltaba media frase; del límite de Q (4.6a) se decía que duplicaba
  la ADEV a tau cortos, cuando la reduce a la mitad; `GPSDO_LTIC` era
  «necesario para los algoritmos 10, 11, 12» (lo necesitan todos, del 10 al
  13), y `LTIC: running UNCALIBRATED` se atribuía a los algoritmos 10/11/12,
  aunque solo lo imprime el 10; según `GPSDO_UBX_CONFIG` y el registro de
  arranque, el receptor «se pasaba a modo binario» (se configura con mensajes
  UBX, y sus frases NMEA siguen llegando); `bumpbuild.py` se ejecutaba sin la
  carpeta del sketch que necesita; y 1.8 daba el tamaño en kB de 1000 bytes,
  mientras que el resto del capítulo cuenta en KB de 1024 (unos 326 KB, con
  unos 58 KB de margen).
- **El mensaje de Time Mode antiguo recibía el límite de exactitud en una
  unidad equivocada.** A un receptor que rechaza `CFG-TMODE2` se le envía
  `CFG-TMODE`, cuyo límite de survey-in es una varianza en mm², como la que
  informa `TIM-SVIN`, no una exactitud en mm. Se le enviaban los milímetros
  tal cual, 5000 para 5 m: un límite de unos 7 cm. Ahora va al cuadrado, 25
  000 000 mm² para 5 m, como mucho lo que cabe en el campo; el propio monitor
  del survey-in del firmware siempre ha tomado la raíz cuadrada de lo que
  informa `TIM-SVIN`. Con `SVA` fijando el límite, esto pesa más.
  `gpsrestart_test` tiene un receptor que solo acepta `CFG-TMODE`.
- **La ruta de salida no se guarda sola, y el manual y la Ayuda del tuner
  decían que sí.** `DAC PWM|DITH|EXT` responde
  `[not saved — run 'ES ALGO' to keep it]` y la conserva `ES ALGO`, igual que
  un `DV`, `AV` o `VS` que se guardan solos, porque escriben el mismo grupo.
  La Parte 7 del manual lo dice ahora, en su tabla y en los dos modos de
  guardado que la preceden, cuya lista de ajustes que se guardan solos recibió
  además los que le faltaban: `SVT`, `SVA`, `DV`, `AV`, `VS`, `BL`, `HM`, los
  ajustes GNSS y los `KR`, `KQ`, `KT`, `KC` y `KF` del algoritmo 13. La Ayuda
  del tuner y un comentario del almacén de ajustes decían lo mismo y están
  corregidos.
- **Tres fallos más antiguos, hallados en la revisión del modo de prueba.** En
  un TM1637 de 6 dígitos el reloj escribía sus dígitos sin avisar a la caché
  de tramas, de modo que una trama de estado igual a la última — `oooo` en una
  segunda pérdida del fix — se saltaba y el reloj se quedaba parado. El
  seguimiento térmico del algoritmo 9 daba al primer segundo de un holdover el
  peso de todo el tiempo transcurrido desde el último segundo del holdover
  anterior (dt / 120 s de él, horas) y llevaba su media rápida muy por encima
  de la lectura, hacia un paso térmico desmedido que solo detenía el límite de
  ±250 LSB; el peso es ahora como mucho 1. Y un paso del lazo podía darse
  entre la petición de un vaciado — tras una calibración, un cambio del puente
  de rango o un reinicio del receptor — y el impulso que lo realiza, con
  medias de un código que ya no está en el pin; el paso espera ahora al
  vaciado.
- **La detección de la velocidad tomaba cualquier byte por una respuesta.** El
  firmware encuentra el receptor a 38400, 9600, 19200, 57600 o 115200
  escuchando, y ahí una velocidad solo cuenta con una frase NMEA entera cuya
  suma de control coincide. Pero cuando no oía nada preguntaba a cada
  velocidad y tomaba cualquier byte por la respuesta del receptor, y la
  comprobación tras el paso a 38400 hacía lo mismo. Un receptor que habla a
  otra velocidad también da bytes — la respuesta a la pregunta enviada a 9600
  da 228 de ellos a 38400 —, así que uno que arrancaba tarde se tomaba a la
  primera velocidad probada, y uno que rechazaba el cambio pasaba por cambiado
  siempre que sus frases cayeran en la ventana: el firmware escuchaba entonces
  a 38400 a un receptor que seguía a su propia velocidad. Las dos toman ahora
  una trama UBX entera — la sincronización, una longitud de hasta 100, los
  datos y los dos bytes de la suma — o una frase entera, y la escucha también
  toma una trama entera, así que un receptor que solo envía UBX se encuentra
  sin preguntar (`GPS: UBX traffic at …`). `tools/uartsim` pasa la respuesta a
  la pregunta, igual que el NMEA, por los 25 pares de las cinco velocidades,
  con los bytes que estropea un error de trama descartados y conservados: la
  velocidad real en cada pasada, nunca otra.

### Cambiado (build 72)

- **Tras un holdover gobernado, los algoritmos 10 y 11 suman el movimiento del
  modelo a su objetivo** (`integ`, `s_integ`); 12 y 13 parten de todos modos
  del código en el pin y el despachador lo descarta para ellos. Sin un
  holdover gobernado no les llega nada: el traspaso es cero.
- **El bloque de ajustes crece de 400 a 428 bytes** para los ajustes `HM` y
  `GNSS` y los límites del survey-in, añadidos según la regla existente: sin
  subir la versión, un registro más antiguo los lee como no fijados (los
  valores por defecto). `ES HM` y `ES GNSS` guardan los dos grupos; los
  comandos los guardan solos.
- **La referencia de comandos del tuner** (su pestaña Help) lista los comandos
  nuevos: `HM` y sus ajustes, `GI`, `GE`, `GC`, `CD`, `GNSS`, `GR`, `SVT` y
  `SVA`, y los grupos `HM` y `GNSS` de `ES`. Ahora tiene todos los comandos
  que acepta el firmware: faltaban `up1` / `up10`, `dp1` / `dp10` y el `RUN`
  de la comprobación del flash, y lo que el build 72 cambió en `SV`, `T` y
  `ES` está en ella; su introducción ya no dice que sin `ES` no se guarda
  nada. La nueva prueba de host `tuner_help_test.py` (347 comprobaciones)
  mantiene juntas las dos ayudas: cada comando que acepta `gpsdo_cli.cpp`
  tiene que estar en la pestaña Help y en el `H` del propio firmware, y la
  pestaña no puede nombrar nada más, así que un comando nuevo no pasa las
  pruebas hasta que lo tienen las dos ayudas. El `H` del firmware decía que
  `SV` se guardaba con `ES`; se guarda solo, desde el siguiente survey-in.
- **La versión es v1.09:** `PROGRAM_VERSION`, el `TOOL_VERSION` del tuner (el
  tuner lo avisa cuando encuentra una placa con v1.08) y los títulos de los
  PDF.
- **El manual tiene una sección nueva, la 4.9**, los comandos del build 72
  con ejemplos: qué responden `HM`, `MH`…`MD`, `GI`, `GE`, `GC`, `GNSS` y
  `CD`, con el texto del propio firmware (tomado de su código ejecutado en
  las pruebas de host con un oscilador simulado y un LEA-M8T simulado; los
  números son de la simulación), una tabla de para qué sirve cada ajuste de
  `HM`, y la salida 1PPS frente a UTC. En los algoritmos 10–13 el 1PPS del
  picDIV queda un ≈ 1 µs constante después del del receptor, porque la rampa
  del detector va de un flanco al otro; el retardo de usuario de `CD` lo
  quita, y la sección dice cómo averiguar su signo en el receptor, cómo medir
  el desfase y qué le hace el salto al lazo. Las líneas de versión del propio
  manual dicen ahora v1.09, build 72: el rótulo de 3.1 (su hora de
  compilación, CRC y tamaño ya no son los de un build concreto), la nota de
  tamaño de 1.8 y el título de las peculiaridades conocidas. «Desde el build
  NN», donde fecha un comportamiento, es historia y se queda.

- **`ES ALGO` guarda también el bloque del algoritmo 12.** Solo el
  algoritmo 12 necesitaba su propio `ES ALGO12`; todo lo demás de los
  algoritmos iba bajo `ES ALGO`. Ahora un nombre hace las dos cosas, en una
  sola escritura, y las indicaciones que imprimen los comandos del
  algoritmo 12 dicen `ES ALGO`. `ES ALGO12` se sigue aceptando y hace lo
  mismo. Los comandos que guardan solos el grupo del algoritmo (`DV`, `AV`,
  `VS`) siguen escribiendo solo ese grupo, de modo que un límite en pruebas no
  queda guardado por haber ajustado uno de ellos. En el tuner el botón se
  llama **Save (ES ALGO)**.
- **El tuner: cada botón dice lo que hace** al dejar el puntero sobre él: qué
  comando envía y, en los botones Apply / Set, que el valor actúa de
  inmediato y qué Save lo conserva.
- **El tuner lee la placa cuando ésta ha terminado de arrancar.** Al conectar
  enviaba sus dos docenas de comandos de lectura 0,3 s después de abrir el
  puerto, y una placa recién reiniciada (su puerto USB vuelve con el
  reinicio, y el firmware espera al PC hasta 3 s) seguía arrancando: los
  comandos esperaban en su búfer y se respondían en medio de las líneas de
  arranque de los sensores, la pantalla y el receptor. Ahora el tuner espera
  a que llegue un informe y durante 1,5 s no llegue ninguna línea de
  arranque (el estado del survey-in, repetido cada segundo, no cuenta); sin
  ningún informe - aún sin PPS, informes pausados con `RP` - 8 s sin ellas,
  más que el sondeo de velocidad del receptor; 30 s en todo caso; y nunca
  mientras la placa esté detenida por su comprobación del flash, hasta
  `RUN`. Una placa ya en marcha se lee 1,5 s después de conectar. Un
  reinicio visto durante la conexión (por Bluetooth o un adaptador UART la
  conexión lo sobrevive) descarta una lectura en curso y vuelve a leer tras
  ese arranque, y tras una restauración la lectura espera la respuesta a la
  pregunta de `RB`.
- **Los manuales polaco y español, revisados de principio a fin.** Su primera
  traducción (GLM-5.3 Max) se ha rehecho a partir del texto inglés, en un
  polaco y un español correctos, con una terminología técnica coherente, y se
  han corregido los pasajes en los que había cambiado el sentido. Algunos de
  sus títulos han cambiado, y con ellos los enlaces.
- **El tuner avisa cuando la placa está en RD, y su CSV lleva las entradas del
  modelo de holdover.** Dan Wiering había cambiado su placa al informe
  delimitado por tabuladores (`RD`) para registrarlo; el tuner solo grafica el
  informe legible, así que seguía conectado y no dibujaba nada, sin decir por
  qué. La etiqueta de estado muestra ahora `RD`, en rojo, con «type RH for the
  plots»; no se envía nada a la placa, porque RD puede haberse elegido a
  propósito. El CSV gana cuatro columnas al final, así que todas las
  anteriores conservan su lugar: `bmp_hpa`, la presión del BMP280 tal como se
  imprime, de la que el modelo de holdover aprende siempre, y `aht_c`,
  `ina_ma` y `lm75_c`, que `HM X` puede elegir como segunda entrada, igual que
  la temperatura del BMP280, que ya estaba en `bmp_c`. Un sensor que no está
  montado imprime ceros, así que una lectura toda en ceros entra como celda
  vacía, también en `bmp_c`. La lista de columnas de README_TUNER gana además
  `cpu_pct` y `est_ns`, que el CSV lleva desde hace tiempo, y dice qué
  algoritmo rellena cada columna de la línea Learn. Nueva prueba de host
  `tuner_csv_test.py` (47 comprobaciones); la propia ventana, ejecutada sin
  pantalla, cambió la etiqueta a RD con líneas RD y de vuelta con el siguiente
  informe, y escribió las columnas nuevas en su CSV.
- **El tuner: los algoritmos 10-13 en una sola pestaña.** Las pestañas LTIC,
  LTIC-Lars y LTIC-MLA son una, **LTIC (algo 10-13)**, como la pestaña PID lo
  es para 3-9: el algoritmo se elige arriba y su página se muestra debajo. El
  algoritmo 13 tiene página por primera vez — `KR`, `KQ`, `KT`, `KC` y `KF`,
  que la placa guarda al fijarlos, y lo que dice `KL`, que el tuner ahora
  también lee al conectar. Elegir una página no envía nada; la elección sigue
  a la placa cuando esta cambia de algoritmo, y **Make active** pasa la placa
  al algoritmo mostrado (`LA`), tras preguntar. Seis pestañas en vez de ocho.
  Ejecutada sin pantalla, la ventana siguió a la placa de 11 a 12, dejó en paz
  una página elegida a mano mientras la placa no cambiaba, envió `LA 13` solo
  tras preguntar, rellenó la página del algoritmo 13 con `KL` y con las
  respuestas a `KR` … `KF`, y envió lo que decían sus botones Set.
- **La pestaña PID del tuner, rehecha.** Los algoritmos 3-9 se eligen arriba
  como en la pestaña LTIC — con Make active y lo que ejecuta la placa — cada
  uno con el nombre que tiene en la línea Learn del firmware, unas palabras
  sobre lo que hace, tomadas de la tabla del manual, y solo los ajustes que
  admite: Kp, Ki, Kd y el límite del integrador para 3-7; para 8 el límite y
  los `BC` y `BS` de la mezcla, y para 9 el límite y `NS`, que antes no tenían
  sitio en la pestaña. Lo que la placa da al conectar (`LP 3` … `LP 9`) se
  guarda para cada algoritmo, así que elegir uno muestra sus valores en el
  acto; las respuestas a `LP 8` y `LP 9`, que tienen forma propia, no se leían
  en absoluto. En la pestaña LTIC, 12 y 13 son LTIC-MLA-Alan y LTIC-Kalman, y
  los títulos de las páginas nombran sus algoritmos igual. Ejecutada sin
  pantalla, la pestaña mostró de cada algoritmo sus ajustes y ningún otro, los
  rellenó con `LP` 3, 7, 8 y 9 y con la respuesta a `BC`, envió `BC 0.035` y
  `KP 7 1200`, y siguió a la placa hasta 7.

### Verificación (build 72)

- `tools/loopsim` con la planta del 29.09 y los ajustes del autor (`LTC 60`,
  `LFD 3`, `LPL 100`, `LPF 5`, `LD 5`, `LG 2.130`), tres semillas; build 71 /
  PR / build 72. Un salto de frecuencia en lock, pico de fase: +95 LSB (unos
  3e-9, lo que movió la caída del raíl de 5 V) −62 / −62 / −62 ns, +200 LSB
  −131 / −102 / −109 ns, +400 LSB −229 / −170 / −171 ns, y +400 LSB con
  `LTC 200` −386 / −180 / −180 ns. El tiempo de vuelta a ±10 ns es el mismo en
  todos los casos. Con los valores por defecto (`LD 3`, ganancia auto) la
  mejora es del 1–4 %.
- Valores atípicos en lock, una ráfaga cada 30 minutos, a través de la puerta
  de valores atípicos del firmware (`LOOPSIM_GATE=1`); el peor salto del PWM
  y los LOCK perdidos de 23: uno de 200 ns, 22 / 465 / 22 LSB y 0 / 23 / 0;
  uno de 300 ns, 33 / 692 / 33 LSB y 0 / 23 / 0; dos de 500 ns,
  54 / 1258 / 54 LSB y 0 / 23 / 0; tres de 200 ns, 22 / 463 / 467 LSB y
  0 / 23 / 23, el precio de reaccionar a los tres segundos. Con el PR el LOCK
  se veía el 83 % del tiempo (el 44 % con `LTC 200`), y 465 LSB son en esta
  placa unos 1,5e-8 durante un segundo. Un valor atípico suelto de 500 ns o
  más lo retiene la puerta y no cambia nada en ninguno de los tres. Se
  probaron dos lecturas seguidas y se descartaron: un par patea entonces como
  el PR.
- Sin valores atípicos, el build 72 da la misma fase y el mismo PWM que el
  build 71, segundo a segundo (las dos plantas del algoritmo 11, tres juegos de
  ajustes, tres semillas); `tools/loopsim/run.sh` en ambas plantas: 5,45 /
  5,53 y 7,39 / 7,44 ns, como el build 71.
- Los logs del autor de los builds 68, 70 y 71, 83 horas: ninguna lectura se
  aparta más de 50 ns de la mediana de sus 11 segundos. En esta placa el
  build 72 funciona como el build 71 hasta que pase algo real.
- Todas las configuraciones del host check compilan limpias (20 de 20) y los
  tests de host pasan.
- **El modelo de holdover sobre el log de Dan** (95 h en lock, ganancia de su
  `CT`: 2,508e-12 por LSB), reproducido a través del propio modelo del
  firmware, holdovers iniciados cada 30 min tras 48 h de aprendizaje, error de
  tiempo en µs rms / peor: tras 2 h 0,05 / 0,12 congelado frente a 0,03 / 0,11
  con el modelo, 6 h 0,30 / 0,57 frente a 0,20 / 0,58, 12 h 0,79 / 1,76 frente a
  0,44 / 1,18, 24 h 2,09 / 4,79 frente a **0,87 / 1,96**. Con el calendario del
  propio firmware (una sombra cada 3 h desde las 24 h) el modelo quedó validado
  a las 54 h; el envejecimiento solo fue peor que congelar (4,1 µs rms a 24 h),
  y la segunda entrada apenas cambió nada una vez incluida la presión (BMP, AHT
  y corriente del horno se mueven como una sola en esa placa: |r| = 1,000
  entre cualesquiera dos). Los inicios de
  24 h se solapan: en la práctica un único día independiente.
- **El traspaso tras un holdover**, en `tools/loopsim` (`LOOPSIM_HOLD`, nuevo:
  un holdover de 6 h gobernado por un modelo perfecto) en la planta del 29.09:
  el algoritmo 11 sin él devuelve el DAC 6,14 LSB atrás en su primer segundo y
  su peor fase de la hora siguiente es de 24,0 ns; con él, 0,00 LSB y 11,8 ns.
  Algoritmo 10: −5,14 LSB y 10,3 ns frente a 0,00 y 5,4 ns. Los algoritmos 12 y
  13 salen igual en ambos casos, como debe ser. El movimiento se traspasa en
  cuanto se hace, de modo que está entero antes del primer paso del lazo tras
  el holdover, que la tarea de control ejecuta antes del tic del modelo.
- **Tests de host nuevos** (`tools/hosttests`): `holdmodel` 31/31 (el modelo
  sobre un oscilador sintético: sus tres coeficientes recuperados con un error
  inferior al 1 %, entrenado a las 24 h, validado, un holdover de 24 h 0,08 µs
  frente a 5,6 µs congelado; un sensor ausente, una entrada plana, una copia de
  la presión y un coeficiente absurdo dejados fuera; un hueco; el tiempo hacia
  atrás), `ubxmon` 44/44 (decodificadores y constructores de tramas frente a
  tramas de pyubx2, una implementación independiente; el parser en un flujo con
  NMEA, una falsa sincronización, un checksum erróneo, una trama demasiado
  larga), `holdglue` 47/47 (`gpsdo_holdmodel.cpp` en el tic de la tarea de
  control: mantenido mientras aprende, gobernado después, cada movimiento
  traspasado antes de que termine el holdover, `SP` / calibración / `HM 0` /
  reset / la vuelta de `millis()`, un cambio de `PO`, un sensor de presión
  atascado en un valor fijo, la media hora tras un holdover, una placa sin
  `CT`), `gnssglue` 83/83 (`gpsdo_gnss.cpp` frente a receptores M8T, F9T y 6T
  simulados que confirman sus sondeos como los reales: nada escrito sin nada
  fijado, cada ajuste por los mensajes de la generación anterior o por
  `CFG-VALSET`, `OFF` restaurando, un M8T que rechaza cuatro sistemas, uno que
  rechaza sólo `CFG-NAVX5`, sistemas que ya tiene no enviados de nuevo, fallos
  contados y temporizados, silencio durante un survey-in y en la ventana antes
  de un flanco del PPS, la vuelta de `millis()`, un receptor que no acepta UBX
  y otro que no responde a ningún sondeo). Encontró un error antes de
  publicarse: el contador de sondeos era un `uint8_t`, que da la vuelta antes
  del reintento de `MON-RF` cada 15 minutos que debía alcanzar. `holdover`
  110/110 incluye ahora un fallo de integridad que inicia, mantiene y termina
  un holdover automático, y uno manual mantenido a pesar de él.
- **Dos revisiones independientes**, del código y de estos documentos, por
  revisores que no habían visto escribir ninguno, antes de que saliera el
  build. En el código: el movimiento del modelo llegaba al lazo un paso tarde
  al terminar un holdover (la tarea de control ejecuta el paso del lazo antes
  del tic del modelo, así que los algoritmos 10 y 11 devolvían el código
  antiguo durante un segundo; la simulación de arriba lo traspasaba en el otro
  orden y no lo mostró) — ahora se traspasa movimiento a movimiento; el módulo
  del receptor sondeaba receptores a los que el firmware no envía nada más; un
  fallo de integridad volvía solo cuando `millis()` daba la vuelta, 49,7 días
  después de verse por última vez; el ACK del propio sondeo CFG se tomaba por
  el ACK de la escritura que le seguía, de modo que un M8T que rechazaba cuatro
  sistemas se daba por ajustado; `GE of` fijaba 0°; un cambio de `PO` daba un
  salto en la presión del modelo; la ganancia de `CT` de compilación se tomaba
  por una medida. Cada una, salvo el análisis de la línea de comandos, tiene
  ahora un test que falla al quitar la corrección.
- `tools/loopsim/run.sh` sin cambios: 5,45 / 5,53 y 7,39 / 7,44 ns en las dos
  plantas del algoritmo 11, 0,54 / 0,65 ns en la noche del algoritmo 13,
  2,92 / 3,11 ns en la planta del algoritmo 12; `tools/algoswitch` y
  `tools/spansim` imprimen lo mismo que antes de este cambio, línea a línea. La
  prueba de símbolos sin definir del host check cubre ahora `hm_`, `gnss_` y
  `sensors_`.
- Coste, compilado para el Cortex-M4 contra los stubs del host check: RAM
  estática +2,2 kB (el modelo 1712 B, el módulo GNSS 457 B); en la pila de la
  tarea de control, de los marcos propios del firmware, `hm_tick()` 184 B +
  `hm_core_block()` 464 + `make_pred()` 96 una vez por minuto, y `hm_tick()` +
  `hold_enter()` 376 B más el `snprintf` de la biblioteca C cuando empieza un
  holdover; en la de la tarea GPS `gnss_tick()` 48 B (más `snprintf` cuando
  imprime una línea) y `gnss_feed()` 64; los informes `HM` y `GI` 336 y 328 B
  en la de la CLI; los marcos de los ajustes 16–24 B más profundos (el bloque
  es 20 bytes más largo). `SW` muestra los márgenes reales en una placa, y
  conviene leerlo tras el primer holdover gobernado.
- Una revisión del sketch en busca de defectos, tras las dos anteriores: el
  compilador ARM con `-Wall -Wextra` sobre las configuraciones del host
  check, el analizador estático de clang, las herramientas de host bajo los
  sanitizers de direcciones y de comportamiento indefinido, y una lectura de
  la tarea de control, las calibraciones, la ISR, el contador, el DAC, el
  almacenamiento, los módulos de salud y de zonas horarias y cada número que
  analiza la línea de comandos. Lo que encontró está arriba, en «Corregido».
  `report_test` pasó de 20 a 25 comprobaciones: cuenta, a partir del código
  fuente, los caracteres sueltos que escribe cada informe y falla con el
  margen antiguo. El host check está limpio y las demás pruebas de host no
  cambian; las simulaciones del lazo, de span y de cambio de algoritmo no
  compilan los archivos que esto tocó. Coste: 320 bytes de RAM (dos búferes
  de informes).
- La copia de ajustes: `setbak_test` (35 comprobaciones) ejecuta las ramas
  EB / EL de `dispatch()` extraídas del código fuente - un registro de una
  placa a otra byte a byte, un registro antiguo de 376 bytes y cada rechazo;
  tres fallos introducidos a propósito (sin comprobar el CRC, sin comprobar
  el orden, un byte de más) lo hacen fallar cada uno. `tuner_backup_test.py`
  (22) ejecuta las tres funciones de formato del tuner sin Qt. El propio
  tuner se ejecutó sin pantalla (PySide6 6.12, pyqtgraph 0.14) contra el
  código EB / EL del firmware compilado para el PC: copia, restauración en
  una placa vacía, los rechazos, una línea perdida, un firmware que no
  responde, telemetría entre las líneas; y en cada gráfica un clic, Esc, un
  arrastre y el botón derecho. El host check está limpio. Coste: unos 420
  bytes de RAM (el búfer del registro). En la placa de Jaroslaw (11.11): una
  copia hecha con el build del 10.11 19:53 - el analizador del tuner acepta
  el archivo (400 bytes, layout 6, CRC32 D3765365), byte a byte el volcado
  `EB` de la captura de esa noche; la restauración aún no se ha probado en
  una placa.
- Compilado en el IDE de Arduino (Jaroslaw, 10.11): 331 696 bytes de programa
  (63 %; el límite del sector 7 es 393 216, así que sobran 61 520) y 55 908
  bytes de variables globales (42 %). El build 71 tenía 303 364 bytes de
  programa. El build de la placa de Jaroslaw desde el 11.11 (compilado a las
  00:02:56, con la comprobación del flash y la corrección del CLI), en el
  IDE de Arduino: 333 088 bytes de programa (63 %; sobran 60 128) - 333 576
  según el banner - y los mismos 55 908 bytes de variables globales (42 %).
- La corrección del CLI: un arnés que compila `gpsdo_cli.cpp` para el PC con
  todos los demás módulos del firmware (stubs que graban para el core,
  vacíos para el hardware) ejecutó 103 comandos - cada manejador que imprime
  un número, lectura y ajuste - antes y después: cada respuesta tiene el
  mismo texto, solo con los saltos de línea movidos, y cada una termina
  ahora su línea. El tuner, alimentado sin pantalla con las respuestas de
  ambas versiones, rellena desde cualquiera las doce casillas de etapa de LL,
  las del PID y los valores de Lars. La comprobación del flash:
  `fwcheck_test` (21) ejecuta su parte pura - el CRC con la palabra de
  referencia leída como borrada (el valor de control estándar del CRC-32 y el
  CRC simple de la imagen tal como se grabó), el primer arranque, los
  siguientes, un bit cambiado en el programa o en la palabra, un trozo de
  sector borrado, otra imagen grabada, un CRC de FFFFFFFF; tres fallos
  introducidos a propósito lo hacen fallar cada uno. El bucle de parada se
  ejecutó con entrada guionizada: solo `RUN` lo libera. En el compilador ARM
  la palabra de referencia queda en una sección propia de solo lectura, con
  FFFFFFFF. El host check está limpio. En la placa de Jaroslaw (11.11) el
  primer arranque tras la grabación registró CF75AFD9 y el siguiente leyó
  OK, y `LL`, `FA`, `LP` y `LTO` respondieron en una línea cada uno; la
  parada misma aún no se ha visto en una placa.
- La puerta de arranque del tuner: `tuner_startup_test.py` (20
  comprobaciones, nuevo; en `run.sh`) la alimenta con el arranque de una
  placa línea a línea - un arranque, una placa ya en marcha, sin receptor
  (6 s de silencio en setup() y ningún informe), un sondeo de velocidad
  lento, una placa detenida por su comprobación del flash y puesta en marcha
  con `RUN`, un segundo reinicio, informes con tabuladores, una placa que no
  calla nunca. El propio tuner, sin pantalla y con un puerto simulado, pasó
  los mismos casos por su ventana real (30 comprobaciones): la lectura
  empieza 1,5 s después de la última línea de arranque, con los mismos 25
  comandos cada 150 ms, y un reinicio a mitad descarta el resto y vuelve a
  leer tras el arranque; `EB: end` y `EL: restored` se registran antes de
  las líneas que llegan con sus diálogos abiertos. Las pruebas anteriores
  del tuner pasan como antes (copia y restauración contra el código EB / EL
  del firmware, 31; los analizadores, 12).
- La comprobación del survey-in al arrancar: `svinboot_test` (29
  comprobaciones, nuevo; en `run.sh`) ejecuta la decodificación de NAV-STATUS
  y la decisión, extraídas de `gpsdo_gps.cpp`, sobre lo que un receptor puede
  responder tras un reset: un survey terminado con `active` bajado o aún
  subido, un fix solo de tiempo sin estado del survey, un survey propio recién
  empezado, nada. Ejecuta también las propias consultas, TIM-SVIN y NAV-STATUS
  con `send_ubx()` y `ubx_cksum()`, contra un receptor que solo responde
  cuando se le pregunta: tarde (el primer TIM-SVIN a los 700 ms, cazado por el
  segundo), detrás de NMEA y de un ACK, con una trama cortada antes o después
  de las banderas, o nunca. La pregunta de NAV-STATUS alarga el arranque una
  fracción de segundo, medio segundo como mucho. La comprobación en host está
  limpia en las 20 configuraciones.
- El envío del tuner: `tuner_pacing_test.py` (11 comprobaciones, nuevo; en
  `run.sh`) ejecuta el hilo del puerto del tuner sobre un puerto simulado que
  responde a cada comando. Los 15 comandos de Read all salen en orden cada
  0,17 s (antes, todos a la vez), vuelven todas las respuestas y un comando
  suelto sale enseguida. Lo mismo sobre el hilo real de Qt también pasa, igual
  que las pruebas anteriores del tuner.
- En hardware (la placa de Jaroslaw, algoritmo 13). El build del 10.11 19:53 -
  anterior a la comprobación del flash y a la corrección del CLI - funcionó
  16 h 03 min durante la noche (10-11.11), 57 785 informes sin huecos ni
  reinicios. Tras la primera hora, la sd de fase del detector fue 2,25-2,31
  ns en ventanas de 6 h (build 70: 2,0-2,3), la fase del filtro como mucho
  8,6 ns (el 99 % dentro de 4,6), un rechazo en 15 h, ningún holdover ni
  modo de perturbación; el PWM se movió 26 LSB en las dos últimas horas
  mientras la caja se calentaba 1,3 °C, con la fase dentro de 5,5 ns. Desde
  un reinicio, dentro de ±10 ns tras 9 min 9 s con un armado del picDIV
  (build 70: 8 min); durante ese enganche la puerta rechazó 113 lecturas y
  cedió 9 veces: ceder solo ensancha la fase, el límite conocido de la
  puerta del build 71. El build del 11.11 00:02:56 (CRC32 CF75AFD9) arrancó
  dos veces: el primer arranque registró su CRC y el segundo leyó OK. Aún no
  probados en una placa: la parada y `EL`.
- En hardware, 11-13.11 (la placa de Jaroslaw, algoritmo 13, build 72 del 11.11
  00:02:56): 46 h 40 min, 168 027 informes sin huecos ni reinicios. La puerta
  de arranque del tuner funcionó: todo el arranque está en la captura, antes
  de la primera consulta. Desde el reinicio, dentro de ±20 ns tras 7 min 23 s,
  pero dentro de ±10 ns solo tras 46 min 43 s: el survey-in duró esta vez 44
  minutos (7-12 m frente al objetivo de 5 m; el firmware dejó de esperar a los
  15 minutos y el receptor terminó a los 44:27), y hasta entonces el ruido de
  fase del detector fue de 7,5 ns rms, frente a 2,2 ns en Time Mode. Tras la
  primera hora (45,7 h): fase del filtro 1,65 ns rms, como mucho 7,6 ns (el 99
  % dentro de 4,3); sd de fase del detector 2,04-2,43 ns en ventanas de 6 h;
  ni un rechazo, ningún holdover ni modo de perturbación; el PWM dentro de
  40916-40942 mientras la presión bajaba de 993 a 978 hPa. Los primeros datos
  del modelo de holdover en una placa: su ajuste tras 46 h (envejecimiento
  −10,1 LSB/día, presión −1,57 LSB/hPa, BMP −5,2 LSB/°C) coincide en signo y
  tamaño con un ajuste independiente a la captura, pero dos días de presión
  bajando casi sin pausa no separan el envejecimiento de la presión, y sus
  holdovers virtuales aún no superan a un DAC congelado (tras 6 h ±3,32 µs
  frente a ±2,93 µs). Así que se queda en `CHECK` y no gobierna, como debe.
- En la placa V3 de Dan con un OCXO Trimble (Jaroslaw, 14-16.11; algoritmo 13;
  el build con la comprobación del survey-in, CRC32 77275B12, 334 296 bytes
  según el rótulo): en los dos resets el receptor respondió
  `survey valid=1 active=0` (1220 s y 4997 mm, luego 301 s y 3920 mm), y el
  firmware dejó el survey en paz:
  `already in Time Mode … - not restarting it`, y Time Mode en todos los
  informes desde el primero. NAV-STATUS quedó sin respuesta en sus 500 ms las
  dos veces (`no fix status`); decidió el estado del survey. Tras la primera
  hora de una carrera de 11,5 h y otra de 23 h: fase del filtro 1,33 y 1,43 ns
  rms, sin holdover, nunca el modo de perturbación. El ruido propio del
  detector es el de la placa de Jaroslaw (2,08 ns frente a 2,22), pero un 1-2
  % de sus lecturas cae 8-17 ns fuera, en la propia tensión; la puerta rechazó
  unas 25 por hora, ninguna en la placa de Jaroslaw.
- El reinicio del receptor y los límites del survey-in, en un PC
  (`tools/hosttests`): `gpsrestart_test` (150 comprobaciones) ejecuta la
  configuración del build 72 y `GR` contra un M8T simulado que solo habla a su
  propia velocidad y que, tras un `UBX-CFG-RST`, vuelve tal como se guarda a
  sí mismo — a 9600 baudios, con todo su NMEA activado, sin survey-in, sin
  nada de lo que escribió el firmware — y comprueba que cada ajuste se envía
  de nuevo, que el survey-in empieza el último con `SVT` y `SVA` tal como
  estén entonces, la navBbrMask de cada arranque, solo `vTaskDelay()` en la
  tarea y los promedios del lazo vaciados; que un survey-in sigue los límites
  con los que empezó; que a un receptor sin UBX se le vuelve a configurar, no
  se le reinicia; y que uno que solo acepta `CFG-TMODE` recibe la varianza.
  `svlimits_test` (29 comprobaciones) lee metros al milímetro como `SVA`;
  `holdover_test` (142 comprobaciones) pasa a holdover durante un reinicio y
  vuelve con 10 s de referencia limpia; `gnssglue_test` (123 comprobaciones)
  lee `MON-VER` de un M8T, un F9T y un 6T, rechaza una respuesta con una suma
  de comprobación errónea y sigue aceptando las tramas que vienen después, y
  tras un reinicio vuelve a leer el receptor, a escribir los ajustes y a pedir
  `MON-VER`; `setbak_test` (37 comprobaciones), el registro de 428 bytes.
  `tools/hostcheck` compiló las 20 configuraciones para el STM32 sin avisos.
  Todavía no en una placa.
- El modo de prueba y su revisión, en un PC (`tools/hosttests`):
  `testmode_test.py` (136 comprobaciones, nueva; en `run.sh`) obliga a las
  listas de rechazos a cubrir cada manejador de la consola que guarda, prueba
  el rechazo en 41 casos, ejecuta `TEST` y `SP` como una sesión — el vaciado
  pedido mientras el modo de prueba aún rige, ningún paso con las medias de la
  prueba, el código devuelto hasta su último bit — y lee las condiciones de la
  tarea de control, las estadísticas de corrección, las pantallas, el modelo
  de holdover y los datos en vivo; falló en cada una de ocho versiones
  estropeadas a propósito. `holdglue` 56/56: el modelo deja de guiar en una
  prueba, vuelve a guiar tras `TEST OFF` en un holdover que continúa y no
  aprende nada durante media hora. `tuner_help_test` 350/350; el tuner sin
  pantalla (la etiqueta de estado, la Ayuda). `tools/hostcheck` compiló las 20
  configuraciones para el STM32 sin avisos. El código y los documentos los
  revisaron dos agentes independientes, y cada hallazgo se comprobó en el
  código antes de corregirlo. Todavía no en una placa.

- Un receptor que pierde sus ajustes, qué es, y las cinco velocidades, en un
  PC (`tools/hosttests`): `gpsrestart_test` (513 comprobaciones; 150 antes)
  ejecuta ahora también el bucle de la tarea del GPS contra el receptor
  simulado, que puede reiniciarse solo — calla un momento y vuelve a la
  velocidad que guarda, con los números de su survey congelados — y responde a
  `MON-VER`. El caso del 19.11 se detecta por el survey que se detiene y se
  vuelve a configurar sin reinicio; un reinicio tras terminar el survey, por
  el tiempo de funcionamiento, y se hace un survey nuevo pese al `valid=1`
  antiguo; uno que vuelve a 9600, 19200, 57600 o 115200, tras 10 s de
  silencio, y se le encuentra ahí; una segunda pérdida en 10 minutos y una
  durante una calibración esperan; un `GR` pedido mientras tanto lo hace todo;
  a un receptor ausente durante 8 minutos se le encuentra 10 minutos después.
  A un NEO-M8N no se le envía survey-in, a un u-blox 6 solo `CFG-TMODE`, a un
  F9 solo `CFG-VALSET`, y un ZED-F9P se intenta. Y el receptor se encuentra a
  cada una de las cinco velocidades con `MON-VER` leído a ella, uno que solo
  envía UBX escuchando; uno que arranca 3 s tarde no se toma a 38400, y uno
  que rechaza el cambio se queda a 9600 sin perder nada. Cada una de 19
  versiones rotas a propósito del código nuevo lo suspendió, la detección
  antigua entre ellas. `gnssglue_test` (157 comprobaciones) reconoce un
  reinicio por el tiempo de funcionamiento de NAV-STATUS en un M8T y un F9T,
  pero no un `GR`, el desbordamiento de ninguno de los dos relojes, el túnel
  ni un cambio de sistemas, y lee `MON-VER` antes del planificador sin
  suspender las tareas; `ubxmon_test` (59) el tiempo de funcionamiento, la
  generación por la versión de hardware o de protocolo y el tipo por el
  firmware; `svinboot_test` (36) la decisión tras un reinicio;
  `tuner_gnss_test.py` (29) la línea nueva del informe, y el tuner, ejecutado
  sin pantalla, siguió una configuración de su primera línea a `GI`.
  `tools/uartsim` limpio en los 25 pares, NMEA y UBX, con los errores de trama
  descartados y conservados, y `tools/hostcheck` compiló las 20
  configuraciones para el STM32, sin avisos. Todavía no en una placa.
---

## [v1.08] — publicado 2026-11-04 (build 71)

Publicado como build 71: `GPSDO v1.08.71rt`. Siguen los catorce builds desde
v1.07 (58–71), del más reciente al más antiguo, cada uno escrito tal como se
midió. En resumen:

- **La mayor parte del trabajo fue al algoritmo 13, el filtro de Kalman.**
  Supera ahora al algoritmo 11 en la placa del autor (build 61); lee el
  detector por debajo de su ventana y se fía menos de una lectura cuanto más
  lejos del cero está (66); su arranque en frío ya no paga por un `KT` largo
  (67); su controlador vuelve a trabajar con `KC` = `KT`/3 (68), y con `KF`
  (16 s) mientras dura una perturbación (69). En la placa de Dan Wiering, con
  `KT 1000` y frente a un rubidio: 2,9·10⁻¹² a 20–40 s y 1,5·10⁻¹³ a
  40 000 s (build 70).
- **El detector de fase se lee en el flanco del PPS**, de una recta a través
  de toda la ráfaga, con el chip en silencio y el convertidor manejado por sus
  registros (61–64): en la placa del autor su ruido blanco bajó de 2,07 a
  1,14 ns y desapareció el pico cada 233 s. El ajuste deja fuera hasta veinte
  conversiones perturbadas (70), y un tercio de la ráfaga cuando el detector
  capta los 10 MHz (71); la curvatura típica de la placa sigue al nivel del
  detector (71).
- **Un arranque lejos del punto de trabajo se asienta** (65–66): el live store
  guarda el punto de trabajo y su span, un anillo de flash lleno ya no pierde
  los ajustes, y cada uno de los 264 arranques en frío del simulador se asienta
  con un solo armado del picDIV.
- **Del fork de Zsolt Zsiros (68):** el holdover y el picDIV necesitan el
  pulso del GPS además del fix, `LC` arma una vez y espera, el informe va al
  USB y al Bluetooth por separado, el túnel del GPS sigue el ritmo de un
  receptor rápido, y un termómetro LM75 se lee y se registra.
- **Cosas menores:** los molinillos de los displays LED ya no duplican la
  carga de la CPU y `DAC` imprime la portadora real (67); el pin PWM se
  mantiene bajo mientras el AD5680 maneja el EFC (69); `CT` y el módulo de
  span solo creen los números que deben (58); `LB` cuenta qué fue de cada
  segundo desde el arranque (63–71); el tuner dibuja la tensión de control que
  pide el lazo (60); los comentarios del código se releyeron contra el código
  y se quitó el código muerto (59).

Build 71, `GPSDO v1.08.71rt`: dos cosas que mostraron las pruebas de saltos
del 26–27.10 y las ráfagas de Dan del 23–28.10. El ajuste de la recta del
detector deja fuera un tercio entero de la ráfaga cuando una de cada tres
conversiones se aparta a la vez — un acoplamiento de los 10 MHz — en vez de
leerla desviada varios códigos o rechazarla. La curvatura típica de
la placa, con la que el ajuste juzga cada ráfaga, sigue ahora el nivel del
detector cuando este se mueve, así que un salto ya no hace rechazar sus
ráfagas por curvadas. Además, `KL` y `KT` dejan de tomar una Q en su techo
como motivo para acortar `KT`. La compuerta del algoritmo 13 es la del build
70: hacerla ceder al cuarto rechazo de un salto, como hacía este build en su
primera versión, la hizo ceder siete veces en un solo salto en la placa, y
cada versión que cedía una sola vez salía peor que el build 70 en otro sitio
(véase Rechazado).

### Cambiado (build 71)

- **Una de cada tres conversiones, fuera entera.** En algunas ráfagas las
  conversiones se suceden cada 16⅔ ciclos de los 10 MHz (en otras cada
  ~17,7: el convertidor va con el reloj de la MCU), así que una de cada tres
  encuentra los 10 MHz en el mismo punto de su periodo, y un detector que
  capta sus flancos tiene un tercio de la ráfaga desplazado los mismos pocos
  códigos. En la placa de Dan ese tercio estaba 17–30 códigos arriba (24 y
  28.10) o 7,5 abajo (23.10), y los otros dos coincidían. Arrastraba la recta
  un tercio de su desplazamiento, y más cuando se desvanecía a lo largo de la
  ráfaga: el 24.10 una ráfaga salió 13 códigos alta con todas las
  conversiones usadas, y otra tuvo 21 conversiones fuera de la recta una a
  una y se rechazó. Ahora, en la primera recta y antes de descartar ninguna
  conversión suelta, cada tercio se toma por la mediana de sus residuos, y el
  más alejado de los otros dos se deja fuera si se aparta de su media más de
  6 códigos (`LTIC_FIT_THIRD`) y tres veces el ruido propio de la ráfaga
  (`LTIC_FIT_THIRD_SIG`; el ruido se toma alrededor de la mediana de cada
  tercio, así que el desplazamiento no lo infla), siempre que esos dos no
  difieran más que eso ni más que la mitad de la distancia, y dos de cada tres
  de sus propias conversiones estén al menos a la mitad de esa distancia. No
  cuesta ninguno de los veinte descartes, que quedan para las perturbaciones.
  Con el ajuste del firmware, las cuatro ráfagas de Dan con ese tercio se leen
  ahora sobre una recta por los otros dos: 24.10 A, antes rechazada; 24.10 B,
  12,7 códigos más abajo que en el build 70; 28.10, 1,7 más abajo; 23.10,
  2,2 más arriba. Sus otras cinco ráfagas y las once del autor se leen
  exactamente como antes.
- **La curvatura típica de la placa sigue el nivel.** En la placa del autor
  la curvatura de una ráfaga no es una sola cifra: crece al bajar la lectura,
  ~0,19 códigos por código (~0,23 por ns de fase; de −5 códigos cerca de 2340
  a +10 cerca de 2280, 26–27.10). Un salto de frecuencia del oscilador aleja
  la fase 60–100 ns durante minutos, y la curvatura típica lo seguía a lo
  sumo a un treintaidosavo de código por segundo: entre dos `LB` separados 16
  minutos, durante los dos saltos del 27.10, se rechazaron 131 ráfagas por
  curvadas y se mantuvo 77 veces la lectura anterior, justo mientras el lazo
  traía la fase de vuelta. Ahora se guardan también las curvaturas de las
  últimas 15 ráfagas dentro de la banda de `LC` (`LTIC_BEND_WIN`), y cuando
  su mediana se aparta más de 3,5 códigos de la típica, la típica pasa a ella
  de inmediato; si no, se sigue como antes. Un modelo de esos 16 minutos (la
  curvatura de cada segundo a partir del nivel registrado, 1,5 códigos de
  dispersión, la compuerta como en el firmware) rechaza 270–290 siguiendo
  como antes y 14–21 ahora; con un nivel que no se mueve, la mediana no se
  aparta tanto ni una vez en doce horas con 2,1 códigos de dispersión (la
  placa del autor) y 0–12 veces con 3 códigos, a cambio de ~1 % más de
  ráfagas rechazadas.
- **`KL` y `KT` ya no aconsejan acortar `KT` por una Q en su techo.** `KL`
  llamaba al ratio de adaptación `wants more Q` / `wants less` y en el techo
  decía que "innovations want a loop faster than KT"; la nota de `KT` por
  encima de 200 s decía que se acortara si `KL` mostraba Q en su techo con la
  fase vagando. En la placa de Dan (28–29.10) `KT 1000` se quedó en el techo
  y aun así fue mejor que `KT 500`: ADEV plana en 2,9·10⁻¹² de 40 a 400 s,
  donde 500 s tenía una joroba de 4·10⁻¹² a 100–150 s. Lo que empuja Q hacia
  arriba viene tanto de la deriva lenta del lado GPS, o del detector, como del
  oscilador, y un lazo más rápido la copia. El ratio dice ahora
  `Q pushed up`, `Q pushed down` o `consistent`, la línea del techo dice que
  las innovaciones son mayores de lo que explica el modelo del oscilador y
  que eso solo no es motivo para acortar `KT` (compare la ADEV), y la nota de
  `KT` dice que se juzgue por la ADEV, un turno con cada valor. Se corrige la
  frase del manual "un lazo que se queda ahí todo un turno le está diciendo
  que `KT` es más largo de lo que este oscilador soporta".

### Añadido (build 71)

- **`LB`** cuenta desde el arranque en cuántas ráfagas se dejó fuera un tercio
  y cuántas veces la curvatura típica se movió de golpe (`every third
  conversion left out N, typical bend moved N`), y para la ráfaga mostrada
  dice qué tercio se dejó fuera y cuánto se apartaba (`every third conversion
  from #0 left out: +29.6 codes off the other two`), o a qué distancia está
  el más alejado (`thirds kept: the furthest -0.5 codes off the other two`).

### Rechazado (build 71)

- **Hacer ceder la compuerta del algoritmo 13 al cuarto rechazo de un salto.**
  Diez rechazos seguidos son la prueba de la propia compuerta de que lo
  erróneo es el estado y no los datos, y al comienzo de un salto el lazo se
  quedaba quieto 18–26 s (`SP`, 26–27.10). El build 71 en su primera versión
  hacía ceder la compuerta también al cuarto rechazo seguido, si cada uno
  estaba del mismo lado que el anterior y no más cerca del filtro
  (`kf_runaway_step()`). En la placa del autor (30.10, `SP` +95 LSB, `KF 16`)
  la fase llegó a −58 ns y volvió dentro de ±10 ns a los 3,1 minutos, frente a
  −62 ns y 4,0 minutos con +90 LSB en el build 70 — pero la compuerta cedió
  siete veces en 80 s, con 31 lecturas rechazadas, y el PWM saltó ~30 LSB en
  cada una. Ceder ensancha solo la fase del filtro: toma la lectura, se queda
  con su frecuencia y en pocos segundos vuelve a alejarse. Diez rechazos ceden
  una sola vez, porque para entonces la fase se ha alejado lo bastante como
  para que el término de fase del controlador iguale más o menos el salto. Al
  filtro se le puede enseñar también la pendiente de la racha (su covarianza
  ensanchada a lo largo de la fase y la pendiente de la racha): en
  `tools/loopsim` un salto de +95 LSB cede entonces una vez y llega a −21 ns
  en vez de −59, y vuelve dentro de ±10 ns a los 45 s en vez de 283. Pero el
  lazo apaga entonces una perturbación más deprisa de lo que la muestra la
  media de 100 s de TIM2, y la prueba de confianza del detector, que espera
  que la fase se mueva como dice esa media, condenó a un detector sano: en 8
  de 16 reproducciones de la caída del 21.10 (en 5 de ellas el lazo quedó
  ciego más de diez minutos, el peor 56) y en 6 de 8 pasadas de un pulso de
  120 s con `KF 0`. Los pulsos de 10–60 s se tomaban además por saltos y se
  pasaban (+16 ns frente a +10 con 300 LSB durante 10 s). Versiones más
  estrechas — la pendiente a media fuerza, solo en una segunda cesión, o la
  frecuencia sola sin su vínculo con la fase — salieron peor que el build 70
  en 9–19 de 42 casos (21 perturbaciones, `KF 16` y `KF 0`, ocho semillas);
  limitar las cesiones tempranas a una–tres por perturbación dejó el salto
  8–12 ns más hondo que el build 70, y una racha de cinco a ocho siguió
  cediendo de media 2,5–6,5 veces por salto (build 70: 1,5). Así que la
  compuerta es la del build 70 y compila al mismo código; enseñarle la
  pendiente espera a una prueba de confianza que tenga en cuenta la
  perturbación (`doc/TODO_v1.06.md`, punto 178).

### Verificación (build 71)

- Las nueve ráfagas de Dan (21–28.10) y las once del autor (26–27.10) por
  `ltic_fit()` del firmware, compilado como en el build 70 y en el 71: las
  cuatro con un tercio apartado se leen como arriba, a 0,01 código de una
  recta por los otros dos, y con la compuerta de curvatura en la típica que
  mostró `LB` ninguna se rechaza; las dieciséis restantes salen como en el
  build 70 hasta la última cifra.
- Ráfagas sintéticas, mil por caso: con un tercio apartado 15–30 códigos
  (creciente o menguante a lo largo de la ráfaga) y hasta 8 perturbaciones,
  968–1000 se leen a menos de 5 códigos donde el build 70 leía 184–541; con
  12–16 perturbaciones 763–984 frente a 296–471; con un tercio a 8 códigos
  758–961 frente a 753–884. Sin tercio apartado no se deja nada fuera y los
  dos builds coinciden ráfaga a ráfaga; con 4 códigos, una ráfaga de 5000
  perdió un tercio. Los juegos de perturbaciones del build 70 (12–28
  perturbaciones, cuatro semillas de mil) salen idénticos.
- `tools/lticsim`: todas las comprobaciones pasan con 27, 5 y 100 ms de
  caída, incluidas nueve nuevas (un tercio 30 arriba y 8 abajo, fuera; 4
  códigos, se queda; tercios +30/−15/0, ninguno fuera; un tercio con diez
  picos además; una curvatura que se mueve, seguida; una ráfaga rara y las
  del raíl, no; el −8 de una placa, encontrado al arrancar); las cifras
  anteriores del modelo son idénticas a las del build 70. Cifras nuevas: un
  tercio apartado 8–30 códigos se deja fuera en 999–1000 ráfagas de 1000; un
  salto que mueve la curvatura, 93 rechazadas siguiendo como antes, 7 ahora;
  una curvatura quieta con 3 códigos de dispersión se mueve 5 veces en doce
  horas.
- `tools/loopsim`: `gpsdo_algorithms.cpp` compila al mismo código que en el
  build 70 (`.text`, `.data`, `.bss` y `.rodata` byte a byte), así que cada
  cifra del lazo es la del build 70.
- `tools/hosttests`: los siete programas pasan (`kfdist` con las 23
  comprobaciones del build 70); hostcheck limpio en las 20 configuraciones. La
  RAM estática crece 396 bytes, el marco de pila del ajuste 32.
- El código se revisó de forma independiente; se corrigieron dos comentarios
  que afirmaban más de lo que hace el código, y la ventana de curvatura pasó a
  impar (15), así que su mediana es siempre la curvatura de una ráfaga.
- Las pruebas de saltos del 26–27.10 (build 70, placa del autor, `SP` +82 y
  +90 LSB): con `KF 16` la fase llegó a −58 y −62 ns y estaba dentro de
  ±10 ns a los 4,4 y 4,0 minutos; con `KF 0` a −86 y −96 ns, dentro de ±10 ns
  por primera vez a los 13 y 16 minutos, se pasó +14 y +12 ns y estaba dentro
  para siempre a los 25–27 y 32 minutos. `KF 16` sigue siendo el valor por
  defecto.
- En la placa del autor (29–30.10, build 71 en su primera versión; lo que se
  queda no ha cambiado desde entonces): 18 horas sin reinicio. `LB` contó
  después ningún tercio dejado fuera — ninguno en 21,7 h, ambos saltos
  incluidos, y el tercio más alejado a 3,4 códigos como mucho en 24 ráfagas —
  y 15 movimientos de la curvatura típica en esa pasada (el aterrizaje tras el
  arranque cruza ~600 códigos de nivel), 29 tras dos saltos `SP`. Rechazadas
  por curvadas: ~13 ráfagas en todo el salto con `KF 16` y ~29 en el de `KF
  0`, frente a 131 en 16 minutos de los dos saltos del 27.10. En
  funcionamiento en calma, 14 ráfagas sueltas en 17 horas se rechazaron por
  curvadas (build 70: una en 20 horas la semana anterior); sin ningún tercio
  fuera, es la compuerta de curvatura del build 70 — la curvatura típica solo
  salta cuando la mediana de 15 ráfagas se aparta 3,5 códigos, y cerca del
  enganche oscila ~0,5 código — sobre curvaturas que cerca del enganche se
  dispersan ~1,8 códigos, frente a 1,2 el 04.10. Pila de FreqRelay: 102 de 192
  palabras libres.
- De nuevo en la placa del autor (31.10–1.11, el build 71 tal como queda, CRC
  de la imagen 8EED4610): 25 horas sin reinicio. Dos saltos `SP` con
  `KF 16`, +77 y +79 LSB: la compuerta cedió una vez en cada uno, tras diez
  rechazos, 21 y 23 s después del salto; la fase llegó a −54 y −59 ns y
  estaba dentro de ±10 ns a los 4,4 y 4,2 minutos, sin pasarse (build 70,
  +82 y +90 LSB: 19 s, −58 y −62 ns, 4,4 y 4,0 minutos). `LB`: ningún tercio
  dejado fuera en 25 h, el más alejado de 21 ráfagas a 4,3 códigos de los
  otros dos; la curvatura típica se movió 27 veces en las primeras cinco
  horas, aterrizaje tras el arranque incluido, 9 en los dos saltos y ninguna
  en las 18 horas en calma que siguieron; en los saltos se rechazaron por
  curvadas ~17 y ~11 ráfagas. En esas 18 horas, 22 ráfagas sueltas se
  rechazaron por curvadas, y cada vez se mantuvo un segundo la lectura
  anterior, con la fase a 1,60 ns rms (build 70 el 25–26.10: una en 20
  horas, 1,66 ns). Sin nada dejado fuera ni movimientos, el build 71 lee
  cada ráfaga como el build 70, y el ruido de medida que usa el filtro creció
  esos mismos días (R, mediana 1,56 ns el 25–26.10, 1,68 el 29–30.10, 1,83
  ahora — entre los dos últimos con el mismo código): se volvieron más
  ruidosas las ráfagas, no la lectura.

### Al publicar (2026-11-04)
- La chuleta de comandos del tuner incluye `KC` y `KF` (algoritmo 13), `LB` y
  `LRM` (el detector) y `MM` (algoritmo 12), que le faltaban; la `H` del
  firmware ya los listaba.
- El registro de arranque de los manuales muestra el rótulo del build 71, con
  la línea `image CRC32` explicada, y el ejemplo de la barra de estado del
  manual del tuner es del build 71; un build de la v1.08 ocupa unos 300 KB
  (303 364 bytes), no los 265 KB que decía el manual.
- No cambió código: el firmware es el build 71 tal como quedó el 30.10 (CRC
  de la imagen 8EED4610 en la placa del autor).

Build 70, `GPSDO v1.08.70rt`: el ajuste de la recta del detector puede dejar
fuera veinte conversiones en vez de doce, y las notas dejan de culpar a la
portadora del PWM de las perturbaciones de Dan. Esas perturbaciones llegan en
pares separados unos 21 µs, cuatro o cinco por ráfaga, de algo ajeno al GPSDO
que conmuta a unos 23 kHz: siguieron cuando el build 69 ya mantenía en bajo el
pin del PWM, también con la retroiluminación en `BL 100`, e iban y venían
según la hora del día (el sospechoso es su inversor solar). Con doce
exclusiones, una ráfaga con seis pares o más se rechazaba y se mantenía la
última lectura; con veinte se lee — a 0,2 códigos de una recta robusta, en las
ráfagas que envió.

### Cambiado (build 70)

- **El ajuste del detector puede dejar fuera veinte conversiones**
  (`LTIC_FIT_DROPS` 12 → 20). Durante 57 horas, del 23 al 25.10, una quinta
  parte de los segundos de la placa de Dan se rechazó como "off the line" y
  se mantuvo la última lectura. Con el ajuste del propio firmware, las dos
  ráfagas rechazadas que envió y que llenaban los pares de perturbaciones
  (21.10 y 25.10) se leen ahora con 18 y 15 conversiones fuera, a 0,2
  códigos de una recta robusta; las otras seis que envió se leen exactamente
  como antes, igual que una ráfaga limpia, que no deja ninguna fuera (la del
  autor: 63–64 de 64 usadas). En ráfagas sintéticas con 13 a 18
  perturbaciones de 15–50 códigos, ahora se leen 947–1000 de cada mil con
  menos de 5 códigos de error, donde con doce se leían 0–23. Una ráfaga
  empezada cuando el pulso aún se apagaba deja fuera hasta 18 de esas
  conversiones en el modelo de `tools/lticsim`; más allá la rechaza su
  curvatura, como a un pulso que aún carga.
- **Lo que no cambia.** Una ráfaga con tantas perturbaciones puede a veces
  asentarse en una recta desplazada unos códigos, porque el MAD con el que
  el ajuste juzga crece con ellas; con doce pasaba igual de a menudo (0–94 de
  cada mil de 13 a 20 perturbaciones, igual en ambos con una diferencia de
  dos como mucho). Y de dos ráfagas con una de cada tres conversiones alta —
  un acoplamiento de 10 MHz en la placa de Dan, 24.10 —, una sigue teniendo
  21 conversiones fuera de la recta y se rechaza, y en la otra el
  acoplamiento se debilita a lo largo de la ráfaga, el MAD crece con él y la
  ráfaga entera pasa, unos 13 códigos alta, igual que con doce.

### Corregido (build 70)

- **Las notas sobre las perturbaciones de Dan.** Los builds 67–69 las
  atribuían a la portadora del PWM del EFC (build 69: a su segundo armónico,
  23,4 kHz). La portadora era real — funcionaba con `EXT` hasta que el
  build 69 mantuvo el pin en bajo —, pero las perturbaciones no son ella:
  siguieron con el pin en bajo. Las entradas del build 69 de abajo, el
  manual, el README y los comentarios del código ya lo dicen.

### Verificación (build 70)

- Las ocho ráfagas de Dan (21–25.10) por `ltic_fit()` del firmware,
  compilado con doce y con veinte exclusiones: las dos rechazadas por pares
  de perturbaciones ahora se leen (18 y 15 fuera, −0,2 y 0,0 códigos de una
  recta robusta), las dos del acoplamiento de 10 MHz salen como antes (una
  rechazada, la otra leída unos 13 códigos alta), y las otras cuatro se leen
  igual hasta el último dígito.
- Ráfagas sintéticas, cuatro semillas de mil para cada número de 12 a 20
  perturbaciones: las cifras de arriba. Con hasta 12 perturbaciones ambos
  builds coinciden ráfaga a ráfaga.
- `tools/lticsim`: todas las comprobaciones pasan con 27, 5 y 100 ms de
  decaimiento. "20 picos fuera" y "21 rechazados" siguen el nuevo límite. Un
  pulso que se apaga queda fuera hasta 18 conversiones y se rechaza en 21
  (por su curvatura): la comprobación del modelo estaba una conversión por
  dentro del límite, y con veinte la cola de este modelo la rechaza su
  curvatura desde 19, así que ahora toma 18. Sus corridas de ruido y cifras
  de rechazo son idénticas a las del build 69.
- `tools/hosttests` como en el build 69 (7 programas); hostcheck limpio en
  las 20 configuraciones.
- El build 69 en las placas. En la del autor: 26 horas del 22 al 24.10 en
  dos corridas, sin `KAL: disturbance` y sin `KF` en ninguna línea `Learn:`;
  tras la primera hora la fase del filtro quedó por debajo de 9,4 ns (el
  umbral es 20 ns), desviación de fase 2,1–2,3 ns como en el build 68. En la
  V3 de Dan: el informe de `DAC` muestra `PWM pin PB9 held low`, ninguno de
  los dos puntos de prueba del PWM tiene los 11,7 kHz, y con `KT 1000` /
  `KC 0` la ADEV queda plana en unos 3·10⁻¹² de 8 a 400 s — el nivel de su
  propio OCXO — donde `KT 300` / `KC 100` daban 7,5–8·10⁻¹² a 80–100 s. La
  prueba de perturbación con `KF 16` y con `KF 0` sigue pendiente.

Build 69, `GPSDO v1.08.69rt`: el controlador del algoritmo 13 se da prisa
mientras dura una perturbación, y el pin del PWM se mantiene en bajo mientras
el AD5680 gobierna el EFC. `KC` es una elección sobre el ruido — cuánto
de la deriva propia del detector debe copiar el oscilador — y el build 68 lo
hizo más lento. Un salto de la frecuencia del oscilador no es ruido, y un
controlador lento le deja empujar la fase otro tanto. El 21.10 la placa del
autor se encontró con uno: su raíl de 5 V cayó a 4,37 V durante tres minutos y
el OCXO se movió 2,7·10⁻⁹ con él; con `KC 33` la fase llegó a +75 ns, pasó a
−51 ns al volver la tensión y no estuvo dentro de ±10 ns hasta 12 minutos
después. Ahora el controlador trabaja con `KF` (16 s) desde el momento en que
la fase está claramente fuera hasta que lleva dos minutos en casa; reproducido
en el simulador, el mismo suceso llega a +41/−29 ns y vuelve dentro de
±10 ns en 5½ minutos. El funcionamiento en calma no cambia, hasta el último bit
del PWM.

Hasta el build 68 una placa en `EXT` mantenía el motor de dither funcionando en
el pin del PWM. Dan lo encontró con el osciloscopio en la sección del PWM de su
V3 (22.10): 11,71 kHz, la portadora de 13 bits, con su segundo armónico en
23,4 kHz — la frecuencia de las perturbaciones de sus ráfagas de `LB`, que
según el build 68 no podían venir de ese pin. (Tampoco vienen de él: véase el
build 70.)

### Corregido (build 69)

- **El pin del PWM se mantiene en bajo mientras el AD5680 gobierna el EFC.**
  Al arrancar se inicializa toda ruta compilada, y hasta el build 68 la no
  seleccionada seguía haciendo lo último que se le había mandado: el AD5680,
  un nivel de continua, inofensivo; el PWM, una portadora. La primera
  escritura del arranque (127) llega antes de leer los ajustes, así que iba
  por la ruta por defecto, DITH; el `EXT` leído se quedaba con todas las
  escrituras siguientes, y el motor de dither reproducía ese 127 — con 13 bits
  un pulso de 0,16 µs cada 85,3 µs — mientras la placa funcionara. Tras un
  `DAC EXT` en una sesión reproducía el último código que le había mandado el
  lazo. El puente mantiene esa portadora fuera del EFC, pero la sección del
  filtro del PWM sigue en la placa y sigue excitada. Ahora la primera
  escritura en `EXT` pone el compare a 0, y el pin queda en bajo todo el
  periodo. El temporizador y el DMA siguen funcionando: `DAC DITH` o `DAC PWM`
  vuelven a emitir el código del lazo como siempre. Un build sin motor de
  dither tenía el mismo fallo a 1,92 kHz y tiene la misma corrección. Con
  `EXT`, el informe de `DAC` dice
  `PWM pin PB9 held low - no carrier while EXT is live`. Una placa en `DITH` o
  `PWM` funciona exactamente como antes.
- **La nota del build 68 sobre las perturbaciones de Dan era errónea.** Decía
  que no podían venir del PWM del EFC: su placa gobierna el EFC desde el
  AD5680, así que se dio por hecho que el pin del PWM quedaba en bajo desde el
  arranque. No lo estaba (arriba), y 23,4 kHz es exactamente el segundo
  armónico de la portadora de 13 bits (96 MHz / 4096). Si las perturbaciones se van con la
  portadora lo mostrará su placa. El manual y los comentarios del código ya lo
  dicen. (No se fueron: véase el build 70.)

### Añadido (build 69)

- **`KF` — el horizonte del controlador mientras dura una perturbación**
  (algoritmo 13; por defecto 16 s, 10–250 s, `KF 0` = desactivado; se guarda
  con `KR`/`KQ`/`KT`/`KC`). El modo se activa cuando la estimación de fase del
  filtro supera 10 veces el ruido en calma de la placa — la R de cuando la
  fase estaba en calma, nunca por debajo de 2 ns: 20 ns en la placa del autor,
  donde la estimación no pasó de 10 ns en 35 horas, unos 37 ns en un detector
  tan ruidoso como el de Dan — o cuando la compuerta de innovación cede tras
  diez lecturas rechazadas: así es exactamente el comienzo de un salto, y el
  21.10 las lecturas se alejaban a 2,7 ns/s de un filtro que las rechazó
  durante 13 s. Se desactiva tras 120 s seguidos por debajo de 3 veces ese
  ruido. Lee la estimación del filtro, no la lectura, así que un detector
  ruidoso no lo sacude; nunca hace el controlador más lento que `KC`; y tras un
  arranque o un armado del picDIV espera a que la fase haya estado en calma una
  vez — un aterrizaje es cosa de la adquisición. El log dice cuándo mueve el
  horizonte (`KAL: disturbance (|phase| 43 ns) - controller 33 -> 16 s`, luego
  `KAL: calm for 120 s - controller 16 -> 33 s`); mientras está activo, la
  línea `Learn:` del informe `RH` termina en `KF`, `KL` dice
  `disturbance: yes` y `KC` muestra los 16 s vigentes. `KF` viaja en el byte
  libre del registro del Kalman, así que el registro conserva su versión: el
  build 68 lo sigue leyendo, y un registro del build 68 o anterior se lee como
  `KF 16`.
- **Por qué dos minutos, y no un horizonte que siga a la fase.** Tras un
  salto, el error sigue vivo en la estimación de frecuencia del filtro, que
  tarda minutos en reaprenderse, y la fase que deja es ese error por el
  horizonte vigente. Un horizonte calculado cada segundo a partir de |x0| —
  16 s lejos, `KC` cerca de cero, suavemente entre ambos — alcanzó los mismos
  picos en la simulación, y ±10 ns a los 8½ minutos en vez de 5½.

### Verificación (build 69)

- El suceso del 21.10 en `tools/loopsim` — el perfil de frecuencia del
  oscilador ajustado al log (−2,6·10⁻⁹ al empezar la caída, suavizándose
  hasta −1,9·10⁻⁹, y lo contrario con un breve sobreimpulso al volver la
  tensión), el modelo de la placa del autor del build 66, cinco semillas de
  ruido: build 68 +78/−46 ns y de vuelta dentro de ±10 ns a los 12,1 minutos
  (la placa registró +74,6/−51 ns y 12,0); build 69 +41/−29 ns y 5,5 minutos,
  como `KC 16` (+41/−29, 5,2). `KF 0` da las cifras del build 68 hasta el
  último dígito.
- Funcionamiento en calma: siete escenarios — las dos horas antes de la
  caída, la noche del 29.09 tal como la ejecuta `bench.py --hw` y con 4 ns de
  deriva lenta del detector añadidos, la noche del 03.09 con 3,5 ns de ruido
  blanco y 3 ns de ruido lento, las plantas del 26.08 y del 27.09, y el modelo
  de la placa de Dan con `KT 300` — tres semillas cada uno, 1,14 millones de
  segundos simulados: el modo no se activó ni una vez, y el PWM salió idéntico
  al del build 68. `coldstart.sh` imprime lo mismo que para el build 68.
- `tools/hosttests`: nuevo `kfdist` 23/23 — activo a 20,1 ns y no a 19,9;
  activo cuando la compuerta cede con la fase aún en 0,3 ns; desactivado tras
  exactamente 120 segundos en calma, y sólo seguidos; bloqueado desde un
  reinicio o un armado hasta que la fase ha estado en calma una vez; el byte
  de `KF` (0, como lo escribía todo build anterior, se lee como 16 s;
  10–250 s sobreviven al viaje de ida y vuelta). Seis copias rotas a propósito
  fallan 1–4 de las 23 cada una. Los otros cinco, como en el build 68.
- `tools/hosttests`: nuevo `dacpark` 15/15 — `pwm_park()` y `dac_emit()`
  sacados de `gpsdo_dac.cpp` y compilados dos veces, con el motor de dither y
  con el temporizador simple: el arranque en el orden del firmware deja el
  motor en 0 (el build 68 dejaba 127) y el compare del temporizador simple en
  0; una hora en `EXT` rellena las tablas una sola vez; `DAC DITH`, `DAC PWM` y
  `DAC EXT` pasan el código del lazo y vuelven a aparcar; el escalado del
  AD5680 no cambia. Cuatro copias rotas a propósito fallan 2–6 de las 15.
- hostcheck limpio en las 20 configuraciones.
- Considerado y descartado: un horizonte más lento que `KC` mientras la fase
  está cerca de cero. En la simulación actúa como un `KC` algo más largo — un
  5 % menos de ADEV a 1–16 s y un 2 % más a 256–1024 s en el modelo de la
  placa del autor, un 15–20 % menos a 1–64 s en el de Dan — y el `KT 200` del
  build 60 mostró que la simulación favorece a los controladores lentos. Una
  noche con `KC 50` en la placa es la prueba más limpia.
- En la placa, por confirmar: una noche con `KF 16` como las noches con
  `KC 33` (ningún `KAL: disturbance` en el log), y una perturbación — un
  escalón de la alimentación, por ejemplo — con `KF 16` y con `KF 0`; y en la
  V3 de Dan con `EXT`, nada a 11,7 kHz en la sección del PWM, y qué hace en
  `LB` el número de ráfagas rechazadas como "off the line". (Véase el
  build 70.)

Build 68, `GPSDO v1.08.68rt`: la referencia del GPS tiene que ser un pulso
además de un fix, `LC` arma el picDIV una vez y espera a la fase en lugar de
armarlo seis veces, el informe de telemetría va al USB y al Bluetooth por
separado, el túnel del GPS sigue el ritmo de un receptor rápido, un termómetro
LM75 se lee y se registra, y el controlador del algoritmo 13 vuelve a `KC` =
`KT`/3. Los cuatro primeros cambios, y la idea del LM75, vienen del fork de
Zsolt Zsiros (ZsZs73), que se encontró cada uno de ellos en su propia placa —
gracias, Zsolt. El último viene de dos noches y un día en la placa del autor
con `KC 33` frente a una noche con `KC 16` (15–17.10): la mitad de movimiento
del PWM y 1,7 veces menos ruido de frecuencia a 4–16 s, lo mismo desde 256 s.

### Corregido (build 68)

- **El holdover necesita el pulso además del fix.** El holdover automático
  empezaba cuando se perdía el fix y terminaba cuando volvía. Pero un receptor
  de tiempo en Time Mode da su posición fija como válida sin señal alguna, y
  Zsolt vio a su placa salir del holdover con esa posición y sin pulso. Ahora
  la referencia es un fix Y un pulso cuyo intervalo el OCXO midió como
  plausible: el holdover empieza cuando se pierde el fix o tras 10 s sin pulso
  (`GPS 1PPS lost — auto-holdover engaged`), y termina sólo cuando el fix ha
  vuelto con 10 s de pulsos sin interrupción — uno o dos pulsos de una antena
  que va y viene ya no lo terminan. La primera referencia tras el arranque se
  sigue tomando en el acto. Y como salir del holdover lleva ahora esos 10 s,
  un bloqueo ocupado ya no se hace pasar por una referencia perdida: una
  pasada de 200 ms que no consigue leer el fix se queda con el último que leyó
  (hasta el build 67, 5 ms de espera fallida para leerlo contaban como fix
  perdido, lo que entonces costaba una pasada y ahora costaría esos 10 s), y un
  cambio de los indicadores de holdover se anuncia, y se da por hecho, sólo
  cuando se ha hecho de verdad.
- **Un holdover manual sigue siendo manual aunque se pierda la referencia.**
  Hasta el build 67 una pérdida durante `MH` lo convertía en un holdover
  automático, que la vuelta del fix terminaba después: el GPS terminaba el
  holdover del operador. Ahora la pérdida se anuncia (`GPS fix lost — manual
  holdover kept`, o `GPS 1PPS lost — …`) y el holdover queda para que lo
  termine `MD`.
- **El picDIV se arma sólo con un pulso al que sincronizarse.** Todo armado —
  el que pide el lazo y los del propio `LC` — necesita ahora un fix y un pulso
  en los últimos 1,5 s (`picDIV: no GPS fix or no 1PPS - arming deferred until
  both are back`): sin pulso en su entrada Sync el divisor se quedaría parado.
  `LC` se salta sin él su primer armado, como ya hacía sin fix, y en lugar de
  armar a ciegas para la rampa abandona con el código del lazo restaurado
  (`LC: ERROR no GPS fix or no 1PPS to sync the picDIV to — aborting.`).
- **Un host USB que no lee ya no detiene el informe en modo paralelo.** Con
  `GPSDO_BLUETOOTH_PARALLEL` (activo por defecto) el informe pasaba por el tee,
  y el tee toma un puerto que dice no tener sitio por un puerto que no está —
  pero un host conectado que ha dejado de leer da el mismo cero, con la cola
  llena. El tee contestaba entonces con el sitio del UART y escribía en los dos
  puertos, en la cola llena del USB: justo el bloqueo que la rutina de
  escritura del informe existe para evitar. Ahora cada puerto se escribe por su
  cuenta, primero el Bluetooth, cada uno con su propio presupuesto — 25 ms para
  el USB, como antes, y 200 ms para el UART, que se vacía a 57600 baudios lo
  escuche quien lo escuche, así que recibe un informe entero incluso detrás de
  un búfer lleno (un build sólo con Bluetooth recibe también los 200 ms). El
  desplazamiento avanza lo que `write()` aceptó de verdad, no lo que se le
  ofreció, y una escritura que no acepta nada — USB sin terminal abierto, o
  sin host — termina en el acto el intento en ese puerto.
- **El túnel del GPS sigue el ritmo de un receptor rápido.** Movía un byte en
  cada sentido por milisegundo: suficiente a 9600 baudios, no a 38400 (el
  valor por defecto de un ZED-F9T), donde cualquier ráfaga NMEA de más de ~350
  bytes desbordaba el búfer de recepción de 256 bytes y u-center veía tramas
  rotas. Ahora vacía en cada pasada el búfer del receptor, y pasa los bytes del
  host tan deprisa como los acepta el búfer de transmisión del UART — nunca
  más deprisa, así que una subida grande desde u-center (una configuración, un
  firmware) no puede retener la tarea en una escritura que espera al UART.
- **Las notas del build 67 atribuían las perturbaciones de Dan a la portadora
  del PWM del EFC.** Son una onda cuadrada de 23,4 kHz — justo lo que daría el
  dither de 12 bits (96 MHz / 4096). Pero su placa compila el dither de 13 bits
  por defecto (11,7 kHz), selecciona el AD5680 desde el arranque, así que el
  pin del PWM se queda en bajo, y el PWM de la retroiluminación del TFT va a
  19,2 kHz: de dónde vienen aún no se sabe. La entrada del build 67 más abajo,
  el manual, el README y los comentarios del código lo dicen ahora; el ajuste
  nunca dependió de ello.

### Cambiado (build 68)

- **`LC` arma el picDIV una vez y espera a la rampa.** Hasta el build 67 lo
  rearmaba un máximo de seis veces, hasta que un aterrizaje cayera dentro de la
  banda del detector, en la creencia de que una sincronización deja la fase a
  un lado u otro del flanco del GPS, al azar. No es así: el flanco del divisor
  va ligado a su propio reloj de instrucciones, y un rearme aterriza donde
  aterrizó el anterior (modelo de la placa del build 66). Una placa cuyos
  aterrizajes caen por debajo de la banda fallaba por eso los seis intentos
  igual, y cada comprobación llegaba 6 s después de soltar, 5–6 s después de
  la sincronización — 30–36 ns de barrido a 6 ns/s, frente a los ~39 ns del
  umbral de 0,10 V —, así que incluso un aterrizaje justo en el flanco se
  rechazaba cada vez. El barrido alarga el intervalo, así que `LC` arma ahora
  una vez y deja que el barrido meta la fase en la banda: desde 100 ns al otro
  lado del flanco en ~24 s tras el aterrizaje, durante dos minutos como mucho
  (`LC: ramp wait … s, V = …` cada 10 s), con un segundo armado si se agotan.
  Un aterrizaje dentro de la banda sigue en el acto, como antes; uno por debajo
  entra por abajo, así que el tránsito es la rampa entera. Del fork de Zsolt,
  donde `LC` pasa en su placa; los aterrizajes de la placa del autor caen en la
  banda, así que su `LC` funciona como antes.
- **`KC` 0 = auto vuelve a ser `KT`/3** (33 s con el `KT 100` por defecto;
  `KT`/6, 16 s, en los builds 61–67). La fase registrada, por la que se eligió
  `KT`/6, es la lectura del detector, y un controlador rápido la mejora copiando
  en el oscilador el propio vagabundeo lento del detector — y lo que sale de la
  placa es el oscilador. Lo que hace el oscilador es el PWM integrado: los pasos
  del código por los hercios por LSB, cuya ADEV coincidió en unos pocos por
  ciento, de 4 a 400 s, con la medida de la placa de Dan frente a un rubidio
  (14.10). En la placa del autor, en una sola sesión, `KC 16` una noche y luego
  `KC 33` dos noches y un día:

  | | `KC 16` | `KC 33` |
  |---|---|---|
  | cambios del PWM por hora | 1349 | 664–744 |
  | ADEV del PWM integrado, 4 s | 1,85e-11 | 1,05–1,12e-11 |
  | 16 s | 3,68e-11 | 2,11–2,32e-11 |
  | 64 s | 4,41e-11 | 3,51–3,72e-11 |
  | 256 s | 3,08e-11 | 2,76–3,23e-11 |
  | desviación típica de la fase registrada | 1,83 ns | 2,14–2,30 ns |

  Una placa que guardó un `KC` propio lo conserva; `KC 0` toma el nuevo valor
  por defecto. La ayuda y las respuestas del comando `KC` dicen `KT/3`.

### Añadido (build 68)

- **Termómetro de la familia LM75** (`GPSDO_LM75`, activo por defecto;
  dirección `GPSDO_LM75_ADDR`, 0x48): un LM75A/B, PCT2075, TMP75/175, TMP1075
  o cualquier chip con el registro de temperatura del LM75, leído con `Wire` a
  secas — sin biblioteca. Se detecta al arrancar como los demás sensores
  (`HW: LM75 sensor OK (I2C 0x48)` o `not found`), se lee cada 2 s bajo el
  bloqueo del bus y se registra en la línea de sensores del informe legible
  (`RH`), tras `CPU:`, como `LM75:<°C>C` con tres decimales: pasos de 1/8 °C
  en un LM75A, un LM75B de NXP o un PCT2075, de 1/16 °C en un TMP1075, de
  1/2 °C en los chips de 9 bits (el LM75 original, un TMP75/175 tal como
  arranca). `LM75:---` cuando lleva 6 s sin contestar. Una lectura que ninguno
  de estos chips podría enviar — con alguno de los cuatro bits bajos a uno, o
  fuera de −55…125 °C — cuenta como falta de respuesta, así que un INA219
  configurado en 0x48 no se toma por uno; un ADS1x15 o un PCF8591 en esa
  dirección sí puede (cambie la dirección, o compile sin él). De momento nada
  en las pantallas, y el informe tabulado (`RD`) conserva sus columnas. Pegado
  a la caja del OCXO pone en cada registro la temperatura del propio oscilador
  junto a la fase.

### Verificación (build 68)

- hostcheck limpio en las 20 configuraciones — una fila nueva compila la
  placa del autor sin el LM75, que compilan ahora todas las demás, y las filas
  de la placa del autor llevan ahora el AD5680 (`GPSDO_DAC_EXT`) y
  `GPSDO_GPS_TIMING`, como sale la placa; con `-Wall -Wextra -Wshadow
  -Wdouble-promotion` sobre cada unidad de traducción de la configuración por
  defecto, los mismos 181 avisos que en el build 67. Código unos +1,4 kB, RAM
  estática +16 bytes; el marco de la tarea de sensores 48 bytes (8), y la
  escritura del informe llega a 48 bytes de profundidad en la tarea de
  pantalla (32).
- Nuevo `tools/hosttests` (`run.sh`): el código nuevo sacado tal cual del
  firmware y ejecutado en un PC. `holdover` 80/80 — una posición congelada sin
  pulso entra en holdover a los 10 s, un pulso irregular (3 s sí, 2 s no) nunca
  lo termina, uno regular lo termina a los 10 s; `MH` sigue siendo manual a
  través de la pérdida y la vuelta de la referencia; un bloqueo ocupado 10 s no
  es un fix perdido, y un cambio que retrasa se hace, y se anuncia, una sola
  vez; el picDIV espera a un pulso; y todo ello otra vez a través del
  desbordamiento de `millis()`. `lcland` 67/67 — un aterrizaje a +500 ns sigue
  en el acto, a +2 ns a los 2 s de espera, 100 ns al otro lado a los 19 s de
  espera (~24 s tras el aterrizaje), 400 ns a 4 ns/s a los 105 s; un segundo
  armado cuando se agota la primera espera; un aterrizaje por encima de la
  banda, o uno que no llega a entrar, acaba en un abandono limpio con el código
  restaurado; sin referencia no se arma nada, y perdida la referencia no hay
  segundo armado. Sobre el mismo modelo, los seis intentos del build 67
  rechazan todo aterrizaje repetible por debajo de +9 ns (en una placa de +3 a
  +9 ns, según en qué punto del segundo se suelte). `report` 20/20 — un CDC que
  nadie vacía cuesta sus 25 ms y no acepta nada, un puerto USB sin host no
  cuesta nada, una escritura corta no pierde nada, un UART detrás de un búfer
  lleno recibe el informe entero en 200 ms donde los 25 ms de antes cortaban la
  cola, y en modo paralelo un USB atascado no le cuesta nada al Bluetooth.
  `lm75` 32/32 — cada resolución, los dos signos, los extremos del rango, el
  orden de los bytes, el registro de un INA219 rechazado, un bus que falla.
  `tunnel` 14/14 — a 9600, 38400 y 115200 baudios no se pierde ningún byte del
  receptor, y 20 KB subidos desde u-center pasan sin una sola escritura en un
  búfer de transmisión lleno. Cada una de diecisiete copias rotas a propósito
  falla su prueba: `holdover` 4–25 de sus 80 comprobaciones (sin la racha de
  pulsos al salir 10, sin mirar el pulso 25, un bloqueo del GPS ocupado leído
  como fix perdido 6, `MH` convertido en automático 9), `lcland` 10–21 de 67,
  `report` 2 de 20, `lm75` 2–11 de 32 (los bytes intercambiados 11), `tunnel`
  3–8 de 14 (un byte por pasada, como en el build 67, 8).
- `KC` en la reproducción calibrada (`tools/loopsim/bench.py`, cuatro plantas
  nocturnas): movimiento del DAC −40 %, ADEV del oscilador −33 % a 10 s y −21 %
  a 30 s, igual a 100 s, +7 % a 300–1000 s, desviación típica de la fase 0,54
  frente a 0,50 ns; en el escenario de la placa (`--hw`) 822 cambios del PWM
  por hora frente a 1468. `coldstart.sh`: todos los arranques se asientan con
  un armado, 0–15 s más tarde que en el build 67 (las manos más lentas cierran
  los últimos nanosegundos más tarde). Con `KC 16` `bench.py` da las cifras del
  build 67 al dígito.
- `tools/algoswitch`, `railwatch` (17/17), `livestore` (49/49 y 3/3),
  `flashring`, `spansim` y `lticsim` imprimen exactamente lo mismo que para el
  build 67.
- En la placa, por confirmar: `HW: LM75 sensor` al arrancar y `LM75:` en el
  informe; `LC` como antes; con la antena desconectada `auto-holdover engaged`,
  y al volver a conectarla `disengaged` unos 10 s después de que vuelvan los
  pulsos; lo mismo bajo `MH` — `manual holdover kept` y el holdover todavía
  activo después; una noche con `KC 0` como las noches con `KC 33`.

Build 67, `GPSDO v1.08.67rt`: los molinillos de los displays LED dejan de
duplicar la carga del procesador, una ráfaga del detector con las
perturbaciones de una onda cuadrada se lee, el arranque en frío del algoritmo
13 ya no paga por un `KT` largo, y el informe `DAC` imprime la portadora que la
placa tiene de verdad. En la placa del autor la cifra de CPU estaba en 55–56 %
durante todo el survey-in frente a 27 % después, y la tarea de pantalla, con
41–49 % del procesador frente a 24 %, era la mayor parte de la diferencia. Los
listados `LB` de Dan (14.10) mostraron un tercio de sus ráfagas rechazadas como
"off the line", y cada una llevaba un par de perturbaciones en cada flanco de
una onda cuadrada de 23,4 kHz. Y el `KT` largo que quiere su OCXO tranquilo
alargaba un arranque en frío a media hora en el modelo de su placa. Con
`KT 100` el lazo funciona bit a bit como el build 66.

### Corregido (build 67)

- **Los molinillos LED ya no duplican la carga de CPU.** Durante el
  calentamiento, el survey-in y `C`/`CT` la tarea de pantalla se despierta
  cada 150 ms para mover los molinillos del TM1637 o del HT16K33, y hasta el
  build 66 cada uno de esos despertares ejecutaba la tarea entera: la cabecera
  de la TFT reconstruida y enviada, la OLED y la LCD redibujadas — seis o
  siete veces por segundo, para mostrar lo que cambia una vez. La escritura al
  LED era lo de menos (~1,2 ms en el HT16K33 a 100 kHz, 5–8 ms por bit-bang en
  un TM1637 de 6 dígitos). Ahora un despertar que no causó ninguna
  notificación, durante una animación, mueve los dígitos LED y nada más; una
  notificación (el PPS, una frase de hora del GPS) sigue ejecutando la pasada
  completa, y también cualquier despertar 1,1 s después de la última completa,
  así que ninguna pantalla espera su actualización más que antes (las banderas
  de animación se leen de nuevo tras la espera, así que la pantalla de una
  animación que acaba de terminar no se queda puesta). Fuera de una animación
  cada despertar es una pasada completa, como era.
- **Se lee una ráfaga con perturbaciones encima** (`LTIC_FIT_DROPS` 8 → 12). Un
  detector que capta una onda cuadrada recibe un par de perturbaciones, una
  hacia abajo y otra hacia arriba, en cada uno de sus flancos: en la placa de
  Dan 15–30 códigos cada 21,3 µs (23,4 kHz), cuatro o cinco pares en cada
  ráfaga de 90 µs. (Esta entrada la llamó primero la portadora del PWM del EFC.
  No lo es — véase el build 68.) El ajuste deja fuera una conversión que se
  aparta de la recta y vuelve a ajustar, y con ocho de esas exclusiones se
  rechazaba un tercio de sus ráfagas y se conservaba la lectura anterior. Por
  el propio ajuste del firmware, sus dos ráfagas rechazadas se leen ahora con
  11 y 9 conversiones fuera, a 1,5 códigos como mucho de una recta robusta
  (Theil–Sen), y la aceptada se lee como antes. Una ráfaga limpia no excluye
  nada, así que una placa sin esa perturbación lee exactamente como antes. Un
  caso cambia con ello: una ráfaga empezada mientras el pulso aún se apagaba
  durante sus nueve a doce primeras conversiones, que el build 66 rechazaba,
  las tiene ahora excluidas como las perturbaciones y se lee tan bien como una
  limpia (por el ajuste del firmware, 200 ráfagas ruidosas de cada longitud:
  mediana del error 0,3–0,4 códigos, como limpia). Más allá de las exclusiones,
  o curvada como curva la recta un pulso que aún carga, se rechaza como antes.
- **El arranque en frío del algoritmo 13 ya no paga por un `KT` largo.** `KT`
  dice cuánto tiempo puede confiarse en la frecuencia propia del oscilador, y
  uno tranquilo lo quiere largo — en la placa de Dan el modelo lo sitúa en
  300–1000 s. Hasta el build 66 ese mismo número fijaba además todo lo que el
  lazo hace antes de asentarse por primera vez: el horizonte del control, la
  primera estimación de Q (R/KT³), la hipótesis sobre la frecuencia, la
  frecuencia que espera la puerta de armado y hasta dónde proyecta un
  aterrizaje, cuántas lecturas promedia antes de que mande `KC` y, a través de
  ellas, la paciencia de la prueba de bloqueo y la salida de emergencia de la
  puerta de armado. Con
  `KT 1000` cada una de esas cosas salía diez veces más lenta o mil veces más
  estrecha, un arranque en frío tardaba 28–41 minutos en el modelo, y como
  `KT` se guarda, el único remedio era `KT 100` antes de cada reinicio. La
  captura usa ahora `KT` sólo hasta 100 s (`kf_acq_horizon`); el seguimiento
  — el techo de Q R/KT³, el `KC` por defecto `KT`/6, el ruido de
  envejecimiento, el límite de un `KQ` fijado — conserva el `KT` tecleado. Con
  100 s o menos no cambia nada.
- **`DAC` imprime la portadora real.** El informe dividía un reloj de
  temporizadores supuesto de 100 MHz; el núcleo STM32duino hace funcionar el
  F411 de la BlackPill a 96 MHz (cristal de 25 MHz, PLL N 192, P 2, para que el
  USB tenga 48 MHz), así que cada portadora impresa salía un 4 % alta —
  12 207 Hz por los 11 719 del motor de 13 bits, 24 414 por los 23 438 del de
  12. El reloj se lee ahora del RCC (`pwm24_timer_hz()`) y se imprime junto a
  la portadora. Nada más dependía de él: el dither promedia ciclo de trabajo,
  y al ciclo de trabajo el reloj le da igual. Los comentarios que decían
  100 MHz dicen lo que la placa usa (el PWM de la retroiluminación 19,2 kHz,
  el PWM simple de 16 bits 1,92 kHz con 50 000 pasos).
- **La anonimización de posición del tuner atrapa una línea dañada.** El
  enlace serie pierde a veces un byte, y una línea de posición que perdió sus
  primeros caracteres o su salto de línea ya no empieza por `Lat:`. Una
  captura del 07.10 conservó dos líneas así enteras: una que empezaba a mitad
  de la latitud y otra en `at: `, con la siguiente línea `Up:` pegada. Además
  de las formas exactas, una línea pierde ahora el número tras cualquier
  etiqueta `Lat:` o `Lon:` (con sus cifras enteras o sin ellas — por debajo de
  10 grados un byte perdido se lleva la única), los números justo antes de
  `Lon:` y de `Alt:`, el número tras `Alt:`, las formas cortas en cualquier
  sitio, también etiquetas pegadas a la línea anterior, y — en una línea con
  las palabras del propio informe — todo número con forma de coordenada (de
  cuatro a siete decimales). La línea normal sale byte a byte como antes.

### Cambiado (build 67)

- La nota del comando `KT` por encima de 200 s ya no dice que un horizonte
  largo "sigue mal": era cierto para el OCXO del autor, que deriva rápido, y
  falso para uno tranquilo. Dice en cambio qué vigilar — Q en su techo en `KL`
  con la fase vagando significa acortarlo — y que un arranque en frío captura
  a 100 s diga lo que diga `KT`.
- El HT16K33 tiene caché de escritura, como el TM1637: una trama (cuatro
  dígitos y los dos puntos) sale sólo cuando cambia, así que un despertar que
  volvería a enviar la misma trama no toca el bus. Sólo se recuerda una
  escritura que el display confirmó, y cada 10 s el chip se configura de nuevo
  (oscilador, display, brillo) y se reenvía la trama, así que un módulo que
  sufrió una caída de tensión — vuelve apagado, con el oscilador parado — se
  enciende de nuevo en segundos en vez de quedar a oscuras hasta un reinicio.
- `tools/lticsim`: las pruebas con perturbaciones siguen a `LTIC_FIT_DROPS`
  (tantas como deja pasar se excluyen, una más se rechaza); `run.sh` se lo pasa
  al modelo, y dos pruebas siguen a un pulso que se apaga (una conversión menos
  de las que alcanzan las exclusiones: excluido; una más: rechazado). El nuevo
  `tools/redact_test.py` comprueba la anonimización del tuner con coordenadas
  inventadas y, si se le dan logs, muestra lo que cambia en telemetría real.
  hostcheck tiene una decimonovena fila, la placa del autor con el HT16K33, que
  la configuración por defecto activa y ninguna fila compilaba; su stub conoce
  el reloj APB1. `tools/carrier.py` calcula a 96 MHz.
- El manual: la sección de los dígitos LED, el párrafo de la ráfaga
  (conversiones excluidas, y a qué apuntan muchas ráfagas rechazadas),
  `KT`/`KC` y el apéndice D.3, y la portadora en `DAC`; las tablas de
  portadoras del README a 96 MHz; README_TUNER sobre la anonimización. La
  línea del firmware nombra el build 67.

### Verificación (build 67)

- hostcheck limpio en las 19 configuraciones (arm-none-eabi, cortex-m4); con
  `-Wall -Wextra -Wshadow -Wdouble-promotion` en todas las unidades de la
  configuración por defecto, los mismos 181 avisos que el build 66. Flash
  +514 bytes, RAM estática +19; el marco de la tarea de pantalla 312 bytes
  (304), los del ajuste de ráfaga (104) y de `kalman_ctl()` (608) sin cambios.
- `tools/loopsim/coldstart.sh`, build 66 frente a build 67: los tres bloques
  idénticos, arranque por arranque. `bench.py run --hw`: idéntico hasta el
  dígito — algoritmo 13 2,40 ns, parte lenta 0,88 ns, ADEV 4,08e-12 a 1024 s,
  1468 cambios de PWM por hora, y los algoritmos 11 y 12 como antes.
- `KT` en un modelo de la placa de Dan (3 ns de ruido blanco del detector, un
  tercio de los segundos con la lectura repetida, un OCXO tranquilo), 18
  arranques en frío en 0 y ±300 LSB: `KT 100` idéntico al build 66 (mediana
  375 s, el peor 464); `KT 300` mediana 392 s, el peor 508 (build 66: 761 y
  12 082); `KT 1000` mediana 540 s, 355–737 (build 66: 2090, 1689–2466). Un
  armado en cada arranque. Enganchado, seis semillas tras los primeros 5000 s:
  la ADEV de 1 a 4096 s y la actividad del PWM a menos del 1 % del build 66 con
  `KT 300` y `1000`, idénticas con `100`; con `KQ` fijado en 1e-5 o 1e-4 a
  `KT 1000`, el mismo límite que el build 66 y las mismas cifras con un 0,1 %
  de diferencia como mucho.
- `tools/lticsim`: las 22 pruebas pasan con cada una de las tres constantes de
  decaimiento — 12 perturbaciones excluidas y 13 rechazadas, un pulso que se
  apaga durante 11 excluido y durante 13 rechazado, el que carga durante 12
  rechazado por su curvatura — y las estadísticas de rechazo son las de antes.
  Las tres ráfagas de Dan por el ajuste cortado de este árbol: las dos
  rechazadas se leen 2366,53 y 2359,76, la tercera 2367,29 como antes; las
  ráfagas del autor de tres logs se leen como antes hasta el dígito.
- Los despertares del bucle de pantalla, modelados: con el PPS y una frase del
  GPS, dos pasadas completas por segundo (como fuera de una animación) y cinco
  sólo de LED; sin ninguna notificación, una pasada completa cada 1,2 s (antes
  1,1 s); el HT16K33 escrito unas cinco veces por segundo con un molinillo, una
  vez por segundo mostrando la hora.
- `tools/redact_test.py`: la línea del informe exactamente como antes; las dos
  formas dañadas del 07.10 y otras nueve pierden toda coordenada (ni tres
  decimales con su parte entera, ni cuatro tras el punto, ni cinco seguidos);
  quince líneas más de telemetría sin cambios, tres de ellas con las palabras
  del informe. En 30 568 informes dañados sintéticos — uno o dos bytes
  perdidos, ráfagas de 3–16 perdidas, líneas cortadas, pegadas o empezadas a
  medias — no sobrevive nada de una coordenada, donde el build 66 dejaba pasar
  17 161. En seis logs reales (unos 1,7 millones de líneas) sólo cambian las
  dos líneas dañadas del 07.10, y después ninguna línea lleva un número a
  menos de 0,05° de la posición del receptor.
- `tools/algoswitch`, `railwatch` (17/17), `livestore` (49/49 y 3/3),
  `flashring` y `spansim` imprimen exactamente lo que imprimían con el
  build 66.
- Una revisión independiente del código encontró dos fallos, ambos corregidos
  antes de que el build saliera: la primera versión de la anonimización aún
  dejaba pasar uno o dos bytes perdidos (una longitud por debajo de 10 grados
  sin su cifra entera, una línea empezada dentro de la longitud), y la semilla
  de Q de la captura movía también, en el seguimiento, el límite de un `KQ`
  fijado con un `KT` por encima de 100 s. Entraron también sus puntos menores:
  las banderas de animación leídas de nuevo tras la espera, el HT16K33
  reconfigurado en cada refresco, la prueba exacta del divisor de APB1, la
  fila del HT16K33 en hostcheck, las pruebas del pulso que se apaga y la frase
  corregida sobre él, `tools/carrier.py` a 96 MHz.
- En la placa, por confirmar: durante el survey-in y el calentamiento la cifra
  de `CPU` cerca de 28 % en vez de 55 % (`SW`: la tarea de pantalla cerca de
  24 %), los molinillos igual de fluidos; `DAC` mostrando `carrier 11719 Hz
  (timer 96.0 MHz)`; los contadores de `LB` como antes en la placa del autor;
  y una noche con `KT 100` como la del build 66.

Build 66, `GPSDO v1.08.66rt`: el algoritmo 13 lee su detector por debajo de la
ventana, da a una lectura menos peso cuanto más lejos del cero está, no toma
fase de una lectura que el detector sólo repitió, y arma según el rango que
puede leer. Los dos arranques del build 65 del 07.10 (11:49 y 17:33) empezaron
en frecuencia, desde el punto de trabajo que había guardado el live store —
las reparaciones del build 65 haciendo su trabajo — y aun así tardaron 17 y
22 minutos en enganchar, cuando un arranque en frecuencia debería tardar unos
pocos. Ninguno se veía en el simulador, que sorteaba el aterrizaje de cada
armado y leía el detector como una recta, igual de ruidosa en sus bordes que
en su cero, con una lectura nueva cada segundo. `tools/loopsim` modela ahora
el divisor, la rampa y las lecturas de esta placa; con ellos el build 65 deja
sin asentar 46 de 264 arranques en frío, con hasta 78 armados, y el build 66
asienta todos, con un armado. En la simulación el lazo enganchado no cambia ni
en una cifra, y tampoco la sacudida tras un reinicio.

### Corregido (build 66)

- **El algoritmo 13 lee la rampa por debajo de la ventana.** Una lectura del
  detector cuenta como fase sólo dentro de 0,55 del span de `LC` a cada lado
  del cero. Por encima del cero eso es correcto: la curva RC se aplana hacia
  su alimentación, y una lectura ahí arriba puede corresponder a varias fases.
  Por debajo, la curva está en su punto más empinado — la lectura exagera la
  fase (a las 17:33 cayó 538 ns mientras el PWM, integrado, movió la fase 243)
  pero sigue siendo unívoca hasta donde el pulso da la vuelta y la lectura
  salta arriba. Y por debajo del cero es donde aterriza el divisor de esta
  placa. Un armado sólo puede mover el flanco del divisor en pasos enteros de
  su propio reloj, así que los aterrizajes caen en una ventana de unos 450 ns
  (de −830 a −375 ns de fase verdadera en esta placa), y rearmar un divisor ya
  sincronizado lo deja donde estaba. A las 11:49 el primer aterrizaje leyó
  −1070 ns, por debajo de la ventana, y con el oscilador en frecuencia cada
  rearme aterrizó en el mismo sitio (−1106 → −1103, −1099 → −1099, −1117 →
  −1118): cuatro armados y 800 s de `NOPH`, hasta que la fase derivó al paso
  siguiente (−438). El algoritmo 13 toma ahora también una lectura por debajo
  de la ventana, hasta 0,9 del span por debajo del cero (0,445 V en esta
  placa) y nunca bajo 0,15 V (la última lectura antes de que el pulso diera la
  vuelta a las 17:33 fue 0,114 V), por quince veces más ruidosa que una en el
  cero (punto siguiente). La pantalla y los demás algoritmos se atienen a la
  ventana.
- **Una lectura hacia los bordes cuenta menos.** La R del filtro es el ruido
  del detector en el cero, donde el filtro pasa la vida — 1,2 ns en esta
  placa. Hacia los bordes el mismo detector tenía ~11 ns de ruido a −900 ns y
  10–17 ns por debajo de la ventana, y además la lectura en línea recta se
  equivoca ahí hasta en un tercio. A las 17:33 el armado aterrizó en −909 ns,
  las dos primeras lecturas diferían en 19 ns, y con el contador aún mudo tras
  el reinicio la frecuencia estaba totalmente abierta: el filtro tomó el par
  por una pendiente de 16,7 ns/s, el lazo llevó el PWM 519 LSB (0,17 Hz) tras
  ella, y la fase se salió de la rampa. Ahora, más allá de un cuarto de la
  banda — y nunca dentro de `LAT`, de modo que un lazo enganchado se pondera
  exactamente como antes con cualquier detector — una lectura se toma por más
  ruidosa cuanto más lejos está: diez veces en el borde de la banda, quince
  por debajo de la ventana. Reproducidos sin esto, los arranques en frío de la
  placa siguen asentándose, pero algunos tardan ~1100 s, arman dos veces y
  llevan el PWM 1084 LSB más allá del punto de trabajo.
- **Una lectura repetida no es una nueva.** Cuando una ráfaga no puede leerse
  en su flanco, el firmware publica de nuevo la última lectura, hasta tres
  segundos seguidos, y hace lo mismo durante un segundo cuando su puerta de
  valores atípicos retiene un salto: un segundo de cada mil en lock, pero el
  30–38 % mientras la fase se enganchaba tras un aterrizaje (07.10, ambas
  capturas). El algoritmo 13 tomaba cada una como fresca — una segunda medida
  de una fase vieja — y en un enganche, donde la fase se mueve varios ns/s, la
  lectura se quedaba quieta y luego saltaba, y la puerta 4σ rechazaba los
  saltos: 35 y 57 rechazos en los dos enganches, la lectura congelada en
  −548,7 ns durante cuatro segundos. Ahora un segundo repetido no da fase al
  filtro: ni actualización, ni aterrizaje, ni estimación de R, y en la prueba
  de seguimiento sólo el movimiento que ese segundo debía traer. Tampoco es un
  hueco — el detector no se ha callado — así que el veredicto de lock y los
  20 minutos del live store siguen corriendo; más de cuatro seguidos, más de
  lo que el firmware repite de una vez (tres ráfagas sin leer y un salto
  retenido), sí lo es. La tendencia dice `KEPT`. En la reproducción sobre el
  modelo de la placa, las lecturas rechazadas antes del primer lock bajan de
  26 de mediana (230 como mucho) a 2 (42); sin este punto serían 15 (61).
- **La puerta de armado se guía por el rango que el lazo lee.** Una vez que ha
  visto aterrizar un armado, la puerta deja pasar el siguiente sólo si ese
  aterrizaje, llevado un horizonte a lo largo de la deriva medida, sigue
  siendo legible — y quería el aterrizaje dentro de ±media banda. A las 17:33,
  tras un aterrizaje en −909 ns, rechazó todo armado durante 1000 s, hasta el
  escape ciego (el paso forzado de la puerta tras diez horizontes sin fase).
  Por debajo del cero el rango llega ahora hasta el suelo de la cola. En las
  reproducciones no cambia nada — con la cola leída, el build 66 no rearma —
  pero una puerta que discrepa del lazo sobre lo que se puede leer es un
  bloqueo esperando su momento.

### Cambiado (build 66)

- **La tendencia del algoritmo 13 puede decir `KEPT`**: el detector repitió su
  última lectura y el filtro no tomó fase de ella (arriba). Alrededor de un
  segundo de cada mil en lock y uno de cada tres durante un enganche; el
  veredicto de lock no cambia por ello. `tools/gpsdo_tuner.py` da su
  significado junto a la etiqueta de estado.
- `tools/loopsim`: el divisor, la rampa y las lecturas de esta placa, cada uno
  como un mando — `LOOPSIM_RAMP=<Vsat>` (el detector como carga RC: por debajo
  del cero la lectura se adelanta a la fase, y más allá del ancho propio del
  cero el pulso da la vuelta y lee arriba), `LOOPSIM_LANDQ=<L>:<Q>` (un armado
  aterriza en pasos enteros del reloj del divisor, desde donde estaba la
  fase), `LOOPSIM_EDGEN=<ns>` (ruido que crece lejos del cero) y
  `LOOPSIM_KEPT`, `LOOPSIM_KEPT0=<p>` (segundos que publican de nuevo la
  última lectura; con cualquier mando del modelo de placa activo, un salto que
  retiene la puerta de valores atípicos también cuenta como uno). Con todos
  apagados el harness reproduce las ejecuciones del build 65 al segundo.
  `coldstart.sh` ejecuta un tercer bloque con los valores de esta placa
  (3,15 V, 380:450 ns, 12 ns, 0,35).
- El manual: el algoritmo 13 llama `NOPH` a un segundo sin fase desde el
  build 51, y el manual aún decía `HOLD` en cuatro sitios — corregido, con
  `KEPT` añadido a la lista de tendencias y tres puntos nuevos en el Apéndice
  D.4 (por debajo de la ventana, los bordes, una lectura repetida). La línea
  de firmware nombra el build 66.

### Verificación (build 66)

- hostcheck limpio en las 18 configuraciones (arm-none-eabi, cortex-m4); con
  `-Wall -Wextra -Wshadow -Wdouble-promotion` en todas las unidades, los
  mismos 182 avisos que el build 65.
- `tools/loopsim/coldstart.sh`, build 65 frente a build 66: los dos bloques
  con aterrizaje sorteado (04.10, 07.10) salen como antes con dos segundos de
  diferencia como mucho — 149–483 s, un armado cada uno; en el tercero, con el
  divisor, la rampa y las lecturas de esta placa, el build 65 deja 7 de 33
  arranques sin asentar (77 armados) y tarda 10,4 h en otro más, y el build 66
  asienta todos en 263–587 s con un armado.
- Fuera del árbol, el mismo modelo de placa con 24 semillas para cada uno de
  0, ±300, ±800, ±1498, ±3000 y ±6000 LSB: el build 65 deja 46 de 264
  arranques sin asentar, con hasta 78 armados; el build 66 asienta los 264,
  mediana 281–510 s según el desplazamiento, el peor 587 s, un armado cada
  uno, primer lock en 261–495 s de mediana. El PWM nunca pasa más de 340 LSB
  del punto de trabajo (el bache conocido justo tras el lock, sin cambios; el
  build 65 hasta 736). Las piezas por separado, 24 semillas en cinco
  desplazamientos: sin la cola 27 de 120 no se asientan (78 armados); sin la
  ponderación de los bordes todos se asientan, pero en hasta 1125 s, con dos
  armados y el PWM 1084 LSB más allá; con las lecturas repetidas tomadas como
  frescas los tiempos se mantienen y los rechazos no (arriba); con la puerta
  de armado antigua no cambia nada.
- Con la K de `CT` a 0,5, 0,7, 1,4 y 2 veces la de la planta (modelo de placa,
  doce semillas en ocho desplazamientos): el build 66 asienta los 384 con un
  armado cada uno, el peor 911 s (K × 2); el build 65 deja uno sin asentar (K
  × 2, −6000 LSB, 75 armados) y tarda hasta 1750 s (K × 0,5, tres armados).
  Con la K por encima de la de la planta el build 66 es más lento en todos los
  desplazamientos — con K × 2 hasta 1,7 veces (−300 LSB: 562 s de mediana
  frente a 324) — y con la K por debajo, en la mayoría de los negativos.
- El precio, en la placa de 3000 ns del harness, cuyo raíl se lee dentro de la
  banda a través de la puerta de valores atípicos: un arranque desde el raíl a
  300 LSB se asienta en 466 s de mediana frente a 396 (el peor 596 frente a
  429, hasta tres armados), un arranque a 1500 ns en 442 s frente a 397; las
  medianas de los demás arranques se mueven como mucho 18 s, sus peores casos
  hasta 72 s. Todo ello es la ponderación de los bordes: sin ella las cifras
  son las del build 65 al segundo. En el modelo de esta placa los arranques en
  frecuencia se asientan en 263–277 s frente a 217–226 del build 65 (las tres
  semillas de `coldstart.sh`; con 24 semillas la mediana es 281 s frente a
  248, con 4 arranques del build 65 sin asentar).
- Un detector congelado, con el lazo llamado como en la placa: dentro de la
  ventana (+300 y +1295 ns, en frecuencia y fuera de ella) como antes,
  2,5–12 mHz rms en la segunda mitad; congelado justo por debajo (−1700 ns en
  la placa de 3000 ns, donde el build 65 no lo leía en absoluto y mantenía la
  frecuencia en 0,2–0,5 mHz rms), el build 66 lo lee ahora como cualquier
  lectura congelada de dentro, y sale peor que todas ellas — 14,5–15,4 mHz
  rms, sd de fase 650–700 ns: un coste asumido a sabiendas. Los raíles quedan
  fuera de la cola: el de arriba está sobre el cero, 0 V bajo el suelo.
- Ni un segundo de `NOPH` tras los primeros 2000 s en 72 reproducciones de
  12,5 h, con el aterrizaje del 07.10 y con el modelo de placa (el build 65
  con el modelo de placa: cuatro ejecuciones que nunca se asentaron, 43 092 s
  cada una).
- `bench.py run --hw`: algoritmo 13 2,40 ns, parte lenta 0,88 ns, ADEV
  4,08e-12 a 1024 s, 1468 cambios de PWM por hora — las cifras del build 65
  hasta el último dígito, igual que los algoritmos 11 y 12 y las cuatro
  plantas anteriores, con la salida fina y con una de 16 bits. La sacudida
  tras un reinicio en el escenario del build 54: 9 / 28 / 9 / 22 / 9 LSB (16
  bits 9 / 28 / 9 / 21 / 9; con el lazo arrancando como en la placa 19 / 14 /
  19 / 21 / 19), sin cambios.
- `tools/algoswitch`, `lticsim`, `railwatch` (17/17), `livestore` (49/49 y
  3/3), `flashring` y `spansim` imprimen exactamente lo mismo que para el
  build 65.
- Pila: `kalman_ctl()` 608 bytes (antes 584); el camino más profundo de la
  tarea Control sigue siendo la escritura del anillo (1728 bytes), el del
  lazo 736. Flash +0,9 kB, RAM estática +12 bytes.
- Una revisión independiente del código no encontró fallos; sus sugerencias se
  incorporaron: un segundo repetido sigue sumando su movimiento esperado en la
  prueba de seguimiento, más de cuatro segundos repetidos seguidos cuentan
  como hueco, la prueba de la cola lee exactamente la tensión de la que salió
  la fase (la lectura la publica otra tarea), la ponderación de los bordes
  nunca empieza dentro de `LAT`, `KEPT` pasó a ser una palabra de tendencia, y
  `coldstart.sh` no deja entrar un `LOOPSIM_KEPT0` del shell en sus dos
  primeros bloques.
- En la placa, por confirmar: un arranque en frío y un reinicio por software
  directamente en `LA 13` arman una vez y enganchan en menos de diez minutos,
  sin `NOPH` tras el armado más allá de sus cuatro segundos deliberados;
  durante el enganche `KEPT` en alrededor de un tercio de los segundos y casi
  ningún `REJ`; un aterrizaje por debajo de la ventana (una lectura bajo
  ~1,0 V en el log) enganchado en vez de rearmado; en lock `KEPT` una vez cada
  mil segundos más o menos; y `SW` mostrando aún margen en la pila de Control.

Build 65, `GPSDO v1.08.65rt`: tres correcciones para un arranque lejos del
punto de trabajo — dos halladas en la primera ejecución del build 64 en la
placa (04.10), la tercera en el primer arranque del propio build 65 (07.10);
el punto de trabajo, junto con el tramo al que pertenece, guardado por el live
store; un anillo de flash que ya no pierde los ajustes al llenarse (con el
punto de trabajo guardado, ocurriría cada pocos meses) y en el que escribe una
sola tarea a la vez; guardados de ajustes que ya no se deshacen entre sí y un
`CR` que borra una vez; `LC` dejando el código del lazo donde lo encontró; un
aviso cuando un lazo va de un extremo del DAC al otro; y la descarga del
condensador del detector documentada como lo que es. La corrección del propio
build 64 aguantó su primera noche (23:30–08:00, algoritmo 13, 47,3–48,2 °C):
el contador de curvaturas de `LB` apenas se movió — 209 rechazos en 56 726 s
desde el arranque, que las lecturas congeladas del registro sitúan en los
primeros minutos tras el arranque — y solo un segundo de cada mil publicó una
lectura mantenida, cuando la noche del build 63 mantuvo uno de cada nueve. Es
la mejor noche registrada en esta placa: desviación típica de la fase 1,64 ns,
suelo blanco 0,94 ns, parte lenta 0,90 ns, R 1,32, ADEV 1,6e-9 a 1 s, 2,8e-12
a 1024 s y 7,0e-13 a 4096 s (build 63: 1,77, 1,15, —, 1,51, 1,9e-9, 3,0e-12,
—), el PWM cambiando 1316 veces por hora (1525), el mayor paso de un segundo
al siguiente 6,2 ns, ningún paso por encima de 10 ns y ninguna lectura
rechazada por el filtro de Kalman.

### Corregido (build 65)

- **El algoritmo 13 engancha desde lejos en lugar de oscilar de un raíl al
  otro.** El primer arranque del build 64 salió con el PWM en 42429, 1469 LSB
  (0,47 Hz) del punto de trabajo de la placa (~40960 — el código que guardaba
  el live store era antiguo, véase más abajo), con el picDIV aún sin
  sincronizar, y `LA 13` se tecleó durante el survey-in: el enganche quedó por
  entero en manos del algoritmo 13, solo con el TIM2. Llevó el PWM de un raíl
  al otro, 1 ↔ 65535 y −12,8 ↔ +8,4 Hz, con un periodo de diez minutos,
  durante hora y media, y nunca se acercó lo bastante en frecuencia como para
  armar el divisor. La causa es el límite a la rapidez con que puede cambiar
  la corrección de cada segundo, presente desde la v1.07 para que un reinicio
  no sacuda el oscilador: limitaba la frenada igual que la aceleración. En el
  registro la corrección cambia ~5 LSB cada segundo durante toda la oscilación
  (el límite: 516 LSB en el horizonte de adquisición de 100 s), así que un PWM
  lanzado a unos cientos de LSB por segundo no podía pararse y se pasaba más o
  menos toda la distancia que debía recorrer. Desde un desvío pequeño los
  términos de fase y de TIM2 lo amortiguan; desde uno grande cada oscilación
  superaba a la anterior. El límite ahora solo frena el crecimiento desde cero
  (y una inversión, que pasa por cero); la corrección puede reducirse tan
  rápido como pida el filtro. Reproducido con los números de esta placa —
  detector en el raíl, el contador contando como cuenta, la puerta de valores
  atípicos del firmware, el lazo arrancando solo con la media de 100 s llena,
  como arranca en la placa, el divisor aterrizando más o menos donde aterrizó
  el 04.10 (−449 ns; la simulación sortea −450 ± 150 ns) —, el build 64 falla
  desde ±800 LSB con todas las semillas y a ±300 con algunas; con esta
  corrección se asienta cualquier arranque hasta ±6000 LSB (±1,9 Hz), pero
  desde lejos despacio y con hasta seis armados: lo que lo hace rápido es el
  punto siguiente. El lazo enganchado no cambia, ni tampoco la sacudida tras
  un reinicio contra la que se puso el límite (véase Verificación). No se
  había visto antes porque la placa suele arrancar con el algoritmo 11 y pasar
  al 13 una vez enganchada, como antes de esa noche.
- **El algoritmo 13 ya no gobierna con una fase que nadie ha medido, y una
  media atrasada ya no condena a su detector.** El primer arranque del propio
  build 65 (07.10: un reinicio por software directo al algoritmo 13 con el
  viejo 42429, a 1498 LSB — 0,48 Hz — del punto de trabajo, el detector en el
  raíl) no había enganchado cuando se lanzó `CT` 14 minutos después: cuatro
  armados, hasta el 37,7 % de las lecturas rechazadas y, desde ~540 s, solo
  `NOPH`, con el detector leyendo dentro de la banda. La reproducción de
  arriba no lo mostraba porque llamaba al lazo desde el primer segundo,
  mientras que la placa lo llama solo con la media de 100 s llena; por ese
  camino el filtro toma la frecuencia de la cuenta de un segundo suavizada y
  armaba ya a los ~14 s, antes de que el suavizado se pusiera al día — un
  armado que la placa nunca hace. Reproducida como la ejecuta la placa, la
  mañana sale casi segundo a segundo (PWM mínimo 38377 a 263 s frente a 38395
  a 264, primer armado a 273 s frente a 273, 100 rechazos hasta 400 s frente a
  99, segundo armado a 410 s frente a 409) y solo se asienta tras ~41 minutos;
  desde +800 LSB acaban igual dos arranques de cada doce. Cuatro fallos en
  cadena. Con el detector en el raíl el filtro llevaba una fase construida con
  su propia estimación de frecuencia — las primeras lecturas del contador le
  escribieron de −3 a −7 µs — y la anulaba en el horizonte, llevando el
  oscilador 0,8 Hz hacia el otro lado (PWM 42429 → 38395 con un punto de
  trabajo de 40931). La puerta de armado leía la media de 100 s, que pasó por
  cero con el oscilador aún 0,77 Hz desviado, y armó sobre una fase que barría
  a 77 ns/s. La prueba de seguimiento comparaba el detector con la misma media
  atrasada — esperaba +1269 ns en una ventana en la que la fase se movió +189
  — y tras tres ventanas así dejó sin voz a un detector sano durante la media
  hora que dura su caducidad; los armados siguientes no podían devolverle la
  confianza. Y las lecturas del contador se predecían con media variación de
  retraso, lo que solo vale para una rampa recta. Ahora: no hay estado de fase
  hasta la primera lectura del detector tras un reinicio o un armado, o tras
  10 s sin ninguna, así que el control es solo de frecuencia mientras no haya
  fase; sin fase, una lectura del contador rechazada diez veces seguidas se
  adopta en vez de recortarse, y la varianza de la frecuencia no puede afirmar
  más de lo que permite la K de `CT`; la media de 100 s se lleva al segundo
  actual, exactamente, con las correcciones que el lazo ha anotado, para la
  actualización del contador, la prueba de seguimiento (redondeado al paso del
  contador, 0,01 Hz) y la puerta de armado (que debe pasar con un cuarto de
  esa corrección hacia cada lado — una K desviada un cuarto); y una lectura
  que salta cuando el divisor se resincroniza devuelve la confianza, algo que
  uno congelado no puede hacer. Reproducido: cualquier arranque de ±300 a
  ±6000 LSB se asienta en 327–480 s de mediana, como mucho 543 s, con dos
  armados como máximo (antes: 342–3305 s, como mucho 4298 s, hasta seis
  armados); el arranque de la mañana se asienta en 429 s con un armado, y en
  el camino su PWM se detiene a 5 LSB del punto de trabajo en vez de pasarse
  2500; con la K de `CT` entre la mitad y el doble de la de la planta, todos
  los arranques se asientan (como mucho 1462 s, frente a 11 177 s). Un
  detector congelado sostiene la frecuencia mejor, no peor (2,5–12 mHz rms
  frente a 6–26), el lazo enganchado no cambia ni en una centésima de
  nanosegundo, y tampoco la sacudida tras un reinicio.
- **La curvatura propia de la placa se aprende solo de ráfagas que leen la
  rampa.** El build 64 promediaba la curvatura de cada ráfaga tomada en el
  flanco, estuviera donde estuviera. Un detector contra su raíl no es una
  rampa: la ráfaga baja ~160 códigos en sus primeros 50 µs y luego queda
  plana, una «curvatura» de unos +70 códigos. A lo largo de la primera
  ejecución del build 64 (2,7 h en el raíl) la curvatura típica subió a +20, y
  cada vez que la fase cruzaba la ventana las ráfagas propias de la placa (−3
  a −4) se rechazaban como «bent unlike the board's bursts»: la lectura
  quedaba congelada hasta 7 s seguidos y se publicaba como válida. El arranque
  de la noche mostró lo mismo en miniatura — 150 s en el raíl antes del primer
  armado, y después lecturas congeladas de 3 a 4 s durante los siete minutos
  siguientes. Ahora una ráfaga cuenta solo si su recta cae dentro de la banda
  medida por `LC` (cero ± 0,55 del tramo barrido, la ventana en la que una
  fase se considera válida; sin `LC`, solo se excluyen los raíles).
- **Un código archivado bajo el tramo equivocado se remapea desde el tramo en
  el que está.** El registro del tramo (los ajustes) y el código (el live
  store) son dos escrituras, y el arranque remapeaba un código recuperado
  desde el tramo que nombra el REGISTRO. Hay dos maneras de que discrepen,
  ambas reproducidas en `tools/spansim` en una placa con los dos tramos
  calibrados: un corte de alimentación entre las dos escrituras tras mover el
  puente (el registro dice el tramo nuevo, el código sigue siendo del viejo) y
  un fallo al guardar el propio registro en un movimiento (el registro dice el
  tramo viejo, el código ya es del nuevo). El build 64 arrancaba el primero a
  1,2e-7 de la frecuencia — el código del tramo viejo en el camino nuevo — con
  23 µs de fase por recuperar y el enganche tras 1112 s, y el segundo
  remapeando un código que no lo necesitaba: a −11785, recortado a 1, 9,4e-8
  fuera, 41 µs de fase, 1483 s. La ranura del live store dice ahora en qué
  tramo está su código, y el arranque remapea desde ahí: el build 65 arranca
  los dos a −9,7e-13 y −3,0e-13. Una ranura escrita por el build 64 o anterior
  no tiene ese byte y el arranque la trata exactamente como antes.
- **Un anillo de flash lleno ya no borra los ajustes.** Los ajustes (`ES`, la
  K de `CT`, el registro del tramo), el registro de Kalman (KR/KQ/KT) y los
  datos live comparten un sector con nivelación de desgaste, y cuando se
  agotaban sus 255 ranuras el anillo borraba el sector y volvía a escribir
  solo la ranura que lo había llenado. La ranura más reciente de cada uno de
  los otros tipos se iba con las viejas: el siguiente arranque salía con los
  valores por defecto — «Settings: none stored», sin el algoritmo, `CT` ni
  KR/KQ/KT — o, si lo llenaba un `ES`, sin la calibración de `LC`. El fallo
  viene de cuando los ajustes pasaron al anillo, y no se veía porque el anillo
  tardaba mucho en llenarse: con los algoritmos 11–13 solo escribían en él los
  guardados, `LC` y los movimientos del puente. Guardar el punto de trabajo
  (más abajo) llevaría a una vuelta en pocos meses en una placa que deriva.
  Ahora una vuelta lee la ranura más reciente de cada tipo antes del borrado y
  las vuelve a escribir después, y luego la nueva. Un borrado que falla, una
  cabecera que no se relee bien y una copia que no se programa tienen cada uno
  un segundo intento; solo un corte de alimentación durante el borrado o en
  los pocos milisegundos siguientes, o una flash que falle dos veces, las
  pierde aún. Además, una ranura que un programado fallido dejó a medio
  escribir ahora se salta: hasta el build 64 cada escritura posterior, `ES`
  incluido, volvía a ella y volvía a fallar hasta el siguiente arranque.
- **Al anillo escribe una sola tarea a la vez.** Escriben en el anillo la
  tarea de control (el live store, la K de `CT`, el registro del tramo) y la
  CLI (`ES`, KR/KQ/KT, `CR`), y nada las separaba. Un guardado del live store
  que cayera en los pocos milisegundos de un `ES` — la tarea de control
  adelantándose a la CLI entre dos palabras de una ranura — ponía las dos
  escrituras en esa misma ranura: hasta el build 64 cada escritura posterior
  fallaba hasta el siguiente arranque. Ahora que una ranura estropeada se
  salta (arriba), cada escritor seguiría adelante, la ranura siguiente
  quedaría en blanco detrás de la más reciente y el siguiente arranque
  empezaría a escribir ahí, encima de los registros escritos después: un
  registro de ajustes guardado y leído bien desaparecería un reinicio más
  tarde. En mitad de una vuelta, la misma colisión podía deshacer el traslado.
  Ahora la escritura, la lectura y el borrado del anillo toman un mutex, y un
  arranque sigue después de la última ranura que recibió algún bit, no desde
  la primera en blanco. La carrera es anterior al build 65; la encontró la
  segunda revisión independiente de este build, inyectando un segundo escritor
  en cada operación de flash de una escritura.
- **`LC` deja el código del lazo donde lo encontró.** Las tres salidas de `LC`
  restauraban el pin pero no `gCtrl.pwm_output`, donde el barrido mantiene su
  propio código para las pantallas. El lazo parte de ese valor (y su camino
  fino del pin solo mientras ambos coinciden en un LSB), así que tras cada
  `LC` el primer paso del lazo volvía al código del barrido — 0,06 Hz fuera,
  ~190 LSB en la placa del autor — y el guardado que pide un `LC` aprobado
  guardaba ese código como punto de trabajo. Ahora cada salida restaura los
  dos, fracción incluida, como un `CT` fallido. Anterior al build 65; lo
  encontró la misma revisión.
- **Dos guardados de ajustes a la vez ya no se deshacen el uno al otro.** Un
  guardado parcial (`ES PID`, `ES TZ` y los demás, los guardados automáticos,
  un movimiento del puente, el de `CT`) lee el registro de ajustes más
  reciente, cambia su grupo y vuelve a escribir el registro entero, y guardan
  tanto la CLI como la tarea de control. Entrelazados, la segunda escritura
  partía del registro que la primera aún no había sustituido, y el grupo de la
  primera volvía a lo que era — un movimiento del puente durante un `ES PID`
  dejaba en la flash el PID antiguo. El bloqueo del anillo hace entera cada
  lectura y cada escritura, no el par; ahora un bloqueo propio del almacén de
  ajustes hace de cada guardado de ajustes una sola lectura y una sola
  escritura. Anterior al build 65 (TODO 159 (l)).
- **`CR` borra una vez, conserva el contador de borrados y dice cuándo ha
  funcionado.** El borrado vaciaba el sector, y el formateo que venía después
  no encontraba cabecera, tomaba el anillo por ajeno y lo borraba otra vez,
  contando los borrados desde 1 — y como un anillo recién formateado no tiene
  datos, el borrado se daba por fallido: cada `CR` imprimía «ring erase FAILED
  (flash locked?)». Ahora un solo borrado y una cabecera nueva, el contador
  sigue (`EW` sigue contando), y el mensaje dice que el anillo se borró.
  Anterior al build 65.

### Cambiado (build 65)

- **El live store guarda el punto de trabajo.** Hasta el build 64 el código
  solo se escribía junto con la deriva o la amortiguación aprendidas, y los
  algoritmos 11–13 no las mueven: el anillo del autor guardó 42429 durante
  semanas mientras el lazo trabajaba en ~40960, así que cada arranque en frío
  empezaba a 0,47 Hz del punto de trabajo — y por eso el primer arranque del
  build 64 llegó a pedirle al algoritmo 13 un enganche largo. Ahora el código
  se guarda por sí mismo cuando se ha alejado más de 0,02 Hz del guardado —
  con la K de `CT`, 62 LSB en la placa del autor y ~818 en el tramo REDUCED
  del desplazador de nivel V3, donde 64 LSB fijos (1,6e-10) habrían guardado
  más o menos una vez al día; 64 LSB en una placa sin `CT` — y el lazo lleva
  20 minutos enganchado sin interrupción y sin que nada más que él mueva el
  código. El veredicto de enganche del lazo solo cambia en su siguiente paso,
  así que cada una de estas cosas vuelve a empezar los 20 minutos: un código
  que se mueve más de 256 LSB entre dos pasadas de 200 ms; un código tecleado
  con `SP`, `up` o `dp`, aunque sea de un LSB (la CLI se lo dice al live
  store); y cualquier tramo que la tarea de control pasó en otra cosa — `C`,
  `CT` y `LC` corren en ella durante minutos, sin que las pasadas del live
  store los vean. Nunca en holdover, nunca mientras un movimiento del puente
  del tramo sigue en curso (antirrebote, guardado, ancla o CT pendiente) y no
  más a menudo que cada 20 minutos, como los demás valores live. Los
  algoritmos 0–9 no tienen enganche y nunca guardan un código de esta manera.
  La ranura crece de 27 a 28 bytes con el byte del tramo. Una escritura que
  falla se reintenta a los 20 minutos, no en cada pasada de 200 ms como antes,
  y un guardado pedido (tras `LC` o un movimiento del puente) la espera en
  lugar de perderse. Una ranura empaquetada mientras el mutex de control
  estaba ocupado más de 50 ms no se escribe en esa pasada: hasta el build 64
  salía con el código por defecto, 32767, en lugar del del lazo.
- **Un lazo que va de raíl a raíl lo dice.** La oscilación del build 64 duró
  hora y media sin que nada dijera que lo era: `NOPH` y un PWM que estaba
  donde estuviera ese segundo. Cuando el código que el lazo pone en el DAC
  llega a un extremo del rango y luego al otro sin enganche entre medias, cada
  una de esas pasadas se anuncia ahora una vez en la consola — `LOOP: rail to
  rail with no lock - PWM 65483 -> 52 in 181 s (swing 1, algorithm 13):
  diverging, not pulling in. LA 11 pulls in from far off.` (con el algoritmo
  11 termina en «Check CT and LPOL.», sin el detector en «Check CT.») — y la
  línea de telemetría muestra `RAILS` en lugar de la palabra de tendencia
  hasta que el lazo engancha, cambia el algoritmo, algo que no es el lazo
  mueve el código o pasan 30 minutos sin tocar ningún extremo. Lo que se
  vigila es adónde va el código, no a qué velocidad: un enganche honrado desde
  lejos hace correcciones grandes durante lo que haga falta y puede quedarse
  minutos contra un extremo, pero no llega al otro. Solo cuentan los pasos del
  propio lazo: un código puesto entre dos pasos por `SP`, `CT`, `LC` o un
  movimiento del puente reinicia la vigilancia, así que `SP 30` y después
  `SP 65500` no son una pasada. Solo avisa; decide el operador.
- **El condensador del detector se descarga tras cada lectura, con cualquiera
  de los dos detectores — y los comentarios y la documentación ya lo dicen.**
  `GPSDO_LTIC_ACTIVE_RESET` estaba activado en la configuración de serie
  mientras su comentario, `gpsdo_tasks.cpp` y el manual decían que con el
  detector RC clásico de Kaashoek se dejara apagado, porque «se limpia solo
  por la fuga», y que poner PA1 a nivel bajo «corrompe la carga que se mide».
  Lo segundo nunca fue cierto de una descarga hecha después de leer la ráfaga
  (~0,2 ms tras el flanco; el pulso dura alrededor de un microsegundo en
  enganche y como mucho ~3 µs dentro de la banda). Lo primero solo vale
  mientras la fuga es rápida: en una placa sin resistencia de descarga (la del
  autor no la tiene; el original de Lars con HC4046 descarga el condensador
  por 1 MΩ) la fuga es, muy probablemente, la corriente inversa del Schottky —
  decenas de ms a 48 °C (los 1,4–1,5 ms de «decay» que muestra `LB` son sobre
  todo el consumo del propio conversor) —, que en una placa fría baja varias
  veces y podría dejar parte de la carga de un segundo bajo la lectura del
  siguiente. El código no cambia; los comentarios, la tabla de interruptores y
  la parte 3.3 del manual y las notas del detector en el README recomiendan
  ahora la descarga para ambas variantes.
- `tools/loopsim`: `coldstart.sh` ejecuta los arranques en frío del
  algoritmo 13 con el detector en el raíl a desvíos de hasta ±6000 LSB con los
  números de una placa, y falla si alguno no se asienta (con un segundo árbol,
  imprime los dos). Perillas nuevas: `LOOPSIM_LNV`, `LOOPSIM_LZO`,
  `LOOPSIM_LRN`, `LOOPSIM_KP7` (el `LC` y el `CT` de una placa),
  `LOOPSIM_CNT=1` (el contador arrastra su fracción de una puerta a la
  siguiente; el redondeo por defecto lee exactamente cero por debajo de medio
  hercio) y `LOOPSIM_GATE=1` (la puerta de valores atípicos del firmware).
  Desde el primer arranque del propio build 65 llama además al lazo solo con
  la media de 100 s llena, como la tarea de control (`LOOPSIM_FULL100=1`,
  nueva — sin ella el algoritmo 13 armaba un arranque a 0,47 Hz ya a los
  ~14 s, por un camino que la placa nunca toma), y reproduce, además del
  aterrizaje del 04.10, el del 07.10 (−665 ± 110 ns). El aterrizaje del
  divisor ahora también quita el raíl, que con una banda más estrecha que
  ~2800 ns se quedaba puesto para siempre.
- `tools/spansim`: la ranura del live store lleva su tramo como en el
  firmware, y un escenario nuevo reproduce los dos casos de corte de
  alimentación descritos arriba (`livestop`, `setfail`).
- Nuevo: `tools/livestore` ejecuta el `gpsdo_live_store.cpp` del firmware
  contra un anillo en memoria, `tools/railwatch` el vigilante de
  `gpsdo_health.cpp` y `tools/flashring` el núcleo del anillo
  (`gpsdo_flash_ring_core.c`) sobre un sector en RAM que se comporta como una
  flash NOR.
- `tools/lticsim`: el arnés ejecuta también `ltic_bend_track()`.
- `tools/gpsdo_tuner.py`: la etiqueta de estado conoce `RAILS` — da su
  significado y se pone en rojo.
- La línea de firmware del manual nombra el build que describe (65; seguía
  diciendo 59).

### Verificación (build 65)

- hostcheck limpio en las 18 configuraciones (arm-none-eabi, cortex-m4);
  ningún aviso nuevo con `-Wall -Wextra` en los archivos cambiados.
- `tools/loopsim/coldstart.sh`, build 64 frente al build 65, tres semillas a
  desvíos de 0, ±300, ±800, ±1469, ±3000 y ±6000 LSB, con el lazo arrancando
  con la media de 100 s llena, para el aterrizaje del 04.10 y el del 07.10: el
  build 64 se asienta desde 0, desde ±300 en siete arranques de doce y desde
  nada mayor; el build 65 desde todos, en 149–482 s y con un armado cada uno.
  El build 65 anterior a las correcciones del 07.10 también se asentaba desde
  todos, pero en hasta 3338 s y con hasta seis armados.
- La sacudida tras un reinicio contra la que se puso el límite en el build 54,
  en el escenario del propio build 54 (planta nocturna del 03.09, cinco
  semillas de ruido, el mayor paso de un segundo en el primer minuto, LSB):

  | | s1 | s2 | s3 | s4 | s5 |
  |---|---|---|---|---|---|
  | antes del build 54 | 48 | 78 | 175 | 120 | 16 |
  | build 64 | 13 | 27 | 9 | 19 | 10 |
  | build 65 | 9 | 28 | 9 | 22 | 9 |

  El build 64 reproduce las cifras del build 54 al dígito; el build 65 no es
  ni mejor ni peor. Lo mismo con salida de 16 bits (`LOOPSIM_FINE=0`): 13 /
  27 / 9 / 19 / 11 frente a 9 / 28 / 9 / 21 / 9. Las correcciones del 07.10
  dejan estas cifras como están, con cualquiera de las dos salidas; con el
  lazo arrancando con la media llena, como en la placa, su primer minuto da
  19 / 14 / 19 / 21 / 19 LSB antes y después de ellas.
- `bench.py run --hw` (el escenario calibrado contra la placa): algoritmo 13
  2,40 ns, parte lenta 0,88 ns, ADEV 4,08e-12 a 1024 s, como en el build 64,
  con 1468 cambios de PWM por hora frente a 1475; algoritmos 11 y 12
  idénticos. En las cuatro plantas anteriores las medias geométricas del
  algoritmo 13 coinciden dentro del 1 % (fase y ADEV dentro del 0,25 %); con
  salida de 16 bits el mayor movimiento individual del DAC en toda una
  ejecución baja de 2,6 a 2,3 LSB.
- Fuera del árbol, `loopsim` con el lazo arrancando como en la placa, con los
  números de esta placa, para las correcciones del 07.10: doce semillas por
  desvío de ±300 a ±6000 LSB, ambos aterrizajes — las cifras de arriba; con la
  K de `CT` a 0,5; 0,7; 0,8; 1; 1,25; 1,4 y 2 veces la de la planta, todos los
  arranques se asientan (mediana 434–597 s frente a 541–926, como mucho 1462 s
  frente a 11 177); un detector congelado (+300 y +1295 ns, en frecuencia y
  fuera de ella) 2,5–12 mHz rms en la segunda mitad de la ejecución frente a
  6–26, desviación de la fase 143–545 ns frente a 191–1794; en la placa con
  banda de 3000 ns, cuyo raíl se lee dentro de la banda a través de la puerta
  de valores atípicos, los arranques a 0–300 LSB se asientan en 391 s de
  mediana frente a 482 (como mucho 578 s frente a 4431) y los de 800–3000 LSB
  en 479 s, cuando antes 40 de 72 no se asentaban nunca; ni un segundo de
  `NOPH` tras los primeros 2000 s en 72 ejecuciones de 12,5 h (ruido blanco y
  el de `--hw`; antes cinco, todas de arranques a +1498 que no habían
  enganchado). Las piezas por separado: el retraso exacto sustituido por la
  media variación dejó sin asentarse 6 de 60 arranques con K 1,4 veces la de
  la planta; sin la cota de P11, con K 0,5 y 0,7 veces la mediana fue de 1352
  y 788 s en lugar de 597 y 454; sin la confianza devuelta en el aterrizaje,
  los arranques pequeños de la placa de 3000 ns tardaron 2307 s de mediana,
  tres de 72 nunca; sin el redondeo en la prueba de seguimiento, una noche
  ruidosa perdió su detector durante 30 minutos.
- `tools/lticsim/run.sh`: tres comprobaciones nuevas — las ráfagas del raíl
  no enseñan curvatura, las de la banda sí, también tras 600 s en el raíl —
  19/19 a τ 5, 27 y 100 ms; con el seguimiento del build 64 fallan la primera
  y la tercera. Los números del modelo son idénticos a los del build 64.
- `tools/spansim/run.sh`: cada escenario anterior a este build imprime
  exactamente lo que imprimía el build 64; el nuevo da las cifras de arriba.
- `tools/livestore/run.sh`: 52/52 — una ranura de 27 bytes del build 64 se
  carga con el tramo desconocido; no se escribe ningún código antes de 20
  minutos de enganche ininterrumpido, tras una interrupción, por 64 LSB, en
  holdover, con el tramo en curso, justo después de `SP` (aún «enganchado»),
  durante una calibración ni en los 20 minutos siguientes (doce minutos sin
  pasada, el código dejado a 186 LSB), ni tras un `SP`, `up` o `dp` demasiado
  pequeño para la prueba de salto (`up1` incluido); 65 LSB tras 20 minutos sí,
  como ranura de 28 bytes que nombra su tramo; una placa aún sin ranura guarda
  su primer código tras el enganche; una escritura que la flash rechaza se
  intenta una vez y luego no durante 20 minutos, y un guardado pedido la
  espera en lugar de perderse; con el mutex de control ocupado no se escribe
  nada, y la pasada siguiente escribe el código del lazo; el umbral sigue a la
  K de `CT` — 62 LSB en la placa del autor, 818 en un tramo REDUCED, 64 LSB
  sin `CT`. Con el código anterior a la segunda revisión fallan siete de las
  comprobaciones añadidas con ella.
- `tools/railwatch/run.sh`: 17/17 — la oscilación del 04.10 se anuncia en su
  primera llegada al otro extremo y hasta un enganche; un enganche que pasa
  diez minutos contra un extremo, el mismo extremo dos veces, un enganche
  entre los extremos, un cambio de algoritmo, 30 minutos entre los extremos,
  `SP 30` y después `SP 65500` con el lazo sosteniendo el código, y una
  restauración entre los extremos quedan en silencio; tras un `SP` a un
  extremo, la carrera del propio lazo hasta el otro se anuncia, y un `SP`
  termina un episodio. Reproducido sobre el registro del 04.10 habría hablado
  872 s después del encendido y catorce veces hasta `LA 11`; en las 15,7 h de
  la noche y en los 33 arranques en frío simulados del build 65 (cada desvío
  de la lista de arriba, tres semillas, contados como nunca enganchados), ni
  una vez; en los veinte arranques del build 64 que nunca se asentaron (todas
  las semillas a ±1469, ±3000 y ±6000, una a +800 y otra a −800), en los
  veinte.
- `tools/flashring/run.sh` (nuevo): el núcleo del anillo del firmware sobre un
  sector en RAM que se comporta como una flash NOR — 1000 escrituras live a lo
  largo de tres vueltas conservan el único registro de ajustes y de Kalman, un
  reinicio lee los tres, una vuelta provocada por `ES` conserva el registro
  live más reciente, 8000 escrituras aleatorias de cualquier tipo y longitud a
  lo largo de treinta vueltas con reinicios entre medias leen siempre el más
  reciente de cada tipo, una ranura estropeada por un programado fallido se
  salta, también la última, un arranque sigue después de la última ranura
  escrita y no desde una en blanco dejada detrás de ella, una vuelta reintenta
  una vez un borrado fallido, una cabecera fallida (con error, o corta sin él)
  y una copia fallida, y el borrado de `CR` borra una vez y conserva el
  contador: 17/17. El núcleo del build 64 falla 13 de ellas.
- Fuera del árbol, sobre el núcleo del anillo: el arnés de la segunda revisión
  pone un corte de alimentación, un fallo de la flash o un segundo escritor en
  cada operación de flash de una escritura — tras el cambio del arranque
  ninguna escritura posterior cae ya sobre una ranura escrita (antes lo hacían
  288 ejecuciones con un segundo escritor y 6 con un corte que dejó ranuras en
  blanco entre otras escritas); un segundo escritor dentro del núcleo sigue
  perdiendo registros, y eso es lo que deja fuera el mutex. Con un fallo de la
  flash en cualquier operación de una escritura ya no se pierde ningún
  registro — antes de los reintentos, 51 pérdidas tras un reinicio y 183
  dentro de la sesión. Un corte de alimentación en cada una de las 370
  operaciones de flash de una secuencia de escrituras a través de una vuelta
  nunca lee un valor que no se escribió, y el anillo siempre arranca y acepta
  escrituras.
- Pila: `kalman_ctl()` 584 bytes, `ltic_read_fast()` 64 y `ltic_fit()` 104,
  sin cambios; en la tarea de control `live_store_tick()` 88 (antes 56) y
  `health_watch_loop()` 16; el camino de escritura del anillo tiene 1112 bytes
  de profundidad en lugar de 1048 (`fr_write()` 64 + `fr_put()` 1048, frente a
  `fr_write()` 1048) — en las tareas de control y de CLI, a comprobar con
  `SW`. Flash +2,4 kB (0,7 kB de ellos las correcciones del 07.10); RAM
  estática +1,6 kB, de ellos 1,5 kB el búfer del anillo para los registros que
  traslada, y dos mutex, el del anillo y el del almacén de ajustes, unos
  160 bytes de heap (el build 64 en la placa del autor ocupaba 49,5 kB
  estáticos de 128 kB).
- En la placa, por confirmar: un arranque en frío directamente en `LA 13` — o
  `LA 13` tecleado durante el survey-in — engancha sin pasarse del punto de
  trabajo, arma el divisor una vez y se asienta en menos de diez minutos, sin
  ninguna línea `LOOP:`; tras él `LB`, varias veces seguidas, muestra
  «typical» cerca de −3 a −4, casi ningún rechazo por curvatura y ninguna
  lectura rechazada, y el registro ninguna lectura congelada tras el armado; a
  los 20 minutos de enganche el live store escribe una ranura nueva, y en el
  siguiente arranque `Initial PWM=` queda cerca de 40960 en lugar de 42429;
  tras un `LC` el PWM de la línea de telemetría vuelve a donde estaba antes; y
  `SW` sigue mostrando margen en las pilas de las tareas Control y CLI.

Build 64, `GPSDO v1.08.64rt`: dos correcciones de la lectura en el flanco, tras
la primera noche del build 63 en la placa (algoritmo 13, 47,8–49,4 °C) y 70
`LB` tecleados a la mañana siguiente. La corrección del build 63 funcionó:
entre las 23:30 y las 08:00, como para el build 62, el mayor salto de la fase
de un segundo al siguiente fue de 6,5 ns (build 62: 22 ns, con 98 saltos de
más de 10 ns) y el filtro de Kalman no rechazó ninguna lectura (54). Pero la
noche no fue más tranquila — desviación típica de la fase 1,77 ns, ruido
blanco 1,15 ns, ADEV 1,9e-9 a 1 s y 3,0e-12 a 1024 s (build 62: 1,74; 1,14;
2,0e-9; 2,9e-12) — y uno de cada nueve segundos publicó una lectura
mantenida, cuando la noche del build 62 mantuvo más o menos una de cada
setenta. Los contadores de `LB` dijeron por qué: de 61 380 s, 7064 ráfagas
rechazadas por su curvatura (11,5 %), 75 por demasiadas conversiones fuera de
la recta (todas en los primeros 80 minutos), ninguna por otro motivo.

### Corregido (build 64)

- **La puerta de curvatura cuenta desde la curvatura propia de la placa.**
  Toda ráfaga en la placa se curva: cada conversión se lleva ~2,8 códigos de
  la carga del condensador (0,12 %), así que la ráfaga baja ~180 códigos — el
  «decay ~1.4 ms» de `LB` es sobre todo eso, no la fuga — y la recta que pasa
  por ella falla en el flanco por unos pocos códigos, igual cada segundo. Las
  70 ráfagas que mostró `LB` el 04.10 se curvaban −3,1 códigos de mediana, con
  una dispersión de 1,2. Contada desde cero, como hasta el build 63, la cola
  de esa distribución se rechazaba como curvada (5 de las 70, cada una como
  las demás), y cada rechazo mantenía la lectura anterior. Cuánto se curvan
  las ráfagas de una placa no es fijo — con la misma puerta, la noche del
  build 62 mantuvo más o menos una lectura de cada setenta y la del build 63
  una de cada nueve —, así que el firmware ahora la sigue: un promedio, de
  ~32 s, de la curvatura de cada ráfaga tomada en el flanco (también las
  rechazadas, o un cambio no podría seguirse), cada una contando como mucho
  1 código, empezando desde cero al arrancar (el −3 de una placa queda a medio
  código unos dos minutos después). Una ráfaga se rechaza solo si su
  curvatura difiere de ese promedio en más de 3,5 códigos y en 5 sigmas de su
  propio ruido — la misma prueba que antes, contada desde la curvatura de la
  placa en lugar de desde cero. Contando desde −3,1, de las 70 se rechaza como
  mucho una en vez de cinco: la que una transmisión serie había subido ~20
  códigos.
- **La línea de comandos guarda silencio alrededor del flanco.** Con `LB`
  tecleado 70 veces en menos de tres minutos, la lectura del flanco siguiente
  salió de 8 a 20 ns alta 30 veces: los ~3 kB de `LB` aún estaban saliendo por
  la UART del Bluetooth (57600 baudios, ~0,5 s) cuando llegaba el flanco, y
  una ráfaga tomada entonces quedaba ~20 códigos más alta. El filtro de Kalman
  rechazó 27 lecturas en esos minutos (una en toda la noche anterior) y su R
  subió de 1,50 a 3,64. Ahora la CLI retiene su salida desde 150 ms antes de
  cada flanco (predicho como para la ráfaga) hasta 2 ms después; el búfer de
  512 bytes de la UART del Bluetooth se vacía en ~90 ms. No se pierde nada: un
  listado largo como `LB` sale con una breve pausa cada segundo. Sin flanco
  del que predecir no hay pausa. El informe periódico no se retiene; sale
  justo después del flanco.

### Cambiado (build 64)

- `LB` muestra la curvatura propia de la placa tras la de la ráfaga (`bend
  -3.32 (typical -3.10)`), y una ráfaga rechazada por ella como «bent unlike
  the board's bursts».

### Verificación (build 64)

- hostcheck limpio en las 18 configuraciones (arm-none-eabi, cortex-m4); sin
  avisos nuevos con `-Wall -Wextra` en los ficheros modificados.
- `tools/lticsim/run.sh` tiene dos comprobaciones nuevas — una ráfaga curvada
  5 códigos se rechaza contando desde cero y pasa contando desde el −5 propio
  de una placa, y una curvada 6 códigos más allá se rechaza —, 16/16 con τ 5,
  27 y 100 ms; y una línea nueva en el modelo: las ráfagas curvadas como las
  de la placa (−3,1 códigos, con 2,1 códigos de ruido de una conversión a la
  siguiente) se rechazan el 2,3–2,5 % de las veces contando desde cero, nunca
  contando desde su propia curvatura. Los demás números del modelo son
  idénticos a los del build 63.
- Pila de FreqRelay: `ltic_fit()` 104 bytes de marco (antes 96),
  `ltic_read_fast()` sin cambios en 64, así que el pico (la lectura y el
  ajuste) es 8 bytes más hondo; `ltic_quiet_now()` en la tarea de la CLI, 8.
  RAM estática +20 bytes; flash +2,3 kB, casi todo la espera de la CLI,
  insertada en cada una de sus llamadas de salida.
- No hace falta un `LC` nuevo: una ráfaga cuya recta se sostiene se lee como
  antes.
- En la placa, por confirmar: el contador de curvatura de `LB` casi quieto, y
  con él las lecturas mantenidas; «typical» cerca de −3 en esta placa; y `LB`
  tecleado una y otra vez sin dejar ninguna lectura rechazada.

Build 63, `GPSDO v1.08.63rt`: una corrección y unos contadores, tras la primera
noche del build 62 en la placa (algoritmo 13, 23:30–08:00, a los mismos
47,5–48,5 °C que las noches anteriores). Con la lectura en el flanco, el ruido
blanco del detector bajó a 1,14 ns (build 61: 1,64; build 60: 2,07), la
desviación típica de la fase a 1,74 ns (2,65; 2,63) y el ruido de medida R del
filtro de Kalman a 1,41 (2,27; 2,43); la ADEV de la fase es 2,0e-9 a 1 s
(2,8e-9; 3,6e-9) y 2,9e-12 a 1024 s (4,5e-12 en ambos), y el PWM cambió 1330
veces por hora (1860; 1791). El pico cada 233,24 s desapareció: una prueba de
periodicidad sobre esa rejilla da 68 para el build 61 y 0 para el build 62.
Quedaron picos sueltos de hasta ~20 ns, 55 en la noche.

### Corregido (build 63)

- **Una lectura mantenida conserva su propia corrección del diente de
  sierra.** Cuando se mantiene la lectura de un segundo — el flanco no
  captado o la recta rechazada (hasta 3 s seguidos), o un salto que la puerta
  de valores atípicos retiene —, la tensión publicada es la de un pulso
  anterior, pero el build 62 le asociaba el qErr del pulso nuevo, tanto para
  el lazo (`ubx_timtp_latch()`) como para la pantalla. En un segundo en el que
  el diente de sierra del receptor saltaba, la fase saltaba con él: en los 97
  picos de ese registro Vphase es igual que un segundo antes y qErr no.
  Alrededor del 1,3 % de los segundos de la noche fueron mantenidos. El filtro
  de Kalman rechazaba esos picos (~6 por hora), así que el lazo apenas los
  notaba; el registro y la pantalla, sí. Ahora una lectura mantenida conserva
  el qErr fijado con ella (`ubx_timtp_latch_keep()` solo avanza el número de
  pulso). Reproducido sobre el registro de esa noche: desviación típica de la
  fase 1,74 → 1,57 ns, su mayor salto 23 → 8 ns, ADEV a 1 s −23 %. Lo mismo
  vale en `LRM 0`, cuya puerta emparejaba igual un salto retenido con el qErr
  nuevo.

### Cambiado (build 63)

- **`LB` cuenta qué pasó con cada segundo desde el arranque**, para que de
  dónde vienen los segundos mantenidos — uno de cada cien, al azar, cosa que
  ninguna ráfaga suelta muestra — pueda leerse en la placa. El flanco:
  captado, llegó antes (un flanco antes de que la ráfaga estuviera lista),
  perdido, TIM2 (no llegó), no intentado (sin segundo para predecir, un
  flanco aún sin leer, el túnel abierto). La recta: aceptada, o rechazada por
  pocas conversiones, demasiadas fuera de la recta, curvatura u otro motivo
  (la temporización de la ráfaga, TIM2, fuera de escala). Después, cuántas
  veces se mantuvo la lectura anterior y los segundos sin flanco nuevo. Para
  la última ráfaga `LB` dice también por qué se rechazó su recta. Los
  contadores viven solo en RAM y no se guardan; el informe periódico no
  cambia.

### Verificación (build 63)

- hostcheck limpio en las 18 configuraciones (arm-none-eabi, cortex-m4); sin
  avisos nuevos con `-Wall -Wextra` en los ficheros modificados.
- `tools/lticsim/run.sh` comprueba ahora también el motivo que da el ajuste
  en cada rechazo, tal como lo imprime `LB`: TIM2 parado y fuera de escala —
  otro; 15 conversiones — pocas; nueve picos — fuera de la recta; un pulso
  aún activo durante 12 conversiones y una curvatura de 6 códigos —
  curvatura. 14/14 con τ 5, 27 y 100 ms, y las cifras del modelo idénticas a
  las del build 62.
- Pila de FreqRelay: `ltic_edge_sync()` 48 bytes de marco (antes 40),
  `ltic_read_fast()` sin cambios, 64, así que el máximo (la lectura y el
  ajuste) no cambia. RAM estática +96 bytes: los contadores y su copia en la
  CLI.
- En la placa, por confirmar: ningún pico de un segundo donde salta qErr en
  el registro de una noche, y los contadores de `LB` dicen de qué motivo
  vienen los segundos mantenidos.

Build 62, `GPSDO v1.08.62rt`: el detector de fase se lee en el propio flanco del
PPS, con el chip en silencio y el convertidor manejado directamente por sus
registros. La recta del build 61, registrada en la placa durante una noche, bajó
el ruido blanco del detector de 2,06 a 1,61 ns — y, con una lectura tan limpia,
dejó ver un pico de un segundo de +10…16 ns cada 233,24 s, en ambos modos de
lectura: el batido del segundo del GPS con el tick de 1 ms del RTOS (el reloj
del MCU se desvía 4,29 ppm en esa placa), que una vez por periodo ponía el
tick, y lo que éste despertaba, sobre el pulso de carga. Ninguna aritmética
sobre la ráfaga lo quita; el build 62 aparta el chip del pulso.

### Cambiado (build 62)

- **LTIC: la ráfaga se toma en el flanco, con el chip en silencio.**
  `vFreqRelayTask` predice el siguiente flanco a partir de las dos últimas
  capturas (TIM2 cuenta el OCXO, así que su último segundo dice dónde terminará
  el siguiente, con un tick de error), duerme hasta 1–3 ms antes y espera con
  el planificador detenido. Desde 10 µs antes del flanco hasta 5 µs después
  todas las interrupciones quedan enmascaradas y la tarea consulta ella misma
  el indicador de captura: en el pulso no corre más que ese bucle — ni tick,
  ni tarea, ni interrupción. Son ~15 µs por segundo (35 como mucho, si el
  flanco se retrasa). La interrupción de captura se ejecuta en cuanto termina
  la ráfaga.
- **El convertidor se maneja por sus registros, no con `analogRead()`.** Un
  `analogRead()` tarda 54,5 µs en la placa — en cada llamada inicializa el
  ADC, lo resetea y le para el reloj —, así que las dieciséis conversiones del
  build 61 iban de 64 a 942 µs tras el flanco. Ahora son 64 conversiones de
  ~1,4 µs, con el mismo tiempo de muestreo (15 ciclos) y reloj (PCLK2/4) que
  usa `analogRead()`, la primera 5 µs tras el flanco, ~90 µs en total
  (`LTIC_EDGE_N`, y `LTIC_ADC_CHANNEL` junto al pin en `gpsdo_config.h`).
  Corren dentro de una sección crítica de FreeRTOS: el tick, los
  temporizadores y la interrupción de captura esperan a que acabe la ráfaga,
  pero los puertos serie y el USB, que en este núcleo están por encima del
  nivel del RTOS, siguen funcionando — un GPS a 115200 baudios no pierde nada.
  Una conversión que alguno de ellos alargó queda fuera de la recta (de cada
  una se registran el comienzo y la duración). El ADC queda como lo deja
  `analogRead()`, y las lecturas de `ControlTask` no cambian; su parada del
  planificador alrededor de ellas es lo que mantiene el convertidor libre
  cuando llega el flanco. Con el túnel del GPS abierto (`T`), cuya velocidad
  decide el usuario, no se espera al flanco.
- **Una conversión de VREFINT ~60 µs antes del flanco**, con los 20 µs de
  muestreo que VREFINT necesita. Cada conversión empieza repartiendo carga
  entre el condensador de muestreo del ADC (~4 pF) y el nodo de 1 nF — un
  0,4 % de lo que ese condensador guardaba de su conversión anterior, hasta ~9
  códigos. Ahora es lo mismo cada segundo, y no lo que dejaron Vctl, Vcc o la
  ráfaga anterior.
- **La recta se lee en el flanco, t = 0** — la carga que entregó el pulso,
  antes de que se fugara nada. La lectura ya no depende del ritmo de la fuga
  (`LB` midió τ ≈ 27–30 ms, no los ~5 ms que suponía el código; la fuga de un
  Schottky crece con la temperatura) ni de lo que tarda una conversión;
  `LTIC_TREF_US` desaparece. Modelado con los anchos de código medidos
  (`tools/lticsim`, τ 27 ms, ruido del ADC 1,0–1,5 LSB): error por lectura
  1,18–1,56 LSB con la mediana, 0,37–0,47 con la recta en el flanco; no
  linealidad junto al punto de enganche 0,22 → 0,07 LSB rms. La ráfaga abarca
  sólo ~7 códigos, así que la escalera del ADC la suaviza el ruido y no la
  descarga, y la pendiente local allí es 1,09 (la mediana: 0,95). Sin la
  conversión de VREFINT el modelo da 1,01 LSB.
- **Cuando el flanco no se puede cazar así** — los dos primeros tras el
  arranque, un flanco adelantado o perdido, un despertar retrasado, el túnel
  abierto — la misma ráfaga se toma en cuanto la interrupción de captura
  despierta la tarea, medida desde el flanco capturado y leída igualmente en
  t = 0 (modelo: sd 0,91 LSB, nivel a 0,04 LSB de la lectura en el flanco).
  Sólo que el pulso no encontró el chip en silencio, así que esa lectura se
  retiene: se conserva la anterior hasta 3 segundos seguidos y después se usan
  las tardías. Una ráfaga en la que la recta no puede apoyarse — menos de 16
  conversiones, más de 8 fuera de la recta, TIM2 sin contar, un comienzo más
  de 300 µs tras su flanco, un resultado fuera de la escala del ADC o, en una
  ráfaga tomada en el flanco, una curvatura real (5σ frente al ruido propio de
  la ráfaga) que valga más de 3,5 códigos en el flanco — se retiene igual y
  luego cede a la mediana de la ráfaga, llevada hasta el flanco por la
  pendiente de la última recta (desde no más de 1 ms). Un segundo sin flanco
  nuevo (el tiempo límite de 2 s) recibe la mediana, como antes.
- **`LRM 0` es la lectura del build 60, sin cambios** (dieciséis
  `analogRead()` desde 50 µs, su mediana, sin esperar al flanco), para un A/B.
  Los dos modos leen la fuga en momentos distintos — t = 0 frente a ~470 µs,
  un 2 % del nivel —, así que una calibración `LC` pertenece al modo en que se
  hizo: ejecute `LC` una vez tras actualizar. `LB` imprime la ráfaga: tomada en
  el flanco o tarde, la recta en el flanco, su pendiente y la constante de
  fuga que implica, su dispersión y curvatura, el código de VREFINT y las 64
  conversiones con sus tiempos desde el flanco y su duración.
- La lectura de arranque en `SensorTask` desaparece; `vFreqRelayTask` es la
  única tarea que la llama.

### Verificación (build 62)

- hostcheck limpio en las 18 configuraciones (arm-none-eabi, cortex-m4); los
  archivos cambiados compilan sin avisos con `-Wall -Wextra`.
- `tools/lticsim/run.sh`, reescrito para la lectura en el flanco, ejecuta el
  propio `ltic_fit()` del firmware: un TIM2 parado y 15 conversiones se
  rechazan; las conversiones alargadas, uno y cuatro picos y un juego 80/40/20
  quedan fuera, nueve picos se rechazan; un pulso que sigue durante las 5
  primeras conversiones queda fuera, durante 12 se rechaza; una curvatura de 6
  códigos se rechaza en el flanco y no se filtra en una ráfaga tardía; la curva
  propia de la fuga pasa; un resultado fuera de escala se rechaza; las cifras
  de arriba con τ 5, 27 y 100 ms. Ninguna ráfaga, en el flanco o tardía, se
  rechaza con ruido del ADC de 0,2 a 2 LSB; una curvatura de 6 códigos se
  rechaza el 97 % de las veces con 1,5 LSB.
- Dos revisiones de un subagente. Aplicado: las conversiones sacadas de la
  ventana totalmente enmascarada (mantenían todas las interrupciones apagadas
  ~110–170 µs, bastante para desbordar la UART del GPS a 115200), las
  conversiones alargadas descartadas, el tiempo de muestreo de VREFINT, el
  filtro de curvatura sólo para ráfagas tomadas en el flanco (en las tardías
  lleva demasiado lejos la curvatura aparente), la mediana de reserva llevada
  al flanco, la predicción abandonada tras un segundo sin flanco, el túnel
  respetado.
- Pila de FreqRelay (192 palabras): `ltic_read_fast()` 64 bytes de marco (48
  antes), `ltic_edge_sync()` 40 más `ltic_burst()` 40, los 96 del ajuste sólo
  tras la ráfaga; la ráfaga se escribe directamente en el registro estático que
  lee `LB` (arm-none-eabi `-fstack-usage`). RAM estática +~0,8 kB, sobre todo
  ese registro y su copia en la CLI.
- En la placa, por confirmar: `LB` dice "taken at the edge", su primera
  conversión ~5 µs tras el flanco, la fuga ~27–30 ms como antes (mucho más
  corta indicaría que el propio convertidor carga el nodo), y los picos cada
  233,24 s desaparecidos del registro de una noche.

Build 61, `GPSDO v1.08.61rt`: los valores por defecto del build 60 para los
algoritmos 12 y 13, deshechos donde la placa demostró que eran erróneos. Se
eligieron en una simulación sin el ruido rápido del propio oscilador, y los
registros de esa misma semana dieron a ambos algoritmos aproximadamente el
doble de ruido de fase que al algoritmo 11. El algoritmo 13 supera ahora al
algoritmo 11 en la placa. Y el detector de fase se lee de una recta a través de
toda la ráfaga, en un instante fijo tras el flanco, en vez de una sola
conversión.

### Cambiado (build 61)

- **Algoritmo 13: de nuevo `KT` 100 s, y `KC` 0 = auto = `KT/6` (16 s; en el
  build 60 era `KT`, antes `KT/3`).** Medido en la placa, una noche cada uno:
  desviación típica de la fase registrada 2,63 ns frente a 2,73 del algoritmo
  11, ADEV a 1024 s 4,4e-12 frente a 4,7e-12 y a 4096 s 1,11e-12 frente a
  1,17e-12; la media de 64 s 1,07 ns frente a 1,13. El coste es el movimiento
  del DAC: el PWM cambia unas 2,5 veces más a menudo que con el algoritmo 11,
  de 1 a 4 LSB. `KT 200` / `KC` = `KT` del build 60 había registrado 5,62 ns.
  Durante las 24,5 h de ese registro, también de día (placa a 47,8–51,7 °C),
  la desviación por horas se mantuvo en 2,4–2,9 ns. Una placa conserva lo
  guardado, y teclear cualquiera de `KR`, `KQ`, `KT` o `KC` guarda los cuatro:
  una placa en la que se tecleó alguno con el build 60 arranca con `KT 200`
  (`KC` auto 33). `KL` lo muestra; `KT 100` y `KC 0` restauran el valor por
  defecto.
- **Algoritmo 12, modo tranquilo (`MM 1`): los niveles cortos ya no necesitan
  el triple de su límite, y el nivel desde el que el término de frecuencia se
  aplica entero queda fijo en 128 s en vez de seguir a `MR`.** En la placa, el
  modo tranquilo del build 60 registró 6,07 ns con `MR 7` y 9,51 con `MR 10`,
  frente a 2,73 del algoritmo 11 esa misma semana: los niveles cortos
  respondían a la deriva rápida del propio oscilador y, frenados, la dejaban
  pasar; con `MR 10` la frontera se movía a 1024 s y reducía a la mitad el
  término de frecuencia por debajo. En la simulación calibrada (abajo): 5,2 ns con
  `MR 7` y 5,1 con `MR 10` (build 60: 6,9 y 9,3; `MM 0`: 6,1 y 5,6), con el PWM
  moviéndose cinco veces menos que con el algoritmo 11. El algoritmo 12 sigue
  sin alcanzar al algoritmo 11. La rampa (1 LSB/s) y la retirada exacta en el
  cruce por cero se mantienen. Por debajo de `MR 6` ninguna corrección llega a
  128 s, así que allí el término sigue a la mitad (en la simulación, `MR 5` no
  pierde nada con ello: 5,1 ns frente a 5,3).
- **LTIC: la fase se lee de una recta a través de toda la ráfaga, no de su
  mediana.** Las dieciséis conversiones tras cada flanco no son dieciséis
  miradas a una misma tensión: el condensador se descarga (~5 ms) y la ráfaga
  dura ~350 µs, así que los códigos caen más de cien y su mediana es sin más la
  conversión central en el tiempo — una sola conversión, en el instante que
  dejara el despertar de la tarea. Eso costaba por partida doble. En 24,6 h de
  lecturas registradas cerca del punto de enganche los códigos del ADC distan
  mucho de ser iguales — un código múltiplo de 4 mide 2,4 LSB de media, el que
  está tres por encima 0,1 — así que el lazo se apoyaba en una escalera con
  peldaños de ~3 ns; y la descarga convierte cada microsegundo de la lectura en
  ~0,4 ns. Ahora cada conversión lleva marca de tiempo de TIM2, el contador que
  capturó el flanco; se ajusta una recta a la ráfaga frente a esos tiempos (se
  dejan fuera las llamadas que alargó una interrupción y las conversiones lejos
  de la recta) y se lee 200 µs después del flanco (`LTIC_TREF_US`, donde caía la
  mediana, así que una calibración `LC` sigue valiendo). En el modelo con los
  anchos de código medidos (`tools/lticsim`, que ejecuta el ajuste del propio
  firmware): error por lectura 1,3–1,7 → 0,14–0,30 LSB (aquí 0,85 ns por LSB),
  no linealidad cerca de cero 0,20 → 0,03 LSB rms, un despertar 60 µs tarde
  27 → 0,7 LSB; con una fuga veinte veces más lenta, de dos a tres veces mejor
  que la mediana, y ocho veces con una cinco veces más rápida. Las conversiones
  lejos de la recta se juzgan con medianas, así que varias perturbaciones no
  pueden esconderse unas tras otras. Una ráfaga en la que la recta no puede
  apoyarse — sin flanco reciente, TIM2 parado, menos de 8 conversiones o más de
  4 fuera de la recta, un resultado fuera de la escala del ADC — vuelve a la
  mediana; una que empezó más de 150 µs tarde, donde la recta se apartaría de la
  descarga, conserva la lectura anterior (tres segundos seguidos como máximo).
  `LRM 0|1` alterna entre ambas para un A/B (no se guarda; cada arranque empieza
  con la recta), `LB` muestra la última ráfaga.
- **CLI:** `KC` muestra `auto = KT/6`; la indicación de `KT` da 100 s como
  valor por defecto y vuelve a aparecer por encima de 200 s, y la de un `KC`
  largo por encima de 60 s (el build 60 había movido ambas a 400 s); la de un
  `KC` corto ya no dice que la fase es óptima a 20–30 s (en la simulación
  calibrada sigue mejorando por debajo de 16 s, unos pocos por ciento a cambio
  de mucho más movimiento); `MM` muestra `calm: ramped`.
- **Simulador del lazo, calibrado contra la placa.** Nueva planta
  `plant/20260929_algo11_night.csv`; `bench.py run --hw` la reproduce con el
  ruido rápido del oscilador restituido (`LOOPSIM_RWFM=0.1`) y la deriva
  medida del detector (`LOOPSIM_DNOISE=1.5`, `LOOPSIM_DTAU=45`), puntuando
  como se puntúa un registro. Reproduce las cuatro ejecuciones de esa semana
  con un margen del 20 %, en el mismo orden, y predijo el resultado del
  algoritmo 13 de arriba antes de que la placa lo midiera. `LOOPSIM_LD` fija
  la amortiguación del algoritmo 11, junto a los demás mandos `L*`.

### Verificación (build 61)

- hostcheck limpio en las 18 configuraciones; `tools/loopsim/run.sh` y
  `tools/algoswitch/run.sh` se ejecutan; la comprobación de tipos en el enlazado
  está limpia.
- `tools/lticsim/run.sh`: un flanco caducado y un TIM2 parado se rechazan; uno,
  dos y cuatro picos de 20 códigos, un juego 80/40/20 y una llamada alargada se
  dejan fuera; una ráfaga tardía queda marcada; las cifras de arriba con 1, 5,
  20 y 100 ms. La pila de FreqRelay (192 palabras) no se toca: los búferes de la
  ráfaga son estáticos, el marco de `ltic_read_fast()` ocupa 48 bytes como antes
  y los 56 del ajuste sólo existen tras la ráfaga (arm-none-eabi
  `-fstack-usage`). Con `LRM 0` la lectura publicada es la mediana y la puerta
  decide exactamente como antes. La interrupción de captura guarda ahora también
  el valor de TIM2 del flanco, que la lectura usa en lugar de leer CCR3 ella
  misma (eso borraría el indicador de captura).
- `bench.py run --hw`, tres semillas (desviación de la fase registrada /
  ADEV 1024 s / cambios de PWM por hora): algoritmo 11 2,49 / 4,2e-12 / 729;
  algoritmo 13 2,40 / 4,1e-12 / 1475; algoritmo 12 5,18 / 9,0e-12 / 141.
- Las cuatro plantas nocturnas anteriores con el mismo ruido (`bench.py run`,
  fase real, dos semillas): sin inestabilidad; algoritmo 13 1,65–1,69 ns,
  algoritmo 12 4,5–5,3 ns con `MR 7` y 4,2–5,2 con `MR 10`.

Build 60, `GPSDO v1.08.60rt`: los algoritmos 12 y 13, más tranquilos por
defecto, y el sintonizador dibuja la tensión de control que ordena el lazo. Por
el camino apareció un fallo del simulador del lazo que hacía parecer a ambos
algoritmos peores de lo que son — la inestabilidad del algoritmo 13 con
horizontes largos era del simulador, no del lazo.

### Cambiado (build 60)

- **Algoritmo 12: modo tranquilo, el nuevo por defecto (`MM 1`; `MM 0` es la
  ruta original, sin cambios).** Con la fase ya dentro de `LAT`: los niveles
  por debajo del que está justo bajo `MR` (bajo 128 s con `MR 7`) necesitan el
  triple de su límite, así que siguen atendiendo un error grande en el acto
  pero ya no pulsan con la deriva del detector; de ese nivel hacia arriba el
  término de frecuencia se aplica entero en vez de a la mitad; la salida
  avanza hacia una corrección a no más de 1 LSB por segundo (un cambio de más
  de 32 LSB — adquisición, FLL, rearme — sigue siendo inmediato); y el cruce
  por cero retira exactamente el slew aplicado, por la ruta fina, donde antes
  lo redondeaba y perdía la fracción. Reproducido sobre cuatro plantas
  nocturnas, dos semillas: ADEV a 10 s 1,6e-11 → 8,5e-12 con detector blanco y
  3,7e-11 → 1,8e-11 con la deriva del detector medida en el banco; mayor
  movimiento individual 9–18 LSB → 1 LSB; error de fase dentro de un 10 %;
  adquisición sin cambios. El algoritmo 11 sigue más tranquilo a 10–100 s —
  los pulsos son la forma en que este algoritmo mueve la fase. `MM` se guarda
  con `ES ALGO12`, en un byte de relleno del bloque de ajustes (tamaño sin
  cambios; un registro anterior lo lee como no fijado = tranquilo).
- **Algoritmo 13: `KT` 200 s (antes 100) y `KC` 0 = auto = `KT` (antes
  `KT/3`).** Con `KC` 33 el controlador mete en el oscilador la deriva lenta
  del propio detector — 2,6 ns con τ ≈ 45 s, medida en el banco. Reproducido
  con esa deriva: ADEV a 10 s 2,9e-11 → 6,3e-12 y a 100 s 3,5e-11 → 1,4e-11,
  a la par del algoritmo 11 (6,3e-12, 1,4e-11) y mejor desde 300 s (1,3e-11
  frente a 1,7e-11); sd de fase real 4,2 ns frente a 5,9 del algoritmo 11; el
  DAC se mueve cinco veces menos. Con detector blanco supera al algoritmo 11
  en todo τ de 10 a 1000 s. El costo es la adquisición: unos 8½ minutos tras
  un rearme en vez de 3½. `KT 100` y `KC 33` restauran el ajuste anterior; una
  placa con `KT`/`KC` guardados conserva lo guardado. El aviso de `KT` pasa de
  200 a 400 s y el de `KC` de 60 a 400 s.
- **Sintonizador: los paneles de tensión de control dibujan `Vcmd` = código
  PWM / 65536 × `DV`, la tensión ordenada, en lugar de la lectura del ADC
  `Vctl`.** La lectura lleva cerca de 1 mV de ruido, unos veinte LSB, mientras
  que un lazo asentado mueve el código en uno o dos, así que el panel mostraba
  el ADC y no el lazo. `DV` se lee al conectar; `Vctl` sigue en los campos en
  vivo y en el log.
- **Simulador del lazo.** `LOOPSIM_MM` elige el modo del algoritmo 12;
  `LOOPSIM_RWFM` añade a la planta un paseo aleatorio de frecuencia, para un
  oscilador más ruidoso que el de origen; el volcado gana una columna `det`,
  la fase tal como la ve el detector; y `tools/loopsim/bench.py` puntúa
  configuraciones sobre todas las plantas nocturnas y varias semillas de
  ruido (sd de fase, actividad del DAC, mayor movimiento, ADEV 10–1000 s).

### Corregido (build 60)

- **Simulador del lazo: `gpsdo_dac_last16f()` estaba definido como `float` en
  `tools/loopsim/loopsim.cpp` y `tools/algoswitch/switchsim.cpp`, frente al
  `double` que declara el firmware.** Nada avisó — ninguno de los dos incluye
  la cabecera — y el `fine_base()` del firmware leía el registro de retorno
  como double: un valor cercano a la verdad, así que creíble, pero errado
  hasta en un LSB en cada corrección de los algoritmos 12 y 13. El estado de
  frecuencia del algoritmo 13 arrastraba un error de varios LSB y sus
  horizontes largos parecían inestables (`KT 1000` en la planta de una noche:
  sd de fase 777 ns) sin serlo (9 ns). Una placa nunca tuvo este fallo; allí
  la definición es `double`. Los barridos anteriores de `KT`/`KC` que dieron
  por inestable un `KC` largo corrieron sobre él. Hallado con
  `g++ -flto -Wlto-type-mismatch`, que ahora muestra limpios el firmware (tres
  configuraciones de placa) y los tres simuladores.

### Verificación (build 60)

- `MM 0` con `KT 100` / `KC 33` reproduce el build 59 bit a bit en el
  simulador (volcados y resúmenes idénticos, algoritmos 12 y 13, dos plantas).
- hostcheck limpio en las 18 configuraciones; `tools/loopsim/run.sh`,
  `tools/algoswitch/run.sh` y `tools/spansim/run.sh` se ejecutan.
- Adquisición desde el raíl, con la fase a 1300 ns y con la frecuencia a 50 o
  200 LSB: el algoritmo 12 se asienta como antes (a 200 LSB, antes: 1091 s
  frente a 3042).

Build 59, `GPSDO v1.08.59rt`: sin cambio funcional. Los comentarios del sketch
se revisaron contra el código y se actualizaron, y se eliminó código muerto;
cada unidad de traducción se preprocesa al mismo flujo de tokens que en el
build 58, así que el programa compilado es el mismo.

### Cambiado (build 59)

- **Comentarios fuente actualizados, código sin tocar (build 59).** Cada
  comentario largo y cada uno que nombraba una fecha, un build o una persona —
  unas 10 000 de las 12 000 líneas de comentarios del sketch — se revisó contra
  el código; cambiaron 31 archivos. La historia — fechas, números de build,
  quién midió qué, "antes" — se quitó o se trasladó aquí (véase *Historia
  trasladada de los comentarios del código* más abajo); toda cifra medida que
  justifica una constante permaneció, expresada como un hecho sobre el
  hardware. Se corrigieron afirmaciones que el código contradecía, entre ellas:
  los ajustes y el estado aprendido viven en el anillo de flash, no en la
  EEPROM (cabecera del sketch, notas de LRN y LTIC); la cabecera de
  `gpsdo_algorithms.cpp` enumera los algoritmos 0-13 en lugar de "diez
  algoritmos (0-9)"; las notas de coeficientes de los algoritmos 3-8 dan los
  valores por defecto que realmente tiene `g_pid[]` (varias citaban ajustes más
  antiguos, y el algoritmo 7 un conjunto "optimizado por AG" que ya no tiene);
  el campo de datos de un slot de flash es [6..509], 504 bytes (`FR_PAYLOAD`),
  no [4..509]; las estadísticas de CS corren con cuatro constantes de tiempo,
  no tres; `LC` no tiene el paso "reducir el desplazamiento a la mitad y
  reintentar" y dirige su barrido a 6 ns/s, no 4 o 1,5; el informe se escribe
  en fragmentos presupuestados, no en un único `Serial.write()`.
- **Código muerto eliminado (build 59).** Macros de configuración que ningún
  código lee y que parecían ajustes: `LTIC_NS_PER_VOLT` (un "respaldo" que nada
  usaba — `LC` es la única fuente de ns/V), `LTIC_CAL_PWM_OFFSET` (`LC` deriva
  su empuje de la ganancia calibrada), `LTIC_DISCHARGE_MS`,
  `LTIC_DET_PERIOD_NS` y `AUTHOR_NAME`. `PIN_TFT_*` y `PIN_BT_*` solo
  documentaban un cableado que se fija en otro sitio (`User_Setup.h` de
  TFT_eSPI, el `Serial2` del núcleo); ahora son un comentario que lo dice.
  También desaparecen: macros de pantalla sin uso (`TFT_COL_LABEL`,
  `TFT_COL_LVAL`, `TFT_COL_RVAL`, `HPAL_NOTICE`), identificadores de registro
  de flash duplicados (`FR_REC_LIVE`, `FR_REC_SETTINGS`, `FR_MAGIC0`) y
  comentarios que describían código que ya no existe.
- **Cómo se comprobó el "sin cambios" (build 59).** Cada unidad se preprocesó
  en las 18 configuraciones de hostcheck y 21 más (sensores, OLED, LCD, TM1637,
  ILI9341, u-blox simulado, el generador de 2 kHz, NMEA detallado, …) — juntas
  alcanzan cada línea de código del sketch salvo una lectura de registro CMSIS
  — y su flujo de tokens se comparó con el del build 58: idéntico en los 918
  builds unitarios. hostcheck queda limpio en las 18 filas, y las funciones que
  las herramientas de prueba extraen del fuente se siguen extrayendo.

### Historia trasladada de los comentarios del código (build 59)
Estos hechos solo constaban en los comentarios del código fuente, hasta que el
build 59 los eliminó del código.

**Algoritmo 12**
- El valor por defecto de `arm_holdoff` cambió de 15 a 60 muestras.
- El estimador de ruido blanco solía estar condicionado por
  `g_mlacc_gain <= 0.0f` junto con la construcción de la tabla de umbrales;
  ahora se ejecuta siempre.
- El término de frecuencia del algoritmo 12 se eliminó después de que unas
  mediciones de ruido tempranas y erróneas parecieran ir en su contra, y se
  restauró una vez corregido el propio estimador de sigma.

**Algoritmo 13**
- El 28.08, al cambiar del algoritmo 10 al algoritmo 11 la referencia de fase
  quedó leyendo +1272 ns (2719 LSB).
- Una ejecución del 29.08 mostró el estimador R subiendo hasta unos 33 (frente
  a un suelo blanco de 6,4) durante un enganche de fase que introdujo unos 110
  ns de movimiento ordenado en cada ventana de 16 s; el filtro desconfió del
  detector durante unas dos horas después, mientras la sd de fase mejoraba de
  11,19 ns a los diez minutos a 3,36 ns en la última hora.
- El techo de Q era originalmente un multiplicador plano de 8× sobre el valor
  semilla; funcionaba solo por suerte, ya que la razón R/semilla difiere de una
  placa a otra (2,5× en una, 6,8× en otra), antes de sustituirse por el límite
  `R/KT³` basado en el horizonte.
- Antes de que existiera `s_kf_locked`, nada podía decir si el algoritmo 13
  estaba enganchado salvo recurriendo a un promedio de frecuencia de diez mil
  segundos.
- El retardo del estimador R cambió de diferenciar el detector a 1 s a hacerlo
  a 16 s (`KF_R_LAG`), para abordar la deriva del cero del detector vista en un
  desajuste banco-simulador; la confirmación en hardware seguía pendiente
  cuando se escribió esto.
- Una versión anterior del comentario de `KC`/`KT` sostenía que separar los
  horizontes del controlador y del estimador requeriría `Sg` medido desde el
  oscilador — una referencia que esta placa no tiene; ese razonamiento era
  erróneo, y la separación no lo necesitaba.

**CLI**
- Un build anterior componía las líneas de telemetría a partir de fragmentos de
  `cli_puts()`/`cli_putfloat()`, que salían corruptos por el cable; ahora las
  líneas se componen antes de enviarse.
- Guardar mediante `ES FLAGS` solía ser la forma recomendada de persistir estos
  ajustes, pero solo guardaba el interruptor on/off, así que un reinicio no
  sobrevivía de forma fiable a un ciclo de alimentación.

**GPS**
- Faltaban 19200 baudios en la lista de candidatos de autobaudios, así que una
  placa configurada a esa velocidad nunca se detectaba. El orden de los
  candidatos también importaba antes — con la coincidencia de un solo byte `$`,
  una placa a 38400 se detectaba erróneamente como 57600 en las 24 pruebas
  simuladas — hasta que la detección pasó a validar el checksum completo, tras
  lo cual el orden dejó de importar.
- Un cuelgue de configuración UBX de "3 intentos, todos fallan" se rastreó
  hasta que siempre se cambiaba a 38400 baudios antes de enviar comandos UBX,
  mientras que un módulo GY-NEO6MV2 NEO-6M arranca por defecto a 9600 baudios;
  el comando llegaba a una velocidad que el módulo no escuchaba y no recibía
  ACK.
- El emparejamiento de telemetría por `ppscount` se añadió como corrección de
  la auditoría de v0.95; antes, `qErr` podía aplicarse al pulso equivocado,
  desplazado un número aleatorio de pulsos.
- Una trama de configuración ZED-F9T anterior estaba corrupta: un valor
  duplicado de `fixedAltVar` se codificó por error como dos bytes "reservados"
  adicionales (payload de 38 bytes en vez de 36), así que el checksum no
  coincidía y el módulo la descartaba en silencio, agotando el tiempo de los
  tres intentos de configuración; los campos que faltaban eran
  `cnoThreshNumSVs` y `cnoThresh`.
- El código inicial de inicialización del GPS asumía a ciegas la velocidad del
  módulo al arrancar, y cambiar de velocidad con `PUBX,41` no producía ACK
  hasta corregirlo con un vaciado completo de TX, una espera de 150 ms y un
  vaciado de RX; `taskYIELD()` antes de arrancar el planificador resultó
  inseguro en este puerto. Los dos retardos de arranque de 3000 ms de `setup()`
  se redujeron a uno de 500 ms, y la detección de autobaudios pasó de sondear
  activamente cada candidato a escuchar primero de forma pasiva, con un
  respaldo activo de 350 ms.
- Un diseño de holdover anterior reiniciaba la línea base en cada PPS, lo que
  en una simulación con un 2% de pulsos perdidos a lo largo de una hora perdía
  77 s; el umbral de doble acreditación se probó a 500 ms antes de fijarlo en
  750 ms.
- Una captura del 02.09 encontró que el emparejamiento SAW solo tenía éxito el
  23% de las veces (8439 de 36757, frente a 36755 tramas en 10 h) — lo que
  significa que el algoritmo 13 había estado gobernando sobre el diente de
  sierra sin corregir durante unas tres cuartas partes de cada ejecución, pese
  a que la pantalla mostraba la fase corregida.
- Una captura de dos días (01–02.09) midió el efecto de fijar la lectura de
  fase en el punto de muestreo de la ruta de la pantalla en vez de la lectura
  propia y más tardía del lazo: el suelo de ruido de la primera diferencia bajó
  de 13,25 ns (con un desplazamiento de un pulso) a 2,55 ns.

**Ajustes y flash**
- La biblioteca EEPROM se eliminó del proyecto en el build v0.96.
- La opción de persistencia `GPSDO_EEPROM` se eliminó en v1.00, en favor del
  anillo de flash.
- `gpsdo_settings_store.h` sustituyó a las funciones de EEPROM emulada de
  STM32duino que antes vivían en `gpsdo_state.cpp`; una escritura de estado
  completo en la EEPROM era lo que un `ES TZ` deliberado arriesgaba a machacar.
- `SETTINGS_VER` ha seguido el crecimiento del formato de ajustes: v2 añadió
  los campos LTIC-Lars, v3 las ventanas de amortiguación FA, v4 el indicador
  LT, v5 el bloque del algoritmo 12, y v6 las escalas de salida DV/AV.
- El versionado del formato de ajustes pasó por un simple incremento de versión
  y luego por un `else-if` propio por cada `SETTINGS_VER` con un `offsetof`
  escrito a mano, antes de asentarse en el suelo `SETTINGS_V6_BYTES` (build 49)
  que permite a un campo nuevo saltarse el incremento de versión.
- El anillo de flash de ajustes/estado está siempre activo desde v0.96, sin
  interruptor en tiempo de ejecución ni ruta de respaldo a EEPROM emulada.

**Pantallas**
- El DAC externo AD5680 y la pantalla TM1637 solían ser mutuamente excluyentes
  en tiempo de compilación por un choque de pines; ahora un `#undef` automático
  resuelve el conflicto, de modo que ambos pueden compilarse juntos.
- La tarea de pantalla solía leer Vphase y descargar PA1 (drenaje abierto)
  desde su bucle de sensores de 2 s — demasiado tarde para un pico de menos de
  un milisegundo, y corrompía la carga.
- La banda de onda de la pantalla de bienvenida solía dibujarse directamente en
  el panel en cada redibujado; más tarde se elevó a su posición actual al
  eliminarse la barra de cabecera que había encima.
- La lista de comprobación de hardware al arrancar solía forzar `show=true`
  incondicionalmente para el OLED y la fila de sensores, así que aparecían en
  la lista incluso en builds donde no estaban compilados.
- La pantalla solía mostrar códigos de estado cortos (`SVIN`, `CAL`) en lugar
  de los nombres de procedimiento completos que usa ahora.
- Una versión anterior no aplicaba relleno de ceros al campo PWM de la
  pantalla, razonando que el formato de ancho fijo lo hacía innecesario; en la
  práctica el último dígito conservaba fragmentos visibles del valor anterior
  en el panel.
- Los patrones de codificación de la pantalla de estado TM1637 coinciden con el
  diseño de firmware original (previo a RTOS) de André Balsa.

**Calibración (CT/LC)**
- En un detector de fase HC74 ancho, un umbral fijo de 5 ns solía dejar el
  factor de amortiguación atascado en su suelo mientras la deriva seguía
  oscilando.
- La cabecera solía citar una cifra típica de ~5 µHz/LSB de la hoja de datos
  del NDK ENE3311B; la medición en este diseño encontró un desvío de unas 70×,
  y la cabecera ahora indica cifras medidas en su lugar.

**Otros**
- Una lista de pines anterior nombraba erróneamente PA4, PA6, PA9 y PA10 como
  también libres para el DAC externo; esos cuatro eran incorrectos y la lista
  se eliminó.
- El riesgo de desbordamiento int8 de `g_time_offset` se señaló en una
  auditoría de v0.95, mucho antes de corregirse ampliando el campo a
  `g_time_offset_min` (int16, minutos).

Build 58, `GPSDO v1.08.58rt`: los primeros días del build 57 en el prototipo
V3 de Dan Wiering, con las dos posiciones del span calibradas por primera vez
sobre una misma referencia. Ningún lazo cambia; lo que cambia es de qué
números están dispuestos a fiarse el módulo de span y `CT`.

### Corregido (build 58)
- **Un par del span se mide solo con códigos que son nulos (build 58).** El
  build 57 tomaba el código que el lazo de la posición antigua tenía en el
  momento del cambio como el nulo de esa posición siempre que el lazo dijera
  estar enganchado, y el banco de Dan destapó tres maneras en que eso no
  basta. En **holdover** el lazo no gobierna, y un lazo que no corre tampoco
  actualiza su indicador de enganche, de modo que el indicador sigue diciendo
  lo que decía antes. Un **código puesto a mano** (`SP`, `up`/`dp`) queda bajo
  un indicador de enganche que todavía no se ha enterado. Esas dos salieron de
  lo que se hacía en el banco — lecturas de DMM en holdover, sobre códigos
  puestos con `SP` — y tarde o temprano habrían guardado un par falso. La
  tercera guardó dos: en un banco cableado a mano el desplazador puede entrar
  en el camino del EFC o salir de él antes de que PB14 lo siga, el lazo
  engancha entonces sobre la planta de una posición con el nombre de la otra,
  y su código es **el nulo de la otra posición** — `FULL 54295 = REDUCED 54156`,
  tomado con el desplazador ya fuera y PB14 todavía en REDUCED, y
  `FULL 38660 = REDUCED 39051`, con el desplazador de vuelta y PB14 todavía en
  FULL. El cambio siguiente calcula a través de ese par hasta donde este diga:
  1,4e-7 fuera, con el segundo.

  Ahora no se toma ancla en holdover, manual o automático, ni se completa
  en él; tampoco después de `SP`, `up1`/`up10` o `dp1`/`dp10` hasta que el lazo
  se haya visto sin enganche; y cada posición guarda su **nulo** — el código en
  que `CT` encontró los 10 MHz, renovado por cada par medido desde entonces y
  mostrado por `SPAN` — y un código se toma como nulo de una posición solo si
  está a no más de 5e-8 (0,5 Hz) de él y no más cerca del nulo de la otra; las
  dos distancias en hercios, cada una a través de la K de su posición. A no
  más de 5e-9 de su propio nulo un código se acepta esté cerca de lo que esté: una
  placa cuyos dos nulos caen casi en el mismo código lo rechazaría todo, y un
  par tomado sobre un código así se equivoca como mucho en eso. Se prueban las
  dos mitades del par, y la mitad de la posición antigua otra vez cuando el
  nulo de la nueva ya se conoce — que es lo que atrapa un par como el primero,
  donde FULL no tuvo nulo propio hasta el `CT` que lo completó; y cuando la
  posición antigua aún no tiene nulo, su ancla hace de nulo al probar el
  enganche nuevo. Cada rechazo se dice en la consola, y un rechazo de la
  prueba del nulo da sus distancias.

  **Simulado.** `tools/spansim` gana un operador (`mh`/`md`, `sp:N`,
  `clr:0|1`) y un PB14 que puede sujetarse haga lo que haga el puente, y cinco
  casos — el cuarto en una placa cuya calibración FULL es anterior a este
  build y no tiene nulo, los demás en una cuyas dos posiciones tienen su propio
  `CT`. Tras cada uno, un cambio limpio muestra cuánto vale el par guardado:

  | | build 57 | build 58 |
  |---|---|---|
  | holdover, `SP 52000`, cambio, `MD` — el cambio siguiente aterriza en | 3,3e-8 | 3,6e-12 |
  | `SP 52000` con el lazo corriendo, cambio inmediato | 3,3e-8 | 1,3e-12 |
  | desplazador dentro, PB14 sujeto en alto, luego suelto | 1,2e-7 | 8,6e-12 |
  | PB14 sujeto en bajo con el desplazador aún fuera | 3,0e-8 | 1,3e-12 |
  | desplazador fuera, PB14 sujeto en bajo, `SPAN CLR FULL`, `CT` | par falso guardado | ninguno |

  En el último caso el cambio siguiente aterriza 3,0e-8 fuera en los dos
  builds — el par falso casualmente apenas movía el código, y sin par el código
  se conserva —, así que lo que los distingue es el par falso que queda en la
  flash.

  Los nulos vienen de `CT` y solo de `CT`; un par medido renueva un nulo contra
  el que acaba de pasar la prueba y nunca crea uno. Un registro escrito antes
  de este build no tiene ninguno, y hasta el siguiente `CT` en una posición su
  código enganchado se toma como siempre — así que en una placa calibrada con
  el build 57 un `CT` en cada posición activa la prueba. `SPAN CLR` olvida el
  nulo de la posición junto con su K. El precio de la prueba del nulo más
  cercano: un oscilador que desde la última renovación de su nulo se ha movido,
  en hercios, más de la mitad del camino hacia el nulo de la otra posición —
  unos 3e-8 en la placa de Dan, cuyos dos nulos distan 15 000 códigos — se toma
  por la planta equivocada, lo que cuesta un par no medido en ese cambio, nunca
  uno erróneo. Se guarda en 4 bytes añadidos al final del bloque de ajustes
  (396 → 400 bytes, sin cambio de versión, comprobado con `offsetof` en
  arm-none-eabi); el build 57 lee el registro y los descarta.
- **Un `CT` que falla devuelve al lazo su código (build 58).** Cada salida por
  error reescribía el código guardado en el estado de control — que el barrido
  mantiene en su punto actual para las pantallas —, así que un `CT` fallido
  dejaba el oscilador en el último código del barrido en vez de donde lo tenía
  el lazo. Importa sobre todo en el `CT` automático de una posición del span
  que no tiene el suyo, reintentado hasta cuatro veces con el lazo corriendo,
  y en un cambio del puente advertido durante un `CT`, que entonces se
  calculaba — y podía anclarse — desde el punto del barrido. Ahora se restaura
  el código que `CT` encontró en el pin al empezar, los promedios de
  frecuencia, que describen el barrido, se vacían y la estadística de
  correcciones se reinicia, como tras un `CT` que sale bien.
- **`LRN` lee su argumento entero (build 58).** Usaba `atoi()`, que lee las
  cifras que puede y descarta el resto: `LRN 1e3` **activaba** el aprendizaje
  (leía 1), `LRN ON` lo **desactivaba** (sin cifras, 0), `LRN 2500.7` ponía
  2500. `0` y `1` son ahora exactamente las dos palabras que conmutan el
  autoaprendizaje, y cualquier otra cosa tiene que leerse entera como número:
  el rango del detector en ns, 2…1e9, con decimales y exponente. Otras
  palabras se rechazan, con las formas que se aceptan. `LRN R` guarda el
  reinicio en el acto, en los datos vivos, en vez de sugerir `ES FLAGS`, que
  solo guarda el interruptor — el reinicio duraba hasta el siguiente apagado,
  salvo que los datos vivos se guardaran antes. El campo `LRN` del
  sintonizador rechaza un rango por debajo de 2 y envía decimales normales:
  para un millón escribía `1e+06`, que v1.06 y v1.07 leían como 1,
  aprendizaje activado.

### Cambiado (build 58)
- **La segunda pasada de `CT` lee promedios de 100 segundos, sobre los mismos
  0,8 Hz en cualquier posición del span (build 58).** `avg10` es la cuenta de
  diez segundos dividida entre diez: pasos de 0,1 Hz y, como diferencia de dos
  capturas, un error de hasta un paso (σ ≈ 0,04 Hz) — cerca del 7 % de K sobre
  los 0,8 Hz de la segunda pasada. La K salía a saltos: REDUCED en la placa de
  Dan leía 0,8 o 0,9 Hz a lo largo de su barrido (40873, 36331 y 37113 LSB/Hz)
  y nada entre medias. Cada punto de la segunda pasada es ahora una media de
  100 s tomada entera tras el asentamiento — los promedios se vacían cuando la
  salida se ha asentado y se leen cuando hay 100 segundos nuevos — con pasos de
  0,01 Hz. Un Monte Carlo del contador con 0–20 ns de jitter en el 1PPS da una
  dispersión de K en la segunda pasada del 7–9 % antes y por debajo del 1 %
  ahora.

  Y la separación ya no se mantiene en al menos los 20 480 LSB de la primera
  pasada, lo que en la posición FULL de la placa de Dan daba 1,8 Hz sobre 1,3 V
  de EFC frente a 0,8 Hz sobre 0,5 V en REDUCED: dos tramos distintos de una
  curva del oscilador que no tiene por qué ser recta (1,41 Hz/V medidos sobre
  uno, 1,74 sobre el otro, con la resolución de `CT` incluida). Una excursión
  constante en hercios es un tramo constante de la curva alrededor del nulo,
  así que las dos posiciones se miden ahora sobre el mismo. La segunda pasada
  solo corre con plantas suaves (K por debajo de 0,12 mHz/LSB); allí dura unos
  ocho minutos en vez de tres, y la cuenta atrás los incluye.

### Documentación (build 58)
- **Las K de las dos posiciones difieren 3,3–3,6 veces, no de cuatro a
  cinco.** Medido sobre una misma referencia en la placa de Dan: 11378 LSB/Hz
  en el span completo, 37113 y 40873 en el reducido. El divisor es 4,03:1
  (DMM); el camino completo entrega el 94,7 % de la tensión del DAC a la
  entrada EFC del oscilador (unos 785 kΩ frente a los 44 kΩ del camino), lo
  que deja 3,8 veces; el resto es la curva de sintonía y la resolución de
  `CT`. Corregido en los manuales, los README, la ayuda del sintonizador y los
  comentarios del código, con una nota en la entrada de v1.07 más abajo.
- Manuales: las reglas del par, el nulo en `SPAN`, la duración de `CT`, las
  formas de `LRN`, qué guarda los datos vivos en el acto; el rango de K
  aceptado es 0,01–2 mHz/LSB (aún decía 0,02); las dos peculiaridades de `LRN`
  listadas para v1.07 desaparecen con las correcciones. README: la sección de
  `CT` (la segunda pasada, el rango 0,01–2 mHz/LSB — decía 0,1 — y el guardado
  automático del grupo PID, donde aún mandaba ejecutar `ES`), las filas de
  `LRN` y `LPOL` (`LPOL 0` es «sin fijar», no «auto»). La línea de estado de
  ejemplo del README del sintonizador nombra v1.08.58rt.
- Comentarios: `span_begin()` corre antes de escribir el código del que arranca
  el lazo, no antes de la primera escritura del DAC — el código recuperado está
  en el DAC los pocos milisegundos que duran las lecturas; la rama de telemetría
  que llamaba al algoritmo 10 «no un lazo LRN» (corre con el feed-forward de
  LRN, aprendido en LOCK y aplicado en todos los estados); el nick de Dave se
  escribe Solder_Junkie en todas partes.
- `TOOL_VERSION` del sintonizador es 1.08.

**Actualizar desde v1.07:** no hay que hacer nada — los ajustes se conservan.
Para activar la prueba de nulos en una placa calibrada antes del build 58,
ejecute `CT` una vez en cada posición del span.

---

## [v1.07] — publicado 2026-09-24 (build 57)

Publicado como build 57, la primera versión que lleva su build en el nombre:
`GPSDO v1.07.57rt`. Como antes, las entradas llegaron aquí cuando estaban
medidas, no cuando estaban escritas.

### Añadido
- **`SPAN` — dos calibraciones `CT`, una por cada span del EFC, elegidas por
  el puente de span en PB14 (build 55).** Una placa con el desplazador de nivel
  del EFC gobierna el oscilador con el span de control completo o con uno
  reducido, y son dos plantas distintas: en el prototipo V3 de Dan Wiering `CT`
  midió 8209 LSB/Hz con el span completo y 40873–46711 con el reducido, entre
  5,0 y 5,7 veces más — aunque la cifra del span completo es anterior al cambio
  de una referencia de 5 V por una de 4,096 V, y con una misma referencia las
  dos posiciones difieren en el divisor, 4,1–4,7 veces *(así se creía al
  publicar; medido después sobre una misma referencia: 3,3–3,6 veces, véase
  v1.08)*. De ese número sale cada coeficiente del lazo, así que
  hasta ahora una placa cuyo puente cambiaba de posición seguía con la
  calibración de la otra hasta que alguien repetía `CT`. El segundo polo del
  puente va ahora a **PB14** (puesto = a masa = REDUCED; quitado, o sin cablear
  = FULL, de modo que una placa sin ese cable conserva su única calibración
  como antes) y el firmware guarda una K por posición. Cuando el puente se
  mueve — con antirrebote, medio segundo:

  - cada coeficiente se vuelve a derivar de la K de esa posición — el mismo
    conjunto que deriva `CT`, ahora en una sola función, `algo_coeffs_from_k()`,
    que llaman ambos — y el estado aprendido en LSB (feed-forward de LRN,
    tempco del algoritmo 9) se reescala con la razón entre las dos;
  - **el código de control se reasigna para que el pin EFC conserve su
    tensión**, y la frecuencia antes del cambio es la frecuencia después:
    `c_B = p_B + (K_A/K_B)·(c_A − p_A)`, donde `(p_A, p_B)` es un par de
    códigos que se sabe que dan la misma tensión en ambas posiciones. Los
    offsets de las dos rutas los fijan la referencia, el divisor y el trimmer,
    y ninguno es visible para el firmware, así que el par se mide en lugar de
    modelarse — el código de la posición vieja en un cambio hecho con el lazo
    enganchado, emparejado con el de la nueva en cuanto su propio lazo se
    gana el enganche, o el nulo que encuentra `CT` — y se reancla en cada
    cambio, para que un error de K pivote sobre el punto donde el lazo está de
    verdad;
  - el lazo se reinicia, como en un cambio de algoritmo.

  Una posición sin calibración propia funciona con los coeficientes de la otra,
  como siempre hizo una placa de una sola calibración, mientras `CT` arranca por
  sí mismo — con fix de GPS, nunca en holdover, y hasta tres veces más, 10, 20 y
  40 minutos después de un fallo; después se detiene y lo dice. Un puente
  movido con la placa apagada se atiende al arrancar, antes de que arranque el
  lazo. El primer arranque de este build asigna la calibración
  existente a la posición que lee el pin; si luego `CT` en la otra posición mide
  la misma planta (dentro de 1,5×), la más antigua se da por medida en el sitio
  equivocado — el caso típico es una placa calibrada en REDUCED antes de
  cablear PB14 — y se olvida. `SPAN` muestra el estado, `SPAN CLR FULL|REDUCED`
  olvida una posición y el informe `DAC` lo imprime bajo la línea de la planta.
  Las ganancias manuales en LSB (`LG`, `MG`, `LTK`) son del operador y no se
  reescalan; un cambio de posición avisa de cada una que esté fijada.

  **Simulado antes de publicarse.** `tools/spansim` (nuevo) compila sin
  modificar este módulo, el almacén de ajustes, los algoritmos y la unidad de
  salud, y los gobierna con un modelo de la placa V3 — divisor 4,083:1,
  1,5967 Hz/V, envejecimiento 1,7e-10/día — bajo el algoritmo 11 con LTC 60,
  cada ciclo de alimentación como un proceso aparte que comparte una imagen de
  flash. Cada escenario se repite en un build sin detección de span, que es el
  firmware tal como era:

  | | con detección de span | una calibración |
  |---|---|---|
  | cambio entre dos posiciones calibradas: aterriza en | 3e-12 … 1,8e-11 | 3e-8 … 1,2e-7 |
  | excursión de fase / reenganche | 13–49 ns / 399 s | 3,5–11,5 µs / 665–877 s |
  | puente movido con la placa apagada: arranca en | 8,1e-12 | 1,2e-7 |
  | arranque en frío, 3e-8 de retrace, luego REDUCED: aterriza en | 5,6e-10 | 3,3e-8 |

  La cifra del arranque en frío es el error propio de la reasignación: los dos
  `CT` se equivocaron un 2 % y un 10 % en sentidos opuestos, y el lazo estaba a
  417 códigos del par.

  Se guarda en 12 bytes añadidos al final del bloque de ajustes (380 → 392
  bytes, cada campo anterior en su offset de siempre, comprobado con
  `offsetof` bajo arm-none-eabi). Un registro más antiguo devuelve los campos
  nuevos a 0, que significa «nunca registrado»; el build 54 leyendo un registro
  del build 55 toma los primeros 380 bytes, así que volver atrás también es
  seguro.
- **`VS` — qué está midiendo el divisor de PA0 (build 49).** `VS VCC` o
  `VS VREF`, se guarda solo junto al grupo de la ruta de salida. Desde la placa
  V3 un puente en la parte alta de ese divisor de 4k7 + 4k7 selecciona la
  **referencia de tensión** en lugar del raíl de 5 V: mismo pin, mismo divisor,
  mismo escalado, objeto distinto. El firmware no ve un puente, así que se le
  dice — el mismo arreglo que con `DV`, `AV` y la ruta del DAC, y por la misma
  razón: la única huella que deja un puente es una tensión que no está donde el
  firmware la esperaba, y eso solo sirve si al firmware se le dijo qué esperar.

  Decírselo compra la comprobación. En `VREF` el informe `DAC` imprime la
  lectura junto a lo que afirma `DV` y protesta pasado el 5 %, lo que caza una
  referencia ausente, caída o sencillamente distinta de la que se montó. Esto
  último no es un fallo sutil: una pieza de 5,000 V donde `DV` dice 4,096 deja
  toda cifra de frecuencia que imprime la placa una quinta parte corta, en
  silencio. La etiqueta del TFT sigue también al puente — llamar «Vcc» a una
  referencia de 4,1 V se leería como una alimentación medio hundida.

  Por qué un puente y no un pin propio: **no hay ningún canal de ADC libre**.
  El convertidor alcanza PA0–PA7, PB0 y PB1 en este encapsulado, y con SPI1
  llevando la pantalla los diez están ocupados. Liberar uno obligaría a mover el
  reloj del AD5680 fuera de PB0: un pin comprado al precio de romper las placas
  ya construidas.
- **`BL` — atenuación de la retroiluminación del TFT (build 48).** 30..100 %,
  se guarda solo junto con las banderas de pantalla. Gobierna un MOSFET de
  canal P en **PB5** (TIM3 CH2, 20 kHz) entre el raíl de 3,3 V y el ánodo de
  los LED del panel: puerta a través de ~47 Ω, 100 kΩ a masa para que el estado
  esté definido mientras el pin está en alta impedancia tras el reset, y
  10-47 µF de capacidad local en el drenador.

  La etapa **invierte** — puerta baja es brillo máximo — así que el firmware
  escribe el complemento, lo que convierte `BL 100` en una comparación igual a
  cero: el pin queda estáticamente bajo y la etapa no conmuta en absoluto. Ese
  es justamente el objetivo. El raíl de 3,3 V alimenta VDDA y con él la
  referencia del ADC, la lectura de fase y el monitor de Vctl, de modo que el
  brillo máximo es el ajuste *más silencioso*, no el más ruidoso; atenuar
  cambia un poco de ruido en el raíl por carga y por calor en una caja acoplada
  térmicamente al OCXO.

  El suelo del 30 % existe por una razón que no es eléctrica: por debajo de un
  tercio aproximadamente el panel deja de ser legible en vez de atenuarse de
  forma útil, así que un `3` tecleado por error dejaría al operador sin poder
  distinguir una pantalla tenue de una placa muerta. Se compila con cualquier
  TFT y **cede PB5 al generador de prueba de 2 kHz** cuando este se ha
  habilitado explícitamente: un ajuste por defecto no debe quitarle un pin a
  una decisión deliberada. `TIM3` estaba libre: varios comentarios afirmaban
  que allí vivía la captura de 1 PPS, pero esa es TIM2 canal 3 en PB10.

  Se persiste en el **último byte de relleno del bloque de ajustes**, offset
  319, junto a `dac_path` en 318 — `sizeof(SettingsBlock_t)` es 376 antes y
  después y cada campo posterior conserva su offset, verificado con `offsetof`
  bajo arm-none-eabi y no a ojo. Sin subir `SETTINGS_VER`, porque la recarga
  exige coincidencia exacta de versión *y* tamaño, y subirla tiraría el PID, el
  LC y la zona horaria de todo el mundo por un byte. Cero significa «sin
  fijar», así que un registro escrito antes de que el campo existiera pide el
  valor por defecto y no una pantalla apagada.
- `DV` — voltios a código completo para el «ordenado» del informe `DAC`
  (2,50..5,50 V, por defecto 3,30 = el modelo PWM). En un DAC externo de 5 V
  el viejo modelo fijo de 3,3 V rebajaba el ordenado 1,5× y el informe
  marcaba MISMATCH en cada lectura. Se guarda solo.
- `AV` — ratio del divisor antes del pin ADC (1,00..10,00, por defecto
  directo). Escala el «medido» y toda visualización de Vctl (línea de
  telemetría, CSV, TFT). Se guarda solo. Con un divisor de medida en la
  salida del DAC (10k+10k en las placas AD5680), `DV 5.00` + `AV 2.00`
  hacen exacto el check de MISMATCH.
- `SETTINGS_VER` 6: ambas escalas persisten con el bloque ALGO; los
  registros v5 migran automáticamente con los campos nuevos por defecto.

### Cambiado
- **El número de build pasa dentro de la versión: `GPSDO v1.07.57rt` (build
  57).** La versión, el build como tercer número y `rt` por el linaje
  FreeRTOS, en lugar del `GPSDO v1.07-rt56` del build 56. Solo cambia la
  escritura: el nombre sigue siendo `g_fw_version`, se compone solo en el
  sketch, lo imprimen los mismos sitios y mide exactamente lo mismo, así que
  toda pantalla que tenía sitio para `-rt56` lo tiene para `.57rt`. Las
  cabeceras de los fuentes lo siguen (`Part of GPSDO v1.07.57rt`) — cambiarlas
  fue una edición, así que por ahora todas dicen 57 — y también los títulos de
  los documentos, incluido el README de v1.06 en la carpeta del sketch
  (`v1.06.42rt`). El tuner lee las tres escrituras, `v1.06-rtos`,
  `v1.07-rt56` y `v1.07.57rt`, compara solo la versión y omite el `build N`
  aparte en la línea de estado cuando el nombre ya lo lleva.
- **El nombre del firmware lleva su build: `GPSDO v1.07-rt56` (build 56).**
  Sustituye a `GPSDO v1.07-rtos`. `rt` sigue marcando el linaje del port a
  FreeRTOS; el número es `BUILD_SERIAL`, así que subir el build renombra el
  firmware por sí solo, y una captura, una foto de la pantalla o una línea del
  tuner dicen de qué build salieron. Se compone una sola vez en el sketch como
  `g_fw_version` — el sketch es la única unidad que incluye
  `gpsdo_build_id.h`, así que subir el build sigue recompilando solo el
  sketch — y lo imprimen desde esa misma cadena el rótulo de arranque, `V`, la
  cabecera de `H`, la cabecera del TFT y las pantallas de inicio del OLED y del
  LCD, que tienen sitio para él hasta el build 999. La marca de compilación
  sigue terminando en `build 56`, que es lo que leen los tuners anteriores a
  este. `PROGRAM_VERSION` es ahora solo la versión, `v1.07`. La cabecera de
  cada fichero fuente dice `Part of GPSDO v1.07-rt56`, y el número es el build
  que cambió ese fichero por última vez (`gpsdo_flash_ring_core.c` todavía
  decía v1.06). El build 57 pasó el número dentro de la versión — ver arriba.
- **El tuner acepta ambos nombres y dice el build una sola vez (build 56).**
  Su patrón de versión ya aceptaba cualquier sufijo tras la versión, así que
  `v1.07-rt56` y `v1.06-rtos` se analizan los dos y solo se compara `1.07`; la
  línea de estado omite el `build N` aparte cuando el nombre ya lo lleva.
- **Tabla de zonas regenerada desde IANA 2026d, y el generador comprueba ahora
  su propio trabajo (build 53).** 503 zonas, 88 reglas, ~3,34 KB de flash — la
  misma huella que la tabla 2026c a la que sustituye.

  **Las tres «filas rotas» reportadas contra la tabla anterior eran una falsa
  alarma, y la razón merece quedar escrita.** La regla de cada zona es la cadena
  POSIX del final de su fichero TZif, que es la regla que aplica *después de la
  última transición que el fichero almacena* — no necesariamente la vigente el
  día en que se genera la tabla. Para una zona con un cambio legislado por
  delante ambas difieren, y si eso es un fallo depende por completo de la
  pregunta que se haga.

  Preguntado como *«¿es correcta esta regla para el año 2026?»*, seis zonas
  parecen rotas: Columbia Británica, Alberta y los Territorios del Noroeste
  dejan de aplicar horario de verano el **1 de noviembre de 2026**, así que
  `America/Vancouver` lleva `MST7` y `America/Edmonton` lleva `CST6`, mientras
  que los primeros diez meses de 2026 todavía tuvieron PDT y MDT. Preguntado
  como *«¿es correcta para los años que esta tabla va a pasar en la flash?»*,
  las seis son correctas, y el pie es exactamente la elección adecuada: una
  tabla generada hoy debe llevar la era a la que *entra*, no la que deja.
  Africa/Casablanca es la misma historia con ocho días de antelación: IANA
  modela Marruecos como UTC+0 permanente desde el 20 de septiembre de 2026, que
  es justo lo que dice `<+00>0`.

  **Medido con el propio evaluador del firmware, no por argumento.** Cada
  transición de cada zona de la tabla, desde hoy hasta finales de 2028, sondeada
  dos minutos antes y un minuto después: **778 transiciones en 484 zonas, 1556
  sondeos, y el firmware coincide en todos** salvo en los dos últimos minutos de
  la era actual de Marruecos. Es además la prueba más dura que ha pasado la
  corrección de DST del build 52.

  El generador ya no depende de que alguien haga la pregunta correcta. Tras
  escribir la tabla verifica cada regla contra el tzdata de la propia máquina
  **dos años por delante** — la era en la que la tabla realmente vivirá — e
  imprime o bien «todas coinciden» o las zonas que no. La comprobación compara
  desfases en vez de reimplementar el motor de reglas del firmware, porque una
  segunda implementación puede equivocarse en el mismo sitio y coincidir
  consigo misma. Lee AMBOS desfases de una regla, no sólo el estándar, porque
  Irlanda escribe su zona como `IST-1GMT0` — IST es el estándar y GMT un horario
  de verano negativo, al revés que en todas partes y perfectamente legal. Una
  comprobación que lee sólo el primer desfase declara Dublín roto en cada
  ejecución, y una comprobación que grita con una zona correcta es peor que
  ninguna: así es como se pasa de largo una queja real. Verificada en ambos
  sentidos — callada sobre la tabla tal como se genera, y detecta un desfase
  equivocado o una regla de DST ausente cuando se plantan.
- **Nombres de archivo `gpsdo_` uniformes y una estructura de repositorio
  legible (build 48).** Diecisiete archivos renombrados — `dac_ext`,
  `flash_ring`, `flash_ring_core`, `live_store`, `settings_store`, `tz_table`,
  `ubx_timtp`, `TeeSerial`, `build_id` y `GPSDO_algorithms` — de modo que todo
  fuente propio del proyecto lleva el prefijo `gpsdo_` en minúsculas y un
  listado de directorio separa el proyecto de aquello sobre lo que se apoya.
  Los guardas de los encabezados siguen a los nombres.

  **Cuatro archivos conservan su nombre a propósito**, cada uno porque el coste
  de cambiarlo es silencio y no un error de compilación: `GPSDO_FreeRTOS.ino`
  (Arduino exige que el archivo del sketch se llame como su carpeta),
  `build_opt.h` (el compilador de Arduino busca ese nombre para recoger flags
  adicionales: renombrado, las flags desaparecen y sigue compilando, solo que
  distinto), `STM32FreeRTOSConfig.h` (la biblioteca lo incluye por ese nombre)
  y `TM1637Display.*` (copia de una biblioteca ajena; el nombre de upstream es
  lo que mantiene legible un futuro diff).

  `doc/`, `tools/` y `README.md` salen de la carpeta del sketch al raíz del
  repositorio, así que la carpeta del sketch contiene código y nada más, y con
  ellos llega un `.gitignore`. Excluye la salida de compilación, las cachés de
  Python y el directorio de trabajo de los PDF — y, deliberadamente, el
  material de trabajo de `doc/`: la correspondencia, las auditorías y las
  listas de tareas nombran personas y citan correo privado, y un `git add .`
  descuidado no debería publicarlos.

  De todo ello se encarga `tools/gpsdo_restructure.py`. Simulación por
  defecto, idempotente, y **se niega a mover `tools/` mientras algún banco de
  pruebas localice las fuentes contando directorios** — `hostcheck.sh`,
  `loopsim/run.sh` y `algoswitch/run.sh` decían «dos niveles arriba», cierto
  solo mientras `tools/` vive dentro de la carpeta del sketch; después apunta
  al raíz, y hostcheck habría compilado un árbol vacío informando de éxito.
  Los tres suben ahora hasta el `.ino`, que es correcto en ambas disposiciones.

  Verificado ejecutando el script sobre un árbol v1.06 y luego sobre el árbol
  v1.07 que hostcheck ya pasa 14/14 — donde informa de que no queda nada por
  hacer, que es la forma de afirmar que su resultado y el árbol verificado son
  lo mismo. Un fallo encontrado por el camino: el script recorre `tools/`, vive
  en `tools/` y lleva todos los nombres antiguos en su propia tabla de cambios,
  así que la primera ejecución convirtió esa tabla en una lista de identidades.
  Ahora se excluye a sí mismo.
- **La tensión de control ya no pasa por `analogWrite()` (build 48).** Ambas
  rutas de salida son ahora dueñas de TIM4 mediante registros — `pwm24_begin()`
  con la reproducción por DMA, el nuevo `pwm16_begin()` sin ella. La portadora
  y la resolución quedan deliberadamente **sin cambios**: 100 MHz / 50 000 =
  2,000 kHz, la misma cifra que producía `analogWriteFrequency(2000)`, de modo
  que a ninguna placa se le mueve por esto el CT, el filtro ni la ganancia de
  la planta.

  Con ello desaparecen dos cosas. El `analogWrite()` del núcleo llama a
  `pwm_start()`, que recalcula el preescalador y el auto-reload a partir de la
  frecuencia pedida **en cada llamada** — la tensión de control se escribe una
  vez por segundo durante toda la vida de la placa, así que eso era el
  temporizador reconstruido una vez por segundo para cambiar un solo valor de
  comparación: una oportunidad de perturbar la salida cada segundo, comprada a
  cambio de nada. Y `analogWriteFrequency()` es una **global** del núcleo: se
  aplica al pin que se escriba a continuación, así que en cuanto existe un
  segundo PWM — la retroiluminación de arriba — ambos se pelean en silencio por
  un único ajuste.

  La ruta simple mapea además ahora **fondo de escala a fondo de escala**, la
  misma regla que ya siguen la tabla de dither y el DAC externo: el código
  65535 es una comparación igual al periodo. El núcleo dividía por 65 536, con
  lo que el LSB superior quedaba inalcanzable; la diferencia de 15 ppm en mitad
  del rango queda muy por debajo de lo que el CT resuelve.
- CT en dos pasadas con plantas suaves: cuando la K de la primera pasada
  baja de 0,12 mHz/LSB, una segunda tura de tres puntos vuelve a medir sobre
  un reparto de códigos más ancho (objetivo ~0,8 Hz de excursión, centrado en
  el código de 10 MHz deducido, nunca más estrecho que la primera y nunca a
  menos de 1000 LSB de cualquiera de los dos extremos de escala). En esas
  placas el barrido fijo de 20 480 LSB mueve el oscilador bastante menos de
  un hercio y el ajuste de pendiente se desviaba un 10-50% hacia arriba
  frente a la verdad del DMM. El suelo de plausibilidad de la K final pasa
  de 0,02 → 0,01 mHz/LSB — defendible ahora que una puerta gruesa caza la
  basura sin señal antes de creer cualquier K.

### Corregido
- **`CT` y `C` reinician el lazo en todos los builds (build 57).** El build
  55 hizo que `CT` reiniciara el lazo tras centrarlo, pero puso el reinicio en
  el gancho de `CT` del módulo de span, que un build sin `GPSDO_SPAN_SENSE`
  compila vacío — así que allí la copia del código que guarda el lazo, todavía
  la de antes del barrido, seguía tirando hacia ella. El reinicio está ahora en
  el propio `CT`, y `C`, la calibración de dos puntos, recibe la misma línea,
  porque también escribe un código nuevo y deja al lazo la misma copia
  obsoleta. En el build de una sola calibración de `spansim`
  (`GPSDO_SPAN_SENSE` desactivado), un `CT` justo después de mover el puente
  de span: sin el reinicio el lazo tiró de vuelta hacia el código que `CT`
  acababa de dejar, 3,1e-8 en el peor momento, volvió a enganchar 1416 s
  después del cambio y anduvo a 1,1e-9 RMS en las dos horas siguientes; con
  él, 5,0e-9, 1190 s y 2,2e-10. Un build con la detección de span activada se
  comporta exactamente igual que antes: la mitad de span de la salida de
  `spansim` es idéntica byte a byte. `tools/spansim` hace la llamada donde
  ahora la hace `CT`.
- **`DV` perdía su tercer decimal en cada reinicio (build 57).** Se guardaba
  en centivoltios, así que `DV 4.096` — el ADR4540 de la V3 de Dan Wiering —
  volvía de un reinicio como 4.10, un sesgo del 0,1 % en la columna
  «ordenado» del informe `DAC`; y la consulta y el eco imprimían dos
  decimales, así que `DV` mostraba 4.10 tanto si guardaba 4.096 como 4.10.
  `DV` se guarda ahora también en milivoltios, en un campo añadido al final
  del bloque de ajustes (392 → 396 bytes, sin cambio de versión), y `DV` y el
  informe `DAC` lo imprimen con tres decimales. El campo en centivoltios se
  sigue escribiendo con el mismo valor, así que un build anterior que lea un
  registro nuevo conserva el `DV` de dos decimales de siempre, y un registro
  de un build anterior se recupera exactamente como antes. Probado en el host
  contra el almacén de ajustes real: todo `DV` de 2.500 a 5.500 en pasos de
  0,1 mV vuelve al milivoltio; un registro de 392 bytes cae al valor en
  centivoltios; el almacén del build 56 lee el registro de 396 bytes (4.10) y
  el build 57 relee lo que el build 56 guardó después.
- **`CT` reinicia el lazo después de centrarlo (build 55).** `CT` pone un
  código nuevo en el pin, pero cada lazo guarda su propia copia de dónde
  debería estar el pin — el integrador del algoritmo 11, el objetivo absoluto
  del algoritmo 10 — y esa copia seguía teniendo el código de antes del
  barrido, así que los primeros pasos del lazo tras `CT` volvían hacia él y
  deshacían el centrado. `CT` pide ahora el mismo reinicio que un cambio de
  algoritmo. Medido en `spansim` con un `CT` que acierta mientras el lazo ya
  estaba trabajando: sin el reinicio el código quedaba veinte minutos después a
  42 LSB del nulo de `CT`, en 1,0e-10, y el siguiente cambio de span,
  reasignado desde ahí, aterrizaba a 1,1e-10; con él, 1,2e-11 y 3,7e-12. El
  reinicio vive en el gancho de `CT` del módulo de span, así que un build
  compilado sin `GPSDO_SPAN_SENSE` — desactivado solo por elección, la
  configuración que se entrega lo trae activo — conserva el comportamiento
  antiguo. El build 57 lo movió al propio `CT`, para todos los builds — ver
  arriba.
- **`tools/loopsim/run.sh` imprimía la sd de seguimiento bajo un encabezado de
  sd de fase (build 55).** La línea del informe lleva un segundo `sd` desde que
  se añadieron las estadísticas de seguimiento (`track sd 0.71 LSB`), y el
  `.*sd` voraz de la tabla cogía ese: cada tabla que el script ha impreso desde
  entonces era la sd de seguimiento en LSB bajo un encabezado que promete sd de
  fase en ns, y nada parecía mal porque ambos son números pequeños y
  positivos. Anclado en el campo anterior, la tabla del README vuelve a
  reproducirse (ventana algo-12, `MG 0`: 3,70 / 2,93 ns frente a los 3,57 /
  2,95 registrados, con el árbol cambiado desde entonces). Las conclusiones
  sacadas de tablas de `run.sh` desde que aparecieron las cifras de seguimiento
  merecen una segunda mirada; el programa loopsim en sí siempre acertó.
- **`hostcheck` no veía una función `span_`, `algo_` o `health_` que faltara
  (build 55).** Su comprobación de símbolos sin definir mira solo los nombres
  con los prefijos del propio firmware, y esos tres no estaban en la lista: con
  la definición de `span_poll` renombrada, cada fila seguía diciendo «clean».
  Añadidos — junto con una lista `DEFAULT_ON` para los interruptores que la
  configuración entregada trae activos (`GPSDO_SPAN_SENSE`), para que las filas
  existentes sigan compilando las placas cuyo nombre llevan, y dos filas nuevas
  que compilan sin él. 18 filas, todas limpias bajo arm-none-eabi.
- **El algoritmo 11 martilleaba el EFC durante cinco minutos después de estar ya
  en casa (build 54).** `s_locked` controlaba el prefiltro de fase — `if
  (!s_locked) filt = 1u;` — y `s_locked` no es una afirmación sobre la fase. Es
  un cronómetro: la prueba de enganche exige que fase Y frecuencia estén dentro
  de sus ventanas *de forma continua* durante `LPF × LTC` segundos, cinco
  minutos con los valores por defecto, así que un lazo que ya está en casa sigue
  formalmente desenganchado cinco minutos más y pasaba cada uno de esos segundos
  en modo rápido, sin suavizado, respondiendo a cada muestra de ruido del
  detector con ganancia plena.

  Encontrado en la captura de banco del 11.09, en el momento en que el algoritmo
  13 cedió el paso al 11 con la fase en 2,4 ns: **299 segundos de `PLL` durante
  los cuales la fase filtrada nunca salió de ±6,7 ns frente a una ventana de
  100 ns — y el PWM se movió una media de 4,5 LSB por segundo, hasta 17 en un
  segundo, y más de 4 en 145 de esos 298 segundos.** Diecisiete LSB son 5,4e-10
  en esta placa. El mismo lazo, enganchado, durante 14,6 horas: 0 o 1 LSB cada
  segundo, 2 LSB cuarenta veces, nunca más. Un orden de magnitud de ruido de
  salida salido de una bandera que sólo significaba «cuánto tiempo lleva esto
  bien».

  El prefiltro sigue ahora a la fase y no al cronómetro: rápido mientras la fase
  está fuera de la ventana, suavizado en cuanto está dentro **y lleva ahí tanto
  tiempo como el que el filtro va a promediar**. Esa segunda mitad no sobra — la
  prueba de ventana sola empeoraba las cosas, porque una fase que va *de salida*
  también pasa por la ventana, y suavizarla ahí es como un lazo se entera tarde
  de una perturbación (el banco de conmutación midió una excursión de 600 s
  acabando en 340 ns en vez de 241). La permanencia es el propio `filt`, que es
  la única elección coherente consigo misma: promediar N segundos tiene sentido
  exactamente cuando los últimos N segundos describían lo mismo.

  **Reproducido sobre la planta medida del 26.08 con los ajustes de la propia
  placa** (LTC 60, LFD 3, LPL 100, LPF 5, LG 2,130), sobre los 300 s que el lazo
  pasa formalmente desenganchado con la fase ya en casa:

  | | paso medio | peor segundo | segundos > 4 LSB |
  |---|---|---|---|
  | antes | 5,88 LSB | 22 LSB | 159 de 300 |
  | después, ventana entera | 0,49 LSB | 13 LSB | 7 de 300 |
  | después, cumplida la permanencia | **0,21 LSB** | **1 LSB** | **0** |

  Los primeros veinte segundos conservan por construcción el comportamiento
  rápido anterior: el lazo sigue siendo rápido hasta que tiene la evidencia para
  permitirse suavizar. Todo lo demás queda igual y se comprobó en vez de
  suponerse — tiempos de adquisición idénticos en los cuatro escenarios
  (estabilizado, 800 ns fuera, 1500 ns fuera, detector contra el tope), sd de
  fase idéntica en cinco semillas de ruido, algoritmo 12 bit a bit, y el banco de
  conmutación de vuelta a las cifras que imprimía antes del cambio.

- **El algoritmo 13 daba una patada al DAC un segundo después de cada reinicio
  (build 54).** Medido en el banco en el relevo del algoritmo 11 en la captura
  del 11.09 — PWM 40835 → 40978 → 40871, un **paso de 143 LSB en un segundo,
  4,6e-9 de salida**, en una placa que estaba enganchada al nanosegundo un
  segundo antes. Rastreado en el simulador hasta su causa real, que no era la
  evidente:

  La primera medida de frecuencia del filtro tras un reinicio es una EMA del
  **contador de un segundo cuantizado a hercios enteros**, y `P[1][1]` sigue en
  el prior ancho de arranque en frío, así que el estado de frecuencia se mueve
  un 61 % del camino hacia un número que es sobre todo rizado de la EMA —
  3,79 ns/s, que son 119 LSB de corrección en esta placa. El control la aplicó
  entera; al segundo siguiente se llevó casi toda de vuelta. `lim_lsb` es toda
  la banda del detector y nunca actúa en un lazo estabilizado, así que el
  limitador se quedó mirando.

  Dos cambios, y la medida dice que ambos se ganan su sitio. **El horizonte
  corto de control ya no se engancha con la primera lectura en banda** — tras
  una muestra la estimación *es* esa muestra — sino que espera a que el filtro
  haya promediado un horizonte de medidas, que es la escala de tiempo propia del
  lazo y no una constante nueva. Y **la corrección está ahora limitada en
  velocidad de cambio** además de acotada: el límite dice hasta dónde puede ir,
  éste dice con qué rapidez puede cambiar — la banda del detector repartida en
  un horizonte de control. En una placa estabilizada `du` cambia mucho menos de
  un LSB por segundo, así que nunca actúa; el resto va al mismo acarreo que usa
  la vía sub-LSB, de modo que un segundo limitado se retrasa, no se pierde.

  Peor paso de un segundo en el primer minuto, planta nocturna del 03.09, cinco
  semillas de ruido:

  | | s1 | s2 | s3 | s4 | s5 |
  |---|---|---|---|---|---|
  | antes | 48 | 78 | **175** | 120 | 16 |
  | sólo límite de velocidad | 33 | 52 | 28 | 63 | 16 |
  | ambos | **13** | **27** | **9** | **19** | **10** |

  La sd de fase, dPWM, el peor paso de toda la tirada y el ADEV en cada tau
  quedan sin cambios.

- **La nota de `AP` recomendaba algoritmos que no pueden hacer lo que pide
  (build 54).** Decía «use a PLL algorithm (LA 4/5/7) to keep phase locked
  long-term» — un consejo anterior a los algoritmos 10–13. Esos tres actúan
  desde el contador y no tienen detector de fase alguno, así que no pueden
  sostener el divisor donde `AP` lo deja; los lazos LTIC sí pueden, y además se
  rearman solos cuando el detector dice que el divisor ha perdido sincronismo.
  Dan Wiering eligió el algoritmo 7 para una tirada nocturna y luego se preguntó
  por qué veía eventos de rearme — los algoritmos 0–9 no rearman nunca, y esta
  línea es la razón más probable de que estuviera ahí.

- **`loopsim` aprendió a informar de lo que el lazo le hizo al pin (build 54).**
  El estadístico del actuador era un RMS de toda la tirada, que promedia hasta
  desaparecer un transitorio de un segundo — y un paso de un segundo es
  exactamente lo que un analizador de fase dibuja como pico. Ahora imprime
  además el peor segundo aislado y el peor segundo del primer minuto, donde
  viven los transitorios de reinicio. Los mandos del algoritmo 11 — `LTC`,
  `LFD`, `LPL`, `LPF` y `LG` — están expuestos como variables de entorno para
  poder reproducir una captura con los ajustes que la placa tenía de verdad, y
  el volcado lleva el control aplicado junto a la fase. Todos los números de las
  dos entradas anteriores salieron de estas adiciones.
- **Regenerar la tabla de zonas devolvía el guard de cabecera anterior al
  renombrado (build 53).** El fichero pasó a ser `gpsdo_tz_table.h` en la
  reestructuración de v1.07 y su guard pasó a `GPSDO_TZ_TABLE_H`, pero el
  generador seguía escribiendo `TZ_TABLE_H` — de modo que cada pulsación del
  botón lo deshacía en silencio, y `TZ_TABLE_H` es justo la clase de nombre
  genérico que también elige otra biblioteca. Corregido en el generador y en la
  tabla entregada.
- **Cada cambio de horario de verano ocurría en el momento equivocado, por el
  tamaño del propio desfase (build 52).** `tz_offset_now()` comparaba las horas
  de transición de la zona — que POSIX escribe en hora LOCAL — contra UTC, y un
  comentario llamaba a esa diferencia irrelevante para un reloj de pared. No es
  irrelevante, y no es «una hora más o menos» como afirmaba el comentario: el
  error es exactamente el desfase vigente en la frontera. Medido contra los
  instantes reales de 2026, antes del cambio:

  | zona | primavera | otoño |
  |---|---|---|
  | Europe/London | exacto | **1 h tarde** |
  | Europe/Berlin, Warsaw | 1 h tarde | 2 h tarde |
  | Europe/Athens | 2 h tarde | 3 h tarde |
  | America/New_York | **5 h ANTES** | 4 h antes |
  | America/Denver | 7 h antes | 6 h antes |

  El cambio de primavera de Londres salía exacto sólo porque GMT *es* UTC, y esa
  coincidencia es lo que mantuvo oculto el fallo: la zona que el autor habría
  probado primero es la única en la que media falta se cancela. Nueva York es el
  caso que nadie podría haber pasado por alto — el reloj saltaba a las 21:00 del
  sábado por la noche, cinco horas antes que el país.

  Nunca hubo el problema del huevo y la gallina que temía el comentario
  antiguo. Una regla de inicio POSIX se escribe en hora local ESTÁNDAR y una de
  fin en hora local de verano; el desfase de cada una se conoce antes de la
  comparación, así que cada frontera se convierte a UTC restando el suyo. Sin
  iteración y sin conjeturas. La comparación corre ahora sobre un ordinal de día
  del año en vez de una fecha empaquetada, porque la resta puede cruzar la
  medianoche — Australia/Sydney empieza a las 02:00 AEST, que son las 16:00 UTC
  del día *anterior* — y las fronteras se envuelven dentro del año.

  **Verificado contra los datos IANA de esta máquina, no por argumento.** Cada
  zona de la tabla integrada se recorrió minuto a minuto durante 2026 y sus
  transiciones se compararon con `zoneinfo` de Python: **416 zonas coinciden
  ahora al minuto**, mientras que antes del cambio la misma prueba fallaba en
  los instantes de frontera en todo lo que no fuera UTC. Las cinco restantes son
  las tres filas malas de la tabla descritas en la entrada siguiente, más
  Casablanca y El Aaiún, cuyo horario de verano sigue el Ramadán y no puede
  escribirse como regla POSIX — algo que el firmware ya dice en voz alta al
  seleccionarlas.

  Encontrado porque Dave (Solder_Junkie) en EEVblog preguntó si `TZ London`
  cambiaría solo a finales de octubre. Lo hacía, una hora tarde, y la pregunta
  bastó para que alguien por fin lo midiera.

- **El brillo del TM1637 estaba puesto en 1 de 7 bajo un comentario que decía
  5/7 (build 52).** Un `setBrightness(1)` pelado enterrado en la tarea de
  pantalla, sin manera de que quien monta la placa sepa si un módulo apagado es
  el firmware o la pieza. Ahora es `TM1637_BRIGHTNESS` en `gpsdo_config.h`, por
  defecto 4, junto a `HT16K33_BRIGHTNESS`, donde uno lo buscaría, y documentado
  en la sección del reloj LED del manual.

  **Las dos configuraciones TM1637 las compila ahora `hostcheck`, y nunca lo
  hizo.** Así sobrevivió esto, y no es lo único que sobrevivió en ese bloque: la
  máscara de dos puntos de seis dígitos sigue llevando al lado un comentario que
  dice que el valor que usa el código no enciende ningún dos puntos. Una
  configuración que nadie compila es una configuración que nadie lee. Dieciséis
  configuraciones, frente a catorce. (El LCD 20x4 sigue sin fila — necesita
  stubs de `hd44780` que aún no existen. Un hueco declarado, no silencioso.)

- **El tuner dibujaba una estimación de fase sólo para el algoritmo 13; ahora la
  dibuja cada lazo LTIC que tiene una (build 52).** El algoritmo 11 mantiene una
  fase filtrada (`s_phase_filt`, un suavizador exponencial cuya constante es
  `time_const/filter_div` una vez enganchado y 1 mientras adquiere) y la ha
  impreso como `phase=` desde siempre — el tuner simplemente nunca la dibujó,
  porque los algoritmos 10 y 11 compartían una familia de gráficas y es la
  familia la que elige la superposición. Ahora son familias distintas.

  El panel del algoritmo 12 estaba peor que vacío: mostraba `ph`, que *parece*
  el campo correcto y es la lectura cruda del detector convertida a `int16_t` —
  la medida cuantizada a nanosegundos enteros, etiquetada «error de fase». El
  panel superior muestra ahora `dph`, la misma medida con su decimal, y la
  estimación va encima.

  Esa estimación hubo que exponerla, porque el algoritmo nunca publicó ninguna:
  `mlacc_stats_t` gana `est_ns`, la propia respuesta del acumulador —
  `last_phase` normalizada como la normaliza la corrección misma — impresa en la
  línea Learn como `est=`, añadida al FINAL de los campos del algoritmo 12 para
  que ninguna expresión regular existente se desplace. Comprobado sobre la
  reproducción del 26.08 en vez de supuesto: en 35 correcciones la estimación
  sigue a la fase verdadera con correlación 0,992 y una pendiente de ajuste de
  **1,048** (un error de nivel habría dado 0,5 o 2,0), y su desviación RMS
  respecto de la verdad es 0,70 ns frente a 2,45 ns de ruido del detector. Esa
  razón es toda la tesis del algoritmo, y es lo que mostrará la separación entre
  las dos trazas.

  **El algoritmo 10 no recibe superposición, a propósito.** El lazo de tres
  etapas trabaja sobre la lectura cruda y no guarda fase filtrada en ninguna
  parte; su suavizado vive en el integrador del PID, que es un estado de control
  y no una estimación de nada. Dibujarlo sería inventar un estimador que el
  algoritmo no tiene.

  El retardo de la superposición es de 1 muestra en los tres. Para el algoritmo
  13 se midió por correlación cruzada sobre una captura de 7,5 h; para el 11 y
  el 12 se toma por estructura — el mismo productor, el mismo consumidor, la
  misma carrera — y así lo dice el código. Unos minutos de telemetría `RH` bajo
  cada uno lo confirmarían.
- **Dos indicadores leían memoria sin inicializar, y un tercero pasaba un
  puntero nulo a `strncpy` (build 51).** Ambos fallos eran alcanzables en una
  placa corriente; ninguno requería una combinación rara de opciones.

  `set_trend(0)` — el algoritmo 11 y el algoritmo 13 se niegan a funcionar sin
  la calibración TIC, y ambos lo decían llamando a `set_trend(0)`, es decir
  `strncpy(dest, NULL, 4)`. Eso es comportamiento indefinido, no un indicador
  en blanco, y el camino que llega ahí es el ordinario: es lo que hace toda
  placa nueva en su primer arranque, antes de haber ejecutado `LC` alguna vez.
  Ahora ambos ponen `NoCT`, la palabra que el algoritmo 13 ya usaba una línea
  más abajo para el otro coeficiente que falta — de modo que el estado tiene
  nombre y al operador se le dice *por qué* el lazo espera, en lugar de mirar
  un indicador que puede ser el residuo de lo último que se escribió ahí.

  `snap_c` — la tarea de pantalla toma una instantánea de tres estructuras
  compartidas bajo un tiempo de espera de 5 ms del mutex. Dos se limpiaban
  primero; la de control no. Agotar ese tiempo no es un error — ocurre siempre
  que la tarea de control está a mitad de su propia actualización — y cuando
  ocurría, todos los consumidores de abajo leían un marco de pila sin
  inicializar: el LED amarillo tomaba de ahí su estado de holdover, la barra de
  estado el número de algoritmo y el veredicto de enganche, y `trendstr`
  llegaba al informe serie y al LCD **sin terminador alguno**, de modo que la
  función que concatena cadenas copiaba lo que siguiera en la pila hasta topar
  con un byte cero. Ahora se conserva la última copia buena y se recurre a
  ella, que es la única respuesta a la vez segura y verdadera: poner todo a
  cero sería seguro y seguiría afirmando algoritmo 0, PWM 0, sin holdover y
  tendencia vacía, al azar, que es la clase de error que se acaba creyendo.

- **El algoritmo 13 no tenía veredicto de enganche, así que la pantalla juzgaba
  un filtro de Kalman por una media de frecuencia (build 51).**
  `tft_loop_locked()` enumera los algoritmos que publican un estado de enganche
  vivo y les pregunta; el 13 no estaba en la lista, así que caía en la rama
  escrita para los algoritmos 0–9, que prueba la media de 10 000 s (o de
  1000 s) — exactamente lo que esa función se extrajo para que la barra dejara
  de hacer. Añadirlo a la lista tampoco habría servido: **el lazo de Kalman
  nunca emite `LOCK`.** Todo su vocabulario es `KAL` / `REJ` / `NOPH` / `ARM` /
  `WAIT` / `NoCT` / `NoPL`, de modo que una prueba sobre la cadena de tendencia
  no podía coincidir.

  El veredicto viene ahora del filtro, calculado donde el filtro lo sabe, a
  partir de tres términos que ningún otro algoritmo aquí puede ofrecer:

  - **el detector habló en este segundo** (`s_kf_holdover == 0`, que también
    cumple una lectura rechazada — un `REJ` es la puerta de innovación haciendo
    su trabajo, no el lazo perdiendo su entrada). Sin este término, un filtro
    que vuela perfectamente sobre su propio modelo se lee como enganchado
    indefinidamente, que es la diferencia entre gobernar y planear;
  - **la fase estimada está dentro de la banda** — la estimación, no la lectura
    de este segundo, que es justamente para lo que sirve tener un filtro. Un
    lazo que se acerca desde 400 ns dice `KAL` cada segundo mientras lo hace;
  - **y el filtro lo sabe** — `sqrt(P[0][0])` dentro de la misma banda. Esto es
    lo que vuelve honesto al veredicto en los dos momentos que importan y no
    cuesta nada en ningún otro: en un arranque en frío `P[0][0]` parte de
    `(range/2)²`, y tras un armado del picDIV se reinicia a propósito al mismo
    valor, porque el cero al que se refería la estimación ya no existe.

  La banda es `LAT` (`g_ltic.acq_threshold_ns`), que mide `LC` y que este
  algoritmo ya usa para `s_kf_ctl_fast`, para su prueba de seguimiento y para
  la puerta de paciencia previa al armado. Nada se inventa y nada queda fijado
  en tiempo de compilación: una placa cuyo detector resuelva mejor recibe un
  `LAT` menor de `LC` y el veredicto se estrecha con él.

  **Reproducido, seis escenarios, la planta de la noche del 03.09 (28 680 s,
  `LAT` 200 ns, ruido de detector 2,45 ns).** El nuevo veredicto no declaró
  enganche ni una sola vez con la fase verdadera fuera de la banda, en ningún
  escenario. Lo que cambia:

  | escenario | la regla antigua dice enganche | el nuevo veredicto dice enganche | verde falso |
  |---|---|---|---|
  | estabilizado desde el inicio | t+1000 s | **t+10 s** | 0 s / 0 s |
  | arranque en frío, 800 ns fuera | t+1000 s | t+193 s (hasta ahí sigue acercándose) | 0 s / 0 s |
  | detector contra el tope | t+1000 s | t+201 s | 0 s / 0 s |
  | detector congelado en +1295 ns | t+1189 s | **nunca** | **14 459 s** / 0 s |

  La última fila es el fallo por el que valía la pena hacer esto, y no es
  hipotético — un detector congelado en +1295 ns es la avería para la que
  existe la lógica de armado, tomada de una captura real. La media de
  frecuencia no puede verlo, porque la *frecuencia* del oscilador está bien: lo
  que murió es la referencia de fase. Durante cuatro horas de una sola noche la
  barra habría mostrado `DISCIPLINED  FIX OK` en verde de enganche con el
  detector de fase clavado 1,3 µs fuera. El nuevo veredicto no se enciende ni
  una vez.

  `LOOPSIM_TRACE13` imprime ahora ambos veredictos en paralelo (`lock` y
  `ofrq`), para que el próximo cambio en cualquiera de ellos se pueda contar en
  vez de discutir.

- **El LED amarillo se apagaba en holdover manual al perderse el fix (build
  51).** La prueba de OFF decía `(!fix && !hold_auto)`, que atrapa la única
  combinación que nunca debe estar a oscuras: el operador congeló la salida con
  `MH`, el LED parpadeaba despacio para decirlo, y en cuanto cayó el fix se
  apagó — indistinguible de una placa que jamás vio un satélite, justo en el
  momento en que la salida congelada es lo único que sostiene el oscilador. El
  holdover manual manda aquí sobre el fix, como ya manda en la barra de estado.
  Cambia exactamente una de las ocho combinaciones de entrada; las otras siete
  se comprobaron y no se mueven.

- **`LPOL 0` se describía como «auto» en tres sitios, y es lo contrario (build
  51).** Los tres lazos LTIC tratan la polaridad 0 como *me niego a actuar y
  espero*, e imprimen una línea pidiendo que se fije. Llamar a eso auto le
  decía al operador que el firmware lo deduciría — lo único que no va a hacer.
  El «auto» que existe es `LC`, y hay que ejecutarlo. `LPOL`, `LL` y el texto
  de ayuda dicen ahora `not set - loop holds`.

- **Las correcciones nunca se contaron en los algoritmos 12 y 13, y `CS` daba
  un motivo falso (build 51).** `counting_now()` sabía preguntar a los
  algoritmos 10 y 11 si estaban enganchados; el 12 y el 13 caían por el
  `default:` junto con los 0–9, así que en los dos lazos más nuevos — los dos
  con más probabilidad de estar corriendo en una placa cuyo dueño se interesa
  por ese número — la estadística no contaba nada, y `CS` explicaba el hueco
  diciendo que la placa estaba «corriendo un algoritmo por debajo de 10», lo
  que para el 12 y el 13 no es cierto.

  Ambos algoritmos siempre supieron responder; a ninguno se le preguntaba.
  Ahora publican el veredicto donde lo deciden (`mlacc_locked()`,
  `kf_locked()`), y `CS` nombra los algoritmos que de verdad no tienen estado
  de enganche: 0–9. La bandera del algoritmo 12 sobrevive a propósito a un
  segundo `CORR` (una corrección hecha por un lazo estabilizado es justo lo que
  mide esa estadística) y cae a propósito durante el único segundo de un salto
  `ZC`, que cancela una deriva que el propio algoritmo aplicó y es una orden,
  no una corrección.

- **`LL` imprimía el estado del algoritmo 10 bajo todos los algoritmos (build
  51).** El `state=ACQ|DPLL|LOCK` de tres etapas se guarda, así que bajo los
  algoritmos 11, 12 o 13 la línea informaba de dónde se detuvo el lazo de tres
  etapas la última vez que corrió — posiblemente en una sesión anterior, ya que
  el valor se recupera de la flash — impreso sin matices entre los parámetros
  LTIC vivos. Ahora se imprime solo bajo el algoritmo 10, y `state=- (algo N
  running…)` en los demás casos. El operador ternario detrás era la segunda
  mitad del fallo: todo valor que no fuera `ACQ` ni `DPLL` se imprimía como
  `LOCK`, de modo que un byte jamás escrito reclamaba el más tranquilizador de
  los tres estados en lugar del menos.

- **El consejo impreso tras `CT` nombraba una tendencia que no puede aparecer
  (build 51).** «arm picDIV (AP) after the loop locks (trend `hit`)» — `hit` lo
  emiten solo los algoritmos 0 y 3–8, nunca los 10–13, y quien acaba de
  ejecutar `CT` está en uno de estos últimos. Quien lo siguió al pie de la
  letra esperó una palabra que no podía llegar. El consejo dice ahora *cuando
  el lazo informe de enganche* y deja la indicación a la pantalla y a `CS`, que
  saben por algoritmo qué significa.

- **La tendencia de holdover del algoritmo 13 pasa de `HOLD` a `NOPH` (build
  51).** Tres estados sin relación compartían una palabra en una misma
  pantalla: este (el detector no dijo nada *en este segundo*), el modo de
  holdover manual o automático impreso al lado como `[HOLDOVER]`, y el
  «holdover — MCU crystal» de `SW` para un reloj de sistema corriendo sin PPS.
  El algoritmo 12 ya lo llamaba `NOPH`; no había razón para que el 13 lo
  llamara de otro modo, y todas las razones para no hacerlo. La lista de
  palabras de tendencia del manual nunca contuvo `HOLD`, así que la
  documentación queda más exacta, no menos.

- **El informe con tabuladores imprimía 0.0 para medias que aún no existían
  (build 51).** `gpsdo_calc_averages()` calcula cada ventana solo cuando se ha
  llenado; antes de eso los campos conservan su 0.0 inicial. El informe legible
  siempre los filtró con esas mismas banderas — el de tabuladores no, así que
  los primeros 10, 100, 1000, 10 000 y 20 000 segundos de cada registro
  llevaban un `0.0` duro en la columna correspondiente. Al graficarlo eso no es
  un hueco: es un oscilador marcando cero hercios, y reescala el eje de modo
  que todo lo posterior queda como una línea plana.

  Esos campos se dejan ahora **vacíos** hasta que su ventana se llena. Los
  separadores se siguen escribiendo, así que el número de columnas no cambia
  (22 campos, verificado) y cualquier cosa que ya analice el fichero sigue
  funcionando; gnuplot, pandas y cualquier hoja de cálculo leen un campo vacío
  entre dos tabuladores como dato ausente, que es lo que es. Un valor centinela
  — `nan`, `-1`, `99999` — habría sido un número más que explicar a quien lo
  grafique después.
- **La barra de estado afirmaba un enganche que no tenía forma de conocer
  (build 50).** La regla era: hay fix de posición y no hay holdover, luego
  `DISCIPLINED  FIX OK`, en verde de enganche. Eso es una afirmación sobre el
  receptor GPS vestida con los colores de una afirmación sobre el lazo. Una
  placa calentando, una placa ejecutando `CT` con su salida barrida a
  propósito y una placa treinta segundos después de empezar la adquisición con
  microsegundos de error de fase mostraban la misma barra verde que una que
  llevaba una hora dentro de un nanosegundo: el elemento más grande y visible
  de la pantalla era lo único que no podía equivocarse, y se equivocaba.

  El veredicto que necesitaba ya existía. `tft_loop_locked()` — extraído de las
  cifras de frecuencia, donde sus umbrales se midieron sobre una tirada de tres
  horas en lugar de adivinarse — lo consultan ahora las dos, así que la barra y
  las cifras no pueden contradecirse: verde aquí significa verde allí, por
  construcción y no porque la misma regla esté escrita dos veces.

  Cuatro estados que la barra antes no sabía expresar: `ACQUIRING  FIX OK`
  (fix bueno, lazo aún no convergido), `OCXO WARMUP`, `CALIBRATING`, y el verde
  de siempre significando ahora lo que dice. El holdover sigue por encima de
  todo, porque una salida congelada es el hecho más importante.

  **Ambas direcciones están amortiguadas, de forma asimétrica.** El veredicto
  del enganche es cosa de un segundo y puede parpadear por una sola cuenta del
  contador — el mismo motivo por el que el umbral de las propias cifras se
  amplió a 0,15 Hz. La respuesta instantánea se probó primero y aquí es un
  error por la misma razón: una cuenta de jitter no es una avería, y una barra
  que alterna entre verde y naranja es peor que cualquiera de los dos colores.
  Cinco segundos consecutivos de enganche antes de ponerse verde, dos de
  pérdida antes de soltarlo. `tools/gpsdo_statusbar.py` reproduce la máquina
  sobre un escenario que va del arranque en frío a la antena desconectada; en
  él la regla antigua afirmaba `DISCIPLINED` durante 18 de 33 segundos sin que
  fuera cierto.
- **Un campo nuevo en los ajustes ya no cuesta a todos sus ajustes
  (build 49).** `settings_recall()` exigía que el registro guardado tuviera
  exactamente el tamaño actual, así que añadir un byte obligaba a subir
  `SETTINGS_VER`, y subirla significa rechazar el registro entero — PID, LC,
  zona horaria, todo, a cambio de un byte. El archivo lo sorteó dos veces
  tallando campos en bytes de relleno, y dos más con un `else if` escrito a mano
  por versión, cada uno atado a su propio `offsetof`.

  Ahora acepta cualquier registro desde `SETTINGS_V6_BYTES` (376, el tamaño al
  que se congeló la disposición) hasta el `sizeof` actual. La estructura se pone
  a cero antes de leer, así que todo campo añadido desde entonces se lee como 0
  — que cada uno de ellos ya define como «sin fijar». `VS` es el primer campo
  que lo usa, y detrás quedan tres bytes de alineación para los dos siguientes.
  La ruta de guardado parcial recibe la misma regla, porque sembrar desde un
  registro corto es ahora seguro por el mismo motivo.

  Verificado con el compilador de destino y no a ojo: `dac_path` sigue en 318,
  `bl_pct` 319, `a12_gain` 320, `dac_vref_cv` 372, `adc_vdiv_h` 374,
  `vsense_src` en 376, `sizeof` 380. Un registro escrito por el build 48 carga,
  y su byte ausente se lee como el raíl de 5 V — que es lo que el build 48
  hacía.
- **`DV` y `AV` no se guardaban solos, aunque todo lo escrito sobre ellos decía
  que sí (build 48).** El changelog de v1.07, los tres manuales y las notas
  enviadas a quienes montan placas con AD5680 lo prometían; el código llamaba a
  `cli_manual_save("ES ALGO")`. Un `DV 5.00` tecleado y no seguido de un `ES`
  volvía a 3,30 tras un reset, y con él volvía el aviso MISMATCH — lo que se
  lee como un fallo de hardware y no como un ajuste perdido. Estos dos
  describen la etapa de salida de la placa y se teclean una sola vez, cuando se
  construye, así que la promesa era la correcta y el código la ha alcanzado.

- **El informe `DAC` exageraba en un tercio la ruta de PWM simple (build 48).**
  `gpsdo_dac_output_bits()` devolvía 16 para esa ruta, pero en una compilación
  sin motor de dither el temporizador resuelve **50 000** valores de ciclo de
  trabajo, no 65 536 — la portadora es de 2 kHz a partir de un reloj de
  100 MHz, y 50 000 no es potencia de dos. La función es ahora
  `gpsdo_dac_output_steps()` y devuelve un recuento; el informe imprime
  `N-bit` donde eso es exactamente cierto y `N steps` donde no lo es. La misma
  clase de defecto que los 0,094 µHz que el informe llegó a ofrecer en una
  pieza de 18 bits, y la misma corrección: decir lo que hace el hardware.
- **La segunda pasada de CT podía llegar al código completo (build 47,
  corrigiendo la segunda pasada añadida antes en esta misma versión).** La
  parte baja de ese barrido siempre guardó un margen de 1000 LSB; la alta no
  guardaba ninguno — el tope superior impedía que el centro pasara *más allá*
  de `65535 - half`, no que lo alcanzara, así que un cero deducido alto ponía
  el punto de medida superior justo en el extremo de escala. La placa AD5680
  de Dan Wiering lo hizo el 10-09-2026: cero en 45 577, medio reparto 20 654,
  centro arrastrado a `65535 - half`, tercer punto en 65 535. Allí midió
  limpiamente — sus tres puntos eran lineales hasta el dígito — pero el búfer
  de salida de un conversor es menos lineal justo contra su propio extremo, y
  la calibración que fija la ganancia de la planta para todos los algoritmos
  es el último sitio donde gastar el último LSB de rango.

  `CT_RAIL_GUARD` (1000 LSB) se aplica ahora en **ambos** extremos; en esa
  placa el barrido pasa a ser 23 227 / 43 881 / 64 535. No cuesta nada en
  excursión — el reparto sigue siendo `CT_TARGET_SWING / K` y solo se mueve
  el centrado — y el tope de 60 000 en el reparto es lo que garantiza que los
  dos límites nunca choquen (solo se encontrarían pasado
  `65535 - 2·CT_RAIL_GUARD` = 63 535). La línea de la segunda pasada dice
  ahora cuál de los dos casos ocurrió, en vez de afirmar «centrado en el
  código de 10 MHz deducido» precisamente cuando el tope acababa de moverlo.
  Verificado sobre 271 076 combinaciones de K y cero deducido: acercamiento
  mínimo al extremo de 0 LSB antes, 1000 después, reparto sin cambios en
  todos los casos.

- **El informe `DAC` citaba un paso que el conversor no puede dar (build 46).**
  Imprimía una cifra de 16 bits y otra de 24 en todas las rutas, y detrás de ese
  puente hay tres conversores de tres anchuras distintas. En la placa AD5680 de
  Dan Wiering ambas líneas estaban mal a la vez y en sentidos opuestos: ofrecía
  **0,094 µHz** como paso, cuando 64 cuentas del valor de control hacen un
  movimiento en un pin de 18 bits y el menor real es **5,99 µHz** — mientras la
  otra línea citaba una cifra de 16 bits, cuatro veces más gruesa de lo que la
  pieza puede.

  El valor de control es de 24 bits en todas las rutas; lo que la SALIDA mueve
  en una escritura es la anchura del driver vivo, y `gpsdo_dac_output_bits()`
  dice ahora cuál: **24** en DITH (la tabla de dither promedia el valor de 24
  bits exactamente, por construcción), **18** en el AD5680, **16** en el PWM
  simple, que es la misma propiedad que ya reportaba
  `gpsdo_dac_fine_available()`. El informe imprime ambos números y los nombra:

  ```
    step: control 24-bit 1 LSB = 0.094 uHz = 9.36e-15
          output 18-bit 1 LSB = 5.987 uHz = 5.99e-13
          (EXT resolves 18 bits; finer requests reach the pin as a
           time average, not as one step)
  ```

  La columna de frecuencia fraccional tuvo que aprender un exponente para ello.
  Un `e-15` fijo servía mientras el informe citaba dos anchuras codificadas; a
  través de 16, 18 y 24 bits la misma línea lleva desde 2,4e-12 hasta 9,4e-15, y
  «2394.9e-15» no es un número que nadie lea. `cli_frac_exp()` normaliza la
  mantisa — este fichero no imprime ningún float por `printf`, porque Float
  printf hay que habilitarlo en el IDE y sin él emite «?».

- **Una pendiente de calibración que la rampa no puede tener, y los ocho
  armados que costó (build 45).** `LC` produce dos números ns/V y uno acota al
  otro, cosa que nada comprobaba. `range_ns/span` es el dφ/dV **medio** sobre la
  banda barrida; el ajuste del ancla mide el dφ/dV **local** en 0,632·Vsat. En la
  rampa que este detector realmente es — `V = Vsat(1 − e^(−φ/τ))` —
  `dφ/dV = (τ/Vsat)·e^(φ/τ)` crece con φ, así que una media tomada sobre un
  tránsito que llega por encima del ancla se evalúa por encima de ella y es por
  tanto **mayor**. Para la geometría de esta placa (Vsat 3,29 V, tránsito
  0,80…3,22 V) el valor en el ancla debería ser en torno al **0,55×** de la
  media. Una pendiente local por encima de la media no es una pendiente que la
  rampa pueda tener.

  Dos calibraciones del mismo detector, con tres días de diferencia:

  | | LNV | LZO | LRN | LNV ÷ media del tránsito |
  |---|---|---|---|---|
  | builds 16–41 | 1252,0 | 2,0809 | 3000,00 | **1,01** |
  | build 42 | 1837,7 | 2,0797 | 2958,75 | **1,50** |

  LZO coincide en 1,2 mV y LRN en un 1,4 %, así que la rampa no se movió — sólo
  la pendiente, y es el único número ajustado a partir del puñado de puntos
  dentro de `±LTIC_ANCHOR_WIN_V`. Se midió con la fase inestable.

  **Lo que se rompió no fue la pendiente.** Fue la guardia de saturación de
  `ltic_phase_error_ns()`, que dimensiona la banda útil como
  `range_ns / ns_per_volt`, mezclando un numerador de tránsito completo con un
  denominador local. La banda se encogió de **±1,318 V a ±0,886 V** en torno al
  cero. El picDIV aterriza la fase de esta placa **1,06…1,28 V por debajo del
  cero**, un desfase físico fijo que no se movió — pero ahora quedaba fuera de
  la banda: cada aterrizaje se leía como raíl. El puente de captura de fase del
  algoritmo 11 rearmaba entonces el divisor cada 20 s — 15 s de espera más 5 s
  de encallamiento — ocho veces, en t = 122, 142, 162, 178, 198, 218, 238, 258 s,
  hasta que un aterrizaje cayó a sólo 0,67 V y fue aceptado. El lazo pasó a PLL
  de inmediato y treinta segundos después estaba enganchado. **Ocho
  interrupciones de la salida de 1 PPS por un artefacto de calibración.**

  LC compara ahora ambas antes de guardar ninguna: una pendiente de ancla por
  encima de la media del tránsito se reporta y se sustituye por la media. El
  ancla se conserva — el ajuste de Vsat recorre todo el tránsito y es robusto,
  que es justo lo que muestra la coincidencia de 1,2 mV en LZO. En la
  calibración buena la guardia mueve LNV un 1 % (1252,0 → 1239); en la mala, un
  33 %, que es la falta entera.

  No arreglado aquí: la guardia de `ltic_phase_error_ns()` sigue dimensionando
  su banda a partir de `range_ns / ns_per_volt`, dos magnitudes medidas con
  definiciones distintas. La banda pertenece al ancla — `Vsat = LZO / 0,63212`
  dio 3,290 V y 3,292 V en las dos calibraciones, es decir el mismo número antes
  y después — y llevarla ahí exige antes enseñar al simulador que la rampa es
  exponencial y no lineal, para poder elegir cualquier constante.

- **El registro imprimía una fase que el panel se negaba a mostrar (build 44).**
  Ambas rutas de visualización derivan dph del mismo voltaje enclavado, pero cada
  una lo hacía con su propia copia de la aritmética, y ya se habían separado una
  vez por el diente de sierra. Esta vez fue por la **banda**.

  `ns_per_volt` es una pendiente *local*: LC la mide en una ventana estrecha
  alrededor del ancla que sitúa en 0,632·Vsat, porque la rampa es
  `V = Vsat(1 − e^(−t/τ))` y una exponencial no tiene una sola pendiente. Fuera
  de la ventana 15–85 % la curva ya se ha aplanado y una lectura lineal es
  errónea. El panel lleva tiempo negándose a imprimir ahí — muestra `ovf` — y el
  informe serie seguía imprimiendo un número.

  **Medido en la captura del 04.09 11:41**, tomada para una pregunta muy otra.
  Al pasar del algoritmo 13 al 7, la fase se aparcó en lo que el registro llamó
  **+1085 ns** con Vphase en **2,946 V**, por encima de los 2,798 V del techo de
  la banda de este detector. El panel llevaba casi una hora diciendo `ovf`
  mientras el registro decía +1085 ns — y no era meramente «cerca de un raíl».
  Primeras diferencias de la misma placa en las dos posiciones:

  | dónde estaba la lectura | Vphase | suelo blanco | p99 de \|Δ\| |
  |---|---|---|---|
  | mitad de banda (algoritmo 13) | 2,08 V | **2,6 ns** | 5,2 ns |
  | aparcada cerca del techo (algoritmo 7) | 2,94 V | **7,7 ns** | 20,6 ns |

  **Tres veces el ruido**, sólo por la posición en la rampa — y el sesgo va en la
  dirección que halaga, porque la compresión significa que la fase verdadera era
  *mayor* que el número impreso. Nada en el registro lo decía.

  Ambas rutas llaman ahora a una sola función, `ltic_display_phase()`, que lleva
  juntos el cero, la pendiente medida, el diente de sierra enclavado y la banda.
  Fuera de banda la línea serie imprime `dph:ovf`, la misma palabra que usa el
  panel. Todo script que lee estos registros busca `dph:` seguido de dígitos, así
  que fuera de banda ya no encuentran lectura — que es la verdad — en lugar de un
  número plausible y equivocado en una dirección conocida. El `Vphase:` en bruto
  queda justo a su izquierda y dice por qué extremo se salió.

  El mismo fallo consta dos veces desde el otro extremo: un «+1561 ns» inmóvil y
  un «+1295 ns» inmóvil, ambos tomados por buenos, ambos costando una medida
  antes de que nadie lo notara. **Una lectura equivocada es recuperable; una
  lectura equivocada que parece tranquila no lo es.**

  No arreglado aquí, y merece su propia revisión: la guardia del propio lazo
  (`railed_now`) prueba unos 3,28 V codificados, de modo que en un detector que
  satura cerca de 2,9 V no dispara nunca y el filtro sigue actuando sobre
  lecturas que las pantallas ya declaran fuera de banda.

- Manual: la fila de `GPSDO_DAC_EXT` en la tabla de opciones de compilación
  seguía diciendo que el define era mutuamente excluyente con
  `GPSDO_PWM_DITHER` — redacción anticuada de antes de la selección de ruta en
  tiempo de ejecución. Se compilan juntos; el comando `DAC` elige la ruta
  activa y el puente conduce la señal.

### Rechazado
- **Retener la salida del lazo mientras una posición de span no tiene
  calibración propia.** Lo hacía la primera versión del módulo de span, con la
  teoría de que la ganancia de la otra posición — 5× desviada — era el mal
  mayor. Medido en lugar de supuesto (`loopsim` con el nuevo `LOOPSIM_KALL`,
  tres plantas, cinco semillas cada una, algoritmos 10–13, con LTC 100 y 60):
  con la quinta parte de la ganancia correcta cada lazo fue 2,2–6,4× peor en sd
  de fase; con 4–5,7× la ganancia correcta el algoritmo 11 salió 3,6–6×
  *mejor*, el 13 entre 0,6× y 2,2× con picos de 100–250 ns, el 12 de tres a
  siete veces peor, y el 10 bien a 4× y con excursiones de 500–870 ns en dos
  pasadas de quince a 5,7×. Ninguno divergió. Y `spansim` mostró lo que cuesta
  la retención cuando `CT` no puede acertar: movida a REDUCED al arrancar, con
  `CT` fallando durante tres horas, la placa retenida se quedó en 3e-8 más de
  cinco horas y recorrió 570 µs de fase, mientras la misma placa dejada con los
  coeficientes de FULL se enganchó en 58 minutos. En el caso normal ambas
  variantes son idénticas — `CT` arranca enseguida y el lazo no trabaja
  mientras barre —, así que la retención solo importaba justo donde hacía daño.
  Los algoritmos 3–7 no los puede mover loopsim y no se midieron; la cabecera
  del módulo lo dice.

- **Subir la portadora del PWM simple de 16 bits a los 12,2 kHz del dither.**
  Permitiría subir con ella la frecuencia de corte del filtro — seis veces, con
  dos polos — y en una placa de rango reducido eso merece la pena. Solo que
  donde importa ya ocurre: con `GPSDO_PWM_DITHER` compilado, `dac_emit()` lleva
  la ruta simple por `pwm24_write(code24 & 0x00FFFF00)`, de modo que ambas
  rutas ya comparten una sola portadora de TIM4 a 12,2 kHz y conmutar entre
  ellas cambia únicamente la tabla. El `analogWrite()` a 2 kHz solo sobrevivía
  en la compilación sin dither — y esa es precisamente la configuración en la
  que el cambio sale mal, porque allí la anchura del propio PWM **es** toda la
  salida: 15,6 → 13 bits lleva el paso de 5,0e-11 a 3,0e-10 en una placa de
  3,3 V. Dirección equivocada. Anotado en el propio código, en
  `gpsdo_dac.cpp`, para que no se vuelva a proponer; `tools/carrier.py` tiene
  las cifras de ambas placas y de las tres portadoras, incluidas las líneas de
  6-18 Hz de la propia tabla de dither, que pasan a ser el caso limitante por
  encima de un corte de ~16 Hz y no se mueven cuando se mueve la portadora.

- **Armar el picDIV bajo los algoritmos 3–9 para mostrar dph ahí.** Casi todo
  funciona ya — `ltic_read_fast()` corre en cada pulso sea cual sea el
  algoritmo, y ambas rutas de visualización dependen de LC y no del lazo — así
  que la pregunta era sólo si armar el divisor y rearmarlo según la fase se
  escapa. La captura del 04.09 responde, y la respuesta es no.

  Enganchado en el algoritmo 13 y conmutado luego al 7: la fase salió de ±100 ns
  en diez minutos, llegó a **2,2 ns/s (2,2e-9)** mientras el LRN aún recogía y el
  PWM osciló 353 LSB, y después **se aparcó en +1085 ns y ahí se quedó**. En los
  últimos 27 minutos su deriva fue `+3,1e-13 ± 1,5e-12`: el algoritmo 7 mantiene
  la frecuencia magníficamente y no tiene mecanismo alguno para el desfase que un
  transitorio deja atrás.

  La cadencia no la fija, pues, la deriva: desde un aterrizaje fresco a 3e-13 la
  rampa duraría semanas. La fijan los **sucesos** — cada conmutación, reaprendizaje
  o perturbación puede gastar un tercio de la banda en minutos — y cada rearmado
  detiene la salida picPPS durante `PICDIV_ARM_MS` y la devuelve desplazada por el
  desfase de aterrizaje, que en esta placa es de −900…−1650 ns.

  Ése es el argumento que lo zanja: **la fase en la que se aparca un lazo
  puramente de frecuencia es un recuerdo del último sobresalto, no una propiedad
  del oscilador, y un monitor que se rearmara para mantenerla en pantalla la
  convertiría en un recuerdo del último armado.** Estaría cambiando la misma
  salida cuya fase dice informar. Bajo 10/11/13 eso se paga porque el lazo posee
  la fase; bajo 3–9 no la posee nadie.

  El valor diagnóstico es real y se obtiene sin nada de esto: engancha en 13,
  conmuta, registra y lee la pendiente. Costó 52 minutos y midió lo que ningún
  contador de esta placa puede — el error en régimen del algoritmo 7 está tres
  décadas por debajo del propio cuanto de la media de 1 ks, y al final de esa
  captura la media de 10 ks aún marcaba −0,0041 Hz porque arrastraba un
  transitorio de cuarenta minutos antes.

### Documentación
- Manual: nuevo bloque «Tres rutas, un nodo» en la sección Salida — cómo
  coexisten `PWM`/`DITH`/`EXT`, el comando único de 24 bits con la vista de
  16 bits, y la relación de los 18 bits del AD5680 con la trama SPI de 24 bits
  (`code18 = code24 × 262143 / 16777215`, escalado para que los coeficientes
  pasen entre rutas). A raíz de preguntas de compilación de Dan Wiering.
- Manual: `SPAN` en la referencia de comandos, `GPSDO_SPAN_SENSE` en la tabla
  de interruptores y un bloque «Dos spans, dos calibraciones» en la sección
  Salida. `tools/loopsim`: `LOOPSIM_KALL`, todo el conjunto derivado por `CT`
  a partir de una K errónea.
- Pestaña **Help** del tuner: `SPAN` y `SPAN CLR` (build 56), y en
  README_TUNER `SPAN` entre los comandos que describen la placa. El nombre nuevo
  en el ejemplo del rótulo del manual, en el esquema de la cabecera del TFT y en
  el ejemplo de la línea de estado del tuner.
- Manual y pestaña **Help** del tuner: `DV` conserva tres decimales (build
  57). La escritura `v1.07.57rt` en el ejemplo del rótulo del manual, en el
  esquema de la cabecera del TFT, en el ejemplo de la línea de estado del
  tuner y en los títulos de los documentos.

## [v1.06-rtos] — publicado 2026-09-05 (build 42)

Publicado como build 42. Las entradas llegaron aquí cuando estaban
medidas, no cuando estaban escritas.

### Añadido

- **Manuales: Apéndice D — el filtro de Kalman en palabras llanas; KC
  documentado (los tres idiomas).** Un apéndice nuevo sin fórmulas explica
  el algoritmo 13 por intuición: las tres creencias y sus lápices de
  incertidumbre, los dos testigos (detector y TIM2), KT-frente-a-KC como
  entendimiento-frente-a-manos, la maquinaria de escepticismo (puerta 4σ,
  prueba de confianza, silencio tras el arm, silencio del TIM2 tras
  reinicio), cómo se ve una buena noche y cuándo no tocar las perillas. La
  sección 4.6a describe ahora la ley de control separada (`fase/KC`,
  vigente tras el primer bloqueo), la R medida (~2,9 ns) con la estructura
  aparte de deriva del cero de ~2,6 ns/45 s, el ratio de adaptación y las
  marcas de agua de Q en KL, y los cuatro segundos deliberados de HOLD
  tras un arm.
- **`KC` — el horizonte del controlador, separado del del estimador.** Un solo
  número hacía dos trabajos en el algoritmo 13: el techo de Q `R/T³` fija a qué
  velocidad puede correr el **estimador**, y `x0/T` en la ley de control fija a
  qué velocidad el **controlador** anula un error de fase que ya conoce. La nota
  junto al comando `KT` decía con todas las letras que son cosas distintas, y a
  continuación afirmaba que separarlas «necesita Sg medida en el oscilador, lo
  que necesita una referencia que esta placa no tiene». Era falso. Necesita una
  segunda variable.

  **Lo que dijo la medida antes de que hubiera idea.** En la captura del 03.09
  14:17, estabilizada y en modo tiempo, la estimación del filtro correlacionaba
  con el detector con **r = 0,822 a un retardo de −1 s** — la cadencia de medida,
  es decir, sin retardo alguno — y al restar la estimación quedaban **2,52 ns**,
  que es el suelo blanco del detector con un 1 % de margen. Es decir,
  `dph = ph + ruido blanco`: el filtro **ve** todo el error de fase, 3,27 ns. Y
  ese error es lento — la media de `dph` en 100 s todavía tiene sd de **3,06 ns**,
  el 69 % de la amplitud sobrevive a un horizonte completo de promediado. Nada se
  estimaba mal. El controlador simplemente decidía no corregir lo que el
  estimador ya había encontrado.

  **Por qué la separación es gratis.** `x0` es una estimación, no una medida. Su
  propio error es `sqrt(P00)` ≈ 1,05 ns frente a una señal de 3,3 ns en esta
  placa, así que anularlo rápido **no amplifica el ruido blanco** — el filtro ya
  lo quitó. Solo `Q/R` decide cuánta de la mentira lenta del detector se cree, y
  `KC` no toca `Q/R`. Hay un segundo efecto en la misma dirección: la ley de
  control **apunta su propia corrección en el estado de frecuencia**, así que un
  horizonte que tolera un error de fase permanente durante 100 s sesga `x1`
  durante 100 s. Anular más rápido elimina ese sesgo, y por eso el seguimiento de
  *frecuencia* mejora tanto como la fase.

  **Medido**, planta nocturna reconstruida de la captura de 8 h del 03.09, ocho
  semillas, `KT = 100` en todo, `KC = 100` (el comportamiento anterior) frente a
  `KC = auto = KT/3 = 33 s`:

  | condición | phase sd | sd error de control | r | movimiento DAC | Q |
  |---|---|---|---|---|---|
  | detector limpio | 24,72 → **4,46** | 2,20 → **0,78** | 0,637 → 0,913 | 0,619 → 0,675 | sin cambio |
  | deriva 2,8 ns / 60 s *(esta placa)* | 15,06 → **4,01** | 1,56 → **0,59** | 0,759 → 0,945 | 0,680 → 0,862 | 9,4e-6 → 8,5e-6 |
  | deriva 8 ns / 60 s | 18,98 → **8,14** | 1,89 → **1,14** | 0,688 → 0,833 | 0,817 → 1,193 | sin cambio |
  | deriva 12 ns / 300 s | 23,35 → **12,24** | 2,15 → **1,47** | 0,655 → 0,764 | 0,756 → 1,042 | sin cambio |
  | arranque en frío desde el raíl | estabiliza 266 → **108 s** | mismos arms | | | |

  Mejor en ambas plantas, con cualquier nivel de deriva del detector y en la
  adquisición — incluido el caso de 12 ns, donde acortar `KT` medía *peor*, porque
  esa vía acelera también el estimador y es el estimador el que copia la mentira.
  Frente a acortar `KT` a 40 s, que alcanza la misma phase sd con el mismo
  movimiento del DAC, `KC = 33` deja **Q en 8,5e-06 en lugar de 1,64e-05** — la
  mitad de ruido de proceso, es decir, la mitad de disposición a seguir al
  detector — y deja intactos el promediado largo y el estado de envejecimiento
  que pagan el holdover.

  El valor por defecto es `KT/3` y no una constante, para que escale con el
  horizonte y no sea un número ajustado a un solo oscilador. La rodilla medida
  está en 20–30 s en una placa cuya deriva del detector tiene `tau ≈ 60 s`;
  `KT/3 = 33 s` cae ahí. `KC` acepta 10–10000 s, o 0 para automático, y advierte
  en ambos sentidos: por encima de ~60 s dice que el lazo tolera un error de fase
  permanente y lo apunta en el estado de frecuencia; por debajo de ~15 s, que la
  fase deja de mejorar mientras el DAC se mueve más. `KL` imprime el valor en
  vigor.

  El registro en flash crece de 12 a 14 bytes y su versión de 1 a 2. **Los
  registros de la versión 1 siguen cargándose** — rechazarlos habría sido dos
  líneas más corto y habría reiniciado en silencio el `KR`/`KQ`/`KT` del operador
  en la única actualización que no tenía por qué tocarlos.

### Corregido

- **La supresión era un ciclo demasiado corta, porque la cuenta empieza en la
  petición y la petición no es el pin (build 42).** Tres es el número de lecturas
  de raíl que una captura *muestra*. El lazo ve una más. `ltic_arm_picdiv()` sólo
  activa un bit de evento; la tarea de control lo recoge en su siguiente despertar
  y baja el pin, lo mantiene durante `PICDIV_ARM_MS` = 1001 ms — deliberadamente
  algo más de un segundo, para que la liberación caiga después del flanco en vez
  de competir con él — y el divisor se sincroniza entonces en el 1PPS siguiente.
  Sólo la rampa posterior a eso es una fase.

  El build 41 dejó pasar la cuarta lectura en sus dos armados:

  | armado en el ciclo | raíl en | el lazo consumió |
  |---|---|---|
  | A = 101 | A+2, A+3, A+4 | **1377,0 ns** |
  | A = 661 | A+3, A+4 | **1361,5 ns** |

  Fíjese dónde *empieza* el raíl: A+2 en uno, A+3 en el otro, porque el jitter
  está en el despertar de la tarea. Y dónde *termina*: **A+4 en ambos**, porque el
  final lo fijan la retención de 1001 ms y la resincronización, que son
  deterministas. Cuatro no es, por tanto, tres más un margen de seguridad: es el
  ciclo en el que el raíl realmente termina, dos veces.

  **Medido.** El simulador tampoco podía verlo, y por una razón que merece
  anotarse: su modelo de armado decrementaba el contador y aterrizaba la fase en
  la misma iteración, de modo que `ARMSETTLE=n` producía `n−1` ciclos de raíl y un
  modelo que pedía cuatro daba tres — exactamente lo que la supresión del build 41
  ya cubría, así que la fuga se reproducía como nada. Corregido ese desfase de uno
  y puesto el transitorio en los cuatro ciclos que el lazo del hardware ve de
  verdad, veinticuatro semillas sobre la planta nocturna:

  | | asentado mediana | asentado peor | armados peor | rechazos mediana |
  |---|---|---|---|---|
  | build 41 | 240 s | **2154 s** | 6 | 12 |
  | build 42 | **220 s** | **347 s** | 3 | **2** |

  La única lectura filtrada vale **+454 LSB** de corrección ordenada en el
  simulador — unos 430 en el hardware — y el lazo rechaza después las lecturas
  reales todo el tiempo que tarde la puerta en reabrirse alrededor de una
  estimación de fase a 2570 ns de la verdad.

  **Y el coste de pasarse por uno es ninguno.** Ejecutado contra un transitorio de
  tres ciclos, donde el build 42 suprime una lectura que no tenía por qué
  suprimir: asentado mediana 220 s en ambos casos, peor caso 300 s frente a
  297 s. Tres segundos en la peor de doce semillas. Quedarse corto por uno cuesta
  una orden de 454 LSB y, en una semilla de veinticuatro, la adquisición entera.

- **Una lectura tomada con el divisor parado no es una fase (build 41).**
  Armar el picDIV detiene su salida y espera al siguiente flanco de 1PPS. La
  rampa LTIC se sigue muestreando todo ese tiempo y, sin nada que la detenga,
  lee cerca de su parte alta. Esa lectura está en banda, cuantizada y lleva un
  nanosegundo de jitter: no hay en ella nada que la puerta de innovación o el
  filtro puedan objetar. Simplemente no es una fase. Seis armados en la captura
  nocturna del 03/04.09, los tres segundos posteriores a cada uno y el cuarto:

  | armado en | +1 | +2 | +3 | +4 |
  |---|---|---|---|---|
  | t+102 | 1425,4 | 1378,0 | 1378,0 | **−1453,4** |
  | t+445 | 1437,5 | 1381,0 | 1381,0 | **−947,1** |
  | t+510 | 1437,5 | 1381,0 | 1381,0 | **−1106,4** |
  | t+575 | 1437,5 | 1381,0 | 1381,0 | **−1740,9** |
  | t+1597 | 1444,7 | 1394,9 | 1397,0 | **−1326,9** |
  | t+2202 | −1357,5 | 1378,1 | 1380,3 | **−1320,8** |

  Los mismos tres números cada vez, porque es el raíl y no una medida — y
  después el aterrizaje, donde el modelo del armado dice que debe estar.

  **Lo que costó.** En el primer armado de esa captura el filtro acababa de
  reiniciarse, así que la puerta estaba abierta con `P00 = (range/2)²` y tomó
  las tres lecturas del raíl como fase. Ordenó **+1653 LSB en 105 s**. TIM2
  decía que la placa estaba dentro de **0,01 Hz** cuando el lazo empezó; estaba
  a **0,50 Hz** cuando el lazo terminó con ella — cincuenta veces la banda de la
  propia puerta de armado, puesta ahí por el lazo mismo. La fase cruzó entonces
  el detector a unos 100 ns/s, la rampa se fue al raíl y la prueba de confianza
  la condenó, con razón: no estaba siguiendo. Los tres armados siguientes no
  pudieron ayudar, porque un lazo condenado no dirige y por tanto no puede
  deshacer el error de frecuencia que sigue mandando el detector al raíl. Salió
  únicamente por la expiración de treinta minutos: **2373 s de holdover en una
  placa que estaba enganchada cuando se encendió.**

  La reparación es la que GLM-5.3 Max escribió un build antes para TIM2,
  aplicada a la otra medida por la misma razón: **ninguna lectura de fase
  durante tres segundos después de un armado.** `raw` falso es la descripción
  honesta — el detector no dijo nada, lo cual es cierto, y todo consumidor aguas
  abajo ya sabe qué hacer con eso. La captura del aterrizaje coge entonces la
  cuarta lectura, que es la que la puerta de armado quería desde el principio y
  no recibió ni una sola vez.

  **Medido.** El simulador no podía ver nada de esto, porque su armado
  aterrizaba al instante — el cuarto modelo halagador encontrado en ese fichero,
  tras el TIM2 perfecto, el voltaje de raíl equivocado y el aterrizaje en cero.
  Con el transitorio modelado a partir de la tabla anterior, veinticuatro
  semillas sobre la planta nocturna y la fase arrancando donde arrancó la
  captura:

  | | asentado mediana | asentado peor | armados peor | sd de fase peor | rechazos mediana |
  |---|---|---|---|---|---|
  | build 40 | 514 s | **nunca (28680 s)** | 51 | **9495 ns** | 89 |
  | build 41 | **218 s** | **297 s** | 2 | **0,55 ns** | 2 |

  Diez de las veinticuatro semillas no llegaron a adquirir antes del cambio;
  ninguna después. Fuera de la adquisición el cambio no es sólo pequeño sino
  **idéntico bit a bit** — las mismas cifras en todos sus dígitos en cinco
  semillas sin armado y en la planta del 26.08 — y el caso del detector
  congelado sigue terminando en condena (50 armados en ambos casos).

- **Un cuanto no es todo el ruido de la referencia (build 40).** El umbral
  cuántico añadido un build antes es correcto en su clase y corto en su
  magnitud. Medido sobre el mismo registro para el que se escribió: las
  ventanas inmediatamente anteriores al veredicto falso llevaban `|aexp|`
  hasta **83 ns** — dos cuantos y medio, porque el promedio que pasa la puerta
  bajó a −0,04 Hz. Con un umbral de 32 ns esa ventana sigue condenando: `amov`
  20,0 ns frente a `0,25·aexp` = 20,7. **El veredicto que ese umbral existe
  para impedir es precisamente el que deja pasar.**

  El umbral sale ahora de la propia dispersión medida de la referencia y no
  del paso con que se muestra. `Rf` es la varianza de `z_f` y el filtro ya la
  calcula para la actualización de TIM2; las treinta y dos lecturas de una
  ventana vienen de un boxcar de cien segundos y comparten casi todo su
  contenido, de modo que el ruido acumulado es `W·σ` y no `sqrt(W)·σ`. En esta
  placa son 32 × 2,9 = **93 ns**, que superan el evento de 83 ns en un doce
  por ciento y siguen a la antena en lugar de ser una constante.

  Es una prueba de una sigma, y a propósito: dos sigmas serían 186 ns y
  cegarían la comprobación del detector congelado, que es la razón de existir
  de toda esta prueba. El coste queda declarado — un detector congelado
  necesita ahora un desfase real de unos 0,03 Hz antes de que se le pueda
  condenar — y por debajo de eso no hay movimiento de fase que perder. El
  simulador calla sobre este cambio (estado estacionario 3,94 ns y dPWM 1,305
  en ambos casos), porque su TIM2 está limpio y `aexp` nunca se acerca a
  ninguno de los umbrales; es un fallo exclusivamente de hardware y la medida
  de arriba es su prueba.

- **La prueba de confianza condenaba detectores sanos por la cuantización
  del propio TIM2 (build 39).** El movimiento esperado de la ventana viene
  de `z_f = -100 x avg100`, cuyo promedio de 100 s avanza en cuantos de
  0,01 Hz: un cuanto de sesgo son 32 ns de "movimiento esperado" en una
  ventana de 32 s, por encima del umbral antiguo `4*sqrt(2R) ~ 16,5 ns`.
  Un oscilador aparcado junto a un borde de cuantización con GPS tranquilo
  abría la prueba con un fantasma, el lazo bloqueado no se movía y tres
  ventanas condenaban el detector: 30 minutos de HOLD con lecturas sanas
  dentro de banda (03.09 20:11; ya constaba el 02.09 10:59). El umbral
  cubre ahora un paso de la resolución de la propia referencia:
  `max(4*sqrt(2R), trust_ns, 100 * 0,01 Hz * KF_TRUST_W)`. El coste queda
  declarado: un detector congelado necesita un desfase real superior a un
  cuanto antes de que la prueba pueda verlo.
- **KC ya no actúa durante la adquisición (build 39).** Con el horizonte del
  controlador separado (KC = KT/3), un aterrizaje en frío a media banda
  ordenaba 1278/33 = 39 ns/s de anulado y el arranque recorría el limitador
  con seis rebotes contra los raíles y 116 rechazos. KC espera ahora un
  enganche unidireccional - la fase dentro de la banda de adquisición en
  una lectura que el filtro usa - y luego lo conserva; un reinicio `LA n`
  vuelve a ganárselo. El guardia del EMA de R y la paciencia del detector
  congelado siguen el horizonte vigente, así que ambos vuelven al
  comportamiento previo a la separación (KT) durante la adquisición.
- **La primera actualización de TIM2 tras un reset ya no se cree el
  transitorio de arranque (build 39).** `kf_reset()` siembra P11 muy abierto,
  así que la primera actualización daba a un promedio de 100 s caduco (aún
  con la corrección del oscilador hacia su frecuencia) una ganancia de ~0,9
  y escribía una frecuencia que la placa ya no tenía: f = -29513 ps/s un
  segundo después del arm del arranque del 03.09, deshecho por el limitador
  durante nueve minutos. Las actualizaciones de TIM2 se silencian durante
  el primer boxcar (100 s) tras un reset; la puerta de arm y la prueba de
  confianza leen `z_f` directamente y no se ven afectadas. Los arm solo
  ensanchan P00 y no disparan el silencio.
- **La media de innovación arrastró el enganche durante horas, y la adaptación de
  Q actuaba sobre ella.** Un armado deja la fase a mil nanosegundos, así que las
  innovaciones durante la adquisición son de ese orden y sus *cuadrados* un
  millón de veces el valor en régimen. `s_kf_ms_innov` es una EMA con constante
  0,001, así que necesita unas tres horas para olvidarlo. Reconstruida de la
  captura del 03.09 18:35 alcanzó **3,0e+05** y, 5100 s después en una ejecución
  tranquila desde t+446, seguía marcando **1,6e+03** frente a un valor real de
  **9,1**. El propio `KL` del firmware informó `ratio 31.55` en una ejecución
  cuyos últimos mil segundos miden **1,7**.

  No es un fallo de visualización. La adaptación *actúa* sobre esa razón, así que
  **Q era empujada a su techo durante horas tras cada arranque por innovaciones
  que pertenecían al enganche** — por eso casi todas las capturas de la historia
  de este proyecto mostraron `[at ceiling]`, y la única que no lo hizo fue la de
  ocho horas. Es la misma forma que el fallo de las marcas de agua dos builds
  antes, y se ocultó más tiempo porque el número que corrompe resulta verosímil.

  La EMA arranca ahora con `tracking`, en el mismo pestillo que las marcas de
  agua, y se **siembra con `S`** en vez de ponerse a cero: `S` es lo que un filtro
  consistente espera de `y²`, así que la adaptación abre en razón 1 y se mueve
  solo con evidencia recogida durante el seguimiento. Medido en todo el banco —
  régimen permanente, detector limpio, deriva de 8 ns, arranque en frío desde el
  raíl, arranque a −1300 ns — sin cambios más allá del ruido de semilla, porque
  el modelo de armado del simulador es más suave que el del hardware y su
  transitorio de adquisición nunca fue el problema.

- **El guarda que congela el estimador de R dividía por `KT` mientras el control
  pedía `x0/KC`.** El comentario del guarda lo ata a «exactamente lo que pedirá
  `u` más abajo»; desde la build 36 eso es `x0/KC`, así que dejado en `KT`
  subestimaba la velocidad de anulación ordenada en `KT/KC` = 3 con la división
  por defecto — un movimiento que puntuaba como 0,4 ns/s era en realidad 1,2 y
  debía congelar las EMA. El régimen permanente no se ve afectado porque `x0` es
  pequeño, pero cada transitorio de anulación alimentaba R y `ms_diff1` al triple
  del ritmo previsto, y `KC` hace esos transitorios tres veces más empinados.
  Encontrado por GLM-5.3 Max leyendo la build 36 contra ese comentario.

  Enviado sobre el argumento: el banco apenas lo ve (solo se mueve un arranque
  con error de frecuencia, rechazos 6 → 4), porque estas plantas contienen
  arranques en frío y no las recuperaciones de episodio que produce el GPS real.
  `tools/episode_r.py` mide la diferencia en hardware — cuánto sube R sobre su
  media previa al episodio — y la referencia de la build 35 es **mediana
  +0,074 ns, percentil 90 +0,143, peor +0,306** sobre dieciséis episodios.

  `patience` pasó con él a `KC`, porque su comentario nombra el control
  explícitamente. El `horiz` de la puerta de armado se queda en `KT` a propósito:
  pregunta cuánto arrastra la deriva a un aterrizaje antes de que el lazo tenga
  autoridad, que no es una pregunta de velocidad de anulación, y `KC` allí
  admitiría *más* armados.

- **La medida de fase y el voltímetro de servicio compartían un único ADC sin
  ningún enclavamiento, y el banco lo cazó primero por el lado inofensivo.**
  `PA1` (la rampa LTIC) es `ADC1_IN1` y `PIN_VCTL_ADC` (`PB1`) es `ADC1_IN9` —
  hay un solo ADC en esta pieza — y el `analogRead()` del core reconfigura el
  canal sobre un manejador compartido y no es reentrante. `ltic_read_fast()`
  corre desde la tarea despertada por el PPS; `ControlTask` lee Vctl/Vcc/Vdd cada
  200 ms. No había nada entre ambas.

  El síntoma visible fue cosmético y exacto. En la captura del 03.09 10:08 el
  Vctl mostrado cayó de 1,800 V a **1,620 V** siete veces, unos dos segundos cada
  vez, con el PWM sin cambios. Vctl es una **media móvil de diez muestras**, así
  que una conversión que devuelve cero la baja exactamente una décima:
  1,800 × 0,9 = 1,620, coincidiendo en cuatro cifras, siete veces. Ese valor
  alimenta solo las pantallas, de modo que nada se gobernó con él — pero es una
  medida directa de una conversión destruida por la otra tarea, y la misma
  colisión por el otro lado destruye una **fase**.

  Había una segunda razón, independiente, para que la lectura fuera atómica: los
  **50 µs son un plazo, no un retardo.** La rampa decae con una constante de fuga
  de ~5 ms, así que un cambio de tarea que retrase la lectura 1 ms la sitúa un
  20 % más abajo — un 20 % de error de fase sin ningún signo externo.

  Ambos quedan cerrados suspendiendo el planificador alrededor de cada acceso al
  ADC: todo el bloque de asentamiento más dieciséis conversiones de
  `ltic_read_fast()` (~350 µs) y las tres conversiones de `ControlTask` (~60 µs),
  más los dos refrescos de calibración y la lectura desechable del arranque.
  **Las interrupciones siguen habilitadas** — la captura del PPS, los
  temporizadores y SysTick quedan intactos — así que nada de la ruta temporal
  cambia; solo se excluyen otras *tareas*.

  Se consideró un mutex y se descartó. El único timeout correcto del lado de la
  fase es cero, porque no puede esperar; y una toma con timeout cero que falla
  deja a elegir entre competir igualmente o descartar una medida de fase, y
  ninguna de las dos es una mejora. Suspender el planificador hace que ceda el
  lado barato ante el plazo, que es el sentido correcto.

  La misma captura traía también el aspecto que tiene la colisión por el lado de
  la fase: un segundo perdido en el registro (03:18:24 → 03:18:26), CPU al 38 %
  en la muestra siguiente y una única lectura del detector de **+1369,1 ns** —
  una rampa completa, es decir, una lectura servida contra el flanco de
  referencia equivocado. La puerta del LTIC debería haberla retenido (el salto es
  de 1364 cuentas frente a un umbral de 743) y no lo hizo, porque su rama de
  segunda oportunidad acepta una lectura que coincide con la previamente
  rechazada — y una tarea hambrienta más allá de un límite de PPS produce
  exactamente ese par coincidente. La puerta de innovación del algoritmo 13 la
  atrapó igualmente: `rej` pasó de 135 a 136 y la estimación de fase no se movió
  de −3,7 ns. La defensa en profundidad funcionó; la capa que debía detenerlo, no.

  No hace falta telemetría nueva para confirmar la reparación. Si funcionó, los
  hundimientos de Vctl ×0,9 dejan de aparecer.

- **El `KL` de una noche informó `Q since start: 5.022e-06 .. 4.982e-05` y
  ninguno de los dos números significaba lo que las condiciones de aprobación
  necesitaban.** Las marcas de agua añadidas una build antes — para que un solo
  volcado al final de una ejecución desatendida respondiera «¿superó Q su techo?»
  y «¿descendió en los tramos tranquilos?» — abarcaban toda la ejecución, y
  durante el enganche `tracking` es falso, el techo no está en vigor y se aplica
  en su lugar el raíl ancho `q_seed·1e3`. La marca alta era por tanto seis veces
  el techo de seguimiento, del todo legal, e ilegible tanto como excursión como
  como ausencia de ella. Una repetición offline de las horas estabilizadas situó
  el rango real en `6,4e-06 .. 1,2e-05`. Las marcas empiezan ahora en el primer
  segundo de seguimiento y no se reinician después: una pérdida momentánea de
  seguimiento es parte de la noche, no una noche nueva. `KL` dice en consecuencia
  `Q while tracking`.

  Vale la pena nombrar lo ocurrido y no solo corregirlo: el diagnóstico añadido
  para que un raíl no quedara sin informar resultó él mismo ilegible en su primera
  noche, del mismo modo y por la misma razón. Dos builds antes, la línea
  `[at ceiling]` ocultaba el suelo; aquí las marcas de agua ocultaron el régimen.

- **La adaptación de Q restaba la R equivocada, y las dos EMA de ruido tenían
  nombres tan parecidos que un análisis escrito de este filtro las leyó al
  revés.** `R` es deliberadamente la media cuadrática del **retardo 16** — lleva
  tanto el ruido blanco del detector como su deriva lenta, de modo que la puerta
  de innovación y la ganancia de Kalman traten al detector según lo que vale en el
  horizonte sobre el que gobierna el lazo. Esa derivación está documentada en su
  sitio y se midió: bajar allí al suelo blanco es lo que descartó el 11% de las
  lecturas en el banco del 29.08 y, en la corrida del 27/28.08, metió la deriva
  del detector dentro del oscilador.

  Es correcta para la puerta y correcta para la ganancia. Era incorrecta para la
  tercera tarea que a R se le había dado sin decirlo. Una innovación con horizonte
  de predicción de **un segundo** solo puede llevar el suelo blanco más lo que el
  filtro no haya seguido — unos 6,4 ns² en esta placa — así que nunca alcanza los
  8,45 ns² que informa el estimador de retardo 16. `Pobs = ms_innov - R` es por
  tanto negativa con GPS tranquilo por pura aritmética, y la adaptación estaba
  privada de información por construcción, no por accidente. La retención añadida
  en la build 30 lo hizo sobrevivible; no lo hizo informativo.

  Referida en cambio al suelo del retardo 1, la aritmética cierra:
  `E[y²] = P00 + σ_white²`, así que `Pobs` estima la `P00` verdadera y `Ppred` es
  la del propio filtro — una prueba de consistencia de covarianza que Q sí puede
  mover, porque `P00` es exactamente la palanca de Q. La puerta y las ganancias
  conservan la `R` del retardo 16 y todas las protecciones allí documentadas.

  Con ello se fue también la ley bang-bang. `×1,02` por encima de razón 1,2 y
  `×0,98` por debajo de 0,8 no tiene punto fijo, solo dos bordes de banda muerta
  entre los que oscilar, y es violentamente asimétrica en el tiempo: con razón
  1,25 compone **×2,7 por minuto**, mientras que volver abajo exige razón inferior
  a 0,8, lo que no puede ocurrir hasta que P ya haya crecido. Ahora es una
  aproximación estocástica multiplicativa, `Q *= 1 + κ(razón − 1)` con `κ = 0,001`
  igualado a la EMA de innovación y el paso recortado a ±0,02 para que el peor
  caso no sea más rápido que antes. Punto fijo exactamente en razón 1, simétrico,
  y esa misma razón 1,25 hace que Q crezca un factor e en **una hora en lugar de
  un minuto** — un episodio de GPS no puede trinquetearla. La adaptación además se
  aparta diez minutos tras cada armado del picDIV y mientras la puerta rechaza por
  encima del 5%, con el mismo criterio que el guarda `moving` que ya tenía el
  estimador de R.

  Como la EMA del retardo 1 fija ahora la referencia de la adaptación y no solo
  alimenta `Sf`, su entrada se **winsoriza**: se recorta el cuadrado de la
  diferencia en lugar de descartar la muestra, de modo que una cola gaussiana
  apenas se toca mientras un salto de GPS de 20 ns queda acotado. El recorte es
  **9×** la media cuadrática corriente, no el 3× que parece natural — la EMA
  guarda `0,5·d1²`, cuya media es `σ²`, mientras que `d1` tiene desviación
  `√2·σ`, así que recortar en `m·σ²` recorta `|d1|` en `√m` desviaciones. Con
  `m = 3` eso es 1,73 σ: actúa sobre el **8,4%** de las muestras y sesga el suelo
  **un 14% a la baja** (medido sobre 400 000 sorteos gaussianos) — justo sobre la
  magnitud que este cambio existe para medir bien. Con `m = 9` es el 3 σ
  pretendido: 0,27% de las muestras, 0,5% de sesgo.

  **Medido**, antes contra después, doce semillas de ruido por condición. Con una
  deriva del detector ajustada a la de esta placa (5 ns / 300 s), phase sd
  **27,4 -> 19,3 ns** de media y **44,6 -> 25,3** en el peor caso, sd del error de
  control 2,13 -> 1,58 LSB, movimiento del DAC sin cambios. Con 8 ns de deriva,
  **21,2 -> 17,5** de media y **35,4 -> 21,3** el peor. Con un error de frecuencia
  de 200 LSB: media 29,8 -> 28,0, peor **51,3 -> 34,9**. La adquisición — ocho
  arranques en frío desde el raíl en dos horizontes y un arranque a -1300 ns — no
  cambia. Dos condiciones salen peor: un detector perfectamente limpio (media
  23,1 -> 24,6, aunque el peor caso mejora 33,7 -> 31,3) y una deriva de 12 ns, vez
  y media lo que esta placa muestra (17,0 -> 18,6). Es la forma esperada del
  compromiso: el cambio deja subir a Q para cubrir la deriva que la `R` del
  retardo 16 mantenía fuera de la ganancia, lo cual es correcto hasta el punto en
  que la deriva es tan grande que pide un estado propio.

  Y las EMA se renombran. `s_kf_ms_diff` es ahora `s_kf_ms_diff16`, con el retardo
  en el nombre y un comentario en la declaración, porque leer el par al revés es
  lo que convirtió una decisión de diseño documentada en un fantasmal «error del
  30% en R» y costó un día.

  El diagnóstico y ambas reparaciones son de **GLM-5.3 Max**, a partir de una
  lectura independiente de la captura de cuatro horas del 02.09; las dos
  constantes de arriba son las correcciones de este proyecto a ellas.

- **El ruido de proceso del algoritmo 13 no se adaptó ni una sola vez — siempre
  estuvo apoyado contra un raíl, y uno de los dos raíles era invisible en
  `KL`.** Tres capturas de una misma placa, 02.09, en tres horizontes:

  | KT | Q en uso | qué raíl |
  |---|---|---|
  | 100 s | 7,777e-06 | `R/T^3` — el techo |
  | 40 s | 9,936e-08 | `q_seed/1000` — el suelo |
  | 20 s | 7,949e-07 | `q_seed/1000` — el suelo |

  Cada valor coincide con su raíl en cuatro cifras significativas. `KL` solo
  nombraba el techo, así que dos de las tres ejecuciones parecían una adaptación
  sana.

  Dos fallos que se ocultaban mutuamente. Primero, el suelo era `q_seed/1000` y
  `q_seed` es `r_seed/T^3` — **la misma T que el techo**. Ambos raíles se movían
  juntos, así que cambiar KT deslizaba una ventana fija de mil veces arriba y
  abajo en lugar de dar más margen a la adaptación. El barrido de KT que esas
  capturas debían medir estaba midiendo dónde caía un raíl: KT 40 salió *peor*
  que KT 100 (constante de tiempo ajustada 91 s frente a 40–65 s) porque Q cayó
  78x cuando el suelo se movió bajo ella y la propia `(R/Q)^(1/3)` del estimador
  se fue a 462 s. Un horizonte más corto produjo un lazo más lento.

  Segundo, la adaptación comparaba la media cuadrática de la innovación con `S`,
  y `S = HPH' + R`. `S` nunca puede bajar de `R`, así que cuando las innovaciones
  salen menores que R sola la razón queda atascada por debajo de 0,8 haga lo que
  haga Q, y el decaimiento de 0,98 por segundo corre hasta chocar con algo. **No
  hay punto fijo inferior.** Se le pedía a la adaptación reparar un error de R
  encogiendo Q, cosa que Q no puede hacer — y en esta placa, desde que se
  corrigió el emparejamiento del diente de sierra, las innovaciones *son* menores
  que R: la R medida es 2,9–3,0 ns mientras un ajuste de la función de estructura
  de esas mismas capturas sitúa la parte blanca en 2,35–2,65. La razón se queda
  cerca de 0,77. Con KT 100 midió 0,83 y Q se congeló en el techo donde la había
  dejado una subida anterior; con KT 40 midió 0,77 y Q bajó hasta el suelo. Un
  cambio del cuatro por ciento en R volcaba el lazo entre dos fallos opuestos.

  El suelo es ahora un raíl **numérico** sin T — el valor que da la misma fórmula
  con el horizonte más largo que el firmware acepta y un detector en su límite de
  cuantización; unos 1e-12 en esta placa, seis décadas por debajo de la semilla —
  de modo que mantiene la recursión lejos de cero sin participar en la respuesta.
  El techo conserva su T, porque «no corras más rápido que el horizonte que te
  dieron» es justo lo que significa KT. Y la adaptación resta ahora R a ambos
  lados y compara `HPH'` predicho contra `HPH'` implícito: cuando el implícito es
  negativo, las innovaciones no dicen nada sobre Q, así que Q se **mantiene**,
  `KL` lo indica y señala a R. `KL` nombra además el suelo y el estado retenido.

  **Medido**, antes contra después, mismo árbol, una condición cada vez. Régimen
  permanente con una deriva del detector ajustada a la medida: con KT 100 phase
  sd **42,1 -> 31,6 ns**, sd del error de control **3,17 -> 2,56 LSB**,
  correlación con el control verdadero requerido **0,046 -> 0,319**, movimiento
  del DAC sin cambios; con KT 40 Q abandona el suelo (**1,2e-07 -> 2,9e-05**) y
  phase sd pasa de 6,00 a 5,06. Con detector limpio y KT 100 sobre doce semillas,
  media **24,26 -> 23,12** y peor caso **53,42 -> 33,73**. Con 12 ns de deriva
  lenta del detector, **20,8/29,2 -> 16,5/20,4**. Todos los casos de adquisición
  — ocho arranques en frío desde el raíl en cada uno de los tres horizontes, un
  arranque a -1300 ns, un detector congelado dentro y fuera de la banda — salen
  **idénticos bit a bit**, que es lo que debe ocurrir: la adaptación se aparta
  durante el enganche y este cambio queda por completo en la parte que sigue.

  La reparación que proponía el comentario anterior de este archivo — sembrar Q a
  partir de una medida en TIM2 de la deriva de frecuencia del oscilador — se
  comprobó y no es posible: un contador entero de un segundo cuantiza a 29 ns/s y
  una media de cien segundos a 2,9, frente a una deriva del orden de 1e-2 ns/s.
  Es el punto 4 de `doc/AUDIT_algo13_model_gaps.md`, ya cerrado allí como no
  medible. La semilla nunca fue el problema; el problema era el suelo.

- **El lazo podía resincronizar el divisor mientras el detector informaba una
  fase perfectamente buena, perdiendo con ello casi toda la banda de
  adquisición.** La prueba de arm preguntaba por `!have`, y `have` es
  `raw && trust` — dos fallos distintos reducidos a una sola pregunta. Un
  detector EN EL RAÍL (`raw` falso) no dice nada y resincronizar el picDIV es la
  única reparación que existe. Uno DESCONFIADO (`raw` cierto, `trust` falso)
  sigue informando una fase, y si esa fase está dentro de la banda, armar no
  repara nada: descarta una lectura utilizable y aterriza entre -900 y -1650 ns.

  En la captura del 02.09 10:59 ocurrió exactamente eso. En t+593 s el detector
  leía **-53 ns** con `Vphase 2.041 V` — sano por cualquier medida — pero la
  prueba de confianza lo había descartado ocho segundos antes y el lazo estaba en
  holdover. La rama contó sus cinco segundos y armó. La fase se fue a
  **-1222 ns** y la vuelta costó otros setecientos segundos: tres arms y
  **1317 s** hasta estabilizar, frente a un arm y **309 s** la noche anterior en
  la misma placa.

  La rama ahora arma solo cuando no hay nada que perder: ninguna lectura válida,
  o una válida ya fuera de la banda, que es el caso congelado donde
  resincronizar *sí* es la reparación. **Medido** contra el mismo árbol con esa
  única condición retirada: ocho arranques en frío desde el raíl, régimen
  permanente, una deriva del detector de 12 ns/300 s, un desplazamiento inicial
  de -1300 ns y un error de frecuencia de 200 LSB salen idénticos bit a bit, y un
  detector congelado fuera de la banda sigue armando catorce veces. Solo cambia
  el detector congelado *dentro* de la banda — catorce arms pasan a cero — que es
  el caso para el que la corrección existe.

- **La medida de TIM2 estaba retrasada y sobrevalorada; corregir ambas cosas
  redujo a la mitad el tiempo de adquisición.** Dos fallos en el mismo sitio, y
  `loopsim.cpp` venía describiendo el segundo — sobre su propio modelo de planta —
  desde el 26.08 sin que nadie se lo contara al filtro.

  `Rf` se estimaba de las diferencias entre lecturas contiguas de `avg100`. Son
  medias móviles que comparten 99 de sus 100 muestras, así que su diferencia es
  una centésima del ruido de una muestra y el estimador salía dos órdenes de
  magnitud demasiado pequeño: el suelo `Rf >= 1` hacía todo el trabajo, y 1
  (ns/s)² es de por sí unas ocho veces demasiado optimista. Ahora se construye a
  partir de la dispersión medida del contador de UN SEGUNDO dividida por el número
  de muestras que contiene la media en uso: sin constantes, y un PPS más ruidoso o
  una antena peor aparecen ahí directamente.

  Y una media móvil de cien segundos no es una medida de la frecuencia AHORA:
  queda unos cincuenta segundos por detrás, que es justo cuando la frecuencia era
  distinta si el lazo estaba corrigiendo. El lazo contabiliza cada corrección que
  hace, así que conoce el cambio ordenado en esa ventana: la medida se predice
  ahora como `x1 - du/2` en vez de `x1`. Una corrección, no una inflación, porque
  el número se conoce y no solo se acota.

  **Medido** sobre dieciséis arranques en frío con el detector contra el raíl
  (cuatro desplazamientos de frecuencia, cuatro semillas): tiempo medio hasta
  asentarse **1802 -> 923 s**, peor caso **4615 -> 2727 s**, con muchos menos
  armados del picDIV. El seguimiento con detector congelado mejora seis veces
  (track sd 978 -> 169 LSB). El régimen permanente queda igual. Es el punto 3 de
  `doc/AUDIT_algo13_model_gaps.md`, que iba tercero de cinco y resultó ser la
  mayor mejora individual de todos.

- **El algoritmo 13 podía no engancharse en absoluto, y el simulador no podía
  verlo porque su modelo del picDIV era complaciente.** La captura del 01.09
  21:00 nunca enganchó: once minutos, cuatro armados, 460 s de holdover, 94 s de
  rechazos en la compuerta, once segundos de operación normal. `Sf` no tuvo nada
  que ver: `R` nunca salió de su semilla, así que `Sf` fue idénticamente cero
  toda la ejecución.

  **Dónde aterriza realmente un armado.** Siete armados en las tres capturas del
  01.09, fase leída en el segundo siguiente a cada uno: `-1554 -1431 -899`
  (21:00), `-1641 -1441 -943` (17:12), `-927` (10:49, la única ejecución que
  luego funcionó). Todos negativos, ninguno cerca de cero, de -900 a -1650 ns
  frente a una banda de ±1500. El simulador modelaba el aterrizaje como
  `gauss(300)` — unos cientos de nanosegundos a cada lado de cero — así que todo
  armado simulado se recuperaba y toda prueba de adquisición pasaba. Es el tercer
  modelo complaciente hallado en `loopsim.cpp`, tras el TIM2 perfecto y la
  tensión de raíl equivocada. Ahora aterriza donde aterriza el hardware, y puede
  volver a irse al raíl después, algo que el banco tampoco modelaba nunca.
  `LOOPSIM_ARMOFS` / `LOOPSIM_ARMSD` sobrescriben ambos números.

  **Por qué la compuerta antigua no podía funcionar.** Solo pedía que el error de
  frecuencia no llevara la fase a través de media banda durante los 60 s de
  espera — `arm_hz = range/(2·100·60)` = 0,25 Hz — lo que gasta todo el
  presupuesto en deriva y no deja nada para el desplazamiento del aterrizaje, y
  ese desplazamiento resulta ser la mayor parte de la banda. Los armados de las
  21:00 pasaron esa compuerta a +0,24 y +0,17 Hz: 24 y 17 ns de fase por segundo,
  bastante para sacar de la rampa un aterrizaje de -1450 en segundos. La
  compuerta pregunta ahora lo que importa — *dado dónde aterriza este divisor,
  ¿seguirá siendo legible la fase dentro de un horizonte?* — con el aterrizaje
  medido del último armado y la deriva de TIM2, de modo que ninguno de los dos
  términos es una constante que haya que adivinar. También deja de rechazar un
  error de frecuencia grande que casualmente empuja la fase de vuelta al centro.
  Un escape tras diez horizontes a ciegas evita que una compuerta capaz de
  rechazar para siempre lo haga.

  **Y el filtro trataba su propio actuador como exacto.** `s_kf_x1 +=
  polarity*applied/lsb_per_ns` entrega la corrección al filtro como un hecho, sin
  covarianza asociada, y `lsb_per_ns` viene de `CT`, que es una medida como
  cualquier otra. Un error de unos pocos por ciento se acumula ahí en `x1` y nada
  lo devuelve nunca — y ese sesgo tiene un hogar estable, porque
  `u = -(x1 + x0/T)` no manda exactamente nada siempre que `x1 = -x0/T`. El lazo
  aparca en un desplazamiento de fase constante, las innovaciones se van a cero y
  ninguna medida contradice nada. Visto en el simulador aparcado en -100 ns
  durante 1500 s con `x1` = +1,0 ns/s — un error de 0,01 Hz, exactamente la
  resolución de TIM2, así que la segunda medida tampoco lo ve — y en hardware
  como la ejecución del 01.09 que tardó 3600 s en bajar de 21 a 7,5 ns mientras
  informaba "ya anulando" (TODO 80), y como todo desplazamiento permanente que
  este lazo ha mostrado. Un cinco por ciento de la corrección aplicada, al
  cuadrado, va ahora a `P11`: el filtro conserva bastante duda sobre su propia
  frecuencia como para que la medida de fase pueda tirar de ella.

  **Medido**, dieciséis arranques en frío con el detector contra el raíl (cuatro
  desplazamientos de frecuencia, cuatro semillas), sobre el modelo honesto de
  armado: tiempo medio hasta asentarse **2316 -> 1802 s**, peor caso **7127 ->
  4615 s**, y muchos menos armados en todos los casos que cambiaron. El lazo ya
  enganchado queda igual hasta dos decimales en todas las cifras de régimen
  permanente, en dos plantas, cinco semillas y tres niveles de deriva del
  detector: ambas reparaciones son inertes una vez que el lazo entra.

  `loopsim` informa ahora del **tiempo hasta asentarse**, que es la métrica que
  los cambios de adquisición mueven realmente; la sd de fase de una ejecución
  entera puntúa igual a un lazo que arma pronto y mal que a uno que espera y arma
  bien.


- **El algoritmo 13 corría con medio modelo de reloj, y esa mitad era el
  trinquete.** El modelo de reloj de dos estados que usa todo texto de metrología
  de tiempo lleva *dos* densidades de ruido de proceso: `Sf`, el ruido blanco de
  frecuencia (`h0`), que aparece como un paseo aleatorio en fase, y `Sg`, el
  paseo aleatorio de frecuencia (`h_-2`):

  ```
         | Sf*t + Sg*t^3/3   Sg*t^2/2 |
    Q =  |                            |
         |    Sg*t^2/2        Sg*t    |
  ```

  Este filtro inyectaba `Q/3`, `Q/2`, `Q`, que con `t` = 1 s son exactamente los
  tres términos de `Sg`, con **`Sf` idénticamente cero** — no un ajuste puesto a
  cero: no tenía nombre y nada lo medía. La consecuencia es toda la historia de
  la última semana. Sin `Sf`, la única manera de explicar *"la fase se movió este
  segundo más de lo que predije"* es subir `Sg`, es decir, concluir que la
  FRECUENCIA DEL OSCILADOR está derivando rápido. Ruido de fase de corto plazo,
  un cero de detector que deriva, una lectura de contador retrasada: todo se
  contabilizaba como paseo aleatorio de frecuencia, lo que sube `K1`, la ganancia
  que escribe el estado de frecuencia, que es lo que el DAC sigue. El trinquete
  de `Q` no era un fallo de la adaptación. Era la adaptación haciendo lo único
  que el modelo le dejaba.

  **Medir `Sf` requiere dos retardos, y el segundo es casi gratis.** Con un
  retardo de `k` segundos las diferencias de fase llevan
  `0,5*E[dp^2] = sigma_R^2 + Sf*k/2`: ruido blanco, que no crece con `k`, más un
  paseo, que sí. El historial del estimador de `R` a retardo 16 ya estaba ahí; un
  estimador a retardo 1 junto a él separa ambos. Es la misma división
  `floor` / `slow` que `tools/logab.py` lleva imprimiendo desde el principio y
  que al filtro nunca se le dio.

  **`Sf` se mide, no se adapta**, así que a diferencia de `Sg` no puede
  atrincherarse: ese era el objetivo.

  La primera versión recortaba la diferencia en cero y estaba mal, de un modo que
  merece registrarse: ambos estimadores son EMAs con `alpha` = 0,002 de una
  gaussiana al cuadrado, así que cada uno lleva un 4,5% de error estándar y su
  diferencia un 6,3%, y recortar en cero una cantidad con signo y ruido la
  rectifica en un sesgo positivo de unas 0,4 sigma. Con un detector simulado
  perfectamente blanco, donde la respuesta honesta es cero, `Sf` salió 1,5e-2
  ns²/s — casi exactamente el sesgo predicho — y costó un 60% en sd de fase y un
  factor dos en ADEV a tau 1024, porque una `Sf` ficticia explica las
  innovaciones, la adaptación entonces mata de hambre a `Sg`, y `Sg` es lo que
  permite al filtro seguir un oscilador que deriva. Ahora la diferencia debe
  superar dos sigmas de su propio ruido (0,126 de la estimación) antes de contar
  como medida, y ese umbral se deriva de la constante de la EMA, no se elige.

  **Medido**, dos plantas, cinco semillas. Con detector limpio, donde `Sf` lee
  correctamente cero, todo queda igual; los casos de detector contra el raíl,
  congelado, arranque en frío y barrido de `KT` quedan idénticos hasta el último
  dígito. Con 12 ns de deriva del cero del detector — la condición en que
  realmente están ambas placas, `R` 6,3 ns de los cuales unos 5,9 ns son deriva —
  el ADEV a tau corto mejora **1,7x** (3,11e-11 -> 1,81e-11 en tau 16) y el lazo
  sigue la trayectoria real del oscilador bastante mejor (track sd 1,26 -> 1,14
  LSB, correlación aplicado-requerido 0,913 -> 0,928; en la segunda planta 1,29
  -> 1,15 y 0,461 -> 0,529). Los costes: un 33% más de movimiento del DAC — aún
  un orden de magnitud por debajo del punto de partida, y es movimiento útil,
  ya que el ADEV a tau corto mejoró con él — y alrededor de un 8% en ADEV a tau
  1024.

  `KL` imprime `Sf` junto a `R` y `Q`. Cero ahí significa que los dos retardos
  coinciden, que con un detector limpio es la respuesta correcta.

  Este es el punto 1 de `doc/AUDIT_algo13_model_gaps.md`. Los puntos 2 a 4 — el
  cero del detector como estado, la medida de TIM2 retrasada y sobrevalorada, y
  un `KT` que los datos referidos a rubidio dicen que es de cinco a diez veces
  demasiado corto — siguen abiertos, y `KT` todavía no puede subirse mientras la
  semilla de `Sg` escale como `1/KT^3`.


- **El techo de `Q` se aparta durante la adquisición, porque si no era más
  estrecho justo cuando el filtro necesitaba margen.** `R` arranca *en* su
  semilla (`kf_reset` siembra el estimador de diferencias con `r_seed`) y
  `q_seed` es `r_seed/KT³`, así que en el primer segundo `R/KT³` **es** `q_seed`:
  el techo nuevo caía sobre la semilla y no dejaba a la adaptación ningún margen
  hacia arriba hasta que `R` estuviera medida. Y la adquisición es justo donde
  una `Q` amplia se gana el sueldo: una fase a mil nanosegundos necesita un
  filtro que pueda moverse.

  Lo sacó a la luz la captura del 01.09 17:12: un armado del picDIV dejó la fase
  en -2124 ns, fuera de la banda del detector, y la ejecución necesitó cinco
  armados, 897 segundos contra el raíl y 3300 s para asentarse, descartando por
  el camino hasta el **70% de las lecturas** en la compuerta de innovación,
  frente a un armado y 900 s en la ejecución anterior. El simulador no reproduce
  ese arranque (allí el armado cae limpio), así que cuánto fue esto y cuánto la
  tirada de dados del propio armado queda sin resolver; un techo que se derrumba
  sobre la semilla en el arranque está mal de todos modos.

  La cota del horizonte se aplica ahora solo mientras el lazo sigue: la fase
  dentro de la banda de adquisición **y** una `R` con al menos una constante de
  tiempo de EMA de medida real detrás. Hasta que se cumplan ambas, la adaptación
  corre contra el raíl de seguridad amplio, como antes. No se pierde nada: el
  trinquete que esta cota existe para frenar es un fallo de régimen permanente y
  necesita horas de seguimiento tranquilo para desarrollarse. El régimen
  permanente queda igual hasta el último dígito en dos plantas, cinco semillas y
  tres niveles de deriva del detector; el caso del detector congelado mejora
  mucho (sd de fase 347k -> 55k ns, frecuencia final -0,50 -> +0,31 Hz, rechazos
  del 11,2% al 0,8%).

  Apartarse no es soltar, y la primera versión de esto se equivocó: con el techo
  estrecho suspendido y ninguno incondicional detrás, un trinquete de 1,02 por
  segundo alcanzó `Q` = 5,4e+18 en menos de dos horas en la planta del detector
  congelado — el lazo nunca lee "siguiendo", así que la única cota que queda debe
  ser incondicional. El raíl amplio se aplica ahora en ambas ramas.


- **La lectura de CPU en la cabecera del TFT vuelve al eje central de la barra.**
  La arreglo del `%` recortado la había desplazado: el campo se centraba en el
  hueco entre el nombre del programa y el *relleno* que reserva el reloj LMT, y
  `HDR_LMT_PAD` es mucho más ancho que los glifos del reloj, así que toda la
  cadena quedaba unos 23 px a la izquierda del centro en el panel de 480. El
  relleno nunca fue el obstáculo: ambas rutas de dibujo pintan la CPU en último
  lugar, así que nada puede borrarla después, y lo único que no debe tocar son
  los glifos reales del reloj. Medido contra ellos, el espacio libre es simétrico
  (el nombre del programa y el reloj tienen dieciséis caracteres cada uno), de
  modo que el eje central cabe con unos 30 px de margen a cada lado y ahí vuelve.
  La banda de borrado se dimensiona ahora según la lectura más ancha posible
  (`CPU 100%`) y no según todo el hueco — dimensionarla al hueco fue lo que sacó
  el texto del centro. El centro se usa solo cuando las anchuras medidas dicen
  que cabe; si no, queda el centro del hueco como respaldo, y si ni eso alcanza
  no se dibuja nada, así que ninguna combinación de fuentes y paneles puede
  devolver el recorte.


- **`KL` ahora lo dice cuando `KQ` está fijada.** La línea de cabecera ya las
  distinguía omitiendo `(adapt)` tras el valor, y no bastó. La captura del 01.09
  mostró el lazo moviendo el DAC seis veces menos que la semana anterior, lo que
  se leía como el nuevo techo de la adaptación de `Q` haciendo su trabajo — y no
  lo era: `KQ` había quedado fijada en la semilla en un experimento anterior y
  se recuperaba del anillo de flash en cada arranque, así que la adaptación no
  había corrido en absoluto. Un ajuste que sobrevive a los reinicios y cambia el
  significado de todas las demás cifras del informe necesita una línea propia, y
  ya la tiene.

- **El algoritmo 13 sobreactuaba: `Q` subía como un trinquete con el ruido
  correlacionado del detector hasta que el filtro era cinco veces más rápido que
  su propio horizonte.** El banco venía mostrando el lazo moviendo el DAC 1,80
  LSB por segundo frente a los 0,49 del algoritmo 11 esa misma noche, y sin
  mejor fase a cambio — y separado en componente rápida y lenta resultó ser
  temblor segundo a segundo, 3,7x, no deriva lenta.

  La causa está en la adaptación de `Q`, y es un trinquete de un solo sentido.
  El filtro sube `Q` siempre que sus innovaciones salen mayores de lo que la
  covarianza predijo. Cuando el error del detector está *correlacionado* — un
  cero que deriva en minutos — salen mayores por una razón ajena al oscilador,
  así que `Q` trepa a 1,02 por segundo hasta que `P` y `S` crecen lo bastante
  para explicarlas. Se detiene, pero alto: `KL` el 30.08 leía `Q=1.238e-03`
  frente a una semilla de `6.36e-06`. 195x en `Q` son `sqrt(195)` = 14x en la
  ganancia que escribe el estado de frecuencia, y esa ganancia es lo que el DAC
  sigue.

  LO ZANJÓ UNA SEGUNDA PLACA. Dan Wiering corrió el mismo firmware en la suya sin
  tocar nada más allá de `CT`, `LC`, `SAW 1` y `ES LTIC`, y fue hasta el final:
  `Q` estaba contra el viejo raíl de 1000x en `4.468e-03` a las 2h37m del
  arranque y seguía allí nueve horas después, con el DAC moviéndose **11,05
  LSB/s** y aplicando un **recorrido de 249 LSB donde el oscilador necesitaba
  19,8**. Medido contra un patrón de rubidio — la referencia independiente de la
  que este proyecto carece — el ADEV a 20 s fue de **8,6e-11 frente a 3,1e-12**
  del algoritmo 11 en la misma placa y la misma referencia: una joroba con
  máximo, como debe ser, en la propia constante de tiempo del filtro. El mismo
  defecto, cuatro veces mayor, en hardware jamás ajustado a mano.

  `(R/Q)^(1/3)` tiene unidades de tiempo y es la constante de tiempo del propio
  filtro, así que `Q = R/KT³` dice exactamente *corre tan rápido como el
  horizonte que te dieron*. Ahí queda ahora acotada la adaptación: **el filtro no
  puede correr más rápido que `KT`**, con la `R` medida y no la sembrada. Eso
  último no es un detalle. La primera versión de esta cota era ocho veces la
  semilla, y funcionaba, pero por suerte: `q_seed` sale de la conjetura a priori
  de 2,5 cuantos, y cuánto se aparta de ella un detector real es propiedad de la
  placa — esta mide 2,5x su semilla y la de Dan 6,8x, de modo que el mismo
  multiplicador significaba tau >= 92 s aquí y >= 95 s allí, y habría significado
  >= 50 s en una placa cuyo detector coincidiera con su semilla. Tomada de la `R`
  en uso dice lo mismo en todas partes, y sigue a un nuevo `LC` en un segundo.
  Medido sobre dos plantas, cinco semillas de ruido y tres niveles de deriva del
  detector: ADEV a tau corto el doble de bueno (7,99e-12 frente a 1,54e-11 en tau
  16), movimiento del DAC 2,4x menor, a cambio de un 7% en la sd de fase y un 25%
  en el ADEV a tau 1024 — y la sd de fase se mide contra el detector, que es el
  instrumento que aquí miente, mientras que un rubidio no. Fijar `Q = 1.238e-03`
  a mano reproduce la cifra del banco en el simulador, 1,07 LSB/s, que es la
  confirmación que el registro por sí solo no podía dar.

  Nada se pierde al negar que `Q` absorba el error correlacionado del detector:
  `R` ya lo lleva, al medirse de diferencias tomadas cerca del horizonte. Un
  valor fijado con `KQ` sigue pasando tal cual; la cota es sobre la adaptación.
  Un lazo más rápido se pide ahora por las buenas: acortando `KT`.

  Y ESO CORTA EN LOS DOS SENTIDOS, conviene decirlo claro. Todo lo anterior es
  con el `KT` por defecto de 100 s. Con `KT` 300 y 1000 el lazo choca con este
  techo y se queda apoyado en él (sd de fase 0,64 -> 2,82 ns a 300, 3,04 -> 47,6
  ns a 1000), porque `Q_seed = R/KT³` cae con el cubo del horizonte mientras que
  la deriva real del oscilador no se mueve en absoluto: pasados unos cientos de
  segundos la semilla deja de estimar nada, y el viejo raíl de 1000x lo estaba
  corrigiendo en silencio. Ahora eso se ve en lugar de esconderse: `KL` imprime
  `[at ceiling]` junto a `Q`, y un lazo que se queda ahí todo un turno está
  diciendo *tu `KT` es más largo de lo que este oscilador soporta*. La reparación,
  cuando llegue, es sembrar `Q` desde el oscilador y no desde el horizonte: TIM2
  mide la deriva de frecuencia directamente y su ruido es independiente del cero
  del detector. Hasta entonces, `KT 100` es la configuración medida. La marca
  `[at ceiling]` de `KL` existe porque este fallo se encontró rastreando una
  captura en busca de ese número, y ese no es un diagnóstico que nadie deba hacer
  dos veces.

- **La compuerta de frecuencia del algoritmo 13 podía quedarse cerrada, y se
  llevaba el holdover con ella.** Encontrado al comprobar lo anterior con el
  detector congelado: la prueba de confianza hace su trabajo y descarta el
  detector, y desde ahí TIM2 es la única medida que queda — pero para entonces el
  oscilador está a un hercio, la innovación es de 100 ns/s y el límite de la
  compuerta de 4 ns/s, porque `P11` no tiene de qué crecer salvo `Q`. Toda
  lectura rechazada, el estado de frecuencia clavado en cero, y el lazo
  cabalgando un modelo que dice que todo va bien mientras la fase se escapa. El
  único caso para el que esta medida existe era el único en el que no podía
  actuar.

  El escape de la compuerta de fase — ensanchar la covarianza con la innovación
  rechazada y dejar entrar la siguiente — se probó aquí primero y midió mucho
  peor: pone la ganancia casi en uno, así que el estado salta a una medida que es
  una media móvil de 100 s y por tanto va cincuenta segundos por detrás, y el
  lazo persigue su propio retardo (+10,2 Hz y 7795 LSB/s, frente a -1,04 Hz y
  0,06 LSB/s rechazando sin más). Para la fase funciona porque la fase es
  instantánea; esta no lo es. Así que la compuerta ahora **recorta** en vez de
  abrirse: tras diez rechazos seguidos la lectura se acepta, pero solo cuatro
  sigmas de ella, y el estado camina hacia la verdad a ritmo acotado. Detector
  congelado: -0,49 Hz y 1,9 LSB/s, el mejor de los tres. Todo caso sano —
  detector contra el raíl, arranque en frío de 400 LSB, ejecución limpia, ambas
  plantas, todas las semillas — queda idéntico bit a bit.

### Cambiado

- **La barra de estado del afinador muestra ahora toda la identidad del firmware,
  y `V` responde con ella.** Antes decía `connected — firmware v1.06` y ahí se
  quedaba, lo que nombra el protocolo pero no el binario. Ahora se lee:

  ```
  connected — firmware v1.06-rtos  build 27  2026-09-02 09:46  CRC 78B08D26
  ```

  La marca de compilación y el número de build ya existían, pero solo en el
  banner de arranque, que para cuando alguien se conecta suele haberse ido de la
  pantalla. El sketch compone ahora esa marca una vez en una cadena compartida
  — tiene que ser el sketch, porque `__DATE__` queda grabado en la unidad de
  compilación que lo menciona y el sketch es la única que `build_id.h` obliga a
  recompilar — y el banner y `V` imprimen los mismos caracteres en vez de dos que
  puedan separarse.

  Los tres datos están porque responden a preguntas distintas: la versión dice
  con qué protocolo habla el afinador, el build y la marca de tiempo de qué árbol
  de fuentes salió, y el CRC qué binario está corriendo realmente. Solo el último
  no puede quedarse obsoleto, que es justo por lo que existe: el 26.08 dos
  capturas de dos builds distintos llevaban la misma marca de tiempo y costaron
  una hora de discutir con un registro que tenía razón.

  Todo lo que sigue a la versión es opcional en el analizador, así que un
  firmware antiguo que responde a `V` solo con el nombre sigue conectando y la
  línea simplemente dice menos.


- **`KT` por encima de 200 s ahora avisa, porque el lazo no puede servir a los dos
  extremos.** `Sg` se siembra y se acota en `R/KT³`, así que un horizonte largo
  obliga al *estimador* a ser tan lento como el *controlador*, y son cosas
  distintas. Quitar la cota arregla `KT` 1000 por completo (sd de fase 50,2 ->
  2,92 ns, asentándose de inmediato en vez de tras 11120 s) y devuelve el
  trinquete de golpe en `KT` 100 (`Q` a 1,12e-3, ADEV en tau 16 de 8,05e-12 a
  4,08e-11). Congelar la adaptación mientras el lazo manda — la guarda que
  funciona para `R` — tampoco ayuda: el trinquete se desarrolla también en reposo.
  Separar ambas cosas exige medir `Sg` desde el oscilador, y `Sg` son 6,4e-6
  (ns/s)²/s frente a un suelo de ruido de TIM2 de 8 (ns/s)²: seis órdenes de
  magnitud por debajo de lo que esta placa ve. Así que la cota se queda, `KT 100`
  sigue siendo la configuración medida, y el firmware lo dice cuando se pone algo
  más largo.

- **El cero del detector como cuarto estado se construyó, se midió y se dejó
  fuera del árbol**, conservado entero en `doc/algo13-zero-state.patch`. Hace lo
  que se diseñó que hiciera: con 12 ns de deriva del cero el DAC se mueve un 32%
  menos y el ADEV a tau corto mejora 1,6x. También mantiene peor la fase real
  (sd 12,80 -> 13,90, track sd 1,13 -> 1,24, `r` 0,929 -> 0,917, ADEV a 1024
  +17%), porque `x0` y el cero son casi degenerados: la medida de fase solo ve su
  suma, y lo único que los separa es TIM2 con unos 8 (ns/s)². Se probaron
  constantes de tiempo de 1x, 2x, 5x y 10x `KT`. Ambas métricas perdedoras se
  miden contra la lectura de fase, que es el instrumento del que trata el cambio,
  así que este simulador no puede zanjarlo; una referencia independiente que mida
  la salida lo haría en una noche.



- **Algoritmo 10, etapa LOCK: la banda muerta desaparece, sustituida por la
  construcción del propio algoritmo 12.** El LOCK anterior trataba como cero
  cualquier error de fase por debajo de `range_ns/40` — 47 ns en esta placa —
  con un codo suave por encima, y el lazo se estacionó fielmente en unos +76 ns
  permanentes durante hora y media. Eso no era un fallo del lazo; era su
  especificación. Quitarla y actuar sobre la media simple del intervalo resultó
  peor (la fase barrió ±500 ns, ambos topes del detector), porque una media de H
  segundos es la fase de hace H/2 y esta etapa ya sólo corrige cada H.

  El algoritmo 12 no promedia. Su prueba `(a+b) + 2*(b-a)` conserva dos
  semiventanas contiguas y EXTRAPOLA al final del par, de modo que el promediado
  y el retardo se cancelan por construcción — y el mismo par da la pendiente,
  que es una medida del error de frecuencia que LOCK de otro modo no ve en
  absoluto (`Kp` es 0 aquí, así que el término de TIM2 es idénticamente cero).
  LOCK conserva ahora ese par, condiciona la fase al error estándar de la media
  más reciente y la pendiente al error estándar de una diferencia de dos medias,
  e inyecta la pendiente en el integrador como corrección absoluta de PWM. No se
  supone ningún umbral en ninguna parte: sigma sale de las primeras diferencias
  del detector, el mismo estimador que usa el algoritmo 12.

  Medido el 21.08 con `LIV 30`, 25 min en LOCK sin pérdida: RMS de fase
  **6,9 ns** tras el asentamiento (media **+2,2 ns**, −14,3…+19,1 ns), 31
  correcciones, paso mediano 2 LSB, el mayor 9. El ADEV solapado coincide con el
  registro de 23 h del algoritmo 12 dentro de un pequeño porcentaje en todo tau
  hasta 128 s (3,5e-9 a 1 s, 1,0e-10 a 128 s) — que es el objetivo del cambio:
  el lazo de tres etapas mantiene ahora la fase tan bien como el acumulador, en
  el mismo hardware y con menos esfuerzo de control.

- **La cadencia de LOCK queda acotada por la deriva que el lazo acaba de
  medir.** Nunca dejar que la fase recorra más de dos sigmas de su propio ruido
  entre correcciones, usando la pendiente que el par ya proporciona. Esto sólo
  puede ACORTAR el intervalo, y una placa sin deriva resoluble conserva el
  `lock_interval_s` completo que se le dio, porque la cota es una división por
  una pendiente que lee cero. Barrido en simulación: con `LIV 300` y la deriva
  medida en este hardware, el RMS de fase es 90 ns a ocho sigmas, 50 a cuatro y
  34 a dos, frente a 100 de la antigua banda muerta; el lazo que mira más a
  menudo tiene menos que deshacer cada vez, así que los pasos individuales de
  PWM son MENORES, no mayores (unos 10 LSB a dos sigmas frente a 17 a ocho).
  `LIV 30` sigue siendo el mejor ajuste medido y no necesita cota alguna.

- **Transferencia sin salto DPLL↔LOCK.** El integrador es el objetivo absoluto
  de PWM en este lazo (`u = integ - pwm`), así que al cambiar de etapa se
  resiembra ahora con lo que se acaba de escribir. Medido en la transición del
  21.08: 40853 → 40854, un paso de un LSB donde antes la fase recibía el tirón
  de donde hubiera acabado `integ`.

- **Vcc se muestra con tres decimales** y la fila `dph` se etiqueta `dp:` en el
  panel de 320×240; `qE:` se amplía a `qEr:`. Las tres filas tocadas cubren
  ahora exactamente el tramo 168..314 px.

- **El ACQ del algoritmo 10 era incondicionalmente inestable — la ganancia
  quintuplicaba el límite de estabilidad.** ACQ actúa cada 5 s pero gobierna
  con `avg100`, una media móvil de 100 s: una corrección no puede llegar a la
  medida hasta 100 s después, y el lazo actúa veinte veces dentro de esa
  ventana. La ganancia era la mitad de la planta (`acq.Kp = 0.5 * lsb_per_hz`),
  así que aplicaba unas diez veces lo necesario antes de que la medida pudiera
  responder.

  Medido el 25.08 a las 21:06, una entrada en ACQ en frío con el OCXO ya dentro
  de 0,02 Hz: el PWM recorrió **31229..51512** — veinte mil LSB — Vctl
  1,38..2,15 V, el guardián de runaway saltó dos veces y la sesión terminó
  clavada en **+2,53 Hz** con el PWM congelado sus últimos 527 s. El simulador
  lo reproduce solo con las constantes publicadas (PWM ±13319, terminando en
  2,79 Hz) y diverge incluso partiendo de un LSB, que es lo que significa aquí
  «incondicionalmente».

  El límite es `Kp * K < 2 * periodo / ventana` = 0,10. Barrido en simulación
  desde 0,02 Hz: 0,50 diverge, 0,25 se arrastra, 0,10 es el borde (334 s), 0,05
  se asienta en 167 s. `acq.Kp` es ahora **0,05 × lsb_per_hz**, con un factor
  dos de margen, y converge monótonamente desde 1 LSB, 0,02 Hz, 1 Hz y 3 Hz sin
  sobreoscilación alguna (pico 0,95× del desvío inicial, 603 s en el peor
  caso). Escala con la K medida de la placa, así que vale para cualquier OCXO.

  Esto solo mordía en un ACQ EN FRÍO. `g_ltic.state` se guarda, de modo que un
  arranque en caliente reanuda en DPLL o LOCK y nunca recorre esa vía — por eso
  un algoritmo publicado en v1.04 ha tardado hasta ahora en enseñarlo.

- **El centrado en ACQ se condiciona a «no al riel», no a «dentro de banda», y
  el error se recorta a la banda en vez de descartarse con ella.** Un término,
  dos fallos opuestos. Condicionarlo a la prueba completa de banda detuvo el
  empujón del 20.08 (Vphase 3,187 V frente a una banda de 0,818..2,865 V, err_v
  +1,35 V, 690 LSB barridos), pero también apaga la captura siempre que la
  banda que registró LC es más estrecha que el detector real — y en este
  hardware es una quinta parte. Medido el 25.08 con la ganancia de ACQ ya
  corregida: tras armar el picDIV la fase quedó aparcada en −1320 ns, o sea
  1,583 V frente a una banda registrada de 1,729..2,433 V. Fuera de banda, así
  que sin centrado; la frecuencia ya en el objetivo, así que sin término de
  frecuencia; `u = 0`, PWM congelado, y ACQ→DPLL exige |fase| ≤ 200 ns. Un
  bloqueo permanente con todos los guardianes callados, porque no había nada
  mal salvo que el lazo se había apagado a sí mismo.

  Lo que carece de sentido fuera de banda es la MAGNITUD de `V - centre`, no su
  signo: la rampa es monótona hasta los rieles, así que la lectura sigue
  diciendo hacia dónde está casa, y a ACQ no le hace falta más — es un empujón
  proporcional acotado que no integra nada. Ahora gobierna siempre que la
  lectura esté fuera de los rieles, con el error recortado al borde de la
  banda: sin cambios dentro, un tirón de borde de banda fuera en lugar de un
  empujón de 1,35 V, y en el riel se detiene como antes. DPLL y LOCK conservan
  la prueba estricta: ellos integran la fase, que es para lo que existe.

- **El sintonizador mostraba un estado de lazo caduco en los algoritmos con
  vocabulario propio.** `parse_state()` rastreaba la línea entera buscando una
  lista fija de palabras, y la lista no daba abasto: el firmware emite `SYNC`,
  `FLL`, `ZC`, `HYB`, `NoPL`, `hit` y diez palabras de dirección como `uf+` que
  nunca estuvieron en ella. En esos segundos no devolvía nada y la etiqueta
  seguía mostrando lo último que había reconocido — con el algoritmo 12 el panel
  leía **LOCK durante cada segundo de CORR y de ZC**. `[HOLDOVER]` tampoco
  encajaba, así que el holdover era invisible. La búsqueda no estaba anclada, de
  modo que cualquiera de esas palabras en cualquier línea podía fijar el estado.

  La tendencia es un CAMPO, no un vocabulario: es el último token de la línea
  `PWM:`, y en holdover el firmware lo sustituye entero. Tomado por posición,
  una palabra que el firmware invente mañana se muestra literal en vez de
  perderse, y nada más en el enlace puede confundirse con ella. `___` limpia
  ahora la etiqueta en lugar de dejar en pie la palabra anterior — quien la
  llamaba comprobaba veracidad donde debía comprobar `is not None`, que era el
  mismo fallo de pantalla caduca un piso más arriba. Quince casos verificados
  contra la salida real del firmware.

- **El `dph` del panel ganó el decimal que el registro siempre tuvo.** El informe
  serie imprime un decimal y el panel imprimía nanosegundos enteros: invisible
  mientras las lecturas eran de cientos de ns, clamoroso al asentarse el lazo en
  una cifra — el registro decía −5,2 y el panel −5. El decimal no se podía añadir
  sin más: ambos campos de fase están dimensionados para la cadena `+0000ns`, y
  el propio comentario del panel de 320 avisa de que una lectura de cinco
  dígitos desbordaría la etiqueta. Así que un decimal por debajo de 100 ns,
  donde la forma más ancha `-99.9ns` son exactamente los siete caracteres para
  los que se midió el campo, y números enteros por encima. Comprobado en todo el
  rango del detector: la cadena más ancha que cualquiera de los dos formatos
  puede producir tiene siete caracteres, así que no hubo que recortar ningún
  relleno. `dtostrf`, no `%.1f` — este fichero no usa conversiones en coma
  flotante dentro de `snprintf` a propósito, porque imprimen `?` sin Float
  printf activado en el IDE.

- **La pestaña Help del sintonizador se puso al día.** `DAC` documenta ya el
  argumento de ruta; `LTO`/`LTR` hablan de voltios; el valor por defecto de `MR`
  es 7, no 9; `AQI`/`AQD` aparecen como guardados-pero-inertes con un puntero a
  `ACG`; la lista de tendencias del algoritmo 12 cubre todo el vocabulario y no
  tres palabras de él; `SAW` describe los contadores de emparejamiento; y
  `FA`/`FAD`/`FAL` están documentados siquiera, tras faltar desde que se
  añadieron. Verificado mecánicamente contra la lista de verbos extraída de
  `gpsdo_cli.cpp` — ya no falta en la pestaña nada a lo que el firmware
  responda.

- **`DAC PWM|DITH|EXT` — la ruta de la tensión de control se elige en tiempo de
  ejecución.** Las tres rutas de salida se compilan ahora juntas y el comando
  elige cuál gobierna el firmware. La SEÑAL la conmutan los puentes de la placa;
  no hay multiplexor por software ni debe haberlo, porque dos controladores
  peleando por la tensión de control es un fallo de hardware, no un modo. Lo
  que el firmware necesita saber es qué ruta gobierna, para que el tamaño del
  paso, la telemetría y la aritmética de la ruta fina describan lo que está
  realmente conectado.

  `GPSDO_PWM_DITHER` y `GPSDO_DAC_EXT` eran mutuamente excluyentes al compilar y
  ya no lo son — los pines nunca chocaron (PB9/TIM4 frente a PB4/PB0/PB2), solo
  chocaba la suposición de que un binario gobernaba una salida. Un binario sirve
  ahora para cualquiera de los dos cableados, y comparar con y sin dither es un
  comando en vez de una regrabación.

  PWM y DITH comparten PB9/TIM4 CH4, así que elegir PWM en una placa con motor
  de dither **no** desmonta el DMA ni devuelve el pin a `analogWrite`. Escribe
  el mismo código de 24 bits con los ocho bits bajos a cero: todas las entradas
  de la tabla idénticas, ciclo de trabajo constante, bit a bit la tensión que
  daba el PWM simple — la misma salida sin una reconfiguración que pudiera
  fallar a medias. `gpsdo_dac_fine_available()` pasa a ser propiedad de la ruta
  ACTIVA y no del build, de modo que un lazo que gobierna en fracciones se
  entera cuando la ruta de LSB entero va a tirarlas.

  Se guarda en un byte tallado del relleno de alineación entre `tz_str` y
  `a12_gain` — verificado con el compilador, no a ojo — así que la disposición,
  el tamaño y `SETTINGS_VER` quedan intactos y un bloque escrito por un build
  anterior sigue cargando. Cero significa SIN FIJAR y pide el valor por defecto,
  por eso la codificación empieza en 1: un registro antiguo se lee como «usa el
  valor por defecto» y no como «ruta 0». **El valor por defecto es DITH**,
  resuelto al arrancar contra lo que de verdad está compilado, y nunca resuelto
  a una ruta incapaz de gobernar el pin. En un build con DAC externo pero sin
  motor de dither, un valor sin fijar da PWM y no EXT — el integrado externo es
  una elección de hardware deliberada y hay que pedirla.

  El informe imprime ahora la tensión ordenada junto a la medida y avisa cuando
  difieren en más de medio voltio. El firmware no ve el puente; la única prueba
  de que el ajuste y el cableado no concuerdan es que la tensión de control no
  está donde se le dijo. Medio voltio es deliberadamente holgado — el divisor
  del ADC y la referencia son buenos a unos pocos por ciento como mucho —
  porque lo que tiene que cazar es «ordenado 1,80 V, medido 0,00 V», no un
  error de escala.

- **`LTO` y `LTR` toman voltios, como todo lo demás en este detector.** El
  mismo punto físico — el cero de fase del detector — se guardaba en dos
  unidades que no coincidían: `LZO` = 2,0809 V para el algoritmo 10, `LTO` =
  2620 cuentas de ADC para el 11, o sea 2,1104 V. Treinta y siete cuentas de
  diferencia, unos 37 ns una vez corregida la escala, e invisible porque nadie
  compara 2,0809 con 2620 a ojo. Ambos comandos toman e imprimen voltios ahora;
  el bloque de ajustes sigue guardando cuentas, exactamente el reparto que usa
  `MLP` con los nanosegundos, así que sin subir `SETTINGS_VER` ni migrar nada.
  Los dos imprimen también la cuenta, que es lo que aparece en un volcado de
  flash. Un valor entre 3,3 y 4095 se rechaza con la conversión ya hecha —
  «2620 counts = 2,1104 V — type that» — porque es el único error que alguien
  va a cometer de verdad. En el sintonizador `LTO` y `LTR` pasan a ser casillas
  en voltios, TODAS las etiquetas llevan su unidad (o un «(x)» explícito si es
  adimensional), y el patrón de lectura del algo 11 dejó de anclarse al final
  de la línea, cosa que si no habría descartado en silencio cada respuesta
  `tic_offset=2.1104 V (2620 counts)` dejando la casilla vacía mientras la
  placa contestaba perfectamente.

- **`AQI` y `AQD` no hacían nada, y no lo decían.** ACQ lee `pid->Kp` y nada
  más; el tirón de centrado sale de `g_ltic_acq_centre_gain`, que fija `ACG`,
  un global aparte con sus propias unidades. `acq.I_LIMIT` SÍ está vivo — es el
  limitador de paso — así que el par inerte es exactamente Ki y Kd. Los ponía
  autotune, los imprimía `LL`, los fijaban `AQI`/`AQD`, se guardaban y el
  sintonizador los ofrecía como casillas editables: cinco maneras de decir que
  un mando funciona cuando girarlo no cambia nada. Ahora cada lectura y cada
  escritura lo dice, `LL` lleva la misma nota en la fila ACQ, y el
  sintonizador atenúa ambas casillas — la lectura sigue mostrando lo que tiene
  la placa, simplemente no se puede girar. Los verbos siguen aceptando valor,
  porque el sintonizador manda los cuatro juntos al pulsar Apply y un rechazo
  ahí parecería un fallo suyo. Quitar los campos implica tocar el bloque de
  ajustes, que es otro trabajo.

- **La fila de fase del TFT restaba el diente de sierra del pulso SIGUIENTE.**
  Ambas rutas de visualización pedían la corrección a
  `ubx_timtp_correction_ns()` en el instante de dibujarse, y esa función
  devuelve el qErr decodificado más recientemente. El informe serie está
  condicionado a un cambio de `ppscount`, así que se ejecuta en el primer
  despertar tras el pulso y recibe el correcto. El TFT se redibuja en CADA
  despertar de `vDisplayTask` — y uno de ellos viene del parser de GPS, ya
  consumida la ráfaga serie del receptor. TIM-TP va dentro de esa ráfaga, así
  que para entonces `g_qerr_ns` ha pasado al pulso siguiente mientras
  `g_ltic_voltage` sigue siendo la rampa de este. El panel restaba qErr(N+1) de
  la fase(N).

  Se detectó como una lectura del panel visiblemente mayor que la línea del
  registro impresa en el mismo segundo, y «mayor» es exactamente lo esperable:
  en este receptor los qErr sucesivos están ANTI-correlados (corr −0,30, periodo
  2–3 s), de modo que la corrección del pulso vecino añade el diente de sierra
  en vez de quitarlo. Medido sobre el registro del 25.08: restar el vecino lleva
  el residuo de 11,46 ns a 13,6 ns — peor que no corregir. Alan Cashin planteó
  justo este modo de fallo para el lazo ese mismo día; estaba en la pantalla.

  `ltic_read_fast()` corre ~50 µs tras el flanco del PPS, antes de la ráfaga que
  trae la trama siguiente, así que el qErr visible ahí todavía pertenece a este
  pulso. Ahora se enclava una vez y todos los lectores usan el enclave, con lo
  que informe, panel y lazo coinciden por construcción se dibujen cuando se
  dibujen.

- **Algoritmo 10 durante la noche, 26.08: 9,7 h en LOCK, sin caídas.** ACQ tardó
  225 s, DPLL 47 s, y a partir de t = 410 s la máquina de estados no volvió a
  moverse. Asentado durante 9,29 h: media de fase **+0,09 ns**, sd 7,42 ns,
  deriva **−0,10 ns/h**, PWM dentro de una banda de 32 LSB con una corrección
  cada 53 s. ADEV solapado: 4,4e-9 a 1 s, 1,0e-10 a 128 s, 1,2e-11 a 1024 s,
  1,7e-12 a 8192 s. La correlación residual contra qErr se mantuvo en +0,021
  toda la noche, así que la cancelación del diente de sierra no es un artefacto
  de una prueba corta.

  La sesión también enseña dónde vive ahora el error restante. Separando la fase
  en ruido por muestra (de las primeras diferencias) y todo lo más lento:

  ```
                            sd      suelo de ruido   estructura lenta
    algo 11, 5,2 h        3,11 ns      2,56 ns           1,76 ns
    algo 10, misma ventana 7,76 ns     2,53 ns           7,34 ns
  ```

  El suelo del detector es idéntico — misma placa, mismo receptor — así que la
  diferencia está entera en el lazo. El algoritmo 11 corrige cada segundo con
  una constante de 60 s; el LOCK del algoritmo 10 corrige una vez cada 53 s con
  una integral de fase cuya constante de recuperación se acerca a 800 s, y la
  fase vaga ±20 ns en periodos de 250–2400 s porque el lazo es más lento que lo
  que la mueve. El límite ahora es LOCK, no el detector.

- **`ltic_autotune()` recalcula solo cuando cambian sus entradas.** Cada
  ganancia que deriva es función pura de `lsb_per_hz` (de CT) y `range_ns` (de
  LC), y sin embargo se ejecutaba en cada transición a ACQ y tiraba en silencio
  todo lo que hubiera escrito el operador. Ocurrió dos veces en una noche
  probando a mano la ganancia de ACQ: se fija `AQP`, el lazo cae a ACQ,
  autotune repone el valor viejo, y lo que se observa después es el ajuste que
  uno creía haber sustituido — sin una sola línea en el registro. Ahora se
  ejecuta una vez por arranque y de nuevo cuando CT o LC mueven las constantes
  medidas, que es lo que de verdad necesita el propósito de «no hace falta
  ajuste manual por placa».

- **El guardián de runaway no podía soltarse nunca.** Congelar ponía `u = 0`,
  lo que deja el OCXO donde lo dejó la fuga; la fase entonces recorre el
  detector sin fin, `railed_now` no se limpia, `|e_freq|` no baja de 0,25 y la
  condición de liberación no puede cumplirse. La sesión del 25.08 estuvo justo
  en ese estado sus últimos 527 s. El guardián ahora devuelve el PWM hacia
  `start_pwm` — el último código mantenido con el lazo sano — a lo sumo 50 LSB
  por ciclo, en vez de pararse en seco: una fuga de 20 000 LSB se deshace en
  media hora y el guardián suelta en cuanto la frecuencia vuelve por debajo de
  0,25 Hz por el camino.

- **`LNV` / `LZO` / `LRN` puestos a mano no sobrevivían a un reset.** La
  calibración del detector vive en dos sitios y al arrancar gana el otro: `LC`
  la escribe en la ranura del live-store, `ES LTIC` en el bloque de ajustes, y
  `setup()` aplica primero el bloque y DESPUÉS la ranura. Medido el 25.08: se
  fijó `LNV 1252`, se guardó, y la placa arrancó con 2649,3914 sin decir nada.
  `ES LTIC` refresca ahora también la ranura live, así que ambos coinciden y el
  orden de carga deja de importar. La otra opción era reordenar las cargas,
  pero `LC` guarda SOLO en la ranura live, así que hacer autoritativo el bloque
  de ajustes habría impedido que un `LC` normal sobreviviera a un reinicio.

- **La prueba de cruce por cero la arma solo una corrección POR LÍMITE (regla de
  Alan).** Una sola bandera hacía dos trabajos: impedir una segunda corrección
  mientras el empuje deliberado de la primera todavía lleva la fase a casa —
  añadido nuestro, tras la sobreoscilación de +3800 LSB del 14.08 — y armar la
  cancelación en el cruce por cero. Solo el segundo es de Alan, y su regla es
  más estrecha de lo que hizo el port: una corrección programada (el nivel `MR`)
  salta por reloj, con la fase donde esté, así que no hay empuje conocido que
  cancelar ni motivo para esperar cruce alguno; y un ZC no se rearma, porque el
  ZC *es* la cancelación. Armar en cualquiera de esos casos dejaba que un cruce
  ajeno, minutos más tarde, sacara un paso de una pendiente caduca. Los dos
  trabajos son ahora dos banderas: la supresión durante el asentamiento sigue a
  toda corrección; el armado, solo a la vía del límite.

- **El valor por defecto de `MR` es 7 (256 s), no 9 (1024 s)** — el valor del
  propio Alan, y el que convierte la corrección programada en el caballo de
  batalla que debe ser en lugar de una red de seguridad cada 17 minutos. El
  código cambió con el trabajo del algoritmo 12; los tres manuales decían 9 en
  dos sitios cada uno hasta ahora.

- **`MLP` y `ML` hablan en nanosegundos.** La tabla de límites se guarda en
  unidades del acumulador — un nivel contiene 2^(nivel+1) muestras de
  `2*fase + 1`, de modo que el número guardado es la fase desplazada a la
  izquierda `nivel+2` — y ambos comandos imprimían ese número crudo llamándolo
  «ns». Ajustar una magnitud que nadie puede relacionar con un osciloscopio es
  ajustar a ciegas. `MLP <n>` imprime ahora las dos (`lim[6]=126ns (32350 units
  over 128s)`), `MLP <n> <ns>` toma nanosegundos, `ML` tabula ns junto a
  unidades y ventana, y las casillas de límites del sintonizador van en
  nanosegundos. El formato de almacenamiento no cambia, así que el bloque de
  ajustes y lo ya guardado quedan intactos.

- **Nada afirma que el detector de fase esté presente cuando no puede saberlo.**
  Dave Solder_Junkie montó su placa sin detector y todas las capas le dijeron
  que iba bien: el banner de arranque imprimía
  `HW: LTIC phase input OK (PA1 analog)`, `LA 12` fue aceptado, y el lazo
  disciplinaba el OCXO con ruido de ADC en un pin flotante. Tres cambios —
  ninguno detecta el hardware, porque nada puede — pero dejan de fingir. El
  banner dice ahora `enabled (PA1) - needs the ramp detector hw`. El comentario
  de `GPSDO_LTIC` en `gpsdo_config.h` enuncia el requisito en vez de describir
  el circuito. Y `LA 10`, `LA 11` y `LA 12` comprueban si `LC` ha corrido ALGUNA
  vez: si la pendiente del TIC *y* el rango del detector siguen en sus valores
  de compilación, el aviso ya no es el suave «uncalibrated» sino «no detector
  calibrated, phase may be floating — is the hardware really there?».

- **El centrado en ACQ se detiene ante una lectura inválida del detector**, como
  ya hacía el algoritmo 12. El término de centrado gobierna sobre la tensión
  cruda, y un detector saturado informa de una tensión que ya no sigue a la
  fase; la puerta de deriva no lo cazaba, porque una lectura al riel es plana y
  su deriva sale cero. Medido el 20.08 a las 19:42, tres segundos después de
  pasar al algoritmo 10: Vphase 3,187 V frente a una banda de 0,818..2,865 V, el
  término de centrado saturando su propio tope y empujando mientras el detector
  siguió fuera de banda, 690 LSB de PWM barridos antes de asentarse. Detenerse
  no cuesta nada: la vía de frecuencia trabaja desde TIM2, que ve el offset haga
  lo que haga el detector, y es exactamente aquello a lo que recurre el
  algoritmo 12.

### Añadido
- **DAC externo AD5680: el driver existe.** `dac_ext.cpp` sale del estadio
  de stub — bit-bang por GPIO en CS/SCK/MOSI = PB4/PB0/PB2 (rutas del PCB de
  Dan Wiering; PB2 es a la vez BOOT1, así que la pista MOSI va sin pull-up),
  palabra de 24 bits MSB-first (`code << 2`, bits de comando a cero =
  escritura y modo normal), DIN muestreado en el flanco de bajada de SCLK,
  registro enganchado en el flanco de subida de SYNC, envío bajo ~20 µs de
  interrupciones enmascaradas. Se activa con `GPSDO_DAC_EXT`. De paso:
  TM1637 y el generador de 2 kHz quedan APAGADOS por omisión (política de
  v1.06, opciones históricas) y ceden sus pines automáticamente cuando el
  DAC externo está activo — en vez de #error, el build simplemente los omite.

  Ya compila en una cadena de herramientas real: `hostcheck` ganó dos filas
  AD5680 (con y sin detector de fase) y ambas compilan y enlazan para cortex-m4
  con `arm-none-eabi-g++`. Eso cierra la reserva de «solo revisado» con la que
  salió el driver — no cierra la prueba en hardware, que le toca a Dan.
### Añadido
- **Algoritmo 13 — un filtro de Kalman de tres estados (fase, frecuencia,
  envejecimiento).** Hasta ahora cada lazo de este firmware tenía un ancho de
  banda elegido una vez y asumido: el algoritmo 10 conmuta entre tres, el 11
  tiene una constante de tiempo, el 12 escoge un nivel de una tabla de umbrales.
  Los tres responden a la misma pregunta — cuánto creerse la lectura de este
  segundo — con un número decidido de antemano. Este la responde a partir de las
  varianzas, y la vuelve a responder cada segundo.

  **No cuesta nada que merezca la pena contar.** Tres estados y una medida
  ESCALAR, así que la inversión de matrices que a todos preocupa es una división:
  unos 140 productos-acumulación y 36 bytes de estado, una vez por segundo, cosa
  de un microsegundo en un M4F a 100 MHz. La idea recibida de que un Kalman
  necesita un Cortex-A o una FPGA se refiere a filtros GNSS de veinte estados, no
  a esto.

  **Ambas cifras de ruido se miden, no se fijan.** R sale de las primeras
  diferencias del propio detector, el mismo estimador que el algoritmo 12 usa
  para su sigma. Q se adapta a partir de la secuencia de innovaciones: el filtro
  predice cómo de grandes deberían ser sus propias sorpresas, y cuando son
  sistemáticamente mayores el ruido de proceso es demasiado pequeño. `KR` y `KQ`
  fijan cualquiera de las dos para un experimento; cero significa medir.
  Sembradas con lo que dio la noche del 26/27.08 — 2,64 ns y 2e-6 (ns/s)²/s, esta
  última consistente en ventanas de 600, 1800 y 3600 s, que es el aspecto de un
  random-walk FM — así el filtro es sensato desde su primer segundo.

  **El holdover no necesita código propio.** El estado lleva frecuencia Y
  envejecimiento con sus covarianzas, así que perder la fase no es un caso
  especial: deja de actualizar, sigue prediciendo, sigue gobernando. La tendencia
  muestra `HOLD` y `KL` indica cuánto lleva funcionando solo con el modelo.

  Medido con `tools/loopsim`, reproduciendo el oscilador reconstruido de los
  registros del 26/27.08, cinco semillas de ruido:

  ```
                       sd de fase [ns]      ADEV @ 1024 s
    algoritmo 11      3,62 / 7,39           7,7e-12 / 1,5e-11
    algoritmo 12      3,07 / 4,20           4,1e-12 / 7,6e-12
    algoritmo 13      1,20 / 1,25           1,4e-12 / 1,8e-12
  ```

  Lo interesante es la segunda columna: los otros dos lazos pierden terreno en la
  planta que más deriva y este no, que es el ancho de banda adaptativo haciendo
  su trabajo y no una constante mejor elegida.

  Dos salvaguardas, ambas puestas por el simulador y no por gusto. **Una puerta
  que nunca se abre es un filtro roto**: la puerta de innovación rechaza una
  lectura a más de cuatro sigmas de la predicción — aquella noche hubo dos picos
  de ±40 ns — pero diez rechazos seguidos significan que lo equivocado es el
  ESTADO, no el dato, así que el filtro ensancha su propia creencia. Y **una fase
  todavía fuera de la ventana ACQ tras cinco horizontes es una lectura que no se
  mueve con el oscilador**: se arma el picDIV una vez y se reinicia el filtro.

  Nuevos comandos `KR` / `KQ` / `KT` / `KL`, guardados al momento en su propio
  registro del anillo flash (`REC_A13`) y no en el bloque de ajustes, que ya no
  tiene relleno libre.

- **TAB o ESC pausa y reanuda la telemetría con una tecla.** Sugerencia de Alan
  Cashin, y acertada: `RP` y `RR` ya hacen esto, pero teclear una orden mientras
  los informes pasan a toda velocidad es justo lo difícil, y el remedio no
  debería necesitar él mismo un hueco para escribir. Un ESC solo conmuta como
  TAB; un ESC seguido de `[` u `O` es una flecha o una tecla de función y se
  descarta, así que buscar en el historial ya no detiene los informes. Una línea
  a medio escribir se abandona al conmutar en vez de unirse a la siguiente.

- **Carga de CPU en la línea de telemetría.** `CPU:7%`, añadido a la línea de
  sensores. Medida, no modelada, y sin temporizador propio:
  `vApplicationIdleHook()` incrementa un contador y una vez por segundo la cuenta
  se convierte en porcentaje contra la mayor cuenta por segundo jamás vista, que
  por definición es un segundo ocioso.

  Lo que ve: todo lo que la tarea ociosa no recibió, tiempo de interrupción
  incluido. Lo que no ve: una placa que nunca ha estado cerca de ociosa, donde la
  referencia se queda corta y la cifra resulta optimista. La referencia se fuga
  un 0,02% por segundo para seguir a la placa en lugar de quedar clavada por un
  segundo afortunado en el arranque. Va al FINAL de la línea a propósito.

### Medido
- **La cifra de "27% peor que el algoritmo 11" era errónea y queda retirada.**
  Venía de comparar dos noches distintas, y las dos sesiones de algoritmo 13 que
  la sostenían estaban mal configuradas: una tenía `KR` fijado en 2,5 ns, lo que
  le costó el once por ciento de sus lecturas en la compuerta de innovación, y la
  sesión del 29.08 a las 12:31 tenía el estimador de R disparándose hasta
  **47,70** durante los enganches — justo el fallo para el que se escribió el
  seguro de "congelar mientras se mueve", en una compilación anterior a él.
  Ninguna de las dos debería haberse usado para juzgar el lazo.

  La captura del 28.08 cambia de algoritmo a mitad de sesión, lo que resuelve en
  una tarde lo que la comparación entre noches no resuelve en absoluto. El
  algoritmo 13 corrió 4,24 h y el 11 las 3,53 h siguientes, seguidos, en la misma
  placa:

  ```
    algo   sd fase  suelo   lento  track sd    r    requerido aplicado
     13     3,67    2,72    2,46     0,54    0,996    20,7      59,0
     11     3,22    2,70    1,76     0,48    0,959    10,0      23,0
     12     6,18    2,67    5,57     0,87    0,959    20,0      28,0
  ```

  Trece por ciento de diferencia en error de seguimiento, catorce en sd de fase
  — y al algoritmo 13 le tocó la mitad más difícil, con un rango de control
  requerido de 20,7 LSB frente a los 10,0 del 11. Ambos van muy por delante del
  algoritmo 12 en la misma sesión. Ése es un lazo distinto del que describía la
  cifra entre noches.

- **Y con ella se retira el veredicto sobre el estimador de R.** La reproducción
  decía que el retardo de 16 s medía marginalmente peor que el de 1 s; el banco
  dice que R llegó a 47,70 en la compilación sin el seguro, contra un suelo
  blanco de 6,4. `loopsim` no lo reproduce porque sus plantas no llevan un
  transitorio de enganche bastante grande: la fuga ocurre mientras el lazo mueve
  la fase, que es exactamente el estado en el que el seguro congela el estimador.
  El cambio se queda, y el resultado de la reproducción queda como lo que es: la
  medida de una situación que la reproducción no contiene.

- **Una diferencia de comportamiento sobrevive a todas las sesiones: el algoritmo
  13 castiga el actuador mucho más de lo necesario.** 59 LSB aplicados para 20,7
  requeridos el 28.08, y 111 para 8,0 en la mala sesión del 29.08, frente a los
  23 para 10,0 y 17 para 6,1 del algoritmo 11. No sub-corrige — esa sospecha
  queda cerrada — sobre-actúa, de forma consistente, y eso es lo que queda por
  atacar.

### Añadido
- **`tools/logab.py` — comparar los algoritmos entre sí dentro de una misma
  captura.** Por cada tramo contiguo de un algoritmo imprime la sd de fase, el
  suelo del detector, la estructura lenta de la que responde el lazo, y el error
  de seguimiento contra el control que el oscilador realmente necesitó
  (reconstruido como `loopsim` construye sus plantas). Dos algoritmos en dos
  noches son dos experimentos; una captura que alterna entre ellos es una
  comparación.

  Arregla además una trampa que costó un día: la línea Learn tiene una forma
  distinta por familia de algoritmo, así que una expresión regular escrita para
  una de ellas conserva en silencio el valor anterior para las demás — lo que en
  el primer intento convirtió una sesión de cuatro algoritmos en un único tramo
  de 20 h de "algoritmo 13". De la línea Learn sólo se toma `algo=`; todo lo
  demás viene de líneas que imprime cualquier algoritmo.

### Medido
- **Tres sesiones de banco del algoritmo 13, y el único hallazgo seguro es que
  un `KR` fijado costó el once por ciento de las lecturas.** La sesión del
  29/30.08 descartó en la compuerta de innovación **4904 de 45275** muestras
  — `rej` pasó de 98 a 5021 — y nada lo dijo: la línea Learn lleva un contador
  acumulado que nadie deriva mientras pasa, y la sd de fase parecía normal en
  6,07 ns. `KR` estaba fijado en 2,5 ns, lo que sitúa R por debajo de las
  innovaciones que el detector realmente produce y deja la compuerta de 4 sigma
  demasiado estrecha. Las dos sesiones cortas del 30.08, con R medida, no
  rechazaron **ninguna** — y el simulador tampoco. Así que: deje `KR` en 0 salvo
  que fijarlo sea el experimento.

- **El lazo no sub-corrige**, que era la sospecha tras la observación de 57
  frente a 93 LSB. Reconstruyendo de cada registro lo que el oscilador necesitó
  de verdad: el control requerido abarcó **17,6 LSB** la noche del algoritmo 13 y
  **18,6 LSB** la del 11 — las dos noches fueron todo lo comparables que se puede
  pedir — mientras los lazos aplicaron 61 y 93 LSB. Ambos mueven de tres a cinco
  veces más de lo necesario; el 11 mueve MÁS de los dos y aun así sostiene mejor
  la fase.

- **Una métrica que discrimina, y una formulación más nítida de dónde falla el
  simulador.** Suavizada sobre 300 s, la correlación entre el control aplicado y
  el requerido es **0,992 para el algoritmo 11 y 0,942 para el 13**, con errores
  de seguimiento de 0,70 y 0,81 LSB. `loopsim` calcula ahora esos dos números, y
  sobre el oscilador reproducido del 26.08 da para el algoritmo 11 **0,71 LSB**
  frente a los 0,70 del banco: la reconstrucción de la planta es sólida y la
  métrica es la correcta. Para el algoritmo 13 da 0,20 LSB frente a 0,81. La
  divergencia es específica de ese lazo, no de la planta.

  Calibrar el error correlado del detector del simulador contra el banco no lo
  cierra: el algoritmo 13 encaja con unos 12 ns de deriva del cero (0,96 LSB,
  r 0,944) y el 11 encaja con cero (0,71, r 0,971). No hay ajuste con el que
  ambos sean ciertos. El mismo detector se comporta como si fuera 12 ns más
  ruidoso para un lazo que para el otro.

### Rechazado
- **Aumentar R no lo arregla.** Se barrió el retardo del estimador de R en el
  punto que coincide con el banco: 1 s da 0,96 LSB / r 0,945, 16 s da
  1,01 / 0,939, y 64, 128 y 256 s empeoran monótonamente hasta 1,49 / 0,886.
  Fijar Q más bajo — la otra forma de filtrar más — es aún peor (1,30 LSB con
  1e-7 frente a 1,01 adaptativo); fijarlo más alto es marginalmente mejor. Todas
  las palancas probadas hasta ahora van en la dirección equivocada o no hacen
  nada: el retardo de R, la Q, el horizonte de 50 a 800 s, realimentar el estado
  de envejecimiento y una prueba de blancura sobre las innovaciones. El mecanismo
  es real — el error correlado del detector degrada este lazo cinco veces más
  rápido que al algoritmo 11 — pero inflar R no es su cura, porque un filtro más
  lento sigue peor la deriva real.

  El A/B en UNA noche sigue siendo el experimento que lo resuelve, y hasta que se
  haga, cada cambio más en este lazo es una conjetura.

### Corregido
- **La lectura de CPU en la cabecera del TFT perdía la cola de su `%`, y la
  compilación de 320x240 no funcionaba en absoluto.** Dos cosas distintas,
  encontradas juntas porque ahora existe la misma comprobación para ambas.

  El campo de CPU se centraba en `TFT_W / 2`. El reloj LMT a su lado se ancla a
  la derecha con un relleno de `TFT_S(130)`, y el borrado por relleno de
  TFT_eSPI es un rectángulo de ese ancho que termina en el ancla: 276..471 en el
  panel de 480. `CPU 66%` en FreeSans9pt mide unos 79 px, así que centrado en
  240 su borde derecho cae cerca de 279, tres píxeles dentro de esa banda, y el
  reloj (dibujado después) borra el último glifo. En el panel de 320 la misma
  suma deja alrededor de un píxel, que no es un margen sino una casualidad: una
  lectura de tres cifras también se corta allí. El campo se centra ahora en el
  hueco que los otros dos dejan realmente, con ambos anchos tomados de
  `textWidth()` en vez de supuestos — los paneles ni siquiera usan la misma
  fuente — y se dibuja después del reloj, así que ningún borrado puede
  alcanzarlo sean cuales sean esos anchos. Si el hueco no admite la cadena no
  dibuja nada: un número cortado es peor que ningún número. La constante del
  relleno tiene ahora un solo nombre, `HDR_LMT_PAD`, porque dos copias de un
  número del que depende un margen de un píxel es exactamente cómo ocurrió esto.

- **La compilación del TFT de 320x240 tenía una variable declarada en la rama de
  480 y usada en la de 320** (`phs`, la fase formateada). Probablemente desde que
  esa fila se dividió, y nadie pudo notarlo: **ninguna comprobación compilaba una
  sola línea del código de pantalla.** Todos los interruptores de panel estaban
  apagados en `tools/hostcheck` por falta de la librería, y el bloque de pantalla
  es lo más grande de `gpsdo_tasks.cpp`. Una configuración que nadie puede
  construir no es una configuración, es un rumor.

  `tools/hostcheck/stub/TFT_eSPI.h` es ahora bastante de esa API como para
  compilar contra ella, y hostcheck creció en tres filas: ambos paneles con
  detector, y el pequeño sin él. Catorce configuraciones. No dibuja nada y no
  puede detectar un glifo cortado — eso sólo lo hace el panel — pero sí detecta
  la errata, el tipo equivocado, el datum que no existe y la variable fuera de
  alcance, que es la clase de error que aquí ocurre de verdad.

### Medido
- **El algoritmo 13 en el banco, 11,8 h de noche: el desplazamiento fijo ha
  desaparecido y el lazo es un 27% peor que el algoritmo 11.** Ambos hechos
  importan y el segundo todavía no está explicado.

  Lo que funcionó. El desplazamiento fijo de +18,7 ns de la sesión anterior es
  ahora **+0,06 ns** — la corrección de la contabilidad de la etapa de salida
  hizo exactamente lo que debía. La derivación desde CT/LC imprimió `res 1.01ns
  R0 2.52ns Q0 6.36e-6 P0 1500ns lim 750LSB arm<0.25Hz`, y la R medida se asentó
  en 6,28 frente a una semilla de 6,35: acertada dentro del ruido. **163 rechazos
  de la compuerta de innovación en doce horas** frente a 281 en los cincuenta y
  tres minutos anteriores, y **cero** rearmes del picDIV. La estimación de
  frecuencia promedió +0,0007 ns/s: sin sesgo.

  Lo que no. Sd de fase **5,94 ns frente a los 4,68 ns del algoritmo 11** en una
  noche comparable de 11,0 h en la misma placa — mismo suelo del detector (2,74
  frente a 2,64 ns), misma excursión térmica (2,4 frente a 2,7 °C), así que es el
  lazo y no la habitación. ADEV 1,0e-11 a 1024 s frente a 7,8e-12, y 2,7e-12 a
  4096 s frente a 2,0e-12; idénticos a 1 s y 16 s, de modo que el extremo corto
  está limitado por el detector en ambos y toda la diferencia está en tau medios.

  **El simulador dice lo contrario, por un factor de tres.** Cuatro intentos de
  hacerle decir otra cosa fracasaron: ruido correlado del detector, un TIM2
  realista, el horizonte de 50 a 800 s, y realimentar el estado de
  envejecimiento hacia el control. La pista que nadie ha explicado: durante la
  noche este lazo movió el PWM **57 LSB donde el algoritmo 11 movió 93** en una
  noche comparable. Ésa es la firma de una SUB-corrección, no de perseguir ruido.
  Las dos sesiones fueron noches distintas, así que el siguiente paso honesto es
  A/B en UNA noche — un par de horas de cada uno, alternando — lo que saca el
  entorno de la comparación por completo.

### Corregido
- **Dos modelos del simulador halagaban, y uno era directamente un error.**
  `loopsim` entregaba al firmware la frecuencia exacta, instantánea y sin ruido
  cada segundo. El TIM2 real cuenta ciclos enteros durante un segundo, así que la
  cifra de 1 s es un número ENTERO de hercios, la media de 100 s es la media de
  cien de ésas — de ahí su resolución de 0,01 Hz — y es un promediado rectangular
  que se retrasa cincuenta segundos. Eso no importaba mientras la frecuencia era
  un término menor; importó en cuanto el algoritmo 13 la tomó como medida de
  Kalman. La planta ahora cuenta ciclos enteros y los promedia como lo hace el
  contador.

  El ruido del detector era blanco, y un TIC de rampa leído por un ADC de 12 bits
  no lo es. No es un detalle: cualquier lazo que estime su ruido de medida a
  partir de PRIMERAS DIFERENCIAS — la R del algoritmo 13, la sigma del 12 — mide
  sólo la parte blanca y es ciego al resto por construcción. `LOOPSIM_DNOISE=<ns>`
  añade ahora un error lento estacionario, de modo que la pregunta tiene un
  número por respuesta. Degrada al algoritmo 13 cinco veces más rápido que al 11
  (1,22 → 7,23 ns frente a 7,45 → 10,07 con 8 ns de deriva del cero), que es la
  forma correcta — y todavía no basta para invertir el resultado del banco.

### Rechazado
- **Una prueba de blancura sobre las innovaciones**, escrita para explicar el
  resultado del banco y medida peor en todos los niveles, incluido un detector
  limpio (1,22 → 1,72 ns) y 8 ns de ruido correlado (7,23 → 8,28). El
  razonamiento era de manual: las innovaciones de un filtro óptimo son blancas,
  así que una correlación lag-1 positiva significa que el ruido de MEDIDA está
  correlado y la respuesta correcta es inflar R en vez de ensanchar Q. El fallo:
  las innovaciones de este filtro nunca iban a ser blancas — su control escribe
  su propio estado de frecuencia cada segundo — así que la prueba dispara por
  razones ajenas al detector y la inflación sólo vuelve lento el lazo. No está en
  el árbol; documentada en su sitio para que no se vuelva a proponer.

### Añadido
- **Carga de CPU por tarea, medida con el contador de ciclos y con una ventana
  real de 100 s.** `SW` la imprime una vez, de mayor a menor, junto a las marcas
  de pila; `TL 1` pone los mismos números en la línea de telemetría y `TL 0` los
  quita. No se guarda, y queda apagada tras cada reinicio: es un diagnóstico de
  banco que cuesta una línea de telemetría por segundo, y un ajuste que
  sobrevive a un reinicio es uno que nadie recuerda haber encendido.

  No se muestrea. FreeRTOS llama a `traceTASK_SWITCHED_IN()` en cada cambio de
  contexto y el Cortex-M4 tiene un contador de ciclos libre en el bloque DWT, de
  modo que el intervalo entre dos cambios se conoce exactamente y pertenece,
  exactamente, a la tarea que estaba corriendo — unos pocos ciclos por cambio y
  ningún temporizador consumido. Un perfilador por muestreo desde el tick era la
  alternativa obvia y habría sido ciego a cualquier tarea que empiece en un
  límite de tick y acabe antes del siguiente, que en este firmware son casi
  todas.

  La ventana son cien cubos de un segundo, no una media exponencial: pedida una
  media de 100 s, una EWMA con constante de 100 s todavía arrastra una quinta
  parte de su peso de hace cinco minutos. Las cuotas son sobre el total conmutado
  de cada segundo, así que en la aritmética no entra ninguna frecuencia de reloj
  y las columnas suman 100. Cada cubo se cierra en una sección crítica que
  además carga el trozo de la tarea que corre en ese instante — sin eso la tarea
  ociosa, que suele retener el procesador la mayor parte de un segundo sin
  interrupción, no aportaría nada al cubo que dominaba.

  Conviene decir qué se atribuye a qué: el tiempo de interrupción recae sobre la
  tarea interrumpida, porque una ISR no cambia de contexto. La lectura es "el
  procesador pasó este tiempo con esta tarea como actual", que es honesto y no
  es exactamente "esta tarea consumió esto".

### Cambiado
- **La cifra global de CPU sale ahora de la misma contabilidad: 100% menos la
  cuota de la tarea ociosa.** Antes era un contador de vueltas en el gancho de
  reposo, tomando como 0% de carga la cuenta más alta jamás vista — lo que
  funciona y tiene un defecto que no puede medirse desde dentro: una placa que
  nunca ha estado cerca del reposo tiene una referencia infravalorada y por tanto
  una lectura optimista, para siempre. El contador de ciclos no tiene ninguna
  referencia en la que equivocarse. El gancho de reposo y `configUSE_IDLE_HOOK`
  desaparecen con él.

  Tampoco se cadencia ya desde la línea de telemetría, lo que significaba que TAB
  (pausar telemetría) pausaba también, en silencio, la medida de carga. Ahora la
  mueve la tarea de uptime, y avanza por milisegundos transcurridos en vez de por
  ser llamada exactamente una vez por segundo, así que una llamada omitida o
  duplicada no acorta ni alarga un cubo.

### Cambiado
- **El algoritmo 13 toma su escala de CT y LC en vez de una sola placa.** Salió
  con tres números medidos en un banco — R sembrado en (2,64 ns)^2, Q en 2e-6 y
  una covarianza inicial de fase de (100 ns)^2 — y en cualquier otro OCXO o
  detector son sencillamente falsos. Una placa con un detector de 300 ns
  empezaría con una previa cuatro veces más ancha que toda su banda; una de
  10 000 ns, mucho más estrecha que la verdad, rechazando lecturas buenas durante
  sus primeros diez minutos. La sesión del 27.08 muestra el segundo fallo en la
  misma placa de la que salieron las constantes: **281 rechazos y 500 s** para
  enganchar desde 1300 ns.

  En `kf_scale()` ya no hay ninguna constante. CT da las cuentas que anulan un
  nanosegundo en un segundo; LC da los ns por voltio y el rango útil; la pieza
  fija el ADC en 12 bits sobre 3,3 V, así que el cuanto propio del detector es
  `ns_per_volt * 3,3/4096` — 1,01 ns en esta placa, frente a un ruido medido de
  2,6 ns, que son dos cuantos y medio y de ahí sale la semilla de R. A partir de
  ahí:

  | era | ahora | en esta placa |
  |---|---|---|
  | semilla R (2,64 ns)^2 | (2,5 cuantos)^2 | 6,4 ns^2 (medido 6,6) |
  | suelo R 0,25 ns^2 | un cuanto al cuadrado | 1,02 ns^2 |
  | semilla Q 2e-6 | R / KT^3 | 6,6e-6 (medido 2e-6) |
  | P00 (100 ns)^2 | (media banda)^2 | (1500 ns)^2 |
  | P11 (1 ns/s)^2 | (banda cruzada en un horizonte)^2 | (15 ns/s)^2 |
  | Q de envejecimiento 1e-12 | Q / (100 KT^2) | 6,6e-12 |
  | compuerta de rearme 0,5 Hz | banda / (2 x 100 x espera) | 0,25 Hz |
  | suelo de confianza 8 ns | dos cuantos | 2,0 ns |

  Se recalcula cada segundo en vez de guardarse, así que volver a ejecutar CT o
  LC surte efecto sin reiniciar el lazo, y se imprime una vez como una línea
  `KAL: from CT/LC ...` al arrancar el filtro: una constante derivada que nadie
  puede leer es una constante que nadie puede comprobar. La semilla de Q merece
  una nota: no hay medida del paseo aleatorio de un oscilador en CT ni en LC,
  pero el filtro adapta Q de sus propias innovaciones en minutos, así que la
  semilla sólo tiene que fijar un ancho de banda sensato para esos minutos.
  `Q = R/KT^3` tiene unidades de (ns/s)^2 por segundo exactamente y cae dentro de
  un factor tres de lo que midió la sesión nocturna — dos caminos sin relación al
  mismo número, que es todo lo que se le puede pedir a una semilla.

  Medido, cinco semillas: sd de fase **1,19 -> 0,81 ns** en la planta algo-12 del
  26.08 y 1,24 -> 1,20 en la del algo-11.

### Corregido
- **El lazo apuntaba correcciones que el pin nunca recibió, y eso es el
  desplazamiento fijo de fase del registro del 27.08.** +18,7 ns mantenidos
  durante treinta y ocho minutos con el PWM inmóvil y el filtro informando de una
  rampa de -0,19 ns/s que no estaba aplicando. El recorte estaba contabilizado;
  el REDONDEO no.

  Una vez la fase está en casa, las correcciones son una fracción de LSB.
  Apuntar el `du` pedido en el estado de frecuencia le dice al filtro que ya está
  rampando a `-x0/T`; al segundo siguiente el control calcula `-(x1 + x0/T) = 0`
  y no pide nada. Si esa fracción nunca llegó al pin, el filtro está ahora seguro
  de que corrige un error de fase que nada corrige — y el lazo se aparca, en
  cualquier desplazamiento, para siempre, porque el estado que lo notaría lo
  escribe el control en vez de estimarlo de los datos.

  El arreglo no es redondear con más cuidado. Es apuntar la **diferencia entre
  los valores del DAC**, que cubre el recorte, el redondeo y la vía sub-LSB a la
  vez y que tampoco puede engañar una etapa de salida futura, y arrastrar el
  resto al segundo siguiente para que una petición sub-LSB se retrase en lugar de
  perderse — un sigma-delta de un segundo, de modo que una placa sin la vía fina
  vuelve a pedir hasta que se mueve una cuenta entera. La misma lección que el
  cruce por cero del algoritmo 12, una capa más abajo: un estado actualizado con
  un control no aplicado es un estado que miente.

  Simulado en una placa de 16 bits (`LOOPSIM_FINE=0`), desplazamiento fijo de
  fase: +0,29 -> +0,02 ns en una planta tranquila, +0,16 -> +0,04 en la del
  26.08, con sd 0,65 -> 0,55.

- **El veredicto sobre la confianza en el detector podía quedarse trabado, y se
  trabó.** Dos fallos, ambos hallados midiendo y no leyendo. Primero, la prueba
  se ejecutaba contra la EMA de frecuencia de 1 s cuando la media de 100 s aún no
  estaba; esa EMA se retrasa cincuenta segundos, así que durante un enganche dice
  que la fase debería moverse a un ritmo que era cierto hace un minuto y condena
  a un detector perfectamente sano. Ahora sólo corre con `have100`. Segundo, el
  veredicto no podía revisarse: un detector sin confianza deja el lazo sobre
  TIM2, que mantiene bien la frecuencia, así que no se espera que nada se mueva,
  ninguna ventana concluye y la condena queda para siempre sobre pruebas
  caducadas. Treinta minutos sin una sola ventana concluyente devuelven ahora el
  beneficio de la duda — y el puente de rearme ya no borra ese reloj, lo que
  recreaba el mismo bloqueo a través de la espera de 600 s. Un detector ya
  cazado se condena con una ventana fallida en vez de tres, lo que reduce a la
  mitad el coste de la revisión periódica en uno realmente congelado.

  Con el detector contra el raíl modelado como es debido (`LOOPSIM_RAIL` estaba
  en 3,27 V, que está DENTRO de la banda para un LRN de 3000 — era una prueba de
  detector congelado con el nombre equivocado), la recuperación es ahora un
  rearme en t+106 s seguido de una sesión indistinguible de una sana: sd de fase
  0,55 ns, frecuencia 0,0001 Hz. Un detector congelado de forma permanente:
  frecuencia mantenida a 0,0002 Hz.

### Añadido
- **Una identidad de compilación que no puede quedar obsoleta: un CRC-32 de la
  imagen de flash, calculado al arrancar desde la propia flash.** El banner y el
  comando `V` lo imprimen junto a la hora de compilación.

  La marca de compilación se creía, y el 26.08 mintió: dos capturas de dos
  compilaciones distintas llevaban la misma, y se fue una hora discutiendo con
  un registro que tenía razón. Nadie hizo nada mal. `__DATE__` queda grabado en
  la unidad de compilación que lo menciona, que es el sketch, y el compilador de
  Arduino no recompila una unidad cuyas fuentes no han cambiado. Editas
  `GPSDO_algorithms.cpp`, subes, y el objeto del sketch se reutiliza con la marca
  de la semana pasada dentro. Esa marca es honesta sobre cuándo se compiló el
  SKETCH y no dice nada del resto del firmware.

  Un CRC de la imagen no tiene ese problema: nada lo calcula hasta que la placa
  arranca, así que no puede salir de una caché, y cambia si cambia un solo byte
  de cualquier unidad de compilación. Dos placas con el mismo binario imprimen el
  mismo número. Cuando un registro y un recuerdo no coinciden, ése es el que vale.

  Cubre la tabla de vectores, el código, los datos de sólo lectura y los
  inicializadores de `.data` — cada byte que escribió el programador — acotado
  por `_sidata`, `_sdata` y `_edata` del enlazador. Son referencias **débiles**:
  un toolchain que los llame de otro modo informa "unavailable" en vez de fallar
  al enlazar, porque una identidad ausente es una molestia y un firmware que no
  enlaza es una avería. Unos 2,5 ms una vez al arrancar y 64 bytes de tabla.

- **`build_id.h` y `tools/bumpbuild.py`, para que la marca de tiempo también sea
  fresca.** El sketch incluye `build_id.h` sólo por su existencia: tocarlo es lo
  que obliga al compilador a rehacer el sketch, y sólo el sketch — una fracción
  de segundo, frente a la reconstrucción completa que el mismo truco costaría vía
  `build_opt.h`, donde cambiar una bandera invalida todo. `bumpbuild.py`
  incrementa el número; cualquier edición hace lo mismo, porque el compilador se
  fija en el archivo, no en su contenido. El número sale en el banner. Si nunca
  se incrementa no se rompe nada ni miente nada: la garantía es el CRC, esto es
  la comodidad.

### Cambiado
- **El sintonizador dibuja para el algoritmo 13 la estimación de fase en lugar de
  una serie que nunca envía.** El algoritmo 13 caía en la familia PID, así que el
  panel superior se titulaba "Learned drift (LSB) — LRN feed-forward" sobre una
  gráfica vacía. Ahora muestra la estimación de fase del filtro, con Vphase y sus
  guías de banda debajo, porque la pregunta que este lazo plantea más a menudo es
  si el detector está vivo. Las guías siguen ahora al panel que muestra Vphase en
  lugar de a una familia fijada en el código. `ARM` se une a las palabras de
  tendencia explicadas, y la línea Learn lleva `arm=` una vez rearmado el divisor.

### Corregido
- **El algoritmo 13 no tenía ningún puente hacia LTIC, y con el detector contra
  el raíl dejaba sencillamente que el oscilador se fuera.** Reportado desde el
  banco como la frecuencia subiendo sin parar bajo el algoritmo 13. La causa es
  estructural, no sutil: el filtro tenía UNA medida, la fase. Con el picDIV sin
  sincronizar no hay fase válida, así que no tenía medida alguna — predecía desde
  un estado todavía en cero, no aplicaba nada, y reportaba HOLD mientras el OCXO
  derivaba. Los algoritmos 11 y 12 tienen la frecuencia de TIM2 exactamente por
  esto, y el 12 lo dice con todas las letras: mientras el detector de fase está
  ciego, la frecuencia sigue leyendo verdad. Peor: lo único que podía repararlo
  —la vigilancia que rearma el picDIV— borraba su propio contador siempre que la
  fase era inválida, que es el caso para el que existía.

  **TIM2 es ahora la segunda medida del filtro**, como una actualización escalar
  más sobre un estado que ya lleva: sin inversión de matrices, sin conceptos
  nuevos, unas treinta multiplicaciones-acumulaciones adicionales. El holdover,
  el enganche desde muy lejos en frecuencia y un detector muerto dejan de ser
  casos especiales.

  **Y es lo que hace verificable al detector.** Fase y frecuencia son la misma
  magnitud derivada, así que en una ventana la fase TIENE que moverse lo que suma
  el error de frecuencia. Un detector que no se mueve cuando TIM2 dice que debe
  no está midiendo nada — que es el fallo del 26.08 a las 21:47, donde 3,116 V
  clavados se leían como un +1295 ns perfectamente válido que nunca cambiaba.
  Un filtro solo no tiene defensa: una lectura constante es una lectura
  consistente, las innovaciones se van a cero y le cree MÁS cuanto más miente.
  Esta prueba es la vigilancia del algoritmo 12 sin la conjetura — aquella
  predecía el movimiento a partir de la pendiente que ella misma acababa de
  ordenar, que es el lazo corrigiéndose los deberes; ésta compara contra un
  segundo instrumento. Un detector sin confianza se trata igual que uno contra el
  raíl, y la confianza NO se devuelve al rearmar: hacerlo readmitía un detector
  ya probado muerto y costaba 1,35 Hz en simulación donde seguir ciego cuesta
  0,01.

  El puente de rearme del picDIV es el del algoritmo 12, con su compuerta y su
  espera — rearmar sólo cuando la frecuencia está cerca, porque un rearme deja la
  fase en un desplazamiento cuantizado y con la frecuencia aún fuera vuelve al
  raíl en segundos. Al rearmar, el filtro ensancha su creencia sobre la FASE en
  vez de reiniciarse: nada de lo aprendido sobre frecuencia y envejecimiento pasó
  por el divisor, y eso es lo caro de reaprender. El algoritmo 12 tiene que tirar
  aquí todo su acumulador; esto es lo que compra llevar una covarianza.

  Medido en `tools/loopsim` contra el oscilador reproducido del registro del
  26.08, con el detector fallando como falla el hardware (el nuevo `LOOPSIM_RAIL`
  y el ya existente `LOOPSIM_STUCK`), antes y después:

  ```
                                       ANTES       DESPUÉS
    picDIV sin sincronizar            -5,06 Hz    -0,0002 Hz (1 rearme)
    congelado en +1295 ns, 300 LSB    -4,26 Hz    +0,0004 Hz
    congelado en +1295 ns, en frec.   -4,17 Hz    -0,0005 Hz
    detector sano, 1500 ns fuera      sd 209,80   sd 209,77 ns
    detector sano (5 semillas)        sd  1,23    sd  1,19 ns
  ```

  La calidad del lazo con un detector sano no cambia, que es justo el punto: nada
  de esto está en la ley de control.

- **El canal de frecuencia del simulador tenía el signo cambiado**, y pasó
  inadvertido porque nada usaba los dos canales a la vez hasta que este filtro
  tomó la frecuencia como medida. `loopsim` accionaba el detector y TIM2 desde el
  mismo error de control con la frecuencia BAJANDO al subir el PWM, lo que hace
  que la pendiente de fase y el error de frecuencia tengan el mismo signo; en esta
  placa son opuestos. Dos lazos que funcionan en el banco lo dicen de forma
  independiente — el algoritmo 11 baja el PWM cuando el oscilador se lee rápido, y
  el ajuste TIM2 del algoritmo 12 llevó `f100` a casa con pasos negativos en la
  tormenta del 16.08 — y ambos requieren que la frecuencia suba con el PWM,
  mientras que la reconstrucción de fase la tiene bajando. Ninguna medida anterior
  se mueve: el término TIM2 del algoritmo 12 está limitado muy por encima de los
  errores de frecuencia que producen estas plantas y nunca disparó.

- **El sketch no compilaba, y once configuraciones limpias no decían nada al
  respecto.** Dos errores llegaron juntos al IDE: `vApplicationIdleHook()`
  llevaba `extern "C"` en la línea anterior a la función en lugar de en la
  misma, y `setup()` llamaba a `kf_store_load()` sin la cabecera que lo declara.

  El primero merece explicación, porque no es evidente. El compilador de Arduino
  inserta un prototipo C++ para cada función que define un sketch, y su pasada
  de ctags va POR LÍNEAS: un `extern "C"` en la línea anterior no se ve, el
  prototipo se genera igualmente, y la definición de debajo — que sí tiene
  enlace C — entra en conflicto con él. FreeRTOS no declara el hook (lo llama
  desde C), así que el prototipo generado es la primera declaración y el
  compilador no tiene nada que anteponerle.

  `tools/hostcheck` no veía ninguno de los dos: compilaba todos los `.cpp` en
  once configuraciones y nunca el `.ino`. **Ahora sí**:
  `tools/hostcheck/ino2cpp.py` reproduce las dos cosas que el compilador de
  Arduino le hace a un sketch — anteponer `<Arduino.h>` e insertar los
  prototipos por líneas — y el sketch se compila y enlaza junto al resto en cada
  configuración. Deshacer cualquiera de las dos correcciones hace fallar la
  ejecución con el mismo texto que dio el IDE.

- **El algoritmo 12 era tres veces peor de lo necesario, y la causa fue una sola
  entrada en la CLI.** La sesión del 26.08: 2,25 h en el algoritmo 12 con una sd
  de fase de 41 ns, en un ciclo límite de ±70 ns y periodo de 2,3 h, frente a los
  3,0 ns del algoritmo 11 en la misma placa la misma tarde. El suelo de ruido del
  detector fue idéntico en ambos tramos — 2,47 contra 2,45 ns — así que la
  diferencia era enteramente del lazo, que es justo lo que la métrica de
  estructura lenta existe para decir.

  `MG` estaba puesto a **2,130 LSB/ns**. Ese es el `LG` del algoritmo 11, su
  propia ganancia de VCO; el `MG` del algoritmo 12 son las cuentas necesarias
  para anular un nanosegundo de fase en un segundo, y CT había medido **31,3**.
  Ambos se imprimen como «LSB per ns» y no son la misma magnitud. Cada corrección
  era por tanto **14,7 veces demasiado pequeña** — visible en el registro como
  trece correcciones que movieron el PWM cuatro cuentas en total mientras el
  control que el oscilador necesitaba se desplazaba 3,3.

  La misma entrada hizo además algo que nadie pidió. `MF 0` significaba «seguir a
  MG», así que teclear una ganancia cambió también la tabla de límites, de la
  fórmula de ruido a la tabla almacenada, cuyo límite en el nivel 6 es ~126 ns.
  El lazo corregía entonces débilmente Y demasiado tarde.

  Tres cambios, cada uno medido en vez de argumentado:

  - **La tabla de límites ya no sigue a la ganancia.** `MF 0` es ahora la fórmula
    de ruido, diga lo que diga `MG`; la tabla `MLP` editada a mano se pide con
    `MF 1`. Que la soldadura entre ambas era errónea ya se argumentó al
    introducir `MF` — la ganancia pertenece al oscilador, los límites al ruido de
    fase del emplazamiento — y solo la compatibilidad la mantenía. Esa
    compatibilidad es lo que ha costado esto.
  - **La prueba de cruce por cero se arma en ambas vías de corrección.** Se
    armaba solo en la vía del límite, con el argumento de que una corrección
    programada «no tiene un desplazamiento conocido que cancelar». Unas líneas
    antes ambas vías calculan el mismo `slew_lsb = -(p_ns/span)*lsb_per_ns` y
    ambas lo guardan, así que ese argumento describe el lazo de Alan, no este.
  - **La placa avisa cuando un `MG` puesto a mano no puede ser una decisión de
    ajuste.** Más allá de un factor cuatro respecto a lo que midió CT es un error
    de tecleo, no un ajuste. El valor se sigue usando — un experimento deliberado
    tiene que seguir siendo posible — pero tanto `MG` como el propio lazo, en su
    primer uso tras recuperar los ajustes, imprimen al lado la cifra medida. La
    vía de recuperación importa: es la que nadie prueba.

  Lo midió la nueva herramienta `tools/loopsim/`, la tercera de su especie:
  `hostcheck` pregunta si el árbol compila, `algoswitch` si un lazo arranca,
  `loopsim` si mantiene la fase. Reproduce un oscilador reconstruido de un
  registro en vez de uno inventado para la ocasión — dado el PWM aplicado y la
  fase reportada, el control que el oscilador necesitaba cada segundo sale por
  álgebra — y compila el algoritmo real dos veces, con y sin un cambio, de modo
  que comparar las columnas es comparar el cambio y nada más. Sd de fase, media
  de cinco semillas de ruido:

  ```
                          ANTES    DESPUÉS  algo 11
    ventana algo-12 26.08
      MG 0  (derivada)     3,57     2,95     3,64
      MG 2,130 (la puesta)53,81    21,06
      MG 31,3 (de CT)      6,63     2,95
    ventana algo-11 26.08
      MG 0  (derivada)     4,62     4,01     7,39
      MG 2,130 (la puesta)66,04    61,96
      MG 31,3 (de CT)     16,41     4,01
  ```

  Con la ganancia correcta el algoritmo 12 mantiene ahora **mejor que el
  algoritmo 11** en ambas ventanas — 2,95 contra 3,64 en la corta y 4,01 contra
  7,39 en la larga, que lleva cuatro veces más deriva.

  **Se escribieron dos reparaciones y se descartaron; ambas quedan anotadas en su
  sitio.** La prueba de cruce por cero no se disparó ni una vez en aquel registro
  porque la fase tardaba de 810 a 3283 segundos en cambiar de signo tras cada
  corrección, contra una ventana de renuncia de 300 s; todos los retornos la
  sobrevivieron. Sustituir esa ventana por «mantén el armado mientras la fase
  siga volviendo» es la reparación evidente y mide *peor* en la planta larga
  (4,01 → 6,76 ns), porque en una placa con deriva una fase que se acerca a cero
  es a menudo el oscilador y no el desplazamiento de esta corrección. Los
  retornos largos eran el síntoma del error de ganancia de 14,7×, no un fallo de
  la constante. Una segunda salvaguarda — armar solo cuando la fase extrapolada
  del acumulador coincide en signo con la fase en la salida — midió cero
  beneficio y tampoco está en el árbol. Una reparación descartada que no deja
  rastro se vuelve a proponer.

  Instalaciones existentes: si `MG` no es cero, compárelo con la cifra de `CT` —
  `ML` imprime ambas — y ponga `MG 0` en caso de duda. Si editó a mano los
  límites `MLP`, añada `MF 1` para conservarlos y luego `ES ALGO12`.
- **La prueba de cruce por cero devolvía un desplazamiento que nunca llegó a la
  salida.** Esta es la que hacía inservible el algoritmo 12 con la fase lejos de
  cero, y el registro del 26.08 22:41 la recoge limpiamente: después de que el
  vigilante de estancamiento resincronizara el divisor, la fase volvió
  honestamente, llegó a −50 ns, y el lazo lanzó entonces el PWM 1038 cuentas en
  un segundo. Pasó los diecisiete minutos siguientes recorriendo toda la banda
  del detector — PWM de 40348 a 41410, fase de −1600 a +20 ns, cinco
  resincronizaciones — sin entrar ni una vez en ±200 ns.

  Una corrección calcula un desplazamiento deliberado y luego limita el total
  contra la banda del detector. El cruce retira después ese desplazamiento, para
  que el oscilador quede con la frecuencia correcta Y sin error de fase. Pero el
  valor retirado era el desplazamiento CALCULADO, registrado antes del límite — y
  cuando el límite actúa, que es justo cuando la fase está lejos, ese es otro
  número. A −1500 ns en esta placa el desplazamiento calculado es de 734 LSB y
  solo 500 llegan a la salida; el cruce devuelve 734, y los 234 sobrantes son un
  error de frecuencia nuevo apuntando al otro lado. La fase sale en dirección
  contraria, choca con el límite en el raíl opuesto, y el lazo recorre la banda
  indefinidamente.

  Ahora se registra lo que sobrevivió al límite: el total limitado menos el
  término de frecuencia, que no es un desplazamiento deliberado y no se cancela.
  Entrada desde un desfase grande, reproducida sobre el oscilador de aquel día,
  media de cinco semillas de ruido:

  ```
     fase inicial       antes         después
        ±500 ns          0,6 ns       1,1 ns
       ±1000 ns          0,7 ns       1,1 ns
       ±1500 ns      4,6e6 ns         1,0 ns
  ```

  Por debajo de unos 1000 ns el límite rara vez actúa y ambas se comportan igual;
  a 1500 la versión antigua diverge siempre y la nueva se asienta por debajo de
  2 ns. El mantenimiento no cambia (3,07 ns frente a los 3,62 del algoritmo 11 en
  la misma planta) y el caso de ganancia puesta a mano también mejora:
  53,8 → 16,7 ns.

- **Un detector que ha dejado de seguir ya se detecta.** Segunda mitad de la
  tarde del 26.08. La placa se reinició directamente en el algoritmo 12 con el
  picDIV sin sincronizar: la rampa se quedó cerca de su raíl superior, con Vphase
  plana en 3,116 V a ±5 mV durante toda la captura de 5,5 minutos. Con `LRN` 3000
  la banda útil es de ±1650 ns, así que esa tensión cae cómodamente DENTRO — el
  detector informaba de unos perfectamente válidos +1295 ns que nunca cambiaban.
  El lazo creía tener fase, así que nunca armó (`arm=0` todo el rato), disparó una
  corrección de nivel 0 que saturó el límite de ±500 LSB, y ahí se quedó.

  **La prueba que se incorpora es una predicción, no un umbral.** El lazo conoce
  el desplazamiento que ordenó, así que sabe cuánto debería viajar la fase en una
  ventana: `|slew_lsb| / lsb_per_ns` nanosegundos por segundo. Eso se compara con
  lo que la fase hizo de verdad — la diferencia de las medias de dos
  semiventanas, cuyo ruido es `sigma*sqrt(2/W)` y no `sigma`, o sea 1,8 ns en vez
  de 7. Cuando la predicción es lo bastante grande para ser medible y la fase
  entrega menos de una cuarta parte, tres ventanas de 32 s seguidas, la lectura
  ya no está conectada al oscilador. Entonces se arma el picDIV y se dice por
  consola. Reproducido sobre el oscilador de aquel día con el detector congelado
  en +1320 ns, se dispara a los 229 s.

  **Se escribieron tres versiones y dos no están en el árbol.** La primera
  comparaba muestras sueltas contra una referencia y reiniciaba con cualquier
  excursión de cuatro sigmas — algo que el ruido por segundo hace casi cada
  segundo, así que nunca pasó de uno y nunca se disparó en la placa para la que
  se escribió. La segunda añadía una puerta que se negaba a actuar sobre una fase
  que aún no se había demostrado en movimiento, y se bloqueó: la puerta impedía
  la corrección cuyo trabajo era moverla. Diagnosticar, no restringir.

  **También se probó y se descartó armar en la entrada nueva**, siguiendo la
  pregunta de arranque del algoritmo 10. Se dispara cuando el detector está BIEN
  y la fase simplemente está lejos, y entonces el armado tira una medida buena:
  el divisor se resincroniza a un desfase cuantizado de unos cientos de
  nanosegundos. Además es innecesario: reproducido desde +1295 ns con detector
  sano y un error real de frecuencia, el algoritmo 12 entra solo todas las veces,
  de 17 a 19 cruces por cero, de vuelta dentro de ±17 ns, sin armar ni una vez.
  Armar no es gratis, «la fase está lejos» no es prueba de que el divisor se haya
  perdido, y el lazo no necesita ayuda mientras el detector diga la verdad.

- **El acumulador se descarta cada vez que se arma el picDIV.** Armar
  resincroniza el divisor con el flanco de 1PPS, así que toda fase ya presente en
  la jerarquía se midió contra una alineación que ya no existe; conservarlas
  mezcla dos ceros distintos. Simulado, la primera corrección tras un armado
  salió a −436 LSB desde una prueba de nivel 3 que era mitad anterior y mitad
  posterior al salto. El `s_mla_post_arm` existente no cubre esto — mantiene el
  transitorio de aterrizaje FUERA del acumulador, pero el acumulador ya estaba
  lleno.
- **Cambiar de algoritmo ya reinicia el lazo al que se cambia.** Ninguno lo
  hacía, y a ninguno se le había pedido: cada lazo guarda su estado en estáticas
  de función, y una estática no sabe que el operador ha escrito `LA 12`.
  Reportado en el banco — algoritmo 11 en LOCK, cambio a 12, y el 12 se quedaba
  en nivel 0 con cero correcciones y el picDIV sin armar.

  Tres mecanismos distintos, una sola causa. El **algoritmo 12** quedaba con
  `s_mla_returning` puesta, la bandera que una corrección levanta mientras su
  desplazamiento deliberado devuelve la fase a cero; esa bandera bloquea AMBAS
  vías de corrección (la prueba de límite por nivel y la planificación `MR`) y
  el temporizador de 300 s que la libera solo avanza mientras el 12 es el lazo
  en marcha — así que salir a mitad del desplazamiento y volver suprimía toda
  corrección hasta que ese temporizador expiraba, con `level=0 corr=0` en la
  telemetría y nada que lo explicara. Su jerarquía de acumuladores conservaba
  además sumas de fase anteriores al cambio, de modo que la primera corrección
  que sí disparaba actuaba sobre pruebas de hacía minutos. El **algoritmo 10**
  mantiene `integ` como objetivo ABSOLUTO de PWM, es decir una tensión de
  control elegida para condiciones quizá de hace horas, y con `prev_state`
  marcando todavía LOCK la transición de entrada nunca ocurre — así que
  `ltic_autotune()` no se ejecuta y el picDIV no se arma nunca. Los
  **algoritmos 3–9** arrastraban sus integrales PID, lo que en la primera
  actualización tras el cambio es un escalón de corrección que nadie pidió.

  El gancho vive en `adjustVctlPWM()` y no en el manejador de `LA`, porque es la
  única vía por la que pasa todo cambio: la CLI, la recuperación de ajustes al
  arrancar y cualquier otra cosa que escriba `gCtrl.active_algo`. Un gancho en
  el comando se habría perdido la recuperación — justo el caso que nadie prueba.
  Cada lazo toma la bandera una vez y limpia su propio estado; los lazos
  antiguos reutilizan el vaciado de búfer circular que ya tenían.

  Lo que SOBREVIVE deliberadamente a un reinicio es todo lo que los lazos han
  MEDIDO de la placa: los LSB por ns del algoritmo 12, su suelo de ruido del
  detector y sus umbrales medidos, y la estimación de ruido del algoritmo 10.
  Eso describe el hardware, no la ejecución anterior, y reconstruirlo costaría
  minutos a ciegas en cada cambio. Los contadores de sesión se borran por la
  razón contraria: «cero correcciones desde el cambio» solo es un hecho legible
  si la cuenta empieza en cero.

  Una cosa que NO era un fallo: que el algoritmo 12 no arme el picDIV al entrar
  desde un algoritmo 11 enganchado. Solo arma cuando el detector está ciego y la
  frecuencia está cerca (`!have_phase && |f| < 0,5 Hz`); llegando desde un
  enganche la fase es válida, así que no hay nada que armar y mover el divisor
  solo lanzaría la fase a un desfase cuantizado. Ahí `arm=0` es el lazo
  funcionando.

  Verificado antes de enviarlo, no después del siguiente registro. Nueva
  herramienta `tools/algoswitch/run.sh`: compila `GPSDO_algorithms.cpp` para el
  PC dos veces — tal como está y con `algo_take_restart()` forzado a false, que
  es el código de antes — y ejecuta ambas contra una placa simulada
  (319,5 µHz/LSB, detector a 1252 ns/V, LPOL −1). La misma secuencia de cambios,
  saliendo del 12 a mitad del desplazamiento: antes, 30 minutos después de
  volver seguía batiéndose en el nivel 2 con 308 ns de error de fase; después,
  se asienta en el nivel 7 con 4 ns. Entrando en el algoritmo 10 con la fase a
  1200 ns fuera de la rampa: antes, el LOCK persistido se creía y se mantenía;
  después, se vuelve a comprobar, se degrada a ACQ y se rearma el divisor. Un
  enganche centrado se conserva en ambos — se trata de comprobar la afirmación,
  no de estropear una buena.
- **Errata del manual + soporte de receptores clon.** La sección DFU cubre
  ahora las placas WeAct v3.1 actuales, con *botón* BOOT0 en vez de jumper
  (mantenga BOOT0 al conectar el USB y luego suéltelo — la receta
  «mantén y pulsa NRST» que circula por internet no funciona), y la Parte 3
  ganó un párrafo sobre elección de módulo GNSS: los clones chinos de u-blox
  ignoran la configuración binaria y algunos pierden el auto-baud con el
  chorro de tramas sin respuesta, hasta que la nueva sonda tras el túnel `T`
  los rescata (informe de campo: Solder_Junkie). Nuevo conmutador de
  compilación `GPSDO_FAKE_UBLOX` (apagado por omisión): solo sonda de baud,
  cero configuración UBX — el lazo no pierde nada esencial, al PPS nunca le
  importó UBX; desaparecen el silenciado de NMEA, el modo estacionario, el
  survey-in/Time Mode y `qErr`.
- **Los algoritmos 11 y 12 ya no adivinan la polaridad del EFC.** Trataban un `LPOL` sin fijar como +1 y actuaban — en una placa con EFC invertido cada corrección empujaba al revés. Ahora esperan con un aviso de una línea hasta fijar `LPOL ±1` (instalaciones 11/12 existentes: fije `LPOL` una vez y `ES LTIC`).
- **La ayuda de `ES` ocultaba el grupo `ALGO12`.** Ambas líneas de ayuda (la
  lista principal de `H` y la página `H TZ`) decían `obj: TZ/PID/LTIC/FLAGS/ALGO/PO`,
  cuando el analizador acepta `ES ALGO12` desde que existe el bloque del
  algoritmo 12 — siguiendo la ayuda, el usuario no descubriría el grupo que
  persiste MG/MR/MF/MFT y la tabla de límites por nivel, mientras las pistas
  `[not saved — run 'ES ALGO12']` señalaban un comando que la propia ayuda no
  reconocía. Ambas líneas ya listan `ALGO12`. En la ayuda del sintonizador
  `ES` ya era correcta, pero `FR 0|1` seguía descrito como interruptor y la
  sección de PID arrastraba la entrada inalcanzable `LRN 0|1|R` — corregido
  para coincidir con el firmware.
- **La escritura no bloqueante del informe silenciaba la telemetría de 1 Hz
  por USB CDC.** El guard added para la falla «enchufas el USB y la pantalla se
  congela» preguntaba `availableForWrite()` una sola vez y descartaba el
  informe ENTERO cuando devolvía menos que su tamaño. Por USB CDC eso es
  todos los informes: la cola TX de `USBSerial` mide
  `USB_FS_MAX_PACKET_SIZE * CDC_TRANSMIT_QUEUE_BUFFER_PACKET_NUMBER` = 64 × 2 =
  **128 bytes** (valores por omisión de stm32duino 2.12.0) y el informe de
  lectura ocupa 400+. El arranque y la CLI seguían funcionando — líneas cortas,
  otra ruta — así que una placa que acababa de registrar sin problemas por
  UART (búfer TX de 512 B desde `build_opt.h`, donde el informe cabía) enmudecía
  al pasar el registro a USB.

  Ahora el informe se escribe POR TROZOS no mayores que el espacio que el
  puerto declara, con un presupuesto de 25 ms: un host que lee se lleva el
  informe entero en pocas iteraciones; un host que no lee pierde el resto
  tras el presupuesto y la pantalla sigue viva. `room == 0` se interpreta como
  «llena, espera», nunca como permiso para escribir a ciegas — con la cola CDC
  llena `USBSerial::write()` gira mientras el host siga conectado, que es
  exactamente la congelación que el guard debe impedir. La cola TX CDC se
  amplía además a 1 KB (`-DCDC_TRANSMIT_QUEUE_BUFFER_PACKET_NUMBER=16` en
  `build_opt.h`; la macro tiene `#ifndef` en la librería USBDevice, verificado
  en 2.12.0), de modo que un host sano tiene ~2,5 s de margen y no se descarta
  nada; la escritura por trozos queda como red de seguridad para un host
  conectado pero sin leer, al que ningún tamaño de búfer salva.
- **El enlazado fallaba con `GPSDO_LTIC` desactivado, incluso tras la corrección
  de cabecera anterior.** `g_freq_damp_win_dpll` y `g_freq_damp_win_lock` — las
  ventanas de amortiguación FA / FAD / FAL — se definían dentro del bloque
  `GPSDO_LTIC` de `gpsdo_tasks.cpp`, pero forman parte del bloque de ajustes
  persistido y la CLI las imprime y las fija incondicionalmente, así que
  `settings_store.cpp` y `gpsdo_cli.cpp` las referencian en cualquier
  configuración. Cuatro bytes de RAM frente a un firmware que no se puede
  compilar sin detector de fase no es un intercambio que merezca la pena; las
  definiciones salen de la guarda.
- **El firmware no compilaba con `GPSDO_LTIC` desactivado.**
  `GPSDO_algorithms.cpp` define el estado, los globales y los accesores del
  algoritmo 12 *fuera* de su propio bloque `#ifdef GPSDO_LTIC`, y
  `gpsdo_cli.cpp` los lee incondicionalmente — pero todas esas declaraciones
  vivían *dentro* del bloque `#ifdef GPSDO_LTIC` de `GPSDO_algorithms.h`.
  Desactivar el detector producía catorce errores «was not declared in this
  scope» desde `GPSDO_algorithms.cpp:1437` y todo el grupo `ML`/`MLP`/`MG`/`MF`
  de la CLI. Aparte, el `#endif` que cerraba la guarda alrededor de
  `multi_level_accum()` estaba una línea *por encima* de la llave de cierre de
  esa función, así que con la guarda desactivada la llave quedaba huérfana.
  Nadie se había topado con ello, porque todas las placas de este diseño llevan
  el detector — el primero en compilar sin uno fue Dave (Solder_Junkie) en
  EEVblog, cuya placa con M8N no tiene etapa de entrada TIC. Una declaración no
  cuesta nada cuando la definición no está, así que la guarda cubre ahora las
  dos funciones que realmente necesitan el hardware y nada más. Verificado en
  ambos sentidos: el árbol compila y enlaza limpio con `GPSDO_LTIC` activado y
  desactivado, y ningún símbolo definido sólo bajo la guarda se referencia
  desde fuera de ella.
- **Una escritura bloqueante en el CDC USB congelaba la pantalla.**
  `vDisplayTask` gobierna el OLED, el LCD, el TM1637 y el TFT *y además* escribe
  el informe de telemetría de 1 Hz, y `USBSerial::write()` del núcleo STM32duino
  gira en el sitio mientras el endpoint está ocupado durante todo el tiempo que
  el host siga conectado. Un host que había enumerado el puerto pero no lo
  vaciaba detenía por tanto esa tarea en seco, dentro de la escritura, al otro
  lado del tiempo límite de 30 ms del mutex de serie — así que el síntoma
  visible era una pantalla congelada, que se lee como una placa colgada y no lo
  era en absoluto: las tareas de frecuencia y control no tocan el puerto serie y
  siguieron disciplinando el oscilador todo el tiempo. No había ni una sola
  guarda `availableForWrite()` en todo el firmware. El informe pide ahora sitio
  primero y descarta la línea entera si no cabe; la telemetría es un flujo en
  vivo, no un registro, y el siguiente informe llega en un segundo. `TeeSerial`
  ha recibido su propio `availableForWrite()`, que devuelve el menor de sus dos
  puertos, porque el que hereda de `Stream` devuelve 0 y silenciaría por
  completo una compilación `GPSDO_BLUETOOTH_PARALLEL`. Informado por Dave
  (Solder_Junkie) en EEVblog.
- **El uptime se contaba con un temporizador libre del MCU, en un reloj
  disciplinado por GPS.** Medido sobre trece capturas de dos placas, de 1 a 21
  horas cada una: el uptime impreso ganaba sobre el UTC impreso entre +129 y
  +169 ppm, mejor estimación **+159 ppm** de los tres registros más largos
  (+12 s en 20,8 h, +13 s en 22,9 h, +7 s en 11,9 h). Ambas placas coinciden,
  así que no es tolerancia del cristal: el tic de 2 Hz que movía el contador
  simplemente no es de 2 Hz.

  Ese error de ritmo producía también el jitter de ±1 s, que es lo primero que
  se nota: el informe se imprime con el PPS y el contador avanzaba con TIM9, así
  que los dos flancos se deslizaban uno sobre otro cada ~6530 s (= 1/159 ppm) y
  cada cruce lanzaba una ráfaga de segundos repetidos y saltados. Las ráfagas del
  registro del 19.08 empiezan en 325, 6854, 13383 y 19907 s — separación 6529,
  6529, 6524.

  El uptime lo avanza ahora el PPS validado, en el mismo punto donde se
  incrementa `ppscount` — que es además el evento que dispara el informe, de
  modo que el valor impreso no puede ser un batido entre dos relojes.
  `vUptimeTask` mantiene el reloj sólo en holdover, tras más de 1,5 s de
  silencio del PPS. Simulado contra un cristal 159 ppm rápido: exactamente
  86 400 s en 24 h enganchado, exactamente 3600 en una hora de holdover puro, y
  error cero a lo largo de 20 ciclos de caída y de una hora con el 2 % de los
  pulsos ausentes (`tools/uptime_test.cpp`).

- **Dos pérdidas silenciosas en la ruta antigua del uptime.** Tomaba el mutex
  del uptime con un tiempo límite de 5 ms y hacía `continue` al fallar,
  descartando ese segundo sin dejar constancia de que se debía; y contaba los
  tics de medio segundo por paridad, que un `give` perdido de un semáforo
  binario invierte. Ninguna de las dos existe ya: no hay mutex, y lo que se
  cuenta son milisegundos transcurridos, de modo que un tic perdido, tardío o
  duplicado salen igual, y una tarea bloqueada un minuto recupera el minuto.

- **El tic de corrección de LOCK usaba `ppscount % period` con un periodo que
  podía cambiar.** La forma con módulo sólo es correcta con periodo fijo, y la
  cota de cadencia anterior lo convierte en cualquier cosa menos eso: con
  `LIV 300` y una cota de ~110 s el tic caía en múltiplos de lo que `period`
  fuese ese segundo, lo que en una simulación de 6 h dio intervalos de 7 s a
  551 s y una MEDIANA de 300 — la cota calculaba el número correcto cada segundo
  y casi nunca llegaba a usarlo. LOCK se condiciona ahora al tiempo transcurrido;
  ACQ y DPLL conservan el módulo, con sus periodos fijos. Confirmado en
  hardware: todos los intervalos entre correcciones del ensayo del 21.08 son
  múltiplos exactos del ajuste de 30 s, salvo un intervalo de 12 s durante el
  asentamiento en el que la cota actuó legítimamente.

- **El límite de paso de LOCK es por CORRECCIÓN, no por segundo.** El límite de
  4 mHz concedía al lazo, a una cadencia de 300 s, la trigésima parte de la
  autoridad que tenía a 30 s, con la misma deriva que cancelar; el integrador se
  quedaba contra el límite corrección tras corrección y sobrepasaba al alcanzarlo
  (RMS de fase simulado 174 ns con `LIV 300`, frente a 34 con esto corregido). El
  límite tiene ahora un suelo en cuatro veces el paso de frecuencia que la prueba
  de pendiente acaba de calcular, y no cambia en una placa sin pendiente
  resoluble.

- **Ambas longitudes de ventana se daban por supuestas iguales a
  `lock_interval_s`.** No lo son en cuanto la cota de cadencia puede acortar el
  intervalo: en una placa que pide 300 s y corre a 73, la pendiente salía cuatro
  veces pequeña y la extrapolación llegaba cuatro veces demasiado lejos. Ambas
  longitudes se leen ahora del contador de PPS.

- **El giro de ventana estaba dentro de la prueba del par, de modo que LOCK no
  habría hecho absolutamente nada.** Tras el reinicio de muestras en DPLL→LOCK
  la ventana antigua está vacía, así que la prueba no corría, así que el giro no
  ocurría, así que la ventana antigua seguía vacía. Sobrevivió a la simulación
  sólo porque el simulador sembraba la primera ventana a mano — una diferencia
  entre modelo y firmware justo donde el modelo existía para descartarla. El
  giro es ahora incondicional en cuanto hay una ventana nueva.

- **El rearme del picDIV entraba directo al PI.** El divisor deja la fase en un
  desplazamiento cuantizado — unos ±3 µs en esta construcción — y ese salto no es
  un error de fase que el lazo deba responder. El algoritmo 12 lo omite desde
  v1.05; el lazo de tres etapas armaba en tres sitios distintos y no omitía nada.
  Los tres apagan ahora el detector durante 5 s.

- **Los dígitos de frecuencia cambiaban de color sólo con `LOCK`**, así que el
  algoritmo 12 — que informa `CORR` y `ZC` — mostraba color de no enganchado
  estando enganchado. La guarda de eco obsoleto era además de ±0,050 Hz frente a
  una media de 10 s cuantizada a 0,1 Hz, así que una sola cuenta legítima se leía
  como eco viejo; ahora es ±0,150.

- **Todas las gráficas del sintonizador estaban comprimidas 4:1 en el eje
  temporal.** Al búfer de tiempo compartido se añadía cada vez que *cualquier*
  campo se extraía de una línea — cuatro de las seis líneas de un bloque de
  telemetría — mientras que cada serie individual recibía una muestra por
  segundo. Los dos se llenaban por tanto a ritmos distintos, y el código de
  dibujo emparejaba las N muestras más recientes de una serie con las N marcas
  de tiempo más recientes, que cubrían sólo el último cuarto del intervalo que
  ocupaban esas muestras. Medido sobre la captura del 21.08: 1725 segundos de
  telemetría, 6872 muestras de tiempo. El búfer de «30 h» eran 30 h de fase
  contra 7,5 h de reloj, y el indicador de «segundos guardados» mostraba el
  cuádruple de la verdad. El tic es ahora la línea `Up:`, impresa exactamente una
  vez por segundo por todos los algoritmos, y cada serie se rellena hasta él, de
  modo que las longitudes coinciden por construcción y no por casualidad.
- **`HDOP:TIME` se descartaba por no ser analizable.** Un LEA-T que ha
  completado el survey-in informa de su modo de fix en el campo HDOP, y esa
  bandera es el más útil de los dos datos — es el modo en que el 1PPS merece
  confianza. Ahora pasa tal como se escribió.

### Añadido
- **`tools/hostcheck/` — compila y enlaza todas las combinaciones de
  interruptores en un PC.** Tres fallos de compilación seguidos salieron de una
  sola persona compilando sin detector de fase, cada uno ocultando al siguiente,
  y el último era un error de ENLAZADO que ninguna lectura de un solo archivo
  habría atrapado. Esto pasa el compilador del anfitrión por siete
  configuraciones en unos treinta segundos e informa de cualquier símbolo que
  exista en una y no en otra. No sustituye a una compilación de Arduino —los
  stubs sólo llegan a satisfacer los `#include` y el objetivo ARM no se ejercita—
  pero la clase de fallo que atrapa es exactamente la que costó tres idas y
  vueltas.

- **Umbrales por nivel medidos para el algoritmo 12 (`MF`, `MFT`).** La tabla
  `auto` no era adaptativa: sigma se clava en su suelo de 5 ns en cualquier placa
  de este diseño, así que la tabla salía idéntica en todas partes, y su escalado
  por niveles supone ruido de fase blanco (exponente 0,5) donde ambas placas de
  aquí miden 0,95–1,03. `MF 3` sustituye la suposición por una EMA por nivel del
  estadístico de prueba, un ajuste por mínimos cuadrados del exponente y un
  cuantil en el intervalo objetivo que fija `MFT`. `ML` informa de qué fuente
  está en uso, del exponente ajustado y del número de niveles. Verificado contra
  la propia salida `ML` del firmware y contra dos registros de hardware fuera de
  línea; **todavía no en lazo cerrado** — esa medida está pendiente, y en la más
  silenciosa de las dos placas la tabla medida reprodujo PEOR que la supuesta
  (RMS mediano de 13 min de 11,6 ns frente a 5,5), porque las dos tablas hacen
  preguntas distintas.
- **Anonimización de la posición GPS en el sintonizador.** Una casilla, fijada al
  abrir el fichero de captura y deshabilitada mientras se registra, sustituye
  Lat/Lon/Alt en el log capturado y escribe una cabecera de procedencia de dos
  líneas. Se conservan el número de satélites y el HDOP.
- **`tools/lock_sim_algo10.py`** — el simulador de la etapa LOCK del que salen
  las cifras anteriores, para que puedan comprobarse de forma independiente.
- **El sintonizador escribe CSV además del log crudo, y guarda una semana.**
  Nació como herramienta de ajuste y así se presenta, pero se está usando como
  registrador, y un ensayo de estabilidad que termina porque el búfer dio la
  vuelta es un ensayo que hay que repetir. El historial de las gráficas pasa de
  30 h a 604 800 muestras — una semana al ritmo de telemetría de 1 Hz — y un
  desplegable junto a **Start logging** elige *Full log*, *CSV only* o *Both*,
  fijado mientras el archivo esté abierto igual que la casilla de redacción.

  El CSV es una fila por segundo de telemetría y lleva lo que todo análisis de
  estos registros ha necesitado realmente, no todo lo que imprime el firmware:
  `utc, up_s, algo, state, dph_ns, qerr_ns, vphase_v, pwm, f10, f100, ph_ns,
  level, corr, sig_ns, zc, bmp_c, sat, hdop`. Unos 65 MB por semana frente a 217
  del log completo. `Vctl` se omite porque es `pwm` a través de una red RC y
  `pwm` es la cifra exacta; humedad, presión y los raíles del INA se omiten
  porque en todas las capturas hasta ahora nunca se han movido lo bastante como
  para explicar nada. No hay columnas de posición en absoluto, así que un CSV
  está redactado por construcción diga lo que diga la casilla.

  El constructor de filas no supone nada sobre el orden de las seis líneas del
  bloque de telemetría, porque ese orden no es fijo — la línea de sensores la
  imprime una tarea distinta de la del lazo, y una captura del 20.08 la tiene al
  final donde una del 21.08 la tiene al principio. Una fila se cierra en cuanto
  una línea intenta escribir un campo ya presente, lo que sólo puede significar
  que ha empezado el segundo siguiente.

- **Tres secciones del manual que se ganó el responder dos veces a lo mismo.**
  *10.1 Cómo informar de un problema* pide las cuatro cosas que ha necesitado
  aquí todo diagnóstico — el registro de arranque como texto, el
  `gpsdo_config.h` compilado, qué módulo GNSS (de tiempo auténtico, de
  navegación auténtico o clon) y cuánto cielo ve la antena — más la única
  comprobación que conviene hacer primero: un banner sin línea
  `compiled <fecha>` significa un build anterior a v1.05, y varios informes
  resultaron ser fallos ya corregidos. *Cómo dejar el survey fijo* (Parte 3.2)
  explica hacer el survey una vez en u-center V8.29 y guardarlo en la
  configuración del módulo respaldada por batería, lo que supera el compromiso
  de 300 s / 5 m del firmware y sobrevive a los cortes de alimentación —
  recomendación de Alan Cashin y la precisión más barata del montaje. Y
  *Apéndice C — Glosario* define los veintiún términos que este proyecto usa en
  un sentido concreto, de ADEV a ZC, porque la mitad significan otra cosa en
  otros sitios.

---

## [v1.05-rtos] — 2026-08-20

El algoritmo 12, hecho funcionar. Salió en v1.04 con la aritmética correcta y
cinco fallos independientes en la maquinaria que la rodea, cada uno de los cuales
ocultaba al siguiente. El lazo mantiene ahora la fase en 5–8 ns RMS a lo largo de
23 horas con un único rearmado del picDIV, frente a los 10–23 ns de la mejor
referencia anterior — y cada corrección de abajo se simuló antes de grabarla,
porque los dos cambios de este proyecto que salieron solo con razonamiento
resultaron ambos equivocados.

### Corregido
- **El estimador de ruido solo podía descender.** La puerta de valores atípicos
  era `dp_lim = 5*sigma`, leída de la propia estimación que alimentaba: en cuanto
  sigma era pequeña, toda diferencia lo bastante grande como para elevarla se
  rechazaba por atípica. Medido el 14.08 — `sig` marcó exactamente 2 ns durante
  las 1020 muestras de una serie, y con los límites por nivel derivados de ella
  la jerarquía quedó clavada en el suelo de 100 unidades: 79 de 80 correcciones
  dispararon en el nivel 0. Un acumulador multinivel que nunca abandona el nivel
  cero no lo es. La puerta es ahora absoluta (300 ns), y los atípicos reales para
  los que existía — diferencias tomadas a través de un hueco NOPH/SYNC/rearmado
  — se excluyen estructuralmente con una bandera de contigüidad en lugar de
  estadísticamente. Sigma tiene un suelo de 5 ns, por debajo del cual este
  detector no resuelve honestamente.
- **El término de frecuencia tenía el signo invertido.** Llevaba `+polarity`,
  copiado de la rama de frecuencia del algoritmo 11 — pero esa rama lee TIM2, y
  el propio comentario del algo 11 en este firmware recoge el hallazgo de
  hardware de que TIM2 y el detector LTIC tienen orientación opuesta en este
  cableado. La pendiente `f_nss` no es una lectura de TIM2: es la derivada de los
  mismos valores del acumulador que producen el término de fase, del mismo
  sensor. Una magnitud y su propia derivada temporal, medidas por un solo sensor,
  no pueden requerir signos de realimentación opuestos. El `cvPWM` de Alan
  coincide: pasa fase y pendiente por una sola conversión y las suma. Con la
  planta medida en vez de supuesta (+319,5 µHz/LSB, de regresar la media de 100 s
  del PWM contra la media de frecuencia de 100 s impresa, correlación 0,999 a
  retardo cero), el signo antiguo daba `d(phase_rate) = +0,4·f_ns`. Eso es
  realimentación positiva.
- **`s_mla_wait` nunca se ponía a cero.** Aparecía exactamente dos veces en el
  fichero, en su declaración y en el `++` de la prueba de abandono, y nunca
  volvía a cero. Así que unos cinco minutos después de arrancar superaba 300 y la
  prueba de abandono disparaba en el mismo segundo en que se alzaba la bandera,
  lo que mataba las dos cosas que esa bandera controla: la corrección por cruce
  por cero y la supresión de nuevas correcciones mientras un deslizamiento aún
  lleva la fase a casa. La serie que lo encontró: `zc` = 7 en 76 minutos, todos
  dentro de los cinco primeros, y 1072 de 1174 correcciones exactamente a dos
  segundos, que es la cadencia desnuda del nivel 0 sin nada que la frene. El
  mecanismo de cruce por cero, por tanto, nunca había funcionado más allá de los
  primeros minutos de ninguna serie desde que se introdujo.
- **El rescate FLL era un lazo bang-bang y no podía ser otra cosa.** Su paso era
  `-f*lsb_per_hz*0,10` limitado a ±64, que satura en |f| = 0,256 Hz, mientras que
  la puerta que tenía debajo solo abría a 0,3 Hz — la parte proporcional no podía
  actuar nunca. Accionado una vez por segundo desde una media de 100 s, unos 50 s
  de retardo, eso da 64 LSB/s × 50 s = 3200 LSB de recorrido antes de que la
  medida responda: 1,0 Hz de sobrepasamiento. Ambas cifras están en los registros
  (462 de 655 pasos consecutivos exactamente ±64; PWM barriendo 12 845 LSB;
  `f100` oscilando de −1,29 a +1,55 Hz). Ahora aplica la corrección calculada
  entera una vez y espera lo que necesite refrescarse la media de la que
  provino, a dos velocidades: la media de 10 s mientras el error es grande, la de
  100 s cuando es pequeño, con la espera siempre igual a la ventana en uso. La
  puerta pasó de 0,3 Hz a 0,05 Hz, porque por encima de 0,147 Hz la fase recorre
  toda la banda del detector de ±940 ns dentro de un solo horizonte de 64 s — la
  puerta antigua dejaba una zona muerta de 0,147 a 0,3 Hz en la que el lazo de
  fase no conseguía una mirada lo bastante larga y el FLL daba su trabajo por
  hecho.
- **`instant_offset` desbordaba.** `FREQ_LOWER`/`FREQ_UPPER` admiten ±500 Hz y el
  campo era `int8_t`, así que todo lo que pasara de ±127 alimentaba basura a
  cualquier puerta que lo leyera. Ahora `int16_t`, en los tres ficheros que lo
  tocan — la estructura, la conversión que lo rellena y la instantánea que lo
  copia. Arreglar solo uno habría compilado limpiamente dejando el desbordamiento
  en su sitio.
- **Las ramas de frecuencia y de FLL tomaban el signo de un menos incrustado.**
  Correcto únicamente porque `LPOL` vale −1 en esta placa; realimentación
  positiva en una placa con `LPOL +1`. Ambas toman ahora la `polarity` de la
  placa, que aquí evalúa idéntico y en otras partes correcto.
- **El dithering escribía solo una de sus dos tablas DMA.** El doble búfer
  alterna en cada pasada, así que la otra tabla — todavía con el código anterior
  — se reproducía hasta la escritura siguiente, y la salida alternaba entre el
  código viejo y el nuevo a unos 3 Hz (una pasada son 2^(24−N) periodos de
  portadora = 167,8 ms sea cual sea N). Un filtro de dos polos a 0,8 Hz atenúa
  3 Hz solo 14×. Ahora se rellenan ambas tablas, bajo un mutex, porque
  `pwm24_write()` se alcanza tanto desde ControlTask como desde CliTask y dos
  rellenos concurrentes de una misma tabla se entrelazan en una reproducción rota
  de 168 ms. Escribir la tabla que el DMA está leyendo es seguro por
  adelantamiento: el relleno escribe una entrada cada pocos microsegundos donde
  el DMA consume una cada 81,9 µs.
- **`PO` y `AO` no admitían el valor cero.** La comprobación de rango era
  `v >= −3000 && v <= 3000 && v != 0.0f`, de modo que el único valor que un
  usuario querrá con más probabilidad era el único rechazado. Rangos corregidos a
  ±5000 Pa y ±3000 m, y ambos llevan ya sus unidades en la ayuda y en el eco.

- **La placa no siempre arrancaba en frío, y el raíl de 3,3 V nunca fue la
  causa.** `ubx_poll_svin_nav()` llamaba a `vTaskDelay()` incondicionalmente. Su
  gemela `ubx_poll_svin()` lleva la guarda y el comentario que la explica —
  *"before vTaskStartScheduler() this must not be vTaskDelay(): calling it with
  no scheduler hangs the system"* — y la corrección entró en una de las dos y no
  en la otra.

  Antes de que exista el planificador, `vTaskDelay()` escribe a través de
  `pxCurrentTCB`, que todavía es `NULL`, así que la placa entra en hard fault y
  el manejador por defecto gira con las interrupciones desactivadas: sin salida,
  sin watchdog, nada salvo el botón de reset. Los ganchos de fallo de FreeRTOS
  añadidos en v1.04 no pueden atraparlo — necesitan un núcleo en marcha.

  Se escondía detrás del orden de llamadas en `gpsdo_gps_init()`: NAV-SVIN sólo
  se consulta cuando TIM-SVIN no respondió dentro de su ventana de 500 ms. Un
  receptor que ya está funcionando responde y la placa arranca — es el caso tras
  un reset, porque el receptor conserva su propia alimentación. Uno que todavía
  está arrancando no responde, y la placa se queda muerta. Ese es el caso del
  encendido en frío, y esa asimetría es la razón por la que esto pareció durante
  mucho tiempo una alimentación que se hundía mientras subía el raíl.

  Encontrado en un registro con cuatro arranques consecutivos, cada uno
  terminando tras `UBX: CFG-NAV5 ACK` y antes de `LEA-T: starting survey-in`, con
  la causa de reset leyendo `PIN/NRST` todas las veces — el botón del operador.
  El decodificador imprime `POWER-ON/BROWN-OUT` y una línea sobre revisar el raíl
  de 3V3 cuando la culpa es de la alimentación, y no apareció ni una sola vez.
  Un fallo de alimentación no se detiene cuatro veces en la misma línea de
  código.
- **Los dígitos de frecuencia no seguían el lock del algoritmo 12.** La lógica
  del color tiene una rama autoritativa para los lazos que publican un estado en
  vivo, y el algoritmo 12 no estaba en la lista — así que caía en la rama de las
  medias de frecuencia, que es precisamente lo que el comentario sobre esa rama
  dice que el verde no debe ser.

  Medido sobre una serie de 2,99 h: el lazo y el color discreparon en el
  **15,0%** de las muestras, y en todos esos casos el lazo estaba LOCKED con los
  dígitos BLANCOS, nunca al revés. El lazo alcanzó LOCK a los 108 s y los dígitos
  se pusieron verdes a los 1041 s. Quince minutos de un oscilador disciplinado
  con aspecto de no estarlo, en cada arranque, porque hasta que se llena la media
  de 1000 s esa rama no tiene con qué juzgar y `locked` es falso por
  construcción.

  El algoritmo 12 toma ahora su color de su propia tendencia, como el 10 y el 11.
  `CORR` y `ZC` cuentan como lock: son estados de un segundo que significan que
  el lazo está haciendo su trabajo, el mismo razonamiento por el que no
  reinician `s_mla_quiet`. Sin eso los dígitos parpadearían en blanco una vez por
  corrección — dieciséis veces en las tres horas medidas. La concordancia es
  ahora del 100%.
- **La guarda de «eco rancio» estaba puesta en medio conteo.** Retira el lock
  basado en la media larga cuando la media de 10 s se ha desviado, y el umbral
  era ±50 mHz. Pero la media de 10 s es un conteo de ciclos durante diez
  segundos, así que su granularidad es 0,1 Hz: a lo largo de tres horas tomó
  exactamente tres valores — −100, 0 y +100 mHz — y nada intermedio. Un umbral de
  50 mHz no significaba entonces «dentro de 50 mHz», sino «el contador debe leer
  exactamente 10 000 000», y un conteo en cualquier dirección mataba el verde.
  Eso es el 8,3% de las muestras asentadas y el 46% de la discrepancia anterior.
  Ahora ±0,15 Hz: un conteo completo más medio de margen, de modo que un temblor
  de un conteo pasa y una pérdida real de disciplina — muchos conteos, que es
  para lo que existe la guarda — sigue sin pasar. Los algoritmos 0-9 llevan la
  misma guarda y reciben la misma corrección.

### Añadido
- **Una puerta por nivel sobre el término de frecuencia.** El ruido propio de la
  pendiente es `sd(f_nss) = sigma · 2^((1−3L)/2)`, así que en el nivel 0 es
  1,41·sigma de ruido puro escalado por 12,5 LSB por ns/s, frente a los 0,39 LSB
  por ns del término de fase — una ventaja de 32:1 a favor de la magnitud
  equivocada. El registro mostró lo que eso compraba: el 46% de las correcciones
  chocaba contra el límite de ±470, una de ellas con la fase leyendo exactamente
  0 ns y la corrección a fondo de escala. El término se usa ahora desde el nivel
  3 hacia arriba, donde esa misma estimación está promediada sobre pares de 16 s
  y vuelve a ser una medida.
- **Un ajuste fino de frecuencia desde TIM2.** Cuando la media de 100 s indica
  más de 0,03 Hz, la componente de frecuencia de la corrección se toma de esa
  medida en lugar de la pendiente del acumulador. En régimen permanente está
  dormido — en una simulación de 10 h no disparó ni una vez — y ese es
  precisamente el punto: atrapa las excursiones de frecuencia que de otro modo
  sacarían la fase de la banda del detector, de manera que el lazo nunca tiene
  que readquirir. La serie de 23 h que estableció las cifras de arriba registró
  **un solo** rearmado del picDIV, frente a 121 con los mismos ajustes sin él.
- **`configUSE_MUTEXES` e `INCLUDE_xTaskGetSchedulerState`**, fijados
  explícitamente. El cerrojo del dithering necesita ambos, este proyecto no
  fijaba ninguno, y si la configuración por defecto de la librería los habilita o
  no es algo que no se deja al azar: una macro ausente es un error de compilación
  y no una sorpresa en ejecución.

- **Los 8 bits bajos del dithering llegan por fin al lazo.** v1.04 sacó la salida
  de 24 bits y dijo, en este mismo registro, que todavía no daba al lazo pasos
  más finos: cada algoritmo llamaba a `gpsdo_dac_write16()`, que desplazaba el
  valor a los 16 bits altos para que los ajustes guardados conservaran su
  tensión, y el byte bajo era siempre cero. Ya no lo es.

  La fracción pertenece a `gpsdo_dac.cpp`, no al lazo de control, y ahí está todo
  el diseño. El valor de control se escribe desde 21 sitios — los barridos `CT` y
  `LC`, las rampas de adquisición, el gobierno en holdover, `SP` y el propio lazo
  — y veinte de ellos son gruesos a propósito: un barrido que acaba en 30720,4 en
  lugar de en 30720 no es un barrido mejor, es uno cuyo punto de referencia nadie
  sabe enunciar. Toda escritura gruesa borra la fracción como efecto secundario
  de pasar por `gpsdo_dac_write16()`, de modo que ningún llamante tiene que
  acordarse. Guardar la fracción en el lazo habría significado veinte sitios que
  debían saber ponerla a cero — que es exactamente la clase de fallo para la que
  se creó ese único punto de escritura.

  Lo que compra, sobre la planta medida aquí: un paso de 16 bits son unos 320 µHz,
  o sea 3,2e-11 de 10 MHz — más grueso que los 4e-12 que se midió al lazo
  manteniendo a lo largo de 10 000 s. Llegaba ahí ditherando entre códigos
  contiguos de una corrección a la siguiente, lo cual funciona pero deja la
  tensión de control cazando. Con la fracción conservada, una corrección menor
  que un paso se aplica en lugar de truncarse, y el paso pasa a 1,25e-13.

  El truncamiento que desaparece era además sesgado: `(int32_t)` redondea hacia
  cero, así que toda corrección perdía parte de sí misma en la misma dirección —
  lo que el lazo lee como un error de ganancia de hasta un sexto en las
  correcciones de 6 LSB que se ven en operación normal.

  Por encima de la capa DAC no cambió nada. `gpsdo_dac_last16()` sigue devolviendo
  un `uint16_t` liso, de modo que las pantallas, la línea de telemetría y el
  anillo en flash ven exactamente lo que veían antes, y el bloque de ajustes sigue
  guardando 16 bits: una restauración arranca con fracción cero y cede como mucho
  1,25e-13, por debajo de lo que este hardware puede mostrar.
- **`DAC` — una orden que dice qué es realmente la tensión de control.** La ruta
  de salida y, para el dithering, su frecuencia portadora y la RAM de las tablas;
  el código en tres vistas — 24 bits, los 16 bits redondeados que usan las
  pantallas y el anillo en flash, y el valor fraccionario exacto con su diferencia
  respecto al redondeado; el Vctl medido; y el tamaño de paso en ambas anchuras,
  en µHz y como fracción de 10 MHz. Un código de 24 bits que no es múltiplo de 256
  es la prueba de que quien gobierna el pin es la ruta fina, y por eso se imprimen
  las tres vistas y no una; la orden dice además con todas las letras si la ruta
  fina está activa o si la salida la está redondeando.

  Las cifras de paso necesitan la ganancia de la planta, que sólo `CT` puede
  aportar. Sin ella la orden lo dice, en vez de imprimir un número derivado de un
  valor por defecto. Figura también en la pestaña Help del tuner.

- **`MF` y `MFT` — los límites por nivel reciben su propia fuente, elegida con
  independencia de la ganancia.** Ambos compartían un solo `if`, así que `MG 0`
  significaba «ganancia de CT **y** límites de la fórmula de ruido» y `MG > 0`
  «ganancia a mano **y** límites a mano». No hay razón para que estén soldados:
  la ganancia pertenece al OSCILADOR — es LSB por ns, y otro OCXO tiene otra
  sensibilidad de Vctl — mientras que los límites pertenecen al RUIDO DE FASE que
  ve la placa, que es propiedad del emplazamiento y del receptor. «Ganancia
  medida, límites puestos a mano», que es lo que quiere una instalación ruidosa,
  no podía expresarse en absoluto.

  `MF 0` sigue a `MG` como hasta ahora y es el valor por defecto, así que nada se
  mueve mientras nadie lo pida. `MF 1` mantiene la tabla guardada, `MF 2` la
  fórmula de ruido, `MF 3` la tabla medida de abajo. Ambos ajustes caben en tres
  bytes de relleno que el bloque de algo-12 ya tenía, de modo que la disposición,
  el tamaño y `SETTINGS_VER` quedan intactos y un bloque guardado por una versión
  anterior sigue cargando — se lee como 0/0, que es exactamente el comportamiento
  que tenía aquella versión.
- **`MF 3` — límites por nivel medidos en lugar de extrapolados.** La fórmula es
  `thr[L] = 8·σ·√(2^L)·√10`, y `√(2^L)` afirma que la fase es BLANCA, de modo que
  promediar 2^L muestras reduce el test como 2^(L/2). Medido en dos placas de
  este diseño — mismo PCB, mismo OCXO, habitaciones distintas — el exponente es
  **0,95 y 1,03**, no 0,50. Promediar no compra casi nada aquí, porque lo que
  importa es una deriva lenta (autocorrelación 0,96 a 60 s, 0,64 a 300 s) y no el
  ruido muestra a muestra. El error se agrava con el nivel: la fórmula subestima
  la dispersión real unas 5 veces en el nivel 0 y más de 100 en el nivel 10, así
  que su tabla cae 32 veces a lo largo de la jerarquía donde la propia fase cae
  1,3.

  De modo que el exponente se mide. Cada nivel guarda el valor cuadrático medio
  de su propio estadístico de test, un ajuste por mínimos cuadrados de log2(sd)
  frente al nivel da amplitud y exponente a la vez, y la tabla se construye del
  ajuste. Ajustar A TRAVÉS de los niveles, en lugar de fiarse de cada uno por
  separado, es lo que lo hace utilizable pronto: el nivel 8 se evalúa una vez
  cada 512 s y necesitaría medio día para tener varianza propia, pero los niveles
  bajos se pueblan en minutos y el ajuste extrapola.

  Con ello desaparecen cinco números fijados a mano: el exponente 0,5, el
  multiplicador `8.0` (ahora el cuantil normal para la tasa de disparos por ruido
  que enuncia `MFT` — que es el trabajo que el 8 hacía a mano, porque la
  jerarquía prueba el nivel 0 mil veces más a menudo que el 10), la propagación
  de ruido blanco `√10`, el suelo de σ en 5 ns — propiedad de este detector, no
  de la aritmética — y el suelo de 100 unidades. Queda un número con significado
  físico: cuánto tiempo entre correcciones disparadas sólo por ruido.

  El exponente se limita a [0,5; 1,0] y eso es física, no gusto. Por debajo de
  0,5 el promediado quitaría más de lo que el ruido blanco permite; por encima de
  1,0 la dispersión crece más deprisa que plana-en-ns, lo que es una RAMPA de
  fase y no una placa más ruidosa — y dejar que una rampa suba el umbral es el
  fallo ya registrado en este archivo, donde sigma trepó de 165 a 746 ns y el
  lazo se congeló.

  Verificado reproduciendo la aritmética del propio firmware sobre los registros
  de ambas placas: la tabla del taller sale en 74 ns cayendo hasta 14, que es
  donde esa placa quedó ajustada a mano después de que el modo automático
  resultara inestable, y la placa de casa reproduce su propio comportamiento
  asentado. En una serie de tres horas la de casa ajustó **α = 1,00** y corrigió
  en los niveles 5 a 9 — la primera vez que esta jerarquía usa más de uno o dos
  de sus niveles.

  **No es automáticamente mejor.** En la placa de casa, donde la tabla mucho más
  ceñida de la fórmula casualmente encajaba con un emplazamiento tranquilo, la
  tabla medida duplica el RMS de fase (mediana de 11,6 ns frente a 5,5 ns sobre
  una ventana de la misma longitud) porque corrige un tercio de veces. Las dos
  tablas hacen preguntas distintas — la fórmula pregunta si una desviación supera
  el ruido de medida, la tabla medida si es inusual para esta placa — y cuál de
  las dos acierta depende del emplazamiento. Para eso está `MF`.

### Cambiado
- `LOCK` en el campo de tendencia significa ahora que la jerarquía está tranquila
  **y** que la frecuencia de TIM2 se mantiene dentro de 0,05 Hz, contado sobre
  segundos tranquilos consecutivos y no sobre `s_mla_count`, que se reinicia en
  cada corrección y era un mal indicador de cuánto hacía que había pasado algo.

- **`GPSDO_PWM_DITHER` está activado en la configuración que se distribuye.**
  Salió en v1.04 desactivado, mientras se comprobaba la ruta de salida; cerrada
  ya la ruta fina y con una serie de 23 horas detrás, «desactivado» deja de ser
  el valor por defecto honesto. Comentarlo sigue devolviendo al PWM sencillo de
  16 bits, y el pin, el filtro y el cableado son los mismos en ambos casos.
- **La disposición de campos del panel 320×240 coincide ya con la del 480×320.**
  Este manual viene diciendo desde v0.93 que la pantalla de trabajo se diseña una
  vez y se escala, y eso era cierto de la geometría y no del contenido: los dos
  paneles se habían ido separando campo a campo. qErr sube a la fila de Alt, junto
  a los datos de fix a los que pertenece; AHT y el campo de fase intercambian
  columnas, de modo que los sensores ambientales comparten la columna izquierda y
  los eléctricos la derecha; Vcc y Vdd ocupan juntos la fila que quedó libre. El
  panel pequeño muestra todo lo que muestra el grande.

  Todo campo que combinaba una etiqueta con un valor de anchura variable se partió
  en dos. Una sola cadena anclada a la derecha fija la unidad y arrastra la
  etiqueta de lado a medida que cambia la anchura de los dígitos — en qErr se veía
  como una etiqueta que se movía una vez por segundo. Etiqueta y valor son ahora
  ranuras distintas con relleno distinto: la etiqueta sujeta el borde izquierdo de
  la columna, el valor conserva el anclaje derecho y sólo cambia el hueco entre
  ambos. Igual para `dph` y para la corriente del INA.
- **La fuente 2 es proporcional, y esta disposición se había calculado a 8 px por
  carácter.** Contrastado con la propia tabla de anchuras de la librería, eso
  exagera las cadenas del panel pequeño en torno a una quinta parte — `Vph:1.951V`
  mide 70 px, no 80. El error no era académico: es lo que había costado la
  etiqueta `dph` y lo que mantenía Vcc en dos decimales donde el 480 muestra tres.
  Ambas cosas han vuelto. Los campos de la derecha comparten ahora una única línea
  de alineación en x=314 — aquella a la que Vdd ya estaba anclado — de modo que
  qErr, dph, la corriente del INA y Vdd forman una columna en lugar de cuatro
  casi-aciertos. El relleno de cada campo es ahora la anchura medida de su propia
  forma más ancha, y no la de la lectura de hoy, y los rellenos de una fila la
  embaldosan exactamente, así que ningún fondo puede borrar el borde del vecino.

### Créditos
- **Alan Cashin** (MIS42N en el foro EEVBlog) aparece ya acreditado donde el
  trabajo es suyo: en `V`, en la cabecera de la ayuda, en la pantalla About del
  sintonizador y en la tabla de créditos de los tres manuales. El algoritmo 12,
  la corrección por cruce por cero, el PWM con dithering y la idea de
  autoevaluación `CS` proceden todos de su Budget GPSDO. Hasta ahora figuraba
  como «dither / DAC discussion», lo que se quedaba bastante corto.

### Medido
Veintitrés horas, umbrales automáticos, `MR 9`, dithering a 13 bits:

| | esta serie | mejor anterior |
|---|---|---|
| fase RMS, ya asentada | **5–8 ns** | 10–23 ns |
| \|fase\| < 10 ns | **86,7%** de las muestras | — |
| rearmados del picDIV | **1** | 121 |
| niveles de corrección alcanzados | **5–6 típico, hasta 8** | 0 |
| frecuencia a 10 000 s | **4e-12** | 1,4e-11 |
| intervalo entre correcciones | 254 s | 130 s |

`NOPH` tres veces en 82 572 muestras; `FLL` una. La presión ambiente cayó 4 hPa a
lo largo de la serie y el lazo no reaccionó.

---

## [v1.04-rtos] — 2026-08-12

### Añadido
- **`GPSDO_PWM_DITHER` — tensión de control de 24 bits a partir de un PWM corto con dithering.**
  Idea de Alan Cashin (MIS42N): haz correr el PWM con menos bits de los que
  necesitas y varía el ciclo de trabajo de un periodo al siguiente, de modo que
  sea la media la que lleve el resto.

  La ganancia es la PORTADORA, no los bits de más. El rizado hay que filtrarlo por
  debajo de un paso de salida, y lo difícil que eso resulte depende de la
  separación entre la portadora y el codo del filtro: el PWM de 16 bits a 2 kHz
  admite un codo de 0,7 Hz y una constante de tiempo de 230 ms, mientras que el
  dithering de 13 bits a 12,2 kHz admite 4,2 Hz y 38 ms. El retardo del filtro
  entra en el lazo directamente como desfase, así que un filtro seis veces más
  corto vale más que la resolución.

  Alan hace el dithering en una interrupción de temporizador porque un PIC no
  tiene DMA. Aquí serían 12 000 interrupciones por segundo compitiendo con la
  captura del 1PPS — la única interrupción que no puede retrasarse. Pero el patrón
  para un valor constante es periódico, así que se calcula una vez en una tabla y
  se reproduce por DMA hacia el registro de comparación: 0,012% de CPU a 13 bits,
  y nada de ello dentro de una interrupción. La media es exacta por construcción
  — la tabla contiene exactamente Y entradas de valor X+1 entre 2^(24-N).

  El mismo pin que antes (PB9, TIM4 CH4), así que el filtro y el cableado
  existentes no cambian. TIM4_UP gobierna DMA1 Stream 6 Channel 2; el tic de 2 Hz
  está en TIM9 y la cadena del 1PPS en TIM2/TIM3, de modo que no se perturba nada
  más. Dos búferes en modo doble búfer por hardware hacen que un cambio de valor
  nunca produzca un glitch en el pin.

  Desactivado por defecto. Cuesta 8 KB de RAM a 13 bits, 16 KB a 12.

  **Lo que todavía no da** es un paso más fino para el lazo: cada algoritmo llama
  a `gpsdo_dac_write16()`, que desplaza el valor a los 16 bits altos para que los
  ajustes existentes conserven su tensión. Los 8 bits bajos esperan a un lazo que
  llame a `gpsdo_dac_write24()`.
- **Corrección en el paso por cero, del diagrama de flujo de Alan.** Tras una
  corrección por límite que cambia la frecuencia, la fase sigue moviéndose en la
  dirección que ya llevaba: barre a través de cero, sale por el otro lado y
  normalmente vuelve a incumplir el límite — así que el lazo corrige, se pasa,
  corrige de vuelta y se asienta despacio.

  El instante en que la fase cruza cero es especial. El error de fase es nulo,
  pero el error de frecuencia que la llevó hasta allí sigue presente; cancelar el
  error de frecuencia exactamente entonces deja al oscilador con la frecuencia
  correcta Y sin error de fase, en lugar de en un estado hacia el que el lazo
  tiene que iterar.

  Medido contra los propios registros de Alan del mismo diseño: su lazo corrige
  cada 506 segundos donde este corregía cada 130. La mayor parte de esa diferencia
  es precisamente esta prueba, que él describe como esencial y que aquí faltaba.

  Se informa como `zc=` en la telemetría; la tendencia muestra `ZC` en el momento
  en que actúa.
- **Algoritmo 12 — acumulador multinivel.** Según el diseño de Alan Cashin
  (MIS42N en EEVblog). Cualquier otro lazo aquí tiene una única constante de
  tiempo, y esa constante es un compromiso que nadie gana: medido contra una
  referencia de rubidio, `LTC 60` es hasta 1,58× mejor por encima de 800 s
  mientras que `LTC 240` es hasta 1,44× mejor entre 10 y 400 s. Hay que elegir.

  Este algoritmo no elige. Las lecturas se acumulan en niveles — el nivel n abarca
  2^n segundos — y la corrección se aplica en el nivel **más bajo** cuyo error
  supere su límite. Un error grande actúa en dos segundos; uno pequeño espera a un
  promedio más largo. No hay `LTC` que ajustar.

  Los niveles salen del patrón de bits del contador de segundos, no de una matriz
  de búferes: once niveles, de 2 s a 2048 s, por 22 bytes.

  **La entrada es la fase en nanosegundos del detector LTIC.** La primera versión
  alimentaba el error de cuenta de TIM2 en hercios enteros y estaba ciega: un
  oscilador disciplinado se sitúa muy por debajo de 1 Hz, así que ese campo leía
  cero en el 83% y el 95% de las muestras en dos ejecuciones. La fase se integra
  donde una cuenta de frecuencia de un segundo no lo hace. Alan preguntó por qué
  se habían citado 100 ns cuando un TIC resuelve 1 ns; tenía razón, era la
  resolución del contador y no la del detector.

  **La prueba de frecuencia se ha eliminado**, siguiendo el consejo del propio
  Alan: *«Fue un experimento... lo que queremos es un sistema estable donde las
  pruebas siempre pasen. Así que la prueba de frecuencia es innecesaria.»*

  Nuevos comandos `MG`, `MR`, `MLP` y `ML`, guardados con `ES ALGO12`. Los límites
  por nivel son editables y persistentes porque solo **uno** se dedujo alguna vez
  — 125 ns a 128 s, de la especificación original de 10 MHz ±0,01 Hz. Alan
  describe el resto como arbitrarios.
- **Informe de la causa del reinicio al arrancar.** `RCC->CSR` se lee y decodifica
  antes de que se ejecute cualquier otra cosa, de modo que un reinicio
  intermitente ya no parece idéntico venga de una caída de tensión, del pin de
  reset o de un reinicio por software. Añadido después de que una placa se
  reiniciara repetidamente en el mismo punto de la configuración del GPS sin forma
  de saber cuál era.
- **Ganchos de fallo de FreeRTOS y un `STM32FreeRTOSConfig.h` propio.**
  `configCHECK_FOR_STACK_OVERFLOW` y `configUSE_MALLOC_FAILED_HOOK` valen 0 por
  defecto, así que una pila desbordada corrompe en silencio a su vecina y
  `configASSERT` queda atrapado en un `for(;;)` con las interrupciones
  deshabilitadas — un panel blanco muerto y nada en la consola. Así se
  presentaron exactamente los tres últimos fallos: una pila de CLI demasiado
  pequeña para la escritura del anillo de flash, un grupo de eventos NULL leído
  antes de arrancar el planificador, y una estructura declarada en una rama muerta
  que aun así agrandó el marco de la tarea de pantalla.

  La anulación activa ambos ganchos y redefine `configASSERT` para imprimir
  fichero y línea antes de detenerse. Los ganchos nombran la tarea culpable en la
  consola USB y parpadean el LED, de modo que el siguiente se identifica solo en
  segundos. `Serial` a secas, no `OUT_SERIAL`: un gancho no debe tocar un mutex ni
  un flujo Bluetooth que podría ser lo que ha fallado.

  Autoría del fichero: GLM-5.2, adoptado aquí prácticamente tal cual.

### Corregido
- **Los umbrales del algoritmo 12 ahora se miden, no se heredan.** Se tomaron del
  diseño de Alan y se escalaron por la razón entre pasos de contador, que es la
  magnitud equivocada: lo que un umbral debe superar es el **ruido** de la medida
  de fase, y ese difiere entre montajes por razones que un tamaño de paso no
  captura. Medido en esta placa: fase media −1 ns con una desviación típica de
  462 ns — el oscilador estaba bien ajustado y toda esa dispersión era ruido,
  mientras el umbral del nivel 0 estaba en 462 ns. El 41% de las muestras lo
  cruzaba. 620 correcciones en 1685 segundos, la jerarquía reiniciándose cada
  2,7 s y sin alcanzar nunca el nivel 2.

  El firmware estima ahora el ruido de fase de forma continua y fija con él el
  umbral de cada nivel. Al hacerlo apareció un segundo error: el umbral se aplica
  a la expresión de prueba |3b − a|, cuya desviación es sigma·√(2^L)·√10, y no a
  la fase media, cuya desviación es sigma/√N. Usar la segunda dejaba el umbral 4,5
  veces demasiado bajo en el nivel 0 y peor arriba. Seis sigma sobre la magnitud
  correcta lleva el intervalo entre correcciones a alrededor de un minuto, frente
  a los 256 s en los que se asienta el diseño de Alan.

  `ML` informa del ruido medido y de si los límites lo siguen. La telemetría lo
  lleva como `sig=`. Poner `MG` por encima de cero detiene el autoajuste.
- **El algoritmo 12 ignoraba la polaridad del detector y confundía nanosegundos
  con hercios.** Dos fallos en la misma conversión, hallados juntos en un registro.

  `LPOL -1` no se aplicaba en absoluto — el algoritmo 11 multiplica su término de
  fase por `-polarity` y este no — así que en una placa así cada corrección iba en
  sentido contrario. Y la fase media, en nanosegundos, se multiplicaba por
  LSB-por-hercio como si fueran la misma magnitud: anular P ns en T segundos exige
  P/(100·T) Hz a 10 MHz, de modo que la corrección salía 100·T veces demasiado
  grande, de 200× en el nivel 0 a 102 400× en el nivel 9.

  Realimentación positiva cuatro órdenes de magnitud demasiado fuerte describe
  bien lo que mostró el registro: 6000 cuentas de oscilación del PWM en 148
  correcciones.
- **`MG` y `MR` se aceptaban y guardaban pero nunca se leían.** Los comandos
  funcionaban, el afinador los enviaba, `ML` los listaba, y el algoritmo no usaba
  ninguno. Ambos están ahora conectados.
- **El algoritmo 12 exige ahora el detector LTIC y se detiene en lugar de
  adivinar.** Estaba escrito para recurrir a integrar el error de cuenta de TIM2
  en placas sin detector. Esa vía era activamente destructiva: la cuenta está
  cuantizada a hercios enteros y lee cero en un oscilador disciplinado, así que
  integrarla producía un paseo aleatorio de ruido de cuantización en vez de fase.
  Medido: 6000 cuentas de oscilación del PWM en 148 correcciones, con el detector
  contra el raíl el 58% del tiempo y la fase informada clavada en 0.

  `LA 12` ahora rechaza sin `GPSDO_LTIC`, y cuando el detector está montado pero
  no lee, el algoritmo se detiene y deja trabajar al puente del picDIV.
- **El algoritmo 12 ahora arma el picDIV.** No lo hacía, y el fallo era silencioso:
  con la rampa contra el raíl el detector nunca devuelve una lectura válida, así
  que el código recurría a integrar la cuenta y volvía a estar ciego — justo lo
  que pasar al detector debía evitar. El mismo puente con espera que el algoritmo 11.
- **El afinador dejó de leer nada de la placa.** `STATE_HINT` se añadió a
  `TelemetryParser` pero se referenciaba como `self.STATE_HINT` desde
  `GpsdoTuner`, una clase distinta. Cada línea de telemetría lanzaba entonces
  `AttributeError`, así que ninguna respuesta llegaba a su absorbedor y ni los
  campos de calibración de `LL` ni la tabla de límites del algoritmo 12 se
  rellenaban. Dos síntomas, un solo fallo.

  El manejador va ahora envuelto: un error de análisis cuesta una línea, no la
  recepción entera.
- **`MG` y `LG` respondían igual, con `gain=`.** El absorbedor de Lars corre
  primero y capturaba la respuesta del algoritmo 12. El firmware responde ahora
  `m_gain=` y `m_run_level=`.
- **La tabla de límites del afinador mostraba ceros.** Nunca se leía: la consulta
  de parámetros pedía solo los escalares. Ahora se lee al conectar y el envío se
  niega mientras alguna fila siga a cero.
- **La placa no arrancaba: sin LED, sin consola, nada.** `setup()` escribe el DAC
  tres veces antes de que se ejecute `xEventGroupCreate()`, y la compuerta de las
  nuevas estadísticas leía `xSysEvents`, todavía NULL. Además el marco de pila se
  dimensiona al compilar, así que una estructura en una rama que nunca se ejecuta
  reserva su espacio igualmente; veinte bytes desbordaron la tarea de pantalla y
  murió antes de `tft.init()`.

### Cambiado
- **`SETTINGS_VER` 4 → 5** para el bloque del algoritmo 12, **con migración**. Un
  bloque v4 se acepta, sus campos se aplican y los valores del algoritmo 12 quedan
  por defecto. Rechazarlo habría descartado un PID, un LC y una zona horaria que
  funcionaban solo porque se añadió un algoritmo.

## [v1.03-rtos] — 2026-08-01

Construido sobre v1.01. Los experimentos de v1.02 — un DAC delta-sigma en PB5 y
el soporte del core STM32duino 3.0.0 — no se trasladan: el primero se midió y no
entregaba lo prometido, el segundo colgaba la placa en hardware real. v1.01 sigue
siendo la base probada, con dos añadidos.

### Corregido
- **Un reinicio en caliente ya no reinicia un survey-in terminado.** El receptor
  conserva su propia alimentación y su propio estado a través de `RB`, así que un
  survey completado antes del reinicio sigue siendo válido: la posición que
  estableció no se ha movido. El firmware ordenaba antes un survey nuevo de todos
  modos, descartando un resultado que costó minutos y sacando al módulo del Time
  Mode mientras repetía trabajo ya hecho. `gpsdo_gps_init()` consulta ahora primero
  TIM-SVIN y omite el arranque cuando el receptor informa valid=1 con active=0 —
  Time Mode con un survey terminado detrás. Se informa como *already in Time Mode
  from an earlier survey*.

  Esto exigió hacer `ubx_poll_svin()` seguro de llamar antes del planificador:
  cedía con `vTaskDelay()` sin condición, lo que cuelga el sistema cuando no hay
  planificador en marcha. Ahora usa `delay()` en ese caso, el mismo patrón que ya
  empleaba el lector de ACK.
- **La placa no arrancaba: sin LED, sin consola, nada.** `setup()` escribe el DAC
  tres veces — el 127 inicial, el PWM recuperado y el valor por defecto — antes de
  que se ejecute `xEventGroupCreate()`. Las nuevas estadísticas de corrección
  cuelgan de la ruta de escritura del DAC, y su compuerta leía `xSysEvents`, que
  en ese punto seguía siendo NULL. Pasar NULL a `xEventGroupGetBits()` dispara
  `configASSERT` y detiene el procesador, así que el fallo ocurría antes del primer
  parpadeo y no dejaba nada en la consola que lo explicara. La compuerta comprueba
  ahora NULL primero; esas escrituras tempranas son órdenes, no correcciones, así
  que excluirlas es correcto además de seguro.

### Añadido
- **`CS` — estadísticas de corrección, el lazo evaluándose a sí mismo.** El
  algoritmo 11 se validó contra un patrón de rubidio en el banco de otra persona;
  casi nadie que construya esto tiene uno, y sin él quedan la palabra del autor y
  un indicador de enganche. La corrección que aplica el lazo es el error que acaba
  de observar, así que el tamaño de esas correcciones dice si la disciplina
  funciona — y la referencia es el GPS, de modo que no existe nada mejor con lo que
  comparar la frecuencia. El firmware ya calculaba estos números y los descartaba.

  Informa del RMS de la corrección sobre las últimas **100, 1 000, 10 000 y
  100 000 correcciones**, en cuentas de DAC y — una vez que `CT` ha medido la
  pendiente del oscilador — en frecuencia fraccional, directamente comparable con
  una cifra de ADEV. También el sesgo constante, no nulo cuando el lazo sigue una
  deriva real y no ruido.

  Las ventanas cuentan correcciones y no segundos porque el ritmo de corrección
  depende del algoritmo: el algoritmo 11 corrige una vez por segundo, el 10 una vez
  por `LIV`. Etiquetarlas en minutos habría significado una cosa con un algoritmo y
  sesenta veces eso con el otro — el mismo número describiendo dos periodos
  distintos. `CS` mide el intervalo real e imprime lo que abarcan las ventanas en
  tiempo de reloj, para que el lector no tenga que calcularlo. A una corrección por
  segundo, 100 000 cubre unas 28 horas.

  Son pesos exponenciales, no ventanas duras: alrededor del 63% del peso cae dentro
  de N correcciones y el 95% dentro de 3N. Eso cuesta cuatro multiplicaciones-suma
  por corrección y nada de memoria, mientras que un búfer de 100 000 muestras
  ocuparía la mayor parte de la RAM para responder lo mismo sin mejorarlo.

  Se cuenta solo con el lazo enganchado y sin calibración en curso: la rampa de
  adquisición, los tres saltos de `CT` y el barrido de `LC` son órdenes, no
  correcciones, y uno solo dominaría la media horaria mucho después de terminar.
  Los algoritmos 0-9 no tienen estado de enganche sobre el que basar la compuerta y
  quedan excluidos, cosa que `CS` dice en lugar de informar de un número sin
  significado definido.

  **La advertencia está en la salida, en la cabecera y en el README:** mide si el
  LAZO ESTÁ ASENTADO, no si la SALIDA ES BUENA. Un detector ruidoso hace que el
  lazo persiga ruido; las correcciones crecen, `CS` las informa fielmente, y el
  oscilador estaba bien hasta que el lazo lo empeoró. Nada medido desde dentro del
  lazo puede ver eso.

  La idea es de Alan (MIS42N en EEVblog), cuyo propio diseño se apoya justamente en
  esto y por eso no necesita un patrón secundario.
- **`GPSDO_DAC_EXT` — DAC SPI externo, planeado, no implementado.** Activarlo da un
  error de compilación deliberado: `dac_ext.cpp` es un esqueleto sin dispositivo
  elegido. El PWM de 16 bits da unos 50 µV por paso a 3,3 V, cerca de 2,7e-11
  fraccional en un oscilador de 5,3 Hz/V; un integrado de 18 bits con una
  referencia diseñada para el trabajo alcanza unos 17 µV, cerca de 9e-12, sin
  retardo de filtro dentro del lazo.

  No hace falta SPI por hardware, ni está disponible — SPI1 pertenece al TFT y
  todos los pines de SPI2 de este encapsulado están ocupados — pero el DAC se
  escribe una vez por segundo, así que moverlo por software cuesta microsegundos.
  Pines propuestos: PB0, PB2 y PB4, elegidos para evitar PB6/PB7, que parecen
  libres pero son los pines por defecto de I2C1 que reclama `Wire.begin()`; un DAC
  ahí rompería los sensores y la pantalla de reloj.

### Cambiado
- **Las 23 llamadas a `analogWrite(PIN_VCTL_PWM, ...)` pasan ahora por
  `gpsdo_dac_write16()`.** Añadir una segunda ruta de salida editando cada una
  habría invitado a olvidar alguna, y una llamada olvidada es el peor tipo de fallo
  aquí: el lazo dirigiría bien casi siempre y daría un salto cada vez que se tomara
  la ruta antigua. Añadir un DAC significa ahora rellenar una función.

## [v1.01-rtos] — 2026-07-29

> **Compila con el core STM32duino 2.12.0 o anterior.** El core 3.0.0 (23 de
> julio de 2026) despliega ArduinoCore-API, lo que elimina `ltoa()` y convierte
> `HardwareSerial` en una interfaz abstracta — ambos se usan aquí — y, más
> importante, deja a TFT_eSPI sin poder inicializar el panel (pantalla en blanco,
> el CLI no se ve afectado). Los dos primeros son menores y podrían condicionarse
> por versión; el tercero reside en la biblioteca. Detalles en el README.

Versión hito: fusiona la rama de persistencia por flash-ring con la rama del
algoritmo 11 (LTIC-Lars). El algoritmo 11 se basa en el controlador GPSDO
original de lazo PI continuo del difunto **Lars Walenius**, compartido con la
comunidad time-nuts; se amplía aquí con la autocalibración y la adquisición
descritas abajo, en su memoria.

### Añadido
- **Algoritmo 11 "LTIC-Lars"** — un único lazo PI continuo (sin máquina de estados
  ACQ/DPLL/LOCK), que disciplina el OCXO desde la fase del TIC por hardware.
  Seleccionable con `LA 11`; tendencia LFQ (guiado por frecuencia) / LPH (fase) /
  LLK (enganchado). Ajustable en vivo con LG/LD/LTC/LFD/LTO/LPL/LPF/LTK/LTR.
- **Autocalibración por CT para el algoritmo 11.** gain vale por defecto 0 = auto:
  el lazo deriva su escala de frecuencia de la K medida por CT (Hz por LSB de PWM),
  la misma constante que usa el algo 10, así que una CT calibra también el lazo de
  Lars. Un LG no nulo lo sobrescribe con una escala manual.
- **Adquisición guiada por frecuencia** con un término proporcional dominante y
  autofrenante, un límite de paso y anti-windup, para que un arranque en frío
  enganche sin la fuga ni la oscilación de ±2 Hz vistas durante el desarrollo.
- **Puente de captura de fase picDIV**: cuando la frecuencia está asentada pero la
  fase sigue saturada, se rearma el picDIV una vez para llevar la fase a la ventana
  del detector, donde la rama de fase completa el enganche.
- **Tuner: versionado y emparejado con el firmware.** Las herramientas llevan
  ahora un TOOL_VERSION que sigue la versión del firmware, y el tuner lee la
  versión de la placa al conectar: una discrepancia se informa en la barra de
  estado y en el monitor, en vez de manifestarse como campos que se leen raro. La
  ventana principal se abre maximizada con el splash encima, y en Windows la
  consola que aparece al hacer doble clic en el script se minimiza a la barra de
  tareas (solo cuando pertenece al tuner — una terminal abierta por el operador se
  deja en paz).
- **Tuner: pestaña de ayuda y splash de inicio.** El tuner incorpora una pestaña
  Help con la referencia completa de comandos agrupada por tema y un splash de tres
  segundos que anima dos senoides desfasadas convergiendo en una — la misma metáfora
  de enganche que la pantalla de arranque del TFT (un clic lo omite). Además lee
  todos los grupos de parámetros al conectar (LTIC, FA, PID 3-9, Lars) en lugar de
  solo dos, y el algoritmo 11 tiene su propia pestaña junto al algoritmo 10.
- **Persistencia por flash-ring para el algoritmo 11.** Todos los parámetros
  g_lars se guardan en el flash-ring junto a los ajustes LTIC (SETTINGS_VER 2);
  `ES LTIC` guarda ambos. Sin EEPROM en ningún sitio — persistencia 100% flash-ring.

### Cambiado
- **`LC` avisa cuando se ejecuta antes que `CT`.** No son independientes: `LC`
  necesita la pendiente en Hz por LSB que mide `CT`, y sin ella recurre a un valor
  genérico. El fallo es silencioso, no evidente — una placa informó ns_per_volt
  1592,8 antes de `CT` y 921,2 después, un factor de 1,7, sin nada en la primera
  ejecución que lo insinuara. `LC` ahora lo indica de entrada y continúa igual, y
  el README expone el orden explícitamente.
- **Cada ajuste indica ahora si se ha guardado.** Las preferencias que no tocan el
  lazo de control — zona horaria (`TZ`/`TO`/`LT`), offsets de sensores (`PO`/`AO`) y
  los indicadores de arranque y survey-in (`WU`/`SPL`/`SV`) — se guardan solas, y la
  respuesta nombra el grupo escrito. El ajuste del lazo sigue siendo manual, y su
  respuesta nombra el comando exacto que lo conservaría, p. ej.
  `[not saved — run 'ES LTIC' to keep it]`, así que nunca hay que adivinar el grupo.
  `SET_FLAGS` lleva `SAW` y `LRN` junto a los indicadores de arranque, así que un
  guardado automático los confirma también; el mensaje enumera todo el grupo en
  lugar de ocultarlo. Un valor rechazado se informa como tal —
  `[not saved — value out of range; accepted range shown above]` — en vez de
  ofrecer un comando `ES` para un cambio que nunca ocurrió.
- **`LT` ahora es persistente.** El comando estaba implementado pero no tenía campo
  en el bloque de ajustes, así que la elección UTC/local no sobrevivía a un
  reinicio. Añadido al grupo de zona horaria (SETTINGS_VER 4).
- **`CT` guarda su resultado automáticamente.** Igual que `LC`, la calibración de
  tres minutos escribe ahora sus coeficientes en el flash-ring al terminar con
  éxito, en lugar de confiar en que el operador recuerde `ES PID`. Solo se escribe
  el grupo PID, así que el ajuste del lazo en curso queda intacto.
- **Etiquetas de tendencia del algoritmo 11 renombradas** a ACQ / PLL / LOCK, en
  línea con el vocabulario del algoritmo 10, para que pantallas, CLI y tuner se
  lean de forma coherente. El algo 11 muestra PLL donde el algo 10 muestra DPLL,
  lo que sigue distinguiéndolos en un registro.
- **La telemetría Learn informa de lo que realmente controla cada lazo**: el algo
  11 muestra modo de ganancia / escala / fase filtrada, el algo 10 su máquina de
  estados, los algos 3-9 conservan las cifras LRN. qErr permanece en cada línea
  (compartido por ambas ramas LTIC).
- **El mensaje de CT** indica ahora que ajusta los algos 3-9 más LTIC 10 y 11.
- **Wrappers de persistencia renombrados** eeprom_* → persist_*, para reflejar que
  el almacenamiento es el flash-ring, no EEPROM; los nombres dejan de confundir.

### Corregido
- **El algoritmo 10 podía congelarse durante un enganche sano.** La protección
  contra fugas se disparaba solo con el detector saturado más un error de
  frecuencia grande — pero ese es el estado normal de un OCXO frío o alejado al
  principio de la adquisición, y congelarlo ahí elimina el único camino de vuelta,
  ya que el término de frecuencia es precisamente lo que lleva al oscilador a la
  ventana del detector. Una ejecución observada recorrió 3855 LSB durante un
  enganche DPLL perfectamente sano y quedó congelada a medio camino. Ambas
  protecciones exigen ahora además que el error haya dejado de mejorar durante
  varios ciclos (LTIC_RUNAWAY_STALL), algo que una fuga real por polaridad
  invertida provoca y una adquisición sana nunca. El umbral de saturación vuelve a
  tomarse de la calibración LC en lugar de unos 3,28 V fijos válidos para una sola placa.
- **`LIV` estaba limitado a 30 s.** Tanto el CLI como el lazo recortaban el
  intervalo de corrección LOCK a 30, y el lazo saltaba a 5 s ante un valor fuera de
  rango — así que pedir un lazo más lento daba en silencio el más rápido. Restaurado
  a 1..600 s, recortando al límite más cercano. Importaba de inmediato: un probador
  comparando LIV 30 con LIV 60 habría visto rechazado el 60.
- **Los ajustes nunca se guardaban realmente.** La cabecera del slot guardaba la
  longitud de los datos en un solo byte, así que todo lo que superara 255 B se
  truncaba: un bloque de ajustes de 324 bytes se registraba como 68. Los datos en
  sí se escribían bien y el CRC los cubría, así que nada parecía mal — pero cada
  lectura devolvía una longitud truncada, dejando la cola del bloque recuperado
  con lo que hubiera en la pila. De ahí venía el extraño `temp_coeff=-1`, y en
  cuanto la longitud se comprobó de forma estricta la lectura rechazó el registro y
  la placa arrancaba con los valores por defecto. El campo de longitud es ahora de
  16 bits (cabecera de slot 4 B → 6 B, datos 506 B → 504 B) y el magic del anillo
  se incrementa para que un anillo antiguo se reformatee en vez de decodificarse
  como basura. Esto afectaba a la rama flash-ring desde el principio — el bloque
  del propio GML ya medía 292 B, también por encima del límite.
- **Desbordamiento de pila al escribir el flash-ring.** Guardar los ajustes
  necesita unos 1,4 KB de pila — `fr_write()` construye una imagen de slot de 512
  bytes más una copia de verificación de 512 bytes, y `settings_store` añade un
  bloque de ~324 B — pero la tarea CLI tenía 1 KB y la de control 1,5 KB. La tarea
  CLI se desbordaba sobre su vecina y la placa imprimía la confirmación de guardado
  y luego se colgaba con la pantalla congelada. Ambas pilas se amplían con margen
  (CLI 1 KB → 3 KB, control 1,5 KB → 3,25 KB; 4 KB más de RAM de 128 KB). El riesgo
  es anterior al trabajo de guardado automático — `ES` estaba igual de expuesto —
  pero el guardado automático lo hizo fácil de alcanzar.
- **`EW` informaba del sector de flash equivocado.** El anillo siempre ha estado en
  el sector 7 (0x08060000, el último sector, para que el firmware conserve el
  máximo espacio contiguo por debajo), pero el mensaje de `EW` llevaba fijo
  «sector 6, 0x08040000» — el único sitio que mira un operador era el único que
  mentía. El mensaje lee ahora la dirección de la implementación mediante las
  nuevas funciones `flash_ring_sector_no()` / `flash_ring_base_addr()`, así que ya
  no puede desviarse. Los documentos de puesta en marcha tenían las mismas cifras
  obsoletas y se han corregido en los tres idiomas: el techo del firmware es
  393216 B (384 KB), no 262144 B, y el rango de borrado con J-Link para limpiar el
  anillo es 0x08060000-0x0807FFFF, no el rango del sector 6, que habría dejado el
  anillo intacto.
- **LC ya no descarta su propia convergencia.** El bucle de anulación de tasa
  paraba tras tres intentos y, si aún no había entrado en la banda de aceptación,
  recurría a `saved_pwm + offset` — que asume que el PWM guardado está en el punto
  de enganche. Ejecutado antes de que el oscilador esté cerca de 10 MHz esa
  suposición es muy falsa: una ejecución observada convergió -244, -57, -16 ns/s
  (a un paso de la banda), lo descartó y muestreó a un PWM que corría a -244 ns/s,
  donde la fase cruza toda la ventana del detector entre publicaciones. Cada
  armado del picDIV caía en la saturación y la calibración abortaba. El bucle tiene
  ahora seis intentos y, al agotarlos, conserva el PWM dirigido en vez de volver
  al inicio.
- **FA / FAD / FAL restaurados.** La ventana de promediado del término de
  amortiguación por estado (y el término `damp_e_freq` que alimenta en el
  algoritmo 10) existía en v0.97 pero no en la rama flash-ring, así que se perdió
  en la fusión. Restaurada, y ahora guardada en el flash-ring en lugar de EEPROM.
- **Los registros de ajustes verifican su longitud.** `settings_recall` y
  `settings_save_partial` aceptaban cualquier registro de dos bytes o más en un
  bloque de pila, así que un registro más corto que la estructura actual dejaba la
  cola como basura de pila — y un guardado parcial la reescribía. Ambos ponen a
  cero el bloque primero y exigen el tamaño exacto.
- **settings_store.cpp ya compila.** Leía tres variables globales que no podía
  ver — g_pressure_offset, g_altitude_offset (definidas en gpsdo_control.cpp, sin
  cabecera propia) y g_qerr_enable (declarada en ubx_timtp.h, que no estaba
  incluido). Se añadieron el include y los dos extern locales, siguiendo el patrón
  que usa el resto del proyecto.
- **Comando LT implementado.** La ayuda siempre documentó `LT 0|1` y las rutas de
  pantalla e informes siempre leyeron g_show_local_time, pero el manejador del CLI
  nunca se escribió, así que el verbo no hacía nada en silencio. Ahora conmuta e
  informa UTC frente a hora local, tal como promete la ayuda.
- **El dph del puerto serie coincide ahora con el panel.** La fila del TFT restaba
  el sawtooth del receptor pero el informe serie no, así que el mismo instante se
  leía distinto en cada uno — todo un sawtooth de diferencia (~±10 ns en un LEA-6T,
  más en un M8T). La ruta serie también lo resta ahora, como su propio comentario
  ya afirmaba.
- **CR (reinicio en frío) ahora sí borra el ring.** persist_erase() llama al nuevo
  flash_ring_wipe(), que borra y reformatea físicamente el sector del ring, de modo
  que un reinicio en frío vuelve de verdad a los valores por defecto en lugar de
  solo marcar el estado como obsoleto.

## [v0.95-rtos] — 2026-07-16

### Añadido
- **Zonas horarias con horario de verano, en todo el mundo.** `TZ Adelaide`
  basta para que el reloj sea correcto, incluido su desfase de media hora y su
  DST del hemisferio sur. Los nombres de ciudad se aceptan solos: son únicos en
  toda la base IANA, así que la región es opcional (`TZ Australia/Adelaide`
  también funciona) y no importan las mayúsculas.

  La regla también puede escribirse completa:
  `TZ ACST-9:30ACDT,M10.1.0,M4.1.0/3`. Esa forma importa cuando un gobierno
  cambia las reglas y el firmware aún no lo sabe: el usuario lo corrige desde
  la CLI en lugar de esperar una versión.

  407 zonas y 88 reglas integradas, generadas desde la tzdata del sistema por
  `tools/gen_tz_table.py`. La base IANA completa ocupa ~2 MB, cuatro veces toda
  la flash de este MCU, y su valor real está en actualizarse varias veces al
  año, algo que un GPSDO sin internet no puede aprovechar. La cadena POSIX TZ a
  la que se reduce cada zona ocupa 4–44 bytes y recoge el mismo comportamiento
  actual. Coste: ~7 KB de flash.
- **`H TZ`** — primera página de ayuda por comando.
- **`TO` acepta minutos**: `TO 9:30`, `TO -3:30`, `TO 5:45`.
- **Vcc en pantalla (480×320).** Pedido por Dan Wiering. El raíl de 5 V ya se
  medía pero no tenía hueco; la celda `Alt` cede su mitad derecha y los campos se
  reagrupan: `qErr` sube junto a `Alt` (es lo que el receptor informa de su
  propio 1PPS) y `Vcc` ocupa el sitio que deja junto a `Vdd`, de modo que las
  alimentaciones quedan juntas. `Vdd` recupera su segundo decimal. Solo en 480:
  en 320 `Alt` y `qErr` piden ~168 px y la celda tiene 148.
- **`Vdd` solo se veía en compilaciones con LTIC.** Vive en la fila de fase, y la
  fila entera estaba tras `#ifdef GPSDO_LTIC`. Ahora los raíles quedan fuera de
  esa guarda: `Vcc` y `Vdd` se muestran siempre; solo el campo de fase sigue
  condicionado.

### Corregido
- **Reportado por Dan Wiering: la zona automática no detectaba el DST en
  Australia Meridional.** Dos errores distintos, solo uno visible. `TO A`
  deduce la zona de la longitud y aplica la regla europea, así que fuera de
  Europa no daba DST alguno. Pero además devolvía horas enteras, y Adelaide es
  UTC+9:30, así que el reloj erraba media hora incluso en invierno. India
  (+5:30), Nepal (+5:45), Terranova (−3:30) y Chatham (+12:45) sufrían el mismo
  error silencioso. `TZ <zona>` resuelve ambos; `TO A` sigue disponible sin
  cambios.
- **La lectura de frecuencia saltaba lateralmente en el panel 320×240.** v0.94
  quitó el ancho de campo de `dtostrf`; una cadena que pierde un carácter se
  recentra igualmente. El ancho de campo ha vuelto, como estaba desde v0.89. El
  panel 480×320 no se toca.
- **Los raíles laterales desaparecían junto a la frecuencia.** El sprite borra
  toda su banda y solo dibujaba la línea separadora superior. Ahora también
  lleva los raíles. Ambos paneles.
- **`CT` mostraba «Tune 0s» durante toda su ejecución.** No inicializaba la
  cuenta atrás, a diferencia de `C` y `LC`. Son 185 s.
- **`qErr` se desplazaba en el panel 480×320.** Anclar toda la cadena a la
  derecha fijó la unidad pero arrastró la etiqueta `qErr:` con los dígitos.
  Etiqueta y valor son ahora dos campos: la etiqueta pegada al borde izquierdo
  del hueco, el valor anclado a la derecha en 364.

### Cambiado
- **`dph` mostraba un número seguro mucho después de que el detector dejara de
  medir.** `ns_per_volt` es una pendiente local alrededor del ancla en 0.632·Vsat;
  pasada Vsat el pulso de parada ha fallado la ventana y el condensador carga
  hasta la alimentación. `dph` muestra ahora `ovf` fuera del 15–85% de Vsat.
  Vsat se recupera de `zero_offset`, que es 0.632·Vsat por construcción.
- **`dph` en pantalla nunca restaba el diente de sierra.** La pantalla calculaba
  la fase por su propia vía y se saltaba la corrección que el lazo aplica en
  `ltic_phase_error_ns()`: ~14 ns de dispersión 1σ medidos en el equipo. Ahora
  también la resta. Importa sobre todo fuera del algo 10, que es donde `dph` es
  la única vista de la fase real. El campo `qErr` deja de estar condicionado al
  algo 10.
- **Cada columna tiene una línea de alineación derecha (480×320).** La izquierda
  termina donde «hPa» en la fila BMP, la derecha donde «ns» en la fila de fase.
  `Vct`, `% rH` y la corriente del INA se anclan ahora a esas líneas. Las líneas
  se miden con `textWidth()` en el primer uso en vez de fijarse como constantes.
- **Las filas de sensores se agrupan por columna (480×320).** BMP y AHT ocupan
  la columna izquierda y los campos eléctricos la derecha: la fase arriba y los
  raíles justo debajo. `AHT` y `Vph`/`dph` intercambian su sitio.
- **`dPh:` pasa a `dph:`**, para coincidir con `Vph:`. Cambiado a la vez en el
  TFT y en el informe serie, que debían coincidir.
- **El aviso de survey-in pasa de la cabecera a la barra de estado.** Parpadeaba
  entre el nombre y el reloj, y en el panel de 480 no aparecía en absoluto. Ahora
  se añade a lo que la barra ya dice: `DISCIPLINED  FIX OK SURVEY` (`SV` en 320).
  La barra repinta todo su fondo antes de dibujar, así que la palabra no puede
  quedar recortada por el relleno de un campo vecino, y ahí no necesita parpadear
  para verse. La condición no cambia: aparece tras el timeout del survey-in si el
  receptor sigue midiendo, y desaparece al llegar el Time Mode.
- `g_time_offset` (int8, horas) pasa a `g_time_offset_min` (int16, minutos).
  `g_tz_auto` (bool) pasa a `g_tz_mode` (manual / auto-EU / POSIX).

### EEPROM
- Bloque de zona horaria en `[234..284]`.
- **Los ajustes existentes se migran automáticamente, sin reset de fábrica.**
- **Volver a una versión anterior es unidireccional**: v0.94 leerá un desfase
  sensato en horas enteras, pero una regla `TZ` no cabe allí y se perderá.

### Documentación
- Movida a [`doc/`](../doc/); los archivos en inglés llevan sufijo `_EN` para que
  los tres idiomas se nombren igual. El `README.md` raíz es ahora un índice breve
  que GitHub muestra en la página del proyecto.
- Las guías de puesta en marcha del flash-ring eran huérfanas; ahora llevan la
  misma navegación de idiomas que el resto.
- Su cifra de presupuesto de flash llevaba cinco versiones sin actualizar
  (~170 KB en v0.90). Ahora indica 216976 B (212 KB) en v0.95, ~44 KB de
  margen — medido, no estimado. La guía advierte además de que el porcentaje
  del IDE cuenta sobre los 512 KB completos: «41%» es en realidad el 83%.

### Notas
- `tz_table.h` se genera. Vuelve a ejecutar `tools/gen_tz_table.py` cuando se
  actualice tzdata.
- Africa/Casablanca y Africa/El_Aaiun degradan a su desfase estándar con aviso:
  su DST sigue el ramadán, que el formato POSIX no puede expresar.

---
## [v0.94-rtos] — 2026-07-15


### Corregido
- **El campo de frecuencia en 320×240 seguía dibujándose con las fuentes GFX.**
  La v0.93 devolvió el panel pequeño a las fuentes clásicas, pero la corrección
  solo llegó a la ruta de dibujo directo — y esa ruta nunca se ejecuta, porque
  los sprites se crean en *ambos* paneles, no solo en el de 480×320. La rama de
  sprite seguía con `GF_FREQ`/`GF_STATUS` codificados, así que la lectura (y
  `no signal`) se seguía renderizando en FreeMono. Ahora pasa por las mismas
  macros `TFT_FONT_*` que todo lo demás.
- **La frecuencia temblaba lateralmente en el panel 480×320.** La lectura
  estaba centrada, así que cualquier cambio de longitud movía todos los
  caracteres: la ventana de promediado cambia los decimales, y
  10000000.0000 → 9999999.9999 pierde un carácter entero, repartiendo el
  centrado esa diferencia entre ambos extremos. La lectura se ancla ahora por
  su borde derecho en x=464, elegido para que la nominal `10000000.0000 Hz`
  (16 caracteres × 28 px de ancho fijo = 448 px) siga cayendo justo en el
  centro, dejando 16 px de aire a cada lado. «Hz» ya no se mueve; solo los
  dígitos. Los mensajes de estado siguen centrados — usan la fuente
  proporcional, donde no hay columnas que alinear.

### Cambiado
- **El marco es blanco en ambos paneles.** Además de igualar al panel grande,
  esto es lo que permite que el sprite de datos de 1 bit lleve el marco él
  mismo: ese sprite tiene exactamente dos colores (blanco y fondo), así que el
  marco azul marino no podía dibujarse *dentro* de él y había que repintarlo en
  el panel tras cada envío. El blanco significa que marco y texto salen ahora
  juntos en una transferencia atómica, en ambos tamaños. El separador de la
  cabecera se movió al sprite de frecuencia por la misma razón (su paleta de
  4 bits ya contiene blanco).
- **El splash ya no usa las fuentes GFX.** Era el último reducto de GFX en el
  panel pequeño, lo que obligaba a quien actualizara desde la v0.92 a añadir
  `LOAD_GFXFF` a `User_Setup.h` o ver el subtítulo reducirse a una sola «p» —
  un fallo críptico a cambio de una mejora cosmética. El subtítulo usa ahora la
  fuente clásica 4 (que lleva el alfabeto completo — las fuentes 6/8 son las
  que no tienen letras) y los créditos la fuente 1 en ambos paneles. **Una
  compilación 320×240 solo necesita ahora `LOAD_GLCD`, `LOAD_FONT2` y
  `LOAD_FONT4`**; `LOAD_GFXFF` se requiere únicamente para la de 480×320. Las
  macros huérfanas `GF_TITLE`/`GF_SUB`/`GF_CREDIT` y la rama muerta de 320 del
  bloque `GF_*` desaparecen con ello.
- Las etiquetas de la barra de estado bajan 2 px en el panel 320×240. Van en
  mayúsculas, así que el espacio para descendentes al pie de la caja del glifo
  está vacío y el centrado geométrico se lee alto; el desplazamiento centra lo
  que el ojo realmente ve. El panel 480×320 no cambia.
- Subida de versión a v0.94-rtos, incluidas las cabeceras de cada archivo (que
  aún indicaban v0.92).

## [v0.93-rtos] — 2026-07-14

### Corregido
- **Las cuentas atrás iban más lentas que el reloj.** El calentamiento del OCXO
  y las calibraciones medían sus segundos con `vTaskDelay(1000)`, que duerme
  *durante* un segundo en vez de *hasta* el siguiente — así que las lecturas del
  ADC, las impresiones por serie y cualquier apropiación se sumaban encima, y la
  cifra mostrada se retrasaba respecto al tiempo real (tanto más cuanto más
  cargado el sistema). Ambas usan ahora `vTaskDelayUntil`, que absorbe el tiempo
  de trabajo y mantiene cada paso como un segundo real. La cuenta atrás de
  calibración además se paraba en 1 en lugar de llegar a 0.
- **Un survey-in que sobrevive a su ventana de monitorización ya no es
  invisible.** Cuando salta el tiempo de seguridad, el firmware deja de
  consultar pero el receptor sigue haciendo el survey («continuing anyway» en el
  registro) — y con la banda de frecuencia de vuelta mostrando la frecuencia,
  nada en pantalla lo decía. Un `SURVEY` de pulso lento se sitúa ahora en la
  cabecera entre la versión y el reloj, y se apaga solo cuando el receptor
  informa de Time Mode (`HDOP: TIME`), que es la señal real de finalización del
  survey.
- **`qErr` dejaba caracteres residuales en el panel ILI9488** (visto como
  `qErr: -1.6 nsss`). El relleno de texto del campo era de 55 unidades de autor
  (~82 px), mientras que el valor más ancho, `qErr: -21.3ns`, necesita ~104 px
  en FreeSans 9pt — TFT_eSPI solo repinta el fondo bajo el relleno, así que la
  cola de la cadena anterior, más larga, sobrevivía. Relleno ampliado a 75
  unidades (~112 px), que cubre el texto y sigue despejando el campo `Vdd`
  anclado a la derecha.
- **Vctl / Vcc / Vdd marcaban 0,000 V durante todo el calentamiento del OCXO.**
  Esas medias del ADC se muestrean en el bucle principal de la tarea de control,
  pero `do_warmup()` se ejecuta *antes* de entrar en ese bucle y solo dormía —
  así que nada las llenaba. La cuenta atrás del calentamiento ahora muestrea los
  mismos tres canales cada segundo, igual que ya hace `wait_secs_pwm()` durante
  la calibración.
- **La lectura de frecuencia quedaba a la derecha del centro y saltaba de
  lado.** El valor se formateaba con `dtostrf(..., 14, ...)`, rellenándolo por
  la izquierda hasta 14 caracteres; `MC_DATUM` centraba luego la cadena
  *incluyendo* esos espacios invisibles, así que los dígitos visibles quedaban
  ~40 px a la derecha del centro — y como el número de espacios varía con la
  ventana de promediado (1–4), la lectura se desplazaba al cambiar la precisión.
  Se elimina el ancho de campo: `GF_FREQ` es FreeMonoBold, que ya mantiene los
  dígitos en columnas fijas, así que el relleno no aportaba nada. Con él
  desaparece el apaño del espacio final en el panel de 480.

### Cambiado
- **Los paneles 320×240 vuelven a las fuentes clásicas en la pantalla de
  trabajo.** v0.92 pasó todos los paneles a las fuentes libres GFX; en 480×320
  fue una mejora clara, pero a 320×240 los tipos proporcionales son demasiado
  anchos para una maquetación pensada para las numéricas — los valores se salían
  de sus columnas hacia la vecina y el divisor central cortaba lo que
  desbordaba. Tampoco había un tipo menor al que recurrir (FreeSans empieza en
  9 pt; por debajo solo está el ilegible TomThumb de 3×5). El panel pequeño usa
  ahora la fuente 2 para la cabecera y la rejilla, la 4 para la barra de estado
  y la 1 ×3 (ancho fijo) para la frecuencia, mientras que el splash mantiene GFX
  en ambos paneles. Las macros `TFT_FONT_*` eligen esto en tiempo de compilación
  — sigue habiendo una maquetación, no dos. El divisor central de columnas es
  ahora solo de 480 (a 320 no hay sitio), y el marco vuelve al azul marino en el
  panel pequeño.
- **Las regiones vivas de la pantalla usan doble búfer con sprites.** La
  cabecera, la banda de frecuencia y el área de datos se renderizan cada una en
  un `TFT_eSprite` en RAM y se envían al panel en una sola transferencia SPI
  continua, en vez de borrar el panel con `setTextPadding` y dibujar encima. Ese
  borrar-y-luego-dibujar se veía como un parpadeo una vez por segundo, sobre
  todo en el panel 480×320, donde limpia 2,4× los píxeles. Las paletas lo
  abaratan (4 bits cabecera/frecuencia, 1 bit datos; ~25 KB en total en el panel
  grande). Si `createSprite()` falla con un montón fragmentado, cada banda
  recurre al dibujo directo — vuelve el parpadeo pero nada se rompe; el registro
  de arranque indica qué ruta está activa.
- **Los mensajes de estado ahora se escriben completos y nombran qué
  calibración corre.** `WARMUP 285s` → `OCXO warmup 285s`, `SVIN 120s 5m` →
  `Survey 120s +/-5m`, y el ambiguo `CAL 245s` pasa a ser `Calibrate`, `Tune` o
  `LTIC cal` — C, CT y LC tardan tiempos muy distintos, así que una cuenta atrás
  a secas decía poco al operador. Ambos paneles. Ojo: las dos cifras son de
  distinta naturaleza: el calentamiento y las calibraciones cuentan hacia abajo,
  mientras que el survey-in cuenta hacia arriba (el receptor informa del tiempo
  transcurrido, y la finalización depende también de la precisión, así que una
  cifra de «restante» sería una conjetura).
- **`SPI_FREQUENCY 40000000` es ahora el ajuste documentado** (el README decía
  27 MHz mientras `gpsdo_config.h` ya indicaba 40). El SPI1 del F411 llega hasta
  50 MHz, así que 40 deja margen; importa sobre todo en el panel 480×320, donde
  un envío de sprite es una única transferencia cuya duración escala con el
  reloj. Baja a 27 MHz si los cables largos dan problemas.
- **Las líneas de créditos del splash ganan interlineado en el panel 480×320.**
  El hueco de 12 unidades de autor escala allí a solo ~16 px, y los créditos son
  FreeSans 9pt (~13 px de alto), así que ambas líneas se fundían visualmente. El
  panel grande usa ahora un hueco de 16 unidades (~21 px, interlineado ~1,6×);
  el panel 320×240 mantiene 12, que encaja con su fuente 6×8.
- `dPh:` y `qErr:` en el ILI9488 pierden el espacio antes de su unidad `ns`.
- Incremento de versión a v0.93-rtos.

## [v0.92-rtos] — 2026-07-12


### Cambiado
- **Splash simplificado y proporciones de la pantalla de operación afinadas.**
  Se eliminó el gran título verde «GPSDO» de la pantalla de inicio; el subtítulo
  «GPS Disciplined OCXO» ahora aparece elevado en la parte superior, como en el
  diseño original 320×240. En la pantalla de operación, el texto de la cabecera
  se redujo al tamaño de la fuente de datos, la barra de estado inferior se
  redujo a la mitad de su altura con una fuente de estado más pequeña, y el
  espacio recuperado pasó a un mayor interlineado entre las filas de telemetría
  (paso de fila 17→20 autoral) para que la rejilla respire. La fuente de datos
  se mantiene en FreeSans 9pt.
- **Todo el texto del TFT migrado a las fuentes libres Adafruit GFX (GFXFF).**
  La cabecera, el gran indicador de frecuencia, la rejilla de datos, la barra de
  estado y el título/subtítulo de la pantalla de inicio se dibujan ahora con
  FreeSans / FreeMono en lugar de las clásicas fuentes GLCD numéricas. Esto
  corrige un error de larga data en el que las cadenas con letras dibujadas con
  las fuentes numéricas (6/8, que solo contienen `0-9 . : - a p m`) se reducían a
  un único glifo — de forma más visible el subtítulo «GPS Disciplined OCXO» que
  aparecía como una sola «p», y la etiqueta de la barra de estado que quedaba en
  blanco sobre una barra de color. Una capa de fuentes por rol y por panel
  (`GF_DATA` / `GF_HEAD` / `GF_STATUS` / `GF_TITLE` / `GF_SUB` / `GF_FREQ` en
  `gpsdo_config.h`) selecciona automáticamente FreeSans 9/12 pt, FreeSansBold
  12/18/24 pt y FreeMonoBold 18/24 pt para los paneles 320×240 y 480×320, de modo
  que el mismo código de diseño sirve para ambos. La frecuencia grande usa
  FreeMonoBold para que sus dígitos mantengan ancho fijo y no se desplacen al
  cambiar el valor.
- **Requiere `#define LOAD_GFXFF` en `User_Setup.h`** (ver README). Las antiguas
  líneas `LOAD_FONT2/4/6/8` ya no son necesarias; `LOAD_GLCD` se conserva solo
  para las dos líneas de créditos en letra pequeña de la pantalla de inicio.
- **Diseño de la pantalla de operación recalculado geométricamente para
  480×320.** Los límites de las bandas (frecuencia, rejilla, sensores, estado)
  se recalcularon para que las filas más altas de las fuentes proporcionales
  nunca crucen un separador en ninguno de los paneles, ambas columnas de datos
  llenan todo el ancho con un tenue divisor central, y la barra de estado llena
  toda la banda hasta el borde inferior de la pantalla (sin franja de color
  muerta bajo la etiqueta). Los valores de la rejilla se anclan con datum
  derecho, de modo que los anchos cambiantes quedan fijos en lugar de desplazarse.
  Verificado en el panel ILI9486 480×320.

### Corregido
- **Eliminado el texto obsoleto «aún no implementado / phase A» de la CLI y la
  telemetría.** `LA` con un valor incorrecto decía "0..9 (10=LTIC, not yet
  available)", `LL` imprimía "(loop not yet implemented — phase A)", y la
  ayuda/comentarios aún describían el algo 10 como una vista previa sin
  implementar. El algoritmo 10 disciplina el lazo desde hace muchas versiones;
  ahora todo describe el lazo de fase de 3 etapas ACQ→DPLL→LOCK en
  funcionamiento. (`Vdd:` en el TFT también ganó un espacio antes de su valor
  para coincidir con las demás etiquetas.)
- **Las animaciones del spinner LED (calentamiento / survey-in / calibración)
  iban ~5× demasiado lento y a saltos.** La tarea de pantalla despierta con la
  notificación PPS de 1 Hz, pero los spinners avanzan de fotograma cada 200 ms
  — así que con el despertar cada 1100 ms solo avanzaban una vez por segundo. La
  tarea ahora despierta ~cada 150 ms mientras hay una animación activa (y
  mantiene el ritmo lento de 1100 ms si no, ya que el reloj solo cambia una vez
  por segundo). Para que el despertar más rápido no reenvíe segmentos idénticos
  por el TM1637 bit-bangeado por software (~5–8 ms por escritura), una pequeña
  caché de escritura (`tm_set`) omite la transferencia cuando el patrón no
  cambia. Es una corrección de planificación/caché — sin DMA; DMA sigue siendo
  un paso futuro aparte para la ruta TFT SPI.
- **Un suelo de amortiguación elevado no surtía efecto tras reflashear — el
  enganche oscilaba LOCK↔DPLL.** El multiplicador de amortiguación se persiste
  en el anillo Flash (datos vivos) y se restaura al arrancar. La Flash escrita
  por un build con el suelo antiguo de 0,30 recargaba por tanto damp = 0,30
  incluso tras subir el suelo a 0,45, y como damp solo se adapta en cruces del
  ciclo límite, se quedaba ahí atascado — el lazo corría al 30 % de autoridad,
  la fase subía por encima del umbral de enganche y el lazo cazaba LOCK↔DPLL
  cada ~30 s (visto en hardware). El damp restaurado se acota ahora a la banda
  legal actual al cargar (anillo Flash y EEPROM), así que un reflasheo surte
  efecto de inmediato. Los límites de damp se movieron a la cabecera compartida
  para que el almacenamiento y el aprendiz coincidan.
- **El TFT ahora muestra qErr, y la fase recibe una etiqueta `dPh:`.** En algo
  10 con SAW activo, el hueco derecho de la fila de sensores encabeza con el
  diente de sierra del receptor `qErr:…ns` y sigue con `Vdd:` acortado a 1
  decimal. Ambos se dibujan por separado — qErr a la izquierda, Vdd anclado al
  borde derecho de la pantalla — así que Vdd ya no se desplaza lateralmente
  cuando qErr cambia de ancho. Con SAW apagado se muestra solo Vdd a plena
  precisión, aún anclado a la derecha. La fase LTIC de la izquierda se etiqueta
  `dPh:±…ns` (sin espacio tras `Vph:`) para una lectura más clara y coherente;
  el informe serie usa la misma etiqueta `dPh:` tras `Vphase:` para que
  coincidan. qErr y dPh usan un campo de ancho fijo con signo (signo siempre visible,
  magnitud justificada a la derecha), así que los dígitos y las unidades se
  quedan quietos en vez de saltar de lado al cruzar cero o cambiar de número de
  cifras.
### Corregido
- **LOCK podía perder el enganche con un OCXO a la deriva — ahora lleva un
  término de frecuencia suave.** En la rama normal de LOCK la ruta de frecuencia
  estaba desactivada (freq_term = 0), así que la única defensa contra una deriva
  real del OCXO era el lento feed-forward de deriva. En hardware caliente se
  retrasaba mucho y la fase se salía de la ventana de enganche (11 → −425 ns en
  51 s, luego LOCK→DPLL→ACQ). LOCK aplica ahora un término ligero de 0,1×Kp —
  suficiente para cancelar la deriva viva en cada actualización, lo bastante
  suave para no inyectar ruido de TIM2 en un enganche silencioso. Se combina con
  el feed-forward más rápido (abajo). Análisis de causa raíz: GML-5.2.
- **Eliminado el ciclo límite en ACQ (oscilación de PWM de ±150 LSB).** El
  algoritmo 10 tomaba su error de frecuencia de avg10 (cuantización de 0,1 Hz);
  por Kp (~1550 LSB/Hz) producía saltos de PWM de ±150 LSB en un ciclo de ~10 s,
  que impedían que la fase se asentara bajo el umbral de enganche y ralentizaban
  la adquisición. Ahora usa avg100 (0,01 Hz), 10× más fino, y la adquisición se
  asienta limpiamente. Análisis: GML-5.2.
- **El feed-forward de deriva ahora hace bootstrap tras el enganche.** Su primera
  ventana de aprendizaje era lenta (30 s), así que una deriva rápida tras el
  enganche escapaba antes de que se moviera. Ahora corre tres ventanas rápidas de
  8 s con un paso mayor justo tras el enganche (absorbiendo la deriva en
  ~10–20 s) y luego se relaja al régimen silencioso de 30 s.
- **Suelo de amortiguación subido 0,30 → 0,45.** El aprendiz podía amortiguar
  tan fuerte que el lazo tenía solo el 30 % de autoridad de corrección y no podía
  seguir la deriva; 0,45 aún amortigua un ciclo límite pero conserva autoridad
  para seguir.

### Cambiado
- **El anclaje de calibración LC es ahora universal — 0,632·Vsat, derivado por
  placa.** El detector es una rampa de carga RC V(φ) = Vsat·(1 − e^(−φ/τ)); el
  punto φ = τ, donde V = 0,632·Vsat, es la misma altura fraccional en todo
  detector exponencial sin importar Vsat. LC recupera ahora Vsat con un ajuste
  1-D (linealizar −ln(1 − V/Vsat) frente a t, elegir el Vsat de menor residuo) y
  ancla ahí. El 1,85 V fijo anterior solo funcionaba porque los detectores de
  Jaroslaw y Dan Wiering tienen ambos Vsat ≈ 2,93 V; un detector con otro Vsat
  habría perdido la banda. LC se autoadapta ahora por placa sin configuración, y
  `LTIC_ZERO_ANCHOR_V` queda retirado. Verificado en ejecuciones registradas:
  Vsat recuperado al ~0,3 %, los anclajes concuerdan al ~0,8 % entre ejecuciones.
  Física y derivación: GML-5.2.
- **El subtítulo del splash** ahora dice `GPS Disciplined OCXO` (espacio, no guión).
- **Calibración LC — punto de trabajo anclado + ns/V por pendiente local (Opción D).**
  El detector de fase de rampa es exponencial (1k/1n, τ≈1 µs), así que ns/V no es
  constante a lo largo de la rampa, y un promedio de todo el tránsito (range/span)
  variaba ~15–20 % entre ejecuciones — según dónde el arm del picDIV aparcara la
  fase. ns/V se toma ahora de la pendiente LOCAL dV/dt en una ventana de ±0,20 V
  alrededor de un punto de trabajo fijo (LTIC_ZERO_ANCHOR_V = 1,85 V). zero_offset
  se ancla en ese punto — el centro repetible de la rampa, lejos de las zonas
  muertas del detector medidas por Dan Wiering (la caída del Schottky + pull-down
  por debajo de ~0,05 V, y el riel/wraparound del ADC cerca de 3,3 V). Si un
  barrido nunca cruza la banda de anclaje, el código recurre al antiguo promedio
  range/span y lo indica.

  Hallazgos de banco en varias ejecuciones LC con resolución de 1 s:
  * El anclaje es exacto — ejecuciones consecutivas sitúan zero_offset en
    1,8500 V cada vez.
  * La dispersión de ns/V entre ejecuciones cayó de ~15–20 % (antiguo promedio
    range/span) a unos pocos por ciento. Con ambas ejecuciones barridas a la
    MISMA tasa es ~2,8 %; el residuo lo domina la cuantización de la tasa de
    barrido, no el ajuste de pendiente — avg100 resuelve la tasa a 1 ns/s, así
    que una etiqueta «−5» vs «−6» lleva ±0,5 ns/s y las bandas de confianza de
    ambos ns/V se solapan. Esto no perjudica a LOCK: el lazo usa el ns/V exacto
    que midió, a la tensión en la que realmente trabaja.
  * La ventana de ajuste se amplió a ±0,20 V (LTIC_ANCHOR_WIN_V): más puntos en
    la banda (~70 vs ~35) promedian el ruido del ADC, reduciendo la dispersión a
    igual tasa de ~5,9 % con ±0,10 V a ~2,8 %.
- **Registro de diagnóstico LC por segundo.** Durante el barrido de muestreo, LC
  imprime ahora una línea `t=/V=/n=` por segundo, haciendo visible toda la rampa
  en una captura (se usó para derivar la Opción D).

### Corregido
- **El informe serie se imprimía dos veces por segundo en RD/RH con fix del GPS.**
  vDisplayTask recibe notificación de dos fuentes de ~1 Hz — el relé de frecuencia
  (por PPS) y el parser del GPS (por sentencia de tiempo) — así que con fix se
  despertaba dos veces por segundo y emitía dos líneas de informe. La línea serie
  se controla ahora por un cambio del contador de PPS, de modo que se imprime
  exactamente una por segundo; la pantalla sigue refrescándose en cada
  notificación. Reportado por Dan Wiering.
- **Ortografía del nombre en los agradecimientos** corregida a «Wiering» (a
  petición del autor).
- **La lectura de fase `Vph` del TFT era código muerto, y erróneo si se activaba.**
  Dependía de la constante de compilación `LTIC_NS_PER_VOLT` (0 por defecto, así
  que el valor en ns nunca aparecía una vez calibrado el detector) y, de haberse
  fijado, calculaba `V × ns_per_volt` desde 0 V en vez de relativo a `zero_offset`.
  Ahora usa los `g_ltic.ns_per_volt` y `zero_offset` MEDIDOS por LC, mostrando una
  fase con signo `(V − zero_offset) × ns/V` que coincide con el error del lazo, o
  solo los voltios cuando no está calibrado.
- **CT rechazaba OCXOs de span estrecho (mejores).** El chequeo de ganancia
  del planta limitaba K a 0,1 mHz/LSB, pero un span EFC estrecho es deseable —
  menos Hz/LSB significa más resolución y es una vía hacia E-12. El equipo de
  Dan Wiering mide 0,048 mHz/LSB (~1,05 V de span EFC) y se rechazaba
  erróneamente. Límite inferior bajado a 0,02 mHz/LSB; ahora solo se rechazan
  ejecuciones de ruido/sin-GPS.
- **Correcciones del diseño ILI9488 (480×320) — a partir de fotos de usuarios,
  aún no verificadas en un panel.** Los primeros usuarios Dan Wiering y lucido
  enviaron fotos de sus montajes 480×320. Se abordaron varios problemas a
  partir de esas imágenes sin un ILI9488 a mano: (1) la fuente del cuerpo se
  sobre-escalaba — TFT_F mapeaba fuente 2→4 (creciendo 1.63× mientras las filas
  escalan solo 1.33×), así que las líneas se solapaban verticalmente y la barra
  de estado se salía de la pantalla; la fuente del cuerpo se mantiene ahora en
  2. (2) La fila del sensor BMP se acortó (temperatura y presión a 1 decimal)
  para que los glifos escalados más anchos no invadan la columna AHT. (3) A las
  instrucciones de `User_Setup.h` les faltaba `LOAD_FONT8`, que necesita la
  lectura de frecuencia — sin ella esa línea queda en blanco. Son correcciones
  «al mejor criterio» a partir de fotografías; un pase final de geometría
  seguirá cuando haya un panel ILI9488 a mano. Los paneles pequeños 320×240 no
  se ven afectados (TFT_F es identidad ahí).
- **LOCK podía perder el enganche con un OCXO a la deriva (rebote LOCK→DPLL→ACQ).**
  Con una deriva de frecuencia real (~8,5 ns/s medidos en hardware caliente), la
  fase se salía de la ventana de enganche — 11 → −425 ns en 51 s — mientras la
  corrección era demasiado débil para seguirla: el aprendiz de amortiguación
  había tocado suelo en 0,30 (corrección al 30 % de autoridad) y el
  feed-forward de deriva aún recogía su primera ventana de 30 s, así que nunca
  se movió antes de perder el enganche. Dos cambios: el suelo de amortiguación
  se subió 0,30 → 0,45 (conserva autoridad para seguir la deriva sin dejar de
  amortiguar un ciclo límite), y el feed-forward ahora hace BOOTSTRAP tras el
  enganche — tres ventanas rápidas de 8 s con un paso mayor absorben la deriva
  en ~10–20 s, luego se relaja al régimen lento y silencioso de 30 s. Simulado
  sobre la deriva registrada, la fase ahora se mantiene cerca de −125 ns en vez
  de escaparse. Los montajes estables de baja deriva (p. ej. con referencia Rb)
  no se ven afectados — el bootstrap converge de inmediato y el suelo más alto
  sigue siendo amortiguación neta.
- **Fase en ns añadida al informe serie**, tras `Vphase:`, una vez que LC ha
  calibrado el detector — `(V − zero_offset) × ns/V`, la misma convención que
  el lazo y la fila del TFT.
- **El anclaje de LC es ahora el punto medio medido de la rampa, no 1,85 V
  fijo.** El anclaje de pendiente local estaba fijado a la banda del detector
  de Jaroslaw; un equipo cuya rampa barre otro rango (el de Dan va más bajo,
  ~1,3 V) perdía la ventana de anclaje por completo y recurría al promedio
  range/span (resultado "débil"). El anclaje es ahora `vlow + span/2` del
  barrido real, usando la constante `LTIC_ZERO_ANCHOR_V` solo cuando cae
  dentro de la banda barrida. LC se autoadapta por placa.
- **La presión en el TFT podía invadir la columna AHT.** La presión BMP se
  imprimía con 2 decimales (`1013.25hPa`), que con presiones de 4 dígitos se salía
  de la columna izquierda. Reducida a 1 decimal (`1013.2hPa`), igual que el
  informe serie.
- **Rebote de LOCK en arranque en caliente (desperdiciaba ~1 min de los ~8 min
  de arranque a lock).** Un LOCK/DPLL persistido se reanudaba mientras la lectura
  de fase fuera válida (en la rampa), aunque estuviera lejos de zero_offset —
  p. ej. Vphase ≈2,09 V frente a un anclaje de 1,85 V (~260 ns de desvío). LOCK
  se enganchaba, DPLL juzgaba la fase demasiado lejos un minuto después y caía
  hasta ACQ, así que el pull-in completo corría igualmente tras un desvío inútil.
  La protección de arranque ahora degrada un LOCK/DPLL persistido a ACQ salvo que
  la fase sea válida Y esté dentro de la ventana ACQ de zero_offset. El arranque
  en frío no se ve afectado (el estado por defecto es ACQ); un arranque en
  caliente genuinamente centrado sigue reanudando LOCK de inmediato.

---

## [v0.90-rtos]

### Añadido
- **Búfer en anillo en Flash con nivelado de desgaste para datos "vivos".** La
  deriva/amortiguación aprendidas, la calibración LC y el último PWM se
  auto-guardan ahora en un sector de Flash dedicado (sector 6, 0x08040000,
  128 KB) como un anillo de slots de 32 bytes. Cada guardado programa el
  siguiente slot vacío; el sector se borra solo cuando el anillo da la vuelta
  (una vez cada 4095 guardados), así que a 100 guardados/día el Flash dura del
  orden de mil años. Cada slot lleva un CRC y un número de secuencia; un slot
  escrito a medias (corte de energía) falla el CRC y se usa el anterior válido.
  Una cabecera con firma + versión de formato hace el firmware robusto frente a
  borrado de chip completo, programación solo por sectores, primer arranque y
  restos de basura en Flash por igual (un sector ajeno o en blanco se detecta y
  reinicializa).
- **Auto-guardado con histéresis.** Los datos vivos se escriben solo cuando se
  han asentado en un nuevo nivel: la deriva cambió > 8 LSB o la amortiguación
  > 0,03, Y han pasado al menos 20 min desde el último guardado. Una calibración
  `LC` exitosa guarda de inmediato.
- **Comando `FR 0|1`** (guardado con `ES`, activo por defecto) conmuta el búfer
  en anillo en tiempo de ejecución — sin flag de compilación, así que sin
  sorpresas de caché de compilación. `FR 0` detiene toda actividad del anillo.
- **Comando `EW`** muestra diagnósticos de desgaste del Flash: ciclos de borrado
  y slots usados.
- **Corrección de diente de sierra (qErr) para LTIC (`SAW 0|1`).** Los receptores
  de temporización u-blox generan el 1PPS dividiendo un reloj interno, así que
  cada pulso cae hasta un periodo de reloj lejos del tiempo GPS real — un error
  de cuantización por pulso que el receptor reporta como `qErr` en UBX-TIM-TP.
  Un sniffer pasivo parsea ese mensaje (qErr es un campo con signo de 32 bits en
  picosegundos, en el mismo offset en LEA-6T, LEA/NEO-M8T y ZED-F9T, así que un
  solo parser sirve para todos) y la ruta de fase del TIC lo resta, eliminando
  el diente de sierra de granularidad del receptor y dejando el error propio del
  OCXO. En un LEA-6T (21 ns de granularidad) este es el término de fase de corto
  plazo dominante. TIM-TP se habilita automáticamente al iniciar el GPS; `SAW`
  conmuta la corrección (guardada con `ES`, desactivada por defecto) y muestra
  qErr en vivo.

### Cambiado
- **`ES` ya no sobrescribe los valores aprendidos/de calibración con el anillo
  activo.** Con `FR 1`, la calibración (ns_per_volt, zero_offset, range_ns,
  centre_v) y la deriva/amortiguación aprendidas pertenecen exclusivamente al
  anillo; `ES` escribe solo ajustes genuinos (ganancias PID, umbrales, flags).
  Con `FR 0`, `ES` sigue guardando esos valores vivos en EEPROM como respaldo, y
  `eeprom_recall()` los siembra al arrancar, de modo que migrar una EEPROM
  antigua conserva su calibración.

### Corregido
- **`LC` ya no pelea con el lazo de disciplina.** Ejecutar `LC` mientras el
  algoritmo 10 disciplinaba activamente permitía que el lazo moviera el PWM al
  mismo tiempo que el barrido de calibración, de modo que ambos se corrompían —
  la tasa de barrido medida salía a ±1 ns/s y el rango como valores absurdos
  (1502 / 3518 ns), que la comprobación física rechazaba correctamente. El lazo
  de control se suprime ahora siempre que hay una calibración activa
  (`g_calib_active`), así que `LC` puede ejecutarse en cualquier momento,
  incluso bajo `LA 10`.
- **Rutas de PWM seguras durante la calibración.** La misma protección cubre
  ahora también el pilotaje de holdover térmico del algoritmo 9 y los comandos
  manuales de PWM (`up1`/`up10`/`dp1`/`dp10`/`SP`), que se rechazan con un
  mensaje claro mientras corre `LC`/`CT`, de modo que ninguna ruta pueda
  perturbar un barrido en curso.
- **Que `LC` no dé la vuelta ya no se marca como fallo.** Un detector que no da
  la vuelta dentro del barrido ahora pasa con buena pendiente/centro/span y se
  auto-guarda; solo un resultado genuinamente débil (span diminuto o centro
  fuera de banda) se señala, con el motivo específico. Los mensajes ya no piden
  al usuario ejecutar `ES` tras `LC` — un `LC` exitoso auto-guarda en el anillo
  Flash (esto son datos vivos). `CT` sigue pidiendo `ES`, ya que ajusta valores
  PID.

### Créditos
- Atribución afinada: André Balsa acreditado como autor de v0.06c, la
  inspiración del port a RTOS. Enlace del repositorio corregido.

---

## [v0.89-rtos]

### Añadido
- **Ayuda de lazo auto-aprendida (`LRN`), compartida por el algoritmo 7 y LTIC.**
  Dos aprendices lentos y pasivos — informados por las trazas nocturnas
  referenciadas a Rb de Dan Wiering (un diente de sierra de fase de ~9000 s
  ±80 ns, un bache de ADEV en la constante de tiempo del lazo, y deriva de
  8E-12/día): (1) un **feed-forward de deriva** que estima la pendiente media de
  fase del OCXO en ventanas de 30 s y añade un término de PWM para cancelarla,
  de modo que el lazo deja de perseguir un objetivo móvil y la fase se aplana;
  (2) una **adaptación de amortiguación** que vigila los cruces por cero del
  error de fase y baja la ganancia de corrección ante sobreoscilación, la sube
  cuando va lento — aplanando el bache de ADEV en la constante de tiempo del
  lazo. Ambos corren SOLO en lock, se actualizan como mucho cada 30 s, y están
  fuertemente acotados (feed-forward ±400 LSB, amortiguación 0,5–1,5) de modo
  que una mala estimación no pueda desestabilizar el lazo; ninguno inyecta
  excitación. `LRN 1|0` activa/desactiva (activo por defecto), `LRN R` restaura
  a la teoría, `LRN` a secas imprime el estado en vivo; los valores aprendidos
  se guardan con `ES` (EEPROM 222–230) y se recuperan al arrancar. El informe
  serie muestra una línea `Learn:` en vivo (deriva, pendiente, amortiguación,
  periodo/amplitud del ciclo límite observado).
- **El aprendizaje cubre ahora todos los algoritmos de disciplina (3–10), no
  solo 7/8.** Un único envoltorio `lrn_apply()` alimenta el acumulador de fase y
  el error de frecuencia propios de cada lazo a los aprendices; la NN (algo 9),
  al no tener acumulador de fase explícito, usa solo amortiguación. El estado de
  `LRN` se comparte entre algoritmos.

### UI / Pantalla
- **TFT en color reelaborado para claridad y un poco de vida.** Formato de
  etiquetas consistente con un solo espacio en todo (`Alt: 144m`, `PWM:...`,
  `Uptime: ...`); los campos de valor se alinean ópticamente en la fuente
  proporcional. Un marco azul marino (a juego con la cabecera) enmarca ahora el
  área de datos, con los tres separadores unidos por rieles laterales. La
  frecuencia se vuelve verde en lock. Etiqueta `DATE:` añadida.
- **Splash de arranque refinado**: título a la altura de la frecuencia, dos ondas
  de oscilador que aparecen desfasadas, derivan hasta coincidir y se fusionan en
  una sola onda verde con un halo que crece y se desvanece, seguido de una lista
  de detección de hardware con scroll (ventana de altura fija, los créditos se
  quedan en su sitio).
- **Comando `SPL 0|1`** (guardado con `ES`, 1 por defecto) conmuta la animación
  de arranque. `SPL 0` muestra solo el título y los créditos durante dos
  segundos — para los indiferentes al arte.

---

## [v0.88-rtos]

### Corregido
- **El campo de frecuencia del TFT ya no conserva restos de dígitos tras los
  mensajes CAL/WARMUP/SVIN.** Los mensajes de ocupado y la frecuencia grande
  usan alturas de texto distintas, así que el relleno de texto borraba solo la
  banda de la fuente actual; ahora todo el campo se limpia en cada transición
  ocupado↔normal.

### Eliminado
- **Soporte del puente SPI→T6963C eliminado** (un experimento): `T6963C_Bridge.h`,
  su sección de tarea de pantalla, bloque de configuración y referencias cruzadas
  han desaparecido.

### Documentación
- READMEs (EN/PL/ES) actualizados con el conjunto de funciones LTIC v0.5x–v0.88
  (auto-calibración LC, ganancias auto-ajustadas, ruta de mediana del ADC,
  protección anti-fuga, WU, animaciones LED, color de lock fiable) y una nueva
  sección sobre soporte de TFT en color: cualquier panel TFT_eSPI a 320×240 o
  480×320 con los pasos de configuración.

---

## [v0.87-rtos]

### Corregido
- **Cero tiempo muerto antes del muestreo — la preparación se comía toda la
  banda.** El ADC sigue el ritmo bien (1 muestra/s ≈ 8 mV/paso a 9 ns/s); lo que
  fallaba eran los ~60 s de asentamiento y las lecturas d1/d2 entre comandar la
  rampa y la primera muestra. Un offset fijo se suma a cualquier df que el PWM
  guardado ya tenga (medido +9 ns/s en el banco), así que la fase voló
  0,061→2,62 V a través de toda la banda ANTES de que empezara el muestreo, y el
  ajuste solo veía saturación. Ahora LC re-arma el picDIV (arranque
  determinista desde abajo), comanda el offset y empieza a muestrear en ~3 s; la
  tasa exacta se lee DESPUÉS de la pasada desde un avg100 limpio. Si la
  saturación aún llega antes de 10 puntos de ajuste, el offset se reduce a la
  mitad, se re-arma el picDIV y la pasada se reintenta una vez. La medición
  d1/d2 previa al barrido y la maquinaria adaptativa de reducir/aumentar se
  eliminan — la comprobación física y la tasa precisa posterior a la pasada las
  hacen redundantes.

---

## [v0.86-rtos]

### Cambiado
- **LC rediseñado como una única pasada de abajo hacia arriba — sin sondeo de
  dirección, sin inversiones, sin necesidad de dar la vuelta.** Los registros de
  campo demostraron que el arm del picDIV aparca la fase de forma DETERMINISTA
  ~60 ns por encima del punto de sync (Vphase ≈0,061 V tras cada re-arm), que el
  lado negativo por debajo de ese punto está MUERTO (el orden de los flancos se
  invierte, el pulso desaparece — avg100 mostró una deriva real de −3 ns/s
  mientras la tensión no se movía), y que el lado positivo recorre toda la banda
  hasta una saturación suave. Ahora LC lo explota: tras armar, COMANDA un barrido
  positivo de ~+4 ns/s (offset a partir de la K medida), muestrea toda la banda
  en una pasada, y trata la saturación superior sostenida como el FINAL natural
  de la medición en vez de un fallo. La relectura precisa de avg100 (v0.85)
  escala ns/V con exactitud. La inversión de dirección en pleno barrido y su
  maquinaria de reinicio se eliminan.

---

## [v0.85-rtos]

### Corregido
- **La inversión de dirección ahora COMANDA una tasa de barrido en vez de fiarse
  de una lectura ciega — y la fase ya no se aparca en el borde de la banda.** En
  el banco, la iteración de inversión se detenía en un nominal «−1 ns/s» que en
  realidad era ≈0: avg10 cuantiza a 0,1 Hz (d1=0,1000, d2=0,0000 en el registro),
  así que por debajo de 0,1 Hz la lectura es ruido. Con df≈0 la fase se quedaba
  donde el re-arm del picDIV la dejaba (Vphase 0,061 V — el borde inferior de la
  banda, donde pulsos demasiado estrechos apenas cargan el RC), el barrido
  cubría 5 mV, y la comprobación física tenía que abortar. Ahora, cuando el
  signo se invierte entre iteraciones, LC interpola el punto de 10 MHz P0 a
  partir de los dos últimos offsets y fija la rampa en P0 − 0,06 Hz·(LSB/Hz) —
  un −6 ns/s COMANDADO derivado de la K medida, independiente de la lectura
  cuantizada. Al final del barrido (PWM constante en toda la pasada, así que
  avg100 es limpio a resolución de 0,01 Hz) la tasa real se relee y reemplaza a
  la comandada antes de calcular ns/V, de modo que la escala del ajuste es
  exacta.

---

<!-- ============================================================= -->
<!-- Las versiones anteriores a v0.85 aún no están traducidas al    -->
<!-- español. El texto en inglés se conserva abajo verbatim y se    -->
<!-- traducirá en revisiones sucesivas. Para el historial completo  -->
<!-- traducido, véanse CHANGELOG.md (EN) y CHANGELOG_PL.md (PL).     -->
<!-- ============================================================= -->

> **⚠ Traducción pendiente.** Las entradas de v0.84 hacia abajo todavía están
> en inglés; se irán traduciendo en próximas revisiones. El contenido técnico es
> idéntico al de `CHANGELOG.md`.

## [v0.84-rtos]

### Fixed
- **The in-sweep direction flip now re-measures the rate and FORCES the sign
  to change.** v0.83's defences all fired correctly on air (soft-saturation →
  flip → clean restart → bad result rejected), but the flip itself had two
  defects: (1) the fit's ns/V divides by phase_rate, and the pre-flip rate was
  reused after the flip — a guaranteed wrong scale (ns/V=9.09e6 rejected by
  the guard); (2) mirroring the offset around saved_pwm does not change the
  drift sign when saved_pwm sits far from the true 10 MHz point (+70 gave
  +0.100 Hz, −70 still +0.054 Hz — the railing side, just slower). After the
  flip LC now re-measures df, and if the sign has not flipped it pushes the
  offset further by −2·df·(LSB/Hz) from the measured K and re-checks (≤3
  iterations); the glitch-rejection window is rescaled to the new rate.
  Simulated on the exact on-air numbers: one push lands at −0.054 Hz
  (−5.4 ns/s), the wrapping side at an ideal sweep speed.

---

## [v0.83-rtos]

### Fixed
- **`LC` can no longer be fooled by soft RC saturation.** A run with a fast
  initial offset (10 ns/s) let the phase drift into the RC's soft-saturation
  region (2.9-3.27 V — below the 3.28 V rail threshold, so "live"): the linear
  fit ingested flat saturation points (ns/V ×74 too big), the later drop out
  of saturation (a 2.57 V "jump") was accepted as a wrap, and the result
  (range=209204 ns, zero_offset=1.34 V — outside the detector band) even
  PASSED the volt-vs-volt self-consistency. Three band-relative gates close
  this class: (1) **physics gate** — the committed range cannot exceed what
  the sweep could physically cover (~rate × window × 1.5), else params
  unchanged; (2) **wrap-jump endpoints** must lie within the clean fitted
  band ±50%, so a drop out of saturation is not a wrap; (3) **soft-saturation
  skip** — once the fit has shape, samples far outside its band are treated
  like railed ones (skipped; they feed the in-sweep direction-flip logic).
  All three scale from the run's own observations — full-swing 3.3 V
  detectors are unaffected.

### Added
- **Survey-in animation on the LED displays.** An upper-'o' spinner (segments
  A→B→G→F chasing around the digit's top loop), phase-shifted per digit into a
  wave — visually distinct from the warmup's lower-'o' wave.

---

## [v0.82-rtos]

### Fixed
- **ACQ parked the phase half a range away from the handover point — permanent
  ACQ (1401 cycles on air with Δf≈0).** The ACQ pull target was computed as
  `zero_offset + span/2`, a relic from before v0.66 when zero_offset was the
  band's floor; since then zero_offset IS the band middle, so the loop held the
  phase at its own "centre" while the ACQ→DPLL threshold (measured against
  zero_offset) could never be satisfied. One point of truth now: ACQ pulls
  exactly to zero_offset. A fresh `LC` also clears any old `LCV` override
  (which could silently re-introduce the same stalemate from EEPROM).

### Added
- **Warmup animation on the LED displays.** During OCXO warmup every digit of
  the TM1637/HT16K33 shows the lowercase-'o' chasing-segment spinner,
  phase-shifted per digit so the pattern travels across the display like a
  wave (survey-in keeps the dashes).

### Note
- After upgrading, re-run `LC` once: the previous calibration was taken
  through the old 10-second-averaged ADC path and its zero_offset/range are
  blurred; the rebuilt burst-median path (v0.79) gives a sharper measurement.

---

## [v0.81-rtos]

### Fixed
- **Build fix:** `p_eff` was used by the DPLL/LOCK integrator before its
  declaration (v0.79/v0.80 did not compile). The deadband/soft-knee block is
  now computed first, so both the integrator and the phase term see it.
- **Calibration countdown shows the REAL total time.** The counter used to
  restart for every internal wait segment (30 s, 20 s…), so the display never
  reflected the whole procedure. `LC`/`CT` now preload a realistic total and
  adaptive phases (ramp increase, rail-backoff, direction flip, sweep restart)
  top it up as they occur; every exit path clears it.
- **OCXO warmup restored and made a saved setting.** Warmup was silently
  skipped whenever the EEPROM was valid — so it "disappeared" once a
  configuration was saved, and a cold-started OCXO was disciplined while still
  drifting thermally. Warmup now runs by default on every boot and can be
  disabled with the new `WU 0` command (`WU 1` re-enables; state saved by `ES`
  in EEPROM byte 221, fresh-flash default: on).

### Added
- **LED "CAL" + spinner during every calibration.** TM1637 and HT16K33 show
  CAL on the first three digits and, on the fourth, a chasing-segment
  animation (G→C→D→E) tracing a lowercase 'o' — a clear "working" cue.

---

## [v0.80-rtos]

### Fixed
- **The green frequency colour now means a trustworthy, CURRENT lock.** After
  LTIC dropped from LOCK to ACQ, the display stayed green because the 1000-s
  average still read ~10 MHz — an echo of the past, not the present. Rules now:
  for algorithm 10 green comes ONLY from the loop's live LOCK state (no
  average fallback); for algorithms 0-9 the long-window criterion remains but
  must be backed by the fast 10-s average still within ±50 mHz of 10 MHz, so a
  loss of discipline kills the green in ~10 s instead of minutes.

---

## [v0.79-rtos]

### Fixed
- **LTIC ADC path rebuilt — the 10-second moving average was poisoning the
  loop.** The old path took ONE raw ADC read per PPS through a 10-sample
  (=10 s) moving average: ~5 s group delay (the loop corrected on stale data)
  and, worse, pre- and post-wrap voltages blended into phantom mid-levels — the
  loop saw a smooth ~30 ns/s drift that did not physically exist and kicked the
  real phase (LOCK steps up to 152 LSB, LOCK↔DPLL bouncing). Now each PPS slot
  takes a 16-read burst (~1 ms) and its MEDIAN — no cross-second memory, no
  lag, no wrap blending, single-read glitches fall out — plus an outlier gate:
  a jump >25% of the calibrated span must repeat in the next read to be
  believed (real wraps persist; glitches don't). Note: reading the ADC more
  often would add nothing — the detector charges the capacitor once per PPS,
  so phase information is inherently 1 Hz; the burst maximises the quality of
  that one sample.
- **LOCK is gentle by design: deadband + soft knee + step cap.** Inside a
  deadband (range/40, ≥6 ns — the ADC noise floor) the phase error counts as
  zero and the integrator holds; outside, the error ramps from zero (soft
  knee); the final LOCK step is hard-capped at ≈4 mHz (from measured K). Small
  offsets now get proportionally small pushes instead of full-gain kicks.

---

## [v0.78-rtos]

### Fixed
- **First confirmed on-air LOCK with the LTIC three-stage loop.** Two follow-ups:
  (1) the TFT frequency readout now turns green on LTIC LOCK — it only
  recognised the legacy "hit" trend, so the colour would have waited for the
  1000/10000-s averages to reach mHz; (2) the EEPROM recall guard rejected
  algorithm 10 (`algo > 9 → 0`), so a saved LTIC configuration silently
  reverted to algorithm 0 on reboot — now `> 10`. With this, `ES` fully
  preserves the LTIC setup: algorithm 10, the LC calibration and polarity are
  stored, and the loop gains are re-derived by autotune from the stored
  measurements on every entry, so a reboot comes back locked-capable with no
  manual steps.

---

## [v0.77-rtos]

### Fixed
- **State transitions no longer bounce on the stepped detector read.** With the
  frequency finally held (−0.02 Hz), the loop still ping-ponged ACQ↔DPLL: the
  ADC updates the phase voltage in steps, and each step produced a phantom
  50-100 ns/s "slope" that tripped the V-derived slope gates (entry to DPLL
  blocked for 183 cycles; DPLL demoted after 6). All frequency-quality gates in
  the transitions now use TIM2's Δf (immune to the stepping) — ACQ→DPLL at
  |Δf|≤0.05 Hz, DPLL→LOCK at ≤0.03 Hz, demotions at Δf>0.30 / 0.10 Hz — while
  the voltage is used only for phase POSITION. DPLL demotion also gained the
  same 3-strike persistence LOCK already had, so a single stepped read cannot
  demote. Simulated with stepped reads: no false demotions, clean promotion to
  LOCK.

---

## [v0.76-rtos]

### Added
- **Full LTIC auto-tuning — no hand-set coefficients.** `ltic_autotune()`
  derives EVERY loop gain from the two measured hardware constants: K (Hz/LSB
  from CT) and ns/V + range (from LC). Freq loop cancels ~50% of Δf per step;
  phase loop pulls with τ≈20 s; LOCK is 4× gentler; the ACQ threshold becomes a
  quarter of the measured detector range. Runs automatically after each
  successful LC and on entry to algorithm 10, and prints the derived values.

### Fixed
- **ACQ now drives the TIM2 frequency error, not the voltage-derived drift.**
  The stepped detector read goes flat at a band edge (on air: phase parked at
  0.336 V while a real −0.3 Hz offset persisted, with ACQ↔DPLL bouncing) — a
  V-derived slope is blind there; TIM2 is not.
- **Board polarity no longer inverts the frequency path.** K is positive on
  every board (+PWM → +f), so frequency terms take no `pol`; only the phase
  (Vphase) path does. Routing e_freq through pol=−1 had been inverting a
  correct frequency correction in DPLL — a co-cause of the state bouncing.

---

## [v0.75-rtos]

### Fixed
- **ACQ oscillated (±1 Hz swings, twice frozen by the runaway guard) once the
  calibration was finally CORRECT.** The drift gain used a guessed fixed
  multiplier (×60) that had been implicitly tuned against the old, wrongly
  scaled calibration; with the true ns/V the numeric drift grew ~2.3× and the
  loop over-corrected ~1.8× per step — a textbook overshoot oscillation. The
  gain is now derived from the MEASURED OCXO sensitivity (CT stores 0.40/K in
  g_pid[7].Kp, so LSB-per-Hz is recovered as Kp7/0.40) with a 0.5 damping
  factor: ~60% of the error cancelled per step, unconditionally stable on any
  unit, no per-board tuning. The DPLL frequency term (fixed ×1000, ~6× too weak
  on this unit) is scaled from measured K the same way.

---

## [v0.74-rtos]

### Fixed
- **Wrap-jump quality gate — closes the last known way LC could go wrong.** The
  stepped ADC can report a wrap mid-step, yielding a PARTIAL jump; one was
  accepted as the full span (0.122 V on a ~0.33 V detector), which parked
  zero_offset near the floor (0.09 V) and sent the loop chasing a false centre
  until the frequency ran 3 Hz away. A jump now counts only if it starts from a
  live (un-railed) sample AND is ≥80% of the min–max band actually observed;
  partial jumps are named in the log and the observed band (or time
  cross-check) is used instead. `zero_offset` is now ALWAYS the middle of the
  observed band, never derived from the jump position.
- **Operator verdict line.** LC ends with an explicit "PASSED checks — review
  LL, then 'ES'" or "MARGINAL result — prefer re-running LC before 'ES'", so a
  weak calibration is hard to save by accident.

---

## [v0.73-rtos]

### Fixed
- **Runaway guard rebuilt after a real 3 Hz escape reached PWM 63500 — the old
  guard had three false assumptions.** (1) Its baseline re-anchored on every
  un-railed sample, but during a runaway the phase periodically WRAPS (briefly
  un-railed), so the baseline chased the escape and the 6000-LSB trip never
  fired. It now re-baselines only when genuinely healthy (un-railed AND
  |Δf| < 0.25 Hz). (2) An LSB threshold silently assumes the OCXO's Hz/LSB
  sensitivity; the primary criterion is now the measured frequency error
  itself: phase railed AND |Δf| > 0.5 Hz → freeze (a 2000-LSB backstop
  remains). (3) Freezing the step left the DPLL/LOCK integrator winding up,
  ready to slam PWM on recovery — it is re-seeded to the held PWM while
  frozen. Behavioural test: old guard let the simulated escape reach 6.15 Hz;
  the new one freezes at 0.51 Hz.

---

## [v0.72-rtos]

### Fixed
- **Direction flip now happens IN the sweep, where the rail actually shows.**
  v0.71's 8 s pre-check could not catch the wrong direction: in the rail-prone
  direction the phase exits the sync window only after ~a full range of drift —
  tens of seconds into the sweep (the pre-check passed, then 137 samples
  railed). LC now counts consecutive railed samples during the sweep itself;
  a sustained run (≥15 s) is the direction verdict: it flips the offset sign
  (mirrored around the saved PWM), re-arms picDIV, wipes every accumulator and
  restarts the sweep once. Verified in simulation: wrong side rails at 40 s →
  flip at ~54 s → clean sweep from the good side with the full-span wrap jump
  captured. If both directions rail, the existing mostly-railed abort still
  reports it.

---

## [v0.71-rtos]

### Fixed
- **`LC` auto-detects the ramp DIRECTION — the root cause of every railed
  calibration.** Comparing all field runs revealed the pattern: every failed
  cal had a positive df (ramp pushing the frequency above 10 MHz) and the single
  clean one (range=318) had a negative df. On this detector family the phase
  wraps sawtooth-style only when drifting one way; the other way the pulse just
  widens until the RC pins at the 3.3 V rail and stays. The good direction is
  board-dependent, so LC now probes it: after settling it watches the phase for
  ~8 s and, if pinned to a rail, flips the offset sign, re-arms picDIV and
  settles again (aborting cleanly only if BOTH directions rail). The adaptive
  ramp keeps the detected direction. Also verified: algorithm 7 does NOT run
  during LC (the calibration blocks the control task), so loop interference is
  ruled out.

---

## [v0.70-rtos]

### Changed
- **`LC` is fully self-contained: it ignores the previous calibration.** Per a
  good operator principle — you recalibrate precisely because the stored values
  may be wrong — LC no longer inherits anything from EEPROM/g_ltic: the ramp
  target, wrap threshold, glitch window and prep criterion all start from
  neutral assumptions and everything is measured fresh. This ends the poisoning
  cascade where one bad cal (range=6035) mis-steered the next three runs.
- **Single-wrap range measurement.** The voltage JUMP at a wrap (sawtooth top →
  bottom in one sample) IS the full detector span, so one wrap suffices:
  range = |jump| × ns/V. The ramp target drops to one wrap in the window, i.e. a
  much gentler sweep that no longer pushes the phase out of the picDIV sync
  window onto a rail (the failure seen at 9-22 ns/s). Two wraps, when they occur
  naturally, still enable the independent time cross-check.
- **Prep criterion is universal:** waits for a valid, un-railed, steady phase —
  no assumed centre voltage (detector bands legitimately differ between builds).

---

## [v0.69-rtos]

### Fixed
- **`LC` adaptive ramp is now hardware-agnostic and self-limiting.** The v0.68
  log showed a cascade: a poisoned prior cal (range_ns=6035 from a noise fit)
  set an absurd ramp-speed target, the adaptive increase chased it (offset up to
  1120, 15 ns/s), and the fast ramp pushed the phase out of the picDIV sync
  window entirely — the detector pulse went wide and the voltage pinned at the
  rail for the whole sweep ("180 railed samples"). Three hardware-agnostic
  defences (no detector band is assumed; different builds range from ~0.3 V to
  full 3.3 V swings): (1) the stored range only *guides* the ramp target through
  a wide anti-garbage clamp (20..5000 ns); (2) **rail-backoff** — after each
  ramp increase LC watches ~8 s and, if the phase pins to a rail, halves the
  offset back, re-arms picDIV to regain sync, and proceeds at the speed the
  hardware allows; (3) **self-consistency gate** — results are committed only if
  range ÷ slope implies a physically possible voltage span (≤3.3 V), otherwise
  the previous calibration is left untouched (a bad LC can no longer poison the
  next one).

---

## [v0.68-rtos]

### Fixed
- **`LC` no longer produces garbage when the ramp lands near the OCXO's 10 MHz
  point.** A +70 LSB offset can barely detune the OCXO (df=0.01 Hz → 1 ns/s), so
  no real wrap could occur in the window — yet read glitches (the phase voltage
  updates in steps) exceeded the wrap threshold and produced fake "2 wraps", a
  noise-only fit, and absurd results (ns_per_volt=38615, range_ns=6035). Three
  defences added: (1) **adaptive ramp increase** — if the drift is too slow for
  two wraps in the window, the offset is doubled (capped ±4000) and re-settled;
  (2) **time-validated wraps** — a jump sooner than ~half the expected crossing
  time after the previous wrap is a glitch and is ignored; (3) **volt/time
  range cross-check** — the time between two wraps × phase rate gives an
  independent range measure; if it disagrees >2× with the voltage-span measure,
  the slope is suspect and the TIME range wins (ns/V rescaled to match).

---

## [v0.67-rtos]

### Added
- **`LC` now auto-preps before ramping (operator convenience).** Running `LC`
  used to require a manual `LA 7` / `AP` / "wait for the phase to reach centre"
  sequence first; starting with the phase against a rail was the main cause of
  poor calibrations. `LC` now, on its own: (1) arms picDIV to sync to 1PPS if a
  GPS fix is present, then (2) waits up to ~60 s for the phase voltage to settle
  inside the central band of the detector (centre ± ¼ range, held a few seconds)
  before starting the ramp. It prints each step and proceeds with a clear note
  if the phase can't be centred in time. Just run `LC` — no manual prep needed.

---

## [v0.66-rtos]

### Fixed
- **`LC` now measures the FULL detector range (was a fraction, e.g. <75 ns).**
  Two bugs collapsed `range_ns` on a narrow detector: (1) the wrap threshold was
  a fixed 0.5 V — larger than the whole ~0.33 V detector range — so wraps were
  never detected; (2) `range_ns` was taken from the small slice the phase
  happened to sweep during the ramp, not the detector's full unambiguous span.
  `LC` now sweeps until it has seen **two wraps** (one full cycle), tracks the
  true min/max across wraps for the range, and still fits the slope (ns/V) on
  the clean pre-wrap segment. The wrap threshold is now relative to the detector
  span. Ramp/window retuned (offset 70 LSB, 180 s) so both a long clean slope
  segment and two wraps fit. `LC` reports whether it saw 0/1/2 wraps so you know
  if the range is exact, approximate, or a lower bound.

---

## [v0.65-rtos]

### Fixed
- **DPLL corrected too infrequently for a narrow detector (looked "frozen").**
  DPLL only adjusted PWM every 10 s and LOCK every `lock_interval_s`; on a
  narrow detector the phase sweeps its whole range in ~10-15 s of residual
  drift, so between corrections the phase wandered and wrapped while PWM sat
  still (seen as PWM pinned at one value for 114 samples). DPLL now corrects
  every 2 s. This is *not* a schematic error: in every state PWM (via the RC
  filter → EFC) drives the OCXO — Vphase is only the ADC feedback measurement,
  so there is correctly no analog Vphase→EFC path.
- **LOCK interval clamped to a sane range (1..30 s).** A corrupted
  `lock_interval_s` (e.g. the 50373 seen in a log) would have made LOCK correct
  roughly once every 14 hours; it is now bounded at runtime and in the `LIV`
  command so LOCK keeps tracking.

---

## [v0.64-rtos]

### Changed
- **Removed the unreliable polarity auto-probe; polarity is now set manually.**
  The single-cycle probe could not separate the PWM effect from the phase's own
  drift on a narrow, drifting detector, so it repeatedly detected the wrong sign
  (+1 where the board is −1). ACQ now holds and prints a reminder to run
  `LPOL -1` (or `+1`) then `ES` when polarity is unset, and DPLL/LOCK already
  hold when polarity is unknown. Once `LPOL` is set and saved, all three stages
  use it consistently — this is reliable where the probe was not.

---

## [v0.63-rtos]

### Fixed
- **Detected polarity is now shared by all three stages.** The auto-detected
  sign lived in a static local inside ACQ, invisible to DPLL/LOCK, which then
  fell back to +1 and — on a reversed board with polarity unsaved — drove the
  phase to the ceiling rail with PWM climbing and frequency walking away from
  10 MHz. ACQ now writes the detected sign into `g_ltic.polarity`, so every
  stage uses it (and it prints a reminder to `ES`).
- **DPLL/LOCK hold instead of guessing when polarity is unknown.** With no
  established sign they now output zero correction and let the machine fall back
  to ACQ (which probes), rather than assuming +1 and running away.
- **Runaway guard.** If the phase is pinned to a rail while PWM is pushed more
  than ~6000 LSB from where the loop started, the loop freezes and warns once
  ("check LPOL / re-centre") instead of sliding PWM to an extreme and
  undisciplining the OCXO.

### Note
- Save your polarity: after the loop prints "detected …polarity -1", run `ES`
  so it survives a reboot (this was the root cause of the last runaway — the
  sign was set but never saved, so it reverted to auto/one).

---

## [v0.62-rtos]

### Fixed
- **DPLL and LOCK now apply the board polarity (was ACQ-only).** ACQ used the
  detected/forced `LPOL` sign, but DPLL and LOCK did not — so on a reversed
  board they drove the phase the wrong way, shoving Vphase onto the floor rail
  and dropping straight back to ACQ (the phase would centre in ACQ, hand over to
  DPLL, then get pushed to ~0 V and fall back). All three stages now share the
  same polarity, so DPLL/LOCK pull the phase toward centre instead of into a
  rail. With ACQ handover already working (v0.61), this is what lets DPLL hold
  and progress to LOCK.

---

## [v0.61-rtos]

### Fixed
- **ACQ now nulls the phase drift instead of chasing phase position.** With the
  polarity correct (`LPOL -1`) PWM stopped running away, but the phase still
  swept the whole detector and wrapped, so ACQ never met the "in-window + low
  slope" exit. The residual frequency offset (~-0.26 Hz) drove the phase at
  ~26 ns/s across a 318 ns detector — far too fast. ACQ's dominant term now acts
  on the phase DRIFT (dPhase/dt), driving the frequency offset to zero so the
  phase stops moving; a weak centring term parks it mid-range only once the
  drift is already small. Wrap-induced drift spikes (phase jumping >½ range in a
  step) are rejected so they don't corrupt the drift estimate or the
  slope-gated transitions.

---

## [v0.60-rtos]

### Fixed
- **ACQ ran PWM away when the board polarity was reversed.** ACQ walked PWM in a
  fixed direction toward `zero_offset`; on hardware where increasing PWM lowers
  the phase voltage (opposite sign), that drove PWM ever downward while the
  phase wrapped chaotically, so ACQ never settled (observed as a long ACQ hang
  with PWM sliding from ~41000 to ~17000). ACQ now **auto-detects the PWM→phase
  polarity** with a small probe step, then drives toward the target with the
  correct sign. A new `LPOL -1/0/1` command forces the sign (0 = auto).
- **ACQ now centres on the middle of the detector range, not `zero_offset`.**
  On a narrow low-band detector `zero_offset` can sit near the floor (e.g.
  0.097 V), so targeting it kept the phase against the rail (risking latch-up /
  wrap, per Dan's note about choosing mid-scale). ACQ now aims at the range
  middle, overridable with `LCV <volts>`.

### Added
- `LPOL` (PWM→phase polarity) and `LCV` (ACQ centring target) CLI commands,
  both persisted to EEPROM and shown by `LL`.

---

## [v0.59-rtos]

### Changed
- **Phase-slope gating on state transitions (algorithm 10).** On advice from
  Dan (time-nuts), both LTIC state transitions now check the phase SLOPE
  (dPhase/dt), not just the phase magnitude. Since frequency is the first
  derivative of phase, a small slope means the frequency is already close to
  10 MHz — so ACQ→DPLL now requires a wide slope window and DPLL→LOCK a ~5×
  tighter one, preventing a handover while the phase is merely sweeping through
  centre at speed (which would lock the wrong frequency). LOCK also drops back
  to DPLL if the slope grows. This is what makes the frequency land very close
  to nominal at each handover.

---

## [v0.58-rtos]

### Fixed
- **`LC` ramp far too fast for a narrow detector.** On hardware whose detector
  spans only a fraction of the ADC (e.g. ~0.33 V per unambiguous period), the
  old +2000 LSB ramp drove the phase across the whole detector every ~1-2 s, so
  every sample railed or wrapped and `LC` aborted with "mostly railed". The
  default ramp offset is now a gentle 60 LSB (≈4-5 ns/s on a typical OCXO), and
  `LC` adaptively steps the offset down further if the measured drift would
  cross the detector in under ~15 s. The frequency-measurement fix from v0.56
  is confirmed working (real df now reported, e.g. 1.4-2.0 Hz, not the old
  hard-coded 0.6).

---

## [v0.57-rtos]

### Fixed
- **ACQ now actively centres the phase (was frequency-only).** The ACQ stage
  previously corrected only the TIM2 frequency error; once the OCXO was already
  near 10 MHz nothing drove the phase, so it could sit stuck against a detector
  rail forever and never satisfy the ACQ→DPLL exit test (observed as an
  overnight hang with Vphase parked low). ACQ now walks PWM toward the detector
  centre when the reading is railed, and drives proportionally to the phase
  error once it is in-window.
- **Phase centre taken from calibration, not a hard-coded 1.65 V.** Real
  hardware can have a narrow detector band far from mid-ADC (e.g. 0..0.45 V), so
  the loop now centres on the calibrated `zero_offset` (with a coarse 0.22 V
  fallback) instead of assuming 1.65 V. Run `LC` so `zero_offset`/`ns_per_volt`
  reflect the real band.

---

## [v0.56-rtos]

### Fixed
- **`LC` frequency measurement.** The calibration read the 10 s frequency
  average once, immediately after a 10 s settle — on real hardware that window
  had not yet caught up to the forced ramp, so the ramp rate (and therefore
  `ns_per_volt`) came out wrong. `LC` now settles 30 s, then samples the 100 s
  average (steadier, with a 10 s fallback) twice ~5 s apart and averages them.
- **`LC` rail handling.** Samples where the TIC voltage sits at the ADC ceiling
  or floor (phase outside the detector window) are now skipped rather than
  flattening the least-squares fit, and `LC` aborts with a clear message if the
  ramp is mostly railed (telling you to centre Vphase near mid-rail first).
- **Build fix:** removed a duplicate `g_ltic_voltage` extern in
  GPSDO_algorithms.cpp that conflicted with the `gpsdo_state.h` declaration.

---

## [v0.55-rtos]

### Added
- **Algorithm 10 (LTIC three-stage PLL) — the loop is now implemented.**
  `LA 10` disciplines the OCXO from the hardware TIC phase (PA1) through a
  hybrid ACQ → DPLL → LOCK state machine. ACQ is frequency-led (TIM2) to pull
  the OCXO close to 10 MHz so the phase ramps slowly enough to catch; DPLL adds
  the LTIC phase term for fast centring; LOCK is phase-led with slow updates
  every `lock_interval_s` and a hysteresis band for dropping back to DPLL. The
  picDIV is armed automatically on entering ACQ. The loop works in nanoseconds
  when the TIC is calibrated (`LC`), and falls back to a nominal volt-based
  phase with a one-time warning when it is not. The state persists in
  `g_ltic.state`, so a warm reboot (`RB`) resumes mid-sequence rather than
  restarting from ACQ. The trend field shows `ACQ` / `DPLL` / `LOCK`.
- **Third PID set (ACQ).** `LticParams_t` gained an `acq` PID alongside `dpll`
  and `lock`, with its own CLI verbs `AQP` / `AQI` / `AQD` / `AQL` and EEPROM
  storage. `LL` now lists all three sets.

### Changed
- **EEPROM layout extended to 216 bytes (reserved to 224).** The ACQ PID block
  [200..215] was appended under the same `GPSD2` signature with the usual
  NaN/`0xFF` guards, so older saves still load with the ACQ gains defaulting.

---

## [v0.54-rtos]

### Added
- **`LC` — LTIC self-calibration.** Automatically measures the TIC's
  voltage→time slope without any external reference. `LC` forces a small PWM
  offset so the phase ramps linearly, derives the ramp rate from the TIM2
  frequency error (`phase_rate = df / BASE_FREQ × 1e9` ns/s), least-squares
  fits the TIC voltage against time to get `dV/dt`, and computes
  `ns_per_volt = phase_rate / (dV/dt)`. It also records the swept voltage span
  as `range_ns` and a mid-scale `zero_offset`, detecting one wrap to keep a
  single clean ramp segment. Runs in the control task like `CT`, with the same
  safety pattern (PWM saved and restored, range-guarded results, abort on
  no-GPS / too-few-points / singular or flat fit — params left unchanged on
  any failure). Results go to the live LTIC params; review with `LL`, then
  `ES` to save. New config constants `LTIC_CAL_PWM_OFFSET`, `LTIC_CAL_SECS`,
  `LTIC_CAL_MIN_POINTS`. This fills the calibration fields that the phase-A
  loop will need; the loop itself is still not implemented.

---

## [v0.53-rtos]

### Added
- **Warm/cold restart commands `RB` and `CR`.** `RB` does a warm reboot
  (`NVIC_SystemReset()`) keeping the EEPROM, so the still-warm OCXO recalls its
  disciplined state. `CR YES` does a cold restart: erases the EEPROM (back to
  factory defaults — PWM, model, calibration, LTIC params all reset) then
  reboots; the `YES` confirmation is required because it discards the learned
  OCXO model.
- **Algorithm 10 (LTIC) infrastructure — parameters, CLI and EEPROM.** Full
  parameter set, CLI editing and EEPROM persistence for the planned LTIC
  three-stage PLL (ACQ→DPLL→LOCK), so the configuration is ready before the
  loop itself is written ("phase A"). New `LticParams_t` holds TIC calibration
  (ns/V, zero offset, range), two PID sets (wide-band DPLL + narrow-band LOCK),
  state-transition thresholds, the LOCK interval, and the resumable state.
  Fifteen CLI commands set/show these (`LL`, `LNV/LZO/LRN`, `DPP/DPI/DPD/DPL`,
  `LKP/LKI/LKD/LKL`, `LAT/LDT/LIV`). `LA 10` is accepted by the parser but
  reports "not implemented yet" and refuses to select, so the OCXO is never
  left undisciplined. The loop itself is not implemented — that is phase A,
  pending the LTIC hardware.

### Changed
- **EEPROM layout extended to 200 bytes (reserved to 208).** The LTIC block
  [144..207] was added under the **same `GPSD2` signature**; every new field is
  NaN/`0xFF`-guarded, so EEPROM images saved by older firmware load cleanly with
  the LTIC parameters defaulting until set. No migration or re-init needed.

---

## [v0.52-rtos]

### Added
- **LTIC (Lars' TIC) phase-voltage preview.** The TIC voltage on PA1 was
  already sampled and sent over serial telemetry, but had no on-screen
  presence. Added (all gated by `GPSDO_LTIC`, so zero effect on builds without
  the TIC):
  - a **TFT row** showing `Vph:x.xxxV` (and `… NNNns` once calibrated);
  - an **LTIC entry in the boot-splash hardware checklist** (`[x] LTIC phase
    (PA1)` — shown when compiled in, like the TM1637/TFT, since the TIC is
    read-only and cannot be probed);
  - a **`LTIC_NS_PER_VOLT` calibration constant** in the config (0 =
    uncalibrated → volts only). When set to the measured ramp slope, the
    display and the planned phase-discipline algorithm convert volts to ns.
  This is a **preview/telemetry layer only** — the control loop does not yet
  discipline the OCXO from the TIC (planned as a separate phase, a new
  LTIC-based algorithm). OLED/LCD were intentionally left unchanged (their
  layouts are full); Vphase remains available there via serial logging, which
  is what characterising the TIC needs at this stage.

---

## [v0.52-rtos]

### Added
- **LTIC (Lars' TIC) phase-voltage preview layer.** When `GPSDO_LTIC` is
  compiled in, the latched TIC voltage (`g_ltic_voltage`, already sampled on
  PA1 and discharged each PPS) is now surfaced as a preview: a dedicated
  `Vph:` row on the TFT (below the sensor row, shown only with LTIC built in),
  and an `LTIC phase (PA1)` entry in the boot checklist. Serial telemetry
  already carried Vphase. A new `LTIC_NS_PER_VOLT` calibration constant lets a
  future build convert the voltage to a phase in nanoseconds: while it is 0
  (default, uncalibrated) the displays show volts only; once set, the TFT row
  also shows `<n>ns`. This is preview/telemetry only — the control loop does
  not yet discipline on LTIC; that is a planned separate algorithm. OLED/LCD
  layouts are unchanged (both are full); Vphase will be added there when LTIC
  becomes an operational loop input.

---

## [v0.51-rtos]

### Added
- **CLI commands are now case-insensitive.** The command dispatcher compared
  verbs with `strcmp()`, so `LA` worked but `la` did not. Command matching now
  uses a small case-insensitive helper (`cli_ieq`), so any letter case is
  accepted (`LA` / `la` / `La` are equivalent), including the lowercase verbs
  (`up1`, `dp10`, …) and the `KP`/`KI`/`KD`/`IL` family (whose parameter
  letter is also matched case-insensitively). Command arguments are unchanged;
  `TO A` already accepted either case.

### Changed
- **ZED-F9T (Gen9) support is no longer experimental.** The CFG-VALSET
  survey-in path and the NAV-SVIN monitor fallback were tested on real
  hardware by EEVblog user danieljw, so the "experimental / untested" markings
  have been removed from the code, config and READMEs. No code change to the
  F9T path itself — only its status.

---

## [v0.50-rtos]

### Added
- **ZED-F9T (Gen9) timing-receiver support — experimental, untested.** A third
  survey-in path was added alongside the proven LEA-6T / LEA-M8T ones.
  `ubx_start_survey_in()` now also sends a `CFG-VALSET` (0x06 0x8A) frame
  setting the Gen9 configuration keys `CFG-TMODE-MODE` (survey-in),
  `CFG-TMODE-SVIN_MIN_DUR` and `CFG-TMODE-SVIN_ACC_LIMIT` (the latter converted
  from mm to the F9T's 0.1 mm unit). The survey-in monitor gained a parallel
  `NAV-SVIN` (0x01 0x3B) parser and falls back to it when `TIM-SVIN` does not
  answer, since the F9 generation reports survey-in through NAV-SVIN. ⚠️
  Written from u-blox documentation/ubxtool with no F9T on hand — key IDs, the
  0.1 mm unit and the NAV-SVIN payload offsets are NOT verified on hardware.
  The legacy `CFG-NAV5` stationary frame may NAK on an F9T (harmless; the
  survey-in path is independent). The two tested receivers are unaffected:
  TIM-SVIN is still tried first, so LEA-6T / LEA-M8T / NEO-M8T behaviour is
  unchanged. Documented as experimental in the README and config.

### Changed
- **LCD 20×4 splash subtitle** changed from `GPS-Disciplined Osc.` to
  `GPS-Disciplined OCXO`, matching the TFT splash (both 20 chars, full width).

### Notes
- **NEO-M8T** confirmed (by datasheet analysis) fully compatible with the
  existing LEA-M8T path — same M8 silicon + FW3, same CFG-TMODE2 / TIM-SVIN —
  no code change required. Documented in the timing-receiver section.

---

## [v0.49-rtos]

### Fixed
- **Config macro ordering: `OUT_SERIAL` now respects `GPSDO_BLUETOOTH`.** The
  `OUT_SERIAL` routing macro was evaluated near the top of `gpsdo_config.h`,
  *before* `GPSDO_BLUETOOTH` (and several other feature switches) were defined
  further down. As a result `OUT_SERIAL` always resolved to USB `Serial` even
  when Bluetooth was enabled, and a build with `GPSDO_BLUETOOTH` commented out
  could fail to compile depending on what referenced it. All feature switches
  are now grouped together near the top of the file, and macros derived from
  them (`OUT_SERIAL`) are evaluated afterwards in a dedicated "Derived macros"
  section. No functional change to any enabled feature beyond Bluetooth output
  now actually going to Serial2. A scan of the other source files found no
  further define-after-use ordering issues.

### Changed
- **HT16K33 startup pattern unified with the TM1637.** At power-up the
  HT16K33 now shows `----` (segment-G dashes) instead of `oooo`, matching the
  TM1637's startup pattern — both LED clocks signal "alive, waiting for GPS"
  the same way. The `oooo` indicator is retained for the no-fix-during-
  operation case (where the TM1637 also shows `oooo`), so the two displays now
  behave identically in every state.
- **TFT splash credit line** changed from `jmnlabs + with Claude (Anthropic)`
  to `jmnlabs with Claude (Anthropic)` (dropped the `+`).

---

## [v0.48-rtos]

### Added
- **ILI9488 480×320 SPI TFT support (`GPSDO_TFT_ILI9488`).** ⚠️ Untested — no
  panel on hand yet. The existing 320×240 ILI9341/ST7789 operating screen and
  animated splash are shared and auto-scaled to 480×320 at compile time:
  width ×1.5 and height ×1.33 via independent `TFT_SX`/`TFT_SY` macros (the
  panel aspect differs from a pure 1.5×), and TFT_eSPI fonts mapped up one
  size via `TFT_F`. Geometry verified to fit the panel; not yet run on real
  hardware. Set `ILI9488_DRIVER` + `TFT_WIDTH 320`/`TFT_HEIGHT 480` (+
  `LOAD_FONT6`) in TFT_eSPI `User_Setup.h`.
- **SPI→T6963C bridge as a new display backend (`GPSDO_T6963C`).**
  ⚠️ Experimental / untested — backend is complete and compiles, but the link
  is not yet validated on clean hardware (long-wire bring-up showed ringing
  and spurious CS edges; same on the reference master → a signal-integrity
  issue, not firmware). Disabled by default; leave off until tested on
  short, point-to-point wiring.
  Drives a PowerTip PG240128 (240×128 mono) panel through the external
  `T6963C_SPI_bridge` over SPI1 using high-level drawing commands
  (`T6963C_Bridge.h`). Selectable in the config like the other displays;
  mutually exclusive with the TFT (shared SPI1 pins / display slot).
  - Reuses the TFT's SPI1 pins: `SCK PA5`, `MOSI PA7`, `CS PB13`,
    `READY PB12`; frees `PB15` (was TFT_RST).
  - Condensed 240×128 layout mirroring the TFT screen: header (title + LMT
    time), large frequency (LOGISOSO fonts), status row, value rows
    (PWM/Vctl, INA219, sensors) and a survey-in progress bar.
  - Monochrome panel → the lock/holdover colour cue becomes an inverted
    (filled) box around the status word (`LOCK` / `HOLD` / `H-LOST` /
    `NOFIX`).
  - One batched SPI transaction per refresh (single READY wait), with the
    bridge library's auto-split as a safety net; per-field change-cache to
    skip redundant redraws.
  - Static boot splash (logo + subtitle + hardware checklist); no wave
    animation, since batched SPI rendering would make it costly on a small
    mono panel.

---

## [v0.47-rtos]

### Added
- **`SV` CLI command** — enable/disable survey-in (Time Mode) on a timing
  receiver at runtime, stored in EEPROM (byte 143). `SV` shows state, `SV 0`
  disables (stay in nav mode — handy for bench testing), `SV 1` enables;
  `ES` saves, applied at next boot. Defaults to enabled on fresh EEPROM.

### Fixed
- **Survey-in polling no longer stalls the displays.** `ubx_poll_svin()`
  waited up to 1000 ms with a busy `delay()`, starving the higher-priority
  GPS task's siblings — the display task visibly lagged (worst on the
  slower-responding LEA-6T). The poll now uses a ~500 ms window that yields
  with `vTaskDelay()` between reads, so the display task runs normally while
  still reliably catching the module's TIM-SVIN reply (100-200 ms latency).
  NMEA bytes seen while scanning are forwarded to TinyGPS++ so the fix is
  not disrupted. Once a survey has replied, occasional missed polls no
  longer abort the monitor (the survey is in progress); gaps in the
  `svin dur=` sequence are gone.
- **Survey-in now exits reliably when its criteria are met.** Completion is
  declared when EITHER the receiver flags the mean position valid, OR the
  user criteria are met (accuracy ≤ limit AND duration ≥ minimum) — some
  receivers (notably the LEA-6T) reached ~0.45 m well past the minimum but
  left the survey "active", so the old `valid && !active` test never fired.
  The safety backstop is now `3 × SVIN_MIN` (min 600 s) so a slow-converging
  survey on a weak antenna gets a fair chance.
- TIM-SVIN early-survey accuracy of `0xFFFFFFFF` ("no estimate") is clamped
  to 65535 mm instead of overflowing.

### Changed
- **TFT precision**: INA219 now shows bus voltage to 3 decimals and current
  to 2 decimals; the PWM control voltage (Vctl) shows 3 decimals.

### Documentation
- README (EN/PL) notes that survey-in needs a good outdoor antenna with a
  full sky view, and records the field observation that the LEA-6T is more
  sensitive than the LEA-M8T in marginal conditions. Both modules were
  verified completing survey-in and entering Time Mode on a professional
  outdoor (survey-grade) antenna. Corrected a couple of stale source
  comments (EEPROM size 144 B, TIM-SVIN vs NAV-SVIN).

---

## [v0.46-rtos]

### Removed
- **Compile-time OCXO selection (CTI / Vectron) dropped entirely.** The `CT`
  command measures the plant gain and derives all coefficients for whatever
  oscillator is fitted, so per-OCXO defines, PID tables and the
  `DEFAULT_PWM` switch are no longer needed. The loop starts from a
  universal mid-range PWM (32767 ≈ 1.65 V) before the first `CT`.

### Added
- **Multi-variant survey-in start.** The LEA-6T and LEA-M8T accept
  different Time Mode commands (both verified in u-center), so the firmware
  tries each in turn and stops at the first ACK: `CFG-TMODE2` 0x06 0x3D
  (LEA-M8T), then the classic `CFG-TMODE` 0x06 0x1D (LEA-6T, u-blox 6). This
  auto-adapts to either module. If neither is ACKed the module is assumed to
  be already timing and is monitored anyway.

### Fixed
- **TIM-SVIN accuracy was nonsense (showed ~467 km).** The `meanV` field is
  a position *variance* in mm², not a distance — the firmware now takes its
  square root to report a 1-sigma accuracy in mm (verified against u-center:
  18113534 mm² → ~4.3 m). Survey-in duration/accuracy now read sensibly.
- **Boot hang when survey-in actually started (LEA-M8T).** The survey-in
  progress loop ran inside `gpsdo_gps_init()` — before the scheduler — and
  used `vTaskDelay()`, which hangs the system when called before
  `vTaskStartScheduler()`. It never showed on the LEA-6T because that unit
  NAKed the start and skipped the loop; the M8T ACKs it, entered the loop,
  and froze (blue LED stuck). Survey-in now only *starts* in init; progress
  is polled non-blocking from `vGpsTask` after the scheduler runs.
- **Intermittent boot hang / black displays** — `STACK_DISPLAY` raised from
  768 to 1024 words. Font scaling and the OLED clear loop had made 768
  marginal; with no stack-overflow hook this showed as a silent, sometimes-
  boots hang.
- **LEA-M8T timing module now works.** It was stuck in a 3D nav fix
  (HDOP ≈ 1) because the firmware sent it `CFG-TMODE3`, which its firmware
  (TIM 1.10, PROTVER 22) does not support. u-center confirmed the LEA-M8T
  uses the **same** `CFG-TMODE2` / `TIM-SVIN` messages as the LEA-6T. The
  timing path is unified to a single TMODE2 implementation; the separate
  `GPSDO_GPS_LEA6T` / `GPSDO_GPS_LEA8T` options are replaced by one
  `GPSDO_GPS_TIMING`, and the TMODE3 / NAV-SVIN branch is removed.
- **OLED**: the lower half of the big `GPSDO` splash (drawn with a two-row
  font) lingered behind the LMT clock — the panel is now cleared, every row
  blanked, the 2x2 font reset and the row cache invalidated when the splash
  ends. `GPSDO` and the version line are centred; footer uses
  `jmnlabs+Claude`.
- **LCD 20x4**: title/version line shifted right (two leading spaces) so the
  `-rtos` suffix is no longer truncated.
- EEPROM layout header comment corrected (143 bytes, was mislabelled 134).

### Changed
- **TFT**: the white frequency value uses a fixed-width font (font 1,
  size 3) so its digits keep a constant column position; subtitle enlarged
  and changed to `GPS-Disciplined OCXO`; logo, subtitle and the
  converging-wave animation raised; hardware checklist reveals more slowly
  with a lead-in pause so the first items are not missed; footer credit
  uses `+`. Sensor values (BMP/AHT temperature, pressure, humidity) now show
  two decimal places.

---

## [v0.45-rtos]

### Changed
- **TFT splash reworked again** to a phase-lock metaphor: the credits are
  drawn first and persist; two 2px sine waves (blue above, amber below)
  start with a visible phase offset and small vertical gap, then slowly
  converge until they coincide and merge into a single 4px green wave,
  held ~1.8 s. The hardware checklist follows.
- Serial human-readable report now shows `HDOP:TIME` in Time Mode (the
  tab-delimited machine format keeps the numeric value for plotting).

### Removed
- Redundant `SERIAL_*_BUFFER_SIZE` defines in `gpsdo_config.h` (they never
  reached the core anyway). The buffer sizes live solely in `build_opt.h`
  (`RX=256, TX=512`).

---

## [v0.44-rtos]

### Added
- **`build_opt.h`** enlarging the serial RX/TX buffers to 256 bytes
  (`-DSERIAL_RX_BUFFER_SIZE=256 -DSERIAL_TX_BUFFER_SIZE=256`). STM32duino
  applies these to the whole build including the core, which a sketch-level
  `#define` cannot reach. This prevents NMEA sentences being dropped or
  merged at 38400 baud when the GPS task is briefly preempted (the cause of
  the garbled NMEA seen on the LEA-6T).

### Changed
- **TFT boot splash reworked**: two sine waves of different colours (blue
  from the left, amber from the right) converge to the centre and merge
  into a single green 10 MHz wave — a synchronism metaphor — with the
  GPSDO logo and hardware checklist below. Timings stretched for
  readability.

### Notes
- Only GGA + RMC NMEA sentences are kept (GLL/GSA/GSV/VTG disabled), which
  together with the larger buffer keeps the bus well within budget.

---

## [v0.43-rtos]

### Added
- **Time Mode detection / `HDOP:TIME`.** A timing receiver in time-only
  mode keeps a frozen valid position but reports HDOP ≈ 99.99. Instead of
  showing that meaningless number, the displays now show `HDOP:TIME` when a
  valid position coincides with a non-meaningful HDOP (≥ 50.00). New
  `gGps.time_mode` flag.

### Changed
- **Survey-in NAK is handled gracefully.** Some timing modules (e.g.
  surplus units with a stored Time-Mode config) NAK `CFG-TMODE2/3`. The
  firmware no longer treats this as an error — it logs that the module may
  already be timing and continues; runtime Time Mode detection then reports
  the real state.
- Boot splash durations lengthened (TFT ~7 s, OLED/LCD ~4.5 s) so the
  welcome screen can actually be read.

### Fixed
- OLED splash footer no longer clips the last character (`jmnlabs/Claude`,
  spaces around the slash removed to fit the 16-column width).

---

## [v0.42-rtos]

### Fixed
- **Build error in the survey-in code** (`get_ubx_ack` called with
  class/id/timeout instead of the message-buffer pointer it expects). Both
  `ubx_start_survey_in` branches now pass the frame buffer, matching the
  function signature. LEA timing builds compile again.

### Notes
- The u-blox M8 timing module (**LEA-M8T**) is the same generation as the
  8T and uses CFG-TMODE3 / NAV-SVIN — enable `GPSDO_GPS_LEA8T` for it.

---

## [v0.41-rtos]

### Added
- **Animated boot splash on TFT**: a sweeping 10 MHz sine, the GPSDO logo,
  and a hardware checklist reconstructed from the real detection flags
  (modules show `[x]` / `[ ]`), with a discreet `jmnlabs · with Claude
  (Anthropic)` footer. Plays once, then the operating screen is drawn.
- **Boot splash on OLED** (character mode, U8x8): double-size `GPSDO`,
  version, accent line and footer.
- **Boot splash on LCD 20x4**: four-line welcome with title, subtitle and
  footer.

### Fixed
- **TFT did not update PWM / Vctl during calibration.** The display
  returned early after drawing the countdown, freezing the info grid. It
  now falls through so the PWM/Vctl cell keeps updating live during
  `C` / `CT` — matching the OLED behaviour.

---

## [v0.40-rtos]

### Added
- **LEA-6T / LEA-8T timing receiver support** (`GPSDO_GPS_LEA6T` /
  `GPSDO_GPS_LEA8T`). On these modules the firmware runs a survey-in at
  every power-up (CFG-TMODE2 on the 6T, CFG-TMODE3 on the 8T), then the
  receiver switches to a fixed-position time-only solution with a much
  cleaner 1PPS. Survey-in ends when either the minimum duration
  (`GPSDO_SVIN_MIN_SECS`, default 120 s) or the accuracy limit
  (`GPSDO_SVIN_ACC_LIMIT`, default 2000 mm) is met.
- Survey-in progress is shown on every display (`SVIN nnns nnm` on
  OLED/LCD/TFT, dashes on the LED clocks), via the new `g_svin_*` state.
- Position keeps streaming in NMEA throughout Time Mode, so location
  display and automatic timezone (`TO A`) continue to work — using the
  averaged, frozen survey-in position.
- `CHANGELOG.md` and `CHANGELOG_PL.md` are now included in the project archive.

### Notes
- NEO-6M / NEO-8M behaviour is unchanged (neither LEA option defined).

---

## [v0.39-rtos]

### Added
- OCXO warmup is now shown on every display with a live countdown
  (`WARMUP nnn s` on OLED/LCD/TFT, dashes on TM1637/HT16K33), driven by the
  new `g_warmup_active` / `g_warmup_remaining` state.

---

## [v0.38-rtos]

### Fixed
- **Steady-state PWM dither on the phase-locked algorithms (4, 5, 7, 8).**
  The dead-zone now tests the accumulated phase as well as the frequency
  error: when `|e| < 1 mHz` and `|phase| < 5 Hz·s` (≈500 ns) the loop holds
  the PWM and reports `hit`, so a locked oscillator stops being nudged by
  GPS noise every period. Small phase noise is held; real drift is still
  corrected.
- All phase algorithms now actually emit the `hit` trend on lock; FLL
  algorithms (3, 6) gained an equivalent frequency-only lock hold.
- PWM and Vctl readings on the displays now update live **during** `C` /
  `CT` calibration (a new `wait_secs_pwm` publishes PWM and samples the
  Vctl ADC each second while the main loop is busy).

---

## [v0.37-rtos]

### Changed
- `LP 8` and `LP 9` now show where those algorithms actually read their
  gains: algo 8 (hybrid) uses `g_pid[6]` (FLL branch) + `g_pid[7]` (PLL
  branch); algo 9 (NN) uses fixed network weights, so only `NS` / `IL`
  apply. Prevents the empty `g_pid[8]/[9]` from looking "untuned" after
  `CT`.

---

## [v0.36-rtos]

### Added
- Calibration progress shown on all displays: `CAL nnn s` countdown in the
  frequency field (OLED/LCD/TFT) and `CAL` on the LED clocks (TM1637 /
  HT16K33), via `g_calib_active` / `g_calib_remaining`.

---

## [v0.35-rtos]

### Added
- **`CT` (Calibrate & Tune) command.** Measures the plant gain `K` from a
  three-point PWM sweep (1.5 / 2.0 / 2.5 V) with a least-squares fit, finds
  the PWM for exactly 10 MHz, and derives PID coefficients for all
  algorithms from `K` (PLL: `Kp = 0.40/K`; FLL: `Kp = 0.35/K`,
  `Ki = Kp/300`, `Kd = Kp·73`; NN: `max_step = 0.05/K`). Sanity-checked,
  non-destructive; `ES` saves the result.

---

## [v0.34-rtos]

### Changed
- **Two-timescale PLL tuning for "fast capture, gentle phase-hold".** The
  dominant term acts on the frequency error (`Kp ≈ 0.4/K`) for quick,
  overshoot-free capture; small phase terms remove slow drift. A shared
  output stage adds a slew-rate limit (≈12 LSB/step for the PLLs, 40 for
  the hybrid) and a near-lock dead-zone, so a large overnight phase drift
  is spread over several periods instead of one big PWM jump.

---

## [v0.33-rtos]

### Fixed
- **Algorithm 9 (NN) ran away upward.** The previous "trained" weights had a
  large output bias (≈ −0.96 at zero error → constant PWM ramp). Replaced
  with an analytically constructed, bias-free, odd-symmetric network: zero
  input gives exactly zero output.
- **Algorithms 4 / 5 / 7 and the PLL branch of 8 drifted.** They used a
  rolling-window average as a stand-in for phase, which lagged the 10 s
  update by 500–1000 s and wound the integrator up. Replaced with true
  phase accumulation (`phase += (avg10 − 10 MHz)·10 s`, the exact cycle
  count), feeding back with a 10 s lag.
- The `GPS fix acquired` message now distinguishes the first fix after boot
  from a genuine recovery after fix loss.

### Added
- **Automatic timezone (`TO A`).** Local time follows the GPS position: a
  compact European civil-zone rule set plus the EU DST rule, or a solar
  `round(lon/15)` zone elsewhere. `TO <n>` keeps the manual mode. The mode
  is saved to EEPROM (byte 142, now 143 bytes total) and restored at boot.

---

## [v0.32-rtos]

### Fixed
- **Hardware detection report.** Added a robust dual-verification I2C probe
  (address ACK + 1-byte read-back). OLED and HT16K33 were previously
  reported `OK` unconditionally / on an unreliable ACK; they now report
  real presence. TM1637 and TFT are marked `enabled (write-only — not
  verifiable)`.
- **TFT frequency colour.** The green "locked" colour is now derived from
  the actual deviation from 10 MHz (≤1 mHz on the 10000 s window or ≤10 mHz
  on 1000 s), independent of the algorithm — so a locked algo 8 turns green
  too, rather than only on the rarely-emitted `hit` trend.

---

## [v0.31-rtos]

### Added
- **HT16K33 4-digit clock support** (I2C 0x70): a self-contained driver
  (HH:MM with blinking colon, `oooo` when searching), shareable with the
  LCD on the same bus — no extra pins. TM1637 retained.
- Unified startup hardware report: every optional device reports `OK` or
  `not found` in a consistent `HW:` format.
- New hardware architecture diagram in both READMEs (TFT + HT16K33).

---

## [v0.30-rtos]

### Added
- **TFT 240×320 support (ILI9341 / ST7789)** via TFT_eSPI on hardware SPI1
  (SCK PA5, MOSI PA7, RES PB15, DC PB12, CS PB13). Landscape layout: header
  bar, large colour-coded frequency, two-column info grid, sensor row, and
  a colour-coded status bar. Selective per-cell redraw keeps SPI traffic
  low. DisplayTask stack raised to 768 words when the TFT is enabled.
  Both controllers tested on hardware.

---

## [v0.29-rtos]

### Fixed
- **picDIV synchronisation.** Arming is now deferred until a GPS fix is
  present (a stopped divider with no 1PPS on Sync would otherwise hang
  dead); a dedicated flag replaces the millis-timestamp guard (wrap-safe);
  auto-arm after calibration was removed (the loop hasn't converged yet).
  Added clear serial feedback. README documents FLL phase random-walk vs
  PLL phase-lock for long-term 1PPS alignment.

---

## [v0.28-rtos]

### Fixed
- **PWM range with 3.3 V DAC.** The STM32 PWM reaches only 0–3.3 V of the
  0–4 V EFC input (82.5 %), so the accessible tuning is −10…+14.75 Hz (CTI)
  and −20…+13 Hz (Vectron). Default PWM corrected per-OCXO: 32767 (CTI,
  1.65 V midpoint) and 39718 (Vectron, 2.0 V nominal).

---

## [v0.27-rtos]

### Fixed
- **Vectron C4550A1-0213 parameters.** Corrected to its real operating
  point: 5 V supply, 0–4 V EFC, Kv = 10 Hz/V (0.504 mHz/LSB), scale factor
  1.333 vs CTI (gains × 0.75), shared default PWM.

### Changed
- `README_EN.md` renamed to `README.md` (GitHub default); `README_PL.md`
  unchanged.

---

## [v0.26-rtos]

### Added
- **OCXO selection** in `gpsdo_config.h` (`GPSDO_OCXO_CTI_OSC5A2B02` /
  `GPSDO_OCXO_VECTRON_C4550`), with per-OCXO compile-time PID defaults and
  default PWM. Falls back to CTI values if none is selected.
- `SP`, `F`, `C`, `T` documented in the help text and READMEs.

---

## [v0.25-rtos]

### Added
- `g_pressure_offset` (`PO`) and `g_altitude_offset` (`AO`) now saved to and
  restored from EEPROM (bytes 134–141, 142 bytes total).
- `V` command expanded with full author/credit information and GitHub links.

---

## [v0.24-rtos]

### Fixed
- **Bluetooth output.** All runtime messages route through an `OUT_SERIAL`
  macro (Serial2 when `GPSDO_BLUETOOTH` is defined, else USB Serial).

### Added
- Report pause/resume (`RP` / `RR`) to quiet the data stream during
  configuration.
- Algorithm PID parameters saved to EEPROM (signature `GPSD2`).
- Professional file-header documentation across all source files; README
  rewritten from scratch (project description, hardware principle, software
  architecture) in Polish and English; GitHub URL added to every file and
  to the serial banner.

---

## [v0.23-rtos]

### Added
- **Runtime PID tuning over CLI** — `LP`, `KP`, `KI`, `KD`, `IL` for
  algorithms 3–7, `BC` / `BS` for the algo 8 blend, `NS` for the algo 9 NN
  step. Coefficients moved to a global `g_pid[10]` array.

---

## [v0.22-rtos]

### Added
- Yellow LED 4-state machine (off / on / slow pulse = manual holdover /
  fast pulse = auto-holdover) and automatic holdover on GPS fix loss with
  `H` / `A` indicators on OLED and LCD.

---

## [v0.21-rtos]

### Added
- OLED row-0 clock (local time + day of week) after the version splash;
  LCD line-2 date/day rotating view. Day-of-week (Zeller) and local-time
  offset helpers.

---

## [v0.20-rtos]

### Changed
- Unified 4-character trend strings; corrected OLED/LCD frequency
  formatting; build-time guard against LCD + TM1637 together; fixed the
  André Balsa source URL.

---

## [v0.19-rtos]

- First tracked FreeRTOS port baseline: STM32F411CE BlackPill, frequency
  measurement via TIM2 ETR + TIM3 1PPS capture, ring-buffer averaging,
  PWM-DAC discipline loop, GPS/NMEA parsing, OLED / LCD / TM1637 displays,
  optional AHT/BMP/INA sensors, and the initial control algorithms.
