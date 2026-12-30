#include "app.h"

// mqtt.cpp — MQTT-клієнт і Home Assistant Discovery
//
// Увесь обмін із брокером (connect / publish / loop) іде у ВЛАСНІЙ задачі FreeRTOS
// (mqttTask). Мережеві виклики PubSubClient блокуючі: connect до недоступного хоста
// висить ~3 с, запис у «завислий» сокет — до 10 с. Поки це жило в loop(), зниклий
// брокер зупиняв опитування CAN, веб і OLED. Тепер він гальмує лише цю задачу.
// Клієнт навмисно static: решта коду з ним напряму не працює, а лише просить —
// mqttPublishState() (прапорець) і mqttApplyLive() (конфігурація через чергу).
struct MqttCfg { bool on; uint16_t port; char host[65], user[65], pass[65]; };

static WiFiClient    wifiClient;
static PubSubClient  mqtt(wifiClient);
static QueueHandle_t mqttCfgQ = nullptr;      // довжина 1: остання конфігурація брокера
static volatile bool mqttStateReq = false;    // хтось просить опублікувати стан

void haSensor(const char* id, const char* name, const char* unit,
              const char* devclass, const char* jsonKey) {
  JsonDocument c;
  c["name"] = name;
  c["uniq_id"] = baseTopic + "_" + id;
  c["stat_t"] = stateTopic;
  c["val_tpl"] = String("{{ value_json.") + jsonKey + " }}";
  if (unit && *unit)       c["unit_of_meas"] = unit;
  if (devclass && *devclass) c["dev_cla"] = devclass;
  c["stat_cla"] = "measurement";
  JsonObject dev = c["dev"].to<JsonObject>();
  dev["ids"] = baseTopic; dev["name"] = "Huawei R4850G2";
  dev["mf"] = "Huawei"; dev["mdl"] = "R4850G2";
  char topic[128], payload[512];
  snprintf(topic, sizeof(topic), "%s/sensor/%s/%s/config", HA_DISCOVERY_PREFIX, MQTT_BASE, id);
  serializeJson(c, payload, sizeof(payload));
  mqtt.publish(topic, payload, true);
}

void haNumber(const char* id, const char* name, const char* unit,
              const char* jsonKey, const char* cmdSuffix, float mn, float mx, float step) {
  JsonDocument c;
  c["name"] = name;
  c["uniq_id"] = baseTopic + "_" + id;
  c["stat_t"] = stateTopic;
  c["val_tpl"] = String("{{ value_json.") + jsonKey + " }}";
  c["cmd_t"] = baseTopic + "/set/" + cmdSuffix;
  c["min"] = mn; c["max"] = mx; c["step"] = step;
  if (unit && *unit) c["unit_of_meas"] = unit;
  c["mode"] = "box";
  JsonObject dev = c["dev"].to<JsonObject>();
  dev["ids"] = baseTopic; dev["name"] = "Huawei R4850G2";
  char topic[128], payload[512];
  snprintf(topic, sizeof(topic), "%s/number/%s/%s/config", HA_DISCOVERY_PREFIX, MQTT_BASE, id);
  serializeJson(c, payload, sizeof(payload));
  mqtt.publish(topic, payload, true);
}

void haSwitch() {
  JsonDocument c;
  c["name"] = "Output";
  c["uniq_id"] = baseTopic + "_output";
  c["stat_t"] = stateTopic;
  c["val_tpl"] = "{{ 'ON' if value_json.output else 'OFF' }}";
  c["cmd_t"] = baseTopic + "/set/output";
  c["pl_on"] = "ON"; c["pl_off"] = "OFF";
  JsonObject dev = c["dev"].to<JsonObject>();
  dev["ids"] = baseTopic; dev["name"] = "Huawei R4850G2";
  char topic[128], payload[512];
  snprintf(topic, sizeof(topic), "%s/switch/%s/output/config", HA_DISCOVERY_PREFIX, MQTT_BASE);
  serializeJson(c, payload, sizeof(payload));
  mqtt.publish(topic, payload, true);
}

