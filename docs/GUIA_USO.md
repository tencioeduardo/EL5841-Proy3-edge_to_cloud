# Guía de uso: modos de operación y dashboard

Esta guía describe cómo opera el nodo de riego y cómo se controla y se lee desde ThingsBoard.
Los valores (umbral, histéresis, tiempos) son los de `firmware/riego_iot/config.h`.

## 1. Modos de operación

El nodo tiene dos modos. En los dos se miden los sensores, se publica la telemetría y se vigila la bomba.
Lo único que cambia es **quién decide si la bomba está encendida**.

| | Automático | Manual |
| --- | --- | --- |
| Quién decide | El nodo, según la humedad del suelo | La persona usuaria, con una orden explícita |
| Regla | Enciende si humedad < umbral; apaga si humedad > umbral + 5 % | La bomba conserva la última orden recibida |
| Al entrar en el modo | Aplica la regla de inmediato | La bomba **sigue como estaba** (no se apaga ni se enciende) |
| Protección por humedad | Sí | **No**: una bomba encendida en manual sigue regando aunque el suelo esté saturado |
| Detección de falla de la bomba | Sí | Sí |
| Alarmas | Sí | Sí |
| Tras un reinicio o corte de energía | Arranca en este modo | No se conserva: el nodo vuelve a automático |

El umbral se puede cambiar en cualquiera de los dos modos y se guarda en memoria no volátil (persiste tras un reinicio).
En manual el umbral no tiene efecto hasta volver a automático.

### 1.1 Modo automático

Cada 100 ms la tarea de control compara la última humedad del suelo (medida cada 1 s) con el umbral:

- **Enciende** la bomba si la humedad es **menor que el umbral**.
- **Apaga** la bomba si la humedad es **mayor que umbral + 5 %** (histéresis).
- Entre esos dos valores **no cambia nada**: la bomba conserva su estado.

Ejemplo con el umbral por defecto (35 %):

| Humedad del suelo | Bomba apagada | Bomba encendida |
| --- | --- | --- |
| < 35 % | se enciende | sigue encendida |
| 35 % – 40 % | sigue apagada | sigue encendida |
| > 40 % | sigue apagada | se apaga |

La histéresis evita que la bomba se encienda y apague muchas veces seguidas cuando la humedad
oscila alrededor del umbral.

En el montaje, la humedad del suelo la emula el potenciómetro: al girarlo hacia el mínimo el suelo se "seca".

### 1.2 Modo manual

El control automático se detiene y la bomba solo cambia con una orden:

- el interruptor **Bomba** del dashboard (RPC `setBomba`), o
- los comandos serie `bomba 1` / `bomba 0`.

El pulsador físico **no enciende ni apaga la bomba**: solo cambia de modo (sección 2).

Precaución: en manual el nodo no apaga la bomba por humedad. Si se deja encendida, riega sin límite.
La alarma **Suelo crítico** sí se genera en manual si el suelo baja de 20 %.

## 2. Cómo cambiar de modo

| Medio | Pasa a manual | Pasa a automático |
| --- | --- | --- |
| Pulsador físico (GPIO6) | Una pulsación (alterna) | Otra pulsación (alterna) |
| Dashboard, botones de modo | **MANUAL** | **AUTO** |
| Dashboard, interruptor **Bomba** | Al moverlo (además fija la bomba) | — |
| Consola serie | `manual`, `bomba 1`, `bomba 0` | `auto` |

**Importante:** mover el interruptor **Bomba** con el nodo en automático lo pasa a manual. La bomba queda
en la posición elegida hasta que alguien vuelva a **AUTO** o presione el pulsador.

## 3. Dashboard en ThingsBoard

Dashboard **Riego inteligente · Huerta 1** (dispositivo `riego-huerta-1`):
<https://thingsboard.cloud/dashboards/eab23d80-ee9a-11f1-9a44-493a121968cd>

### 3.1 Lectura

