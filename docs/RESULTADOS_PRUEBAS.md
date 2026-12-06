# Resultados de las pruebas

Pruebas del [plan de pruebas](PROPUESTA.md#10-plan-de-pruebas-y-métricas) sobre el montaje físico
(ESP32-C3 Super Mini, DHT11). Los registros de la consola serie, con la hora de la PC, están en
`mediciones/datos/sesion_*.csv` (marcas `M,<prueba>_inicio` / `M,<prueba>_fin`).

Se retiraron del plan la medición de corriente (antes RNF-07) y la prueba en la red del laboratorio (P-09):
el nodo se conecta siempre a la zona Wi-Fi del celular de un integrante.

| Prueba | Fecha | Resultado |
| --- | --- | --- |
| P-00 | 2026-12-02 | Cumple (reportado por el equipo) |
| Calibración del potenciómetro | 2026-12-05 | Ajustada |
| P-02 | 2026-12-05 | Cumple |
| Incidente: reinicio por el DHT | 2026-12-05 | Corregido en el firmware |
| P-03 | 2026-12-05 | Cumple (ver observación sobre el criterio) |
| P-04 | 2026-12-05 | Cumple |
| P-01 | 2026-12-05 | Cumple |
| P-05 | 2026-12-05 | Cumple |
| P-06 | 2026-12-05 | Cumple con el firmware corregido (pérdidas en la 1.ª ronda, corregidas y verificadas); jitter > 5 ms en 2 de 887 activaciones (limitación) |
| P-07 | 2026-12-05 | Cumple |
| P-08 | 2026-12-05 | Cumple |

## P-00: enlace Wi-Fi de la Super Mini

Programa independiente `firmware/prueba_wifi/` para descartar el problema de antena conocido de la Super Mini:
mide el RSSI cada 2 s, registra cada corte y el tiempo de reconexión, y permite comparar la potencia de
transmisión normal (19,5 dBm) con la reducida (8,5 dBm).

- **Resultado reportado por el equipo:** la placa reconectó en menos de 15 s tras volver el punto de acceso.
- **Registro guardado** (`mediciones/datos/p00_tx_normal.txt`, potencia normal): RSSI de −79 a −36 dBm (promedio
  −59 dBm, 96 lecturas) y un corte de 47,4 s sin conexión. Ese corte se registró sin la marca `ap`, así que el
  tiempo incluye los segundos con el punto de acceso apagado y no mide la reconexión por sí sola. No se guardó el
  registro con la potencia reducida.
- La reconexión con el firmware final y la potencia reducida se midió después en P-06 y P-07: 3,1–6,4 s en 13
  cortes con marcas.
- **Resultado: cumple.**

## Calibración del potenciómetro

Barrido completo con muestreo de `estado` cada 1 s (`sesion_20261205_1945.csv`):

| Posición | Lectura | Con la calibración anterior (0–2500 mV) |
| --- | --- | --- |
| Mínimo | 95–142 mV | 3–4 % (nunca 0 %) |
| Máximo | 2938 mV (saturación del ADC) | 100 % desde 2500 mV: el último ~25 % del giro no tenía efecto |

Se ajustó `config.h`: `POT_MV_MIN = 130`, `POT_MV_MAX = 2900`. El mínimo da 0 % y el máximo llega a 100 % cerca del final del giro.

## P-02: riego automático y alarma de suelo crítico

Umbral 35 %, histéresis 5 %. Muestreo de `estado` cada 1 s (`sesion_20261205_1953.csv`, marcas `P02_inicio`,
`P02_continuacion`).

| Hora | Suelo | Bomba (orden / real) | Verificación |
| --- | --- | --- | --- |
| 19:55:50 | 37 % → 34 % | 0/0 → 1/1 | Enciende al bajar del umbral |
| 19:57:08–19:58:14 | 24 % → 10 % | 1/1 | Sigue regando; alarma *Suelo crítico* activa en el dashboard |
| 19:58:16 | 37 % | 1/1 | Sigue encendida entre 35 y 40 % (histéresis) |
| 19:58:17 | 47 % | 0/0 | Apaga sobre 40 % |
| 19:58:21 | 35 % | 0/0 | 35 % exacto no enciende |
| 19:58:22 | 34 % | 1/1 | Enciende bajo 35 % |
| 19:58:25 | 39 % | 1/1 | Histéresis |
| 19:58:26 | 41 % | 0/0 | Apaga sobre 40 % |
| 19:58:28 | 37 % | 0/0 | No vuelve a encender entre 35 y 40 % |

- La LDR coincidió con la orden en todas las muestras (sin fallas falsas).
- La alarma **Suelo crítico** apareció en el dashboard al bajar de 20 % y se limpió al superar 30 % (estado *Cleared Unacknowledged* en la tabla).
- **Resultado: cumple** (RF-03, RF-08).

## Incidente: reinicio del chip durante la lectura del DHT11

A las 19:58:52, al terminar P-02, el chip se reinició (`sesion_20261205_1953.csv`):

```
Guru Meditation Error: Core  0 panic'ed (Interrupt wdt timeout on CPU0).
  DHT::expectPulse ← DHT::read ← DHT::readTemperature ← tareaSensores (tarea_sensores.cpp:40)
```

**Causa.** La librería *DHT sensor library* 1.4.7 (Adafruit) lee la trama con las interrupciones
desactivadas y espera cada pulso hasta 160 000 iteraciones de `digitalRead()`. En la ESP32-C3 eso supera
con creces el "1 ms" previsto: si el sensor deja de responder a mitad de la trama (falso contacto, ruido),
las esperas acumulan más de 300 ms con las interrupciones desactivadas y el *watchdog* de interrupciones
reinicia el chip. Tras el reinicio, la consola USB dejó de recibir datos hasta un RST físico.

**Corrección.** `tarea_sensores.cpp` lee el DHT con una función propia: la señal de inicio usa
`vTaskDelay` (cede el procesador), cada nivel se mide con `micros()` y se limita a 150 µs, y la lectura se
aborta ante el primer error. Las interrupciones quedan desactivadas a lo sumo ~5 ms. Una lectura fallida
se descarta (se conserva el último valor válido) y se cuenta en `fallosDht` (comando `estado`).
El firmware ya no usa la librería de Adafruit.

**Verificación tras la corrección** (`log 1`, 30 activaciones):

| Medición | Valor |
| --- | --- |
| Periodo de la tarea A | 999,5–1000,5 ms |
| Duración de A con lectura del DHT | 24,0–24,7 ms (20 ms son la señal de inicio, con A bloqueada) |
| Duración de A sin DHT | ≤ 0,84 ms |
| Lecturas válidas | 100 % en 5,5 min (`fallosDht = 0`), sin reinicios |

**Prueba de esfuerzo** (`estado` cada 2 s, marcas `estres_dht3_inicio` / `estres_dht3_fin`): se desconectó el cable
de datos del DHT11 unos 18 s y luego se movió para provocar falsos contactos.

| Fase | Resultado |
| --- | --- |
| Cable desconectado | 9 lecturas seguidas descartadas (`dht=error`, `fallosDht` 1 → 9); se conservó el último valor válido (23,5 °C, 87 %) |
| Cable reconectado y movido | `dht=ok` de inmediato; sin lecturas fallidas adicionales |
| Reinicios del chip | Ninguno |

No se pudo confirmar que el movimiento cortara una trama a la mitad; aun así, por construcción, la lectura nueva
no puede mantener las interrupciones desactivadas más de ~5 ms.

## P-03: falla del actuador

Bomba encendida en modo manual (`bomba 1`); se desconectó el LED unos 27 s y se reconectó. Muestreo de
`estado` 4 veces por segundo (`sesion_20261205_2011.csv`, marcas `P03_inicio` / `P03_fin`).

| Hora | Evento | Orden / real / falla | LDR |
| --- | --- | --- | --- |
| 20:20:44 | Bomba encendida | 1 / 1 / 0 | 1822 mV |
| 20:21:12.8 | LED desconectado: la LDR lo detecta en la misma muestra | 1 / 0 / 0 | 30 mV |
| 20:21:15.6 | Falla declarada | 1 / 0 / 1 | 13 mV |
| 20:21:39.8 | LED reconectado: la falla se limpia en la misma muestra | 1 / 1 / 0 | 1778 mV |

- Tiempo de detección medido: 2,83 s ± 0,25 s (resolución del muestreo). Por construcción el firmware declara
  la falla cuando la diferencia supera 3,0 s, evaluada cada 100 ms: entre 3,0 y 3,1 s.
- Limpieza: inmediata al reconectar.
- Dashboard: *Falla de la bomba* pasó a `true` y volvió a `false`; la alarma **Falla de actuador** apareció.
  La tabla de alarmas del dashboard muestra todos los estados (`alarmSearchStatus: ANY`), por lo que una alarma
  limpiada sigue en la tabla con estado *Cleared*. Al terminar, *Falla de actuador* y *Suelo crítico* figuraban
  como **Cleared Unacknowledged** (limpiadas por el sistema, sin reconocer).
- **Observación:** el criterio de la propuesta ("falla en ≤ 3 s") no coincide con RF-04 ("difiere por más de
  3 s"). El comportamiento cumple RF-04; conviene redactar el criterio como "falla declarada en 3–3,1 s".
- **Resultado: cumple** (RF-04, RF-08).

## P-04: botón local y conservación del umbral

Umbral cambiado a 30 % (`umbral 30`) y guardado en NVS (más de 3 s sin cambios). Muestreo de `estado` cada 1 s
(`sesion_20261205_2026.csv`, marcas `P04_inicio` / `P04_fin`).

| Hora | Evento | Resultado |
| --- | --- | --- |
| 20:27:16 – 20:28:04 | 5 pulsaciones del botón | Cada una alterna el modo una sola vez (auto → manual → auto → manual → auto → manual); cambio visible en la siguiente muestra (≤ 1 s) |
| 20:28:13 | RST con el nodo en manual | Reinicio; WiFi y MQTT reconectan en ~4 s |
| 20:28:18 | Estado tras el reinicio | `umbral=30` (conservado) y `modo=auto` (el modo no se guarda, por diseño) |

- Sin pulsaciones espurias ni rebotes en todas las sesiones del día.
- Detalle menor: durante ~2 s tras el arranque, `estado` muestra `umbral=0` porque la consola responde antes de
  que la tarea B cargue el umbral desde NVS. No afecta al control ni a lo publicado (MQTT conecta después).
- Al terminar se restauró el umbral a 35 %.
- **Resultado: cumple** (RF-05, RF-11).

## P-01: jitter de la tarea A

`log 1` durante 20 min (`sesion_20261205_2026.csv`, marcas `sin carga`, `carga`, `P01_fin`). Jitter = periodo
medido − 1 s, con `micros()` en cada activación de A.

| Tramo | Condición | Activaciones | Desv. estándar | p99 de \|jitter\| | Máximo \|jitter\| |
| --- | --- | --- | --- | --- | --- |
| Sin carga | Publicación cada 5 s | 600 | 63 µs | 16 µs | 0,94 ms |
| Carga | Publicación cada 1 s (`periodo 1`) | 600 | 48 µs | 17 µs | 0,77 ms |

| Tiempo de cómputo de A | Media | Máximo |
| --- | --- | --- |
| Ciclo sin DHT | 0,74 ms | 3,5 ms |
| Ciclo con DHT (incluye la señal de inicio de 20 ms, con A bloqueada) | 24,2 ms | 25,8 ms |

Pila libre mínima (líneas `S`): A 2480 B (uso 19 %), B 2228 B (46 %), C 5540 B (32 %), D 2712 B (12 %),
E 2716 B (12 %). Heap libre mínimo 159 KB. Sin pérdidas en las colas ni en el respaldo, sin fallos de mutex.

- Los máximos aparecen como pares aislados (una activación tarde seguida de una temprana): `vTaskDelayUntil`
  compensa el retraso y el periodo medio se mantiene en 1 s exacto.
- Limitación: el PC y la placa estaban en redes distintas, así que la carga fue solo la publicación cada 1 s
  (sin tráfico ICMP externo). El tramo con cortes de red (P-06) completa la medición bajo carga.
- **Resultado: cumple** (RNF-01: jitter máximo ≤ 5 ms; RF-01, RF-02).

## P-05: latencia de los comandos RPC

`rpc_latencia.py -n 20` (`mediciones/datos/rpc.csv`): 20 RPC de dos vías `setBomba`, alternando encendido y
apagado cada 2 s, desde la PC por la API REST de ThingsBoard. El tiempo medido es la ida y vuelta completa
(PC → nube → placa → nube → PC), cota superior de la latencia nube → placa.

| Métrica | Valor |
| --- | --- |
| Respuestas correctas | 20 / 20 |
| p50 | 473 ms |
| p95 | 664 ms |
| Máximo | 670 ms |
| Atención en la placa (líneas `R`, recepción → respuesta publicada) | 2–4 ms |

- La placa recibió los 21 RPC (20 `setBomba` y el `setModo("auto")` final del script); la LDR siguió cada cambio sin
  declarar falla. Casi toda la latencia es de la red y de ThingsBoard Cloud: la placa aporta menos de 5 ms.
- **Resultado: cumple** (RNF-02: p95 < 1 s; RF-06, RF-07, RF-10).

## P-06: cortes de red de 30 s (primera ronda)

Publicación cada 1 s (`periodo 1`), `log 1`. 11 cortes de la zona Wi-Fi del celular (el primero sin marcas) entre
20:55 y 21:07, con marcas `off` / `on` (`sesion_20261205_2026.csv`, tramo `cortes`). Varios cortes duraron menos de
30 s. Huecos en ThingsBoard con `verificar_huecos.py --periodo 1` (`huecos_p06.csv`).

| Corte | Duración | Detección | WiFi tras `on` | MQTT tras `on` | Pendientes | Caída MQTT tras reenviar | Hueco en ThingsBoard |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | — | — | — | — | 56 | sí | 27 s (~26 muestras) |
| 1 | 28,1 s | antes de la marca | 3,4 s | 4,0 s | 51 | sí | 12 s (~11) |
| 2 | 30,7 s | 0,4 s | 3,9 s | 4,5 s | 50 | sí | 11 s (~10) |
| 3 | 27,0 s | antes de la marca | 3,9 s | 4,5 s | 41 | no | — |
| 4 | 15,5 s | 0,2 s | 4,0 s | 4,7 s | 29 | no | — |
| 5 | 22,7 s | 0,4 s | 3,5 s | 3,9 s | 35 | no | — |
| 6 | 38,9 s | 0,2 s | 2,3 s | 3,2 s | 57 | sí | 18 s (~17) |
| 7 | 15,7 s | 0,9 s | 4,4 s | 4,9 s | 34 | no | — |
| 8 | 14,9 s | 0,6 s | 4,3 s | 4,7 s | 34 | no | — |
| 9 | 10,6 s | 0,2 s | 3,9 s | 4,4 s | 21 | no | — |
| 10 | 8,7 s | 0,2 s | 3,3 s | 3,9 s | 23 | no | — |

"Pendientes" incluye las 15 últimas muestras publicadas antes de detectar el corte, que se reenvían por seguridad.

**Reconexión (RNF-03): cumple.** MQTT conectado 3,2–4,9 s después de volver la zona Wi-Fi (media 4,3 s); incluye el
tiempo que tarda el celular en emitir la red. Sin reinicios del chip; la placa no perdió muestras localmente
(`perdidas = 0` en las líneas `S`).

**Pérdidas en ThingsBoard (RNF-04): no cumple.** Todos los cortes con 50 o más muestras pendientes perdieron las
últimas muestras del corte, y en todos ellos ThingsBoard cerró la conexión MQTT justo después del reenvío.
El firmware enviaba un lote de 10 muestras (30 datos) cada 100 ms: una ráfaga de ~150 datos en menos de 1 s.
ThingsBoard Cloud aceptó ~40 muestras, descartó el resto y cortó la sesión; `publish()` solo confirma la
escritura en el socket, así que el firmware ya las había quitado del respaldo. Con ≤ 41 pendientes no hubo pérdidas.
Corrección: un lote por segundo (`INTERVALO_LOTE_MS = 1000` en `config.h`); un respaldo lleno se reenvía en ~12 s
mientras la telemetría en vivo sigue publicándose.

**Jitter de A durante los cortes (RNF-01): no cumple en 2 de 887 activaciones.**

| Hora | Jitter | Contexto |
| --- | --- | --- |
| 21:01:32.8 | +30,7 ms (y −30,7 ms en la siguiente) | 1,1 s después de detectar la caída del WiFi |
| 21:04:20.7 | +7,8 ms (y −7,8 ms en la siguiente) | 1 s antes de `WIFI_OK` |

El resto de las activaciones quedó dentro de ±3 ms. Los dos casos coinciden con transiciones del WiFi: las tareas
del controlador WiFi del ESP-IDF (`wifi`, prioridad 23) y de lwIP (`tcpip`, 18) tienen más prioridad que la tarea A
(5) y la retrasan mientras procesan la desconexión o la reconexión. `vTaskDelayUntil` compensa en la siguiente
activación, por lo que no se acumula el error y no se pierden muestras.

## P-07 y verificación de la corrección de P-06

Firmware con el reenvío espaciado (`INTERVALO_LOTE_MS = 1000`). Publicación cada 1 s, `log 1`
(`sesion_20261205_2111.csv`, tramo `P07`; huecos en `huecos_p07.csv`).

| Corte | Duración | MQTT tras `on` | Pendientes | Reenvío completo | Caída MQTT tras reenviar | Hueco en ThingsBoard |
| --- | --- | --- | --- | --- | --- | --- |
| 1 (P-07) | 178,8 s | 3,1 s | 120 (respaldo lleno) | 11 s | no | 62 s (61 muestras) al inicio del corte |
| 2 | 48,1 s | — (se inició el corte 3 al reconectar el WiFi, a los 14,9 s) | — | — | — | 11 s (10 muestras) al inicio del corte 2 |
| 3 | 63,5 s | 4,1 s | 120 (cortes 2 y 3 acumulados) | 11 s | no | — |
| 4 | 59,7 s | 6,4 s | 80 | 7 s | no | **ninguno** |

- **P-07: cumple.** Con el respaldo lleno se descarta la muestra más antigua y se cuenta en `perdidas`
  (líneas `S`: de 0 a 76 en el corte 1). Las 76 descartadas son las 15 reenviadas por seguridad, que ya estaban en
  ThingsBoard, y 61 muestras reales: coincide con el hueco de 61 muestras. En los cortes 2 y 3 seguidos se
  descartaron 16 más (10 reales), por la misma razón.
- **Corrección de P-06: verificada.** Con 80 y 120 pendientes ya no hubo caída de MQTT ni pérdidas en el
  servidor; antes, 50 o más pendientes siempre perdían datos.
- Jitter de A en toda la sesión: máximo 0,84 ms (633 activaciones), sin reinicios.
- **Reconexión:** 3,1–6,4 s tras volver la zona Wi-Fi, salvo el corte 2: el WiFi volvió a los 14,9 s porque la
  zona Wi-Fi reapareció justo después de que el firmware reiniciara el WiFi (`WIFI_REINICIO`, cada 15 s). Cumple
  RNF-03 (≤ 15 s) por poco margen en ese caso.

## Conclusión de P-06

- **Reconexión (RNF-03): cumple** en los 14 cortes con marcas (3,1–6,4 s tras volver la zona Wi-Fi; un caso de 14,9 s).
- **Cero pérdidas (RNF-04): cumple con el firmware corregido.** La primera ronda perdió muestras en ThingsBoard por
  la ráfaga de reenvío; con un lote por segundo, los cortes con 80 y 120 pendientes no perdieron muestras. No se
  repitió la serie completa de 10 cortes: la corrección se verificó en los cortes 3 y 4 de la segunda ronda, que
  cubren el caso que fallaba (≥ 50 pendientes).
- **Tarea A sin cambios (RNF-01): cumple salvo en las transiciones del WiFi** (ver Limitaciones).
- Bloqueo de la tarea C acotado (RNF-05): ningún intento MQTT superó 0,9 s (`MQTT_INTENTO`).

## Limitaciones

**Jitter de la tarea A durante las transiciones del WiFi.** En 2 de 887 activaciones medidas con cortes de red, la
tarea A despertó 30,7 ms y 7,8 ms tarde (RNF-01 pide ≤ 5 ms); en las demás 1 518 activaciones con y sin carga el
máximo fue 0,94 ms. Ambos casos ocurrieron al procesar la desconexión o la reconexión del WiFi. Las tareas del
controlador WiFi (`wifi`, prioridad 23) y de la pila TCP/IP (`tcpip`, prioridad 18) del ESP-IDF tienen más prioridad
que cualquier tarea de la aplicación de nivel 5, y en la ESP32-C3 comparten el único núcleo. El efecto está acotado:
`vTaskDelayUntil` compensa el retraso en la activación siguiente (el periodo medio se mantiene en 1 s), no se
pierden muestras y el control de la bomba (tarea B, ciclo de 100 ms) no depende de esa precisión. Alternativas no
evaluadas: subir la tarea A por encima de la tarea `wifi` (prioridad 24) o usar una ESP32 de doble núcleo, que
separa la pila de red de las tareas de la aplicación.

## P-08: operación continua de 1 h

21:23–22:23, publicación cada 1 s, `log 1` (`sesion_20261205_2111.csv`, tramo `P08`; 359 líneas `S`).

| Métrica | Valor | Criterio |
| --- | --- | --- |
| Activaciones de la tarea A | 3601 de 3601, sin faltantes | — |
| Jitter de A | máximo 2,16 ms, desviación 76 µs | ≤ 5 ms |
| Uso máximo de pila | A 19 %, B 42 %, C 31 %, D 12 %, E 12 % | ≤ 75 % |
| Heap libre | entre 170 y 173 KB; mínimo histórico 157 KB | > 50 KB |
| Pérdidas en colas, respaldo y fallos de mutex | sin nuevas (el contador de respaldo quedó en 92 desde P-07) | 0 |
| Red | siempre `CONECTADO`, RSSI de −32 a −78 dBm | — |
| Reinicios | ninguno | 0 |
| Lecturas del DHT11 descartadas | 2 de 1800 (se conservó el último valor válido) | — |

- **Resultado: cumple** (RNF-06).
- Al terminar, el comando `tareas` mostró porcentajes de CPU imposibles: los contadores de tiempo de ejecución son
  de 32 bits en µs y dan la vuelta cada 71,6 min, y la placa llevaba 72 min encendida. Se corrigió: sin una consulta
  en los últimos 60 s, `tareas` toma una referencia y mide durante 1 s.
- Al terminar las pruebas se restauró el periodo de publicación a 5 s: con 1 s, la cuota del plan gratuito de
  ThingsBoard (1 M de datos al mes) se agota en unos 4 días.
