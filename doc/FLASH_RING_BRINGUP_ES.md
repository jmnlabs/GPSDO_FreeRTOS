# Buffer circular en Flash — procedimiento de puesta en marcha

[English](FLASH_RING_BRINGUP_EN.md) | [Polski](FLASH_RING_BRINGUP_PL.md) | **Español**

📄 PDF: [English](FLASH_RING_BRINGUP_EN.pdf) · [Polski](FLASH_RING_BRINGUP_PL.pdf) · [Español](FLASH_RING_BRINGUP_ES.pdf)

📖 [Inicio del proyecto](../README.md) · [Manual](README_ES.md)

El buffer circular con nivelación de desgaste guarda los datos «vivos»
(deriva/amortiguación aprendida, calibración LC, último PWM) y el bloque de
ajustes en el **sector 7** del Flash (0x08060000, 128 KB) — el último sector,
elegido para que el firmware conserve el máximo espacio contiguo por debajo. Los
registros llevan tipo, así que los ajustes y los datos live comparten un mismo
anillo sin colisionar. Desde la v0.96 el anillo está siempre activo: no hay
interruptor, `FR` solo lo dice y `EW` informa del desgaste.

La lógica del núcleo está probada en PC (`tools/flashring/run.sh`: el propio
núcleo del anillo del firmware sobre un sector en RAM, con vueltas y escrituras
fallidas). La primera vez, ponlo en marcha con cuidado y con una copia de
seguridad.

## 0. Primero la copia de seguridad (recomendado)

Con el J-Link (o ST-Link), vuelca todo el Flash para poder restaurar si hace
falta:

```
JLinkExe -device STM32F411CE -if SWD -speed 4000
> savebin backup_full.bin 0x08000000 0x80000
> exit
```

Para restaurar después: `loadbin backup_full.bin 0x08000000`.

## 1. Confirma que el firmware cabe por debajo del sector 7

Revisa la línea de tamaño: `Sketch uses NNNNNN bytes ...`

`NNNNNN` debe quedar **por debajo de 393216** (0x08060000 − 0x08000000): ahí
empiezan el sector 7 y el anillo. El build 73 de la v1.10 mide 346 224 B
(338 KB), con ~46 KB de margen frente a los 384 KB disponibles. La cifra del
banner es unos cientos de bytes mayor (el manual, 1.8): toma la mayor. Si un
build futuro se acerca a 384 KB, reduce el firmware **antes** de programar.

Ignora el porcentaje que imprime el IDE: lo calcula sobre los 512 KB completos,
así que una compilación de 338 KB aparece como «66%» — pero el sector 7 está
ocupado por el anillo, y frente a los 384 KB que el firmware puede usar, la
cifra verdadera es ~88%.

## 2. Comprueba el anillo con `EW`

`FR` responde `flash_ring: always on (settings + live data in sector 7)`. Luego
`EW`. En un sector virgen espera:

```
Flash ring: erase cycles=1  slots used=0/255  (sector 7, 0x08060000)
```

`erase cycles=1` es normal: el primer `begin` no encuentra una cabecera válida,
borra una vez y coloca una nueva. `slots used=0` porque aún no se ha guardado
nada.

## 3. Fuerza un guardado, confirma la persistencia

Ejecuta una calibración `LC` exitosa (guarda de inmediato) o un `ES`, o deja que
los datos live se guarden solos (la deriva cambió más de 8 LSB, como mucho una
vez cada 20 min). Entonces `EW` muestra un slot más. Apaga y enciende la unidad.
Al arrancar deberías ver:

```
Flash ring: sector 7 ready
Settings: recalled from flash ring
Live store: LRN + LC applied from flash ring
```

La segunda línea aparece cuando un `ES` ha guardado los ajustes, la tercera
cuando `LC` ha guardado su calibración. Ejecuta `EW` otra vez — el mismo número
de slots, y los valores guardados han vuelto. Esto prueba que la escritura
sobrevivió a un reinicio — de eso se trata.

## 4. Seguridad ante basura/borrado (opcional, a fondo)

Borra con el J-Link solo el sector 7 y reinicia:

```
> erase 0x08060000 0x0807FFFF
```

Al arrancar, el firmware debe detectar el sector en blanco
(`Flash ring: sector 7 blank/formatted (defaults)`), colocar un anillo nuevo y
arrancar con los valores por defecto — sin colgarse, sin basura. `EW` vuelve a
contar `erase cycles=1`: el contador estaba en el sector que borraste. Verifica
la ruta de robustez.

## 5. Volver a los valores por defecto

El anillo no se puede desactivar: los ajustes también viven en él. `CR YES`
borra los ajustes y los datos aprendidos y arranca con los valores por defecto
de compilación (el borrado propio del firmware, que conserva el contador de
borrados); borrar el sector 7 como en el paso 4 hace lo mismo desde fuera.

## 6. Reprogramar el firmware más tarde (importante)

- **Bootloader / DFU / Arduino IDE** solo escribe los sectores del firmware
  (0–6); el anillo del sector 7 sobrevive, y con él los ajustes, la calibración
  y los datos aprendidos.
- **Borrado total del chip con J-Link/ST-Link** borra todo. Para conservar la
  calibración y el aprendizaje, borra solo los sectores 0–6:

```
> erase 0x08000000 0x0805FFFF
> loadbin firmware.bin 0x08000000
```

- Si el anillo se borra, el firmware reaprende/recalibra desde los valores por
  defecto — nada se rompe, solo se pierde el ajuste acumulado.

## Reversión

Si algo va mal, `CR YES` (o el paso 4) arranca con los valores por defecto sin
reprogramar. Restaura `backup_full.bin` si el contenido del Flash se vio
afectado.
