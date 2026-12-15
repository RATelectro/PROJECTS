import { MeshClient } from "./mesh-client.js";
import {
  BROADCAST_ID,
  MessageType,
  OTA_CHUNK_SIZE,
  OTA_FAST_CHUNK_SIZE,
  OTA_WINDOW_MESSAGES,
  crc32,
  decodeJson,
  encodeJson,
  write32,
} from "./protocol.js";

const client = new MeshClient();
const state = {
  nodes: new Map(),
  drafts: new Map(),
  dirty: new Set(),
  selected: null,
  connectedId: null,
  master: null,
  neighbors: new Map(),
  otaStates: new Map(),
  latency: [],
  presets: loadPresets(),
  otaRunning: false,
  otaUpdateAll: false,
  currentOtaRate: null,
  changeInProgress: false,
};

const $ = (id) => document.getElementById(id);
const editableFields = [
  "id", "name", "enabled", "brightness", "color", "animation", "period", "on", "low", "high",
  "mirror", "hide", "wifiMode", "wifiSsid", "wifiPassword", "otaPassword",
];
let toastTimer;
let otaRenderTimer;
let firmwarePreparation = null;
let estimateVersion = 0;

function otaLabel(id) {
  const update = state.otaStates.get(id);
  if (!update) return "";
  if (update.status === "error") return `Failed: ${update.error}`;
  if (update.status === "updated") return "Updated";
  if (update.status === "stopped") return "Stopped";
  if (update.status === "rebooting") return "Rebooting";
  if (update.status === "verifying") return "Verifying";
  if (update.status === "queued") return "Queued";
  const percent = Math.floor(update.progress || 0);
  return `${update.status === "resuming" ? "Resuming" : "Updating"} ${percent}%`;
}

function setOtaState(id, status, progress = 0, error = "") {
  state.otaStates.set(id, { status, progress, error });
  clearTimeout(otaRenderTimer);
  otaRenderTimer = setTimeout(() => {
    renderNodes();
    renderOtaTargets();
  }, 150);
}

function element(tag, options = {}, children = []) {
  const node = document.createElement(tag);
  Object.assign(node, options);
  for (const child of Array.isArray(children) ? children : [children]) {
    node.append(child instanceof Node ? child : document.createTextNode(String(child)));
  }
  return node;
}

function clone(value) {
  return JSON.parse(JSON.stringify(value));
}

async function deflateRaw(data) {
  if (typeof CompressionStream === "undefined") {
    throw new Error("This browser does not support DEFLATE compression");
  }
  const stream = new Blob([data]).stream().pipeThrough(new CompressionStream("deflate-raw"));
  return new Uint8Array(await new Response(stream).arrayBuffer());
}

async function prepareFirmware(file) {
  const compress = $("ota-compress").checked;
  if (firmwarePreparation?.file === file && firmwarePreparation.compress === compress) {
    return firmwarePreparation;
  }
  const original = new Uint8Array(await file.arrayBuffer());
  if (!original.length) throw new Error("Firmware file is empty");
  let data = original;
  let compressed = false;
  if (compress) {
    const deflated = await deflateRaw(original);
    if (deflated.length < original.length) {
      data = deflated;
      compressed = true;
    }
  }
  firmwarePreparation = {
    file,
    compress,
    data,
    imageSize: original.length,
    expectedCrc: crc32(original),
    compressed,
  };
  return firmwarePreparation;
}

function formatDuration(seconds) {
  const total = Math.max(1, Math.round(seconds));
  if (total < 60) return `${total}s`;
  if (total < 3600) return `${Math.floor(total / 60)}m ${total % 60}s`;
  return `${Math.floor(total / 3600)}h ${Math.floor(total % 3600 / 60)}m`;
}

function estimatedOtaRate(fast) {
  if (state.currentOtaRate) return state.currentOtaRate;
  const fallback = fast ? 1000 : 500;
  try {
    return Number(localStorage.getItem(fast ? "lampMeshOtaRateFast" : "lampMeshOtaRateSlow")) || fallback;
  } catch {
    return fallback;
  }
}

function recordOtaRate(fast, rate) {
  const key = fast ? "lampMeshOtaRateFast" : "lampMeshOtaRateSlow";
  const bounded = Math.max(50, Math.min(100000, rate));
  try {
    const previous = Number(localStorage.getItem(key));
    localStorage.setItem(key, String(previous ? previous * 0.5 + bounded * 0.5 : bounded));
  } catch {}
}

async function updateOtaEstimate() {
  const version = ++estimateVersion;
  const file = $("firmware-file").files[0];
  if (!file) {
    $("ota-estimate").textContent = "Select a firmware image to estimate update time.";
    return;
  }
  try {
    const prepared = await prepareFirmware(file);
    if (version !== estimateVersion) return;
    const fast = $("ota-fast").checked;
    const rate = estimatedOtaRate(fast);
    const perNode = prepared.data.length / rate + 5;
    const count = state.otaUpdateAll
      ? state.nodes.size
      : document.querySelectorAll("#ota-targets input:checked").length;
    const total = count ? ` · ~${formatDuration(perNode * count)} for ${count} node${count === 1 ? "" : "s"}` : "";
    $("ota-estimate").textContent = `Approx. ${formatDuration(perNode)}/node${total} at ${(rate / 1024).toFixed(1)} KB/s`;
  } catch (error) {
    if (version === estimateVersion) $("ota-estimate").textContent = error.message;
  }
}

function animationName(value) {
  return ["Blink", "Flash / breathe", "Sequential breathe"][value] || "Unknown";
}

