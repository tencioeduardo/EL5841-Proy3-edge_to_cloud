# Mediciones

Scripts para las pruebas del [plan de pruebas](../docs/PROPUESTA.md#10-plan-de-pruebas-y-métricas) y para generar las figuras y los números del artículo. El orden de uso está en [`docs/PLAN_PRUEBAS.md`](../docs/PLAN_PRUEBAS.md).

## Instalación

```bash
pip install pyserial paho-mqtt requests matplotlib
```

Para los scripts que usan la API de ThingsBoard, defina las credenciales en la terminal (no se guardan en el repo):

```bash
# Linux / macOS
export TB_USUARIO="correo@estudiantec.cr" TB_CLAVE="..." TB_DISPOSITIVO="id-del-dispositivo"
# Windows (PowerShell)
$env:TB_USUARIO="correo@estudiantec.cr"; $env:TB_CLAVE="..."; $env:TB_DISPOSITIVO="id-del-dispositivo"
```

## Scripts (`scripts/`)

| Script | Para qué | Prueba |
| --- | --- | --- |
| `registrar_serie.py` | Guarda todo lo que imprime la placa, con la hora de la PC. Enter = marca (`off`, `on`, `carga`...); `!comando` envía un comando a la placa | P-00, P-01, P-06 a P-08 |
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

Comandos por el monitor serie: `estado`, `log 1`, `log 0`, `stats`, `periodo N`, `umbral N`, `auto`, `manual`, `bomba 1`, `bomba 0`.
