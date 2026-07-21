"use strict";

const SERVICE_UUID = "d4c10001-2d65-4f51-bd0a-8f5ea7c9a001";
const DATA_UUID = "d4c10002-2d65-4f51-bd0a-8f5ea7c9a001";
const PACKET_LENGTH = 20;
const MAX_SAMPLES = 120;
const MAX_LOG_LINES = 500;

const STATUS_TEXT = {
  0: "正常",
  1: "通道 1 错误",
  2: "通道 2 错误",
  3: "双通道错误",
  4: "BLE / Notify 未就绪",
  5: "BLE 发送错误",
  6: "数据饱和",
};

const elements = {
  browserNotice: document.querySelector("#browserNotice"),
  connectButton: document.querySelector("#connectButton"),
  disconnectButton: document.querySelector("#disconnectButton"),
  demoButton: document.querySelector("#demoButton"),
  connectionDot: document.querySelector("#connectionDot"),
  connectionStatus: document.querySelector("#connectionStatus"),
  deviceName: document.querySelector("#deviceName"),
  sequenceValue: document.querySelector("#sequenceValue"),
  packetStatus: document.querySelector("#packetStatus"),
  frameCount: document.querySelector("#frameCount"),
  differenceValue: document.querySelector("#differenceValue"),
  differenceBadge: document.querySelector("#differenceBadge"),
  gaugeValue: document.querySelector("#gaugeValue"),
  miniSwatch1: document.querySelector("#miniSwatch1"),
  miniSwatch2: document.querySelector("#miniSwatch2"),
  trendChart: document.querySelector("#trendChart"),
  chartEmpty: document.querySelector("#chartEmpty"),
  historyList: document.querySelector("#historyList"),
  exportButton: document.querySelector("#exportButton"),
  rawLog: document.querySelector("#rawLog"),
  autoScroll: document.querySelector("#autoScroll"),
  copyLogButton: document.querySelector("#copyLogButton"),
  clearLogButton: document.querySelector("#clearLogButton"),
  toast: document.querySelector("#toast"),
};

const channelElements = [1, 2].map((channel) => ({
  swatch: document.querySelector(`#channel${channel}Swatch`),
  badge: document.querySelector(`#channel${channel}Badge`),
  clear: document.querySelector(`#channel${channel}Clear`),
  red: document.querySelector(`#channel${channel}Red`),
  green: document.querySelector(`#channel${channel}Green`),
  blue: document.querySelector(`#channel${channel}Blue`),
  brightness: document.querySelector(`#channel${channel}Brightness`),
  ratio: document.querySelector(`#channel${channel}Ratio`),
}));

let bluetoothDevice = null;
let dataCharacteristic = null;
let samples = [];
let logLines = [];
let frameCount = 0;
let chartChannel = 1;
let demoTimer = null;
let demoPhase = 0;
let demoSequence = 0;
let toastTimer = null;

function showToast(message) {
  elements.toast.textContent = message;
  elements.toast.classList.add("show");
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => elements.toast.classList.remove("show"), 2600);
}

function timestamp(date = new Date()) {
  return date.toLocaleTimeString("zh-CN", {
    hour12: false,
    hour: "2-digit",
    minute: "2-digit",
    second: "2-digit",
    fractionalSecondDigits: 3,
  });
}

function appendLog(message, type = "system") {
  const line = `[${timestamp()}] ${message}`;
  logLines.push(line);
  if (logLines.length > MAX_LOG_LINES) logLines.shift();

  const row = document.createElement("div");
  row.className = `log-line ${type}`;
  row.textContent = line;
  elements.rawLog.appendChild(row);
  while (elements.rawLog.childElementCount > MAX_LOG_LINES) {
    elements.rawLog.firstElementChild.remove();
  }
  if (elements.autoScroll.checked) elements.rawLog.scrollTop = elements.rawLog.scrollHeight;
}

