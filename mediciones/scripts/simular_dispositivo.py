#!/usr/bin/env python3
"""Simula la placa en la PC: publica en ThingsBoard igual que el firmware
y responde los mismos RPC. Sirve para armar y probar el dashboard, los
widgets y las alarmas sin tener la placa.

Uso:
    python simular_dispositivo.py --token ACCESS_TOKEN
    python simular_dispositivo.py --token ACCESS_TOKEN --periodo 1 --minutos 5

Ctrl+C termina. Por defecto se detiene solo a los 10 minutos, para no
gastar la cuota del plan gratuito.
"""
import argparse
import json
import math
import random
import time

import paho.mqtt.client as mqtt  # pip install paho-mqtt


class Simulador:
    def __init__(self, periodo):
        self.manual, self.bomba, self.umbral, self.periodo = False, False, 35, periodo
        self.suelo, self.version, self.version_pub = 50.0, 1, 0

    def paso(self, t):
        # La tierra se seca sola y sube cuando la bomba está encendida
        self.suelo += 1.5 if self.bomba else -0.4
        self.suelo = max(0.0, min(100.0, self.suelo))
        if not self.manual:
            antes = self.bomba
            if not self.bomba and self.suelo < self.umbral:
                self.bomba = True
            elif self.bomba and self.suelo > self.umbral + 5:
                self.bomba = False
            if antes != self.bomba:
                self.version += 1
        temp = 27 + 3 * math.sin(t / 120) + random.uniform(-0.2, 0.2)
        return {"humedadSuelo": round(self.suelo), "temperatura": round(temp, 1),
                "humedadAire": round(70 + random.uniform(-2, 2), 1)}

    def rpc(self, metodo, params):
        def entero(p):
            if isinstance(p, bool):
                return int(p)
            if isinstance(p, str):
                return 1 if p in ("manual", "true") else 0 if p in ("auto", "false") else int(float(p))
            return int(p)

        if metodo == "setBomba":
            self.manual, self.bomba = True, bool(entero(params))
            r = {"bomba": self.bomba}
        elif metodo == "setModo":
            self.manual = bool(entero(params))
            r = {"modo": "manual" if self.manual else "auto"}
        elif metodo == "setUmbral":
            v = entero(params)
            if not 5 <= v <= 90:
                return {"error": "umbral fuera de 5-90"}
            self.umbral = v
            r = {"umbral": v}
        elif metodo == "setPeriodo":
            self.periodo = max(1, min(60, entero(params)))
            r = {"periodo": self.periodo}
        elif metodo == "getValue":
            return self.bomba
        elif metodo == "getEstado":
            return {"bomba": self.bomba, "bombaReal": self.bomba,
                    "modo": "manual" if self.manual else "auto", "umbral": self.umbral}
        else:
            return {"error": "metodo desconocido"}
        self.version += 1
        return r


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--token", required=True)
    ap.add_argument("--host", default="thingsboard.cloud")
    ap.add_argument("--puerto", type=int, default=1883)
    ap.add_argument("--periodo", type=int, default=5)
    ap.add_argument("--minutos", type=float, default=10)
    args = ap.parse_args()

    sim = Simulador(args.periodo)
    try:
        cliente = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="riego-simulador")
    except AttributeError:                       # paho-mqtt 1.x
        cliente = mqtt.Client(client_id="riego-simulador")
    cliente.username_pw_set(args.token)

    def al_conectar(c, *_):
        c.subscribe("v1/devices/me/rpc/request/+")
        print("Conectado a", args.host)

    def al_recibir(c, _u, msg):
        rid = msg.topic.rsplit("/", 1)[-1]
        cuerpo = json.loads(msg.payload or b"{}")
        resp = sim.rpc(cuerpo.get("method", ""), cuerpo.get("params"))
        c.publish("v1/devices/me/rpc/response/" + rid, json.dumps(resp))
        print(f"RPC {cuerpo.get('method')}({cuerpo.get('params')}) -> {resp}")

    cliente.on_connect, cliente.on_message = al_conectar, al_recibir
    cliente.connect(args.host, args.puerto, keepalive=30)
    cliente.loop_start()

    fin = time.time() + args.minutos * 60
    seq, ultimo_estado = 0, 0
    try:
        while time.time() < fin:
            time.sleep(1)
            seq += 1
            valores = sim.paso(seq)
            ts = int(time.time() * 1000)
            if seq % sim.periodo == 0:
                cliente.publish("v1/devices/me/telemetry", json.dumps({"ts": ts, "values": valores}))
            if sim.version != sim.version_pub or time.time() - ultimo_estado > 60:
                cliente.publish("v1/devices/me/telemetry", json.dumps(
                    {"ts": ts, "values": {"bomba": sim.bomba, "bombaReal": sim.bomba, "fallaBomba": False}}))
                cliente.publish("v1/devices/me/attributes", json.dumps(
                    {"modo": "manual" if sim.manual else "auto", "umbral": sim.umbral,
                     "periodo": sim.periodo, "rssi": -60, "pendientes": 0, "perdidas": 0}))
                sim.version_pub, ultimo_estado = sim.version, time.time()
            if seq % 10 == 0:
                print(f"suelo={valores['humedadSuelo']}%  bomba={sim.bomba}  "
                      f"modo={'manual' if sim.manual else 'auto'}  umbral={sim.umbral}")
    except KeyboardInterrupt:
        pass
    cliente.loop_stop()
    cliente.disconnect()
    print("Simulación terminada.")


if __name__ == "__main__":
    main()
