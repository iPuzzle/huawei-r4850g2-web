// globals.cpp — визначення всього глобального стану проєкту.
#include "app.h"

// ---- Модель і робочі setpoint-и ----
Unit u[MAX_UNITS + 1];
Agg  ag;
float spVoltage = DEFAULT_VOLTAGE;
float spCurrent = DEFAULT_CURRENT;
bool  spOutput  = DEFAULT_OUTPUT_ON;
bool  unitOut[MAX_UNITS + 1];
float psuDefV = PSU_DEFAULT_VOLTAGE;
float psuDefA = PSU_DEFAULT_CURRENT;
float   fanDutySp = FAN_DUTY_DEFAULT;
uint8_t fanMode   = FAN_MODE_DEFAULT;
unsigned long oledFlash = 0;
bool spDirty = false; unsigned long spDirtyAt = 0;

// ---- Мережа / веб / MQTT (порядок важливий: baseTopic до stateTopic) ----
AsyncWebServer server(80);
AsyncWebSocket ws("/ws");
AsyncAuthenticationMiddleware webAuth;
bool otaReady = false;
bool apMode = false;
DNSServer dnsServer;
String mqttHost = MQTT_HOST, mqttUser, mqttPass;
uint16_t mqttPort = MQTT_PORT;
unsigned long restartAt = 0;
volatile bool mqttConnected = false;       // стан зʼєднання з брокером — оновлює задача MQTT (mqtt.cpp)
volatile int  mqttState = MQTT_DISCONNECTED;
uint32_t mqttReconnects = 0, mqttPubCount = 0, mqttCmdCount = 0;
String baseTopic  = String(MQTT_BASE);
String stateTopic = baseTopic + "/state";
bool discPublished[MAX_UNITS + 1] = { false };

// ---- Діагностика / помилки ----
const char* canStateStr = "?";
uint32_t canTxFail = 0, canBusOff = 0;
int canTxErrCnt = 0, canRxErrCnt = 0;
char lastErr[48] = "";
unsigned long lastErrMs = 0;

// ---- Тихий старт + CAN trace ----
unsigned long canQuietUntil = 0;
bool canStarted = false;
Frame    traceBuf[TRACE_LEN];
uint16_t traceHead = 0, traceCount = 0;
bool     traceFrozen = false, traceRolling = false, traceOn = false;

void markSp() { spDirty = true; spDirtyAt = millis(); }

void logError(const char* msg) {
  strncpy(lastErr, msg, sizeof(lastErr) - 1);
  lastErr[sizeof(lastErr) - 1] = 0;
  lastErrMs = millis();
  Serial.printf("[ERR] %s\n", msg);
}
