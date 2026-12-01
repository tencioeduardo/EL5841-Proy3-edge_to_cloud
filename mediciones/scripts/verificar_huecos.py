#!/usr/bin/env python3
"""Pruebas P-06 y P-07: ¿quedaron huecos en ThingsBoard tras los cortes?

Descarga la serie humedadSuelo de los últimos N minutos y reporta los
intervalos entre muestras mayores que 1,5 veces el periodo esperado.
Si el respaldo funcionó, no debe haber huecos aunque hubo cortes.

Uso (con TB_USUARIO, TB_CLAVE y TB_DISPOSITIVO definidos):
    python verificar_huecos.py --minutos 20 --periodo 1 --salida ../datos/huecos.csv
"""
import argparse
import csv
import datetime as dt
import time

import tb_api


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--minutos", type=float, default=20)
    ap.add_argument("--periodo", type=float, default=1, help="periodo de publicación en s")
    ap.add_argument("--clave", default="humedadSuelo")
    ap.add_argument("--salida", default="../datos/huecos.csv")
    args = ap.parse_args()

    url, usuario, clave, disp = tb_api.config()
    s = tb_api.sesion(url, usuario, clave)
    hasta = int(time.time() * 1000)
    desde = hasta - int(args.minutos * 60000)
    puntos = tb_api.serie(s, url, disp, args.clave, desde, hasta)
    if len(puntos) < 2:
        print("Muy pocos datos en la ventana.")
        return

    limite = args.periodo * 1000 * 1.5
    huecos = []
    for (t0, _), (t1, _) in zip(puntos, puntos[1:]):
        if t1 - t0 > limite:
            faltan = round((t1 - t0) / (args.periodo * 1000)) - 1
            huecos.append((t0, t1, t1 - t0, faltan))

    esperadas = int((puntos[-1][0] - puntos[0][0]) / (args.periodo * 1000)) + 1
    print(f"Muestras en ThingsBoard: {len(puntos)} de {esperadas} esperadas en {args.minutos:g} min")
    for t0, t1, d, faltan in huecos:
        print(f"  hueco {dt.datetime.fromtimestamp(t0 / 1000):%H:%M:%S} → "
              f"{dt.datetime.fromtimestamp(t1 / 1000):%H:%M:%S}  ({d / 1000:.1f} s, ~{faltan} muestras)")
    print("Sin huecos." if not huecos else f"{len(huecos)} huecos, ~{sum(h[3] for h in huecos)} muestras faltantes.")

    with open(args.salida, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["desde_ms", "hasta_ms", "duracion_ms", "muestras_faltantes"])
        w.writerows(huecos)
        w.writerow([])
        w.writerow(["total_muestras", len(puntos), "esperadas", esperadas])


if __name__ == "__main__":
    main()
