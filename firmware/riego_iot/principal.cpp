// =====================================================================
//  principal.cpp — setup(): crea colas, mutex, semáforo y las 5 tareas
//  Está en un .cpp (y no en el .ino) para que el IDE no tenga que
//  generar prototipos automáticamente: el sketch compila igual en
//  Arduino IDE, arduino-cli y Wokwi.
// =====================================================================
#include "compartido.h"

// ---------------- Arranque ----------------------------------------------
void setup() {
  // Si falla la creación de un objeto, se detiene aquí (antes de las tareas)
  auto detenerSiFalla = [](bool ok, const char *que) {
    if (ok) return;
    Serial.printf("# ERROR creando %s; sistema detenido\n", que);
    while (true) delay(1000);
  };

  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(0);   // sin PC conectada, imprimir no bloquea
#endif
  delay(1500);                // tiempo para abrir el monitor serie
  Serial.println("# Riego IoT · ESP32-C3 · FreeRTOS");

  pinMode(PIN_BOMBA, OUTPUT);
  digitalWrite(PIN_BOMBA, LOW);
  pinMode(PIN_LED_RED, OUTPUT);
  digitalWrite(PIN_LED_RED, HIGH);          // activo en bajo: apagado
  pinMode(PIN_BOTON, INPUT_PULLUP);
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  qSensores   = xQueueCreate(1, sizeof(Muestra));
  qTelemetria = xQueueCreate(LARGO_Q_TELEMETRIA, sizeof(Muestra));
  qComandos   = xQueueCreate(LARGO_Q_COMANDOS, sizeof(Comando));
  qRespaldo   = xQueueCreate(LARGO_Q_RESPALDO, sizeof(Muestra));
  semBoton    = xSemaphoreCreateBinary();
  mtxConfig   = xSemaphoreCreateMutex();    // mutex: herencia de prioridad
  mtxBuffer   = xSemaphoreCreateMutex();
  mtxSerial   = xSemaphoreCreateMutex();
  detenerSiFalla(qSensores && qTelemetria && qComandos && qRespaldo, "colas");
  detenerSiFalla(semBoton && mtxConfig && mtxBuffer && mtxSerial, "semaforos");

  // B crea el estado inicial (lee NVS y calibra la LDR) antes que el resto.
  detenerSiFalla(xTaskCreate(tareaControl,      "B_control", PILA_B, nullptr, PRIO_B_CONTROL,  &hB) == pdPASS, "B");
  detenerSiFalla(xTaskCreate(tareaSensores,     "A_sensor",  PILA_A, nullptr, PRIO_A_SENSORES, &hA) == pdPASS, "A");
  detenerSiFalla(xTaskCreate(tareaBoton,        "E_boton",   PILA_E, nullptr, PRIO_E_BOTON,    &hE) == pdPASS, "E");
  detenerSiFalla(xTaskCreate(tareaRespaldo,     "D_respal",  PILA_D, nullptr, PRIO_D_RESPALDO, &hD) == pdPASS, "D");
  detenerSiFalla(xTaskCreate(tareaComunicacion, "C_comun",   PILA_C, nullptr, PRIO_C_COMUNIC,  &hC) == pdPASS, "C");

  attachInterrupt(digitalPinToInterrupt(PIN_BOTON), isrBoton, FALLING);

  Serial.println("# Tareas creadas. Comandos serie: ayuda");
  vTaskDelete(nullptr);       // elimina loopTask: el sistema son solo las tareas
}

void loop() {
  // Nunca se ejecuta: loopTask se elimina al final de setup().
}
