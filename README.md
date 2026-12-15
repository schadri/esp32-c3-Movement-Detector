# ESP32-c3-Movement-Detector

Detector de presencia y movimiento por perturbación de señal Wi-Fi (**Channel State Information - CSI**) ejecutándose directamente en un **ESP32-C3**, con panel web en tiempo real y alertas por Telegram.

![CYBER_CSI RADAR // v2.0](assets/dashboard-cyberpunk.jpg)

## Características
- **Captura Wi-Fi CSI nativa (`esp_wifi_set_csi`)**: procesa hasta 64 subportadoras I/Q (LLTF/HT-LTF) con normalización por norma L2 para compensar variaciones del AGC.
- **Sonda ICMP automática**: envía pings ligeros al gateway cada 40 ms para sostener un flujo constante (~25+ paquetes CSI/s) sin necesidad de un segundo nodo.
- **Dashboard Web embebido (puerto 80)**:
  - Estado en vivo (`CALIBRANDO_RF...`, `ZONA DESPEJADA`, `INTRUSIÓN // MOVIMIENTO`).
  - Gráfica temporal de perturbación CSI con umbral configurable en tiempo real.
  - Espectro en vivo de amplitud por subportadora, `RSSI` y tasa de paquetes CSI/s.
  - Botón de recalibrado de línea base y control de alertas Telegram.
- **Notificaciones por Telegram**: avisa al iniciar y al detectar movimiento (con cooldown de 30 segundos).

## Requisitos
- Placa **ESP32-C3** (probado en `ESP32-C3 QFN32`, 4 MB Flash, USB-Serial/JTAG).
- **Arduino IDE** o `arduino-cli` con el paquete oficial **esp32 by Espressif Systems** (`3.x`).

## Configuración y Carga
1. Copia [`secrets.example.h`](secrets.example.h) como `secrets.h` dentro de esta misma carpeta y completa tu Wi-Fi (2.4 GHz), el token del bot de Telegram y tu `chat_id`.
   *(El archivo `secrets.h` está ignorado en `.gitignore` para no exponer credenciales).*
2. Abre `esp32c3_csi_radar.ino` en Arduino IDE:
   - **Placa:** `ESP32C3 Dev Module`
   - **USB CDC On Boot:** `Enabled` (`CDCOnBoot=cdc`) para ver logs por el puerto serie USB nativo.
3. Sube el sketch y abre el Monitor Serie a `115200` baudios para ver la dirección IP asignada (`http://<IP>`).

### Nota sobre placas ESP32-C3 compactas
El código configura `WiFi.setTxPower(WIFI_POWER_8_5dBm)` para evitar saturación de RF en placas compactas con antena integrada pequeña. Si tu placa tiene antena externa o mayor distancia al router, puedes ajustar este valor en `setup()`.

## Estructura del proyecto
- `esp32c3_csi_radar.ino` — Lógica Wi-Fi, captura/procesamiento CSI, endpoints HTTP y alertas Telegram.
- `web_ui.h` — Interfaz web Cyberpunk HUD (`INDEX_HTML` en `PROGMEM`).
- `secrets.example.h` — Plantilla de credenciales (copiar a `secrets.h`).

## Endpoints HTTP
- `GET /` — Panel web en tiempo real.
- `GET /api/csi` — Estado actual en JSON (`score`, `threshold`, `motion`, `calibrating`, `rssi`, `pps`, `tg_enabled`, `tg_status`, `amps`).
- `POST /api/calibrate` — Reinicia la calibración del baseline.
- `POST /api/threshold?val=18` — Ajusta el umbral de detección (`3.0` a `100.0`).
- `POST /api/telegram/toggle` — Activa/desactiva alertas por Telegram.
- `POST /api/telegram/test` — Envía un mensaje de prueba por Telegram.
