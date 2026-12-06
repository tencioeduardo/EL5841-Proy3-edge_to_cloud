// =====================================================================
//  ISR del botón + Tarea E · Botón (prioridad 3)
//  La ISR solo da un semáforo binario (procesamiento diferido).
//  E aplica el antirrebote y envía el comando a B, dueño del actuador.
// =====================================================================
#include "compartido.h"

void IRAM_ATTR isrBoton() {
  BaseType_t despertarMasPrioritaria = pdFALSE;
  xSemaphoreGiveFromISR(semBoton, &despertarMasPrioritaria);
  if (despertarMasPrioritaria) portYIELD_FROM_ISR();
}

void tareaBoton(void *) {
  uint32_t ultimaPulsacion = 0;
  for (;;) {
    if (xSemaphoreTake(semBoton, pdMS_TO_TICKS(1000)) != pdTRUE) continue;

    uint32_t ahora = millis();
    if (ahora - ultimaPulsacion < ANTIRREBOTE_MS) continue;   // rebote
    vTaskDelay(pdMS_TO_TICKS(20));                            // confirma nivel
    if (digitalRead(PIN_BOTON) != LOW) continue;
    ultimaPulsacion = ahora;

    Comando cmd = { CMD_TOGGLE_MANUAL, 0 };
    if (xQueueSend(qComandos, &cmd, 0) != pdTRUE)
      logSerie("# qComandos llena: pulsación descartada");
    else
      logSerie("E,%lu,BOTON", ahora);
  }
}
