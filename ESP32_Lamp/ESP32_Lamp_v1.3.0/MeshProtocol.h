#pragma once

#include <Arduino.h>

namespace mesh {
constexpr uint8_t PROTOCOL_VERSION = 1;
constexpr uint16_t BROADCAST_ID = 0xFFFF;
constexpr uint16_t WEB_ID = 0;
constexpr size_t HEADER_SIZE = 14;
constexpr size_t CRC_SIZE = 4;
constexpr size_t MAX_PAYLOAD = 226;
constexpr size_t MAX_FRAME_SIZE = HEADER_SIZE + MAX_PAYLOAD + CRC_SIZE;
constexpr size_t MAX_MESSAGE_SIZE = 1536;
constexpr size_t CHUNK_HEADER_SIZE = 11;
constexpr size_t MAX_CHUNK_DATA = MAX_PAYLOAD - CHUNK_HEADER_SIZE;

enum MessageType : uint8_t {
  HELLO = 0x01,
  WEB_HELLO = 0x02,
  HEARTBEAT = 0x03,
  ID_CLAIM = 0x04,
  GET_CONFIG = 0x10,
  CONFIG = 0x11,
  SET_CONFIG = 0x12,
  GET_NEIGHBORS = 0x13,
  NEIGHBORS = 0x14,
  ACK = 0x15,
  ERROR = 0x16,
  COMMAND = 0x17,
  CHUNK = 0x18,
  OTA_BEGIN = 0x20,
  OTA_DATA = 0x21,
  OTA_END = 0x22,
  OTA_STATUS = 0x23,
  TIME_SYNC = 0x30,
  MASTER_CLAIM = 0x31
};

struct Frame {
  uint8_t type;
  uint8_t flags;
  uint16_t source;
  uint16_t destination;
  uint16_t sequence;
  uint8_t ttl;
  const uint8_t* payload;
  size_t payloadLength;
};

uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t length);
uint32_t crc32(const uint8_t* data, size_t length);
size_t encodeFrame(const Frame& frame, uint8_t* output, size_t outputSize);
bool decodeFrame(const uint8_t* input, size_t length, Frame& frame);
void write16(uint8_t* output, uint16_t value);
void write32(uint8_t* output, uint32_t value);
void write64(uint8_t* output, uint64_t value);
uint16_t read16(const uint8_t* input);
uint32_t read32(const uint8_t* input);
uint64_t read64(const uint8_t* input);
}
