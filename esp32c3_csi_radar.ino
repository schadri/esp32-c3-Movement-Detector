#include <WiFi.h>
#include <WebServer.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <esp_wifi.h>
#include <lwip/inet.h>
#include "ping/ping_sock.h"
#include "secrets.h"

constexpr uint8_t MAX_SUBCARRIERS = 64;
constexpr uint8_t CSI_BYTES_MAX = MAX_SUBCARRIERS * 2;
constexpr uint16_t CALIBRATION_SAMPLES = 40;
constexpr uint32_t TELEGRAM_COOLDOWN_MS = 30000;

WebServer server(80);
esp_ping_handle_t pingHandle = nullptr;

portMUX_TYPE csiMux = portMUX_INITIALIZER_UNLOCKED;

struct RawCsiFrame {
  int8_t buf[CSI_BYTES_MAX];
  uint16_t len;
  int8_t rssi;
  bool firstWordInvalid;
  bool ready;
};

RawCsiFrame pendingFrame = {{0}, 0, -100, false, false};
volatile uint32_t csiPacketCounter = 0;

uint8_t routerBssid[6] = {0};
bool hasBssid = false;

float fastAmp[MAX_SUBCARRIERS] = {0};
float slowAmp[MAX_SUBCARRIERS] = {0};
float latestAmp[MAX_SUBCARRIERS] = {0};
uint8_t activeSubcarriers = 52;

bool calibrating = true;
uint16_t calibCount = 0;

float motionScore = 0.0f;
float motionThreshold = 18.0f;
bool motionDetected = false;
bool prevMotionDetected = false;
unsigned long lastMotionMs = 0;
int8_t lastRssi = -100;

bool telegramEnabled = true;
unsigned long lastTelegramSentMs = 0;
bool sendTestTelegramFlag = false;
String lastTelegramStatus = "Listo";

