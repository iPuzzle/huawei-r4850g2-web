#include "app.h"

// storage.cpp — енергонезалежне сховище (NVS/Preferences): уставки, дефолти, Wi-Fi, пароль, MQTT
void spLoad() {
  Preferences p; p.begin("sp", true);
  spVoltage = p.getFloat("v",  DEFAULT_VOLTAGE);
  spCurrent = p.getFloat("a",  DEFAULT_CURRENT);
  spOutput  = p.getBool ("o",  DEFAULT_OUTPUT_ON);
  psuDefV   = p.getFloat("dv", PSU_DEFAULT_VOLTAGE);
  psuDefA   = p.getFloat("da", PSU_DEFAULT_CURRENT);
  uint32_t uo = p.getUInt("uo", 0xFFFFFFFFUL);                 // усі модулі увімкнені за замовч.
  for (int i = 1; i <= MAX_UNITS; i++) unitOut[i] = (uo >> i) & 1;
  p.end();
}
void spSave() {
  Preferences p; p.begin("sp", false);
  p.putFloat("v", spVoltage); p.putFloat("a", spCurrent); p.putBool("o", spOutput);
  uint32_t uo = 0; for (int i = 1; i <= MAX_UNITS; i++) if (unitOut[i]) uo |= (1UL << i);
  p.putUInt("uo", uo);
  p.end();
}
void psuDefSave() {
  Preferences p; p.begin("sp", false);
  p.putFloat("dv", psuDefV); p.putFloat("da", psuDefA);
  p.end();
}

bool wifiStored() {
  Preferences p; p.begin("wifi", true);
  bool has = p.getString("ssid", "").length() > 0;
  p.end();
  return has;
}

bool wifiLoad(String& ssid, String& pass) {
  Preferences p; p.begin("wifi", true);
  ssid = p.getString("ssid", ""); pass = p.getString("pass", "");
  p.end();
  return ssid.length() > 0;
}

void wifiSave(const String& ssid, const String& pass) {
  Preferences p; p.begin("wifi", false);
  p.putString("ssid", ssid); p.putString("pass", pass);
  p.end();
}

void wifiForget() {                               // MQTT-логін у NVS лишається
  Preferences p; p.begin("wifi", false);
  p.remove("ssid"); p.remove("pass");
  p.end();
}

String webPassLoad() {
  Preferences p; p.begin("wifi", true);
  String s = p.getString("wp", WEB_DEFAULT_PASS);
  p.end();
  return s;
}
void webPassSave(const String& pw) {
  Preferences p; p.begin("wifi", false);
  p.putString("wp", pw);
  p.end();
}

void mqttConfigLoad() {                           // ключі NVS: mh=хост, mt=порт, mu=логін, mp=пароль
  Preferences p; p.begin("wifi", true);
  if (p.isKey("mh")) mqttHost = p.getString("mh", "");   // збережений порожній хост = MQTT вимкнено
  mqttPort = p.getUShort("mt", MQTT_PORT);
  mqttUser = p.getString("mu", ""); mqttPass = p.getString("mp", "");
  p.end();
}
