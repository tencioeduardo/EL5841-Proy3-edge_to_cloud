// =====================================================================
//  config.h — Parámetros del sistema de riego (EL5841, III Proyecto)
//  Todo lo que se ajusta en el laboratorio está en este archivo.
// =====================================================================
#pragma once

// ---------------- Pines (ESP32-C3 Super Mini) ------------------------
#define PIN_POT        0    // Potenciómetro: humedad del suelo (ADC1)
#define PIN_LDR        1    // LDR frente al LED de la bomba (ADC1)
#define PIN_BOTON      6    // Pulsador a GND, INPUT_PULLUP, interrupción
#define PIN_BOMBA      7    // LED que representa la bomba
#define PIN_LED_RED    8    // LED integrado: estado de red (activo en bajo)
#define PIN_DHT       10    // DHT11: temperatura y humedad del aire
#define TIPO_DHT    DHT11   // sensor del montaje físico (Wokwi usa DHT22)

// ---------------- Prioridades (mayor número = más prioridad) ---------
#define PRIO_A_SENSORES   5
#define PRIO_B_CONTROL    4
#define PRIO_E_BOTON      3
#define PRIO_D_RESPALDO   2
#define PRIO_C_COMUNIC    1

// ---------------- Pilas en bytes (ajustar con la medición S) ---------
#define PILA_A   3072
#define PILA_B   4096   // Preferences (NVS) necesita más pila
#define PILA_E   3072
#define PILA_D   3072
#define PILA_C   8192

// ---------------- Tiempos ---------------------------------------------
#define PERIODO_A_MS          1000   // muestreo de la tarea A
#define DHT_CADA_N_CICLOS        2   // DHT cada 2 s (el DHT22 no admite más rápido)
#define CICLO_B_MS             100   // timeout de la tarea B
#define CICLO_C_MS             100   // ciclo de la tarea C
#define ANTIRREBOTE_MS         200
#define FALLA_BOMBA_MS        3000   // orden y estado real distintos > 3 s
#define GUARDAR_NVS_TRAS_MS   3000   // umbral sin cambios antes de escribir flash
#define REINTENTO_MQTT_MS     5000
#define REINICIO_WIFI_MS     15000   // respaldo si autoReconnect no recupera
#define ESTADO_CADA_MS       60000   // estados y atributos aunque no cambien

// Periodo de publicación por defecto (s). 5 s en desarrollo, 1 s en la demo.
// Se cambia sin recompilar con el RPC setPeriodo o el comando serie "periodo 1".
#define PERIODO_PUB_S_DEFECTO    5

// ---------------- Control --------------------------------------------
#define UMBRAL_DEFECTO   35   // % de humedad del suelo
#define UMBRAL_MIN        5
#define UMBRAL_MAX       90
#define HISTERESIS        5   // apaga al superar umbral + 5 %

// ---------------- Calibración (comando serie "estado") ---------------
// El ADC de la C3 mide hasta ~2,5 V: se calibran los extremos reales.
#define POT_MV_MIN      130     // lectura con el potenciómetro al mínimo (medido: 95–142 mV)
#define POT_MV_MAX     2900     // lectura al máximo (el ADC satura en ~2938 mV)
// LDR: la tarea B se autocalibra al arrancar (LED apagado y encendido).
// Si la diferencia es muy pequeña, usa este umbral fijo.
#define LDR_UMBRAL_MV_DEFECTO  1200
#define LDR_DIF_MINIMA_MV       150
#define LDR_MAS_LUZ_MAS_VOLTAJE  1  // solo si falla la calibración: 1 = LDR a 3V3 y 10 kΩ a GND

// ---------------- Red ---------------------------------------------------
#define TX_POTENCIA_REDUCIDA   1    // WiFi.setTxPower(8.5 dBm), arreglo de la Super Mini
#define MQTT_BUFFER          4096
#define MQTT_KEEPALIVE_S       10
#define MQTT_SOCKET_TIMEOUT_S   2
#define MQTT_CLIENT_ID   "riego-c3"
#define NTP_1   "pool.ntp.org"
#define NTP_2   "time.google.com"

// ---------------- Colas y respaldo -------------------------------------
#define LARGO_Q_TELEMETRIA   20
#define LARGO_Q_COMANDOS     10
#define LARGO_Q_RESPALDO     20
#define CAPACIDAD_RESPALDO  120   // 2 min a 1 Hz
#define LOTE_RESPALDO        10
#define INTERVALO_LOTE_MS  1000   // un lote del respaldo por segundo: ThingsBoard Cloud corta ráfagas de ~150 datos
#define MUESTRAS_RECIENTES   15   // se reenvían al detectar un corte

// ---------------- Mediciones -------------------------------------------
#define REGISTROS_JITTER    256   // anillo de activaciones de la tarea A
#define TIMEOUT_MUTEX_MS     50
