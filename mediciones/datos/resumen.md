# Resumen de mediciones

| Métrica | Valor | Requerimiento | ¿Cumple? |
| --- | --- | --- | --- |
| Jitter máximo de A | 30.74 ms (6653 activaciones) | ≤ 5 ms (RNF-01) | No |
| · tramo «verif_dht_inicio» | media 33 µs, p99 456 µs, máx 457 µs (n=30) | | |
| · tramo «sin carga» | media 9 µs, p99 16 µs, máx 943 µs (n=600) | | |
| · tramo «carga» | media 7 µs, p99 17 µs, máx 768 µs (n=600) | | |
| · tramo «cortes» | media 92 µs, p99 926 µs, máx 30743 µs (n=1123) | | |
| · tramo «P07» | media 7 µs, p99 168 µs, máx 840 µs (n=699) | | |
| · tramo «P08» | media 8 µs, p99 134 µs, máx 2155 µs (n=3601) | | |
| WCET de A (con DHT / sin DHT) | 30.31 ms / 7.77 ms | estimado 6 / 0,2 ms | |
| Bloqueo máximo de C por intento MQTT | 855 ms | ≤ 3000 ms (RNF-05) | Sí |
| Reconexión tras volver el AP | media 4.3 s, máx 6.4 s (13 cortes) | ≤ 15 s (RNF-03) | Sí |
| Detección del corte | media 1.1 s | — | |
| Uso máximo de pila | A 19 %, B 46 %, C 33 %, D 12 %, E 12 % | ≤ 75 % (RNF-06) | Sí |
| Heap libre mínimo | 153 KB | > 50 KB (RNF-06) | Sí |
| Pérdidas (cola A→C / respaldo) y fallos de mutex | 0 / 92 / 0 | 0 | |
| Latencia RPC (ida y vuelta) | p50 473 ms, p95 664 ms, máx 670 ms (n=20) | p95 < 1000 ms (RNF-02) | Sí |
