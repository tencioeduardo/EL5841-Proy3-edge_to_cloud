#!/usr/bin/env python3
"""Analiza las mediciones y genera las gráficas y los números del artículo.

Entradas:
  --serie   uno o más CSV de registrar_serie.py (con "log 1" activo)
  --rpc     CSV de rpc_latencia.py (opcional)
  --huecos  CSV de verificar_huecos.py (opcional)

Salidas:
  ../figuras/*.png              gráficas para el artículo
  ../datos/resumen.md           tabla de resultados frente a los requerimientos
  ../../articulo/resultados.tex macros con los números (el artículo las usa)

Las marcas que se escriben en registrar_serie.py dividen el registro en
tramos: el jitter se calcula por tramo ("sin carga", "carga", "cortes"...).
Las marcas "off"/"on" (router apagado/encendido) sirven para medir la
detección del corte y el tiempo de reconexión.

Uso:
    python analizar.py --serie ../datos/sesion1.csv --rpc ../datos/rpc.csv --huecos ../datos/huecos.csv
"""
import argparse
import csv
import os
import statistics
from collections import OrderedDict, defaultdict

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

PERIODO_US = 1_000_000
PILAS = {"A": 3072, "B": 4096, "C": 8192, "D": 3072, "E": 3072}   # config.h
AQUI = os.path.dirname(os.path.abspath(__file__))
FIG = os.path.join(AQUI, "..", "figuras")
DATOS = os.path.join(AQUI, "..", "datos")
ARTICULO = os.path.join(AQUI, "..", "..", "articulo")


def percentil(d, p):
    d = sorted(d)
    if not d:
        return float("nan")
    k = (len(d) - 1) * p / 100
    i = int(k)
    return d[i] if i + 1 >= len(d) else d[i] + (d[i + 1] - d[i]) * (k - i)


def leer_serie(rutas):
    filas = []
    for ruta in rutas:
        with open(ruta, encoding="utf-8") as f:
            for r in csv.DictReader(f):
                filas.append((int(r["pc_ms"]), r["linea"]))
    filas.sort(key=lambda x: x[0])
    return filas


def kv(campos):
    """'desde_caida=1234' -> {'desde_caida': '1234'}"""
    return {c.split("=", 1)[0]: c.split("=", 1)[1] for c in campos if "=" in c}


def analizar_serie(filas):
    tramo = "inicio"
    jitter = OrderedDict()            # tramo -> [(seq, jitter_us)]
    wcet_dht, wcet_sin = [], []
    intentos, marcas, eventos, s_lineas = [], [], [], []
    vistos = set()                    # (arranque, seq): seq se reinicia con cada arranque
    arranque, ultimo_seq = 0, 0
    for pc_ms, linea in filas:
        p = linea.split(",")
        tipo = p[0]
        if linea.startswith("# Riego IoT"):   # mensaje de arranque del firmware
            arranque += 1
            ultimo_seq = 0
            continue
        if tipo == "M":
            nota = linea[2:].strip()
            marcas.append((pc_ms, nota))
            if nota.lower() not in ("on", "off", "encendido", "apagado"):
                tramo = nota or tramo
        elif tipo == "J" and len(p) >= 5:
            seq, delta, wcet = int(p[1]), int(p[3]), int(p[4])
            if seq + 10 < ultimo_seq:             # reinicio sin mensaje de arranque registrado
                arranque += 1
            ultimo_seq = seq
            if (arranque, seq) in vistos:         # registros repetidos al reiniciar "log 1"
                continue
            vistos.add((arranque, seq))
            if seq <= 1 or delta > 3 * PERIODO_US:     # primera activación o reinicio
                continue
            jitter.setdefault(tramo, []).append((seq, delta - PERIODO_US))
            (wcet_dht if seq % 2 == 1 else wcet_sin).append(wcet)
        elif tipo == "E" and len(p) >= 3:
            eventos.append((pc_ms, p[2], p[3:]))
            if p[2] == "MQTT_INTENTO" and len(p) >= 5:
                intentos.append(int(p[3]))
        elif tipo == "S" and len(p) >= 14:
            s_lineas.append(p)
    return jitter, wcet_dht, wcet_sin, intentos, marcas, eventos, s_lineas


def reconexiones(marcas, eventos):
    """Para cada 'on': tiempo hasta el siguiente MQTT_OK. Para cada 'off': hasta la detección.

    Solo cuenta el evento si ocurre antes de la marca siguiente: si se inició otro corte
    antes de reconectar, o la caída se detectó antes de la marca 'off', ese corte se omite.
    """
    reconex, deteccion = [], []
    cortes = [(t, n.lower()) for t, n in marcas if n.lower() in ("on", "encendido", "off", "apagado")]
    for i, (t, n) in enumerate(cortes):
        limite = cortes[i + 1][0] if i + 1 < len(cortes) else float("inf")
        if n in ("on", "encendido"):
            sig = [e for e in eventos if t < e[0] < limite and e[1] == "MQTT_OK"]
            if sig:
                reconex.append(sig[0][0] - t)
        else:
            sig = [e for e in eventos if t < e[0] < limite and e[1] in ("CAIDA", "WIFI_CAIDO")]
            if sig:
                deteccion.append(sig[0][0] - t)
    return reconex, deteccion


