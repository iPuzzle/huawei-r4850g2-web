# Changelog

Усі помітні зміни проєкту. Формат — [Keep a Changelog](https://keepachangelog.com/uk/1.1.0/),
версії за [SemVer](https://semver.org/lang/uk/). English summary below.

## [Unreleased]

### Виправлено
- **Недоступний MQTT-брокер більше не зупиняє контролер.** Обмін із брокером винесено з `loop()` в окрему задачу FreeRTOS. Раніше кожна спроба підключення до вимкненого хоста блокувала головний цикл на ~3 с із кожних 5 (а запис у «завислий» сокет — до 10 с): зупинялось опитування CAN, вебінтерфейс і OLED, губились відповіді модулів. Команда з вебінтерфейсу в такий момент могла ще й спричинити перезапуск по watchdog.

### Додано
- Аварійний перезапуск (паніка / watchdog / brownout) одразу після старту потрапляє в «Останню помилку» на дашборді та в Home Assistant.
- Кнопка **«Перезавантажити контролер»** у «Налаштуваннях» (`POST /api/reboot`): лише перезапуск, без запису значень у NVS чи в модулі.

## [0.3.0] — 2026-11-14

### Додано
- **Тихий старт CAN** (`CAN_QUIET_START_MS`, за замовч. 10 с): після ввімкнення контролер не передає в шину, щоб модулі встигли самі розподілити адреси за серійниками.
- **Пауза на переузгодженні адрес** (`CAN_NEG_QUIET_MS`, за замовч. 6 с): щойно на шині зʼявляються кадри `30 01/30 02`, контролер замовкає, даючи модулям чисте вікно для пересортування — лікує «видно лише перший модуль» при гарячому доєднанні.
- **Handshake-запит** (`0x108N50FE`): зчитування серійника (рег. `0x02`), типу плати (`0x03/0x04`) і слота (`0x06`) кожного модуля; показ `тип · SN · слот` у картці «Модулі».
- **Debug-секція «Діагностика CAN (trace)»** у дашборді: кільцевий буфер кадрів шини (RX+TX, разом із негоціацією) з підсвіткою rx/tx/neg, режимами «знімок старту» і «Рухомий»; корисно для розбору адресації та аварій.

### Виправлено
- Багатомодульна адресація: кілька **сумісних** модулів тепер стабільно піднімаються в паралель (G5 з G2 на одній шині не узгоджуються — тримати на окремих шинах).

## [0.2.0] — 2026-11-11

### Додано
- **Вхід по паролю** (HTTP Basic Auth) для вебінтерфейсу та WebSocket у режимі роботи; у режимі точки доступу (первинне налаштування) пароль не вимагається. Логін/пароль за замовчуванням `admin`/`admin`, пароль зберігається в NVS і змінюється з дашборду (`/api/password`, мін. 6 символів).
- **Оновлення прошивки**: через браузер (`/update`, завантаження `firmware.bin`) і мережеве ArduinoOTA (`pio run -e esp32dev_ota -t upload`).
- **Збереження MQTT без перезавантаження** — окрема кнопка в секції «Налаштування» (`/api/mqtt`, застосовується одразу, не вимагає Wi-Fi).
- **Налаштування Wi-Fi прямо в дашборді** (раніше — лише окрема сторінка): скан, збереження, забути мережу всередині згортуваної секції «Налаштування».
- **Дефолтні значення модулів**: запис напруги/струму в offline-регістри модулів для standalone-старту без контролера (команди `def_v`, `def_a`, `def_write` у WebSocket/MQTT; числові сутності в Home Assistant).
- **Збереження уставок у NVS** — остання напруга/струм/стан виходу відновлюються після повного зникнення живлення.
- **Індикація натискання** веб- та апаратних кнопок.
- **Браузерне превʼю** вебморди без прошивки (`tools/gen_preview.py` → `preview/index.html`, `preview/wifi.html`; запускається перед кожним `pio run`).
- Окрема картка **«Статус підключень»** (MQTT, CAN) унизу дашборду.

### Змінено
- **Повний редизайн** вебінтерфейсу у стилі jkbms-web (темні токени, картки, плитки, згортувані секції).
- Розділи налаштувань (Wi-Fi/MQTT, дефолтні значення, оновлення, пароль) зведено в **одну згортувану секцію «Налаштування»**.
- Проєкт переведено на **PlatformIO** (`platformio.ini`, `src_dir → huawei_r4850g2_esp32`, `env esp32dev`/`esp32dev_ota`, авто-підтягування бібліотек).
- Таблиця розділів — **`min_spiffs.csv`** (два app-слоти для OTA); першу прошивку робити через USB.
- OLED спрощено: показує кількість модулів, напругу і струм.
- Структуру переміщено: прошивка тепер у `huawei_r4850g2_esp32/` у корені (без префікса `src/`).

### Прибрано
- **Автоматична зарядка LiFePO4** (CV/CC з таперингом, стан-машина заряду та відповідні команди, MQTT-топіки й сутності Home Assistant). Контролер керує напругою/струмом/виходом; фінальне відсічення лишається за BMS.

## [0.1.0] — 2026-11-10

### Додано
- Керування Huawei R4850G2 через CAN (TWAI, 125 кбіт/с, 29-бітні ID): напруга, сумарний ліміт струму, вихід вкл/викл (broadcast).
- Підтримка кількох модулів паралельно (до `MAX_UNITS`), поділ сумарного струму між онлайн-модулями з перерахунком при зміні кількості.
- Моніторинг по кожному модулю/фазі: вхід/вихід напруга, струм, потужність, ККД, температури, оберти вентилятора, частота мережі, слово аварій, втрата AC, перегрів, деталь `0x018F`.
- Керування вентилятором (авто / ручний рівень / максимум).
- Веб-дашборд (UK/EN) з живим оновленням по WebSocket.
- Інтеграція з Home Assistant через MQTT з автовиявленням (сенсори, числа, перемикачі, бінарні сенсори аварій, per-module).
- Опційний OLED SSD1306 (SPI) та апаратні кнопки (вкл/викл, струм +/−).
- Діагностика CAN з автовідновленням шини (bus-off).
- Captive-портал для первинного налаштування Wi-Fi/MQTT.

---

## English summary

### [Unreleased]
- **Fixed:** an unreachable MQTT broker no longer stalls the controller — the MQTT client now runs in its own FreeRTOS task instead of `loop()`. Connecting to a powered-off host used to block the main loop for ~3 s out of every 5 (and writes to a stalled socket for up to 10 s), freezing CAN polling, the web UI and the OLED; a web command at that moment could also trip the watchdog.
- **Added:** an abnormal restart (panic / watchdog / brownout) is reported as "Last error" right after boot; a "Reboot controller" button in Settings (`POST /api/reboot`) that only restarts, writing nothing to NVS or the modules.

### [0.3.0] — 2026-11-14
- **Added:** CAN quiet start (`CAN_QUIET_START_MS`) so modules self-assign addresses on a silent bus; renegotiation pause (`CAN_NEG_QUIET_MS`) that mutes the controller on `30 01/30 02` frames — fixes "only the first module is seen" on hot-join; handshake query (`0x108N50FE`) reading each module's serial/board-type/slot, shown as `type · SN · slot` in the Modules card; a "CAN diagnostics (trace)" debug section (ring buffer of bus frames, rx/tx/neg colouring, boot-snapshot and rolling modes).
- **Fixed:** several **compatible** modules now come up reliably in parallel (a G5 and a G2 do not negotiate together on one bus — keep them on separate buses).

### [0.2.0] — 2026-11-11
- **Added:** password login (Basic Auth; open in AP mode; `admin`/`admin`, changeable from the dashboard); firmware update over browser (`/update`) and network (ArduinoOTA); MQTT live-save without reboot (`/api/mqtt`); inline Wi-Fi setup in the dashboard; module default values written to offline registers (`def_v`/`def_a`/`def_write`); setpoint persistence in NVS (survives full power loss); button-press feedback; browser preview tooling (`tools/gen_preview.py`); a separate "Connection status" card.
- **Changed:** full jkbms-web-style redesign; all settings merged into one collapsible section; moved to PlatformIO (`esp32dev`/`esp32dev_ota`); `min_spiffs.csv` partitions for OTA (first flash over USB); simplified OLED; sources moved to `huawei_r4850g2_esp32/` (no `src/` prefix).
- **Removed:** LiFePO4 auto-charge (state machine, commands, MQTT topics, HA entities) — the BMS remains the final cut-off.

### [0.1.0] — 2026-11-10
- Initial release: CAN control, multi-unit parallel operation, per-module/per-phase monitoring, fan control, UK/EN web dashboard, Home Assistant MQTT discovery, optional OLED + buttons, CAN diagnostics with bus recovery, captive-portal setup.
