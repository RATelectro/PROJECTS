#include "LampNode.h"

LampNode lamp;

void setup() {
  Serial.begin(115200);
  lamp.begin();
}

void loop() {
  lamp.loop();
}
