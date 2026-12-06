// =====================================================================
//  Riego inteligente IoT con FreeRTOS y ThingsBoard
//  EL5841 Taller de Sistemas Embebidos · ITCR · II Semestre 2026
//  Placa: ESP32-C3 Super Mini · Núcleo Arduino-ESP32 3.x
//  Placa en el IDE: "ESP32C3 Dev Module", USB CDC On Boot: Enabled
//
//  setup() (principal.cpp) crea las colas, los mutex y las cinco tareas
//  y luego elimina loopTask: no hay un void loop() con delay().
//
//  Tareas (mayor prioridad primero):
//    A · Sensores       prio 5  periódica 1 s     tarea_sensores.cpp
//    B · Control        prio 4  comando / 100 ms  tarea_control.cpp
//    E · Botón          prio 3  semáforo de ISR   tarea_boton.cpp
//    D · Respaldo       prio 2  qRespaldo         tarea_respaldo.cpp
//    C · Comunicación   prio 1  ciclo 100 ms      tarea_comunicacion.cpp
//
//  Archivos del sketch:
//    config.h          pines, prioridades, pilas, tiempos y calibración
//    compartido.h      tipos (Muestra, Comando), colas, mutex, prototipos
//    principal.cpp     setup(): crea los objetos de FreeRTOS y las tareas
//    sistema.cpp       objetos compartidos, logSerie(), hora NTP
//    tarea_*.cpp       una tarea por archivo
//    secrets.h         credenciales (copiar de secrets.example.h)
//
//  setup() está en un .cpp para que el sketch no dependa de la
//  generación automática de prototipos del IDE.
// =====================================================================
#include "compartido.h"
