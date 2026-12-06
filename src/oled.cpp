#include "app.h"

// oled.cpp — опційний OLED (SSD1306 SPI)
// ---- Опційний OLED + кнопки ------------------------------------------------
#if OLED_ENABLED
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
Adafruit_SSD1306 oled(OLED_WIDTH, OLED_HEIGHT, &SPI, OLED_DC, OLED_RST, OLED_CS);
bool oledOk = false;

void oledInit() {
  SPI.begin(OLED_SCK, -1, OLED_MOSI);           // MISO не потрібен для дисплея
  oledOk = oled.begin(SSD1306_SWITCHCAPVCC);    // для SPI адреса не потрібна
  if (oledOk) { oled.clearDisplay(); oled.setTextColor(SSD1306_WHITE); oled.display(); }
  Serial.printf("[OLED] %s\n", oledOk ? TR("ок", "ok") : TR("не знайдено", "not found"));
}

void oledDraw() {
  if (!oledOk) return;
  oled.clearDisplay();
  // шапка: кількість модулів, стан виходу, наявність CAN
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.printf("R4850 x%d  %s", ag.count, spOutput ? "ON" : "OFF");
  const char* tag = canAlive() ? "CAN"
                  : (strcmp(canStateStr, "bus-off") == 0)    ? "BOFF"
                  : (strcmp(canStateStr, "recovering") == 0) ? "REC"
                  : (strcmp(canStateStr, "running") == 0)    ? "n/u"
                  : "---";
  oled.setCursor(104, 0);
  oled.print(tag);
  // великі значення напруги та струму (сумарні)
  oled.setTextSize(2);
  oled.setCursor(0, 16);
  if (isnan(ag.outV)) oled.print("--.- V"); else oled.printf("%.1f V", ag.outV);
  oled.setCursor(0, 36);
  if (isnan(ag.outA)) oled.print("--.- A"); else oled.printf("%.1f A", ag.outA);
  // підвал: аварія модуля (латиницею) або поточний setpoint
  oled.setTextSize(1);
  oled.setCursor(0, 56);
  int fu = 0; const char* ft = nullptr;
  for (int i = 1; i <= MAX_UNITS; i++) {
    if (unitPresent(i) && u[i].acFail)   { fu = i; ft = "AC-FAIL";  break; }
    if (unitPresent(i) && u[i].overTemp) { fu = i; ft = "OVERTEMP"; break; }
  }
  if (ft)                        oled.printf("! U%d %s", fu, ft);
  else if (millis() < canQuietUntil) oled.printf("CAN start %lus", (canQuietUntil - millis())/1000UL + 1);
  else if (apMode)               oled.print("WiFi AP 192.168.4.1");
  else                           oled.printf("set %.1f V / %.0f A", spVoltage, spCurrent);
  // індикація натискання апаратної кнопки — смужка внизу екрана (~250 мс)
  if (millis() - oledFlash < 250) oled.fillRect(0, 62, OLED_WIDTH, 2, SSD1306_WHITE);
  oled.display();
}
#else
void oledInit() {}
void oledDraw() {}
#endif
