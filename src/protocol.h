#pragma once
#include <stdint.h>

// ---- Протокол R48xx --------------------------------------------------------
// Команди шлемо broadcast (addr 0) -> діють на всі модулі одночасно.
// Відповіді читаємо per-unit за полем адреси в CAN ID (біти 22..16).
static const uint32_t ID_REQUEST = 0x108040FE;   // data-запит до всіх
static const uint32_t ID_SET     = 0x108080FE;   // запис регістра на всі
// (per-unit було б 0x1081..FE для addr1, 0x1082..FE для addr2, тощо)
static inline uint8_t idProto(uint32_t id){ return (id >> 23) & 0x3F; }  // =0x21
static inline uint8_t idAddr (uint32_t id){ return (id >> 16) & 0x7F; }  // 1..N
static inline uint8_t idCmd  (uint32_t id){ return (id >> 8)  & 0xFF; }  // 0x40/0x82

// Регістри статусу (data[1]); значення = int32 з data[4..7], big-endian
enum {
  R_INPUT_POWER = 0x70, R_INPUT_FREQ = 0x71, R_INPUT_CURR = 0x72,
  R_OUTPUT_POWER= 0x73, R_EFFICIENCY = 0x74, R_OUTPUT_VOLT= 0x75,
  R_MAX_CURR    = 0x76, R_INPUT_VOLT = 0x78, R_TEMP_OUT   = 0x7F,
  R_TEMP_IN     = 0x80, R_OUT_CURR1  = 0x81, R_OUT_CURR2  = 0x82,
  R_ALARM       = 0x83
};
// Регістри запису (data[0]=0x01, data[1]=reg)
static const uint8_t SET_VOLT_ONLINE  = 0x00;  // V*1024, скидається при втраті CAN
static const uint8_t SET_VOLT_OFFLINE = 0x01;  // V*1024, енергонезалежний дефолт
static const uint8_t SET_CURR_ONLINE  = 0x03;  // (A/max)*1250
static const uint8_t SET_CURR_OFFLINE = 0x04;
static const uint8_t SET_STANDBY      = 0x32;  // data[3]: 0=увімк, 1=standby
static const uint8_t SET_FAN_DUTY     = 0x14;  // data[2..3] BE = (%/100)*25600
static const uint8_t SET_FAN_MODE     = 0x34;  // data[3]: 0=auto, 1=max, 2=max(persist)

// Читання регістрів через "get" (команда 0x82) — теж broadcast
static const uint32_t ID_GET_REQ   = 0x108082FE;
// Handshake-запит (cmd 0x50) поадресно: 0x1081 50 FE, 0x1082 50 FE … Модуль
// відповідає на 0x108N507F своїм серійником (рег. 0x02), типом плати (0x03/0x04)
// і слотом (0x06). Так робочі проєкти «знайомляться» з кожним модулем.
static inline uint32_t idHandshake(uint8_t addr){ return 0x108050FEUL + ((uint32_t)addr << 16); }
// Запис регістра на КОНКРЕТНИЙ модуль за адресою: 0x1081 80 FE, 0x1082 80 FE …
// (ID_SET з addr=0 — broadcast на всі). Потрібно для індивідуального вкл/викл.
static inline uint32_t idSet(uint8_t addr){ return 0x108080FEUL + ((uint32_t)addr << 16); }
static const uint8_t  R_FAN_STATUS = 0x87;      // 0x0187: min duty / duty target / RPM
static const uint8_t  R_DETAIL     = 0x8F;      // 0x018F: детальна аварійна інфо (коли bit2 у 0x83)
