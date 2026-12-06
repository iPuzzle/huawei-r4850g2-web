#include "app.h"
#include "protocol.h"

// canbus.cpp — CAN/TWAI: протокол R48xx, опитування, застосування уставок, агрегація, діагностика, trace
void traceClear() { traceHead = 0; traceCount = 0; traceFrozen = false; }

void traceAdd(uint32_t id, uint8_t dlc, const uint8_t* d, uint8_t dir) {
  if (traceFrozen && !traceRolling) return;            // знімок зафіксовано
  Frame &f = traceBuf[traceHead];
  f.ms = millis(); f.id = id; f.dlc = dlc; f.dir = dir;
  memcpy(f.d, d, 8);
  traceHead = (traceHead + 1) % TRACE_LEN;
  if (traceCount < TRACE_LEN) traceCount++;
  if (traceCount >= TRACE_LEN && !traceRolling) traceFrozen = true;  // буфер повний -> зберегти знімок
}

void twaiInit() {
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(CAN_TX_PIN, CAN_RX_PIN, TWAI_MODE_NORMAL);
  twai_timing_config_t  t = TWAI_TIMING_CONFIG_125KBITS();
  twai_filter_config_t  f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  if (twai_driver_install(&g, &t, &f) == ESP_OK && twai_start() == ESP_OK)
    Serial.println(TR("[CAN] запущено 125 kbps", "[CAN] started at 125 kbps"));
  else
    logError(TR("CAN: помилка ініціалізації", "CAN: init failed"));
}

bool canSend(uint32_t id, const uint8_t d[8]) {
  if (millis() < canQuietUntil) return false;      // тихий старт: мовчимо, поки модулі ділять адреси
  twai_message_t m = {};
  m.identifier = id; m.extd = 1; m.data_length_code = 8;
  memcpy(m.data, d, 8);
  if (twai_transmit(&m, pdMS_TO_TICKS(50)) == ESP_OK) { traceAdd(id, 8, d, 1); return true; }
  canTxFail++;
  return false;
}

void canRequestData() {
  uint8_t d[8] = {0};
  canSend(ID_REQUEST, d);
}

// Запис регістра, де значення лежить у data[4..7] (big-endian)
void setValueReg(uint8_t reg, uint32_t value) {
  uint8_t d[8] = { 0x01, reg, 0x00, 0x00,
                   (uint8_t)(value >> 24), (uint8_t)(value >> 16),
                   (uint8_t)(value >> 8),  (uint8_t)(value) };
  canSend(ID_SET, d);
}

void applyVoltage(float v) {
  v = constrain(v, VOLT_MIN, VOLT_MAX);
  uint32_t raw = (uint32_t)lroundf(v * 1024.0f);
  setValueReg(SET_VOLT_ONLINE, raw);
  if (WRITE_OFFLINE_DEFAULTS) setValueReg(SET_VOLT_OFFLINE, raw);
  Serial.printf(TR("[SET] U = %.1f В (raw 0x%04X)\n", "[SET] U = %.1f V (raw 0x%04X)\n"), v, (unsigned)raw);
}

void applyCurrent(float totalA) {
  totalA = constrain(totalA, CURR_MIN, CURR_MAX * MAX_UNITS);
  int n = max(unitsOnline(), 1);
  float perUnit = constrain(totalA / n, 0.0f, CURR_MAX);   // ліміт кожного модуля
  uint32_t raw = (uint32_t)lroundf(perUnit / RATED_MAX_CURRENT * 1250.0f);
  setValueReg(SET_CURR_ONLINE, raw);
  if (WRITE_OFFLINE_DEFAULTS) setValueReg(SET_CURR_OFFLINE, raw);
  Serial.printf(TR("[SET] I = %.1f А сум / %d = %.1f А/модуль (raw %u)\n", "[SET] I = %.1f A total / %d = %.1f A/module (raw %u)\n"), totalA, n, perUnit, (unsigned)raw);
}

void applyUnitOutput(uint8_t addr, bool on) {    // вихід конкретного модуля
  // standby: data[3] = 0 (увімк) / 1 (standby)
  uint8_t d[8] = { 0x01, SET_STANDBY, 0x00, (uint8_t)(on ? 0 : 1), 0, 0, 0, 0 };
  canSend(idSet(addr), d);
}

void applyOutput(bool on) {   // майстер: роздати кожному модулю з урахуванням його прапора unitOut[]
  for (uint8_t i = 1; i <= MAX_UNITS; i++) applyUnitOutput(i, on && unitOut[i]);
  Serial.printf(TR("[SET] вихід (майстер) = %s\n", "[SET] output (master) = %s\n"), on ? TR("УВІМК", "ON") : TR("ВИМК", "OFF"));
}

