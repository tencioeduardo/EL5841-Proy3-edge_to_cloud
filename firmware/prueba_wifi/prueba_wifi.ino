// =====================================================================
//  prueba_wifi.ino — Prueba P-00: enlace Wi-Fi de la ESP32-C3 Super Mini
//  EL5841 Taller de Sistemas Embebidos · ITCR · II Semestre 2026
//
//  Programa independiente del firmware del proyecto. Sirve para decidir
//  si la placa tiene el problema de antena conocido de la Super Mini:
//    - Escanea las redes y muestra la intensidad de señal (RSSI).
//    - Se conecta, mide el tiempo de conexión y la señal cada 2 s.
//    - Registra cada corte, su motivo y el tiempo de reconexión.
//    - Permite comparar potencia normal y reducida (comando "tx 1").
//
//  Uso: copiar ../riego_iot/secrets.example.h como secrets.h en esta
//  carpeta, completar WIFI_SSID y WIFI_PASS, compilar y abrir el monitor.
//  Comandos (escribir y Enter): ayuda, estado, scan, tx 0, tx 1, ap,
//  resumen, reset.
// =====================================================================
#include <WiFi.h>
#include "secrets.h"

#define PIN_LED            8      // LED integrado, activo en bajo
#define REINICIO_WIFI_MS   15000  // mismo respaldo que el firmware del proyecto
#define PERIODO_RSSI_MS    2000
#define MAX_CORTES         20
#define LIMITE_RECONEXION  15000  // criterio de aceptación de P-00 (ms)

static bool txReducida = false;

static volatile bool     conectado = false;
static volatile uint32_t tInicioConexion = 0;   // begin() inicial o tras "tx"
static volatile uint32_t tCaida = 0;            // momento del corte
static volatile uint32_t tMarcaAp = 0;          // comando "ap": el AP volvió
static volatile uint32_t tUltimoBegin = 0;
static volatile uint32_t intentosFallidos = 0;
static volatile uint8_t  ultimaRazon = 0;

static uint32_t caidaMs[MAX_CORTES];        // tiempo total sin conexión
static uint32_t reconexionMs[MAX_CORTES];   // desde "ap" hasta tener IP (0 = sin marca)
static volatile uint8_t nCortes = 0;

static int  rssiMin = 0, rssiMax = -127;
static long rssiSuma = 0;
static uint32_t rssiN = 0;

// ---------------------------------------------------------------------
static const char *nombreRazon(uint8_t r) {
  switch (r) {
    case 2:   return "AUTH_EXPIRE (autenticación vencida; señal débil)";
    case 3:   return "AUTH_LEAVE (el AP cerró la sesión)";
    case 4:   return "ASSOC_EXPIRE (asociación vencida)";
    case 8:   return "ASSOC_LEAVE (desconexión pedida por la placa)";
    case 15:  return "4WAY_HANDSHAKE_TIMEOUT (clave incorrecta o señal débil)";
    case 200: return "BEACON_TIMEOUT (se perdió la señal del AP)";
    case 201: return "NO_AP_FOUND (AP apagado, fuera de alcance o en 5 GHz)";
    case 202: return "AUTH_FAIL (clave incorrecta o señal débil)";
    case 203: return "ASSOC_FAIL";
    case 204: return "HANDSHAKE_TIMEOUT (clave incorrecta o señal débil)";
    case 205: return "CONNECTION_FAIL";
    default:  return "otro";
  }
}

static void aplicarPotencia() {
  WiFi.setTxPower(txReducida ? WIFI_POWER_8_5dBm : WIFI_POWER_19_5dBm);
}

static void conectar() {
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  aplicarPotencia();                 // después de begin(), como en el firmware
  tUltimoBegin = millis();
}

