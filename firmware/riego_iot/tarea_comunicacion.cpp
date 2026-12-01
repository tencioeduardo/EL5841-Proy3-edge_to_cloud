// =====================================================================
//  Tarea C · Comunicación (prioridad 1, la más baja; ciclo de 100 ms)
//  Única tarea que usa la red. Cada ciclo avanza un paso; no hay
//  bucles while(!connected). Si un intento de conexión tarda, solo
//  se detiene esta tarea: A y B tienen más prioridad y siguen a tiempo.
//
//  También atiende los comandos del monitor serie y vuelca las
//  mediciones (líneas J, E, R, S) para los scripts de mediciones/.
// =====================================================================
#include "compartido.h"
#include <WiFi.h>
#include <PubSubClient.h>
#include "secrets.h"

#define T_TELEMETRIA "v1/devices/me/telemetry"
#define T_ATRIBUTOS  "v1/devices/me/attributes"
#define T_RPC_SUB    "v1/devices/me/rpc/request/+"
#define T_RPC_RESP   "v1/devices/me/rpc/response/"

enum EstadoRed { SIN_WIFI, SIN_MQTT, CONECTADO };
static const char *NOMBRE_ESTADO[] = { "SIN_WIFI", "SIN_MQTT", "CONECTADO" };

static WiFiClient   red;
static PubSubClient mqtt(red);
static EstadoRed    est = SIN_WIFI;
static char         json[MQTT_BUFFER];        // fuera de la pila

static IPAddress ipServidor;
static bool      ipResuelta = false;
static uint8_t   fallosSeguidos = 0;
static bool      ntpIniciado = false;

static uint32_t tCaida = 0;           // millis() cuando se detectó la caída
static uint32_t tWifiOk = 0;
static uint32_t tUltimoIntento = 0;
static uint32_t tUltimoBegin = 0;
static uint32_t tUltimoEstado = 0;
static uint32_t tUltimoDiag = 0;
static uint32_t tUltimaS = 0;

// Últimas muestras publicadas: se reenvían si se detecta un corte,
// porque pudieron quedar en un socket que ya no llegaba al servidor.
static Muestra  recientes[MUESTRAS_RECIENTES];
static uint32_t nRecientes = 0;

static uint32_t versionPublicada = 0;
static int      modoPub = -1, umbralPub = -1, periodoPub = -1;
static uint32_t registrosLeidos = 0;
static Muestra  ultimaMuestra = {};

// ---------------------------------------------------------------------
static EstadoControl leerEstado() {
  EstadoControl e = {};
  if (tomar(mtxConfig)) { e = estado; xSemaphoreGive(mtxConfig); }
  return e;
}

static int valores(char *out, size_t n, const Muestra &m) {
  if (!isnan(m.temp))   // hay al menos una lectura válida del DHT22
    return snprintf(out, n, "{\"humedadSuelo\":%u,\"temperatura\":%.1f,\"humedadAire\":%.1f}",
                    m.hSuelo, m.temp, m.hAire);
  return snprintf(out, n, "{\"humedadSuelo\":%u}", m.hSuelo);
}

static bool publicarMuestra(const Muestra &m) {
  char v[128];
  valores(v, sizeof(v), m);
  if (m.tsMs) snprintf(json, sizeof(json), "{\"ts\":%llu,\"values\":%s}", m.tsMs, v);
  else        snprintf(json, sizeof(json), "%s", v);
  return mqtt.publish(T_TELEMETRIA, json);
}

static void guardarReciente(const Muestra &m) {
  if (!m.tsMs) return;                       // sin ts se duplicaría
  if (nRecientes < MUESTRAS_RECIENTES) { recientes[nRecientes++] = m; return; }
  memmove(recientes, recientes + 1, sizeof(Muestra) * (MUESTRAS_RECIENTES - 1));
  recientes[MUESTRAS_RECIENTES - 1] = m;
}

static void aRespaldo(const Muestra &m) {
  if (xQueueSend(qRespaldo, &m, pdMS_TO_TICKS(10)) != pdTRUE) perdidasRespaldo = perdidasRespaldo + 1;
}

static void alCaerConexion(const char *motivo) {
  tCaida = millis();
  for (uint32_t i = 0; i < nRecientes; i++) aRespaldo(recientes[i]);
  logSerie("E,%lu,CAIDA,%s,reenviadas=%lu", tCaida, motivo, nRecientes);
  nRecientes = 0;
  mqtt.disconnect();
}

