#include "app.h"

// main.cpp — ініціалізація та головний цикл
void setup() {
  Serial.begin(115200);
  delay(200);

  // Аварійний перезапуск (паніка / watchdog / просідання живлення) показуємо як
  // «останню помилку»: видно на дашборді та в HA без серійного монітора.
  const char* why = nullptr;
  switch (esp_reset_reason()) {
    case ESP_RST_PANIC:    why = "panic";         break;
    case ESP_RST_INT_WDT:  why = "int watchdog";  break;
    case ESP_RST_TASK_WDT: why = "task watchdog"; break;
    case ESP_RST_WDT:      why = "watchdog";      break;
    case ESP_RST_BROWNOUT: why = "brownout";      break;
    default: break;                               // штатний старт: живлення, кнопка, програмний рестарт
  }
  if (why) { char m[48]; snprintf(m, sizeof(m), TR("Збій, рестарт: %s", "Fault, restart: %s"), why); logError(m); }

  oledInit();
  buttonsInit();
  spLoad();              // відновити збережені напругу/струм/вихід з NVS

  twaiInit();
  canQuietUntil = millis() + CAN_QUIET_START_MS;   // тихий старт: даємо модулям розподілити адреси
  if (CAN_QUIET_START_MS)
    Serial.printf(TR("[CAN] тихий старт %lu мс\n", "[CAN] quiet start %lu ms\n"), (unsigned long)CAN_QUIET_START_MS);

  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  if (wifiResetHeld()) {                              // кнопка утримана -> скинути Wi-Fi
    wifiForget();
    Serial.println(TR("[WiFi] скинуто кнопкою", "[WiFi] reset by button"));
    wifiStartAp();
  } else {
    String ssid, pass;
    if (wifiLoad(ssid, pass) && wifiConnect(ssid, pass)) wifiOnConnected();
    else wifiStartAp();                               // немає параметрів або не підключились
  }

  ws.onEvent(onWs);
  server.addHandler(&ws);
  wifiRoutes();
  server.begin();

  mqttConfigLoad();
  mqttBegin();           // MQTT у власній задачі: недоступний брокер не зупиняє loop() (CAN, веб, OLED)

  delay(500);
  resendSetpoints();   // початкові значення
}

void loop() {
  canPoll();
  computeAgg();

  // тихе вікно минуло -> застосувати робочі setpoint-и (перший раз після старту)
  if (!canStarted && millis() >= canQuietUntil) { canStarted = true; resendSetpoints(); }

  // При зміні кількості онлайн-модулів перерахувати ліміт струму на модуль
  static int prevUnits = -1;
  if (ag.count != prevUnits) { prevUnits = ag.count; if (ag.count > 0) applyCurrent(spCurrent); }

  buttonsPoll();
  wifiTick();
  if (otaReady) ArduinoOTA.handle();

  unsigned long now = millis();
  static unsigned long tReq = 0, tPush = 0, tResend = 0, tOled = 0, tDiag = 0, tTrace = 0;

  if (now - tReq    >= 2000) { tReq    = now; canRequestData(); canRequestFanStatus(); canRequestHandshake(); if (anyDetailNeeded()) canRequestDetail(); }
  if (now - tPush   >= 1500) { tPush   = now; pushStatus(); mqttPublishState(); }
  if (now - tResend >= 10000){ tResend = now; resendSetpoints(); }
  if (now - tOled   >= 250)  { tOled   = now; oledDraw(); }
  if (now - tDiag   >= 1000) { tDiag   = now; diagTick(); }
  if (now - tTrace  >= 500)  { tTrace  = now; pushTrace(); }

  if (spDirty && now - spDirtyAt > 1500) { spDirty = false; spSave(); }  // відкладене збереження в NVS

  ws.cleanupClients();
}
