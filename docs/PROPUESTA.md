# E1: Propuesta y diseño de arquitectura

## Sistema de riego inteligente IoT con FreeRTOS y ThingsBoard

**Institución:** Instituto Tecnológico de Costa Rica · Escuela de Ingeniería Electrónica
**Curso:** EL5841 Taller de Sistemas Embebidos · II Semestre 2026
**Proyecto:** III Proyecto: Sistemas Embebidos para aplicaciones *Edge to Cloud*
**Profesor:** Ing. Johan Carvajal-Godínez
**Integrantes:** Luis Diego García Rojas · José Eduardo Tencio Solano

### Resumen

Se propone un sistema de riego para huertas pequeñas del Pacífico Norte de Costa Rica, alineado con la meta 6.4 de los ODS (uso eficiente del agua). Una ESP32-C3 con FreeRTOS mide la humedad del suelo y la temperatura, decide localmente cuándo regar y verifica que la bomba realmente funcione. La telemetría se publica por MQTT en ThingsBoard, que muestra los datos, genera alarmas y envía comandos RPC al dispositivo. El firmware tiene cinco tareas con prioridades distintas, comunicadas por colas y protegidas con mutex. Si la red cae, el riego y el muestreo continúan, los datos se respaldan en memoria y el sistema se reconecta solo.

### Contenido