void haSwitchG(const char* id, const char* name, const char* valTpl, const char* cmdSuffix) {
  JsonDocument c;
  c["name"] = name;
  c["uniq_id"] = baseTopic + "_" + id;
  c["stat_t"] = stateTopic;
  c["val_tpl"] = valTpl;
  c["cmd_t"] = baseTopic + "/set/" + cmdSuffix;
  c["pl_on"] = "ON"; c["pl_off"] = "OFF";
  JsonObject dev = c["dev"].to<JsonObject>();
  dev["ids"] = baseTopic; dev["name"] = "Huawei R4850G2";
  char topic[128], payload[512];
  snprintf(topic, sizeof(topic), "%s/switch/%s/%s/config", HA_DISCOVERY_PREFIX, MQTT_BASE, id);
  serializeJson(c, payload, sizeof(payload));
  mqtt.publish(topic, payload, true);
}

void haTextSensor(const char* id, const char* name, const char* jsonKey) {
  JsonDocument c;
  c["name"] = name;
  c["uniq_id"] = baseTopic + "_" + id;
  c["stat_t"] = stateTopic;
  c["val_tpl"] = String("{{ value_json.") + jsonKey + " }}";
  JsonObject dev = c["dev"].to<JsonObject>();
  dev["ids"] = baseTopic; dev["name"] = "Huawei R4850G2";
  char topic[128], payload[512];
  snprintf(topic, sizeof(topic), "%s/sensor/%s/%s/config", HA_DISCOVERY_PREFIX, MQTT_BASE, id);
  serializeJson(c, payload, sizeof(payload));
  mqtt.publish(topic, payload, true);
}

// Сенсор одного модуля; значення тягнеться з масиву value_json.u за полем i
void haUnitSensor(int i, const char* key, const char* name, const char* unit,
                  const char* devclass, const char* attr) {
  JsonDocument c;
  char nm[48], uid[48], tpl[176];
  snprintf(nm,  sizeof(nm),  "Module %d %s", i, name);
  snprintf(uid, sizeof(uid), "%s_u%d_%s", MQTT_BASE, i, key);
  snprintf(tpl, sizeof(tpl),
    "{%% set d = value_json.u | selectattr('i','equalto',%d) | list %%}{{ d[0].%s if d else none }}",
    i, attr);
  c["name"] = nm;
  c["uniq_id"] = uid;
  c["stat_t"] = stateTopic;
  c["val_tpl"] = tpl;
  if (unit && *unit) c["unit_of_meas"] = unit;
  if (devclass && *devclass) c["dev_cla"] = devclass;
  c["stat_cla"] = "measurement";
  JsonObject dev = c["dev"].to<JsonObject>();
  dev["ids"] = baseTopic; dev["name"] = "Huawei R4850G2";
  char topic[160], payload[512];
  snprintf(topic, sizeof(topic), "%s/sensor/%s/u%d_%s/config", HA_DISCOVERY_PREFIX, MQTT_BASE, i, key);
  serializeJson(c, payload, sizeof(payload));
  mqtt.publish(topic, payload, true);
}

// Глобальний binary_sensor (ON/OFF за шаблоном)
void haBinary(const char* id, const char* name, const char* devclass, const char* valTpl) {
  JsonDocument c;
  c["name"] = name;
  c["uniq_id"] = baseTopic + "_" + id;
  c["stat_t"] = stateTopic;
  c["val_tpl"] = valTpl;
  c["pl_on"] = "ON"; c["pl_off"] = "OFF";
  if (devclass && *devclass) c["dev_cla"] = devclass;
  JsonObject dev = c["dev"].to<JsonObject>();
  dev["ids"] = baseTopic; dev["name"] = "Huawei R4850G2";
  char topic[128], payload[512];
  snprintf(topic, sizeof(topic), "%s/binary_sensor/%s/%s/config", HA_DISCOVERY_PREFIX, MQTT_BASE, id);
  serializeJson(c, payload, sizeof(payload));
  mqtt.publish(topic, payload, true);
}

