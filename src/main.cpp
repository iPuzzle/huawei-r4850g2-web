#include "app.h"

// main.cpp — ініціалізація та головний цикл
void setup() {
  Serial.begin(115200);
  delay(200);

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
  if (mqttOn()) {
    mqtt.setServer(mqttHost.c_str(), mqttPort);
    mqtt.setBufferSize(2048);
    mqtt.setSocketTimeout(2);            // не зависати надовго на недоступному брокері
    mqtt.setCallback(mqttCallback);
  }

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

  // Публікуємо per-unit (фазні) сенсори для щойно виявлених модулів
  if (mqttOn() && mqtt.connected())
    for (int i = 1; i <= MAX_UNITS; i++)
      if (unitPresent(i) && !discPublished[i]) publishUnitDiscovery(i);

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

  if (mqttOn()) { mqttReconnect(); mqtt.loop(); }
  ws.cleanupClients();
}
