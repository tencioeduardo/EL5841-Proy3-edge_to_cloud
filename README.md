# Sistema de riego inteligente IoT con FreeRTOS y ThingsBoard

**Institución:** Instituto Tecnológico de Costa Rica
**Curso:** EL5841 Taller de Sistemas Embebidos · II Semestre 2026
**Proyecto:** III Proyecto: Sistemas Embebidos para aplicaciones *Edge to Cloud*
**Profesor:** Ing. Johan Carvajal-Godínez
**Integrantes:**
* Luis Diego García Rojas
* José Eduardo Tencio Solano

## 1. Visión general del proyecto

Sistema de riego para huertas pequeñas del Pacífico Norte de Costa Rica, alineado con la **meta 6.4 de los ODS** (uso eficiente del agua).

Una **ESP32-C3** con **FreeRTOS** mide la humedad del suelo y la temperatura, decide localmente cuándo regar y verifica que la bomba realmente funcione. La telemetría se publica por **MQTT** en **ThingsBoard**, que muestra los datos, genera alarmas y envía comandos **RPC** al dispositivo. Si la red cae, el riego y el muestreo continúan, los datos se respaldan en memoria y el sistema se reconecta solo, sin reinicio.

La propuesta completa (ODS, requerimientos, casos de uso, ConOps, BDD/IBD, arquitectura FreeRTOS, dashboard y plan de pruebas) está en [`docs/PROPUESTA.md`](docs/PROPUESTA.md).

## 2. Arquitectura

### Firmware (FreeRTOS)

| Tarea | Prioridad | Activación | Función |
| --- | --- | --- | --- |
| A · Sensores | 5 | Periódica, 1 s | Lee el potenciómetro (humedad del suelo) y el DHT11, filtra y envía a las colas |
| B · Control | 4 | Comando o 100 ms | Riego por umbral con histéresis, comandos y verificación de la bomba |
| E · Botón | 3 | Semáforo desde la ISR | Alterna el modo manual y el automático |
| D · Respaldo | 2 | Muestra sin red | Guarda muestras en un buffer circular de 120 posiciones |
| C · Comunicación | 1 | Ciclo de 100 ms | Wi-Fi, MQTT, publicación, RPC y reconexión sin bloqueo |

- **Colas:** `qSensores` (A→B), `qTelemetria` (A→C), `qComandos` (C, E→B), `qRespaldo` (C→D).
- **Mutex:** `mtxConfig`, `mtxBuffer`, `mtxSerial`.
- **Semáforo binario:** `semBoton` (ISR→E).

### Comunicación con ThingsBoard

| Flujo | Tópico MQTT | Sentido |
| --- | --- | --- |
| Telemetría JSON | `v1/devices/me/telemetry` | ESP32-C3 → ThingsBoard |
| Comandos RPC (`setBomba`, `setModo`, `setUmbral`, `setPeriodo`, `getEstado`) | `v1/devices/me/rpc/request/+` | ThingsBoard → ESP32-C3 |
| Respuesta RPC | `v1/devices/me/rpc/response/{id}` | ESP32-C3 → ThingsBoard |

Alarmas configuradas en **Alarms → Alarm rules** (ThingsBoard 4.4): suelo crítico, estrés térmico, falla de actuador y nodo sin conexión.

## 3. Requisitos y dependencias

### Hardware
| Componente | Función | Pin |
| --- | --- | --- |
| ESP32-C3 Super Mini | Controlador, Wi-Fi, FreeRTOS | — |
| Potenciómetro 10 kΩ | Humedad del suelo (emulada) | GPIO0 |
| LDR + 10 kΩ frente al LED | Estado real de la bomba | GPIO1 |
| Pulsador (`INPUT_PULLUP`) | Modo manual | GPIO6 |
| LED + 220 Ω | Bomba de riego (emulada) | GPIO7 |
| LED integrado | Estado de red | GPIO8 |
| DHT11 | Temperatura y humedad del aire | GPIO10 |

