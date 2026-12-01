"""Acceso mínimo a la API REST de ThingsBoard (lo usan los otros scripts).

Credenciales por variables de entorno, para no escribirlas en el repo:
    TB_URL         https://thingsboard.cloud (por defecto)
    TB_USUARIO     correo de la cuenta de ThingsBoard
    TB_CLAVE       contraseña
    TB_DISPOSITIVO ID del dispositivo (botón "Copiar ID")
"""
import os
import sys

import requests  # pip install requests


def config():
    faltan = [v for v in ("TB_USUARIO", "TB_CLAVE", "TB_DISPOSITIVO") if not os.environ.get(v)]
    if faltan:
        sys.exit("Faltan variables de entorno: " + ", ".join(faltan))
    return (os.environ.get("TB_URL", "https://thingsboard.cloud").rstrip("/"),
            os.environ["TB_USUARIO"], os.environ["TB_CLAVE"], os.environ["TB_DISPOSITIVO"])


def sesion(url, usuario, clave):
    r = requests.post(f"{url}/api/auth/login", json={"username": usuario, "password": clave}, timeout=15)
    r.raise_for_status()
    s = requests.Session()
    s.headers["X-Authorization"] = "Bearer " + r.json()["token"]
    return s


def rpc(s, url, dispositivo, metodo, params, timeout_ms=5000):
    """RPC de dos vías: espera la respuesta del dispositivo."""
    r = s.post(f"{url}/api/rpc/twoway/{dispositivo}",
               json={"method": metodo, "params": params, "timeout": timeout_ms},
               timeout=timeout_ms / 1000 + 5)
    return r.status_code, (r.text or "")


def serie(s, url, dispositivo, clave, desde_ms, hasta_ms):
    r = s.get(f"{url}/api/plugins/telemetry/DEVICE/{dispositivo}/values/timeseries",
              params={"keys": clave, "startTs": desde_ms, "endTs": hasta_ms,
                      "limit": 100000, "orderBy": "ASC"}, timeout=30)
    r.raise_for_status()
    return [(int(p["ts"]), p["value"]) for p in r.json().get(clave, [])]
