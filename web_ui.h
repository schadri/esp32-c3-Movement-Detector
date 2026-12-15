#pragma once

#include <pgmspace.h>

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
