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

    def abrir():
        # Abrir sin reiniciar la placa: con el USB nativo de la C3, la combinación
        # DTR=0/RTS=1 reinicia el chip. Se fija DTR=1 y RTS=0 antes de abrir.
        # write_timeout evita quedar bloqueado si la placa deja de leer.
        p = serial.Serial()
        p.port, p.baudrate, p.timeout, p.write_timeout = args.puerto, args.baudios, 0.2, 1
        p.dtr, p.rts = True, False
        p.open()
        return p

    conexion = {"puerto": abrir()}

    def enviar(texto):
        try:
            conexion["puerto"].write((texto + "\n").encode())
            return True
        except (serial.SerialException, OSError):
            return False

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
                if enviar(nota[1:]):
                    print(f">>> {nota[1:]}", flush=True)
                else:
                    print(f"--- no enviado (placa sin conexión): {nota[1:]}", flush=True)
                continue
            guardar("M," + nota)
            print(f"--- marca: {nota}", flush=True)

    def reconectar():
        # Al reiniciar la placa (RST, subida, corte de energía) el USB nativo
        # desaparece un momento: se reabre el puerto en cuanto vuelve.
        guardar("M,puerto_perdido")
        print("--- puerto perdido (¿reinicio de la placa?); esperando...", flush=True)
        try:
            conexion["puerto"].close()
        except (serial.SerialException, OSError):
            pass
        while True:
            time.sleep(0.3)
            try:
                conexion["puerto"] = abrir()
                break
            except (serial.SerialException, OSError):
                continue
        guardar("M,puerto_recuperado")
        print("--- puerto recuperado", flush=True)
        enviar("")                              # la primera línea tras abrir llega corrupta
        if args.log:
            enviar("log 1")

    enviar("")
    if args.log:
        time.sleep(0.5)
        enviar("log 1")
    threading.Thread(target=leer_teclado, daemon=True).start()
    print(f"Registrando en {args.salida}. Enter = marca, '!comando' = comando a la placa, Ctrl+C = salir.", flush=True)

    try:
        while True:
            try:
                crudo = conexion["puerto"].readline()
            except (serial.SerialException, OSError):
                reconectar()
                continue
            if not crudo:
                continue
            linea = crudo.decode("utf-8", errors="replace").strip()
            if not linea:
                continue
            guardar(linea)
            if not (args.silencio and linea.startswith("J,")):
                print(linea, flush=True)
    except KeyboardInterrupt:
        pass
    finally:
        if args.log:
            enviar("log 0")
        archivo.close()
        try:
            conexion["puerto"].close()
        except (serial.SerialException, OSError):
            pass
        print("Listo.", flush=True)


if __name__ == "__main__":
    main()