uint32_t csiPps = 0;
uint32_t lastPpsCalcMs = 0;
uint32_t lastCounterSnapshot = 0;

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>NETRUNNER // ESP32-C3 CSI RADAR</title>
<style>
  :root {
    --bg: #05050a;
    --panel: rgba(11, 14, 26, 0.92);
    --cyan: #00f0ff;
    --pink: #ff0055;
    --yellow: #fcee0a;
    --green: #05ffa1;
    --text: #e2f8ff;
    --muted: #6c849e;
  }
  * { box-sizing: border-box; margin: 0; padding: 0; font-family: 'Consolas', 'Courier New', monospace; }
  body {
    background-color: var(--bg);
    background-image:
      linear-gradient(rgba(0, 240, 255, 0.045) 1px, transparent 1px),
      linear-gradient(90deg, rgba(0, 240, 255, 0.045) 1px, transparent 1px),
      radial-gradient(circle at 15% 10%, rgba(255, 0, 85, 0.14), transparent 45%),
      radial-gradient(circle at 85% 90%, rgba(0, 240, 255, 0.12), transparent 45%);
    background-size: 28px 28px, 28px 28px, 100% 100%, 100% 100%;
    color: var(--text);
    padding: 18px;
    min-height: 100vh;
    display: flex;
    justify-content: center;
  }
  body::after {
    content: "";
    position: fixed;
    inset: 0;
    pointer-events: none;
    background: repeating-linear-gradient(0deg, rgba(0,0,0,0) 0px, rgba(0,0,0,0) 2px, rgba(0,240,255,0.025) 3px);
    z-index: 99;
  }
  .wrap { width: 100%; max-width: 900px; display: flex; flex-direction: column; gap: 14px; position: relative; z-index: 1; }
  .hud-box {
    background: var(--panel);
    border: 1px solid rgba(0, 240, 255, 0.35);
    box-shadow: 0 0 18px rgba(0, 240, 255, 0.08), inset 0 0 16px rgba(0, 240, 255, 0.04);
    clip-path: polygon(0 0, calc(100% - 14px) 0, 100% 14px, 100% 100%, 14px 100%, 0 calc(100% - 14px));
    padding: 14px 18px;
    position: relative;
  }
  .top { display: flex; flex-wrap: wrap; justify-content: space-between; align-items: center; gap: 12px; border-left: 4px solid var(--yellow); }
  .sys-tag { font-size: 0.7rem; color: var(--yellow); letter-spacing: 2px; margin-bottom: 4px; text-transform: uppercase; }
  .title h1 {
    font-size: 1.35rem;
    letter-spacing: 1.5px;
    text-transform: uppercase;
    color: var(--cyan);
    text-shadow: 0 0 10px rgba(0, 240, 255, 0.6);
  }
  .title p { font-size: 0.78rem; color: var(--muted); margin-top: 3px; }
  .pill {
    padding: 9px 18px;
    font-weight: 800;
    font-size: 0.85rem;
    letter-spacing: 1.4px;
    text-transform: uppercase;
    clip-path: polygon(10px 0, 100% 0, calc(100% - 10px) 100%, 0 100%);
  }
  .pill.quiet { background: rgba(5, 255, 161, 0.14); color: var(--green); border: 1px solid var(--green); box-shadow: 0 0 14px rgba(5, 255, 161, 0.3); }
  .pill.motion { background: rgba(255, 0, 85, 0.24); color: #ff4d88; border: 1px solid var(--pink); box-shadow: 0 0 22px rgba(255, 0, 85, 0.55); animation: pulseAlert 0.75s infinite alternate; }
  .pill.calib { background: rgba(252, 238, 10, 0.16); color: var(--yellow); border: 1px solid var(--yellow); box-shadow: 0 0 14px rgba(252, 238, 10, 0.3); }
  @keyframes pulseAlert { from { opacity: 1; } to { opacity: 0.62; } }
  .stats { display: grid; grid-template-columns: repeat(auto-fit, minmax(160px, 1fr)); gap: 10px; }
  .stat { border-top: 2px solid var(--cyan); }
  .stat.pink { border-top-color: var(--pink); }
  .stat .lbl { font-size: 0.68rem; color: var(--muted); text-transform: uppercase; letter-spacing: 1.2px; }
  .stat .val { font-size: 1.45rem; font-weight: 800; margin-top: 5px; color: var(--cyan); text-shadow: 0 0 8px rgba(0, 240, 255, 0.45); }
  .stat.pink .val { color: #ff4d88; text-shadow: 0 0 8px rgba(255, 0, 85, 0.45); }
  .panel h2 { font-size: 0.8rem; color: var(--yellow); margin-bottom: 10px; letter-spacing: 1.4px; text-transform: uppercase; }
  canvas { width: 100%; height: 175px; display: block; background: #030408; border: 1px solid rgba(0, 240, 255, 0.2); }
  .controls { display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 12px; }
  .slider-box { display: flex; align-items: center; gap: 10px; flex: 1; min-width: 240px; font-size: 0.82rem; color: var(--cyan); text-transform: uppercase; letter-spacing: 0.8px; }
  input[type=range] { flex: 1; accent-color: var(--pink); cursor: pointer; }
  button {
    background: var(--yellow);
    color: #05050a;
    border: none;
    padding: 10px 18px;
    font-weight: 800;
    font-size: 0.8rem;
    letter-spacing: 1px;
    text-transform: uppercase;
    cursor: pointer;
    clip-path: polygon(8px 0, 100% 0, calc(100% - 8px) 100%, 0 100%);
    transition: filter 0.15s, transform 0.1s;
  }
  button:hover { filter: brightness(1.15); }
  button:active { transform: scale(0.97); }
  button.secondary { background: rgba(0, 240, 255, 0.12); color: var(--cyan); border: 1px solid var(--cyan); }
  button.active-tg { background: rgba(5, 255, 161, 0.16); color: var(--green); border: 1px solid var(--green); }
  button.off-tg { background: rgba(255, 0, 85, 0.16); color: #ff4d88; border: 1px solid var(--pink); }
  .tg-status { font-size: 0.78rem; color: var(--cyan); letter-spacing: 0.6px; }
  .foot { text-align: center; font-size: 0.7rem; color: var(--muted); letter-spacing: 1.5px; text-transform: uppercase; }
</style>
</head>
<body>
<div class="wrap">
  <div class="hud-box top">
    <div class="title">
      <div class="sys-tag">SYS://RF-SENSING // NODE: ESP32-C3</div>
      <h1>CYBER_CSI RADAR // v2.0</h1>
      <p>INTERCEPTACIÓN DE SUBPORTADORAS WI-FI + ENLACE TELEGRAM</p>
    </div>
    <div id="badge" class="pill calib">CALIBRANDO...</div>
  </div>

  <div class="stats">
    <div class="hud-box stat pink"><div class="lbl">// PERTURBACIÓN CSI</div><div id="score" class="val">0.0</div></div>
    <div class="hud-box stat"><div class="lbl">// UMBRAL LÁSER</div><div id="thresh" class="val">18.0</div></div>
    <div class="hud-box stat"><div class="lbl">// POTENCIA RSSI</div><div id="rssi" class="val">-- dBm</div></div>
    <div class="hud-box stat"><div class="lbl">// FLUJO PAQUETES</div><div id="pps" class="val">0 pkt/s</div></div>
  </div>

  <div class="hud-box panel">
    <h2>[ OSCILOSCOPIO TEMPORAL // VENTANA 100 FRAMES ]</h2>
    <canvas id="waveCanvas" width="800" height="175"></canvas>
  </div>

  <div class="hud-box panel">
    <h2>[ ESPECTRO DE SUBPORTADORAS LLTF/HT-LTF // 64 CH ]</h2>
    <canvas id="specCanvas" width="800" height="175"></canvas>
  </div>

  <div class="hud-box controls">
    <div class="slider-box">
      <label for="umbral">UMBRAL_DET:</label>
      <input id="umbral" type="range" min="5" max="60" step="1" value="18">
      <span id="umbralVal" style="color:var(--yellow);font-weight:800;">18</span>
    </div>
    <button onclick="recalibrate()">RECALIBRAR_BASELINE</button>
  </div>

  <div class="hud-box controls">
    <div style="display:flex;align-items:center;gap:10px;flex-wrap:wrap;">
      <button id="tgToggle" class="active-tg" onclick="toggleTelegram()">TG_ALERTAS: ON</button>
      <button class="secondary" onclick="testTelegram()">PING_TELEGRAM</button>
    </div>
    <div id="tgStatus" class="tg-status">UPLINK_TG: LISTO</div>
  </div>

  <div class="foot">ESP32-C3 NETRUNNER HUD // COOLDOWN ALERTA: 30S // HTTP /API/CSI</div>
</div>

<script>
const history = new Array(100).fill(0);
const waveCtx = document.getElementById('waveCanvas').getContext('2d');
const specCtx = document.getElementById('specCanvas').getContext('2d');
const slider = document.getElementById('umbral');

slider.addEventListener('change', () => {
  document.getElementById('umbralVal').textContent = slider.value;
  fetch('/api/threshold?val=' + slider.value, { method: 'POST' });
});
slider.addEventListener('input', () => {
  document.getElementById('umbralVal').textContent = slider.value;
});

function recalibrate() {
  fetch('/api/calibrate', { method: 'POST' });
}

function toggleTelegram() {
  fetch('/api/telegram/toggle', { method: 'POST' });
}

function testTelegram() {
  document.getElementById('tgStatus').textContent = 'UPLINK_TG: TRANSMITIENDO...';
  fetch('/api/telegram/test', { method: 'POST' });
}

function drawGrid(ctx, w, h) {
  ctx.strokeStyle = 'rgba(0, 240, 255, 0.08)';
  ctx.lineWidth = 1;
  for (let x = 0; x < w; x += 40) {
    ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, h); ctx.stroke();
  }
  for (let y = 0; y < h; y += 35) {
    ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(w, y); ctx.stroke();
  }
}

function drawWave(threshold, isMotion) {
  const w = waveCtx.canvas.width, h = waveCtx.canvas.height;
  waveCtx.clearRect(0, 0, w, h);
  drawGrid(waveCtx, w, h);
  const maxVal = Math.max(40, threshold * 1.6, ...history);

  const ty = h - (threshold / maxVal) * (h - 16) - 8;
  waveCtx.strokeStyle = '#ff0055';
  waveCtx.lineWidth = 1.5;
  waveCtx.setLineDash([8, 5]);
  waveCtx.beginPath();
  waveCtx.moveTo(0, ty);
  waveCtx.lineTo(w, ty);
  waveCtx.stroke();
  waveCtx.setLineDash([]);

  const grad = waveCtx.createLinearGradient(0, 0, 0, h);
  grad.addColorStop(0, isMotion ? 'rgba(255, 0, 85, 0.42)' : 'rgba(0, 240, 255, 0.35)');
  grad.addColorStop(1, 'rgba(0, 0, 0, 0)');

  waveCtx.beginPath();
  history.forEach((v, i) => {
    const x = (i / (history.length - 1)) * w;
    const y = h - (v / maxVal) * (h - 16) - 8;
    if (i === 0) waveCtx.moveTo(x, y);
    else waveCtx.lineTo(x, y);
  });
  waveCtx.strokeStyle = isMotion ? '#ff0055' : '#00f0ff';
  waveCtx.lineWidth = 2.5;
  waveCtx.shadowColor = isMotion ? '#ff0055' : '#00f0ff';
  waveCtx.shadowBlur = 10;
  waveCtx.stroke();
  waveCtx.shadowBlur = 0;

  waveCtx.lineTo(w, h);
  waveCtx.lineTo(0, h);
  waveCtx.closePath();
  waveCtx.fillStyle = grad;
  waveCtx.fill();
}

function drawSpectrum(amps) {
  const w = specCtx.canvas.width, h = specCtx.canvas.height;
  specCtx.clearRect(0, 0, w, h);
  drawGrid(specCtx, w, h);
  if (!amps || amps.length === 0) return;
  const bw = w / amps.length;
  const grad = specCtx.createLinearGradient(0, h, 0, 0);
  grad.addColorStop(0, '#00f0ff');
  grad.addColorStop(0.65, '#9d4edd');
  grad.addColorStop(1, '#ff0055');

  amps.forEach((v, i) => {
    const barH = Math.min(1, v / 100) * (h - 18);
    const x = i * bw + 1;
    const y = h - barH - 6;
    const width = Math.max(2, bw - 2);
    specCtx.fillStyle = grad;
    specCtx.fillRect(x, y, width, barH);
    specCtx.fillStyle = '#fcee0a';
    specCtx.fillRect(x, y - 2, width, 2);
  });
}

async function poll() {
  try {
    const r = await fetch('/api/csi');
    const d = await r.json();
    document.getElementById('score').textContent = d.score.toFixed(1);
    document.getElementById('thresh').textContent = d.threshold.toFixed(1);
    document.getElementById('rssi').textContent = d.rssi + ' dBm';
    document.getElementById('pps').textContent = d.pps + ' pkt/s';
    document.getElementById('tgStatus').textContent = 'UPLINK_TG: ' + d.tg_status.toUpperCase();

    const tgBtn = document.getElementById('tgToggle');
    if (d.tg_enabled) {
      tgBtn.className = 'active-tg';
      tgBtn.textContent = 'TG_ALERTAS: ON';
    } else {
      tgBtn.className = 'off-tg';
      tgBtn.textContent = 'TG_ALERTAS: OFF';
    }

    const badge = document.getElementById('badge');
    if (d.calibrating) {
      badge.className = 'pill calib';
      badge.textContent = 'CALIBRANDO_RF...';
    } else if (d.motion) {
      badge.className = 'pill motion';
      badge.textContent = 'INTRUSIÓN // MOVIMIENTO';
    } else {
      badge.className = 'pill quiet';
      badge.textContent = 'ZONA DESPEJADA';
    }

    history.push(d.score);
    history.shift();
    drawWave(d.threshold, d.motion);
    drawSpectrum(d.amps);
  } catch (e) {}
}

setInterval(poll, 150);
poll();
</script>
</body>
</html>
)rawliteral";

bool sendTelegramMessage(const String &text) {
  if (WiFi.status() != WL_CONNECTED) {
    lastTelegramStatus = "Sin Wi-Fi";
    return false;
  }

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient https;
  const String url = String("https://api.telegram.org/bot") + TELEGRAM_BOT_TOKEN + "/sendMessage";
  if (!https.begin(client, url)) {
    lastTelegramStatus = "Error iniciando HTTPS";
    Serial.println(lastTelegramStatus);
    return false;
  }

  https.setTimeout(10000);
  https.addHeader("Content-Type", "application/json");
  String safeText = text;
  safeText.replace("\\", "\\\\");
  safeText.replace("\"", "\\\"");

  const String body = String("{\"chat_id\":\"") + TELEGRAM_CHAT_ID +
                      "\",\"text\":\"" + safeText + "\"}";

  const int status = https.POST(body);
  const String resp = https.getString();
  https.end();

  Serial.printf("Telegram HTTP %d\n", status);
  if (status >= 200 && status < 300 && resp.indexOf("\"ok\":true") >= 0) {
    lastTelegramStatus = "Enviado OK (HTTP " + String(status) + ")";
    return true;
  }

  lastTelegramStatus = "Fallo HTTP " + String(status);
  Serial.println(resp);
  return false;
}

void IRAM_ATTR onCsiReceived(void *ctx, wifi_csi_info_t *data) {
  if (!data || !data->buf || data->len < 16) return;
  if (hasBssid && memcmp(data->mac, routerBssid, 6) != 0) return;

  uint16_t copyLen = data->len > CSI_BYTES_MAX ? CSI_BYTES_MAX : data->len;
  portENTER_CRITICAL(&csiMux);
  memcpy(pendingFrame.buf, data->buf, copyLen);
  pendingFrame.len = copyLen;
  pendingFrame.rssi = data->rx_ctrl.rssi;
  pendingFrame.firstWordInvalid = data->first_word_invalid;
  pendingFrame.ready = true;
  csiPacketCounter = csiPacketCounter + 1;
  portEXIT_CRITICAL(&csiMux);
}

void processPendingCsi() {
  RawCsiFrame local;
  portENTER_CRITICAL(&csiMux);
  if (!pendingFrame.ready) {
    portEXIT_CRITICAL(&csiMux);
    return;
  }
  memcpy(&local, &pendingFrame, sizeof(RawCsiFrame));
  pendingFrame.ready = false;
  portEXIT_CRITICAL(&csiMux);

  lastRssi = local.rssi;

  uint8_t startIdx = local.firstWordInvalid ? 2 : 0;
  uint8_t totalSubs = local.len / 2;
  if (totalSubs > MAX_SUBCARRIERS) totalSubs = MAX_SUBCARRIERS;
  if (totalSubs <= startIdx + 4) return;

  float rawAmp[MAX_SUBCARRIERS] = {0};
  float normSumSq = 0.0f;
  uint8_t count = 0;

  for (uint8_t k = startIdx; k < totalSubs; k++) {
    int8_t im = local.buf[2 * k];
    int8_t re = local.buf[2 * k + 1];
    float mag = sqrtf((float)(im * im + re * re));
    rawAmp[count] = mag;
    normSumSq += mag * mag;
    count++;
  }

  float norm = sqrtf(normSumSq);
  if (norm < 1e-3f) return;

  activeSubcarriers = count;

  if (calibrating) {
    for (uint8_t i = 0; i < count; i++) {
      float v = rawAmp[i] / norm;
      latestAmp[i] = v * 250.0f;
      if (calibCount == 0) {
        fastAmp[i] = v;
        slowAmp[i] = v;
      } else {
        slowAmp[i] = slowAmp[i] * 0.9f + v * 0.1f;
        fastAmp[i] = slowAmp[i];
      }
    }
    calibCount++;
    if (calibCount >= CALIBRATION_SAMPLES) {
      calibrating = false;
      motionScore = 0.0f;
      motionDetected = false;
      prevMotionDetected = false;
    }
    return;
  }

  float diffSum = 0.0f;
  for (uint8_t i = 0; i < count; i++) {
    float v = rawAmp[i] / norm;
    latestAmp[i] = v * 250.0f;
    fastAmp[i] = fastAmp[i] * 0.72f + v * 0.28f;
    float diff = fabsf(fastAmp[i] - slowAmp[i]);
    diffSum += diff;

    float slowAlpha = motionDetected ? 0.004f : 0.025f;
    slowAmp[i] = slowAmp[i] * (1.0f - slowAlpha) + v * slowAlpha;
  }

  float instScore = (diffSum / count) * 1800.0f;
  motionScore = motionScore * 0.65f + instScore * 0.35f;

  unsigned long now = millis();
  if (motionScore >= motionThreshold) {
    motionDetected = true;
    lastMotionMs = now;
  } else if (motionDetected && (now - lastMotionMs > 1500)) {
    motionDetected = false;
  }
}

void startGatewayPing() {
  IPAddress gw = WiFi.gatewayIP();
  ip_addr_t target;
  ipaddr_aton(gw.toString().c_str(), &target);

  esp_ping_config_t pingCfg = ESP_PING_DEFAULT_CONFIG();
  pingCfg.target_addr = target;
  pingCfg.count = ESP_PING_COUNT_INFINITE;
  pingCfg.interval_ms = 40;
  pingCfg.timeout_ms = 200;
  pingCfg.data_size = 8;

  esp_ping_callbacks_t cbs = {};
  if (esp_ping_new_session(&pingCfg, &cbs, &pingHandle) == ESP_OK) {
    esp_ping_start(pingHandle);
    Serial.print("Sonda ICMP iniciada hacia gateway ");
    Serial.println(gw);
  }
}

void setupCsi() {
  uint8_t *bssid = WiFi.BSSID();
  if (bssid) {
    memcpy(routerBssid, bssid, 6);
    hasBssid = true;
  }

  wifi_csi_config_t cfg = {};
  cfg.lltf_en = true;
  cfg.htltf_en = true;
  cfg.stbc_htltf2_en = true;
  cfg.ltf_merge_en = true;
  cfg.channel_filter_en = true;
  cfg.manu_scale = false;
  cfg.shift = 0;
  cfg.dump_ack_en = false;

  ESP_ERROR_CHECK(esp_wifi_set_csi_config(&cfg));
  ESP_ERROR_CHECK(esp_wifi_set_csi_rx_cb(onCsiReceived, nullptr));
  ESP_ERROR_CHECK(esp_wifi_set_csi(true));
  Serial.println("Captura Wi-Fi CSI activada.");
}

void handleRoot() {
  server.send_P(200, "text/html; charset=UTF-8", INDEX_HTML);
}

void handleApiCsi() {
  String safeStatus = lastTelegramStatus;
  safeStatus.replace("\"", "'");

  String json = "{";
  json += "\"score\":" + String(motionScore, 2);
  json += ",\"threshold\":" + String(motionThreshold, 1);
  json += ",\"motion\":" + String(motionDetected ? "true" : "false");
  json += ",\"calibrating\":" + String(calibrating ? "true" : "false");
  json += ",\"rssi\":" + String(lastRssi);
  json += ",\"pps\":" + String(csiPps);
  json += ",\"tg_enabled\":" + String(telegramEnabled ? "true" : "false");
  json += ",\"tg_status\":\"" + safeStatus + "\"";
  json += ",\"amps\":[";
  for (uint8_t i = 0; i < activeSubcarriers; i++) {
    if (i > 0) json += ",";
    float val = latestAmp[i];
    if (val > 100.0f) val = 100.0f;
    json += String(val, 1);
  }
  json += "]}";
  server.send(200, "application/json", json);
}

void handleCalibrate() {
  calibrating = true;
  calibCount = 0;
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleThreshold() {
  if (server.hasArg("val")) {
    float v = server.arg("val").toFloat();
    if (v >= 3.0f && v <= 100.0f) {
      motionThreshold = v;
    }
  }
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleTelegramToggle() {
  telegramEnabled = !telegramEnabled;
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleTelegramTest() {
  sendTestTelegramFlag = true;
  server.send(200, "application/json", "{\"ok\":true}");
}

void setup() {
  Serial.begin(115200);
  delay(800);

  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.print("Conectando a Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(400);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("Conectado! Dashboard: http://");
  Serial.println(WiFi.localIP());

  setupCsi();
  startGatewayPing();

  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/csi", HTTP_GET, handleApiCsi);
  server.on("/api/calibrate", HTTP_POST, handleCalibrate);
  server.on("/api/threshold", HTTP_POST, handleThreshold);
  server.on("/api/telegram/toggle", HTTP_POST, handleTelegramToggle);
  server.on("/api/telegram/test", HTTP_POST, handleTelegramTest);
  server.begin();

  sendTelegramMessage("ESP32-C3 CSI Radar conectado en http://" + WiFi.localIP().toString());
}

void loop() {
  server.handleClient();
  processPendingCsi();

  unsigned long now = millis();
  if (now - lastPpsCalcMs >= 1000) {
    uint32_t snap = csiPacketCounter;
    csiPps = snap - lastCounterSnapshot;
    lastCounterSnapshot = snap;
    lastPpsCalcMs = now;
  }

  if (sendTestTelegramFlag) {
    sendTestTelegramFlag = false;
    sendTelegramMessage("Prueba ESP32-C3 CSI Radar OK | Score: " + String(motionScore, 1) + " | RSSI: " + String(lastRssi) + " dBm");
  }

  if (telegramEnabled && !calibrating && motionDetected && !prevMotionDetected) {
    if (lastTelegramSentMs == 0 || (now - lastTelegramSentMs >= TELEGRAM_COOLDOWN_MS)) {
      lastTelegramSentMs = now;
      String msg = "Movimiento detectado (Wi-Fi CSI)!\nPerturbacion: " +
                   String(motionScore, 1) + " (umbral " + String(motionThreshold, 1) +
                   ")\nRSSI: " + String(lastRssi) + " dBm\nPanel: http://" + WiFi.localIP().toString();
      sendTelegramMessage(msg);
    }
  }
  prevMotionDetected = motionDetected;
}
