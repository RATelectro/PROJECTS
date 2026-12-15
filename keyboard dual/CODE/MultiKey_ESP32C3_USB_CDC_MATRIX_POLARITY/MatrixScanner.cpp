#include "MatrixScanner.h"
#include "src/hw/IoScheduler.h"

/*
 * Pins and scan timing live in IoScheduler: the matrix is sampled every
 * SCAN_PERIOD_US by the slot timer ISR. This class only debounces the queued
 * samples, using each sample's own timestamp, so loop jitter does not change
 * the debounce time.
 */

void MatrixScanner::begin() {
  memset(_raw, 0, sizeof(_raw));
  memset(_stable, 0, sizeof(_stable));
  memset(_rawChangedAt, 0, sizeof(_rawChangedAt));
  _changedMask = 0;
}

void MatrixScanner::update(uint32_t nowMs) {
  (void)nowMs;
  _changedMask = 0;

  MatrixSample sample;
  while (IoSched.popSample(sample)) {
    for (uint8_t index = 0; index < Config::NUM_KEYS; ++index) {
      const bool pressed = (sample.pressed >> index) & 1ULL;
      if (pressed != _raw[index]) {
        _raw[index] = pressed;
        _rawChangedAt[index] = sample.ms;
      }
      if (_stable[index] != _raw[index] &&
          static_cast<uint32_t>(sample.ms - _rawChangedAt[index]) >= Config::DEBOUNCE_MS) {
        _stable[index] = _raw[index];
        _changedMask |= (1ULL << index);
      }
    }
    /*
     * Report at most one debounced transition per key per update(): the
     * rest of the backlog (if the loop stalled) is consumed next time.
     */
    if (_changedMask != 0) break;
  }
}

bool MatrixScanner::isPressed(uint8_t index) const {
  return index < Config::NUM_KEYS && _stable[index];
}

bool MatrixScanner::rawIsPressed(uint8_t index) const {
  return index < Config::NUM_KEYS && _raw[index];
}

bool MatrixScanner::changed(uint8_t index) const {
  return index < Config::NUM_KEYS && ((_changedMask & (1ULL << index)) != 0);
}

uint64_t MatrixScanner::pressedMask() const {
  uint64_t mask = 0;
  for (uint8_t index = 0; index < Config::NUM_KEYS; ++index) {
    if (_stable[index]) mask |= (1ULL << index);
  }
  return mask;
}
