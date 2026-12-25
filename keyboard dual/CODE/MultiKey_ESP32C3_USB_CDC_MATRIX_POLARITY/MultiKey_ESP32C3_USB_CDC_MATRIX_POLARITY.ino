/*
 * MultiKey ESP32-C3 keyboard
 *
 * Arduino IDE:
 *   Board: ESP32C3 Dev Module (or your matching C3 board)
 *   USB Mode: Hardware CDC and JTAG (config/flashing over USB CDC)
 *   USB CDC On Boot: Enabled
 *
 * The ESP32-C3 USB Serial/JTAG controller has fixed descriptors and cannot
 * enumerate as a custom USB HID keyboard. Native USB HID requires an MCU
 * with USB OTG (for example ESP32-S2/S3) or an external USB HID bridge.
 *
 * Libraries: FastLED 3.9+; BLE HID is supplied by Arduino-ESP32 3.x.
 * All application functionality is available through the `keyboard` object.
 */

#include <Arduino.h>

#if !defined(ARDUINO_USB_CDC_ON_BOOT) || (ARDUINO_USB_CDC_ON_BOOT != 1)
#error "Enable USB CDC On Boot; UART0 pins are used by the matrix."
#endif

#include "Keyboard.h"

MultiKey keyboard;

void setup() {
  keyboard.begin();
}

void loop() {
  keyboard.update();
}
