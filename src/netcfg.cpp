#include "app.h"

// netcfg.cpp — Wi-Fi: підключення, точка доступу, captive, скидання
bool wifiConnect(const String& ssid, const String& pass) {
  WiFi.begin(ssid.c_str(), pass.c_str());
  Serial.print(TR("[WiFi] підключення", "[WiFi] connecting"));
  for (int i = 0; i < WIFI_CONNECT_TIMEOUT_S * 4 && WiFi.status() != WL_CONNECTED; i++) { delay(250); Serial.print("."); }
  Serial.println();
  return WiFi.status() == WL_CONNECTED;
}

void wifiOnConnected() {
  Serial.print("[WiFi] IP: "); Serial.println(WiFi.localIP());
  if (MDNS.begin(HOSTNAME)) Serial.printf("[mDNS] http://%s.local\n", HOSTNAME);
  otaBegin();                                     // мережеве OTA доступне в режимі STA
}

void wifiStartAp() {
  WiFi.disconnect(false);                         // перестати шукати збережену мережу
  WiFi.mode(WIFI_AP_STA);                         // STA лишається для сканування мереж
  bool pw = strlen(AP_PASSWORD) >= 8;
  WiFi.softAP(AP_SSID, pw ? AP_PASSWORD : nullptr);
  dnsServer.start(53, "*", WiFi.softAPIP());
  apMode = true;
  Serial.printf(TR("[WiFi] точка доступу '%s' -> http://%s\n", "[WiFi] access point '%s' -> http://%s\n"),
                AP_SSID, WiFi.softAPIP().toString().c_str());
}

void wifiStopAp() {
  dnsServer.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  apMode = false;
}

// Кнопка on/off, утримувана при старті, скидає збережений Wi-Fi.
bool wifiResetHeld() {
#if BUTTONS_ENABLED
  delay(20);
  unsigned long t0 = millis();
  while (digitalRead(BTN_ONOFF_PIN) == LOW) {
    if (millis() - t0 >= WIFI_RESET_HOLD_MS) return true;
    delay(10);
  }
#endif
  return false;
}

// Викликати з loop(): відкладений рестарт, DNS порталу і періодична повторна
// спроба підключення до роутера (лише поки до точки ніхто не підключений).
void wifiTick() {
  unsigned long now = millis();
  if (restartAt && now >= restartAt) ESP.restart();
  if (!apMode) return;
  dnsServer.processNextRequest();

  static unsigned long tTry = 0, tStart = 0;
  static bool trying = false;
  if (trying) {
    if (WiFi.status() == WL_CONNECTED) {
      trying = false; wifiStopAp(); wifiOnConnected();
    } else if (now - tStart > WIFI_CONNECT_TIMEOUT_S * 1000UL) {
      trying = false; WiFi.disconnect(false); tTry = now;
    }
    return;
  }
  String s, p;
  if (now - tTry >= 60000 && WiFi.softAPgetStationNum() == 0 && wifiLoad(s, p)) {
    tTry = now; tStart = now; trying = true;
    WiFi.begin(s.c_str(), p.c_str());
  }
}
