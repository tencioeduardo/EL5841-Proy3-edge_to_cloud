# Mediciones

Scripts para las pruebas del [plan de pruebas](../docs/PROPUESTA.md#10-plan-de-pruebas-y-métricas) y para generar las figuras y los números del artículo. El procedimiento seguido en cada prueba y sus resultados están en [`docs/RESULTADOS_PRUEBAS.md`](../docs/RESULTADOS_PRUEBAS.md).

## Instalación

```bash
pip install pyserial paho-mqtt requests matplotlib
```

En Linux, si `pip` rechaza instalar en el sistema, usar un entorno virtual en la raíz del repo (ignorado por git):
`python3 -m venv .venv && .venv/bin/pip install pyserial paho-mqtt requests matplotlib`, y correr los scripts con `.venv/bin/python`.

Para los scripts que usan la API de ThingsBoard, defina las credenciales en la terminal (no se guardan en el repo):

```bash
# Linux / macOS
export TB_USUARIO="correo@estudiantec.cr" TB_CLAVE="..." TB_DISPOSITIVO="id-del-dispositivo"
# Cuentas que inician sesión con GitHub o Google (sin contraseña): token de la sesión web
# (Perfil → "Copiar token JWT"; vence en unas horas) en lugar de usuario y clave
export TB_JWT="..." TB_DISPOSITIVO="id-del-dispositivo"
# Windows (PowerShell)
$env:TB_USUARIO="correo@estudiantec.cr"; $env:TB_CLAVE="..."; $env:TB_DISPOSITIVO="id-del-dispositivo"
```

## Scripts (`scripts/`)

| Script | Para qué | Prueba |
| --- | --- | --- |
| `registrar_serie.py` | Guarda todo lo que imprime la placa, con la hora de la PC. Enter = marca (`off`, `on`, `carga`...); `!comando` envía un comando a la placa. Abre el puerto sin reiniciar la placa y se reconecta solo si la placa se reinicia | P-01 a P-08 |
| `rpc_latencia.py` | Envía N comandos `setBomba` y mide la ida y vuelta | P-05 |
| `verificar_huecos.py` | Busca huecos en la serie de ThingsBoard tras los cortes | P-06, P-07 |
| `simular_dispositivo.py` | Imita la placa en la PC para armar el dashboard sin hardware | — |
| `analizar.py` | Calcula jitter, WCET, reconexión, pilas, RPC y huecos; genera figuras, `datos/resumen.md` y `articulo/resultados.tex` | Todas |

## Líneas que imprime el firmware

Con `log 1` (o `registrar_serie.py --log`):

| Línea | Campos | Significado |
| --- | --- | --- |
| `J` | seq, tUs, deltaUs, wcetUs | Cada activación de la tarea A: tiempo desde la anterior y cómputo |
| `S` | ms, pila libre A B C D E, heap, heap mínimo, pérdidas cola, pérdidas respaldo, fallos de mutex, pendientes, RSSI, estado | Cada 10 s |
| `X` | ms, tipo, valor | B ejecutó un comando |

Siempre:

| Línea | Significado |
| --- | --- |
| `E,ms,WIFI_OK / WIFI_CAIDO / CAIDA / MQTT_INTENTO / MQTT_OK / RESPALDO_VACIO / BOTON` | Eventos de red y del botón |
| `R,ms,método,valor,duración` | RPC recibido y tiempo de atención en la placa |
| `# ...` | Mensajes informativos |

Comandos por el monitor serie: `estado`, `tareas`, `tareas 1`, `tareas 0`, `log 1`, `log 0`, `stats`, `periodo N`, `umbral N`, `auto`, `manual`, `bomba 1`, `bomba 0`.

`tareas` lista las tareas de FreeRTOS con su estado, pila y CPU (ver [`docs/GUIA_USO.md`](../docs/GUIA_USO.md#8-ver-las-tareas-de-freertos)). No usar `tareas 1` durante la medición del jitter (P-01): la consulta suspende el planificador un instante y agrega carga a la tarea C.
