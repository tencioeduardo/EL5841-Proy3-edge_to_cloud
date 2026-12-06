// =====================================================================
//  Tarea A · Sensores (prioridad 5, periódica de 1 s)
//  - Lee el potenciómetro cada 1 s y el DHT cada 2 s.
//  - Envía la muestra a B (qSensores, sobrescribe) y a C (qTelemetria).
//  - No imprime ni toma mutex: nada puede bloquearla.
//  - Registra su activación (jitter y WCET) en un anillo que C imprime.
// =====================================================================
#include "compartido.h"
#include "driver/gpio.h"

volatile uint32_t fallosDht = 0;     // lecturas del DHT descartadas (diagnóstico)

// ---------------- Lectura del DHT11 / DHT22 ------------------------------
// Reemplaza a la librería de Adafruit (DHT sensor library 1.4.7). Esa librería
// espera cada pulso con las interrupciones desactivadas y un límite de 160 000
// vueltas de digitalRead(): si el sensor deja de responder a mitad de la trama,
// las esperas suman más de 300 ms, salta el watchdog de interrupciones y el chip
// se reinicia (visto el 2026-12-05 en DHT::expectPulse). Aquí cada nivel se mide
// con micros() y se limita a DHT_NIVEL_MAX_US; ante el primer error se aborta.
// Las interrupciones quedan desactivadas a lo sumo ~5 ms (una trama completa).
#define DHT11 11
#define DHT22 22
#define DHT_NIVEL_MAX_US 150          // el nivel más largo del protocolo dura ~80 µs

static portMUX_TYPE muxDht = portMUX_INITIALIZER_UNLOCKED;

// Duración (µs) del nivel actual de la línea; -1 si supera maxUs.
static inline int32_t duracionNivel(int nivel, uint32_t maxUs) {
  uint32_t t0 = micros();
  while (gpio_get_level((gpio_num_t)PIN_DHT) == nivel) {
    if (micros() - t0 > maxUs) return -1;
  }
  return (int32_t)(micros() - t0);
}

static bool leerDht(float *temp, float *hum) {
  uint8_t d[5] = {0, 0, 0, 0, 0};

  // Señal de inicio fuera de la sección crítica: línea en bajo 20 ms (DHT11)
  // o 1,1 ms (DHT22). vTaskDelay cede el procesador mientras tanto.
  pinMode(PIN_DHT, OUTPUT);
  digitalWrite(PIN_DHT, LOW);
  if (TIPO_DHT == DHT11) vTaskDelay(pdMS_TO_TICKS(20));
  else                   delayMicroseconds(1100);
  pinMode(PIN_DHT, INPUT_PULLUP);              // se libera la línea

  bool ok = true;
  portENTER_CRITICAL(&muxDht);
  // Respuesta: la línea sigue en alto 20-40 µs, el sensor la baja 80 µs y la sube 80 µs
  if (duracionNivel(HIGH, DHT_NIVEL_MAX_US) < 0 ||
      duracionNivel(LOW,  DHT_NIVEL_MAX_US) < 0 ||
      duracionNivel(HIGH, DHT_NIVEL_MAX_US) < 0) ok = false;
  // 40 bits: 50 µs en bajo y luego 26-28 µs en alto (0) o 70 µs en alto (1)
  for (int i = 0; ok && i < 40; i++) {
    int32_t bajo = duracionNivel(LOW,  DHT_NIVEL_MAX_US);
    int32_t alto = bajo < 0 ? -1 : duracionNivel(HIGH, DHT_NIVEL_MAX_US);
    if (alto < 0) { ok = false; break; }
    d[i / 8] = (d[i / 8] << 1) | (alto > bajo ? 1 : 0);
  }
  portEXIT_CRITICAL(&muxDht);

  if (!ok) return false;
  if (d[4] != (uint8_t)(d[0] + d[1] + d[2] + d[3])) return false;   // suma de verificación
  if ((d[0] | d[1] | d[2] | d[3]) == 0) return false;               // trama vacía

  if (TIPO_DHT == DHT11) {
    *hum  = d[0] + d[1] * 0.1f;
    *temp = d[2] + (d[3] & 0x0F) * 0.1f;
    if (d[3] & 0x80) *temp = -1 - *temp;
  } else {
    *hum  = ((d[0] << 8) | d[1]) * 0.1f;
    *temp = (((d[2] & 0x7F) << 8) | d[3]) * 0.1f;
    if (d[2] & 0x80) *temp = -*temp;
  }
  return true;
}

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
  pinMode(PIN_DHT, INPUT_PULLUP);            // línea del DHT en reposo (alto)
  float ultimaTemp = NAN, ultimaHum = NAN;   // último valor válido del DHT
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
      float t, h;
      dhtOk = leerDht(&t, &h);
      if (dhtOk) { ultimaTemp = t; ultimaHum = h; }
      else       fallosDht = fallosDht + 1;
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