function setConnectionState(mode, name = "—") {
  elements.connectionDot.className = "status-dot";
  if (mode === "online") {
    elements.connectionDot.classList.add("online");
    elements.connectionStatus.textContent = "已连接，Notify 已开启";
    elements.connectButton.classList.add("hidden");
    elements.disconnectButton.classList.remove("hidden");
  } else if (mode === "demo") {
    elements.connectionDot.classList.add("demo");
    elements.connectionStatus.textContent = "演示模式";
    elements.connectButton.disabled = true;
    elements.demoButton.textContent = "停止演示";
  } else {
    elements.connectionDot.classList.add("offline");
    elements.connectionStatus.textContent = "未连接";
    elements.connectButton.classList.remove("hidden");
    elements.connectButton.disabled = false;
    elements.disconnectButton.classList.add("hidden");
    elements.demoButton.textContent = "演示模式";
  }
  elements.deviceName.textContent = name;
}

async function connectBluetooth() {
  if (!("bluetooth" in navigator)) {
    elements.browserNotice.classList.remove("hidden");
    showToast("当前浏览器不支持 Web Bluetooth");
    return;
  }

  stopDemo();
  elements.connectButton.disabled = true;
  elements.connectButton.textContent = "正在连接…";
  appendLog("开始搜索名称为 DualColor 的 BLE 设备");

  try {
    bluetoothDevice = await navigator.bluetooth.requestDevice({
      filters: [{ namePrefix: "DualColor" }],
      optionalServices: [SERVICE_UUID],
    });
    bluetoothDevice.addEventListener("gattserverdisconnected", onDisconnected);

    const server = await bluetoothDevice.gatt.connect();
    const service = await server.getPrimaryService(SERVICE_UUID);
    dataCharacteristic = await service.getCharacteristic(DATA_UUID);
    await dataCharacteristic.startNotifications();
    dataCharacteristic.addEventListener("characteristicvaluechanged", onNotification);

    setConnectionState("online", bluetoothDevice.name || "DualColor");
    appendLog(`已连接 ${bluetoothDevice.name || "DualColor"}，Notify 已开启`);
    showToast("设备连接成功");
  } catch (error) {
    appendLog(`连接失败：${error.message}`, "error");
    showToast(`连接失败：${error.message}`);
    setConnectionState("offline");
  } finally {
    elements.connectButton.disabled = false;
    elements.connectButton.textContent = "连接设备";
  }
}

function disconnectBluetooth() {
  if (bluetoothDevice?.gatt?.connected) bluetoothDevice.gatt.disconnect();
  else onDisconnected();
}

function onDisconnected() {
  if (dataCharacteristic) {
    dataCharacteristic.removeEventListener("characteristicvaluechanged", onNotification);
  }
  dataCharacteristic = null;
  appendLog("BLE 连接已断开", "error");
  setConnectionState("offline");
}

function bytesToHex(bytes) {
  return Array.from(bytes, (byte) => byte.toString(16).padStart(2, "0").toUpperCase()).join(" ");
}

function parsePacket(bytes) {
  if (bytes.byteLength !== PACKET_LENGTH) {
    throw new Error(`帧长度错误：收到 ${bytes.byteLength} 字节，期望 ${PACKET_LENGTH} 字节`);
  }
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  return {
    timestamp: new Date(),
    sequence: view.getUint16(0, true),
    flags: view.getUint8(2),
    status: view.getUint8(3),
    channels: [
      { clear: view.getUint16(4, true), red: view.getUint16(6, true), green: view.getUint16(8, true), blue: view.getUint16(10, true) },
      { clear: view.getUint16(12, true), red: view.getUint16(14, true), green: view.getUint16(16, true), blue: view.getUint16(18, true) },
    ],
    rawHex: bytesToHex(bytes),
  };
}

function onNotification(event) {
  const value = event.target.value;
  const bytes = new Uint8Array(value.buffer, value.byteOffset, value.byteLength);
  processBytes(bytes);
}

