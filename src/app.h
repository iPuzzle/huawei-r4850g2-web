// app.h — спільний заголовок проєкту Huawei R4850G2 × ESP32
// Містить підключення бібліотек, типи даних, глобальний стан (extern) і
// прототипи всіх міжмодульних функцій. Кожен .cpp підключає лише цей файл.
#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <Preferences.h>
#include "driver/twai.h"
#include <ESPAsyncWebServer.h>
#include <Update.h>
#include <ArduinoOTA.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

#include "config.h"

// ---- Типи даних ----
struct Unit {
  float outV=NAN, outA=NAN, outW=NAN, inV=NAN, inFreq=NAN, inW=NAN, eff=NAN;
  float tOut=NAN, tIn=NAN, maxA=NAN;
  float fanRpm=NAN, fanDutyTarget=NAN, fanMinDuty=NAN;
  uint32_t alarm=0;                 // сире слово аварій/статусу (рег. 0x83)
  bool acFail=false, overTemp=false, alarmBit2=false;
  char reg8F[16]="";                // сирі байти 0x018F (hex), коли bit2 активний
  char serial[13]="";               // серійник (handshake рег. 0x02), hex
  char model[13]="";                // ASCII з рег. 0x03+0x04 (тип/дата плати)
  uint8_t slot=0;                   // рег. 0x06 — позиція/слот модуля
  bool hs=false;                    // отримано handshake-відповідь
  unsigned long lastRx=0;
};

// Агрегат по всіх присутніх модулях (перераховується щоцикл)
struct Agg {
  int   count=0;
  float outV=NAN, outA=0, outW=0, inV=NAN, inW=0, eff=NAN;
  float tOut=NAN, tIn=NAN, maxA=0, fanRpm=NAN, fanDuty=NAN, fanMinDuty=NAN;
};

// Тип кнопки з методом-обробником. pressed() — саме метод (а не вільна
// функція pressed(Button&)), щоб автопрототипи Arduino IDE не спотикались об тип.
struct Button {
  uint8_t pin; bool last; unsigned long tChange;
  bool pressed() {
    bool raw = (digitalRead(pin) == LOW);            // натиснуто = LOW
    unsigned long now = millis();
    if (raw != last && (now - tChange) > BTN_DEBOUNCE_MS) {
      tChange = now; last = raw;
      return raw;                                     // true лише в момент натискання
    }
    return false;
  }
};

struct Frame { uint32_t ms; uint32_t id; uint8_t dlc; uint8_t d[8]; uint8_t dir; }; // dir: 0=rx, 1=tx

// ---- Глобальний стан (визначення у globals.cpp) ----
extern Unit u[]; extern Agg ag;
extern float spVoltage, spCurrent; extern bool spOutput; extern bool unitOut[];
extern float psuDefV, psuDefA;
extern float fanDutySp; extern uint8_t fanMode;
extern unsigned long oledFlash;
extern bool spDirty; extern unsigned long spDirtyAt;
extern AsyncWebServer server; extern AsyncWebSocket ws; extern AsyncAuthenticationMiddleware webAuth;
extern bool otaReady; extern bool apMode; extern DNSServer dnsServer;
extern String mqttHost, mqttUser, mqttPass; extern uint16_t mqttPort; extern unsigned long restartAt;
extern volatile bool mqttConnected; extern volatile int mqttState;   // сам клієнт — лише в mqtt.cpp (задача MQTT)
extern uint32_t mqttReconnects, mqttPubCount, mqttCmdCount;
extern const char* canStateStr; extern uint32_t canTxFail, canBusOff; extern int canTxErrCnt, canRxErrCnt;
extern char lastErr[]; extern unsigned long lastErrMs;
extern unsigned long canQuietUntil; extern bool canStarted;
extern Frame traceBuf[]; extern uint16_t traceHead, traceCount; extern bool traceFrozen, traceRolling, traceOn;
extern String baseTopic, stateTopic; extern bool discPublished[];
inline bool mqttOn() { return MQTT_ENABLED && mqttHost.length() > 0; }


// ---- Прототипи (усі міжмодульні функції) ----
void markSp();
void logError(const char* msg);
void spLoad(); void spSave(); void psuDefSave();
void traceClear(); void traceAdd(uint32_t id, uint8_t dlc, const uint8_t* d, uint8_t dir);
void twaiInit(); bool canSend(uint32_t id, const uint8_t d[8]); void canRequestData();
void setValueReg(uint8_t reg, uint32_t value);
void applyVoltage(float v); void applyCurrent(float totalA);
void applyUnitOutput(uint8_t addr, bool on); void applyOutput(bool on);
void applyFanDuty(float pct); void applyFanMode(uint8_t mode); void applyFan();
void canRequestFanStatus(); void canRequestDetail(); void canRequestHandshake();
void writePsuDefaults(); void resendSetpoints(); void canPoll();
bool unitPresent(int i); int unitsOnline(); bool anyDetailNeeded(); bool canAlive();
void computeAgg(); void psuCheck(); void diagTick();
void buildStatusJson(char* buf, size_t n); void handleCommand(const char* json);
void onWs(AsyncWebSocket*, AsyncWebSocketClient*, AwsEventType type, void*, uint8_t* data, size_t len);
void pushStatus(); void buildTraceJson(char* buf, size_t n); void pushTrace();
void haSensor(const char* id, const char* name, const char* unit, const char* devclass, const char* jsonKey);
void haNumber(const char* id, const char* name, const char* unit, const char* jsonKey, const char* cmdSuffix, float mn, float mx, float step);
void haSwitch();
void haSwitchG(const char* id, const char* name, const char* valTpl, const char* cmdSuffix);
void haTextSensor(const char* id, const char* name, const char* jsonKey);
void haUnitSensor(int i, const char* key, const char* name, const char* unit, const char* devclass, const char* attr);
void haBinary(const char* id, const char* name, const char* devclass, const char* valTpl);
void haUnitBinary(int i, const char* key, const char* name, const char* devclass, const char* attr);
void haUnitText(int i, const char* key, const char* name, const char* attr);
void haUnitSwitch(int i); void publishUnitDiscovery(int i); void mqttPublishDiscovery();
void mqttPublishState(); void mqttCallback(char* topic, byte* payload, unsigned int len);
const char* mqttErr(int s); void mqttBegin();
void oledInit(); void oledDraw(); void buttonsInit(); void buttonsPoll();
bool wifiStored(); bool wifiLoad(String& ssid, String& pass);
void wifiSave(const String& ssid, const String& pass); void wifiForget();
String webPassLoad(); void webPassSave(const String& pw);
void otaBegin(); void mqttConfigLoad(); void mqttApplyLive();
bool wifiConnect(const String& ssid, const String& pass); void wifiOnConnected();
void wifiStartAp(); void wifiStopAp(); bool wifiResetHeld(); void wifiTick(); void wifiRoutes();