| Widget | Qué muestra | Cómo leerlo |
| --- | --- | --- |
| **Humedad del suelo** (indicador) | `humedadSuelo`, 0–100 % | Compararlo con el umbral para saber qué hará el modo automático |
| **Temperatura** | `temperatura`, °C (DHT11) | Sobre 30 °C por 10 s genera *Estrés térmico* |
| **Humedad del aire** | `humedadAire`, % (DHT11) | Solo informativo |
| **Estado real de la bomba** | `bombaReal`: lo que mide la LDR | Es la referencia confiable de si la bomba está funcionando |
| **Falla de la bomba** | `fallaBomba` | `true` si la orden y el estado real difieren más de 3 s |
| **Estado del nodo** | Atributos `modo`, `umbral`, `periodo`, `rssi`, `pendientes`, `perdidas`, `active` | `modo` indica el modo actual; `active = false` indica que el nodo no reporta |
| **Historial (última hora)** | Humedad del suelo, temperatura y humedad del aire | Tendencias y efecto del riego |
| **Alarmas** | Alarmas activas del dispositivo | Ver sección 4 |

Frecuencia de actualización:

- Humedad del suelo, temperatura y humedad del aire: cada **5 s** (periodo de publicación; se cambia con `setPeriodo` o `periodo N`).
- `bomba`, `bombaReal`, `fallaBomba`, `modo`, `umbral`, `periodo`: **al cambiar** (inmediato).
- `rssi`, `pendientes`, `perdidas`, `ip`: cada 60 s.

Por eso, al mover el potenciómetro, la bomba reacciona en el nodo en ~1 s, pero el indicador de humedad
puede tardar hasta 5 s en reflejarlo.

### 3.2 Control

| Widget | Acción | RPC |
| --- | --- | --- |
| **AUTO** | Pasa a automático | `setModo("auto")` |
| **MANUAL** | Pasa a manual (la bomba conserva su estado) | `setModo("manual")` |
| Interruptor **Bomba** | Enciende o apaga la bomba y pasa a manual | `setBomba(true/false)` |
| Deslizador **Umbral de riego** | Cambia el umbral (5–90 %); se guarda tras 3 s sin cambios | `setUmbral(N)` |

Notas:

- El interruptor **Bomba** consulta el estado de la bomba (`getValue`) solo al cargar el dashboard. Si después
  la bomba cambia sola (modo automático) o por el pulsador, el interruptor puede quedar desactualizado:
  el estado real está en **Estado real de la bomba**. Recargar la página lo sincroniza.
- Los RPC esperan respuesta 5 s. Si el nodo está desconectado, el widget muestra un error de tiempo agotado
  y la orden **no se guarda para después**: hay que repetirla cuando el nodo vuelva.

## 4. Alarmas

| Alarma | Severidad | Se activa | Se limpia |
| --- | --- | --- | --- |
| Suelo crítico | CRITICAL | `humedadSuelo` < 20 % | `humedadSuelo` > 30 % |
| Estrés térmico | MAJOR | `temperatura` > 30 °C durante 10 s | `temperatura` < 28 °C |
| Falla de actuador | CRITICAL | `fallaBomba` = true | `fallaBomba` = false |
| Nodo sin conexión | WARNING | `active` = false (sin datos por 60 s) | El nodo vuelve a publicar |

Ciclo de una alarma en la tabla:

1. **Activa, sin reconocer**: la condición se cumple.
2. **Reconocida** (*Acknowledge*): alguien la vio; sigue activa mientras dure la condición.
3. **Limpiada** (*Cleared*): la condición de limpieza se cumplió; ThingsBoard la limpia sola.

La tabla del dashboard muestra alarmas en cualquier estado: una alarma limpiada **no desaparece**, cambia su
columna *Status* a *Cleared*. Queda cerrada al reconocerla (*Cleared Acknowledged*).

Las alarmas se configuran en **Alarms → Alarm rules** (ThingsBoard 4.4), no en el perfil del dispositivo.

## 5. Funcionamiento sin conexión

El control es local: si se cae el WiFi o ThingsBoard, el modo automático **sigue regando** según la humedad.
Durante el corte:

- El LED azul de la placa parpadea (fijo = conectado).
- Las muestras se guardan en el respaldo y se reenvían con su marca de tiempo al reconectar
  (atributo `pendientes`; si el respaldo se llena, aumenta `perdidas`).
- Los controles del dashboard no llegan al nodo; tras 60 s aparece la alarma *Nodo sin conexión*.
- En manual, la bomba queda en el último estado ordenado.

## 6. Escenarios de uso

**Riego automático normal.** Modo AUTO y umbral ajustado al cultivo. Al bajar la humedad bajo el umbral,
*Estado real de la bomba* pasa a encendido; al superar umbral + 5 % se apaga. Si la humedad baja de 20 %
(p. ej. falta agua o la bomba no alcanza), aparece *Suelo crítico*.