function processBytes(bytes) {
  try {
    const packet = parsePacket(bytes);
    frameCount += 1;
    packet.difference = calculateDifference(packet.channels[0], packet.channels[1]);
    samples.push(packet);
    if (samples.length > MAX_SAMPLES) samples.shift();

    appendLog(
      `RX ${bytes.length}B  ${packet.rawHex}  | seq=${packet.sequence} flags=0x${packet.flags.toString(16).padStart(2, "0").toUpperCase()} status=${packet.status}  CH1 C/R/G/B=${formatChannel(packet.channels[0])}  CH2 C/R/G/B=${formatChannel(packet.channels[1])}`,
      "rx",
    );
    updateDashboard(packet);
  } catch (error) {
    appendLog(`RX 解析失败：${error.message}，原始数据 ${bytesToHex(bytes)}`, "error");
    showToast(error.message);
  }
}

function formatChannel(channel) {
  return `${channel.clear}/${channel.red}/${channel.green}/${channel.blue}`;
}

function normalizeChannel(channel) {
  const sum = Math.max(channel.red + channel.green + channel.blue, 1);
  return {
    red: channel.red / sum,
    green: channel.green / sum,
    blue: channel.blue / sum,
    clear: channel.clear / 65535,
  };
}

function previewColor(channel) {
  const maximum = Math.max(channel.red, channel.green, channel.blue, 1);
  const gamma = (value) => Math.round(255 * Math.pow(value / maximum, 1 / 2.2));
  return `rgb(${gamma(channel.red)}, ${gamma(channel.green)}, ${gamma(channel.blue)})`;
}

function calculateDifference(first, second) {
  const a = normalizeChannel(first);
  const b = normalizeChannel(second);
  const distance = Math.sqrt(
    (a.red - b.red) ** 2 + (a.green - b.green) ** 2 + (a.blue - b.blue) ** 2,
  );
  return Math.min(100, distance / Math.sqrt(2) * 100);
}

function updateDashboard(packet) {
  elements.sequenceValue.textContent = packet.sequence;
  elements.frameCount.textContent = frameCount;
  const statusText = STATUS_TEXT[packet.status] ?? `未知状态 ${packet.status}`;
  elements.packetStatus.textContent = statusText;
  elements.packetStatus.className = packet.status === 0 ? "text-good" : packet.status === 6 ? "text-warn" : "text-error";

  updateChannel(1, packet.channels[0], Boolean(packet.flags & 0x01), Boolean(packet.flags & 0x04));
  updateChannel(2, packet.channels[1], Boolean(packet.flags & 0x02), Boolean(packet.flags & 0x08));
  updateDifference(packet);
  addHistoryRow(packet);
  drawChart();
  elements.exportButton.disabled = false;
  elements.chartEmpty.classList.add("hidden");
}

function updateChannel(number, channel, valid, saturated) {
  const ui = channelElements[number - 1];
  const normalized = normalizeChannel(channel);
  const color = previewColor(channel);
  ui.clear.textContent = channel.clear.toLocaleString();
  ui.red.textContent = channel.red.toLocaleString();
  ui.green.textContent = channel.green.toLocaleString();
  ui.blue.textContent = channel.blue.toLocaleString();
  ui.brightness.style.width = `${Math.min(100, channel.clear / 65535 * 100)}%`;
  ui.ratio.textContent = `R/C ${safeRatio(channel.red, channel.clear)} · G/C ${safeRatio(channel.green, channel.clear)} · B/C ${safeRatio(channel.blue, channel.clear)}`;
  ui.swatch.style.backgroundColor = color;
  ui.swatch.querySelector("span").textContent = color.replace("rgb", "RGB");

  ui.badge.className = "badge";
  if (!valid) {
    ui.badge.classList.add("error");
    ui.badge.textContent = "读取错误";
  } else if (saturated) {
    ui.badge.classList.add("warn");
    ui.badge.textContent = "已饱和";
  } else {
    ui.badge.classList.add("good");
    ui.badge.textContent = "有效";
  }

  return normalized;
}

function safeRatio(value, clear) {
  return clear > 0 ? (value / clear).toFixed(3) : "—";
}

