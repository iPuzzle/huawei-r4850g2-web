#include "app.h"
#include "index_html.h"
#include "wifi_html.h"

// web.cpp — AsyncWebServer: дашборд, WebSocket, статус/trace JSON, маршрути, OTA
void buildStatusJson(char* buf, size_t n) {
  JsonDocument doc;
  doc["outV"]=ag.outV; doc["outA"]=ag.outA; doc["outW"]=ag.outW;
  doc["inV"]=ag.inV;   doc["inW"]=ag.inW;   doc["eff"]=ag.eff;
  doc["tOut"]=ag.tOut; doc["tIn"]=ag.tIn;   doc["maxA"]=ag.maxA;
  doc["units"]=ag.count;
  doc["spV"]=spVoltage; doc["spA"]=spCurrent;
  doc["output"]=spOutput; doc["can"]=canAlive();
  doc["fanRpm"]=ag.fanRpm; doc["fanDuty"]=ag.fanDuty; doc["fanSp"]=fanDutySp; doc["fanMode"]=fanMode;
  doc["defV"]=psuDefV; doc["defA"]=psuDefA;
  JsonArray arr = doc["u"].to<JsonArray>();
  for (int i = 1; i <= MAX_UNITS; i++) {
    if (!unitPresent(i)) continue;
    JsonObject o = arr.add<JsonObject>();
    o["i"]=i; o["on"]=unitOut[i]; o["v"]=u[i].outV; o["a"]=u[i].outA; o["t"]=u[i].tOut; o["rpm"]=u[i].fanRpm;
    o["vin"]=u[i].inV; o["hz"]=u[i].inFreq;
    o["acf"]=u[i].acFail; o["ot"]=u[i].overTemp; o["alm"]=u[i].alarm;
    o["b2"]=u[i].alarmBit2;
    if (u[i].reg8F[0]) o["r8f"]=u[i].reg8F;
    if (u[i].serial[0]) o["sn"]=u[i].serial;
    if (u[i].model[0])  o["mdl"]=u[i].model;
    if (u[i].hs)        o["slot"]=u[i].slot;
  }
  bool psuAlarm = false;
  for (int i = 1; i <= MAX_UNITS; i++)
    if (unitPresent(i) && (u[i].acFail || u[i].overTemp)) psuAlarm = true;
  doc["psuAlarm"] = psuAlarm;
  JsonObject mq = doc["mqtt"].to<JsonObject>();
  mq["on"]=mqttOn(); mq["conn"]=(bool)mqttConnected;
  mq["st"]=(int)mqttState;
  mq["rc"]=mqttReconnects; mq["pub"]=mqttPubCount; mq["cmd"]=mqttCmdCount;
  JsonObject dg = doc["diag"].to<JsonObject>();
  dg["can"]=canStateStr; dg["txe"]=canTxErrCnt; dg["rxe"]=canRxErrCnt;
  dg["txf"]=canTxFail; dg["boff"]=canBusOff;
  dg["quiet"]=(millis() < canQuietUntil) ? (int)((canQuietUntil - millis())/1000UL + 1) : 0;  // тихий старт, с
  if (lastErr[0]) { dg["err"]=lastErr; dg["errAge"]=(millis()-lastErrMs)/1000UL; }
  serializeJson(doc, buf, n);
}

// ---- WebSocket -------------------------------------------------------------
void handleCommand(const char* json) {
  JsonDocument d;
  if (deserializeJson(d, json)) return;
  const char* cmd = d["cmd"];
  if (!cmd) return;
  float val = d["value"] | 0.0f;
  if (!strcmp(cmd, "voltage"))      { spVoltage = constrain(val, VOLT_MIN, VOLT_MAX); applyVoltage(spVoltage); markSp(); }
  else if (!strcmp(cmd, "current")) { spCurrent = constrain(val, CURR_MIN, CURR_MAX * MAX_UNITS); applyCurrent(spCurrent); markSp(); }
  else if (!strcmp(cmd, "output"))  { spOutput  = (val != 0); applyOutput(spOutput); markSp(); }
  else if (!strcmp(cmd, "uout"))    { int i = d["i"] | 0; if (i >= 1 && i <= MAX_UNITS) { unitOut[i] = (val != 0); applyUnitOutput(i, spOutput && unitOut[i]); markSp(); } }
  else if (!strcmp(cmd, "fanmode")) { fanMode = (uint8_t)val; applyFan(); }
  else if (!strcmp(cmd, "fanduty")) { fanMode = 0; fanDutySp = constrain(val, 0.0f, 100.0f); applyFan(); }
  else if (!strcmp(cmd, "def_v"))    { psuDefV = constrain(val, VOLT_MIN, VOLT_MAX); psuDefSave(); }
  else if (!strcmp(cmd, "def_a"))    { psuDefA = constrain(val, 0.0f, CURR_MAX);   psuDefSave(); }
  else if (!strcmp(cmd, "def_write")){ writePsuDefaults(); }
  else if (!strcmp(cmd, "trace"))      { traceOn = (val != 0); return; }          // підписка на trace-пуші
  else if (!strcmp(cmd, "trace_clear")){ traceClear(); return; }                  // очистити й записати знову
  else if (!strcmp(cmd, "trace_roll")) { traceRolling = (val != 0); if (traceRolling) traceFrozen = false; return; }
  mqttPublishState();
}

