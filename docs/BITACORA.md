# Bitácora de trabajo

Registro cronológico de las actividades de cada integrante.

| Fecha | Integrante | Actividad | Horas |
| --- | --- | --- | --- |
| 2026-11-23 | Luis Diego García Rojas | Elaboración de la propuesta inicial: sistema de riego inteligente alineado con el ODS 6.4, selección de sensores y actuador, arquitectura de cinco tareas en FreeRTOS e integración con ThingsBoard. | |
| 2026-11-26 | José Eduardo Tencio Solano | Adaptación de la propuesta: cambio de plataforma a ESP32-C3 Super Mini, ajustes de la revisión técnica (prioridades únicas, retroalimentación real del actuador, dimensionamiento de colas, respuesta RPC) e incorporación de los elementos del E1 (matriz de trazabilidad, casos de uso, ConOps, BDD, IBD, arquitectura FreeRTOS y prototipo del dashboard). | |
| 2026-11-27 | José Eduardo Tencio Solano | Creación del repositorio: estructura de carpetas, README, `.gitignore`, plantilla de credenciales y propuesta del E1 en `docs/PROPUESTA.md`. | |
| 2026-11-28 | Luis Diego García Rojas | Revisión técnica de la propuesta: planificabilidad por análisis de tiempo de respuesta, presupuesto de la cuota de ThingsBoard (telemetría y atributos), buffer MQTT, reenvío de muestras al detectar cortes, escrituras en NVS, calibración del ADC y alarma de inactividad. | |
| 2026-12-01 | Luis Diego García Rojas | Firmware del nodo para la ESP32-C3 (cinco tareas de FreeRTOS, MQTT, RPC, alarmas y respaldo ante cortes), simulación del circuito en Wokwi, guía de configuración de ThingsBoard y scripts de medición y análisis. | |
| 2026-12-02 | José Eduardo Tencio Solano | Prueba P-00 del enlace Wi-Fi de la Super Mini (`firmware/prueba_wifi/`). Configuración de ThingsBoard Cloud 4.4 (perfil, dispositivo, dashboard y reglas de alarma) y exportación a `thingsboard/`. Primera carga del firmware en la placa y conexión con ThingsBoard; cambio del sensor a DHT11. | |
| 2026-12-05 | José Eduardo Tencio Solano | Montaje físico y pruebas: corrección del cableado (GND y potenciómetro), aislamiento de LED y LDR, calibración del potenciómetro, comando serie `tareas` y guía de uso (`docs/GUIA_USO.md`). Pruebas P-01 a P-08 (`docs/RESULTADOS_PRUEBAS.md`); se corrigieron un reinicio por el *watchdog* de interrupciones en la lectura del DHT11 y la pérdida de muestras al reenviar el respaldo a ThingsBoard. Se retiraron del plan la medición de corriente y la prueba en la red del laboratorio. | |