function updateDifference(packet) {
  const difference = packet.difference;
  elements.differenceValue.textContent = `${difference.toFixed(1)}%`;
  elements.gaugeValue.style.strokeDashoffset = `${141.4 * (1 - Math.min(difference, 25) / 25)}`;
  elements.miniSwatch1.style.background = previewColor(packet.channels[0]);
  elements.miniSwatch2.style.background = previewColor(packet.channels[1]);

  let label = "一致良好";
  let className = "good";
  let color = "var(--success)";
  if (difference >= 15) {
    label = "差异明显";
    className = "error";
    color = "var(--danger)";
  } else if (difference >= 5) {
    label = "需要关注";
    className = "warn";
    color = "var(--warning)";
  }
  elements.differenceBadge.className = `badge ${className}`;
  elements.differenceBadge.textContent = label;
  elements.gaugeValue.style.stroke = color;
}

function addHistoryRow(packet) {
  if (elements.historyList.querySelector(".empty-message")) elements.historyList.textContent = "";
  const row = document.createElement("div");
  row.className = "history-row";
  const first = document.createElement("i");
  const second = document.createElement("i");
  const time = document.createElement("time");
  first.style.background = previewColor(packet.channels[0]);
  second.style.background = previewColor(packet.channels[1]);
  time.textContent = `#${packet.sequence}`;
  time.dateTime = packet.timestamp.toISOString();
  row.append(first, second, time);
  elements.historyList.prepend(row);
  while (elements.historyList.childElementCount > 30) elements.historyList.lastElementChild.remove();
}

function drawChart() {
  const canvas = elements.trendChart;
  const rect = canvas.getBoundingClientRect();
  if (rect.width === 0 || rect.height === 0) return;
  const dpr = window.devicePixelRatio || 1;
  canvas.width = Math.round(rect.width * dpr);
  canvas.height = Math.round(rect.height * dpr);
  const context = canvas.getContext("2d");
  context.scale(dpr, dpr);

  const width = rect.width;
  const height = rect.height;
  const padding = { left: 36, right: 14, top: 14, bottom: 24 };
  const plotWidth = width - padding.left - padding.right;
  const plotHeight = height - padding.top - padding.bottom;
  context.clearRect(0, 0, width, height);

  context.strokeStyle = "#e7ebf2";
  context.lineWidth = 1;
  context.fillStyle = "#8b95a5";
  context.font = "10px system-ui";
  context.textAlign = "right";
  for (let step = 0; step <= 4; step += 1) {
    const y = padding.top + plotHeight * step / 4;
    context.beginPath();
    context.moveTo(padding.left, y);
    context.lineTo(width - padding.right, y);
    context.stroke();
    context.fillText((1 - step / 4).toFixed(2), padding.left - 7, y + 3);
  }

  if (samples.length < 1) return;
  const series = [
    { key: "red", color: "#ef5261" },
    { key: "green", color: "#23b981" },
    { key: "blue", color: "#4d79f6" },
    { key: "clear", color: "#9199a7" },
  ];

  series.forEach(({ key, color }) => {
    context.beginPath();
    context.strokeStyle = color;
    context.lineWidth = 2;
    context.lineJoin = "round";
    context.lineCap = "round";
    samples.forEach((sample, index) => {
      const normalized = normalizeChannel(sample.channels[chartChannel - 1]);
      const x = padding.left + (samples.length === 1 ? plotWidth : index / (samples.length - 1) * plotWidth);
      const y = padding.top + (1 - normalized[key]) * plotHeight;
      if (index === 0) context.moveTo(x, y); else context.lineTo(x, y);
    });
    context.stroke();
  });
}

function exportCsv() {
  if (!samples.length) return;
  const header = ["timestamp", "sequence", "status", "flags", "ch1_clear", "ch1_red", "ch1_green", "ch1_blue", "ch2_clear", "ch2_red", "ch2_green", "ch2_blue", "difference_percent"];
  const rows = samples.map((packet) => [
    packet.timestamp.toISOString(), packet.sequence, packet.status, `0x${packet.flags.toString(16).padStart(2, "0")}`,
    packet.channels[0].clear, packet.channels[0].red, packet.channels[0].green, packet.channels[0].blue,
    packet.channels[1].clear, packet.channels[1].red, packet.channels[1].green, packet.channels[1].blue,
    packet.difference.toFixed(3),
  ]);
  const csv = [header, ...rows].map((row) => row.join(",")).join("\n");
  const url = URL.createObjectURL(new Blob(["\uFEFF", csv], { type: "text/csv;charset=utf-8" }));
  const link = document.createElement("a");
  link.href = url;
  link.download = `dualcolor-${new Date().toISOString().replace(/[:.]/g, "-")}.csv`;
  link.click();
  URL.revokeObjectURL(url);
  appendLog(`已导出 ${samples.length} 条 CSV 数据`);
}

