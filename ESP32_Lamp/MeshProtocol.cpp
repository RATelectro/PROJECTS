#include "MeshProtocol.h"

namespace mesh {
void write16(uint8_t* output, uint16_t value) {
  output[0] = value & 0xFF;
  output[1] = value >> 8;
}

void write32(uint8_t* output, uint32_t value) {
  output[0] = value & 0xFF;
  output[1] = (value >> 8) & 0xFF;
  output[2] = (value >> 16) & 0xFF;
  output[3] = (value >> 24) & 0xFF;
}

void write64(uint8_t* output, uint64_t value) {
  write32(output, value & 0xFFFFFFFFULL);
  write32(output + 4, value >> 32);
}

uint16_t read16(const uint8_t* input) {
  return static_cast<uint16_t>(input[0]) | (static_cast<uint16_t>(input[1]) << 8);
}

uint32_t read32(const uint8_t* input) {
  return static_cast<uint32_t>(input[0]) |
         (static_cast<uint32_t>(input[1]) << 8) |
         (static_cast<uint32_t>(input[2]) << 16) |
         (static_cast<uint32_t>(input[3]) << 24);
}

uint64_t read64(const uint8_t* input) {
  return static_cast<uint64_t>(read32(input)) |
         (static_cast<uint64_t>(read32(input + 4)) << 32);
}

uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t length) {
  crc = ~crc;
  for (size_t i = 0; i < length; ++i) {
    crc ^= data[i];
    for (uint8_t bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ (0xEDB88320UL & (0UL - (crc & 1UL)));
    }
  }
  return ~crc;
}

uint32_t crc32(const uint8_t* data, size_t length) {
  return crc32Update(0, data, length);
}

size_t encodeFrame(const Frame& frame, uint8_t* output, size_t outputSize) {
  if (frame.payloadLength > MAX_PAYLOAD ||
      outputSize < HEADER_SIZE + frame.payloadLength + CRC_SIZE ||
      (frame.payloadLength > 0 && frame.payload == nullptr)) {
    return 0;
  }

  output[0] = 'L';
  output[1] = 'M';
  output[2] = PROTOCOL_VERSION;
  output[3] = frame.type;
  write16(output + 4, frame.source);
  write16(output + 6, frame.destination);
  write16(output + 8, frame.sequence);
  output[10] = frame.ttl;
  output[11] = frame.flags;
  write16(output + 12, frame.payloadLength);
  if (frame.payloadLength > 0) {
    memcpy(output + HEADER_SIZE, frame.payload, frame.payloadLength);
  }
  const size_t crcOffset = HEADER_SIZE + frame.payloadLength;
  write32(output + crcOffset, crc32(output, crcOffset));
  return crcOffset + CRC_SIZE;
}

bool decodeFrame(const uint8_t* input, size_t length, Frame& frame) {
  if (input == nullptr || length < HEADER_SIZE + CRC_SIZE || input[0] != 'L' ||
      input[1] != 'M' || input[2] != PROTOCOL_VERSION) {
    return false;
  }

  const size_t payloadLength = read16(input + 12);
  if (payloadLength > MAX_PAYLOAD || length != HEADER_SIZE + payloadLength + CRC_SIZE) {
    return false;
  }

  const size_t crcOffset = HEADER_SIZE + payloadLength;
  if (read32(input + crcOffset) != crc32(input, crcOffset)) {
    return false;
  }

  frame.type = input[3];
  frame.source = read16(input + 4);
  frame.destination = read16(input + 6);
  frame.sequence = read16(input + 8);
  frame.ttl = input[10];
  frame.flags = input[11];
  frame.payload = input + HEADER_SIZE;
  frame.payloadLength = payloadLength;
  return true;
}
}