void applyFanDuty(float pct) {
  pct = constrain(pct, 0.0f, 100.0f);
  // нижче min duty PSU повертає помилку і скидає в 0 — підтягуємо до min
  if (pct > 0 && !isnan(ag.fanMinDuty) && pct < ag.fanMinDuty) pct = ag.fanMinDuty;
  uint16_t raw = (uint16_t)lroundf(pct / 100.0f * 25600.0f);
  uint8_t d[8] = { 0x01, SET_FAN_DUTY, (uint8_t)(raw >> 8), (uint8_t)(raw & 0xFF), 0, 0, 0, 0 };
  canSend(ID_SET, d);
}

void applyFanMode(uint8_t mode) {
  uint8_t d[8] = { 0x01, SET_FAN_MODE, 0x00, mode, 0, 0, 0, 0 };
  canSend(ID_SET, d);
}

void applyFan() {              // режим + рівень (як нижня межа)
  applyFanMode(fanMode);
  if (fanMode == 0) applyFanDuty(fanDutySp);
}

void canRequestFanStatus() {   // get 0x0187
  uint8_t d[8] = { 0x01, R_FAN_STATUS, 0, 0, 0, 0, 0, 0 };
  canSend(ID_GET_REQ, d);
}

void canRequestDetail() {      // get 0x018F (детальна аварійна інфо)
  uint8_t d[8] = { 0x01, R_DETAIL, 0, 0, 0, 0, 0, 0 };
  canSend(ID_GET_REQ, d);
}

