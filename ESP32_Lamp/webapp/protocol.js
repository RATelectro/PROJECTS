export const SERVICE_UUID = "6e400001-b5a3-f393-e0a9-e50e24dc41a0";
export const RX_UUID = "6e400002-b5a3-f393-e0a9-e50e24dc41a0";
export const TX_UUID = "6e400003-b5a3-f393-e0a9-e50e24dc41a0";
export const BROADCAST_ID = 0xffff;
export const WEB_ID = 0;
export const MAX_PAYLOAD = 226;
export const MAX_MESSAGE_SIZE = 1536;
export const CHUNK_HEADER_SIZE = 11;
export const MAX_CHUNK_DATA = MAX_PAYLOAD - CHUNK_HEADER_SIZE;
export const OTA_CHUNK_SIZE = 160;
export const OTA_FAST_CHUNK_SIZE = 1200;
export const OTA_WINDOW_MESSAGES = 2;

export const MessageType = Object.freeze({
  HELLO: 0x01,
  WEB_HELLO: 0x02,
  HEARTBEAT: 0x03,
  ID_CLAIM: 0x04,
  GET_CONFIG: 0x10,
  CONFIG: 0x11,
  SET_CONFIG: 0x12,
  GET_NEIGHBORS: 0x13,
  NEIGHBORS: 0x14,
  ACK: 0x15,
  ERROR: 0x16,
  COMMAND: 0x17,
  CHUNK: 0x18,
  OTA_BEGIN: 0x20,
  OTA_DATA: 0x21,
  OTA_END: 0x22,
  OTA_STATUS: 0x23,
  TIME_SYNC: 0x30,
  MASTER_CLAIM: 0x31,
});

const textEncoder = new TextEncoder();
const textDecoder = new TextDecoder();

export function encodeText(value) {
  return textEncoder.encode(value);
}

export function decodeText(value) {
  return textDecoder.decode(value);
}

export function encodeJson(value) {
  return encodeText(JSON.stringify(value));
}

export function decodeJson(payload) {
  return JSON.parse(decodeText(payload));
}

export function read16(bytes, offset = 0) {
  return bytes[offset] | (bytes[offset + 1] << 8);
}

export function read32(bytes, offset = 0) {
  return (bytes[offset] | (bytes[offset + 1] << 8) |
    (bytes[offset + 2] << 16) | (bytes[offset + 3] << 24)) >>> 0;
}

export function write16(bytes, value, offset = 0) {
  bytes[offset] = value & 0xff;
  bytes[offset + 1] = (value >>> 8) & 0xff;
}

export function write32(bytes, value, offset = 0) {
  bytes[offset] = value & 0xff;
  bytes[offset + 1] = (value >>> 8) & 0xff;
  bytes[offset + 2] = (value >>> 16) & 0xff;
  bytes[offset + 3] = (value >>> 24) & 0xff;
}

export function crc32Update(crc, data) {
  crc = ~crc;
  for (const byte of data) {
    crc ^= byte;
    for (let bit = 0; bit < 8; bit++) {
      crc = (crc >>> 1) ^ (0xedb88320 & -(crc & 1));
    }
  }
  return (~crc) >>> 0;
}

export function crc32(data) {
  return crc32Update(0, data);
}

export function encodeFrame(frame) {
  const payload = frame.payload || new Uint8Array();
  if (payload.length > MAX_PAYLOAD) throw new Error("Frame payload is too large");
  const output = new Uint8Array(14 + payload.length + 4);
  output[0] = 0x4c;
  output[1] = 0x4d;
  output[2] = 1;
  output[3] = frame.type;
  write16(output, frame.source, 4);
  write16(output, frame.destination, 6);
  write16(output, frame.sequence, 8);
  output[10] = frame.ttl ?? 8;
  output[11] = frame.flags || 0;
  write16(output, payload.length, 12);
  output.set(payload, 14);
  write32(output, crc32(output.subarray(0, 14 + payload.length)), 14 + payload.length);
  return output;
}

