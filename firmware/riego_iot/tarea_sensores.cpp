// =====================================================================
//  Tarea A · Sensores (prioridad 5, periódica de 1 s)
//  - Lee el potenciómetro cada 1 s y el DHT22 cada 2 s.
//  - Envía la muestra a B (qSensores, sobrescribe) y a C (qTelemetria).
//  - No imprime ni toma mutex: nada puede bloquearla.
//  - Registra su activación (jitter y WCET) en un anillo que C imprime.
// =====================================================================
#include "compartido.h"
#include <DHT.h>

static DHT dht(PIN_DHT, TIPO_DHT);

static uint8_t leerHumedadSuelo() {
  uint32_t suma = 0;
  for (int i = 0; i < 8; i++) suma += analogReadMilliVolts(PIN_POT);
  int32_t mv = suma / 8;
  int32_t pct = (mv - POT_MV_MIN) * 100 / (POT_MV_MAX - POT_MV_MIN);
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  return (uint8_t)pct;
}

void tareaSensores(void *) {
  dht.begin();
  float ultimaTemp = NAN, ultimaHum = NAN;   // último valor válido del DHT22
  bool  dhtOk = false;
  uint32_t seq = 0;
  uint32_t tAnterior = micros();
  TickType_t ultimoDespertar = xTaskGetTickCount();

  for (;;) {
    vTaskDelayUntil(&ultimoDespertar, pdMS_TO_TICKS(PERIODO_A_MS));
    uint32_t t0 = micros();

    Muestra m = {};
    m.seq    = ++seq;
    m.hSuelo = leerHumedadSuelo();

    if (seq % DHT_CADA_N_CICLOS == 1) {      // ciclos 1, 3, 5...: cada 2 s
      float t = dht.readTemperature();
      float h = dht.readHumidity();
      dhtOk = !isnan(t) && !isnan(h);
      if (dhtOk) { ultimaTemp = t; ultimaHum = h; }
    }
    m.temp  = ultimaTemp;                    // se conserva el último válido
    m.hAire = ultimaHum;
    m.flags = dhtOk ? FLAG_DHT_OK : 0;
    m.tsMs  = ahoraEpochMs();

    xQueueOverwrite(qSensores, &m);                         // B: solo la última
    if (xQueueSend(qTelemetria, &m, 0) != pdTRUE)           // C: nunca espera
      perdidasTelemetria = perdidasTelemetria + 1;

    // Registro de la activación: un solo escritor (A), sin mutex.
    uint32_t t1 = micros();
    RegistroA &r = registrosA[registrosEscritos % REGISTROS_JITTER];
    r.seq     = seq;
    r.tUs     = t0;
    r.deltaUs = (int32_t)(t0 - tAnterior);
    r.wcetUs  = t1 - t0;
    registrosEscritos = registrosEscritos + 1;              // publica el registro
    tAnterior = t0;
  }
}