// Per-unit binary_sensor: ON коли d[0].<attr> істинне
void haUnitBinary(int i, const char* key, const char* name, const char* devclass, const char* attr) {
  JsonDocument c;
  char nm[48], uid[48], tpl[176];
  snprintf(nm,  sizeof(nm),  "Module %d %s", i, name);
  snprintf(uid, sizeof(uid), "%s_u%d_%s", MQTT_BASE, i, key);
  snprintf(tpl, sizeof(tpl),
    "{%% set d = value_json.u | selectattr('i','equalto',%d) | list %%}{{ 'ON' if d and d[0].%s else 'OFF' }}",
    i, attr);
  c["name"] = nm;
  c["uniq_id"] = uid;
  c["stat_t"] = stateTopic;
  c["val_tpl"] = tpl;
  c["pl_on"] = "ON"; c["pl_off"] = "OFF";
  if (devclass && *devclass) c["dev_cla"] = devclass;
  JsonObject dev = c["dev"].to<JsonObject>();
  dev["ids"] = baseTopic; dev["name"] = "Huawei R4850G2";
  char topic[160], payload[512];
  snprintf(topic, sizeof(topic), "%s/binary_sensor/%s/u%d_%s/config", HA_DISCOVERY_PREFIX, MQTT_BASE, i, key);
  serializeJson(c, payload, sizeof(payload));
  mqtt.publish(topic, payload, true);
}

// Per-unit text_sensor
void haUnitText(int i, const char* key, const char* name, const char* attr) {
  JsonDocument c;
  char nm[48], uid[48], tpl[176];
  snprintf(nm,  sizeof(nm),  "Module %d %s", i, name);
  snprintf(uid, sizeof(uid), "%s_u%d_%s", MQTT_BASE, i, key);
  snprintf(tpl, sizeof(tpl),
    "{%% set d = value_json.u | selectattr('i','equalto',%d) | list %%}{{ d[0].%s if d else none }}",
    i, attr);
  c["name"] = nm;
  c["uniq_id"] = uid;
  c["stat_t"] = stateTopic;
  c["val_tpl"] = tpl;
  JsonObject dev = c["dev"].to<JsonObject>();
  dev["ids"] = baseTopic; dev["name"] = "Huawei R4850G2";
  char topic[160], payload[512];
  snprintf(topic, sizeof(topic), "%s/sensor/%s/u%d_%s/config", HA_DISCOVERY_PREFIX, MQTT_BASE, i, key);
  serializeJson(c, payload, sizeof(payload));
  mqtt.publish(topic, payload, true);
}

// Per-unit switch: вкл/викл виходу окремого модуля (команда -> /set/u<i>/output)
void haUnitSwitch(int i) {
  JsonDocument c;
  char nm[48], uid[48], tpl[176], cmd[96];
  snprintf(nm,  sizeof(nm),  "Module %d output", i);
  snprintf(uid, sizeof(uid), "%s_u%d_output", MQTT_BASE, i);
  snprintf(tpl, sizeof(tpl),
    "{%% set d = value_json.u | selectattr('i','equalto',%d) | list %%}{{ 'ON' if d and d[0].on else 'OFF' }}", i);
  snprintf(cmd, sizeof(cmd), "%s/set/u%d/output", baseTopic.c_str(), i);
  c["name"] = nm;
  c["uniq_id"] = uid;
  c["stat_t"] = stateTopic;
  c["val_tpl"] = tpl;
  c["cmd_t"] = cmd;
  c["pl_on"] = "ON"; c["pl_off"] = "OFF";
  JsonObject dev = c["dev"].to<JsonObject>();
  dev["ids"] = baseTopic; dev["name"] = "Huawei R4850G2";
  char topic[160], payload[512];
  snprintf(topic, sizeof(topic), "%s/switch/%s/u%d_output/config", HA_DISCOVERY_PREFIX, MQTT_BASE, i);
  serializeJson(c, payload, sizeof(payload));
  mqtt.publish(topic, payload, true);
}

void publishUnitDiscovery(int i) {
  haUnitSwitch(i);
  haUnitSensor(i, "vin",  "input voltage",   "V",  "voltage",   "vin");
  haUnitSensor(i, "hz",   "input frequency", "Hz", "frequency", "hz");
  haUnitSensor(i, "iout", "output current",  "A",  "current",   "a");
  haUnitBinary(i, "acfail", "AC fail", "problem", "acf");
  haUnitBinary(i, "alarmbit2", "Alarm bit2", "problem", "b2");
  haUnitText(i, "reg8f", "0x018F", "r8f");
  discPublished[i] = true;
}

