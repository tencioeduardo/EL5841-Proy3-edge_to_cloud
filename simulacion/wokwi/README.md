# Simulación en Wokwi

Permite probar el firmware completo (tareas, colas, botón, control, RPC y ThingsBoard) desde el navegador, sin la placa. Wokwi simula la ESP32-C3 con Wi-Fi y acceso a Internet.

## Pasos (wokwi.com, sin instalar nada)

1. Entre a <https://wokwi.com>, inicie sesión y cree un proyecto nuevo de **ESP32-C3** (Arduino).
2. Reemplace el contenido de `diagram.json` del proyecto por el de esta carpeta.
3. Cree un archivo `libraries.txt` con el contenido del de esta carpeta.
4. Copie todos los archivos de `firmware/riego_iot/` (el `.ino`, los `.h` y los `.cpp`) como pestañas del proyecto. El `.ino` de Wokwi se llama `sketch.ino`: pegue ahí el contenido de `riego_iot.ino`.
5. Cree una pestaña `secrets.h` con:

   ```c
   #pragma once
   #define WIFI_SSID   "Wokwi-GUEST"
   #define WIFI_PASS   ""
   #define TB_HOST     "thingsboard.cloud"
   #define TB_PORT     1883
   #define TB_TOKEN    "access-token-del-dispositivo"
   ```

6. Presione ▶. En el monitor serie escriba `estado` para ver las lecturas, o `log 1` para ver las mediciones.

## Qué se puede probar

| Prueba | Cómo |
| --- | --- |
| Riego automático | Gire el potenciómetro por debajo del umbral (35 % por defecto): el LED azul se enciende |
| Botón | Presione el botón rojo: el modo cambia entre `auto` y `manual` (`estado` lo muestra) |
| Telemetría y RPC | Con el token real, los datos llegan a ThingsBoard y los widgets mueven el LED |
| Falla de la bomba | La LDR simulada no "ve" el LED: con la bomba encendida y poca luz, a los 3 s aparece `fallaBomba` |
| Respaldo | Escriba un token incorrecto o desconecte el Wi-Fi en la simulación: `pendientes` crece y se vacía al volver |

## Diferencias con la placa real

- **LDR:** en la simulación se controla con el deslizador de luz del sensor, no con el LED. Si la falla aparece justo al revés (con la bomba apagada), cambie `LDR_MAS_LUZ_MAS_VOLTAJE` a `0` en `config.h` solo para la simulación.
- **LED de red:** se agregó un LED verde externo en GPIO8 para ver el estado (encendido fijo: conectado; parpadeo: sin red).
- **Tiempos:** la simulación puede correr más lenta que la placa. Las mediciones de jitter y latencia se hacen con la placa real.
- Si algún cable aparece rojo al abrir el diagrama, el nombre del pin cambió en esa versión del editor: arrástrelo de nuevo al pin indicado en la tabla de conexiones del README principal.

## Extensión de VS Code (opcional)

Con la extensión Wokwi de VS Code se usa el binario compilado en la PC:

```bash
arduino-cli compile --fqbn esp32:esp32:esp32c3 --output-dir simulacion/wokwi/build firmware/riego_iot
```

Luego abra `simulacion/wokwi/diagram.json` y ejecute **Wokwi: Start Simulator**.