function defaultNode(id, name = `Lamp ${id}`) {
  return {
    id, name, enabled: true, brightness: 63, color: "#FF8020", animation: 0,
    period: 1000, on: 50, low: 8, high: 100, mirror: true, hide: false,
    wifiMode: 0, wifiSsid: "", wifiPassword: "", otaPassword: "", fw: "—",
    ledCount: 0, master: false, connected: false, wifiStatus: "Off", wifiIp: "—", otaReady: false, lastSeen: Date.now(),
  };
}

function configPayload(config, save) {
  const payload = { save };
  for (const field of editableFields) payload[field] = config[field];
  payload.brightness = Math.round(Number(config.brightness) * 2.55);
  return payload;
}

function normalizeConfig(config) {
  const normalized = { ...defaultNode(config.id), ...config };
  normalized.brightness = Math.round(Number(config.brightness ?? 160) / 2.55);
  normalized.lastSeen = Date.now();
  return normalized;
}

function toast(message, isError = false) {
  const node = $("toast");
  node.textContent = message;
  node.style.borderColor = isError ? "var(--danger)" : "var(--accent)";
  node.classList.add("visible");
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => node.classList.remove("visible"), 4000);
}

function log(message) {
  const lines = $("activity-log").textContent.split("\n").filter(Boolean);
  lines.push(`${new Date().toLocaleTimeString()}  ${message}`);
  $("activity-log").textContent = lines.slice(-14).join("\n");
}

function updateConnectionUi() {
  $("connection-dot").classList.toggle("connected", client.connected);
  $("connection-label").textContent = client.connected
    ? `Connected${state.connectedId !== null ? ` through node ${state.connectedId}` : ""}`
    : "Not connected";
  $("connect").textContent = client.connected ? "Disconnect" : "Connect Bluetooth";
  $("master-id").textContent = state.connectedId ?? "—";
  $("connection-master-id").textContent = state.master ?? "—";
  updateMasterUi();
}

function markDirty(id) {
  state.dirty.add(Number(id));
  updateDirtyLabel();
}

function updateDirtyLabel() {
  $("dirty-label").textContent = state.dirty.size
    ? `${state.dirty.size} node${state.dirty.size === 1 ? "" : "s"} with pending changes`
    : "No pending changes";
}

function updateConfigButtons() {
  const busy = state.changeInProgress || state.otaRunning;
  for (const id of ["refresh", "revert", "apply", "save"]) $(id).disabled = busy;
  $("start-ota").disabled = busy;
  $("start-all-ota").disabled = busy;
  updateMasterUi();
}

function upsertConfig(config) {
  if (!Number.isInteger(config.id) || config.id < 0 || config.id > 999) return;
  const normalized = normalizeConfig(config);
  state.nodes.set(normalized.id, normalized);
  if (!state.dirty.has(normalized.id)) state.drafts.set(normalized.id, clone(normalized));
  if (normalized.id === state.master && !normalized.master) state.master = null;
  if (normalized.master) state.master = normalized.id;
  if (normalized.connected) state.connectedId = normalized.id;
  if (state.selected === null) state.selected = normalized.id;
  renderNodes();
  renderOtaTargets();
  updateConnectionUi();
}

function nodeRssi(id) {
  const report = state.neighbors.get(id);
  if (!report?.length) return null;
  return report.reduce((nearest, entry) => !nearest || entry[1] > nearest[1] ? entry : nearest, null);
}

function renderNodes() {
  const body = $("nodes-body");
  body.replaceChildren();
  const nodes = [...state.nodes.values()].sort((a, b) => a.id - b.id);
  $("reachable-count").textContent = nodes.filter((node) => Date.now() - node.lastSeen < 15000).length;
  if (!nodes.length) {
    body.append(element("tr", {}, element("td", { colSpan: 7, className: "empty" }, "No nodes discovered.")));
    return;
  }
  for (const node of nodes) {
    const rssi = nodeRssi(node.id);
    const row = element("tr", { className: `selectable${state.selected === node.id ? " selected" : ""}` });
    row.addEventListener("click", () => selectNode(node.id));
    row.append(
      element("td", { className: Date.now() - node.lastSeen < 15000 ? "online" : "offline" },
        Date.now() - node.lastSeen < 15000 ? "● Online" : "○ Stale"),
      element("td", {}, node.id),
      element("td", {}, node.name || `Lamp ${node.id}`),
      element("td", {}, rssi === null ? "—" : `${rssi[1]} dBm · ID ${rssi[0]}`),
      element("td", {}, animationName(node.animation)),
    );
    const otaText = otaLabel(node.id);
    const otaClass = state.otaStates.get(node.id)?.status === "error" ? "error"
      : state.otaStates.get(node.id)?.status === "updated" ? "complete" : "";
    row.append(element("td", {}, [
      element("span", { className: "node-version" }, node.fw || "—"),
      element("span", { className: `ota-state ${otaClass}` }, otaText),
    ]));
    const identify = element("button", { type: "button" }, "Identify");
    identify.addEventListener("click", (event) => {
      event.stopPropagation();
      identifyNode(node.id);
    });
    const remove = element("button", { type: "button", title: "Remove from this webapp only; node NVS is unchanged" }, "Remove");
    remove.addEventListener("click", (event) => {
      event.stopPropagation();
      removeNodeFromWebapp(node.id);
    });
    row.append(element("td", {}, element("div", { className: "button-row" }, [identify, remove])));
    body.append(row);
  }
  renderNeighbors();
}