// ---------------- Publicación de estado y atributos -------------------
static void publicarEstado(bool forzar) {
  EstadoControl e = leerEstado();
  uint32_t ahora = millis();
  if (forzar || e.version != versionPublicada || ahora - tUltimoEstado >= ESTADO_CADA_MS) {
    char v[96];
    snprintf(v, sizeof(v), "{\"bomba\":%s,\"bombaReal\":%s,\"fallaBomba\":%s}",
             e.bomba ? "true" : "false", e.bombaReal ? "true" : "false", e.falla ? "true" : "false");
    uint64_t ts = ahoraEpochMs();
    if (ts) snprintf(json, sizeof(json), "{\"ts\":%llu,\"values\":%s}", ts, v);
    else    snprintf(json, sizeof(json), "%s", v);
    if (mqtt.publish(T_TELEMETRIA, json)) { versionPublicada = e.version; tUltimoEstado = ahora; }
  }
  if (forzar || modoPub != e.manual || umbralPub != e.umbral || periodoPub != e.periodoPubS) {
    snprintf(json, sizeof(json), "{\"modo\":\"%s\",\"umbral\":%u,\"periodo\":%u}",
             e.manual ? "manual" : "auto", e.umbral, e.periodoPubS);
    if (mqtt.publish(T_ATRIBUTOS, json)) {
      modoPub = e.manual; umbralPub = e.umbral; periodoPub = e.periodoPubS;
    }
  }
}

static void publicarDiagnostico() {
  snprintf(json, sizeof(json),
           "{\"rssi\":%d,\"pendientes\":%lu,\"perdidas\":%lu,\"ip\":\"%s\"}",
           WiFi.RSSI(), respaldoPendientes(), perdidasTelemetria + perdidasRespaldo,
           WiFi.localIP().toString().c_str());
  mqtt.publish(T_ATRIBUTOS, json);
}

// Envía un lote del respaldo por ciclo, para no acaparar la tarea.
static void vaciarRespaldo() {
  static Muestra lote[LOTE_RESPALDO];
  uint32_t primera = 0;
  uint32_t n = respaldoCopiar(lote, LOTE_RESPALDO, &primera);   // mutex corto
  if (n == 0) return;
  // Con el mutex ya liberado se arma y publica el lote (regla 3).
  size_t pos = 0;
  uint32_t conTs = 0;
  json[pos++] = '[';
  for (uint32_t i = 0; i < n; i++) {
    if (!lote[i].tsMs) continue;
    char v[128];
    valores(v, sizeof(v), lote[i]);
    pos += snprintf(json + pos, sizeof(json) - pos, "%s{\"ts\":%llu,\"values\":%s}",
                    conTs ? "," : "", lote[i].tsMs, v);
    conTs++;
  }
  json[pos++] = ']';
  json[pos] = '\0';
  bool ok = true;
  if (conTs) ok = mqtt.publish(T_TELEMETRIA, json);
  for (uint32_t i = 0; ok && i < n; i++)          // muestras sin hora: una a una
    if (!lote[i].tsMs) ok = publicarMuestra(lote[i]);
  if (ok) {
    respaldoDescartarHasta(primera + n);
    if (respaldoPendientes() == 0) logSerie("E,%lu,RESPALDO_VACIO", millis());
  }
}

// ---------------- RPC --------------------------------------------------
// Convierte el parámetro a entero: true/false, "auto"/"manual", números.
static int32_t paramEntero(const char *p) {
  while (*p == ' ') p++;
  if (*p == '"') {
    p++;
    if (!strncmp(p, "manual", 6) || !strncmp(p, "true", 4)) return 1;
    if (!strncmp(p, "auto", 4)   || !strncmp(p, "false", 5)) return 0;
    return atoi(p);
  }
  if (!strncmp(p, "true", 4))  return 1;
  if (!strncmp(p, "false", 5)) return 0;
  return atoi(p);
}