void onWs(AsyncWebSocket*, AsyncWebSocketClient*, AwsEventType type, void*, uint8_t* data, size_t len) {
  if (type == WS_EVT_DATA) { data[len] = 0; handleCommand((char*)data); }
}

void pushStatus() {
  if (ws.count() == 0) return;
  char buf[1536];
  buildStatusJson(buf, sizeof(buf));
  ws.textAll(buf);
}

// CAN trace -> окреме WS-повідомлення (ключ "tr"), щоб не роздувати статус-JSON
void buildTraceJson(char* buf, size_t n) {
  JsonDocument doc;
  JsonObject tr = doc["tr"].to<JsonObject>();
  tr["froz"] = traceFrozen; tr["roll"] = traceRolling; tr["len"] = traceCount;
  tr["now"]  = (uint32_t)millis();
  tr["quiet"]= (millis() < canQuietUntil) ? (int)((canQuietUntil - millis())/1000UL + 1) : 0;
  JsonArray a = tr["f"].to<JsonArray>();
  int start = (traceCount < TRACE_LEN) ? 0 : traceHead;   // найстаріший кадр
  for (int k = 0; k < traceCount; k++) {
    Frame &fr = traceBuf[(start + k) % TRACE_LEN];
    JsonObject o = a.add<JsonObject>();
    o["t"] = fr.ms; o["x"] = fr.dir; o["dl"] = fr.dlc;
    char ids[9]; snprintf(ids, sizeof(ids), "%08lX", (unsigned long)fr.id); o["id"] = ids;
    char ds[17]; for (int j = 0; j < 8; j++) snprintf(ds + j*2, 3, "%02X", fr.d[j]); o["d"] = ds;
  }
  serializeJson(doc, buf, n);
}

void pushTrace() {
  if (!traceOn || ws.count() == 0) return;
  static char buf[4096];
  buildTraceJson(buf, sizeof(buf));
  ws.textAll(buf);
}

void otaBegin() {
  if (otaReady) return;
  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(webPassLoad().c_str());
  ArduinoOTA.onStart([]() { Serial.println(TR("[OTA] початок", "[OTA] start")); });
  ArduinoOTA.onEnd([]()   { Serial.println(TR("[OTA] готово",  "[OTA] done")); });
  ArduinoOTA.begin();
  otaReady = true;
}

