// =====================================================================
//  Tarea D · Respaldo (prioridad 2; despierta con cada muestra en qRespaldo)
//  Guarda en un buffer circular las muestras que C no pudo publicar.
//  D escribe y C lee/vacía; ambos con mtxBuffer y secciones críticas cortas.
//
//  Los índices son absolutos (crecen siempre): así C puede copiar un lote,
//  soltar el mutex, publicar y luego descartar solo lo que publicó, aunque
//  mientras tanto D haya sobrescrito muestras antiguas.
// =====================================================================
#include "compartido.h"

static Muestra  buffer[CAPACIDAD_RESPALDO];
static uint32_t inicio = 0;   // índice absoluto de la muestra más antigua
static uint32_t fin    = 0;   // índice absoluto de la siguiente posición libre

void respaldoGuardar(const Muestra &m) {
  if (!tomar(mtxBuffer)) { perdidasRespaldo = perdidasRespaldo + 1; return; }
  if (fin - inicio >= CAPACIDAD_RESPALDO) {   // lleno: se pierde la más antigua
    inicio++;
    perdidasRespaldo = perdidasRespaldo + 1;
  }
  buffer[fin % CAPACIDAD_RESPALDO] = m;
  fin++;
  xSemaphoreGive(mtxBuffer);
}

uint32_t respaldoCopiar(Muestra *dst, uint32_t max, uint32_t *primera) {
  uint32_t n = 0;
  if (!tomar(mtxBuffer)) return 0;
  *primera = inicio;
  while (n < max && inicio + n < fin) {
    dst[n] = buffer[(inicio + n) % CAPACIDAD_RESPALDO];
    n++;
  }
  xSemaphoreGive(mtxBuffer);
  return n;
}

void respaldoDescartarHasta(uint32_t hasta) {
  if (!tomar(mtxBuffer)) return;
  if (hasta > inicio) inicio = (hasta < fin) ? hasta : fin;
  xSemaphoreGive(mtxBuffer);
}

uint32_t respaldoPendientes() {
  return fin - inicio;        // lectura de diagnóstico, sin mutex
}

void tareaRespaldo(void *) {
  Muestra m;
  for (;;) {
    if (xQueueReceive(qRespaldo, &m, pdMS_TO_TICKS(1000)) == pdTRUE)
      respaldoGuardar(m);
  }
}