export function decodeFrame(input) {
  const bytes = input instanceof Uint8Array ? input : new Uint8Array(input);
  if (bytes.length < 18 || bytes[0] !== 0x4c || bytes[1] !== 0x4d || bytes[2] !== 1) {
    throw new Error("Invalid mesh frame header");
  }
  const payloadLength = read16(bytes, 12);
  if (payloadLength > MAX_PAYLOAD || bytes.length !== 18 + payloadLength) {
    throw new Error("Invalid mesh frame length");
  }
  const crcOffset = 14 + payloadLength;
  if (read32(bytes, crcOffset) !== crc32(bytes.subarray(0, crcOffset))) {
    throw new Error("Mesh frame CRC mismatch");
  }
  return {
    type: bytes[3],
    source: read16(bytes, 4),
    destination: read16(bytes, 6),
    sequence: read16(bytes, 8),
    ttl: bytes[10],
    flags: bytes[11],
    payload: bytes.slice(14, crcOffset),
  };
}

export function chunkFrame(frame) {
  if (frame.payload.length <= MAX_PAYLOAD) return [frame];
  if (frame.payload.length > MAX_MESSAGE_SIZE) throw new Error("Message is too large");
  const expectedCrc = crc32(frame.payload);
  const chunks = [];
  for (let offset = 0; offset < frame.payload.length; offset += MAX_CHUNK_DATA) {
    const part = frame.payload.slice(offset, offset + MAX_CHUNK_DATA);
    const payload = new Uint8Array(CHUNK_HEADER_SIZE + part.length);
    payload[0] = frame.type;
    write16(payload, frame.sequence, 1);
    write16(payload, offset, 3);
    write16(payload, frame.payload.length, 5);
    write32(payload, expectedCrc, 7);
    payload.set(part, CHUNK_HEADER_SIZE);
    chunks.push({ ...frame, type: MessageType.CHUNK, payload });
  }
  return chunks;
}

export class ChunkAssembler {
  constructor() {
    this.transfers = new Map();
  }

  push(frame) {
    if (frame.payload.length < CHUNK_HEADER_SIZE) return null;
    const originalType = frame.payload[0];
    const transfer = read16(frame.payload, 1);
    const offset = read16(frame.payload, 3);
    const total = read16(frame.payload, 5);
    const expectedCrc = read32(frame.payload, 7);
    const data = frame.payload.slice(CHUNK_HEADER_SIZE);
    if (total <= MAX_PAYLOAD || total > MAX_MESSAGE_SIZE || offset % MAX_CHUNK_DATA !== 0 ||
        offset + data.length > total || (offset + MAX_CHUNK_DATA < total && data.length !== MAX_CHUNK_DATA)) {
      return null;
    }
    const key = `${frame.source}:${transfer}`;
    let entry = this.transfers.get(key);
    if (!entry || entry.total !== total || entry.expectedCrc !== expectedCrc) {
      entry = {
        originalType,
        source: frame.source,
        destination: frame.destination,
        transfer,
        total,
        expectedCrc,
        data: new Uint8Array(total),
        present: new Set(),
        touched: Date.now(),
      };
      this.transfers.set(key, entry);
    }
    const index = offset / MAX_CHUNK_DATA;
    if (!entry.present.has(index)) {
      entry.data.set(data, offset);
      entry.present.add(index);
    }
    entry.touched = Date.now();
    const expectedChunks = Math.ceil(total / MAX_CHUNK_DATA);
    if (entry.present.size !== expectedChunks) return null;
    if (crc32(entry.data) !== expectedCrc) {
      this.transfers.delete(key);
      return null;
    }
    this.transfers.delete(key);
    return {
      type: entry.originalType,
      source: entry.source,
      destination: entry.destination,
      sequence: entry.transfer,
      ttl: frame.ttl,
      flags: 0,
      payload: entry.data,
    };
  }

  prune(maxAgeMs = 30000) {
    const now = Date.now();
    for (const [key, entry] of this.transfers) {
      if (now - entry.touched > maxAgeMs) this.transfers.delete(key);
    }
  }
}