def uso_pilas(s_lineas):
    uso = {}
    for i, t in enumerate("ABCDE"):
        hwm_min = min(int(s[2 + i]) for s in s_lineas)
        uso[t] = 100 * (PILAS[t] - hwm_min) / PILAS[t]
    heap_min = min(int(s[8]) for s in s_lineas)
    ultima = s_lineas[-1]
    return uso, heap_min, int(ultima[9]), int(ultima[10]), int(ultima[11])


def fmt(x, dec=1):
    return "--" if x is None or x != x else f"{x:.{dec}f}".replace(".", "{,}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--serie", nargs="+", required=True)
    ap.add_argument("--rpc")
    ap.add_argument("--huecos")
    args = ap.parse_args()
    os.makedirs(FIG, exist_ok=True)
    os.makedirs(ARTICULO, exist_ok=True)

    jitter, wcet_dht, wcet_sin, intentos, marcas, eventos, s_lineas = analizar_serie(leer_serie(args.serie))
    reconex, deteccion = reconexiones(marcas, eventos)
    R = {}            # macros para el artículo
    resumen = ["# Resumen de mediciones", "",
               "| Métrica | Valor | Requerimiento | ¿Cumple? |", "| --- | --- | --- | --- |"]

    def fila(nombre, valor, req, cumple):
        resumen.append(f"| {nombre} | {valor} | {req} | {'Sí' if cumple else 'No'} |")

    # ---- Jitter de la tarea A (RNF-01) por tramo ----
    todos = []
    resumen_jitter = []
    for tramo, datos in jitter.items():
        j = [abs(x[1]) for x in datos]
        todos += j
        resumen_jitter.append((tramo, len(j), statistics.mean(j), percentil(j, 99), max(j)))
    if todos:
        jmax = max(todos) / 1000
        R["JitterMaxMs"] = fmt(jmax, 2)
        R["JitterPnoventaynueveMs"] = fmt(percentil(todos, 99) / 1000, 3)
        R["JitterMedioUs"] = fmt(statistics.mean(todos), 0)
        R["ActivacionesA"] = str(len(todos))
        fila("Jitter máximo de A", f"{jmax:.2f} ms ({len(todos)} activaciones)", "≤ 5 ms (RNF-01)", jmax <= 5)
        for tramo, n, media, p99, mx in resumen_jitter:
            resumen.append(f"| · tramo «{tramo}» | media {media:.0f} µs, p99 {p99:.0f} µs, máx {mx:.0f} µs (n={n}) | | |")

        fig, ax = plt.subplots(figsize=(6, 3))
        for tramo, datos in jitter.items():
            ax.hist([x[1] / 1000 for x in datos], bins=40, alpha=0.6, label=tramo)
        ax.set_xlabel("Jitter de activación de la tarea A (ms)")
        ax.set_ylabel("Activaciones")
        ax.legend(fontsize=8)
        fig.tight_layout()
        fig.savefig(os.path.join(FIG, "jitter_hist.png"), dpi=200)
        plt.close(fig)

        fig, ax = plt.subplots(figsize=(6, 2.6))
        for tramo, datos in jitter.items():
            ax.plot([x[0] for x in datos], [x[1] / 1000 for x in datos], ".", ms=2, label=tramo)
        ax.set_xlabel("Muestra (s)")
        ax.set_ylabel("Jitter (ms)")
        ax.legend(fontsize=8, markerscale=4)
        fig.tight_layout()
        fig.savefig(os.path.join(FIG, "jitter_tiempo.png"), dpi=200)
        plt.close(fig)

    # ---- WCET de la tarea A ----
    if wcet_dht:
        R["WcetADhtMs"] = fmt(max(wcet_dht) / 1000, 2)
        R["WcetASinDhtMs"] = fmt(max(wcet_sin) / 1000, 2) if wcet_sin else "--"
        resumen.append(f"| WCET de A (con DHT / sin DHT) | {max(wcet_dht) / 1000:.2f} ms / "
                       f"{(max(wcet_sin) / 1000 if wcet_sin else float('nan')):.2f} ms | estimado 6 / 0,2 ms | |")

    # ---- Conexión (RNF-03, RNF-05) ----
    if intentos:
        R["IntentoMaxMs"] = str(max(intentos))
        fila("Bloqueo máximo de C por intento MQTT", f"{max(intentos)} ms", "≤ 3000 ms (RNF-05)", max(intentos) <= 3000)
    if reconex:
        R["ReconexMaxS"] = fmt(max(reconex) / 1000)
        R["ReconexMediaS"] = fmt(statistics.mean(reconex) / 1000)
        R["Cortes"] = str(len(reconex))
        fila("Reconexión tras volver el AP", f"media {statistics.mean(reconex) / 1000:.1f} s, "
             f"máx {max(reconex) / 1000:.1f} s ({len(reconex)} cortes)", "≤ 15 s (RNF-03)", max(reconex) <= 15000)
    if deteccion:
        R["DeteccionMediaS"] = fmt(statistics.mean(deteccion) / 1000)
        resumen.append(f"| Detección del corte | media {statistics.mean(deteccion) / 1000:.1f} s | — | |")

    # ---- Pilas y memoria (RNF-06) ----
    if s_lineas:
        uso, heap_min, perd_tel, perd_resp, f_mutex = uso_pilas(s_lineas)
        R["PilaMaxPct"] = fmt(max(uso.values()), 0)
        R["HeapMinKB"] = fmt(heap_min / 1024, 0)
        R["PerdidasCola"] = str(perd_tel)
        R["PerdidasRespaldo"] = str(perd_resp)
        R["FallosMutex"] = str(f_mutex)
        fila("Uso máximo de pila", ", ".join(f"{t} {u:.0f} %" for t, u in uso.items()),
             "≤ 75 % (RNF-06)", max(uso.values()) <= 75)
        fila("Heap libre mínimo", f"{heap_min / 1024:.0f} KB", "> 50 KB (RNF-06)", heap_min > 50 * 1024)
        resumen.append(f"| Pérdidas (cola A→C / respaldo) y fallos de mutex | {perd_tel} / {perd_resp} / {f_mutex} | 0 | |")
        fig, ax = plt.subplots(figsize=(4, 2.4))
        ax.bar(list(uso), list(uso.values()), color="#1F6FB2")
        ax.axhline(75, ls="--", color="gray", lw=1)
        ax.set_ylabel("Pila usada (%)")
        ax.set_xlabel("Tarea")
        fig.tight_layout()
        fig.savefig(os.path.join(FIG, "pilas.png"), dpi=200)
        plt.close(fig)

    # ---- RPC (RNF-02) ----
    if args.rpc:
        with open(args.rpc, encoding="utf-8") as f:
            rtt = [float(r["rtt_ms"]) for r in csv.DictReader(f) if r["http"] == "200"]
        if rtt:
            R["RpcPcincuentaMs"] = fmt(statistics.median(rtt), 0)
            R["RpcPnoventaycincoMs"] = fmt(percentil(rtt, 95), 0)
            R["RpcMaxMs"] = fmt(max(rtt), 0)
            R["RpcN"] = str(len(rtt))
            fila("Latencia RPC (ida y vuelta)", f"p50 {statistics.median(rtt):.0f} ms, p95 {percentil(rtt, 95):.0f} ms, "
                 f"máx {max(rtt):.0f} ms (n={len(rtt)})", "p95 < 1000 ms (RNF-02)", percentil(rtt, 95) < 1000)
            fig, ax = plt.subplots(figsize=(4, 2.4))
            ax.hist(rtt, bins=15, color="#1F6FB2")
            ax.axvline(1000, ls="--", color="gray", lw=1)
            ax.set_xlabel("Latencia RPC ida y vuelta (ms)")
            ax.set_ylabel("Comandos")
            fig.tight_layout()
            fig.savefig(os.path.join(FIG, "rpc_latencia.png"), dpi=200)
            plt.close(fig)

    # ---- Huecos en ThingsBoard (RNF-04) ----
    if args.huecos:
        with open(args.huecos, encoding="utf-8") as f:
            filas = [r for r in csv.reader(f) if r]
        faltantes = sum(int(r[3]) for r in filas[1:] if r[0].isdigit())
        R["MuestrasPerdidas"] = str(faltantes)
        fila("Muestras faltantes en ThingsBoard", str(faltantes), "0 en cortes de 30 s (RNF-04)", faltantes == 0)

    with open(os.path.join(DATOS, "resumen.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(resumen) + "\n")
    with open(os.path.join(ARTICULO, "resultados.tex"), "w", encoding="utf-8") as f:
        f.write("% Generado por mediciones/scripts/analizar.py: no editar a mano\n")
        for k, v in R.items():
            f.write(f"\\renewcommand{{\\Res{k}}}{{{v}}}\n")
    print("\n".join(resumen))
    print(f"\nFiguras en {os.path.normpath(FIG)}; macros en {os.path.normpath(os.path.join(ARTICULO, 'resultados.tex'))}")


if __name__ == "__main__":
    main()