// Se ejecuta en la tarea de eventos de Wi-Fi: solo actualiza variables e imprime.
static void alEventoWifi(arduino_event_id_t ev, arduino_event_info_t info) {
  uint32_t t = millis();
  if (ev == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
    conectado = true;
    digitalWrite(PIN_LED, LOW);
    if (tCaida) {
      uint32_t fuera  = t - tCaida;
      uint32_t desdeAp = (tMarcaAp > tCaida) ? t - tMarcaAp : 0;
      if (nCortes < MAX_CORTES) { caidaMs[nCortes] = fuera; reconexionMs[nCortes] = desdeAp; nCortes++; }
      if (desdeAp)
        Serial.printf("[%7.1f s] RECONECTADO: %.1f s desde 'ap' (%.1f s sin conexión) %s\n",
                      t / 1000.0, desdeAp / 1000.0, fuera / 1000.0,
                      desdeAp <= LIMITE_RECONEXION ? "OK" : "LENTO");
      else
        Serial.printf("[%7.1f s] RECONECTADO tras %.1f s sin conexión (escriba 'ap' al encender el AP para medir desde ahí)\n",
                      t / 1000.0, fuera / 1000.0);
      tCaida = 0;
      tMarcaAp = 0;
    } else {
      Serial.printf("[%7.1f s] CONECTADO en %.1f s, IP %s, potencia %.1f dBm\n",
                    t / 1000.0, (t - tInicioConexion) / 1000.0,
                    WiFi.localIP().toString().c_str(), WiFi.getTxPower() / 4.0);
    }
  } else if (ev == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    ultimaRazon = info.wifi_sta_disconnected.reason;
    if (conectado) {
      conectado = false;
      tCaida = t;
      tUltimoBegin = t;
      digitalWrite(PIN_LED, HIGH);
      Serial.printf("[%7.1f s] CORTE: %u %s\n", t / 1000.0, ultimaRazon, nombreRazon(ultimaRazon));
    } else if (ultimaRazon != 8) {   // 8 = desconexión pedida por este programa
      intentosFallidos = intentosFallidos + 1;
      Serial.printf("[%7.1f s] intento fallido: %u %s\n", t / 1000.0, ultimaRazon, nombreRazon(ultimaRazon));
    }
  }
}

// ---------------------------------------------------------------------
static void escanear() {
  Serial.println("# Escaneando redes (unos 3 s)...");
  int n = WiFi.scanNetworks();
  bool encontrada = false;
  for (int i = 0; i < n; i++) {
    bool esLaRed = (WiFi.SSID(i) == WIFI_SSID);
    encontrada |= esLaRed;
    Serial.printf("#   %-28s canal %2ld  %4ld dBm%s\n", WiFi.SSID(i).c_str(),
                  (long)WiFi.channel(i), (long)WiFi.RSSI(i), esLaRed ? "   <-- red de la prueba" : "");
  }
  if (!encontrada)
    Serial.printf("# AVISO: no se ve '%s'. ¿Está encendida, en 2,4 GHz y bien escrita en secrets.h?\n", WIFI_SSID);
  WiFi.scanDelete();
}

static void reiniciarEstadisticas() {
  nCortes = 0; intentosFallidos = 0;
  rssiMin = 0; rssiMax = -127; rssiSuma = 0; rssiN = 0;
  Serial.println("# Estadísticas reiniciadas");
}

static void resumen() {
  Serial.println("# ================= RESUMEN P-00 =================");
  Serial.printf("# Potencia de transmisión: %s (%.1f dBm)\n",
                txReducida ? "reducida" : "normal", WiFi.getTxPower() / 4.0);
  if (rssiN)
    Serial.printf("# RSSI: mín %d, prom %ld, máx %d dBm (%lu lecturas)\n",
                  rssiMin, rssiSuma / (long)rssiN, rssiMax, (unsigned long)rssiN);
  Serial.printf("# Intentos de conexión fallidos: %lu\n", (unsigned long)intentosFallidos);
  Serial.printf("# Cortes registrados: %u\n", nCortes);
  uint32_t maxAp = 0, sumaAp = 0, conMarca = 0, lentos = 0;
  for (uint8_t i = 0; i < nCortes; i++) {
    Serial.printf("#   corte %2u: %5.1f s sin conexión", i + 1, caidaMs[i] / 1000.0);
    if (reconexionMs[i]) {
      Serial.printf(", %5.1f s desde 'ap'\n", reconexionMs[i] / 1000.0);
      conMarca++; sumaAp += reconexionMs[i];
      if (reconexionMs[i] > maxAp) maxAp = reconexionMs[i];
      if (reconexionMs[i] > LIMITE_RECONEXION) lentos++;
    } else {
      Serial.println(", sin marca 'ap'");
    }
  }
  if (conMarca) {
    Serial.printf("# Reconexión desde 'ap': prom %.1f s, máx %.1f s\n",
                  sumaAp / 1000.0 / conMarca, maxAp / 1000.0);
    bool cumple = (lentos == 0 && conMarca >= 10);
    Serial.printf("# Criterio P-00 (10 de 10 en <= 15 s): %s\n",
                  cumple ? "CUMPLE" : (conMarca < 10 ? "faltan cortes" : "NO CUMPLE"));
  }
  Serial.println("# ================================================");
}

