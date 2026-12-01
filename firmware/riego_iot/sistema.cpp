// =====================================================================
//  sistema.cpp — Objetos compartidos de FreeRTOS y utilidades
// =====================================================================
#include "compartido.h"
#include <stdarg.h>
#include <sys/time.h>

// ---------------- Objetos compartidos ---------------------------------
QueueHandle_t     qSensores, qTelemetria, qComandos, qRespaldo;
SemaphoreHandle_t semBoton, mtxConfig, mtxBuffer, mtxSerial;
TaskHandle_t      hA, hB, hC, hD, hE;

EstadoControl estado = {};

volatile uint32_t perdidasTelemetria = 0;
volatile uint32_t perdidasRespaldo   = 0;
volatile uint32_t fallosMutex        = 0;
volatile bool     registroActivo     = false;

RegistroA         registrosA[REGISTROS_JITTER];
volatile uint32_t registrosEscritos = 0;

// ---------------- Utilidades ------------------------------------------
bool tomar(SemaphoreHandle_t m) {
  // Regla 4: todo xSemaphoreTake tiene un tiempo de espera finito
  if (xSemaphoreTake(m, pdMS_TO_TICKS(TIMEOUT_MUTEX_MS)) == pdTRUE) return true;
  fallosMutex = fallosMutex + 1;
  return false;
}

void logSerie(const char *fmt, ...) {
  char linea[192];
  va_list args;
  va_start(args, fmt);
  vsnprintf(linea, sizeof(linea), fmt, args);
  va_end(args);
  if (!tomar(mtxSerial)) return;            // se descarta antes que bloquear
  Serial.println(linea);
  xSemaphoreGive(mtxSerial);
}

uint64_t ahoraEpochMs() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  if (tv.tv_sec < 1700000000) return 0;     // sin sincronizar por NTP
  return (uint64_t)tv.tv_sec * 1000ULL + tv.tv_usec / 1000;
}

