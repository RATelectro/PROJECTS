import {
  BROADCAST_ID,
  ChunkAssembler,
  MessageType,
  RX_UUID,
  SERVICE_UUID,
  TX_UUID,
  WEB_ID,
  chunkFrame,
  decodeFrame,
  decodeJson,
  encodeFrame,
} from "./protocol.js";

export class MeshClient {
  constructor() {
    this.device = null;
    this.rx = null;
    this.tx = null;
    this.nextSequence = (Math.floor(Math.random() * 65534) + 1) & 0xffff;
    this.pending = new Map();
    this.operationQueue = Promise.resolve();
    this.assembler = new ChunkAssembler();
    this.connecting = false;
    this.onFrame = () => {};
    this.onDisconnect = () => {};
    this.notificationHandler = (event) => {
      try {
        const value = event.target.value;
        this.receive(decodeFrame(new Uint8Array(value.buffer, value.byteOffset, value.byteLength)));
      } catch (error) {
        console.warn("Rejected mesh notification", error);
      }
    };
  }

  get connected() {
    return Boolean(this.device?.gatt?.connected);
  }

  async connect() {
    if (this.connecting || this.connected) return;
    if (!navigator.bluetooth) {
      throw new Error("Web Bluetooth is unavailable. Use Chrome or Edge on HTTPS or localhost.");
    }
    this.connecting = true;
    let device;
    try {
      device = await navigator.bluetooth.requestDevice({
        filters: [{ services: [SERVICE_UUID] }],
        optionalServices: [SERVICE_UUID],
      });
      this.device = device;
      device.addEventListener("gattserverdisconnected", () => this.handleDisconnect(device));

      let lastError;
      for (let attempt = 0; attempt < 3; attempt++) {
        try {
          const server = await device.gatt.connect();
          const service = await server.getPrimaryService(SERVICE_UUID);
          this.rx = await service.getCharacteristic(RX_UUID);
          this.tx = await service.getCharacteristic(TX_UUID);
          await this.tx.startNotifications();
          this.tx.addEventListener("characteristicvaluechanged", this.notificationHandler);
          if (!device.gatt.connected) throw new Error("GATT disconnected during setup");
          await this.send(MessageType.WEB_HELLO, BROADCAST_ID, new Uint8Array());
          return;
        } catch (error) {
          lastError = error;
          this.rx = null;
          this.tx = null;
          if (device.gatt.connected) device.gatt.disconnect();
          if (attempt < 2) {
            await new Promise((resolve) => setTimeout(resolve, 350 * (attempt + 1)));
          }
        }
      }
      throw lastError || new Error("Could not initialize the GATT connection");
    } catch (error) {
      if (this.device === device) this.device = null;
      throw error;
    } finally {
      this.connecting = false;
      if (!this.connected) {
        this.rx = null;
        this.tx = null;
      }
    }
  }

  disconnect() {
    if (this.device?.gatt?.connected) this.device.gatt.disconnect();
  }

  handleDisconnect(device = this.device) {
    if (device !== this.device || device?.gatt?.connected) return;
    this.rx = null;
    this.tx = null;
    if (this.connecting) return;
    this.device = null;
    for (const pending of this.pending.values()) {
      clearTimeout(pending.timer);
      pending.reject(new Error("Bluetooth disconnected"));
    }
    this.pending.clear();
    this.onDisconnect();
  }

  allocateSequence() {
    const sequence = this.nextSequence;
    this.nextSequence = (this.nextSequence + 1) & 0xffff;
    if (this.nextSequence === 0) this.nextSequence = 1;
    return sequence;
  }

  enqueueOperation(operation) {
    const result = this.operationQueue.then(operation, operation);
    this.operationQueue = result.catch(() => {});
    return result;
  }

  async send(type, destination, payload = new Uint8Array(), sequence = this.allocateSequence(), withResponse = true) {
    return this.enqueueOperation(() => this.sendNow(type, destination, payload, sequence, withResponse));
  }

  async sendNow(type, destination, payload, sequence, withResponse) {
    if (!this.connected || !this.rx) throw new Error("Not connected to a lamp");
    const original = {
      type,
      source: WEB_ID,
      destination,
      sequence,
      ttl: 8,
      flags: 0,
      payload,
    };
    const chunks = chunkFrame(original);
    for (const chunk of chunks) {
      if (chunks.length > 1) chunk.sequence = this.allocateSequence();
      const encoded = encodeFrame(chunk);
      if (withResponse && this.rx.writeValueWithResponse) {
        await this.rx.writeValueWithResponse(encoded);
      } else if (!withResponse && this.rx.writeValueWithoutResponse) {
        await this.rx.writeValueWithoutResponse(encoded);
      } else if (this.rx.writeValue) {
        await this.rx.writeValue(encoded);
      } else {
        await this.rx.writeValueWithResponse(encoded);
      }
      if (!withResponse && chunks.length > 1) {
        await new Promise((resolve) => setTimeout(resolve, 2));
      }
    }
    return sequence;
  }

  receive(frame) {
    if (frame.type === MessageType.CHUNK) {
      frame = this.assembler.push(frame);
      if (!frame) return;
    }
    let key = `${frame.source}:${frame.sequence}`;
    let pending = this.pending.get(key);
    if (!pending) {
      for (const [candidateKey, candidate] of this.pending) {
        if (candidate.sequence === frame.sequence) {
          key = candidateKey;
          pending = candidate;
          break;
        }
      }
    }
    if (pending) {
      this.pending.delete(key);
      clearTimeout(pending.timer);
      if (frame.type === MessageType.ERROR) {
        let message = "Node rejected the request";
        try { message = decodeJson(frame.payload).error || message; } catch {}
        pending.reject(new Error(message));
      } else {
        pending.resolve(frame);
      }
    }
    this.onFrame(frame);
  }

  async request(type, destination, payload = new Uint8Array(), timeoutMs = 4500, retries = 2, withResponse = true) {
    if (destination === BROADCAST_ID) throw new Error("A request needs a unicast destination");
    return this.enqueueOperation(async () => {
      let lastError;
      for (let attempt = 0; attempt <= retries; attempt++) {
        const sequence = this.allocateSequence();
        const key = `${destination}:${sequence}`;
        const response = new Promise((resolve, reject) => {
          const timer = setTimeout(() => {
            this.pending.delete(key);
            reject(new Error(`Node ${destination} did not respond`));
          }, timeoutMs);
          this.pending.set(key, { resolve, reject, timer, sequence });
        });
        try {
          await this.sendNow(type, destination, payload, sequence, withResponse);
          return await response;
        } catch (error) {
          const pending = this.pending.get(key);
          if (pending) {
            clearTimeout(pending.timer);
            this.pending.delete(key);
          }
          lastError = error;
          if (!this.connected) break;
        }
      }
      throw lastError || new Error("Request failed");
    });
  }
}