function selectNode(id) {
  if (!state.nodes.has(id)) return;
  state.selected = id;
  fillNodeEditor();
  fillAnimationEditor();
  renderNodes();
}

function removeNodeFromWebapp(id) {
  if (state.otaRunning) return toast("Wait for OTA to finish");
  if (state.connectedId === id) return toast("Disconnect before removing the Bluetooth bridge from the list");
  if (!state.nodes.has(id)) return;
  state.nodes.delete(id);
  state.drafts.delete(id);
  state.dirty.delete(id);
  state.neighbors.delete(id);
  state.otaStates.delete(id);
  for (const [nodeId, report] of state.neighbors) {
    state.neighbors.set(nodeId, report.filter(([neighborId]) => neighborId !== id));
  }
  if (state.master === id) state.master = null;
  if (state.selected === id) {
    state.selected = state.nodes.keys().next().value ?? null;
    fillNodeEditor();
    fillAnimationEditor();
  }
  updateDirtyLabel();
  renderNodes();
  renderOtaTargets();
  updateConnectionUi();
  log(`Removed node ${id} from the webapp list; firmware and NVS are unchanged`);
}

function removeStaleNodes() {
  if (state.otaRunning) return toast("Wait for OTA to finish");
  const staleIds = [...state.nodes.values()]
    .filter((node) => Date.now() - node.lastSeen > 60000 && node.id !== state.connectedId)
    .map((node) => node.id);
  if (!staleIds.length) return toast("No stale nodes to remove");
  for (const id of staleIds) removeNodeFromWebapp(id);
  log(`Removed ${staleIds.length} stale node${staleIds.length === 1 ? "" : "s"} from the list`);
}

function fillNodeEditor() {
  const config = state.drafts.get(state.selected);
  $("node-editor").disabled = !config;
  $("selected-label").textContent = config ? `Node ${config.id} · firmware ${config.fw || "—"}` : "Select a node in the table.";
  if (!config) return;
  $("node-id").value = config.id;
  $("node-name").value = config.name;
  $("node-enabled").checked = config.enabled;
  $("node-hide").checked = config.hide;
  $("node-mirror").checked = config.mirror;
}

function stageSelected(field, value) {
  const config = state.drafts.get(state.selected);
  if (!config) return;
  config[field] = value;
  markDirty(state.selected);
}

function fillAnimationEditor() {
  const config = state.drafts.get(state.selected);
  if (!config) return;
  $("animation-color").value = config.color;
  $("animation-hex").value = config.color.toUpperCase();
  $("animation-brightness").value = config.brightness;
  $("animation-kind").value = config.animation;
  $("animation-period").value = Math.min(60000, config.period);
  $("animation-on").value = config.on;
  $("animation-low").value = config.low;
  $("animation-high").value = config.high;
  updateAnimationLabels();
}

function updateAnimationLabels() {
  $("brightness-value").textContent = `${$("animation-brightness").value}%`;
  $("period-value").textContent = `${$("animation-period").value} ms`;
  $("on-value").textContent = `${$("animation-on").value}%`;
  $("low-value").textContent = `${$("animation-low").value}%`;
  $("high-value").textContent = `${$("animation-high").value}%`;
  $("blink-options").hidden = $("animation-kind").value !== "0";
  $("flash-options").hidden = $("animation-kind").value === "0";
}

function stageAnimation() {
  updateAnimationLabels();
  const ids = $("animation-target").value === "all" ? [...state.drafts.keys()] : [state.selected];
  for (const id of ids) {
    const config = state.drafts.get(id);
    if (!config) continue;
    Object.assign(config, {
      brightness: Number($("animation-brightness").value),
      color: $("animation-hex").value.toUpperCase(),
      animation: Number($("animation-kind").value),
      period: Number($("animation-period").value),
      on: Number($("animation-on").value),
      low: Number($("animation-low").value),
      high: Number($("animation-high").value),
    });
    markDirty(id);
  }
}

async function refresh() {
  if (!client.connected) return toast("Connect to a lamp first", true);
  await client.send(MessageType.GET_CONFIG, BROADCAST_ID);
  await client.send(MessageType.GET_NEIGHBORS, BROADCAST_ID);
}

async function command(id, name, extra = {}) {
  if (!client.connected) throw new Error("Not connected");
  return client.request(MessageType.COMMAND, id, encodeJson({ command: name, ...extra }));
}

async function identifyNode(id) {
  try {
    await command(id, "identify", { duration: 8000 });
    log(`Identify started on node ${id}`);
    toast(`Node ${id} is identifying for 8 seconds`);
  } catch (error) {
    toast(error.message, true);
  }
}

