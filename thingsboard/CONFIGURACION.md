# Configuración de ThingsBoard Cloud

Todo se hace desde el navegador en <https://thingsboard.cloud> y toma unos 30 minutos. No requiere la placa: los datos se pueden probar con la simulación de Wokwi o con el script `mediciones/scripts/simular_dispositivo.py`.

Los nombres de los menús pueden variar un poco entre versiones de ThingsBoard; los campos son los mismos.

## 1. Perfil de dispositivo con las alarmas

**Perfiles → Perfiles de dispositivo → +** → nombre `Riego IoT` → pestaña **Reglas de alarma** → **Agregar regla de alarma** para cada fila:

| Tipo de alarma | Condición de creación | Severidad | Condición de limpieza |
| --- | --- | --- | --- |
| `Suelo critico` | Serie de tiempo `humedadSuelo` (numérico) **menor que** 20 | Crítica | `humedadSuelo` **mayor que** 30 |
| `Estres termico` | Serie de tiempo `temperatura` (numérico) **mayor que** 30, tipo de condición **Duración: 10 segundos** | Mayor | `temperatura` **menor que** 28 |
| `Falla de actuador` | Serie de tiempo `fallaBomba` (booleano) **igual a** verdadero | Crítica | `fallaBomba` **igual a** falso |
| `Nodo sin conexion` | Atributo `active` (booleano) **igual a** falso | Advertencia | `active` **igual a** verdadero |

- El umbral de 30 °C es el de la demostración; para la operación normal se puede subir a 35 °C.
- `active` es un atributo de servidor que ThingsBoard mantiene solo. Con el paso 2, el nodo se marca inactivo 60 s después de dejar de enviar datos; ThingsBoard lo revisa cada 60 s, así que la alarma tarda entre 1 y 2 minutos. No aparece en el corte de 30 s de la demo, solo en la prueba P-07 (3 min).

## 2. Dispositivo

1. **Entidades → Dispositivos → +** → nombre `riego-huerta-1`, perfil `Riego IoT`.
2. Abra el dispositivo → **Copiar token de acceso** y péguelo en `firmware/riego_iot/secrets.h` (`TB_TOKEN`).
3. Pestaña **Atributos → Atributos de servidor → +**: clave `inactivityTimeout`, tipo entero, valor `60000`.
4. Anote el **ID del dispositivo** (botón "Copiar ID"): lo usan los scripts de `mediciones/`.

## 3. Dashboard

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
| Tabla de alarmas (*Alarm widgets*) | Alarmas del dispositivo | Activas, últimas 24 h |

Al terminar: **Exportar dashboard** (menú ⋮) y guarde el `.json` en esta carpeta como `dashboard.json`. Haga lo mismo con el perfil (**Exportar perfil de dispositivo**) como `device_profile.json`. Así quedan en el repositorio para el E2.

## 4. Métodos RPC que entiende el firmware

| Método | Parámetro | Efecto |
| --- | --- | --- |
| `setBomba` | `true` / `false` | Pasa a modo manual y enciende o apaga la bomba |
| `setModo` | `"auto"` / `"manual"` (o `true` = manual) | Cambia el modo |
| `setUmbral` | 5–90 | Cambia el umbral; se guarda en NVS tras 3 s sin cambios |
| `setPeriodo` | 1–60 | Periodo de publicación en segundos (1 en la demo, 5 en desarrollo) |
| `getValue` | — | Devuelve `true`/`false` (estado de la bomba, para el interruptor) |
| `getEstado` | — | Devuelve bomba, estado real, modo y umbral |

`setPeriodo` se puede enviar desde el widget **RPC debug terminal** (*Control widgets*) escribiendo `setPeriodo 1`.

## 5. Cuidar la cuota del plan gratuito

El plan gratuito permite 1 millón de puntos al mes; cada par clave-valor cuenta como un punto.

| Situación | Periodo | Puntos por día (aprox.) |
| --- | --- | --- |
| Desarrollo | 5 s (por defecto) | 52 000 |
| Demo y mediciones | 1 s (`setPeriodo 1`) | 260 000 |

No deje la placa ni la simulación publicando sin supervisión, y vuelva a `setPeriodo 5` al terminar la demo.