static void alRecibir(char *topic, byte *payload, unsigned int len) {
  uint32_t tRecibido = millis();
  // Copia antes de publicar: PubSubClient reutiliza su buffer interno.
  char id[16] = "0";
  const char *barra = strrchr(topic, '/');
  if (barra) strlcpy(id, barra + 1, sizeof(id));
  char cuerpo[256];
  unsigned int n = len < sizeof(cuerpo) - 1 ? len : sizeof(cuerpo) - 1;
  memcpy(cuerpo, payload, n);
  cuerpo[n] = '\0';

  char metodo[24] = "";
  const char *pm = strstr(cuerpo, "\"method\"");
  if (pm && (pm = strchr(pm + 8, '"'))) {
    const char *finM = strchr(pm + 1, '"');
    if (finM) {
      size_t l = finM - pm - 1;
      if (l >= sizeof(metodo)) l = sizeof(metodo) - 1;
      memcpy(metodo, pm + 1, l);
      metodo[l] = '\0';
    }
  }
  const char *pp = strstr(cuerpo, "\"params\"");
  int32_t valor = pp ? paramEntero(strchr(pp + 8, ':') + 1) : 0;

  Comando cmd = { 0, valor };
  char resp[128];
  if (!strcmp(metodo, "setBomba")) {
    cmd.tipo = CMD_SET_BOMBA;
    snprintf(resp, sizeof(resp), "{\"bomba\":%s}", valor ? "true" : "false");
  } else if (!strcmp(metodo, "setModo")) {
    cmd.tipo = CMD_SET_MODO;
    snprintf(resp, sizeof(resp), "{\"modo\":\"%s\"}", valor ? "manual" : "auto");
  } else if (!strcmp(metodo, "setUmbral")) {
    cmd.tipo = CMD_SET_UMBRAL;
    if (valor < UMBRAL_MIN || valor > UMBRAL_MAX) {
      cmd.tipo = 0;
      snprintf(resp, sizeof(resp), "{\"error\":\"umbral fuera de %d-%d\"}", UMBRAL_MIN, UMBRAL_MAX);
    } else {
      snprintf(resp, sizeof(resp), "{\"umbral\":%ld}", (long)valor);
    }
  } else if (!strcmp(metodo, "setPeriodo")) {
    cmd.tipo = CMD_SET_PERIODO;
    snprintf(resp, sizeof(resp), "{\"periodo\":%ld}", (long)valor);
  } else if (!strcmp(metodo, "getValue")) {          // estado inicial del interruptor
    EstadoControl e = leerEstado();
    snprintf(resp, sizeof(resp), "%s", e.bomba ? "true" : "false");
  } else if (!strcmp(metodo, "getEstado")) {
    EstadoControl e = leerEstado();
    snprintf(resp, sizeof(resp), "{\"bomba\":%s,\"bombaReal\":%s,\"modo\":\"%s\",\"umbral\":%u}",
             e.bomba ? "true" : "false", e.bombaReal ? "true" : "false",
             e.manual ? "manual" : "auto", e.umbral);
  } else {
    snprintf(resp, sizeof(resp), "{\"error\":\"metodo desconocido\"}");
  }

  if (cmd.tipo && xQueueSend(qComandos, &cmd, 0) != pdTRUE)
    snprintf(resp, sizeof(resp), "{\"error\":\"cola de comandos llena\"}");

  char topicResp[48];
  snprintf(topicResp, sizeof(topicResp), T_RPC_RESP "%s", id);
  mqtt.publish(topicResp, resp);
  logSerie("R,%lu,%s,%ld,%lu", tRecibido, metodo, (long)valor, millis() - tRecibido);
}

// ---------------- Conexión ----------------------------------------------
static void intentarMqtt() {
  tUltimoIntento = millis();
  if (!ipResuelta || fallosSeguidos >= 3) {         // DNS una vez (o tras 3 fallos)
    uint32_t t0 = millis();
    if (WiFi.hostByName(TB_HOST, ipServidor) != 1) {
      logSerie("E,%lu,DNS_FALLO,%lu", millis(), millis() - t0);
      return;
    }
    ipResuelta = true;
    fallosSeguidos = 0;
    mqtt.setServer(ipServidor, TB_PORT);
  }
  uint32_t t0 = millis();
  bool ok = mqtt.connect(MQTT_CLIENT_ID, TB_TOKEN, nullptr);
  uint32_t dur = millis() - t0;
  logSerie("E,%lu,MQTT_INTENTO,%lu,%d,%d", millis(), dur, ok, mqtt.state());
  if (!ok) { fallosSeguidos++; return; }

  fallosSeguidos = 0;
  mqtt.subscribe(T_RPC_SUB);
  est = CONECTADO;
  logSerie("E,%lu,MQTT_OK,desde_caida=%lu,desde_wifi=%lu,pendientes=%lu",
           millis(), tCaida ? millis() - tCaida : 0, millis() - tWifiOk, respaldoPendientes());
  publicarEstado(true);
  publicarDiagnostico();
}

