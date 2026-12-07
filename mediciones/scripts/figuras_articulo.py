#!/usr/bin/env python3
"""Figura de jitter para el artículo (E3), a partir de los mismos registros.

Dibuja, para cada condición de prueba, la fracción de activaciones de la
tarea A cuyo |jitter| supera cada valor (curva de excedencia, ejes log).
Así se ven a la vez el comportamiento típico y los pocos casos extremos,
que en un histograma lineal quedan ocultos.

Uso:
    python figuras_articulo.py --serie ../datos/sesion_20261205_*.csv
Salida:
    ../figuras/jitter_excedencia.png
"""
import argparse
import os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

import analizar  # reutiliza la lectura y la división por tramos

CONDICIONES = [            # tramo(s) del registro -> etiqueta en la figura
    (("sin carga",), "Sin carga (publicación cada 5 s)"),
    (("carga",), "Publicación cada 1 s"),
    (("cortes", "P07"), "Con cortes de red"),
    (("P08",), "Operación continua de 1 h"),
]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--serie", nargs="+", required=True)
    args = ap.parse_args()

    jitter = analizar.analizar_serie(analizar.leer_serie(args.serie))[0]
    fig, ax = plt.subplots(figsize=(3.5, 3.2))
    for tramos, etiqueta in CONDICIONES:
        datos = sorted(abs(j) / 1000 for t in tramos for _, j in jitter.get(t, []))
        if not datos:
            continue
        n = len(datos)
        frac = [(n - k) / n for k in range(n)]          # fracción con |jitter| >= x
        ax.step([max(x, 1e-3) for x in datos], frac, where="post", label=f"{etiqueta} (n={n})", lw=1.2)
    ax.axvline(5, ls="--", color="gray", lw=0.8)
    ax.text(5.4, 0.5, "5 ms", fontsize=7, color="gray")
    ax.set_xscale("log")
    ax.set_yscale("log")
    ax.set_xlabel("|Jitter| de activación de la tarea A (ms)", fontsize=8)
    ax.set_ylabel("Fracción de activaciones ≥ x", fontsize=8)
    ax.tick_params(labelsize=7)
    ax.legend(fontsize=6, loc="lower center", bbox_to_anchor=(0.5, 1.02), ncol=1, frameon=False)
    fig.tight_layout()
    salida = os.path.join(analizar.FIG, "jitter_excedencia.png")
    fig.savefig(salida, dpi=300)
    print("Figura:", os.path.normpath(salida))


if __name__ == "__main__":
    main()