void wifiRoutes() {
  bool guard = !apMode;                             // у режимі налаштування (AP) пароль не вимагаємо

  webAuth.setUsername(WEB_USER);
  webAuth.setPassword(webPassLoad().c_str());
  webAuth.setRealm("Huawei R4850");
  webAuth.setAuthFailureMessage(TR("Потрібна автентифікація", "Authentication required"));
  webAuth.setAuthType(AsyncAuthType::AUTH_BASIC);
  webAuth.generateHash();
  if (guard) ws.addMiddleware(&webAuth);            // WebSocket теж під паролем у STA

  { auto& h = server.on("/", HTTP_GET, [](AsyncWebServerRequest* r) {
      r->send_P(200, "text/html", apMode ? WIFI_HTML : INDEX_HTML);
    }); if (guard) h.addMiddleware(&webAuth); }
  { auto& h = server.on("/dashboard", HTTP_GET, [](AsyncWebServerRequest* r) { r->send_P(200, "text/html", INDEX_HTML); });
    if (guard) h.addMiddleware(&webAuth); }
  { auto& h = server.on("/wifi", HTTP_GET, [](AsyncWebServerRequest* r) { r->send_P(200, "text/html", WIFI_HTML); });
    if (guard) h.addMiddleware(&webAuth); }

  { auto& h = server.on("/wifi/scan", HTTP_GET, [](AsyncWebServerRequest* r) {
    JsonDocument d;
    d["ap"] = apMode;
    d["stored"] = wifiStored();
    d["mh"] = mqttHost; d["mt"] = mqttPort; d["mu"] = mqttUser;
    d["cur"] = (WiFi.status() == WL_CONNECTED) ? WiFi.SSID() : String("");
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) {
      d["scanning"] = true;
    } else if (n < 0) {                           // ще не сканували / помилка -> запустити
      WiFi.scanNetworks(true);
      d["scanning"] = true;
    } else {
      d["scanning"] = false;
      JsonArray a = d["nets"].to<JsonArray>();
      for (int i = 0; i < n && a.size() < 20; i++) {
        String s = WiFi.SSID(i);
        if (s.length() == 0) continue;
        bool dup = false;
        for (JsonObject o : a) if (s == o["ssid"].as<const char*>()) { dup = true; break; }
        if (dup) continue;
        JsonObject o = a.add<JsonObject>();
        o["ssid"] = s; o["rssi"] = WiFi.RSSI(i); o["enc"] = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
      }
      WiFi.scanDelete();
    }
    String out; serializeJson(d, out);
    r->send(200, "application/json", out);
  }); if (guard) h.addMiddleware(&webAuth); }

  { auto& h = server.on("/wifi/save", HTTP_POST, [](AsyncWebServerRequest* r) {
    String ssid = r->hasParam("ssid", true) ? r->getParam("ssid", true)->value() : "";
    String pass = r->hasParam("pass", true) ? r->getParam("pass", true)->value() : "";
    if (ssid.length() < 1 || ssid.length() > 32) { r->send(400, "application/json", "{\"ok\":false,\"err\":\"ssid\"}"); return; }
    if (pass.length() != 0 && (pass.length() < 8 || pass.length() > 63)) { r->send(400, "application/json", "{\"ok\":false,\"err\":\"pass\"}"); return; }
    bool hasMqtt = r->hasParam("mh", true);
    String mh = hasMqtt ? r->getParam("mh", true)->value() : "";
    String mu = r->hasParam("mu", true) ? r->getParam("mu", true)->value() : "";
    String mp = r->hasParam("mp", true) ? r->getParam("mp", true)->value() : "";
    long mt = r->hasParam("mt", true) ? r->getParam("mt", true)->value().toInt() : MQTT_PORT;
    mh.trim();
    if (mh.length() > 64 || mu.length() > 64 || mp.length() > 64) { r->send(400, "application/json", "{\"ok\":false,\"err\":\"mqtt\"}"); return; }
    if (mh.length() > 0 && (mt < 1 || mt > 65535)) { r->send(400, "application/json", "{\"ok\":false,\"err\":\"port\"}"); return; }
    wifiSave(ssid, pass);
    if (hasMqtt) {                                  // порожній логін = анонімно; порожній пароль = лишити старий
      Preferences p; p.begin("wifi", false);
      p.putString("mh", mh);
      if (mh.length() > 0) p.putUShort("mt", (uint16_t)mt);
      if (mu.length() == 0) { p.remove("mu"); p.remove("mp"); }
      else { p.putString("mu", mu); if (mp.length()) p.putString("mp", mp); }
      p.end();
    }
    Serial.printf(TR("[WiFi] збережено '%s', перезавантаження\n", "[WiFi] saved '%s', rebooting\n"), ssid.c_str());
    r->send(200, "application/json", "{\"ok\":true}");
    restartAt = millis() + 1500;
  }); if (guard) h.addMiddleware(&webAuth); }

  { auto& h = server.on("/wifi/forget", HTTP_POST, [](AsyncWebServerRequest* r) {
    wifiForget();
    Serial.println(TR("[WiFi] збережені параметри видалено, перезавантаження", "[WiFi] saved credentials cleared, rebooting"));
    r->send(200, "application/json", "{\"ok\":true}");
    restartAt = millis() + 1500;
  }); if (guard) h.addMiddleware(&webAuth); }

  // Зміна пароля вебінтерфейсу (p=новий, мін. 6 символів) -> перезавантаження
  { auto& h = server.on("/api/password", HTTP_POST, [](AsyncWebServerRequest* r) {
    if (!r->hasParam("p", true)) { r->send(400, "application/json", "{\"ok\":false}"); return; }
    String p = r->getParam("p", true)->value();
    if (p.length() < 6) { r->send(400, "application/json", "{\"ok\":false,\"err\":\"short\"}"); return; }
    webPassSave(p);
    Serial.println(TR("[WEB] пароль змінено, перезавантаження", "[WEB] password changed, rebooting"));
    r->send(200, "application/json", "{\"ok\":true}");
    restartAt = millis() + 1500;
  }); if (guard) h.addMiddleware(&webAuth); }

  // Зміна лише MQTT — без Wi-Fi і БЕЗ перезавантаження (застосовується на льоту).
  // Порожній хост = MQTT вимкнено; порожній логін = анонімно; порожній пароль = лишити старий.
  { auto& h = server.on("/api/mqtt", HTTP_POST, [](AsyncWebServerRequest* r) {
    String mh = r->hasParam("mh", true) ? r->getParam("mh", true)->value() : "";
    String mu = r->hasParam("mu", true) ? r->getParam("mu", true)->value() : "";
    String mp = r->hasParam("mp", true) ? r->getParam("mp", true)->value() : "";
    long mt = r->hasParam("mt", true) ? r->getParam("mt", true)->value().toInt() : mqttPort;
    mh.trim();
    if (mh.length() > 64 || mu.length() > 64 || mp.length() > 64) { r->send(400, "application/json", "{\"ok\":false,\"err\":\"mqtt\"}"); return; }
    if (mh.length() > 0 && (mt < 1 || mt > 65535)) { r->send(400, "application/json", "{\"ok\":false,\"err\":\"port\"}"); return; }
    { Preferences p; p.begin("wifi", false);
      p.putString("mh", mh);
      if (mh.length() > 0) p.putUShort("mt", (uint16_t)mt);
      if (mu.length() == 0) { p.remove("mu"); p.remove("mp"); }
      else { p.putString("mu", mu); if (mp.length()) p.putString("mp", mp); }
      p.end(); }
    mqttConfigLoad();                               // перечитати глобали з NVS
    mqttApplyLive();                                // застосувати без перезавантаження
    Serial.println(TR("[MQTT] налаштування оновлено (без ребуту)", "[MQTT] settings updated (no reboot)"));
    r->send(200, "application/json", "{\"ok\":true}");
  }); if (guard) h.addMiddleware(&webAuth); }

  // Просте перезавантаження контролера: нічого не пишемо ні в NVS, ні в модулі.
  { auto& h = server.on("/api/reboot", HTTP_POST, [](AsyncWebServerRequest* r) {
    Serial.println(TR("[WEB] перезавантаження за запитом", "[WEB] reboot requested"));
    r->send(200, "application/json", "{\"ok\":true}");
    restartAt = millis() + 1500;
  }); if (guard) h.addMiddleware(&webAuth); }

  // OTA через браузер: завантаження firmware.bin, потім перезавантаження
  { auto& h = server.on("/update", HTTP_POST,
    [](AsyncWebServerRequest* r) {
      bool ok = !Update.hasError();
      r->send(ok ? 200 : 500, "text/plain; charset=utf-8", ok ? "OK" : Update.errorString());
      if (ok) restartAt = millis() + 1500;
    },
    [](AsyncWebServerRequest* r, const String& fn, size_t index, uint8_t* data, size_t len, bool final) {
      if (index == 0) {
        Serial.printf(TR("[OTA] веб-оновлення: %s\n", "[OTA] web update: %s\n"), fn.c_str());
        if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) Serial.println(Update.errorString());
      }
      if (!Update.hasError() && Update.write(data, len) != len) Serial.println(Update.errorString());
      if (final) {
        if (Update.end(true)) Serial.printf(TR("[OTA] записано %u байт\n", "[OTA] wrote %u bytes\n"), (unsigned)(index + len));
        else Serial.println(Update.errorString());
      }
    }); if (guard) h.addMiddleware(&webAuth); }

  // captive portal: будь-який невідомий запит у режимі AP -> сторінка налаштування
  server.onNotFound([](AsyncWebServerRequest* r) {
    if (apMode) r->redirect("http://" + WiFi.softAPIP().toString() + "/");
    else r->send(404, "text/plain", "Not found");
  });
}