// Handshake до кожного можливого модуля (серійник / тип плати / слот).
// Шлемо broadcast (addr 0) + поадресно 1..MAX_UNITS: broadcast може зачепити
// модуль, що ще не має адреси, поадресні — вже зареєстрованих.
void canRequestHandshake() {
  uint8_t d[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
  canSend(idHandshake(0), d);
  for (uint8_t a = 1; a <= MAX_UNITS; a++) canSend(idHandshake(a), d);
}

// Запис дефолтних (offline/енергонезалежних) значень у самі модулі — у їхній ROM.
// Діють, коли модуль стартує без контролера (standalone).
void writePsuDefaults() {
  uint32_t rv = (uint32_t)lroundf(constrain(psuDefV, VOLT_MIN, VOLT_MAX) * 1024.0f);
  setValueReg(SET_VOLT_OFFLINE, rv);
  float a = constrain(psuDefA, 0.0f, CURR_MAX);
  uint32_t ra = (uint32_t)lroundf(a / RATED_MAX_CURRENT * 1250.0f);
  setValueReg(SET_CURR_OFFLINE, ra);
  Serial.printf(TR("[DEF] у модулі: %.1f В / %.1f А-модуль\n", "[DEF] to modules: %.1f V / %.1f A-module\n"), psuDefV, a);
}

void resendSetpoints() {   // тримаємо online-значення "живими"
  applyVoltage(spVoltage);
  applyCurrent(spCurrent);
  applyOutput(spOutput);
  applyFan();
}

void canPoll() {
  twai_message_t m;
  while (twai_receive(&m, 0) == ESP_OK) {
    traceAdd(m.identifier, m.data_length_code, m.data, 0);   // усі кадри в debug-буфер (вкл. негоціацію адрес)
    // Переузгодження адрес (кадри 30 01/30 02): усім модулям потрібне вікно
    // тиші ~5 с, щоб обмінятися серійниками й пересортуватись. Контролер
    // замовкає на CAN_NEG_QUIET_MS, інакше другий модуль не встигає доєднатись.
    if (m.data_length_code >= 2 && m.data[0] == 0x30 && (m.data[1] == 0x01 || m.data[1] == 0x02)) {
      if (millis() >= canQuietUntil)
        Serial.println(TR("[CAN] переузгодження адрес — пауза обміну", "[CAN] address renegotiation — pausing bus"));
      unsigned long until = millis() + CAN_NEG_QUIET_MS;
      if (until > canQuietUntil) canQuietUntil = until;
      continue;
    }
    if (!m.extd || m.data_length_code != 8) continue;
    if (idProto(m.identifier) != 0x21) continue;
    uint8_t cmd = idCmd(m.identifier);
    // Handshake-відповідь (cmd 0x50): серійник / тип плати / слот
    if (cmd == 0x50) {
      uint8_t a = idAddr(m.identifier);
      if (a < 1 || a > MAX_UNITS || m.data[0] != 0x00) continue;
      Unit &uh = u[a];
      uh.lastRx = millis(); uh.hs = true;
      switch (m.data[1]) {
        case 0x02: snprintf(uh.serial, sizeof(uh.serial), "%02X%02X%02X%02X%02X%02X",
                            m.data[2],m.data[3],m.data[4],m.data[5],m.data[6],m.data[7]); break;
        case 0x03: for (int k=0;k<6;k++){ uint8_t c=m.data[2+k]; uh.model[k]=(c>=32&&c<127)?c:'.'; } break;
        case 0x04: for (int k=0;k<6;k++){ uint8_t c=m.data[2+k]; uh.model[6+k]=(c>=32&&c<127)?c:'.'; } uh.model[12]=0; break;
        case 0x06: uh.slot = m.data[2]; break;
      }
      continue;
    }
    if (cmd != 0x40 && cmd != 0x82) continue;         // лише data/get відповіді
    uint8_t addr = idAddr(m.identifier);
    if (addr < 1 || addr > MAX_UNITS || m.data[0] != 0x01) continue;
    Unit &un = u[addr];
    un.lastRx = millis();
    if (m.data[1] == R_FAN_STATUS) {   // 0x0187: min / target / RPM (пари 16-біт BE)
      un.fanMinDuty    = ((m.data[2] << 8) | m.data[3]) / 25600.0f * 100.0f;
      un.fanDutyTarget = ((m.data[4] << 8) | m.data[5]) / 25600.0f * 100.0f;
      un.fanRpm        =  (m.data[6] << 8) | m.data[7];
      continue;
    }
    if (m.data[1] == R_DETAIL) {        // 0x018F: layout невідомий — зберігаємо сирі байти 2..7
      snprintf(un.reg8F, sizeof(un.reg8F), "%02X%02X%02X%02X%02X%02X",
               m.data[2], m.data[3], m.data[4], m.data[5], m.data[6], m.data[7]);
      continue;
    }
    int32_t v = ((int32_t)m.data[4] << 24) | ((int32_t)m.data[5] << 16) |
                ((int32_t)m.data[6] << 8)  |  (int32_t)m.data[7];
    switch (m.data[1]) {
      case R_INPUT_POWER:  un.inW  = v / 1024.0f; break;
      case R_OUTPUT_POWER: un.outW = v / 1024.0f; break;
      case R_EFFICIENCY:   un.eff  = v / 1024.0f * 100.0f; break;
      case R_OUTPUT_VOLT:  un.outV = v / 1024.0f; break;
      case R_MAX_CURR:     un.maxA = v / 1250.0f * RATED_MAX_CURRENT; break;
      case R_INPUT_FREQ:   un.inFreq = v / 1024.0f; break;
      case R_INPUT_VOLT:   un.inV  = v / 1024.0f; break;
      case R_TEMP_OUT:     un.tOut = v / 1024.0f; break;
      case R_TEMP_IN:      un.tIn  = v / 1024.0f; break;
      case R_OUT_CURR2:    un.outA = v / 1024.0f; break;  // відфільтроване значення
      case R_ALARM:        un.alarm = (uint32_t)v; break; // сире слово аварій/статусу
    }
  }
}

bool unitPresent(int i) { return u[i].lastRx != 0 && (millis() - u[i].lastRx) < 4000; }
int  unitsOnline() { int n = 0; for (int i = 1; i <= MAX_UNITS; i++) if (unitPresent(i)) n++; return n; }
bool anyDetailNeeded() { for (int i = 1; i <= MAX_UNITS; i++) if (unitPresent(i) && u[i].alarmBit2) return true; return false; }
bool canAlive() { return unitsOnline() > 0; }

// Перерахувати агрегат по всіх присутніх модулях
void computeAgg() {
  Agg a;
  float vsum = 0, insum = 0, esum = 0; int vn = 0, inn = 0, en = 0;
  for (int i = 1; i <= MAX_UNITS; i++) {
    if (!unitPresent(i)) continue;
    a.count++;
    // Суми (неробочий модуль додає ~0, тож безпечно підсумовувати всі присутні)
    if (!isnan(u[i].outA)) a.outA += u[i].outA;
    if (!isnan(u[i].outW)) a.outW += u[i].outW;
    if (!isnan(u[i].inW))  a.inW  += u[i].inW;
    if (!isnan(u[i].maxA)) a.maxA += u[i].maxA;
    // Середні — лише по модулях, що реально в роботі, інакше модуль «лише на AC»
    // без виходу занижує усереднені покази:
    if (!isnan(u[i].outV) && u[i].outV > AGG_OUTV_MIN) { vsum  += u[i].outV; vn++; }   // тримає вихідну шину
    if (!isnan(u[i].inV)  && u[i].inV  >= AC_FAIL_V)    { insum += u[i].inV;  inn++; }  // реально на мережі
    bool outputting = (!isnan(u[i].outW) && u[i].outW > AGG_OUT_MIN_W);                 // реально конвертує
    if (outputting && !isnan(u[i].eff) && u[i].eff > 0) { esum += u[i].eff; en++; }
    if (!isnan(u[i].tOut)) a.tOut = isnan(a.tOut) ? u[i].tOut : max(a.tOut, u[i].tOut);
    if (!isnan(u[i].tIn))  a.tIn  = isnan(a.tIn)  ? u[i].tIn  : max(a.tIn,  u[i].tIn);
    if (!isnan(u[i].fanRpm))      a.fanRpm      = isnan(a.fanRpm)      ? u[i].fanRpm      : max(a.fanRpm, u[i].fanRpm);
    if (!isnan(u[i].fanDutyTarget)) a.fanDuty   = isnan(a.fanDuty)     ? u[i].fanDutyTarget : max(a.fanDuty, u[i].fanDutyTarget);
    if (!isnan(u[i].fanMinDuty)) a.fanMinDuty  = isnan(a.fanMinDuty)  ? u[i].fanMinDuty  : max(a.fanMinDuty, u[i].fanMinDuty);
  }
  if (vn)  a.outV = vsum / vn;
  if (inn) a.inV  = insum / inn;
  if (en)  a.eff  = esum / en;          // середній ККД лише по модулях, що видають вихід
  ag = a;
}

// Стан самих модулів: втрата AC (живий по CAN, але вх. напруга ~0) і перегрів
void psuCheck() {
  for (int i = 1; i <= MAX_UNITS; i++) {
    if (!unitPresent(i)) { u[i].acFail = false; u[i].overTemp = false; continue; }
    bool ac = !isnan(u[i].inV)  && u[i].inV  < AC_FAIL_V;
    bool ot = !isnan(u[i].tOut) && u[i].tOut > PSU_OVERTEMP_C;
    bool b2 = (u[i].alarm >> ALARM_DETAIL_BIT) & 1u;
    char m[64];
    if (ac && !u[i].acFail)  { snprintf(m, sizeof(m), TR("Модуль %d: втрата AC/фази", "Module %d: AC/phase loss"), i); logError(m); }
    if (ot && !u[i].overTemp){ snprintf(m, sizeof(m), TR("Модуль %d: перегрів виходу", "Module %d: output overtemperature"), i); logError(m); }
    if (b2 && !u[i].alarmBit2){ snprintf(m, sizeof(m), TR("Модуль %d: аварія bit2 - читаю 0x018F", "Module %d: alarm bit2 - reading 0x018F"), i); logError(m); }
    if (!b2) u[i].reg8F[0] = 0;                 // біт знявся - скидаємо старе значення
    u[i].acFail = ac; u[i].overTemp = ot; u[i].alarmBit2 = b2;
  }
}

// Діагностика CAN/WiFi/модулів + авто-відновлення шини після bus-off
void diagTick() {
  twai_status_info_t s;
  if (twai_get_status_info(&s) == ESP_OK) {
    canTxErrCnt = s.tx_error_counter;
    canRxErrCnt = s.rx_error_counter;
    static twai_state_t prev = TWAI_STATE_RUNNING;
    switch (s.state) {
      case TWAI_STATE_RUNNING:    canStateStr = "running"; break;
      case TWAI_STATE_RECOVERING: canStateStr = "recovering"; break;
      case TWAI_STATE_STOPPED:
        canStateStr = "stopped";
        if (twai_start() == ESP_OK && prev == TWAI_STATE_RECOVERING) logError(TR("CAN відновлено", "CAN recovered"));
        break;
      case TWAI_STATE_BUS_OFF:
        canStateStr = "bus-off";
        if (prev != TWAI_STATE_BUS_OFF) { canBusOff++; logError(TR("CAN bus-off - CAN_H/L / термінатор?", "CAN bus-off - check CAN_H/L / termination")); }
        twai_initiate_recovery();
        break;
    }
    prev = s.state;
  }
  // зникнення відповідей від модулів
  static bool wasAlive = false;
  bool alive = canAlive();
  if (!alive && wasAlive) logError(TR("Немає відповіді від модулів", "No response from modules"));
  wasAlive = alive;
  // WiFi
  static bool wifiWas = true;
  bool wifiUp = (WiFi.status() == WL_CONNECTED);
  if (!wifiUp && wifiWas) logError(TR("WiFi відключено", "WiFi disconnected"));
  wifiWas = wifiUp;

  psuCheck();
}