void mqttPublishDiscovery() {
  haSensor("out_v", "Output voltage", "V", "voltage", "outV");
  haSensor("out_a", "Output current", "A", "current", "outA");
  haSensor("out_w", "Output power",   "W", "power",   "outW");
  haSensor("in_v",  "Input voltage",  "V", "voltage", "inV");
  haSensor("in_w",  "Input power",     "W", "power",   "inW");
  haSensor("eff",   "Efficiency",      "%", "power_factor", "eff");
  haSensor("t_out", "Output temperature", "°C", "temperature", "tOut");
  haSensor("t_in",  "Input temperature",  "°C", "temperature", "tIn");
  haSensor("units", "Units online",         "",  "",            "units");
  haNumber("set_v", "Set voltage", "V", "spV", "voltage", VOLT_MIN, VOLT_MAX, 0.1);
  haNumber("set_a", "Set current", "A", "spA", "current", CURR_MIN, CURR_MAX * MAX_UNITS, 0.5);
  haSwitch();
  // вентилятор
  haSensor("fan_rpm", "Fan RPM", "rpm", "", "fanRpm");
  haNumber("fan_duty", "Fan duty", "%", "fanSp", "fanduty", 0, 100, 5);
  haSwitchG("fan_max", "Fan max", "{{ 'ON' if value_json.fanMode == 1 else 'OFF' }}", "fanmax");
  // діагностика
  haTextSensor("can_state", "CAN state", "diag.can");
  haTextSensor("last_error", "Last error", "diag.err");
  haBinary("psu_alarm", "PSU alarm", "problem", "{{ 'ON' if value_json.psuAlarm else 'OFF' }}");
  // дефолтні значення модулів (standalone)
  haNumber("def_v", "Default voltage", "V", "defV", "def_v", VOLT_MIN, VOLT_MAX, 0.1);
  haNumber("def_a", "Default current", "A", "defA", "def_a", 0, CURR_MAX, 0.5);
}

// Запит на публікацію стану. Викликається з будь-якої задачі (loop, веб, кнопки) і
// нічого не чекає: саму публікацію виконує задача MQTT.
void mqttPublishState() { mqttStateReq = true; }

static void mqttPublishStateNow() {             // лише із задачі MQTT
  static char buf[1536];
  buildStatusJson(buf, sizeof(buf));
  mqtt.publish(stateTopic.c_str(), buf, true);
  mqttPubCount++;
}

void mqttCallback(char* topic, byte* payload, unsigned int len) {
  String t(topic); String msg; msg.reserve(len);
  for (unsigned i = 0; i < len; i++) msg += (char)payload[i];
  mqttCmdCount++;
  if (t.endsWith("/set/voltage")) { spVoltage = constrain(msg.toFloat(), VOLT_MIN, VOLT_MAX); applyVoltage(spVoltage); markSp(); }
  else if (t.endsWith("/set/current")) { spCurrent = constrain(msg.toFloat(), CURR_MIN, CURR_MAX * MAX_UNITS); applyCurrent(spCurrent); markSp(); }
  else if (t.endsWith("/set/output"))  { spOutput  = (msg == "ON" || msg == "1"); applyOutput(spOutput); markSp(); }
  else if (t.indexOf("/set/u") >= 0 && t.endsWith("/output")) {   // per-module: <base>/set/u<i>/output
    int p = t.indexOf("/set/u");
    int idx = t.substring(p + 6, t.length() - 7).toInt();         // "/set/u"=6, "/output"=7
    if (idx >= 1 && idx <= MAX_UNITS) { unitOut[idx] = (msg == "ON" || msg == "1"); applyUnitOutput(idx, spOutput && unitOut[idx]); markSp(); }
  }
  else if (t.endsWith("/set/fanmax"))  { fanMode = (msg == "ON" || msg == "1") ? 1 : 0; applyFan(); }
  else if (t.endsWith("/set/fanduty")) { fanMode = 0; fanDutySp = constrain(msg.toFloat(), 0.0f, 100.0f); applyFan(); }
  else if (t.endsWith("/set/def_v"))    { psuDefV = constrain(msg.toFloat(), VOLT_MIN, VOLT_MAX); psuDefSave(); }
  else if (t.endsWith("/set/def_a"))    { psuDefA = constrain(msg.toFloat(), 0.0f, CURR_MAX);   psuDefSave(); }
  else if (t.endsWith("/set/def_write")){ writePsuDefaults(); }
  mqttPublishState();
}

