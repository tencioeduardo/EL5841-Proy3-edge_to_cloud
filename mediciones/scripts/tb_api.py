"""Acceso mínimo a la API REST de ThingsBoard (lo usan los otros scripts).

Credenciales por variables de entorno, para no escribirlas en el repo:
    TB_URL         https://thingsboard.cloud (por defecto)
    TB_DISPOSITIVO ID del dispositivo (botón "Copiar ID")
                   La API de ThingsBoard Cloud acepta como máximo 50 000 puntos por consulta.
y una de estas dos formas de autenticarse:
    TB_JWT         token de la sesión web (Perfil → "Copiar token JWT"); sirve para
                   cuentas que inician sesión con GitHub o Google. Vence en unas horas.
    TB_USUARIO + TB_CLAVE   correo y contraseña de la cuenta.
"""
import os
import sys

import requests  # pip install requests


def config():
    faltan = [] if os.environ.get("TB_DISPOSITIVO") else ["TB_DISPOSITIVO"]
    if not os.environ.get("TB_JWT"):
        faltan += [v for v in ("TB_USUARIO", "TB_CLAVE") if not os.environ.get(v)]
    if faltan:
        sys.exit("Faltan variables de entorno: " + ", ".join(faltan) + " (o TB_JWT en lugar de usuario y clave)")
    return (os.environ.get("TB_URL", "https://thingsboard.cloud").rstrip("/"),
            os.environ.get("TB_USUARIO"), os.environ.get("TB_CLAVE"), os.environ["TB_DISPOSITIVO"])


def sesion(url, usuario, clave):
    token = os.environ.get("TB_JWT")
    if not token:
        r = requests.post(f"{url}/api/auth/login", json={"username": usuario, "password": clave}, timeout=15)
        r.raise_for_status()
        token = r.json()["token"]
    token = token.strip()
    if token.lower().startswith("bearer "):
        token = token[7:]
    s = requests.Session()
    s.headers["X-Authorization"] = "Bearer " + token
    r = s.get(f"{url}/api/auth/user", timeout=15)       # valida el token antes de medir
    if r.status_code == 401:
        sys.exit("ThingsBoard rechazó el token (401): copie uno nuevo desde el perfil.")
    r.raise_for_status()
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
                      "limit": 50000, "orderBy": "ASC"}, timeout=30)
    r.raise_for_status()
    return [(int(p["ts"]), p["value"]) for p in r.json().get(clave, [])]