static void pasoMaquinaEstados() {
  bool wifiOk = WiFi.status() == WL_CONNECTED;
  uint32_t ahora = millis();
  switch (est) {
    case SIN_WIFI:
      if (wifiOk) {
        est = SIN_MQTT;
        tWifiOk = ahora;
        tUltimoIntento = 0;                          // intenta MQTT ya
        logSerie("E,%lu,WIFI_OK,%s,rssi=%d,desde_caida=%lu", ahora,
                 WiFi.localIP().toString().c_str(), WiFi.RSSI(), tCaida ? ahora - tCaida : 0);
        if (!ntpIniciado) { configTime(0, 0, NTP_1, NTP_2); ntpIniciado = true; }
      } else if (ahora - tUltimoBegin >= REINICIO_WIFI_MS) {
        // Respaldo por si autoReconnect no se recupera tras un corte largo
        WiFi.disconnect();
        WiFi.begin(WIFI_SSID, WIFI_PASS);
        tUltimoBegin = ahora;
        logSerie("E,%lu,WIFI_REINICIO", ahora);
      }
      break;

    case SIN_MQTT:
      if (!wifiOk) {
        est = SIN_WIFI; tUltimoBegin = ahora;
        if (!tCaida || tCaida < tWifiOk) tCaida = ahora;
        logSerie("E,%lu,WIFI_CAIDO", ahora);
      } else if (tUltimoIntento == 0 || ahora - tUltimoIntento >= REINTENTO_MQTT_MS) {
        intentarMqtt();
      }
      break;

    case CONECTADO:
      if (!wifiOk) {
        alCaerConexion("wifi");
        est = SIN_WIFI; tUltimoBegin = ahora;
      } else if (!mqtt.connected()) {
        alCaerConexion("mqtt");
        est = SIN_MQTT; tUltimoIntento = ahora;
      } else {
        mqtt.loop();                                 // recibe RPC (alRecibir)
      }
      break;
  }
}

// ---------------- Telemetría --------------------------------------------
static void procesarMuestras() {
  Muestra m;
  while (xQueueReceive(qTelemetria, &m, 0) == pdTRUE) {
    ultimaMuestra = m;
    uint8_t periodo = estado.periodoPubS ? estado.periodoPubS : 1;  // lectura atómica de 1 B
    if (m.seq % periodo != 0) continue;              // solo las que tocan publicar
    if (est == CONECTADO && mqtt.connected() && publicarMuestra(m)) guardarReciente(m);
    else aRespaldo(m);                               // tarea D la guarda
  }
}

// ---------------- Monitor serie y mediciones -----------------------------
static void imprimirS() {
  logSerie("S,%lu,%u,%u,%u,%u,%u,%lu,%lu,%lu,%lu,%lu,%lu,%d,%s",
           millis(),
           uxTaskGetStackHighWaterMark(hA), uxTaskGetStackHighWaterMark(hB),
           uxTaskGetStackHighWaterMark(hC), uxTaskGetStackHighWaterMark(hD),
           uxTaskGetStackHighWaterMark(hE),
           ESP.getFreeHeap(), ESP.getMinFreeHeap(),
           perdidasTelemetria, perdidasRespaldo, fallosMutex, respaldoPendientes(),
           WiFi.RSSI(), NOMBRE_ESTADO[est]);
}

static void volcarRegistrosA() {
  uint32_t escritos = registrosEscritos;
  if (escritos - registrosLeidos > REGISTROS_JITTER) {     // se perdieron registros
    logSerie("# J perdidos: %lu", escritos - registrosLeidos - REGISTROS_JITTER);
    registrosLeidos = escritos - REGISTROS_JITTER;
  }
  while (registrosLeidos < escritos) {
    RegistroA r = registrosA[registrosLeidos % REGISTROS_JITTER];
    logSerie("J,%lu,%lu,%ld,%lu", r.seq, r.tUs, (long)r.deltaUs, r.wcetUs);
    registrosLeidos++;
  }
}

static void enviarComando(uint8_t tipo, int32_t valor) {
  Comando c = { tipo, valor };
  if (xQueueSend(qComandos, &c, 0) != pdTRUE) logSerie("# qComandos llena");
}