Conexiones detalladas del montaje en [`hardware/README.md`](hardware/README.md). No se conectan cargas externas a GPIO2, GPIO8 ni GPIO9 (pines de arranque); GPIO8 solo maneja el LED integrado de la placa. El pin 21 del conector no se suelda o se retira, porque queda junto al cristal y puede afectar el Wi-Fi.

### Software
* Arduino IDE 2.x o `arduino-cli`, con el núcleo **esp32** de Espressif.
* Placa: **ESP32C3 Dev Module**, con la opción **USB CDC On Boot: Enabled**.
* Bibliotecas: **PubSubClient** (Nick O'Leary). El DHT se lee con una función propia en `tarea_sensores.cpp` (la librería de Adafruit desactiva las interrupciones sin un límite de tiempo seguro).
* Cuenta en **ThingsBoard Cloud** (plan gratuito) y una red Wi-Fi de **2,4 GHz**.

## 4. Estructura del repositorio

```text
EL5841-Proy3-edge_to_cloud/
├── README.md
├── firmware/
│   ├── riego_iot/           Sketch de Arduino: tareas, red, sensores; secrets.example.h
│   └── prueba_wifi/         Prueba P-00 del enlace Wi-Fi de la Super Mini
├── thingsboard/             Dashboard, perfil de dispositivo y reglas de alarma exportados (.json); guía de configuración
├── hardware/                Conexiones del montaje
├── simulacion/wokwi/        Simulación del circuito
├── docs/
│   ├── PROPUESTA.md         E1: propuesta y diseño de arquitectura
│   ├── GUIA_USO.md          Modos de operación, dashboard y consola serie
│   ├── RESULTADOS_PRUEBAS.md Resultados de las pruebas P-00 a P-08
│   └── BITACORA.md          Registro de actividades
├── mediciones/
│   ├── datos/               Registros .csv de las pruebas
│   ├── figuras/             Gráficas generadas por analizar.py
│   └── scripts/             Registro serie, latencia RPC, huecos y análisis
└── articulo/                Artículo IEEE (E3)
```

## 5. Configuración y ejecución

> **Estado:** firmware y configuración de ThingsBoard completos; pruebas P-00 a P-08 realizadas ([`docs/RESULTADOS_PRUEBAS.md`](docs/RESULTADOS_PRUEBAS.md)).

### A. Credenciales
Copie la plantilla y complete los datos de la red y del dispositivo de ThingsBoard. `secrets.h` está en `.gitignore` y no se sube al repositorio.

```bash
cp firmware/riego_iot/secrets.example.h firmware/riego_iot/secrets.h
```

### B. Compilación y carga
Abra `firmware/riego_iot/riego_iot.ino` en Arduino IDE, seleccione **ESP32C3 Dev Module** y el puerto, y cargue el programa. Con `arduino-cli`:

```bash
arduino-cli compile --fqbn esp32:esp32:esp32c3:CDCOnBoot=cdc firmware/riego_iot
arduino-cli upload  --fqbn esp32:esp32:esp32c3:CDCOnBoot=cdc -p /dev/ttyACM0 firmware/riego_iot
arduino-cli monitor -p /dev/ttyACM0 -c baudrate=115200
```

El monitor de Arduino reinicia la placa al abrir el puerto; para conectarse sin reiniciarla y para los comandos de la consola serie, ver [`docs/GUIA_USO.md`](docs/GUIA_USO.md).

### C. ThingsBoard
Paso a paso en [`thingsboard/CONFIGURACION.md`](thingsboard/CONFIGURACION.md). En resumen:

1. Importe el perfil de dispositivo (`device_profile.json`) y cree el dispositivo con ese perfil; copie su *access token* en `secrets.h`.
2. Cree las cuatro reglas de alarma en **Alarms → Alarm rules** (la exportación de referencia es `alarm_rules.json`).
3. En los atributos de servidor del dispositivo, agregue `inactivityTimeout` = `60000` (ms) para la alarma de nodo sin conexión.
4. Importe el dashboard (`dashboard.json`) y asigne el dispositivo a su alias.
5. Publique cada 5 s fuera de la demostración: el plan gratuito admite 1 millón de puntos al mes, y con 1 s se agota en unos 4 días.

### D. Prueba de resiliencia
Con el sistema publicando, desconecte el AP durante 30 s. La tarea A mantiene su periodo, la bomba sigue respondiendo y, al volver la red, el dispositivo se reconecta y envía las muestras respaldadas con su marca de tiempo. Resultados medidos en P-06 y P-07 ([`docs/RESULTADOS_PRUEBAS.md`](docs/RESULTADOS_PRUEBAS.md)).

## 6. Entregables

| Entregable | Fecha | Ubicación |
| --- | --- | --- |
| E1: Propuesta y diseño de arquitectura | 23–28 nov. | [`docs/PROPUESTA.md`](docs/PROPUESTA.md) |
| E2: Demostración técnica | 30 nov.–5 dic. | [`firmware/`](firmware/), [`thingsboard/`](thingsboard/), [`mediciones/`](mediciones/) |
| E3: Artículo IEEE | 7–10 dic. | [`articulo/`](articulo/) |

## 7. Documentación

* **Propuesta (E1):** [`docs/PROPUESTA.md`](docs/PROPUESTA.md).
* **Guía de uso** (modos, dashboard, alarmas, consola serie): [`docs/GUIA_USO.md`](docs/GUIA_USO.md).
* **Resultados de las pruebas:** [`docs/RESULTADOS_PRUEBAS.md`](docs/RESULTADOS_PRUEBAS.md).
* **Conexiones del montaje:** [`hardware/README.md`](hardware/README.md).
* **Configuración de ThingsBoard:** [`thingsboard/CONFIGURACION.md`](thingsboard/CONFIGURACION.md).
* **Mediciones y scripts:** [`mediciones/README.md`](mediciones/README.md).
* **Simulación:** [`simulacion/wokwi/README.md`](simulacion/wokwi/README.md).
* **Bitácora de trabajo:** [`docs/BITACORA.md`](docs/BITACORA.md).

## 8. Declaración de uso de Inteligencia Artificial

De acuerdo con la normativa del curso, se declara el uso de herramientas de Inteligencia Artificial Generativa durante el desarrollo del proyecto:

* **Modelos empleados:** Claude (Anthropic).
* **Alcance de la asistencia:**
  * Revisión técnica de la propuesta inicial frente al instructivo y a las especificaciones del profesor.
  * Verificación de la plataforma de hardware (Arduino Uno R3 frente a ESP32-C3) y análisis del impacto del cambio de placa.
  * Elaboración de una guía técnica de conceptos: FreeRTOS, sincronización, MQTT, ThingsBoard y tolerancia a fallos.
  * Redacción y estructuración de la propuesta del E1 y elaboración de sus diagramas en Mermaid: casos de uso, secuencia, BDD, IBD, arquitectura FreeRTOS, máquina de estados y prototipo del dashboard.
  * Estructura del repositorio y redacción de este README.
  * Revisión técnica del repositorio: análisis de planificabilidad por tiempo de respuesta, presupuesto de la cuota de ThingsBoard, tamaño del buffer MQTT, reenvío de muestras al detectar cortes y efecto de las escrituras en flash sobre la tarea crítica.
  * Apoyo en la puesta en marcha y las pruebas del montaje físico: diagnóstico del cableado, ejecución y análisis de las pruebas P-01 a P-08, corrección de fallas del firmware (lectura del DHT, reenvío del respaldo, comando `tareas`) y de los scripts de medición, y redacción de la guía de uso y de los resultados.
