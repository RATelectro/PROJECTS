#pragma once

#include <Arduino.h>

namespace board {
constexpr uint8_t STRIP_DATA_PIN = 2;
constexpr uint16_t STRIP_LED_COUNT = 12;
constexpr uint8_t USER_LED_PIN = 8;
constexpr bool USER_LED_ACTIVE_LOW = true;
constexpr uint32_t USER_LED_PWM_FREQUENCY = 5000;
constexpr uint8_t USER_LED_PWM_RESOLUTION = 8;

constexpr size_t MAX_MESH_LINKS = 3;
constexpr size_t MAX_OUTGOING_LINKS = 2;
constexpr size_t MAX_NEIGHBORS = 24;
constexpr uint8_t DEFAULT_MESH_TTL = 8;
constexpr uint32_t HEARTBEAT_INTERVAL_MS = 5000;
constexpr uint32_t ANIMATION_FRAME_INTERVAL_MS = 20;
constexpr uint32_t TIME_SYNC_INTERVAL_MS = 2000;
constexpr uint32_t TIME_SYNC_LINK_COMPENSATION_US = 12000;
constexpr uint32_t NEIGHBOR_TIMEOUT_MS = 20000;
 }

#ifndef ESP32_LAMP_FIRMWARE_VERSION
#define ESP32_LAMP_FIRMWARE_VERSION "1.3.0"
#endif