static void atenderSerie() {
  static char linea[48];
  static uint8_t n = 0;
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\r') continue;
    if (ch != '\n' && n < sizeof(linea) - 1) { linea[n++] = ch; continue; }
    linea[n] = '\0';
    n = 0;
    if (!strcmp(linea, "log 1"))      { registroActivo = true;  registrosLeidos = registrosEscritos; logSerie("# registro activo"); }
    else if (!strcmp(linea, "log 0")) { registroActivo = false; logSerie("# registro detenido"); }
    else if (!strncmp(linea, "periodo ", 8)) enviarComando(CMD_SET_PERIODO, atoi(linea + 8));
    else if (!strncmp(linea, "umbral ", 7))  enviarComando(CMD_SET_UMBRAL, atoi(linea + 7));
    else if (!strcmp(linea, "manual"))       enviarComando(CMD_SET_MODO, 1);
    else if (!strcmp(linea, "auto"))         enviarComando(CMD_SET_MODO, 0);
    else if (!strcmp(linea, "bomba 1"))      enviarComando(CMD_SET_BOMBA, 1);
    else if (!strcmp(linea, "bomba 0"))      enviarComando(CMD_SET_BOMBA, 0);
    else if (!strcmp(linea, "stats"))        imprimirS();
    else if (!strcmp(linea, "estado") || !strcmp(linea, "cal")) {
      EstadoControl e = leerEstado();
      logSerie("# red=%s rssi=%d ip=%s | suelo=%u%% (pot %u mV) temp=%.1f hAire=%.1f dht=%s",
               NOMBRE_ESTADO[est], WiFi.RSSI(), WiFi.localIP().toString().c_str(),
               ultimaMuestra.hSuelo, analogReadMilliVolts(PIN_POT), ultimaMuestra.temp,
               ultimaMuestra.hAire, (ultimaMuestra.flags & FLAG_DHT_OK) ? "ok" : "error");
      logSerie("# modo=%s umbral=%u bomba=%u real=%u falla=%u ldr=%u mV (umbral %u) periodo=%us pendientes=%lu",
               e.manual ? "manual" : "auto", e.umbral, e.bomba, e.bombaReal, e.falla,
               e.ldrMv, e.ldrUmbralMv, e.periodoPubS, respaldoPendientes());
    }
    else if (linea[0]) {
      logSerie("# Comandos: estado | log 1 | log 0 | stats | periodo N | umbral N | auto | manual | bomba 1 | bomba 0");
    }
  }
}

static void ledDeRed() {
  static uint8_t ciclos = 0;
  static bool encendido = false;
  if (est == CONECTADO) { digitalWrite(PIN_LED_RED, LOW); return; }   // fijo
  if (++ciclos >= 5) { ciclos = 0; encendido = !encendido; }          // parpadeo
  digitalWrite(PIN_LED_RED, encendido ? LOW : HIGH);
}

// ---------------- Tarea ---------------------------------------------------
void tareaComunicacion(void *) {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
#if TX_POTENCIA_REDUCIDA
  WiFi.setTxPower(WIFI_POWER_8_5dBm);         // después de begin(), arreglo de la Super Mini
#endif
  tUltimoBegin = millis();

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  red.setConnectionTimeout(MQTT_SOCKET_TIMEOUT_S * 1000);   // límite del TCP connect
#endif
  mqtt.setBufferSize(MQTT_BUFFER);
  mqtt.setKeepAlive(MQTT_KEEPALIVE_S);
  mqtt.setSocketTimeout(MQTT_SOCKET_TIMEOUT_S);
  mqtt.setCallback(alRecibir);

  for (;;) {
    atenderSerie();
    pasoMaquinaEstados();
    procesarMuestras();
    if (est == CONECTADO && mqtt.connected()) {
      vaciarRespaldo();
      publicarEstado(false);
      if (millis() - tUltimoDiag >= ESTADO_CADA_MS) { publicarDiagnostico(); tUltimoDiag = millis(); }
    }
    if (registroActivo) {
      volcarRegistrosA();
      if (millis() - tUltimaS >= 10000) { imprimirS(); tUltimaS = millis(); }
    }
    ledDeRed();
    // vTaskDelay y no vTaskDelayUntil: tras un intento de conexión largo,
    // C no debe ejecutar ciclos atrasados en ráfaga.
    vTaskDelay(pdMS_TO_TICKS(CICLO_C_MS));
  }
}
