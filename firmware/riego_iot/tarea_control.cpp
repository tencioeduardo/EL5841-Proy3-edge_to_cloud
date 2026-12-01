// =====================================================================
//  Tarea B · Control (prioridad 4; despierta por comando o cada 100 ms)
//  - Único dueño del actuador (GPIO7).
//  - Control con histéresis en modo automático.
//  - Ejecuta los comandos de qComandos (RPC y botón).
//  - Verifica el estado real con la LDR y detecta fallas (> 3 s).
//  - Guarda umbral y periodo en NVS solo tras 3 s sin cambios.
// =====================================================================
#include "compartido.h"
#include <Preferences.h>

static Preferences prefs;
static bool masLuzMasVoltaje = LDR_MAS_LUZ_MAS_VOLTAJE;   // la calibración lo detecta

static uint16_t leerLdrMv() {
  uint32_t suma = 0;
  for (int i = 0; i < 4; i++) suma += analogReadMilliVolts(PIN_LDR);
  return suma / 4;
}

static bool hayLuz(uint16_t mv, uint16_t umbral) {
  return masLuzMasVoltaje ? (mv > umbral) : (mv < umbral);
}

// Enciende y apaga el LED una vez para medir la LDR con y sin luz.
static uint16_t calibrarLdr() {
  digitalWrite(PIN_BOMBA, LOW);
  vTaskDelay(pdMS_TO_TICKS(300));
  uint16_t apagado = leerLdrMv();
  digitalWrite(PIN_BOMBA, HIGH);
  vTaskDelay(pdMS_TO_TICKS(300));
  uint16_t encendido = leerLdrMv();
  digitalWrite(PIN_BOMBA, LOW);
  int dif = (int)encendido - (int)apagado;
  if (abs(dif) < LDR_DIF_MINIMA_MV) {
    logSerie("# LDR sin contraste (apagado %u mV, encendido %u mV): umbral fijo %u mV",
             apagado, encendido, LDR_UMBRAL_MV_DEFECTO);
    return LDR_UMBRAL_MV_DEFECTO;
  }
  uint16_t umbral = (apagado + encendido) / 2;
  masLuzMasVoltaje = encendido > apagado;        // sirve con la LDR arriba o abajo
  logSerie("# LDR calibrada: apagado %u mV, encendido %u mV, umbral %u mV",
           apagado, encendido, umbral);
  return umbral;
}

void tareaControl(void *) {
  // Estado inicial desde NVS (RF-11: el umbral se conserva al reiniciar)
  prefs.begin("riego", false);
  uint8_t umbral  = prefs.getUChar("umbral", UMBRAL_DEFECTO);
  uint8_t periodo = prefs.getUChar("periodo", PERIODO_PUB_S_DEFECTO);
  if (umbral < UMBRAL_MIN || umbral > UMBRAL_MAX) umbral = UMBRAL_DEFECTO;
  if (periodo < 1 || periodo > 60) periodo = PERIODO_PUB_S_DEFECTO;
  uint16_t ldrUmbral = calibrarLdr();

  bool manual = false, bomba = false, bombaReal = false, falla = false;
  uint8_t hSuelo = 100;                 // sin lectura: no regar
  bool hayMuestra = false;
  uint32_t desdeDiferencia = 0;         // inicio de orden != estado real
  bool nvsPendiente = false;
  uint32_t ultimoCambioNvs = 0;
  uint32_t version = 1;

  if (tomar(mtxConfig)) {
    estado.manual = manual;  estado.bomba = bomba;  estado.bombaReal = bombaReal;
    estado.falla = falla;    estado.umbral = umbral; estado.periodoPubS = periodo;
    estado.ldrUmbralMv = ldrUmbral;  estado.version = version;
    xSemaphoreGive(mtxConfig);
  }

  for (;;) {
    bool cambio = false;

    // 1) Comandos: despierta al instante si llega uno; si no, cada 100 ms
    Comando cmd;
    if (xQueueReceive(qComandos, &cmd, pdMS_TO_TICKS(CICLO_B_MS)) == pdTRUE) {
      switch (cmd.tipo) {
        case CMD_SET_BOMBA:
          manual = true;  bomba = cmd.valor != 0;  break;
        case CMD_SET_MODO:
          manual = cmd.valor != 0;  break;
        case CMD_TOGGLE_MANUAL:
          manual = !manual;  break;
        case CMD_SET_UMBRAL:
          if (cmd.valor >= UMBRAL_MIN && cmd.valor <= UMBRAL_MAX) {
            umbral = cmd.valor;  nvsPendiente = true;  ultimoCambioNvs = millis();
          }
          break;
        case CMD_SET_PERIODO:
          if (cmd.valor >= 1 && cmd.valor <= 60) {
            periodo = cmd.valor;  nvsPendiente = true;  ultimoCambioNvs = millis();
          }
          break;
      }
      cambio = true;
      if (registroActivo) logSerie("X,%lu,%u,%ld", millis(), cmd.tipo, (long)cmd.valor);
    }

    // 2) Muestra más reciente de A (qSensores sobrescribe: siempre la última)
    Muestra m;
    if (xQueueReceive(qSensores, &m, 0) == pdTRUE) { hSuelo = m.hSuelo; hayMuestra = true; }

    // 3) Control automático con histéresis (RF-03)
    if (!manual && hayMuestra) {
      if (!bomba && hSuelo < umbral)                    bomba = true;
      else if (bomba && hSuelo > umbral + HISTERESIS)   bomba = false;
    }
    digitalWrite(PIN_BOMBA, bomba ? HIGH : LOW);

    // 4) Verificación del estado real y detección de falla (RF-04)
    uint16_t ldr = leerLdrMv();
    bool real = hayLuz(ldr, ldrUmbral);
    if (real == bomba) {
      desdeDiferencia = 0;
      if (falla) { falla = false; cambio = true; }
    } else if (desdeDiferencia == 0) {
      desdeDiferencia = millis();
    } else if (!falla && millis() - desdeDiferencia > FALLA_BOMBA_MS) {
      falla = true;  cambio = true;
    }
    if (real != bombaReal) { bombaReal = real; cambio = true; }

    // 5) Escritura diferida en NVS: la flash detiene a todas las tareas
    if (nvsPendiente && millis() - ultimoCambioNvs >= GUARDAR_NVS_TRAS_MS) {
      prefs.putUChar("umbral", umbral);
      prefs.putUChar("periodo", periodo);
      nvsPendiente = false;
    }

    // 6) Publicar el estado para C (sección crítica corta)
    if (cambio || estado.bomba != bomba) {
      version++;
      if (tomar(mtxConfig)) {
        estado.manual = manual;  estado.bomba = bomba;  estado.bombaReal = bombaReal;
        estado.falla = falla;    estado.umbral = umbral; estado.periodoPubS = periodo;
        estado.ldrMv = ldr;      estado.version = version;
        xSemaphoreGive(mtxConfig);
      }
    } else {
      estado.ldrMv = ldr;   // dato de diagnóstico, no requiere consistencia
    }
  }
}