const char* mqttErr(int s) {
  switch (s) {
    case -4: return "timeout";
    case -3: return TR("з'єднання втрачено", "connection lost");
    case -2: return TR("TCP не вдався (IP/порт/фаєрвол)", "TCP failed (IP/port/firewall)");
    case -1: return TR("відключено", "disconnected");
    case  1: return TR("поганий протокол", "bad protocol");
    case  2: return TR("поганий client id", "bad client id");
    case  3: return TR("брокер недоступний", "broker unavailable");
    case  4: return TR("невірні логін/пароль", "bad username/password");
    case  5: return TR("не авторизовано (ACL)", "not authorized (ACL)");
    default: return "?";
  }
}

static void mqttConnectTry(const MqttCfg& c) {  // лише із задачі MQTT; може блокувати її на кілька секунд
  Serial.printf(TR("[MQTT] конект до %s:%d ...\n", "[MQTT] connecting to %s:%d ...\n"), c.host, c.port);
  bool ok = (c.user[0] == 0)                            // порожній логін = анонімно
              ? mqtt.connect(HOSTNAME)
              : mqtt.connect(HOSTNAME, c.user, c.pass);
  if (ok) {
    mqttReconnects++;
    Serial.println(TR("[MQTT] під'єднано", "[MQTT] connected"));
    mqtt.subscribe((baseTopic + "/set/#").c_str());
    mqttPublishDiscovery();
    for (int i = 1; i <= MAX_UNITS; i++) discPublished[i] = false;  // перевидати per-unit
    mqttStateReq = true;
  } else {
    Serial.printf(TR("[MQTT] помилка: state=%d (%s)\n", "[MQTT] error: state=%d (%s)\n"), mqtt.state(), mqttErr(mqtt.state()));
  }
}

static void mqttTask(void*) {
  static MqttCfg cfg, in;                 // cfg.host живе постійно: PubSubClient зберігає лише вказівник
  unsigned long lastTry = 0; bool tried = false;
  mqtt.setBufferSize(2048);
  mqtt.setSocketTimeout(2);
  mqtt.setCallback(mqttCallback);
  for (;;) {
    if (xQueueReceive(mqttCfgQ, &in, 0) == pdTRUE) {    // нові налаштування: старт або /api/mqtt
      if (mqtt.connected()) mqtt.disconnect();
      cfg = in;
      if (cfg.on) mqtt.setServer(cfg.host, cfg.port);
      tried = false;                                    // підключатись одразу, не чекаючи 5 с
    }
    if (cfg.on) {
      if (!mqtt.connected()) {
        // без мережі не лізем конектитись; повторна спроба — раз на 5 с
        if (WiFi.status() == WL_CONNECTED && (!tried || millis() - lastTry >= 5000)) {
          tried = true; lastTry = millis();
          mqttConnectTry(cfg);
        }
      } else if (mqtt.loop()) {                         // false = зʼєднання щойно втрачено
        for (int i = 1; i <= MAX_UNITS; i++)            // per-unit (фазні) сенсори для щойно виявлених модулів
          if (unitPresent(i) && !discPublished[i]) publishUnitDiscovery(i);
        if (mqttStateReq) { mqttStateReq = false; mqttPublishStateNow(); }
      }
    }
    mqttConnected = cfg.on && mqtt.connected();         // копії для дашборду: інші задачі клієнта не чіпають
    mqttState     = mqtt.state();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// Передати задачі MQTT поточні налаштування (глобали mqttHost/Port/User/Pass).
// Викликати після mqttConfigLoad(): задача сама розірве старе зʼєднання й
// підключиться з новими параметрами — без перезавантаження.
void mqttApplyLive() {
  if (!mqttCfgQ) return;
  MqttCfg c = {};
  c.on = mqttOn(); c.port = mqttPort;
  strlcpy(c.host, mqttHost.c_str(), sizeof(c.host));
  strlcpy(c.user, mqttUser.c_str(), sizeof(c.user));
  strlcpy(c.pass, mqttPass.c_str(), sizeof(c.pass));
  xQueueOverwrite(mqttCfgQ, &c);
}

// Запуск задачі MQTT (один раз із setup(), після mqttConfigLoad()). Те саме ядро й
// пріоритет, що в loop(): планувальник ділить між ними час, тож loop() не стоїть.
void mqttBegin() {
  mqttCfgQ = xQueueCreate(1, sizeof(MqttCfg));
  if (!mqttCfgQ) return;
  mqttApplyLive();
  xTaskCreatePinnedToCore(mqttTask, "mqtt", 8192, nullptr, 1, nullptr, ARDUINO_RUNNING_CORE);
}
