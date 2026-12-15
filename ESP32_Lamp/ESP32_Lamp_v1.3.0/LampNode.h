#pragma once

#include <Arduino.h>

class LampNode {
 public:
  struct Impl;

  LampNode();
  ~LampNode();
  void begin();
  void loop();

 private:
  Impl* impl;
};
