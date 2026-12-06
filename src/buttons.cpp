#include "app.h"

// buttons.cpp — опційні апаратні кнопки
#if BUTTONS_ENABLED
Button btnOn{ BTN_ONOFF_PIN, false, 0 }, btnUp{ BTN_CURR_UP_PIN, false, 0 }, btnDn{ BTN_CURR_DN_PIN, false, 0 };

void buttonsInit() {
  pinMode(BTN_ONOFF_PIN,   INPUT_PULLUP);
  pinMode(BTN_CURR_UP_PIN, INPUT_PULLUP);
  pinMode(BTN_CURR_DN_PIN, INPUT_PULLUP);
}

void buttonsPoll() {
  if (btnOn.pressed()) {                              // перемикання виходу
    spOutput = !spOutput; applyOutput(spOutput);
    markSp(); oledFlash = millis(); mqttPublishState();
  }
  if (btnUp.pressed()) {                              // струм + (сумарний)
    spCurrent = constrain(spCurrent + CURR_STEP, CURR_MIN, CURR_MAX * MAX_UNITS);
    applyCurrent(spCurrent);
    markSp(); oledFlash = millis(); mqttPublishState();
  }
  if (btnDn.pressed()) {                              // струм −
    spCurrent = constrain(spCurrent - CURR_STEP, CURR_MIN, CURR_MAX * MAX_UNITS);
    applyCurrent(spCurrent);
    markSp(); oledFlash = millis(); mqttPublishState();
  }
}
#else
void buttonsInit() {}
void buttonsPoll() {}
#endif
