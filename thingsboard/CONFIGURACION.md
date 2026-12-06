# Configuración de ThingsBoard Cloud

Todo se hace desde el navegador en <https://thingsboard.cloud> y toma unos 30 minutos. No requiere la placa: los datos se pueden probar con la simulación de Wokwi o con el script `mediciones/scripts/simular_dispositivo.py`.

Los nombres de los menús pueden variar un poco entre versiones de ThingsBoard; los campos son los mismos.

## 1. Perfil de dispositivo

**Perfiles → Perfiles de dispositivo → +** → nombre `Riego IoT` (o **Importar** `device_profile.json`). En ThingsBoard 4.4 las alarmas ya no se definen en el perfil, sino en **Alarm rules** (paso 3).

## 2. Dispositivo

1. **Entidades → Dispositivos → +** → nombre `riego-huerta-1`, perfil `Riego IoT`.
2. Abra el dispositivo → **Copiar token de acceso** y péguelo en `firmware/riego_iot/secrets.h` (`TB_TOKEN`).
3. Pestaña **Atributos → Atributos de servidor → +**: clave `inactivityTimeout`, tipo entero, valor `60000`.
4. Anote el **ID del dispositivo** (botón "Copiar ID"): lo usan los scripts de `mediciones/`.

## 3. Reglas de alarma

**Alarms → Alarm rules → +**, una regla por fila, aplicada al perfil `Riego IoT`. Cada regla declara un argumento (la clave que evalúa), la condición de creación con su severidad y la condición de limpieza. La exportación de referencia es `alarm_rules.json`.

| Regla | Argumento | Creación | Severidad | Limpieza |
| --- | --- | --- | --- | --- |
| `Suelo critico` | `humedadSuelo` (última telemetría) | menor que 20 | Crítica | mayor que 30 |
| `Estres termico` | `temperatura` (última telemetría) | mayor que 30 durante 10 s | Mayor | menor que 28 |
| `Falla de actuador` | `fallaBomba` (última telemetría) | igual a verdadero | Crítica | igual a falso |
| `Nodo sin conexion` | `active` (atributo de servidor) | igual a falso | Advertencia | igual a verdadero |

- El umbral de 30 °C es el de la demostración; para la operación normal se puede subir a 35 °C.
- `active` es un atributo de servidor que ThingsBoard mantiene solo. Con `inactivityTimeout` = 60 s, el nodo se marca inactivo 60 s después de dejar de enviar datos; ThingsBoard lo revisa cada 60 s, así que la alarma tarda entre 1 y 2 minutos. No aparece en un corte de 30 s, solo en cortes largos como el de P-07 (3 min).
- Una alarma limpiada no se borra: queda con estado *Cleared* hasta que alguien la reconoce (*Acknowledge*).

## 4. Dashboard

**Dashboards → + → Crear nuevo dashboard** → `Riego inteligente · Huerta 1`. Agregue estos widgets, todos con la fuente de datos `riego-huerta-1`:

| Widget (paquete) | Dato | Configuración |
| --- | --- | --- |
| Medidor radial (*Gauges*) | `humedadSuelo` | Rango 0–100, unidad % |
| Tarjeta de valor (*Cards*) | `temperatura` | Unidad °C, 1 decimal |
| Tarjeta de valor (*Cards*) | `humedadAire` | Unidad % |
| Gráfico de series de tiempo (*Charts*) | `humedadSuelo`, `temperatura`, `humedadAire` | Ventana: última hora |
| Tarjeta de valor o indicador | `bombaReal`, `fallaBomba` | Muestran el estado real y la falla |
| Interruptor (*Control widgets → Switch control*) | RPC | Método para fijar: `setBomba`; método para leer: `getValue`; tiempo de espera 5000 ms |
| Deslizador (*Control widgets → Slider*) | RPC | Método: `setUmbral`; mínimo 5, máximo 90, paso 1; valor inicial desde el atributo de cliente `umbral` |
| 2 botones de comando (*Control widgets → Command button*) | RPC | Método `setModo`, parámetros `"auto"` y `"manual"` |
| Tabla de atributos (*Cards → Attributes card*) | `modo`, `umbral`, `periodo`, `rssi`, `pendientes`, `perdidas`, `active` | Estado del nodo |
| Tabla de alarmas (*Alarm widgets*) | Alarmas del dispositivo | Cualquier estado (las limpiadas quedan como *Cleared*); filtrar por *Active* para ver solo las vigentes |

Al terminar: **Exportar dashboard** (menú ⋮) y guarde el `.json` en esta carpeta como `dashboard.json`. Haga lo mismo con el perfil (**Exportar perfil de dispositivo**) como `device_profile.json` y con las reglas de alarma como `alarm_rules.json`.

## 5. Métodos RPC que entiende el firmware

| Método | Parámetro | Efecto |
| --- | --- | --- |
| `setBomba` | `true` / `false` | Pasa a modo manual y enciende o apaga la bomba |
| `setModo` | `"auto"` / `"manual"` (o `true` = manual) | Cambia el modo |
| `setUmbral` | 5–90 | Cambia el umbral; se guarda en NVS tras 3 s sin cambios |
| `setPeriodo` | 1–60 | Periodo de publicación en segundos (1 en la demo, 5 en desarrollo) |
| `getValue` | — | Devuelve `true`/`false` (estado de la bomba, para el interruptor) |
| `getEstado` | — | Devuelve bomba, estado real, modo y umbral |

`setPeriodo` se puede enviar desde el widget **RPC debug terminal** (*Control widgets*) escribiendo `setPeriodo 1`.

## 6. Cuidar la cuota del plan gratuito

El plan gratuito permite 1 millón de puntos al mes; cada par clave-valor cuenta como un punto.

| Situación | Periodo | Puntos por día (aprox.) |
| --- | --- | --- |
| Desarrollo | 5 s (por defecto) | 52 000 |
| Demo y mediciones | 1 s (`setPeriodo 1`) | 260 000 |

No deje la placa ni la simulación publicando sin supervisión, y vuelva a `setPeriodo 5` al terminar la demo.
