// =====================================================================
//  compartido.h — Tipos, colas, mutex y funciones compartidas
// =====================================================================
#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "config.h"

// ---------------- Mensajes entre tareas --------------------------------
typedef struct {          // 24 B
  uint64_t tsMs;          // marca de tiempo epoch en ms (0 sin NTP)
  float    temp;          // °C
  float    hAire;         // %
  uint8_t  hSuelo;        // %
  uint8_t  flags;         // bit0: lectura del DHT válida
  uint32_t seq;           // número de muestra (1 por segundo)
} Muestra;

#define FLAG_DHT_OK 0x01

enum TipoComando : uint8_t {
  CMD_SET_BOMBA = 1,      // valor 0/1 (pasa a manual)
  CMD_SET_MODO,           // valor 0 = auto, 1 = manual
  CMD_SET_UMBRAL,         // valor 5..90
  CMD_TOGGLE_MANUAL,      // botón local
  CMD_SET_PERIODO         // valor 1..60 s (periodo de publicación)
};

typedef struct {          // 8 B
  uint8_t tipo;
  int32_t valor;
} Comando;

// Estado de control: B escribe, C lee (protegido con mtxConfig)
typedef struct {
  bool     manual;
  bool     bomba;         // orden
  bool     bombaReal;     // lectura de la LDR
  bool     falla;
  uint8_t  umbral;
  uint8_t  periodoPubS;
  uint16_t ldrMv;
  uint16_t ldrUmbralMv;
  uint32_t version;       // aumenta en cada cambio de estado
} EstadoControl;

// Registro de cada activación de la tarea A (para medir jitter y WCET)
typedef struct {
  uint32_t seq;
  uint32_t tUs;           // micros() al despertar
  int32_t  deltaUs;       // tiempo desde la activación anterior
  uint32_t wcetUs;        // tiempo de cómputo de esta activación
} RegistroA;

// ---------------- Objetos de FreeRTOS (definidos en riego_iot.ino) -----
extern QueueHandle_t     qSensores, qTelemetria, qComandos, qRespaldo;
extern SemaphoreHandle_t semBoton, mtxConfig, mtxBuffer, mtxSerial;
extern TaskHandle_t      hA, hB, hC, hD, hE;

extern EstadoControl estado;          // protegido con mtxConfig

// Contadores de diagnóstico (escritura de un solo dueño, lectura libre)
extern volatile uint32_t perdidasTelemetria;   // qTelemetria llena (A)
extern volatile uint32_t perdidasRespaldo;     // buffer lleno (D)
extern volatile uint32_t fallosMutex;
extern volatile uint32_t fallosDht;            // lecturas del DHT descartadas (A)
extern volatile bool     registroActivo;       // comando serie "log 1"

// Anillo de registros de la tarea A: un productor (A), un consumidor (C)
extern RegistroA         registrosA[REGISTROS_JITTER];
extern volatile uint32_t registrosEscritos;

// ---------------- Funciones -------------------------------------------
void logSerie(const char *fmt, ...);       // serie protegido con mtxSerial
uint64_t ahoraEpochMs();                   // 0 si no hay hora NTP
bool tomar(SemaphoreHandle_t m);           // xSemaphoreTake con timeout finito

// Buffer circular de respaldo (tarea_respaldo.cpp)
void     respaldoGuardar(const Muestra &m);
uint32_t respaldoCopiar(Muestra *dst, uint32_t max, uint32_t *primeraSeq);
void     respaldoDescartarHasta(uint32_t seqAbsoluta);
uint32_t respaldoPendientes();

// Tareas
void tareaSensores(void *);
void tareaControl(void *);
void tareaComunicacion(void *);
void tareaRespaldo(void *);
void tareaBoton(void *);
void isrBoton();                           // definida con IRAM_ATTR