**Riego manual puntual.** Mover el interruptor **Bomba** a encendido (el nodo pasa a manual), esperar,
moverlo a apagado y presionar **AUTO** para devolver el control al nodo.

**Detener el riego desde el campo.** Con la bomba encendida en automático, presionar el pulsador: el nodo
pasa a manual pero la bomba **sigue encendida**. Para apagarla hace falta el dashboard (o la consola serie).

**Falla de la bomba.** Si *Falla de actuador* aparece con la bomba encendida, la orden se dio pero la
bomba no funciona (LED desconectado o dañado). Si aparece con la bomba apagada, la LDR detecta luz sin
orden (luz ambiente que entra al aislamiento).

## 7. Problemas frecuentes

| Síntoma | Causa probable | Qué hacer |
| --- | --- | --- |
| *Falla de actuador* con la bomba apagada | Luz ambiente llega a la LDR | Revisar el termorretráctil y presionar RST para recalibrar |
| El interruptor **Bomba** no coincide con la bomba | El interruptor no se actualiza solo | Mirar *Estado real de la bomba*; recargar el dashboard |
| La bomba no responde a la humedad | El nodo quedó en manual | Ver `modo` en *Estado del nodo*; presionar **AUTO** |
| Error de tiempo agotado al usar un control | Nodo desconectado | Revisar `active` y el LED azul; repetir la orden al reconectar |
| Humedad del suelo fija en 100 % o 0 % | Conexión del potenciómetro | En la consola serie, `estado` muestra los mV del potenciómetro |

Consola serie (115200 baudios): `estado`, `tareas`, `tareas 1` / `tareas 0`, `auto`, `manual`, `bomba 1`,
`bomba 0`, `umbral N`, `periodo N`, `stats`, `log 1` / `log 0`. Formato del registro en
[`mediciones/README.md`](../mediciones/README.md).

## 8. Ver las tareas de FreeRTOS

`tareas` imprime una vez la lista de tareas; `tareas 1` la repite cada 2 s y `tareas 0` la detiene.

Para abrir la consola **sin reiniciar la placa** (el monitor del IDE y `arduino-cli monitor` la reinician):

```bash
python3 -m serial.tools.miniterm --dtr 1 --rts 0 --eol LF /dev/ttyACM0 115200   # salir: Ctrl+]
```

```
# --- 12 tareas | CPU en los últimos 2008 ms | heap libre 172924 B
# tarea          estado    prio pila libre   uso    CPU
# wifi           bloqueada   23       4352     -   0.5%
# ...
# A_sensor       bloqueada    5       2212   27%   0.3%
# B_control      bloqueada    4       2360   42%   0.3%
# E_boton        bloqueada    3       2752   10%   0.0%
# D_respal       bloqueada    2       2748   10%   0.0%
# C_comun        ejecuta      1       5624   31%   0.4%
# Tmr Svc        bloqueada    1       3812     -   0.0%
# IDLE           lista        0       2076     -  98.3%
```

| Columna | Significado |
| --- | --- |
| tarea | `A_sensor`, `B_control`, `C_comun`, `D_respal`, `E_boton` son las del sistema; el resto son del núcleo (WiFi, lwIP `tcpip`, eventos, temporizadores, `IDLE`) |
| estado | `ejecuta`: tiene el procesador; `lista`: espera el procesador; `bloqueada`: espera su periodo, una cola o un semáforo; `suspend.`: suspendida |
| prio | Prioridad actual (mayor número, más prioridad) |
| pila libre | Mínimo de pila libre desde el arranque, en bytes |
| uso | Porcentaje máximo de la pila usado (solo las tareas del sistema; límite de diseño 75 %) |
| CPU | Porcentaje del procesador que usó la tarea desde la consulta anterior; la primera consulta (o si pasó más de 1 min) mide durante 1 s |

Cómo leerla:

- La ESP32-C3 tiene un solo núcleo: en cada instante solo una tarea se ejecuta. La que imprime la lista
  (`C_comun`) siempre aparece como `ejecuta`.
- `IDLE` cerca de 98 % indica que el procesador está libre casi todo el tiempo: las tareas despiertan,
  hacen su trabajo en milisegundos y vuelven a bloquearse.
- Con `periodo 1`, o al reconectar y vaciar el respaldo, sube el CPU de `C_comun` y de `tcpip`/`wifi`
  sin que cambie el periodo de `A_sensor` (eso se mide con `log 1`, líneas `J`).