1. [Problema e impacto (ODS)](#1-problema-e-impacto-ods)
2. [Objetivos](#2-objetivos)
3. [Requerimientos y matriz de trazabilidad](#3-requerimientos-y-matriz-de-trazabilidad)
4. [Modelado del comportamiento](#4-modelado-del-comportamiento)
5. [Plataforma y hardware](#5-plataforma-y-hardware)
6. [Modelado estructural (SysML)](#6-modelado-estructural-sysml)
7. [Arquitectura de software en FreeRTOS](#7-arquitectura-de-software-en-freertos)
8. [Comunicación y tolerancia a fallos de red](#8-comunicación-y-tolerancia-a-fallos-de-red)
9. [Integración con ThingsBoard](#9-integración-con-thingsboard)
10. [Plan de pruebas y métricas](#10-plan-de-pruebas-y-métricas)
11. [Riesgos](#11-riesgos)
12. [Repositorio](#12-repositorio)
13. [Cronograma](#13-cronograma)
14. [Cumplimiento del instructivo](#14-cumplimiento-del-instructivo)
15. [Referencias](#15-referencias)

---

## 1. Problema e impacto (ODS)

### 1.1 Contexto

- El sector agropecuario, incluido el riego, es el mayor usuario de los usos consuntivos del agua en Costa Rica, con cerca del 65 % de las extracciones [1]; otras estimaciones lo ubican en 68,6 % [2].
- El corredor seco centroamericano incluye la península de Nicoya y el Pacífico noroccidental de Costa Rica. Allí la lluvia es prácticamente nula en la época seca y el riego a pequeña escala es decisivo para producir [3]. En el país la época seca va de diciembre a mayo [2].
- Las huertas pequeñas suelen regarse con temporizador o a criterio del productor, sin medir la humedad del suelo. Se aplica agua cuando el suelo ya está húmedo o se deja de regar cuando nadie está presente.

### 1.2 Población objetivo

Pequeños productores y huertas familiares o comunitarias de Nicoya, Santa Cruz y Carrillo (Guanacaste) con acceso a Wi-Fi o a red celular.

### 1.3 Alineación con el ODS 6, meta 6.4

La meta 6.4 busca aumentar la eficiencia en el uso del agua (indicador 6.4.1) [4].

| Función | Mecanismo | Efecto sobre la meta 6.4 |
| --- | --- | --- |
| Regar solo cuando hace falta | Control por umbral con histéresis, decidido en el dispositivo | Menos agua por unidad producida |
| Ajuste remoto | Umbral y modo modificables por RPC | Adaptar el riego al cultivo y la época sin ir a la finca |
| Detección de fallas | Verificación real de la bomba y alarma | Evitar pérdidas de agua o de cosecha |
| Historial | Series de tiempo en ThingsBoard | Datos para planificar el consumo |
| Operación sin Internet | Decisión local y respaldo de datos | Funciona con la conectividad intermitente de zonas rurales |

## 2. Objetivos

**General.** Desarrollar un sistema de riego *Edge to Cloud* con una ESP32-C3 gobernada por FreeRTOS e integrada con ThingsBoard, que reduzca el uso de agua en huertas pequeñas del Pacífico Norte.

**Específicos.**

1. Justificar el problema del riego ineficiente en el corredor seco y vincularlo con la meta 6.4 de los ODS.
2. Diseñar una arquitectura de cinco tareas en FreeRTOS, con colas, mutex y semáforos, que mantenga el periodo del muestreo durante la actividad de red.
3. Transmitir telemetría JSON por MQTT a ThingsBoard con latencia baja.
4. Construir un panel en ThingsBoard con visualización en tiempo real, alarmas y comandos RPC hacia la ESP32-C3.
5. Medir el jitter del muestreo, la latencia RPC y el tiempo de reconexión ante cortes de red de 30 s.

## 3. Requerimientos y matriz de trazabilidad

Cada requerimiento indica su origen, el elemento de diseño que lo cumple y la prueba que lo verifica ([sección 10](#10-plan-de-pruebas-y-métricas)).

### 3.1 Requerimientos funcionales

| ID | Requerimiento | Origen | Diseño | Prueba |
| --- | --- | --- | --- | --- |
| RF-01 | Medir la humedad del suelo cada 1 s (0–100 %, resolución 1 %) | Instr. 3.A | Tarea A, ADC1 (GPIO0) | P-01 |
| RF-02 | Medir temperatura (±2 °C) y humedad del aire (±5 %) cada 2 s | Instr. 3.A | Tarea A, DHT11 (GPIO10) | P-01 |
| RF-03 | Regar si la humedad baja del umbral; detener al superar umbral + 5 % | ODS 6.4 | Tarea B | P-02 |
| RF-04 | Verificar el estado real del actuador; reportar falla si difiere de la orden por más de 3 s | Instr. 3.A | LDR (GPIO1) y tarea B | P-03 |
| RF-05 | Alternar modo manual/automático con un botón local | Grupo | ISR, semáforo y tarea E | P-04 |
| RF-06 | Publicar telemetría JSON por MQTT con periodo configurable (1 s en la demostración) | Instr. 3.C | Tarea C | P-05 |
| RF-07 | Ejecutar y responder comandos RPC de bomba, modo y umbral | Instr. 3.C | Tarea C → `qComandos` → B | P-05 |
| RF-08 | Generar alarmas de suelo crítico, estrés térmico y falla de actuador | Instr. 3.C | Reglas de alarma de ThingsBoard (*Alarm rules*) | P-02, P-03 |
| RF-09 | Respaldar la telemetría sin red y reenviarla con su marca de tiempo | Instr. 3.B | Tarea D, buffer circular | P-06 |
| RF-10 | Mostrar estado, historial y alarmas en tiempo real | Instr. 2 | Dashboard | P-05 |
| RF-11 | Conservar el umbral ante un reinicio | Grupo | Tarea B, memoria NVS | P-04 |

### 3.2 Requerimientos no funcionales

| ID | Requerimiento | Origen | Diseño | Prueba |
| --- | --- | --- | --- | --- |
| RNF-01 | Jitter de activación de la tarea A ≤ 5 ms, con y sin carga de red | Instr. 3.B | `vTaskDelayUntil`, prioridad máxima | P-01, P-06 |
| RNF-02 | Latencia RPC < 1 s (percentil 95) | Rúbrica E2 | `mqtt.loop()` cada 100 ms | P-05 |
| RNF-03 | Reconexión automática ≤ 15 s tras volver el AP, sin reinicio | Instr. 3.B, E2 | Máquina de estados de C | P-06 |
| RNF-04 | Cero muestras perdidas en un corte de 30 s; autonomía del respaldo ≥ 120 s | Grupo | Tarea D, colas dimensionadas | P-06, P-07 |
| RNF-05 | Sin esperas indefinidas; bloqueo de la tarea C ≤ 3 s por intento | Instr. 3.B | `setSocketTimeout(2)` | P-06 |
| RNF-06 | Uso de pila ≤ 75 % por tarea; heap libre > 50 KB | Robustez | Medición de *high water mark* | P-08 |
| RNF-07 | Credenciales fuera del repositorio | Seguridad | `secrets.h` en `.gitignore` | Revisión |

## 4. Modelado del comportamiento

### 4.1 Casos de uso

```mermaid
flowchart LR
    OR(["👤 Operador remoto"])
    OL(["👤 Operador local"])
    TB(["«actor» ThingsBoard"])
    EN(["«actor» Entorno"])
    RED(["«actor» Red Wi-Fi"])

    subgraph S["Sistema de riego inteligente"]
        UC1(["UC-01 Monitorear el cultivo"])
        UC2(["UC-02 Ajustar umbral y modo"])
        UC3(["UC-03 Accionar la bomba a distancia"])
        UC4(["UC-04 Atender alarmas"])
        UC5(["UC-05 Cambiar a modo manual en sitio"])
        UC6(["UC-06 Regar automáticamente"])
        UC7(["UC-07 Respaldar y reenviar datos"])
    end

    OR --- UC1
    OR --- UC2
    OR --- UC3
    OR --- UC4
    OL --- UC5
    UC1 --- TB
    UC4 --- TB
    UC6 --- EN
    UC7 --- RED
```

| ID | Caso de uso | Actor | Resultado |
| --- | --- | --- | --- |
| UC-01 | Monitorear el cultivo | Operador remoto | Ve humedad, temperatura, estado real de la bomba e historial |
| UC-02 | Ajustar umbral y modo | Operador remoto | El dispositivo aplica el cambio en menos de 1 s y lo guarda |
| UC-03 | Accionar la bomba a distancia | Operador remoto | La bomba cambia en menos de 1 s y el panel muestra su estado real |
| UC-04 | Atender alarmas | Operador remoto | Revisa y reconoce la alarma en el panel |
| UC-05 | Cambiar a modo manual en sitio | Operador local | El botón alterna entre modo manual y automático |
| UC-06 | Regar automáticamente | Entorno | La bomba se enciende cuando el suelo se seca |
| UC-07 | Respaldar y reenviar datos | Red Wi-Fi | Ninguna muestra se pierde durante un corte |

### 4.2 Concepto de operaciones (ConOps)

```mermaid
flowchart LR
    S["Sensores<br/>DHT11<br/>Potenciómetro"] -- "1 s / 2 s" --> M["ESP32-C3<br/>FreeRTOS: 5 tareas<br/>decisión local"]
    M -- "MQTT" --> T["ThingsBoard<br/>panel, alarmas, RPC"]
    T -- "RPC" --> M
    M -- "orden" --> P["Bomba<br/>LED + LDR"]
    P -- "estado real" --> M
    B["Botón<br/>interrupción"] --> M
    T <--> O["Operador<br/>navegador web"]
```

1. **Adquisición.** La tarea A lee el potenciómetro cada 1 s y el DHT11 cada 2 s, filtra las lecturas y envía una estructura `Muestra` a las tareas B y C por colas.
2. **Decisión local.** La tarea B compara la humedad con el umbral y acciona la bomba. Luego lee la LDR para confirmar que la bomba encendió; si orden y estado difieren por más de 3 s, marca `fallaBomba`.
3. **Transporte.** La tarea C convierte la muestra a JSON y la publica por MQTT sobre Wi-Fi.
4. **Nube.** ThingsBoard guarda la serie de tiempo, actualiza el panel y evalúa las reglas de alarma.
5. **Comando.** El operador acciona un widget; ThingsBoard envía un RPC, la tarea C lo convierte en un `Comando`, lo encola para B y responde al servidor. B lo ejecuta en menos de 100 ms.
6. **Corte de red.** A y B continúan. C envía las muestras a la tarea D, que las guarda en un buffer circular. El LED de estado parpadea.
7. **Recuperación.** El controlador Wi-Fi se reconecta solo; C reconecta MQTT, se suscribe de nuevo a RPC y envía el respaldo con sus marcas de tiempo.

```mermaid
sequenceDiagram
    participant S as Sensores
    participant A as Tarea A
    participant B as Tarea B
    participant C as Tarea C
    participant D as Tarea D
    participant T as ThingsBoard
    participant O as Operador

    Note over S,O: Operación normal
    S->>A: ADC + DHT11
    A->>B: qSensores
    A->>C: qTelemetria
    B->>B: control + LDR
    C->>T: PUBLISH telemetry
    T->>O: panel y alarmas

    Note over S,O: Comando remoto
    O->>T: setBomba(true)
    T->>C: rpc/request/42
    C->>B: qComandos
    C->>T: rpc/response/42
    B->>B: acciona la bomba

    Note over S,O: Corte de red
    A->>C: qTelemetria (cada 1 s)
    C->>D: qRespaldo
    D->>D: buffer (mtxBuffer)

    Note over S,O: Red restablecida
    C->>T: CONNECT + SUBSCRIBE
    C->>T: lotes con marca de tiempo
```

## 5. Plataforma y hardware

### 5.1 Plataforma: ESP32-C3 Super Mini

La ESP32-C3 pertenece a la familia ESP32 y usa el mismo FreeRTOS de ESP-IDF, la misma API de tareas, colas y mutex, y las mismas bibliotecas Wi-Fi y MQTT que la ESP32 clásica. El instructivo indica una ESP32 de doble núcleo Xtensa LX6; la diferencia principal de la C3 es que tiene un solo núcleo, así que la pila de red y las tareas de la aplicación comparten el procesador. Por eso el determinismo de la tarea A depende únicamente de las prioridades del planificador, que es el mecanismo que evalúa el proyecto ([sección 7.5](#75-efecto-del-núcleo-único)).

| Característica | ESP32-C3 Super Mini | Consecuencia en el diseño |
| --- | --- | --- |
| CPU | 1 núcleo RISC-V de 32 bits, 160 MHz | Capacidad de sobra; la red comparte el núcleo |
| Memoria | ~400 KB de SRAM, 4 MB de flash | Suficiente para 5 tareas, colas y respaldo de 120 muestras |
| Conectividad | Wi-Fi 802.11 b/g/n (2,4 GHz), BLE 5 | La red de la demostración debe ser de 2,4 GHz |
| RTOS | FreeRTOS de ESP-IDF, tick de 1 ms | Pilas indicadas en bytes |
| E/S | 11 GPIO; ADC1 en GPIO0–4; el ADC2 no funciona con Wi-Fi; con la atenuación máxima el ADC mide hasta unos 2,5 V | Entradas analógicas en GPIO0 y GPIO1; extremos del potenciómetro calibrados con `analogReadMilliVolts()` |
| Pines especiales | GPIO2, 8 y 9 de arranque; LED en GPIO8 (activo en bajo); botón BOOT en GPIO9 | Sin cargas externas en esos pines; GPIO8 indica el estado de red |
| USB | USB-Serial/JTAG nativo | Opción "USB CDC On Boot" activa |
| Lógica | 3,3 V | Sensores alimentados a 3,3 V |

### 5.2 Componentes y conexiones

La humedad del suelo se emula con un potenciómetro, como permite el instructivo, para forzar en la demostración la condición de suelo seco.

| Componente | Función | Pin | Tipo |
| --- | --- | --- | --- |
| ESP32-C3 Super Mini | Controlador, Wi-Fi, FreeRTOS | — | Real |
| DHT11 | Temperatura y humedad del aire (variable 1) | GPIO10 | Real |
| Potenciómetro 10 kΩ | Humedad del suelo (variable 2) | GPIO0 | Emulado |
| LED + 220 Ω | Bomba de riego (actuador) | GPIO7 | Emulado |
| LDR + 10 kΩ frente al LED | Retroalimentación del estado real de la bomba | GPIO1 | Real |
| Pulsador (`INPUT_PULLUP`) | Modo manual local por interrupción | GPIO6 | Real |
| LED integrado | Estado de red (fijo: conectado; parpadeo: sin red) | GPIO8 | Real |
| Protoboard, cables, USB-C | Montaje y alimentación | — | Real |

La LDR mide el *efecto* del actuador, no la orden: si el LED se daña o se desconecta, la lectura no coincide con la orden y se genera la alarma de falla.

El montaje físico usa un DHT11 (0–50 °C, ±2 °C; 20–90 % de humedad, ±5 %), y RF-02 se ajustó a esa exactitud. La simulación en Wokwi conserva el DHT22. Las conexiones detalladas del montaje están en [`hardware/README.md`](../hardware/README.md).

**Costo.** La placa es de un integrante. El resto de los componentes cuesta entre ₡7 000 y ₡12 000 en precios de referencia. ThingsBoard Cloud se usa en su plan gratuito.

## 6. Modelado estructural (SysML)

### 6.1 Diagrama de definición de bloques (BDD)

Descomposición física del sistema. El rombo relleno indica composición.

```mermaid
classDiagram
    direction TB
    class SistemaRiego {
        <<block>>
        umbral : 5–90 %
        periodo : 1 s
    }
    class NodoEdge {
        <<block>>
        alimentacion : USB 5 V
    }
    class RedWiFi {
        <<block>>
        banda : 2,4 GHz
        cifrado : WPA2
    }
    class ThingsBoard {
        <<block>>
        protocolo : MQTT 1883
        plan : Cloud Free
    }
    class Potenciometro {
        <<block>>
        R : 10 kOhm
        salida : 0–3,3 V
    }
    class DHT11 {
        <<block>>
        T : 0–50 °C
        precision : 2 °C
    }
    class Bomba {
        <<block>>
        tipo : LED + 220 Ohm
        salida : GPIO7
    }
    class ESP32C3 {
        <<block>>
        cpu : RISC-V 160 MHz
        sram : 400 KB
    }
    class SensorEstadoLDR {
        <<block>>
        divisor : LDR + 10 kOhm
    }
    class Boton {
        <<block>>
        entrada : INPUT_PULLUP
    }
    class LEDEstadoRed {
        <<block>>
        pin : GPIO8 activo bajo
    }
    class Dashboard {
        <<block>>
        widgets : 6
    }
    class MotorReglas {
        <<block>>
        alarmas : 4
    }
    SistemaRiego "1" *-- "1" NodoEdge
    SistemaRiego "1" *-- "1" RedWiFi
    SistemaRiego "1" *-- "1" ThingsBoard
    NodoEdge *-- Potenciometro
    NodoEdge *-- DHT11
    NodoEdge *-- Bomba
    NodoEdge *-- ESP32C3
    NodoEdge *-- SensorEstadoLDR
    NodoEdge *-- Boton
    NodoEdge *-- LEDEstadoRed
    ThingsBoard *-- Dashboard
    ThingsBoard *-- MotorReglas
```

Descomposición lógica del firmware:

```mermaid
classDiagram
    direction TB
    class ESP32C3 {
        <<block>>
        nucleo : único RISC-V
    }
    class Firmware {
        <<block>>
        rtos : FreeRTOS ESP-IDF
        colas : 4
        mutex : 3
        semaforos : 1
    }
    class TareaA_Sensores {
        <<block>>
        prioridad : 5
        periodo : 1 s
        pila : 3072 B
    }
    class TareaB_Control {
        <<block>>
        prioridad : 4
        ciclo : 100 ms
        pila : 3072 B
    }
    class TareaE_Boton {
        <<block>>
        prioridad : 3
        activacion : evento ISR
        pila : 2048 B
    }
    class TareaD_Respaldo {
        <<block>>
        prioridad : 2
        activacion : evento
        pila : 2048 B
    }
    class TareaC_Comunicacion {
        <<block>>
        prioridad : 1
        ciclo : 100 ms
        pila : 8192 B
    }
    ESP32C3 *-- Firmware
    Firmware *-- TareaA_Sensores
    Firmware *-- TareaB_Control
    Firmware *-- TareaE_Boton
    Firmware *-- TareaD_Respaldo
    Firmware *-- TareaC_Comunicacion
```

### 6.2 Diagrama de bloques internos (IBD)

Partes del nodo *edge*, puertos de la ESP32-C3 y lo que fluye por cada conexión.

```mermaid
flowchart LR
    subgraph NE["ibd [Bloque] NodoEdge"]
        POT["pot: Potenciómetro"]
        DHT["dht: DHT11"]
        BTN["btn: Pulsador"]
        BOM["bomba: LED 220 Ω"]
        LDR["ldr: LDR + 10 kΩ"]
        LED["led: LED integrado"]
        subgraph MCU["esp: ESP32C3"]
            P0["GPIO0"]
            P10["GPIO10"]
            P6["GPIO6"]
            P7["GPIO7"]
            P1["GPIO1"]
            P8["GPIO8"]
            PU["USB"]
            PA["antena"]
        end
    end
    FTE["Fuente USB 5 V / PC"]
    AP["AP / hotspot 2,4 GHz"]
    TBC["ThingsBoard Cloud"]

    POT -->|"V analógica 0–3,3 V"| P0
    DHT <-->|"trama de 1 hilo, 40 bits"| P10
    BTN -->|"flanco de bajada"| P6
    P7 -->|"orden ON/OFF 3,3 V"| BOM
    LDR -->|"V analógica (luz)"| P1
    BOM -.->|"luz"| LDR
    P8 -->|"estado de red"| LED
    FTE -->|"5 V + Serial CDC"| PU
    PA <-->|"MQTT/JSON, TCP/IP, 802.11n"| AP
    AP <-->|"Internet"| TBC
```

## 7. Arquitectura de software en FreeRTOS

### 7.1 Tareas

| Tarea | Prio. | Activación | Función | WCET | Pila |
| --- | --- | --- | --- | --- | --- |
| A · Sensores | 5 | Periódica, 1 s | Lee ADC (1 s) y DHT11 (2 s), filtra y envía a colas. No imprime ni toma mutex | 6 ms con DHT; 1 ms sin DHT | 3072 B |
| B · Control | 4 | Comando o *timeout* de 100 ms | Control con histéresis, ejecución de comandos, verificación con LDR, detección de falla, umbral en NVS | < 1 ms | 3072 B |
| E · Botón | 3 | Semáforo desde la ISR | Antirrebote de 200 ms y envío de comando a B | < 0,1 ms | 2048 B |
| D · Respaldo | 2 | Muestra en `qRespaldo` | Almacena muestras en el buffer circular | < 0,1 ms | 2048 B |
| C · Comunicación | 1 | Ciclo de 100 ms | Máquina de estados Wi-Fi/MQTT, publicación, RPC, envío del respaldo, LED de red | 20 ms por publicación; espera de red ≤ 2 s | 8192 B |

Las pilas se expresan en bytes, como en ESP-IDF, y se ajustarán con `uxTaskGetStackHighWaterMark()`. La tarea `loopTask` de Arduino se elimina al final de `setup()`.

### 7.2 Canales de comunicación y recursos compartidos

| Canal | Tipo | Origen → destino | Capacidad | Uso |
| --- | --- | --- | --- | --- |
| `qSensores` | Cola de 1 elemento (`xQueueOverwrite`) | A → B | 1 × 24 B | B usa solo la muestra más reciente |
| `qTelemetria` | Cola | A → C | 20 × 24 B | Absorbe hasta 20 s de bloqueo de C |
| `qComandos` | Cola | C, E → B | 10 × 8 B | RPC y botón; B es el único dueño del actuador |
| `qRespaldo` | Cola | C → D | 20 × 24 B | Muestras no publicadas |
| `semBoton` | Semáforo binario | ISR → E | — | Procesamiento diferido de la interrupción |

| Mutex | Recurso | Usuarios | Motivo |
| --- | --- | --- | --- |
| `mtxConfig` | Umbral, modo y orden de la bomba | B escribe; C lee | Lectura consistente de varios campos |
| `mtxBuffer` | Buffer circular e índices | D escribe; C lee y vacía | Evitar corrupción del buffer |
| `mtxSerial` | Puerto serie | B, C, D, E | Mensajes sin mezclarse |

```c
typedef struct {          // 24 B
    uint64_t tsMs;        // marca de tiempo epoch en ms (0 sin NTP)
    float    temp;        // °C
    float    hAire;       // %
    uint8_t  hSuelo;      // %
    uint8_t  flags;       // bit0: lectura del DHT válida
} Muestra;

typedef struct {          // 8 B
    uint8_t  tipo;        // SET_BOMBA, SET_MODO, SET_UMBRAL, TOGGLE_MANUAL
    int32_t  valor;
} Comando;
```

**Reglas contra condiciones de carrera, inversión de prioridades e interbloqueos:**

1. Los recursos se protegen con mutex, que en FreeRTOS aplican herencia de prioridad.
2. Orden global de bloqueo: `mtxConfig` → `mtxBuffer` → `mtxSerial`.
3. Secciones críticas cortas: nunca se publica por MQTT con un mutex tomado. C copia el buffer a memoria local y lo libera antes de publicar.
4. Todo `xSemaphoreTake` tiene un tiempo de espera finito y su fallo se registra.
5. Un solo dueño por recurso: la red solo se usa desde C y el actuador solo desde B.

### 7.3 Diagrama de arquitectura

```mermaid
flowchart LR
    SEN["Sensores<br/>ADC, DHT11"] --> A["A · Sensores<br/>prio 5 · T = 1 s<br/>WCET 6 ms · pila 3 KB"]
    A -- "qSensores<br/>1 × 24 B, overwrite" --> B["B · Control<br/>prio 4 · 100 ms / evento<br/>WCET < 1 ms · pila 3 KB"]
    A -- "qTelemetria<br/>20 × 24 B" --> C["C · Comunicación<br/>prio 1 · 100 ms<br/>WCET 20 ms · pila 8 KB"]
    C -- "qComandos<br/>10 × 8 B" --> B
    ISR(["ISR GPIO6"]) -. "semBoton (binario)" .-> E["E · Botón<br/>prio 3 · evento<br/>WCET < 0,1 ms · pila 2 KB"]
    E -- "qComandos" --> B
    C -- "qRespaldo<br/>20 × 24 B" --> D["D · Respaldo<br/>prio 2 · evento<br/>WCET < 0,1 ms · pila 2 KB"]
    B <--> ACT["Bomba (GPIO7)<br/>+ LDR (GPIO1)"]
    C <-->|"Wi-Fi/MQTT"| TB["ThingsBoard"]
    B -.-|mtxConfig| CFG[("cfg: umbral, modo, bomba<br/>B escribe · C lee")]
    D -.-|mtxBuffer| BUF[("Buffer circular 120 × 24 B<br/>D escribe · C lee")]
    C -.-|mtxBuffer| BUF
```

### 7.4 Asignación de prioridades y planificabilidad

- **A (5):** tarea crítica; su periodo debe cumplirse siempre.
- **B (4):** responde a datos y comandos; esperar en `qComandos` con 100 ms de límite da respuesta inmediata al RPC y un ciclo de control fijo.
- **E (3):** atención diferida de la interrupción; corta y esporádica.
- **D (2):** solo trabaja sin red y no tiene plazo estricto.
- **C (1):** la más lenta e impredecible; con la menor prioridad, sus esperas no afectan a las demás.

Las prioridades se asignan por criticidad y no por periodo: A tiene el periodo más largo y la prioridad más alta. Por eso no aplica la cota de Liu y Layland, que supone prioridades *rate monotonic* (menor periodo, mayor prioridad). La planificabilidad se verifica con el análisis de tiempo de respuesta, válido para cualquier asignación de prioridades fijas:

$$R_i = C_i + \sum_{j \in hp(i)} \left\lceil \frac{R_i}{T_j} \right\rceil C_j$$

donde $C_i$ es el WCET estimado, $T_j$ el periodo (o tiempo mínimo entre activaciones) y $hp(i)$ las tareas de mayor prioridad que $i$.

| Tarea | $C$ (ms) | $T = D$ (ms) | $R$ (ms) | ¿$R \le D$? |
| --- | --- | --- | --- | --- |
| A · Sensores | 6 | 1000 | 6 | Sí |
| B · Control | 1 | 100 | 7 | Sí |
| E · Botón | 0,1 | 200 (antirrebote) | 7,1 | Sí |
| D · Respaldo | 0,1 | 1000 | 7,2 | Sí |
| C · Comunicación | 20 | 100 | 27,2 | Sí |

La utilización total es $U \approx 6/1000 + 1/100 + 0{,}1/200 + 0{,}1/1000 + 20/100 \approx 0{,}22$. El análisis no incluye las tareas internas de Wi-Fi y TCP/IP, que tienen mayor prioridad; su efecto se mide en las pruebas P-01 y P-06 ([sección 7.5](#75-efecto-del-núcleo-único)).

### 7.5 Efecto del núcleo único

Las tareas internas de Wi-Fi y TCP/IP corren en el mismo núcleo con prioridad mayor que la de la aplicación y pueden retrasar brevemente a la tarea A. Se estima un efecto de décimas de milisegundo, inferior al límite de 5 ms del RNF-01. Se medirá en las pruebas P-01 y P-06.

**Resultado de las mediciones** ([`RESULTADOS_PRUEBAS.md`](RESULTADOS_PRUEBAS.md)): con la red estable, el jitter máximo de A fue 0,94 ms en P-01 y 2,2 ms en una hora de operación (P-08). Durante los cortes de red (P-06), 2 de 887 activaciones se retrasaron 30,7 ms y 7,8 ms al procesarse la desconexión o la reconexión del Wi-Fi; queda documentado como limitación. El tiempo de respuesta medido de A en los ciclos con DHT es de ~25 ms, pero 20 ms corresponden a la señal de inicio del DHT11, durante la cual A está bloqueada y no ocupa el procesador; su cómputo sigue dentro de los 6 ms del análisis.

Las escrituras en la flash (NVS) también afectan a A: mientras se escribe, la caché de la flash se desactiva y, con un solo núcleo, ninguna tarea puede ejecutarse. Como el deslizador de ThingsBoard puede enviar varios `setUmbral` seguidos mientras se arrastra, B guarda el umbral en NVS solo cuando lleva 3 s sin cambiar.

## 8. Comunicación y tolerancia a fallos de red

### 8.1 Protocolo

Se usa MQTT sobre TCP (puerto 1883) con cargas JSON. Frente a HTTP, MQTT mantiene una conexión persistente con encabezados de 2 bytes. Eso permite recibir comandos RPC al instante, sin consultar periódicamente al servidor, y reduce el tráfico y la energía por mensaje.

### 8.2 Reconexión asíncrona

```mermaid
stateDiagram-v2
    direction LR
    [*] --> SIN_WIFI
    SIN_WIFI --> SIN_MQTT: WiFi.status() == WL_CONNECTED
    SIN_MQTT --> SIN_MQTT: reintento cada 5 s
    SIN_MQTT --> CONECTADO: connect() correcto
    CONECTADO --> SIN_MQTT: se cae MQTT
    CONECTADO --> SIN_WIFI: se cae Wi-Fi
```

1. C avanza un paso de la máquina de estados en cada ciclo de 100 ms; no hay bucles `while(!connected)`.
2. `WiFi.begin()` se llama una vez con `WiFi.setAutoReconnect(true)`; el controlador Wi-Fi reconecta solo y C consulta `WiFi.status()`. Como respaldo, si pasan más de 15 s sin Wi-Fi, C llama una vez a `WiFi.disconnect()` y `WiFi.begin()`, ambas sin espera.
3. Con Wi-Fi y sin MQTT, C intenta `connect()` cada 5 s con `setSocketTimeout(2)`. La dirección IP del servidor se resuelve una vez y se reutiliza, para que la consulta DNS no alargue cada intento. Cada intento solo detiene a C; su duración real se mide en P-06 contra el límite de 3 s del RNF-05. Al conectar, C se suscribe a RPC y envía el respaldo.
4. A envía a las colas sin espera (`xQueueSend(..., 0)`). `qTelemetria` absorbe el peor bloqueo de C.
5. Sin conexión, C envía las muestras a D, que las guarda en un buffer circular de 120 posiciones (2 min a 1 Hz). Si se llena, se reemplaza la muestra más antigua y se cuenta la pérdida.
6. Entre el corte real y su detección pasan algunos segundos en los que `publish()` puede devolver éxito sin que los datos lleguen. Por eso C conserva una copia de las últimas 15 muestras publicadas y, al detectar la caída, las pasa a D junto con las nuevas. ThingsBoard guarda un valor por clave y marca de tiempo, así que una muestra reenviada sobrescribe a la original en vez de duplicarse (se verifica en P-06).
7. Al reconectar, C envía el respaldo en lotes de hasta 10 muestras con formato `[{"ts":...,"values":{...}}]`. El buffer de PubSubClient se amplía con `mqtt.setBufferSize(4096)`, porque cada muestra con marca de tiempo ocupa entre 120 y 190 B y un lote de 10 no cabe en 1024 B.
8. La hora se obtiene por NTP al conectar. Una vez sincronizada, todas las publicaciones llevan `ts`, incluidas las normales; sin hora válida, las muestras se publican sin `ts`.

**Comportamiento esperado al desconectar el enrutador 30 s:** la tarea A mantiene su periodo, la bomba responde al potenciómetro y al botón, la conexión vuelve sola en 15 s o menos desde que regresa el AP y la gráfica de ThingsBoard no presenta huecos.

## 9. Integración con ThingsBoard

### 9.1 Telemetría

Usuario MQTT = *access token* del dispositivo. Los datos se separan según qué tan seguido cambian, para no agotar la cuota del plan gratuito: 1 millón de puntos al mes, donde cada par clave-valor cuenta como un punto [5]. Con las diez claves en cada mensaje a 1 s se gastarían unos 864 000 puntos por día.

| Clave | Tipo | Unidad | Origen | Envío |
| --- | --- | --- | --- | --- |
| `humedadSuelo` | entero | % | Tarea A (potenciómetro) | Telemetría periódica |
| `temperatura`, `humedadAire` | real | °C, % | Tarea A (DHT11) | Telemetría periódica |
| `bomba`, `bombaReal` | booleano | — | Orden de B y lectura de la LDR | Telemetría al cambiar y cada 60 s |
| `fallaBomba` | booleano | — | Detector de B | Telemetría al cambiar y cada 60 s |
| `modo`, `umbral` | texto, entero | —, % | Configuración de B | Atributo de cliente al cambiar |
| `rssi`, `pendientes` | entero | dBm, muestras | Tarea C y buffer de D | Atributo de cliente cada 60 s |

La telemetría se publica en `v1/devices/me/telemetry` y los atributos en `v1/devices/me/attributes`.

```json
{"ts":1764316800000,"values":{"humedadSuelo":42,"temperatura":27.4,"humedadAire":71.0}}
```

El periodo de publicación es configurable: 5 s durante el desarrollo (unos 52 000 puntos por día) y 1 s solo en la demostración y en las mediciones (unos 260 000 puntos por día). La placa no se deja publicando sin supervisión.

### 9.2 Comandos RPC

Las solicitudes llegan a `v1/devices/me/rpc/request/+` y se responden en `v1/devices/me/rpc/response/{id}` [6]. La función de recepción de MQTT valida el comando, lo encola en `qComandos` y responde; no acciona el actuador. Todos los métodos son de dos vías.

| Método | Parámetro | Widget | Efecto | Respuesta |
| --- | --- | --- | --- | --- |
| `setBomba` | booleano | Interruptor | Modo manual y bomba encendida o apagada | `{"bomba":true}` |
| `setModo` | `auto` / `manual` | Selector | Cambia el modo de control | `{"modo":"auto"}` |
| `setUmbral` | entero 5–90 | Deslizador | Cambia el umbral y lo guarda en NVS tras 3 s sin cambios | `{"umbral":40}` |
| `getEstado` | — | Inicialización de widgets | Devuelve el estado actual | bomba, modo, umbral |

### 9.3 Alarmas

Las reglas se definen en **Alarms → Alarm rules** de ThingsBoard 4.4 (exportadas en `thingsboard/alarm_rules.json`) y se evalúan sobre la telemetría y los atributos del dispositivo. La diferencia entre la condición de creación y la de limpieza evita que la alarma oscile.

| Alarma | Creación | Limpieza | Severidad |
| --- | --- | --- | --- |
| Suelo crítico | `humedadSuelo < 20` | `humedadSuelo > 30` | Crítica |
| Estrés térmico | `temperatura > tempMax` durante 10 s (`tempMax` configurable; 30 °C en la demostración) | `temperatura < tempMax - 2` | Mayor |
| Falla de actuador | `fallaBomba == true` | `fallaBomba == false` | Crítica |
| Nodo sin conexión | Dispositivo inactivo (`inactivityTimeout` = 60 s) | Dispositivo activo | Advertencia |

ThingsBoard marca un dispositivo como inactivo tras 10 min sin datos por defecto y lo revisa cada 60 s. Por eso se fija el atributo de servidor `inactivityTimeout` en 60 000 ms. Aun así, esta alarma no aparece durante el corte de 30 s de la demostración; se prueba con un corte más largo (P-07).

### 9.4 Prototipo del dashboard

Variables críticas: humedad del suelo (decide el riego), estado real de la bomba (detecta fallas), temperatura (estrés del cultivo) y conectividad del nodo.

```text
+------------------------------------------------------------------------+
|  Riego inteligente · Huerta 1                • En línea   RSSI -61 dBm |
+----------------------+----------------------+--------------------------+
|  Humedad del suelo   |  Temperatura         |  Bomba                   |
|      ( 42 % )        |     ( 27,4 °C )      |  Orden: ON   Real: ON  ● |
|   umbral 35 %        |  humedad aire 71 %   |  [■■ ] setBomba (RPC)    |
|                      |                      |  [auto|manual] setModo   |
+----------------------+----------------------+--------------------------+
|  Serie de tiempo (última hora)   — humedad del suelo   — temperatura   |
|  ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~ - - umbral - - - |
+-----------------------------------+------------------------------------+
|  Umbral de riego                  |  Alarmas activas                   |
|  [=====o---------------]  35 %    |  Suelo crítico   Crítica  14:32 [R]|
|  setUmbral (RPC) · 5–90 %         |  Estrés térmico  Mayor    13:05 [R]|
+-----------------------------------+------------------------------------+
```

## 10. Plan de pruebas y métricas

| Prueba | Verifica | Procedimiento | Aceptación |
| --- | --- | --- | --- |
| P-00 | Enlace Wi-Fi de la placa | 10 cortes de 30 s del AP a la distancia de la demostración | Reconexión en 10 de 10 casos, ≤ 15 s |
| P-01 | RF-01, RF-02, RNF-01 | Registro de `micros()` en cada activación de A durante 10 min, con y sin tráfico | Jitter máximo ≤ 5 ms |
| P-02 | RF-03, RF-08 | Bajar el potenciómetro bajo el umbral y bajo 20 % | Riego activo y alarma de suelo crítico |
| P-03 | RF-04, RF-08 | Tapar o desconectar el LED con la bomba encendida | Falla declarada entre 3 y 3,1 s (RF-04: diferencia de más de 3 s) y alarma |
| P-04 | RF-05, RF-11 | Presionar el botón; cambiar el umbral y reiniciar | Cambia el modo; el umbral se conserva |
| P-05 | RF-06, RF-07, RF-10, RNF-02 | 20 comandos RPC; comparar hora del servidor con el cambio en GPIO7 | Percentil 95 < 1 s |
| P-06 | RF-09, RNF-03 a RNF-05 | 10 cortes de 30 s | A sin cambios; reconexión ≤ 15 s; 0 pérdidas |
| P-07 | RNF-04 | Corte de 3 min | Solo se pierden las muestras que exceden el buffer, y se contabilizan |
| P-08 | RNF-06 | 1 h de operación continua | Pila ≤ 75 %, heap > 50 KB, sin reinicios |

**Métricas para el artículo (E3):** distribución del jitter de A con y sin red, WCET por tarea, latencia RPC (p50, p95, máximo), tiempo de reconexión, muestras perdidas por corte y uso de pila y heap. Los datos se guardan como `.csv` en [`mediciones/datos/`](../mediciones/datos/).

## 11. Riesgos

| Riesgo | Prob. | Impacto | Mitigación |
| --- | --- | --- | --- |
| Antena débil en algunas revisiones de la Super Mini [7] | Media | Alto | Prueba P-00; `WiFi.setTxPower(WIFI_POWER_8_5dBm)` después de `WiFi.begin()`; no soldar o retirar el pin 21 del conector, que queda junto al cristal; si persiste, ESP32 DevKit V1 con el mismo firmware |
| Red del laboratorio con puerto 1883 bloqueado o portal cautivo | Media | Alto | El nodo usa siempre la zona Wi-Fi de 2,4 GHz de un celular del equipo |
| Cuota del plan gratuito de ThingsBoard (1 M puntos/mes) | Media | Alto | Tres variables periódicas, estados al cambiar y configuración como atributos ([sección 9.1](#91-telemetría)); 5 s durante el desarrollo; no dejar la placa publicando sin supervisión |
| Falsas fallas de la bomba por la luz ambiente sobre la LDR | Media | Medio | Cubrir el LED y la LDR con un tubo opaco y calibrar el umbral de la LDR en el laboratorio |
| Retraso de A por la pila Wi-Fi (núcleo único) | Baja | Medio | A con la prioridad más alta; medición en P-01 y P-06 |
| Lectura inválida del DHT11 | Media | Bajo | Marcar la muestra y conservar el último valor válido; lectura propia con las interrupciones desactivadas a lo sumo ~5 ms |
| Plazo de una semana para E2 | Alta | Alto | Primero A, B, C, RPC, una alarma y reconexión; luego D, E y métricas |

## 12. Repositorio

```text
EL5841-Proy3-edge_to_cloud/
├── README.md                visión general, conexiones, compilación y uso
├── firmware/riego_iot/      sketch de Arduino: tareas, red, sensores; secrets.example.h
├── firmware/prueba_wifi/    prueba P-00 del enlace Wi-Fi
├── thingsboard/             dashboard, perfil de dispositivo y reglas de alarma exportados (.json)
├── hardware/                conexiones del montaje
├── simulacion/wokwi/        simulación del circuito
├── docs/
│   ├── PROPUESTA.md         E1: este documento
│   ├── GUIA_USO.md          modos de operación y dashboard
│   ├── RESULTADOS_PRUEBAS.md resultados de las pruebas
│   └── BITACORA.md          registro de actividades
├── mediciones/
│   ├── datos/               registros .csv de las pruebas
│   └── scripts/             análisis de jitter, latencia y reconexión
└── articulo/                artículo IEEE (E3)
```

## 13. Cronograma


| Entregable | Actividades | Frente |
| --- | --- | --- |
| E1 (23–28 nov.) | Montaje en protoboard y prueba P-00 | Firmware y hardware |
| | Propuesta, diagramas SysML y prototipo del panel | ThingsBoard y documentación |
| | Repositorio y documentación | Ambos |
| E2 (30 nov.–5 dic.) | Tareas A, B y C con colas y mutex; telemetría; RPC; alarma de suelo crítico; reconexión | Firmware y hardware |
| | Tareas D y E; retroalimentación con LDR | Firmware y hardware |
| | Widgets RPC, tres alarmas y exportación de configuraciones | ThingsBoard y documentación |
| | Pruebas P-01 a P-08 y ensayo del corte de 30 s | Ambos |
| E3 (7–10 dic.) | Introducción, ODS y trabajos relacionados | ThingsBoard y documentación |
| | Diseño del sistema y resultados | Firmware y hardware |
| | Conclusiones, escalabilidad y revisión final | Ambos |

## 14. Cumplimiento del instructivo

| Requisito | Respuesta de la propuesta | Sección |
| --- | --- | --- |
| Plataforma ESP32 con FreeRTOS (el instructivo indica doble núcleo Xtensa LX6) | ESP32-C3 de un solo núcleo RISC-V, con el mismo FreeRTOS de ESP-IDF; el efecto del núcleo único se analiza y se mide. Cambio a confirmar con el profesor | 5.1, 7.5 |
| Dos variables físicas | Humedad del suelo y temperatura/humedad del aire | 5.2 |
| Actuador con retroalimentación de estado | Bomba con verificación por LDR | 5.2 |
| Cinco tareas con prioridades diferenciadas | A–E con prioridades 5 a 1 | 7.1 |
| Tarea A periódica y determinista | `vTaskDelayUntil`, 1 s, prioridad máxima | 7.1, 7.4 |
| Tarea C sin degradar a A | Prioridad mínima, esperas acotadas | 7.4, 8.2 |
| Cola de A a C | `qTelemetria` | 7.2 |
| Mutex o semáforos sin carreras ni inversión de prioridades | Tres mutex con herencia de prioridad, orden de bloqueo y semáforo de ISR | 7.2 |
| Reconexión asíncrona sin `while(!connected)` | Máquina de estados en C | 8.2 |
| MQTT con JSON y telemetría periódica | Tres variables periódicas, estados al cambiar y atributos de configuración; periodo configurable | 9.1 |
| RPC desde un widget | `setBomba`, `setModo`, `setUmbral` | 9.2 |
| Regla de alarma | Cuatro reglas de alarma (*Alarm rules*) | 9.3 |
| Resiliencia ante 30 s sin red | Prioridades, colas sin espera y respaldo | 8.2, 10 |
| Problema nacional y ODS | Riego en el corredor seco, meta 6.4 | 1 |
| Matriz de trazabilidad | 11 RF y 8 RNF con origen, diseño y prueba | 3 |
| Casos de uso y ConOps | Siete casos de uso, ConOps y secuencia | 4 |
| BDD e IBD | BDD físico, BDD del firmware e IBD del nodo | 6 |
| Arquitectura FreeRTOS (tareas, prioridades, WCET, pilas, recursos, canales) | Tablas y diagrama | 7 |
| Pruebas de estrés de red | P-00, P-06, P-07 | 10 |
| Prototipo del dashboard y variables críticas | Boceto y variables críticas | 9.4 |

## 15. Referencias

1. GWP Centroamérica, *Agenda del Agua Costa Rica 2013–2030*. <https://www.gwp.org/globalassets/global/gwp-cam_files/documento_de_posicionamiento_agenda_del_agua_nov_20121.pdf>
2. "Agua y agricultura industrial: piña en Buenos Aires, Costa Rica", *Ambientico*, n.º 292, UNA. <https://www.ambientico.una.ac.cr/wp-content/uploads/tainacan-items/5/43361/Ambientico_292_digital_Art-6.pdf>
3. FAO, *Necesidad e importancia del riego en el corredor seco*. <https://www.fao.org/docrep/pdf/011/aj470s/aj470s01.pdf>
4. Naciones Unidas, *Objetivo 6: Agua limpia y saneamiento*. <https://sdgs.un.org/goals/goal6>
5. ThingsBoard, *Pricing*. <https://thingsboard.io/pricing/>
6. ThingsBoard, *MQTT Device API*. <https://thingsboard.io/docs/reference/mqtt-api/>
7. Foro de Arduino, *No Wifi connect with ESP32-C3 super mini*. <https://forum.arduino.cc/t/no-wifi-connect-with-esp32-c3-super-mini/1324046>
