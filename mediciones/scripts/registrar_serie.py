#!/usr/bin/env python3
"""Registra todo lo que imprime la placa por el puerto serie en un CSV.

Cada línea se guarda con la hora de la PC, para medir tiempos de
reconexión y comparar con lo que se hace a mano durante las pruebas.

Mientras corre, escriba una nota y presione Enter para dejar una marca
en el registro (por ejemplo "off" al apagar el router y "on" al
encenderlo, o "carga" al iniciar el ping). Las marcas se guardan como
líneas "M,<nota>". Ctrl+C termina.

Uso:
    python registrar_serie.py --puerto COM5 --salida ../datos/sesion1.csv
    python registrar_serie.py --puerto /dev/ttyACM0 --salida ../datos/sesion1.csv --log
"""
import argparse
import csv
import datetime as dt
import sys
import threading
import time

import serial  # pip install pyserial


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--puerto", required=True, help="COM5, /dev/ttyACM0, /dev/cu.usbmodem...")
    ap.add_argument("--salida", required=True, help="archivo .csv de salida")
    ap.add_argument("--baudios", type=int, default=115200)
    ap.add_argument("--log", action="store_true", help="envía 'log 1' al iniciar (jitter, pilas, etc.)")
    ap.add_argument("--silencio", action="store_true", help="no muestra las líneas J en pantalla")
    args = ap.parse_args()

    puerto = serial.Serial(args.puerto, args.baudios, timeout=0.2)
    archivo = open(args.salida, "w", newline="", encoding="utf-8")
    escritor = csv.writer(archivo)
    escritor.writerow(["pc_iso", "pc_ms", "linea"])
    candado = threading.Lock()

    def guardar(linea):
        ahora = time.time()
        with candado:
            escritor.writerow([dt.datetime.fromtimestamp(ahora).isoformat(timespec="milliseconds"),
                               int(ahora * 1000), linea])
            archivo.flush()

    def leer_teclado():
        for nota in sys.stdin:
            nota = nota.strip()
            if nota.startswith("!"):           # "!estado" envía un comando a la placa
                puerto.write((nota[1:] + "\n").encode())
                continue
            guardar("M," + nota)
            print(f"--- marca: {nota}")

    if args.log:
        time.sleep(0.5)
        puerto.write(b"log 1\n")
    threading.Thread(target=leer_teclado, daemon=True).start()
    print(f"Registrando en {args.salida}. Enter = marca, '!comando' = comando a la placa, Ctrl+C = salir.")

    try:
        while True:
            crudo = puerto.readline()
            if not crudo:
                continue
            linea = crudo.decode("utf-8", errors="replace").strip()
            if not linea:
                continue
            guardar(linea)
            if not (args.silencio and linea.startswith("J,")):
                print(linea)
    except KeyboardInterrupt:
        pass
    finally:
        if args.log:
            puerto.write(b"log 0\n")
        archivo.close()
        puerto.close()
        print("Listo.")


if __name__ == "__main__":
    main()
