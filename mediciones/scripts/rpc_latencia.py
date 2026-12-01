#!/usr/bin/env python3
"""Prueba P-05: latencia de los comandos RPC (RNF-02: percentil 95 < 1 s).

Envía N comandos setBomba alternando encendido/apagado como RPC de dos
vías y mide, desde la PC, el tiempo hasta recibir la respuesta de la
placa (ida y vuelta: PC → nube → placa → nube → PC). Es una cota
superior de la latencia nube → placa y no mezcla relojes distintos.

Uso (con TB_USUARIO, TB_CLAVE y TB_DISPOSITIVO definidos):
    python rpc_latencia.py -n 20 --salida ../datos/rpc.csv
"""
import argparse
import csv
import statistics
import time

import tb_api


def percentil(datos, p):
    datos = sorted(datos)
    k = (len(datos) - 1) * p / 100
    i = int(k)
    return datos[i] if i + 1 >= len(datos) else datos[i] + (datos[i + 1] - datos[i]) * (k - i)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-n", type=int, default=20)
    ap.add_argument("--pausa", type=float, default=2.0, help="segundos entre comandos")
    ap.add_argument("--salida", default="../datos/rpc.csv")
    args = ap.parse_args()

    url, usuario, clave, disp = tb_api.config()
    s = tb_api.sesion(url, usuario, clave)

    filas, tiempos = [], []
    for i in range(args.n):
        valor = i % 2 == 0
        t0 = time.perf_counter()
        codigo, cuerpo = tb_api.rpc(s, url, disp, "setBomba", valor)
        ms = (time.perf_counter() - t0) * 1000
        ok = codigo == 200
        filas.append([i + 1, int(time.time() * 1000), valor, codigo, round(ms, 1), cuerpo.strip()])
        if ok:
            tiempos.append(ms)
        print(f"{i + 1:2d}  setBomba({str(valor).lower():5s})  {codigo}  {ms:7.1f} ms  {cuerpo.strip()}")
        time.sleep(args.pausa)

    tb_api.rpc(s, url, disp, "setModo", "auto")          # deja el sistema en automático
    with open(args.salida, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["n", "pc_ms", "valor", "http", "rtt_ms", "respuesta"])
        w.writerows(filas)

    if tiempos:
        print(f"\nCorrectos: {len(tiempos)}/{args.n}")
        print(f"p50 = {statistics.median(tiempos):.0f} ms   p95 = {percentil(tiempos, 95):.0f} ms   "
              f"máx = {max(tiempos):.0f} ms")
        print("RNF-02 (p95 < 1000 ms):", "CUMPLE" if percentil(tiempos, 95) < 1000 else "NO CUMPLE")


if __name__ == "__main__":
    main()
