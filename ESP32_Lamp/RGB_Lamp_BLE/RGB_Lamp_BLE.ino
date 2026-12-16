// RGB_Lamp_BLE.ino — 28x WS2812B strip on GPIO2, driven by FastLED,
// controlled over BLE (Web Bluetooth) from the bundled webapp.
//
// Modes: 0 static color, 1..10 animated effects (see lamp.cpp).
// Every animation has its own palette (24 to choose from) and hue shift,
// plus global speed and brightness. 4 daily schedule timers switch
// mode/brightness automatically once the clock is synced from the webapp.
#include "lamp.h"

void setup() {
  Serial.begin(115200);
  lampInit();   // LED strip + apply settings
  timersInit(); // software clock (restored from NVS if previously synced)
  bleInit();    // loads saved settings, starts BLE advertising
}

void loop() {
  bleTick();   // handle incoming BLE commands
  lampTick();  // render the current animation at ~50 fps
  timersTick();// evaluate the daily schedule once per second
}