function validateDrafts() {
  const ids = new Map();
  for (const [oldId, config] of state.drafts) {
    const id = Number(config.id);
    if (!Number.isInteger(id) || id < 0 || id > 999) throw new Error(`Node ${oldId} has an invalid ID`);
    if (ids.has(id) && ids.get(id) !== oldId) throw new Error(`Duplicate node ID ${id}`);
    ids.set(id, oldId);
    if (!/^#[0-9A-F]{6}$/i.test(config.color)) throw new Error(`Node ${oldId} has an invalid color`);
    if (config.wifiMode === 1 && config.wifiPassword && config.wifiPassword.length < 8) {
      throw new Error(`Node ${oldId}: AP passwords need at least eight characters`);
    }
    if (config.wifiMode === 2 && !config.wifiSsid) throw new Error(`Node ${oldId}: STA mode needs an SSID`);
  }
}

async function sendChanges(save) {
  if (state.changeInProgress) return toast("Another configuration operation is already in progress");
  state.changeInProgress = true;
  updateConfigButtons();
  try {
    await sendChangesInternal(save);
  } catch (error) {
    log(`${save ? "NVS save" : "Apply"} failed: ${error.message}`);
    toast(error.message, true);
  } finally {
    state.changeInProgress = false;
    updateConfigButtons();
  }
}

async function sendChangesInternal(save) {
  if (!client.connected) return toast("Connect to a lamp first", true);
  if (!save && !state.dirty.size) return toast("There are no pending changes");
  const pendingIds = save ? [...state.nodes.keys()] : [...state.dirty];
  if (!pendingIds.length) return toast("No nodes discovered");
  try {
    validateDrafts();
  } catch (error) {
    return toast(error.message, true);
  }
  log(`${save ? "Saving all parameters to NVS" : "Applying changes"} on ${pendingIds.length} node${pendingIds.length === 1 ? "" : "s"}…`);
  for (const oldId of pendingIds) {
    const draft = state.drafts.get(oldId);
    try {
      const response = await client.request(
        MessageType.SET_CONFIG,
        oldId,
        encodeJson(configPayload(draft, save)),
        6000,
        2,
      );
      const config = decodeJson(response.payload);
      state.dirty.delete(oldId);
      if (config.id !== oldId) {
        state.nodes.delete(oldId);
        state.drafts.delete(oldId);
        if (state.selected === oldId) state.selected = config.id;
        if (state.master === oldId) state.master = config.id;
        if (state.connectedId === oldId) state.connectedId = config.id;
      }
      upsertConfig(config);
      log(`${save ? "Saved" : "Applied"} node ${oldId}${config.id !== oldId ? ` → ${config.id}` : ""}`);
    } catch (error) {
      log(`Node ${oldId}: ${error.message}`);
      toast(`Node ${oldId}: ${error.message}`, true);
    }
  }
  updateDirtyLabel();
  renderNodes();
  log(`${save ? "NVS save" : "Apply"} finished${state.dirty.size ? ` with ${state.dirty.size} node(s) still pending` : " successfully"}`);
}

function loadPresets() {
  try {
    const presets = JSON.parse(localStorage.getItem("lampMeshPresets") || "[]");
    return Array.from({ length: 10 }, (_, index) => presets[index] || null);
  } catch {
    return Array(10).fill(null);
  }
}

function persistPresets() {
  localStorage.setItem("lampMeshPresets", JSON.stringify(state.presets));
}

function renderPresets() {
  const grid = $("preset-grid");
  grid.replaceChildren();
  state.presets.forEach((preset, index) => {
    const card = element("div", { className: "preset" });
    const name = element("input", { maxLength: 32, value: preset?.name || `Preset ${index + 1}`, ariaLabel: `Preset ${index + 1} name` });
    const details = element("p", { className: "hint" }, preset
      ? `${preset.nodes.length} nodes · ${new Date(preset.savedAt).toLocaleString()}`
      : "Empty slot");
    const save = element("button", {}, "Save current");
    const load = element("button", { disabled: !preset }, "Load");
    const remove = element("button", { className: "danger", disabled: !preset }, "Clear");
    save.addEventListener("click", () => {
      const nodes = [...state.drafts.values()].map((config) => {
        const copy = clone(config);
        delete copy.lastSeen;
        return copy;
      });
      state.presets[index] = { name: name.value.trim() || `Preset ${index + 1}`, savedAt: Date.now(), nodes };
      persistPresets();
      renderPresets();
      log(`Saved ${nodes.length} node configuration(s) to preset ${index + 1}`);
      toast(`Saved preset ${index + 1}`);
    });
    load.addEventListener("click", () => {
      for (const config of state.presets[index].nodes) {
        const existing = state.nodes.get(config.id) || defaultNode(config.id);
        const restored = { ...existing, ...clone(config), lastSeen: Date.now() };
        state.nodes.set(config.id, restored);
        state.drafts.set(config.id, clone(restored));
        markDirty(config.id);
      }
      renderNodes();
      fillNodeEditor();
      fillAnimationEditor();
      log(`Loaded preset ${index + 1}; changes are pending`);
      toast(`Loaded preset ${index + 1}; apply to send it`);
    });
    remove.addEventListener("click", () => {
      state.presets[index] = null;
      persistPresets();
      renderPresets();
      log(`Cleared preset ${index + 1}`);
    });
    card.append(name, details, element("div", { className: "button-row" }, [save, load, remove]));
    grid.append(card);
  });
}

function renderNeighbors() {
  const body = $("neighbors-body");
  body.replaceChildren();
  const nodes = [...state.nodes.keys()].sort((a, b) => a - b);
  for (const id of nodes) {
    const row = element("tr");
    row.append(element("td", {}, id));
    const report = state.neighbors.get(id) || [];
    for (let index = 0; index < 4; index++) {
      row.append(element("td", {}, report[index] ? `ID ${report[index][0]} · ${report[index][1]} dBm` : "—"));
    }
    body.append(row);
  }
  if (!nodes.length) body.append(element("tr", {}, element("td", { colSpan: 5, className: "empty" }, "No measurements.")));

  const matrix = $("rssi-matrix");
  matrix.replaceChildren();
  const allRssi = [...state.neighbors.values()].flat().map((entry) => entry[1]);
  if (!allRssi.length) {
    matrix.append(element("p", { className: "empty" }, "No neighbor measurements received."));
    return;
  }
  const strongest = Math.max(...allRssi);
  const weakest = Math.min(...allRssi);
  const table = element("table");
  const header = element("tr", {}, element("th", {}, "ID"));
  for (const id of nodes) header.append(element("th", {}, id));
  const thead = element("thead", {}, header);
  const tbody = element("tbody");
  for (const source of nodes) {
    const row = element("tr", {}, element("th", {}, source));
    const report = state.neighbors.get(source) || [];
    for (const destination of nodes) {
      const measurement = report.find(([id]) => id === destination);
      if (!measurement) {
        row.append(element("td", { className: "muted" }, source === destination ? "—" : "·"));
        continue;
      }
      const rssi = measurement[1];
      const ratio = strongest === weakest ? 1 : (rssi - weakest) / (strongest - weakest);
      const cell = element("td", { className: "rssi-cell", title: `Normalized to ${strongest} dBm` }, `${rssi}`);
      cell.style.background = `hsl(${Math.round(ratio * 120)} 65% 55%)`;
      row.append(cell);
    }
    tbody.append(row);
  }
  table.append(thead, tbody);
  matrix.append(table);
}

function drawLatencyChart() {
  const canvas = $("latency-chart");
  const context = canvas.getContext("2d");
  const width = canvas.width;
  const height = canvas.height;
  context.clearRect(0, 0, width, height);
  context.strokeStyle = "#324057";
  context.lineWidth = 1;
  for (let line = 1; line < 4; line++) {
    context.beginPath();
    context.moveTo(0, height * line / 4);
    context.lineTo(width, height * line / 4);
    context.stroke();
  }
  if (state.latency.length < 2) return;
  const maximum = Math.max(100, ...state.latency) * 1.15;
  context.strokeStyle = "#62a8ff";
  context.lineWidth = 3;
  context.beginPath();
  state.latency.forEach((value, index) => {
    const x = index / (59) * width;
    const y = height - 12 - value / maximum * (height - 24);
    if (index === 0) context.moveTo(x, y); else context.lineTo(x, y);
  });
  context.stroke();
  context.fillStyle = "#9cacbf";
  context.font = "20px system-ui";
  context.fillText(`${Math.round(maximum)} ms`, 10, 24);
}

function updateMasterUi() {
  const eligible = client.connected && state.connectedId !== null && state.connectedId === state.master;
  const config = state.master === null ? null : state.nodes.get(state.master);
  $("wifi-master-id").textContent = state.master ?? "—";
  $("wifi-bridge-id").textContent = state.connectedId ?? "—";
  $("wifi-state").textContent = config?.wifiStatus || "—";
  $("wifi-ip").textContent = config?.wifiIp || "—";
  $("ota-ready").textContent = config ? (config.otaReady ? "Ready on port 3232" : "Not ready") : "—";
  $("set-master").disabled = state.changeInProgress || state.otaRunning || !client.connected || state.connectedId === null || eligible;
  $("set-master").textContent = eligible ? "Connected node is master" : "Make connected node master";
  $("release-master").disabled = state.changeInProgress || state.otaRunning || !eligible;
  document.querySelectorAll("#wifi-editor input, #wifi-editor select").forEach((input) => { input.disabled = !eligible; });
  $("wifi-master-hint").textContent = !client.connected
    ? "Connect to a lamp to choose the Wi-Fi master."
    : eligible
      ? `Node ${state.master} is the Wi-Fi master. Settings and live status are active.`
      : state.master === null
        ? `Connected to node ${state.connectedId}. No Wi-Fi master is selected.`
        : `Bluetooth bridge is node ${state.connectedId}; Wi-Fi master is node ${state.master}. Settings are read-only.`;
  if (!state.dirty.has(state.master)) fillWifiEditor();
}

function fillWifiEditor() {
  const config = state.drafts.get(state.master);
  if (!config) return;
  $("wifi-mode").value = config.wifiMode;
  $("wifi-ssid").value = config.wifiSsid;
  $("wifi-password").value = config.wifiPassword;
  $("ota-password").value = config.otaPassword;
}

function stageMaster(field, value) {
  const config = state.drafts.get(state.master);
  if (!config) return;
  config[field] = value;
  markDirty(state.master);
}

async function setMasterSelection(becomeMaster) {
  if (state.changeInProgress || state.otaRunning) return toast("Another operation is already in progress");
  const id = state.connectedId;
  if (!client.connected || id === null) return toast("Connect to a lamp first", true);
  try {
    await command(id, "setMaster", { master: becomeMaster });
    if (becomeMaster && state.master !== null && state.master !== id) {
      const previous = state.nodes.get(state.master);
      if (previous) previous.master = false;
      const previousDraft = state.drafts.get(state.master);
      if (previousDraft) previousDraft.master = false;
    }
    state.master = becomeMaster ? id : null;
    const node = state.nodes.get(id);
    if (node) node.master = becomeMaster;
    const draft = state.drafts.get(id);
    if (draft) draft.master = becomeMaster;
    log(becomeMaster ? `Node ${id} selected as Wi-Fi master` : `Node ${id} released Wi-Fi master role`);
    updateConnectionUi();
    setTimeout(() => refresh().catch(() => {}), 400);
  } catch (error) {
    log(`Master selection failed: ${error.message}`);
    toast(error.message, true);
  }
}

function renderOtaTargets() {
  const container = $("ota-targets");
  const checked = new Set([...container.querySelectorAll("input:checked")].map((input) => Number(input.dataset.id)));
  const hadTargets = container.childElementCount > 0;
  container.replaceChildren();
  for (const node of [...state.nodes.values()].sort((a, b) => a.id - b.id)) {
    const input = element("input", { type: "checkbox", checked: hadTargets ? checked.has(node.id) : true });
    input.dataset.id = node.id;
    const otaText = otaLabel(node.id);
    const label = element("label", { className: "check" }, [input, `Node ${node.id} · ${node.fw || "unknown"}${node.id === state.connectedId ? " · Bluetooth bridge, updated last" : ""}${otaText ? ` · ${otaText}` : ""}`]);
    container.append(label);
  }
  if (!state.nodes.size) container.append(element("p", { className: "hint" }, "No nodes discovered."));
  updateOtaEstimate();
}

async function updateNodeFirmware(id, firmware, expectedCrc, onProgress, onStage = () => {}, fast = false,
                                  imageSize = firmware.length, compressed = false) {
  log(`Node ${id}: starting BLE OTA (${firmware.length} bytes)`);
  onStage("starting", 0);
  const beginFrame = await client.request(
    MessageType.OTA_BEGIN,
    id,
    encodeJson({ size: firmware.length, imageSize, crc: expectedCrc, compressed, fast }),
    10000,
    3,
  );
  const begin = decodeJson(beginFrame.payload);
  if (!begin.ok) throw new Error(begin.error || "OTA begin failed");
  let offset = Math.min(begin.offset || 0, firmware.length);
  onStage(offset > 0 ? "resuming" : "updating", offset / firmware.length * 100);
  if (offset > 0) log(`Node ${id}: resuming at ${offset}`);

  const chunkSize = fast ? OTA_FAST_CHUNK_SIZE : OTA_CHUNK_SIZE;
  let recoveries = 0;
  while (offset < firmware.length) {
    const windowCount = Math.min(fast ? OTA_WINDOW_MESSAGES : 1,
      Math.ceil((firmware.length - offset) / chunkSize));
    let nextOffset = offset;
    let recovered = false;
    for (let index = 0; index < windowCount; index++) {
      const length = Math.min(chunkSize, firmware.length - nextOffset);
      const payload = new Uint8Array(4 + length);
      write32(payload, nextOffset);
      payload.set(firmware.subarray(nextOffset, nextOffset + length), 4);
      const lastInWindow = index === windowCount - 1;
      if (!lastInWindow) {
        await client.send(MessageType.OTA_DATA, id, payload, undefined, false);
        nextOffset += length;
        continue;
      }

      const response = await client.request(
        MessageType.OTA_DATA, id, payload, fast ? 12000 : 8000, 3, !fast,
      );
      const status = decodeJson(response.payload);
      if (!status.ok) {
        if (fast && /offset/i.test(status.error || "") && status.offset <= nextOffset + length) {
          nextOffset = status.offset;
          recovered = true;
          recoveries++;
          if (recoveries > 3) throw new Error("Too many OTA offset recovery attempts");
          log(`Node ${id}: recovering OTA from offset ${nextOffset}`);
          break;
        }
        const message = status.error || `OTA failed at ${nextOffset}`;
        throw new Error(status.code === undefined ? message : `${message} (code ${status.code})`);
      }
      if (status.offset !== nextOffset + length) {
        throw new Error(`Invalid acknowledged offset ${status.offset}`);
      }
      nextOffset = status.offset;
    }
    offset = nextOffset;
    if (!recovered) {
      recoveries = 0;
      onProgress(offset);
    }
  }

  onStage("verifying", 100);
  const finishPayload = new Uint8Array(4);
  write32(finishPayload, expectedCrc);
  const finishFrame = await client.request(MessageType.OTA_END, id, finishPayload, 10000, 3);
  const finish = decodeJson(finishFrame.payload);
  if (!finish.ok || !finish.done) throw new Error(finish.error || "Firmware verification failed");
  onStage("rebooting", 100);
  log(`Node ${id}: update verified; rebooting`);
}

async function startOta(updateAll = false) {
  if (state.otaRunning) return;
  if (state.changeInProgress) return toast("Wait for the configuration operation to finish");
  if (!client.connected) return toast("Connect to a lamp first", true);
  const file = $("firmware-file").files[0];
  if (!file) return toast("Select an application .bin file", true);
  const fast = $("ota-fast").checked;
  if (updateAll) {
    await refresh();
    await new Promise((resolve) => setTimeout(resolve, 750));
    document.querySelectorAll("#ota-targets input").forEach((input) => { input.checked = true; });
  }
  const ids = updateAll
    ? [...state.nodes.keys()]
    : [...$("ota-targets").querySelectorAll("input:checked")].map((input) => Number(input.dataset.id));
  if (!ids.length) return toast("Select at least one node", true);
  if (state.dirty.size && !confirm("There are unapplied settings. Continue with firmware update?")) return;

  state.otaRunning = true;
  state.otaUpdateAll = updateAll;
  updateConfigButtons();
  $("start-ota").disabled = true;
  $("start-all-ota").disabled = true;
  $("ota-progress").value = 0;
  let currentId = null;
  try {
    const { data: firmware, imageSize, expectedCrc, compressed } = await prepareFirmware(file);
    log(compressed
      ? `DEFLATE: ${imageSize} → ${firmware.length} bytes (${(firmware.length / imageSize * 100).toFixed(1)}%)`
      : "Using uncompressed OTA");
    updateOtaEstimate();
    ids.sort((a, b) => (a === state.connectedId ? 1 : 0) - (b === state.connectedId ? 1 : 0));
    for (const id of ids) setOtaState(id, "queued", 0);
    log(`${fast ? "Fast" : "Animation-friendly"} OTA started on ${ids.length} node(s)`);
    const totalBytes = firmware.length * ids.length;
    let completedBytes = 0;
    for (const id of ids) {
      currentId = id;
      const nodeStarted = performance.now();
      $("ota-status").textContent = `Updating node ${id}…`;
      setOtaState(id, "updating", 0);
      await updateNodeFirmware(id, firmware, expectedCrc, (offset) => {
        const elapsed = Math.max(0.001, (performance.now() - nodeStarted) / 1000);
        state.currentOtaRate = Math.max(50, Math.min(100000, offset / elapsed));
        updateOtaEstimate();
        $("ota-progress").value = (completedBytes + offset) / totalBytes * 100;
        setOtaState(id, "updating", offset / firmware.length * 100);
      }, (stage, progress) => setOtaState(id, stage, progress), fast, imageSize, compressed);
      const duration = Math.max(0.001, (performance.now() - nodeStarted) / 1000);
      recordOtaRate(fast, firmware.length / duration);
      state.currentOtaRate = null;
      updateOtaEstimate();
      log(`Node ${id}: OTA completed in ${formatDuration(duration)}`);
      completedBytes += firmware.length;
      currentId = null;
      $("ota-progress").value = completedBytes / totalBytes * 100;
    }
    $("ota-status").textContent = "All selected updates completed. Nodes are rebooting.";
    log(`OTA completed on ${ids.length} node(s)`);
    toast("Firmware updates completed");
  } catch (error) {
    if (currentId !== null) setOtaState(currentId, "error", 0, error.message);
    for (const id of ids) {
      if (state.otaStates.get(id)?.status === "queued") setOtaState(id, "stopped", 0);
    }
    $("ota-status").textContent = error.message;
    log(`OTA stopped: ${error.message}`);
    toast(error.message, true);
  } finally {
    state.otaRunning = false;
    state.otaUpdateAll = false;
    state.currentOtaRate = null;
    updateConfigButtons();
    updateOtaEstimate();
    $("start-ota").disabled = false;
    $("start-all-ota").disabled = false;
  }
}

client.onFrame = (frame) => {
  try {
    if (frame.type === MessageType.CONFIG) {
      upsertConfig(decodeJson(frame.payload));
    } else if (frame.type === MessageType.HEARTBEAT) {
      const heartbeat = decodeJson(frame.payload);
      if (!heartbeat.id) return;
      const existing = state.nodes.get(heartbeat.id) || defaultNode(heartbeat.id);
      Object.assign(existing, {
        name: heartbeat.name || existing.name,
        fw: heartbeat.fw || existing.fw,
        color: heartbeat.color || existing.color,
        animation: heartbeat.animation ?? existing.animation,
        master: heartbeat.master ?? existing.master,
        lastSeen: Date.now(),
      });
      state.nodes.set(heartbeat.id, existing);
      if (!state.drafts.has(heartbeat.id)) state.drafts.set(heartbeat.id, clone(existing));
      if (existing.id === state.master && !existing.master) state.master = null;
      if (existing.master) state.master = existing.id;
      renderNodes();
      renderOtaTargets();
      updateMasterUi();
    } else if (frame.type === MessageType.NEIGHBORS) {
      const report = decodeJson(frame.payload);
      state.neighbors.set(report.id, report.neighbors || []);
      renderNeighbors();
      renderNodes();
    } else if (frame.type === MessageType.OTA_STATUS) {
      const status = decodeJson(frame.payload);
      if (!status.ok) {
        log(`Node ${frame.source}: OTA error ${status.error || "unknown"} (code ${status.code ?? "unknown"}, compressed ${status.offset ?? "?"}, image ${status.imageOffset ?? "?"})`);
      }
    }
  } catch (error) {
    console.warn("Could not parse node message", error);
  }
};

client.onDisconnect = () => {
  state.connectedId = null;
  updateConnectionUi();
  log("Bluetooth disconnected");
  toast("Bluetooth disconnected", true);
};

$("connect").addEventListener("click", async () => {
  if (client.connected) return client.disconnect();
  if (client.connecting) return;
  $("connect").disabled = true;
  $("connect").textContent = "Connecting…";
  state.master = null;
  state.connectedId = null;
  state.neighbors.clear();
  try {
    await client.connect();
    log("Bluetooth connected");
    setTimeout(() => refresh().catch((error) => toast(error.message, true)), 400);
  } catch (error) {
    if (error.name === "NotFoundError") toast("No lamp selected");
    else toast(error.message, true);
  } finally {
    $("connect").disabled = false;
    updateConnectionUi();
  }
});

$("refresh").addEventListener("click", () => refresh().catch((error) => toast(error.message, true)));
$("apply").addEventListener("click", () => sendChanges(false));
$("save").addEventListener("click", () => sendChanges(true));
$("revert").addEventListener("click", async () => {
  if (state.changeInProgress) return toast("Another configuration operation is already in progress");
  if (!client.connected) return toast("Connect to a lamp first", true);
  if (!confirm("Discard pending changes and restore every reachable node’s stored NVS configuration?")) return;
  state.changeInProgress = true;
  updateConfigButtons();
  try {
    await client.send(MessageType.COMMAND, BROADCAST_ID, encodeJson({ command: "revert" }));
    state.dirty.clear();
    updateDirtyLabel();
    log("Requested all reachable nodes to restore stored NVS configuration");
    setTimeout(() => refresh().catch(() => {}), 500);
    toast("Stored configurations requested");
  } catch (error) {
    log(`Revert failed: ${error.message}`);
    toast(error.message, true);
  } finally {
    state.changeInProgress = false;
    updateConfigButtons();
  }
});
$("remove-stale").addEventListener("click", removeStaleNodes);
$("show-all").addEventListener("click", async () => {
  try {
    await client.send(MessageType.COMMAND, BROADCAST_ID, encodeJson({ command: "showAll" }));
    log("Requested temporary BLE advertising on all nodes");
    toast("All nodes will advertise for two minutes");
  } catch (error) { toast(error.message, true); }
});
$("refresh-neighbors").addEventListener("click", async () => {
  if (!client.connected) return;
  await client.send(MessageType.GET_NEIGHBORS, BROADCAST_ID);
});
$("identify-selected").addEventListener("click", () => {
  if (state.selected !== null) identifyNode(state.selected);
});
$("clear-id").addEventListener("click", async () => {
  if (state.selected === null || !confirm(`Clear node ${state.selected}’s ID and restart automatic assignment?`)) return;
  try {
    const oldId = state.selected;
    await command(oldId, "clearId");
    state.nodes.delete(oldId);
    state.drafts.delete(oldId);
    state.dirty.delete(oldId);
    state.selected = null;
    renderNodes();
    log(`Cleared ID on node ${oldId}; automatic assignment started`);
    toast("ID cleared; the node will negotiate a new one");
  } catch (error) { toast(error.message, true); }
});
$("restart-selected").addEventListener("click", async () => {
  if (state.selected === null || !confirm(`Restart node ${state.selected}?`)) return;
  try {
    await command(state.selected, "restart");
    log(`Restart requested on node ${state.selected}`);
  } catch (error) { toast(error.message, true); }
});

for (const [id, field, type] of [
  ["node-id", "id", "number"], ["node-name", "name", "string"],
  ["node-enabled", "enabled", "boolean"], ["node-hide", "hide", "boolean"],
  ["node-mirror", "mirror", "boolean"],
]) {
  $(id).addEventListener("input", () => {
    stageSelected(field, type === "number" ? Number($(id).value) : type === "boolean" ? $(id).checked : $(id).value);
  });
}
$("node-editor").addEventListener("submit", (event) => event.preventDefault());
$("wifi-editor").addEventListener("submit", (event) => event.preventDefault());
$("animation-target").addEventListener("change", fillAnimationEditor);
for (const id of ["animation-brightness", "animation-kind", "animation-period", "animation-on", "animation-low", "animation-high"]) {
  $(id).addEventListener("input", stageAnimation);
}
$("animation-color").addEventListener("input", () => {
  $("animation-hex").value = $("animation-color").value.toUpperCase();
  stageAnimation();
});
$("animation-hex").addEventListener("change", () => {
  const value = $("animation-hex").value.toUpperCase();
  if (!/^#[0-9A-F]{6}$/.test(value)) return toast("Use #RRGGBB format", true);
  $("animation-color").value = value;
  stageAnimation();
});
$("copy-hex").addEventListener("click", async () => {
  await navigator.clipboard.writeText($("animation-hex").value.toUpperCase());
  toast("Hex color copied");
});
$("set-master").addEventListener("click", () => setMasterSelection(true));
$("release-master").addEventListener("click", () => setMasterSelection(false));
for (const [id, field, numeric] of [
  ["wifi-mode", "wifiMode", true], ["wifi-ssid", "wifiSsid", false],
  ["wifi-password", "wifiPassword", false], ["ota-password", "otaPassword", false],
]) {
  $(id).addEventListener("input", () => stageMaster(field, numeric ? Number($(id).value) : $(id).value));
}
$("start-ota").addEventListener("click", () => startOta(false));
$("start-all-ota").addEventListener("click", () => startOta(true));
$("firmware-file").addEventListener("change", () => {
  firmwarePreparation = null;
  updateOtaEstimate();
});
$("ota-compress").addEventListener("change", () => {
  firmwarePreparation = null;
  updateOtaEstimate();
});
$("ota-fast").addEventListener("change", updateOtaEstimate);
$("ota-targets").addEventListener("change", updateOtaEstimate);

document.querySelectorAll(".tab").forEach((tab) => {
  tab.addEventListener("click", () => {
    document.querySelectorAll(".tab").forEach((item) => item.classList.toggle("active", item === tab));
    document.querySelectorAll(".tab-panel").forEach((panel) => panel.classList.toggle("active", panel.id === `tab-${tab.dataset.tab}`));
    if (tab.dataset.tab === "connections") drawLatencyChart();
  });
});

let pingRunning = false;
setInterval(async () => {
  if (!client.connected || state.connectedId === null || state.otaRunning || state.changeInProgress || pingRunning) return;
  pingRunning = true;
  const started = performance.now();
  try {
    await client.request(MessageType.GET_CONFIG, state.connectedId, new Uint8Array(), 2500, 0);
    const elapsed = performance.now() - started;
    state.latency.push(elapsed);
    state.latency = state.latency.slice(-60);
    $("latency").textContent = `${elapsed.toFixed(0)} ms`;
    drawLatencyChart();
  } catch {
    $("latency").textContent = "Timeout";
  } finally {
    pingRunning = false;
  }
}, 5000);

setInterval(() => {
  client.assembler.prune();
  renderNodes();
}, 5000);

renderPresets();
updateDirtyLabel();
updateConnectionUi();
drawLatencyChart();
log("Webapp ready");