async function copyLog() {
  try {
    await navigator.clipboard.writeText(logLines.join("\n"));
    showToast("日志已复制");
  } catch (error) {
    showToast(`复制失败：${error.message}`);
  }
}

function clearLog() {
  logLines = [];
  elements.rawLog.textContent = "";
  appendLog("日志已清空");
}

function startDemo() {
  if (demoTimer) {
    stopDemo();
    return;
  }
  if (bluetoothDevice?.gatt?.connected) disconnectBluetooth();
  setConnectionState("demo", "模拟数据");
  appendLog("演示模式已启动：每 800 ms 生成一帧模拟 RGBC 数据");
  generateDemoPacket();
  demoTimer = setInterval(generateDemoPacket, 800);
}

function stopDemo() {
  if (!demoTimer) return;
  clearInterval(demoTimer);
  demoTimer = null;
  appendLog("演示模式已停止");
  setConnectionState("offline");
}

function generateDemoPacket() {
  demoPhase += 0.24;
  demoSequence = (demoSequence + 1) & 0xffff;
  const color = (phase, scale = 28000) => Math.round(2500 + scale * (0.5 + 0.5 * Math.sin(phase)));
  const ch1 = {
    clear: Math.round(33000 + 7000 * Math.sin(demoPhase * 0.55)),
    red: color(demoPhase), green: color(demoPhase - 2.1), blue: color(demoPhase + 2.1),
  };
  const ch2 = {
    clear: Math.max(0, ch1.clear + Math.round(700 * Math.sin(demoPhase * 1.7))),
    red: Math.max(0, ch1.red + Math.round(850 * Math.sin(demoPhase + 0.4))),
    green: Math.max(0, ch1.green + Math.round(650 * Math.sin(demoPhase + 1.2))),
    blue: Math.max(0, ch1.blue + Math.round(750 * Math.sin(demoPhase - 0.7))),
  };
  const buffer = new ArrayBuffer(PACKET_LENGTH);
  const view = new DataView(buffer);
  view.setUint16(0, demoSequence, true);
  view.setUint8(2, 0x03);
  view.setUint8(3, 0);
  [ch1, ch2].forEach((channel, index) => {
    const offset = 4 + index * 8;
    view.setUint16(offset, channel.clear, true);
    view.setUint16(offset + 2, channel.red, true);
    view.setUint16(offset + 4, channel.green, true);
    view.setUint16(offset + 6, channel.blue, true);
  });
  processBytes(new Uint8Array(buffer));
}

elements.connectButton.addEventListener("click", connectBluetooth);
elements.disconnectButton.addEventListener("click", disconnectBluetooth);
elements.demoButton.addEventListener("click", startDemo);
elements.exportButton.addEventListener("click", exportCsv);
elements.copyLogButton.addEventListener("click", copyLog);
elements.clearLogButton.addEventListener("click", clearLog);
document.querySelectorAll("[data-chart-channel]").forEach((button) => {
  button.addEventListener("click", () => {
    chartChannel = Number(button.dataset.chartChannel);
    document.querySelectorAll("[data-chart-channel]").forEach((item) => item.classList.toggle("active", item === button));
    drawChart();
  });
});
window.addEventListener("resize", drawChart);

if (!("bluetooth" in navigator)) elements.browserNotice.classList.remove("hidden");
setConnectionState("offline");
appendLog("上位机已就绪。连接 DualColor 或启动演示模式。RGBC 字段为 16 位小端序原始数据。", "system");
drawChart();

if (new URLSearchParams(window.location.search).get("demo") === "1") {
  startDemo();
}