static void ayuda() {
  Serial.println("# Comandos: estado | scan | tx 0 (potencia normal) | tx 1 (reducida 8,5 dBm)");
  Serial.println("#           ap (escríbalo al volver a encender el AP) | resumen | reset");
}

static void atenderSerie() {
  static char linea[32];
  static uint8_t n = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c != '\n' && n < sizeof(linea) - 1) { linea[n++] = c; continue; }
    linea[n] = '\0'; n = 0;
    if (!strcmp(linea, "ap")) {
      tMarcaAp = millis();
      Serial.printf("[%7.1f s] marca: AP encendido\n", tMarcaAp / 1000.0);
    } else if (!strcmp(linea, "tx 0") || !strcmp(linea, "tx 1")) {
      txReducida = (linea[3] == '1');
      Serial.printf("# Cambiando a potencia %s y reconectando...\n", txReducida ? "reducida" : "normal");
      conectado = false; tCaida = 0;
      WiFi.disconnect();
      delay(200);
      tInicioConexion = millis();
      conectar();
    } else if (!strcmp(linea, "scan"))    escanear();
    else if (!strcmp(linea, "resumen"))   resumen();
    else if (!strcmp(linea, "reset"))     reiniciarEstadisticas();
    else if (!strcmp(linea, "estado")) {
      Serial.printf("# %s | RSSI %d dBm | potencia %.1f dBm | cortes %u | último motivo %u\n",
                    conectado ? "conectado" : "SIN CONEXIÓN", conectado ? WiFi.RSSI() : 0,
                    WiFi.getTxPower() / 4.0, nCortes, ultimaRazon);
    }
    else if (linea[0]) ayuda();
  }
}

// ---------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 5000) delay(10);   // espera el monitor serie
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);

  Serial.println("\n# Prueba P-00 · Wi-Fi de la ESP32-C3 Super Mini");
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.onEvent(alEventoWifi);
  escanear();
  ayuda();
  tInicioConexion = millis();
  conectar();
}

void loop() {
  static uint32_t tRssi = 0, tLed = 0;
  atenderSerie();
  uint32_t ahora = millis();

  if (conectado && ahora - tRssi >= PERIODO_RSSI_MS) {
    tRssi = ahora;
    int r = WiFi.RSSI();
    if (r < 0) {
      if (r < rssiMin || rssiN == 0) rssiMin = r;
      if (r > rssiMax) rssiMax = r;
      rssiSuma += r; rssiN++;
      int barras = constrain((r + 95) / 5, 0, 12);     // -95 dBm = 0, -35 dBm = 12
      char barra[13]; memset(barra, '#', barras); barra[barras] = '\0';
      Serial.printf("[%7.1f s] RSSI %4d dBm %-12s\n", ahora / 1000.0, r, barra);
    }
  }

  if (!conectado) {
    static bool ledEncendido = false;
    if (ahora - tLed >= 250) { tLed = ahora; ledEncendido = !ledEncendido; digitalWrite(PIN_LED, ledEncendido ? LOW : HIGH); }
    if (ahora - tUltimoBegin >= REINICIO_WIFI_MS) {     // respaldo si no reconecta solo
      Serial.printf("[%7.1f s] reintento manual de conexión\n", ahora / 1000.0);
      WiFi.disconnect();
      conectar();
    }
  }
  delay(20);
}
