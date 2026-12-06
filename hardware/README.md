# Conexiones del montaje

Montaje en protoboard con una **ESP32-C3 Super Mini** alimentada por USB-C. La placa entrega 3V3 y GND a los
rieles del protoboard; todos los periféricos trabajan a 3,3 V. Los pines y parámetros están en
`firmware/riego_iot/config.h`.

```mermaid
flowchart LR
    subgraph ESP["ESP32-C3 Super Mini"]
        P0["GPIO0 (ADC1)"]
        P1["GPIO1 (ADC1)"]
        P6["GPIO6"]
        P7["GPIO7"]
        P10["GPIO10"]
        V["3V3"]
        G["GND"]
    end
    POT["Potenciómetro 10 kΩ<br/>humedad del suelo"]
    LDR["LDR + 10 kΩ<br/>estado real de la bomba"]
    BTN["Pulsador"]
    LED["LED + 220–330 Ω<br/>bomba"]
    DHT["DHT11"]
    POT -- cursor --> P0
    LDR -- punto medio --> P1
    BTN --> P6
    P7 --> LED
    DHT -- DATA --> P10
    LED -. luz .-> LDR
```

## Conexiones

| Componente | Conexión | Notas |
| --- | --- | --- |
| Potenciómetro 10 kΩ | Extremos a 3V3 y GND; **pata central (cursor) a GPIO0** | Calibrado en `config.h`: `POT_MV_MIN = 130`, `POT_MV_MAX = 2900` mV (0–100 %) |
| LDR + resistencia de 10 kΩ | Divisor: LDR entre 3V3 y GPIO1; 10 kΩ entre GPIO1 y GND | Con más luz sube la tensión. Si se invierte el divisor también funciona: la calibración del arranque detecta el sentido |
| LED de la bomba | GPIO7 → resistencia de 220–330 Ω → ánodo (pata larga); cátodo a GND | Activo en alto |
| LED y LDR | Enfrentados dentro de un tubo termorretráctil | El tubo evita que la luz ambiente llegue a la LDR |
| Pulsador | Un lado a GPIO6 y el otro a GND | Sin resistencia externa: el firmware usa `INPUT_PULLUP`. En un pulsador de 4 patas, las patas vienen unidas en pares: debe haber continuidad solo al presionarlo |
| DHT11 | VCC a 3V3, GND a GND, DATA a GPIO10 | El módulo de 3 pines trae la resistencia *pull-up*; el sensor suelto de 4 pines necesita 4,7–10 kΩ entre DATA y 3V3 |
| LED integrado (azul) | GPIO8, en la placa | Estado de red: parpadea al conectar, fijo con conexión. No se conecta nada externo a GPIO8 |

**Pines que no se usan:** GPIO2, GPIO8 y GPIO9 son pines de arranque (GPIO9 es el botón BOOT) y no llevan cargas
externas. El pin 21 del conector no se suelda o se retira, porque queda junto al cristal y afecta el Wi-Fi.

## Verificación antes de energizar

Con el USB desconectado y un multímetro:

1. **Cortos:** resistencia entre 3V3 y GND, y entre 5V y GND. Unos pocos ohmios indican un corto.
2. **GND:** continuidad desde el pin GND de la placa (en el pin, no en el riel) hasta cada componente.
3. **3V3:** continuidad desde el pin 3V3 hasta el potenciómetro, la LDR y el DHT11.
4. **Pinout:** continuidad de cada GPIO a su componente y **ausencia** de continuidad entre pines vecinos
   (GPIO0 y GPIO1 están juntos).
5. **Potenciómetro:** girándolo de un extremo al otro, la resistencia entre 3V3 y GND no debe bajar de ~10 kΩ.

Después, con la placa conectada, el comando serie `estado` muestra los mV del potenciómetro y de la LDR, y
`dht=ok`. Al arrancar debe aparecer `# LDR calibrada: apagado ... mV, encendido ... mV`.

## Fallas encontradas en el montaje

| Síntoma | Causa | Solución |
| --- | --- | --- |
| Potenciómetro y LDR leen igual (~2938 mV, saturado), `dht=error` y el LED de la bomba no enciende | GND del protoboard sin conectar a la placa | Unir el riel de GND al pin GND de la placa |
| El potenciómetro atenúa el LED rojo de alimentación y la placa se reinicia en un extremo del recorrido | Cursor del potenciómetro en un riel: en ese extremo pone 3V3 en corto con GND | Cursor a GPIO0, extremos a 3V3 y GND |
| *Falla de actuador* con la bomba apagada | La luz ambiente llega a la LDR | Aislar LED y LDR con termorretráctil y presionar RST para recalibrar |
| `# LDR sin contraste` al arrancar | El LED no ilumina la LDR (polaridad, resistencia, alineación) | Revisar el LED y enfrentarlo a la LDR |
