# RFID Card Top-Up System

**Team ID:** `kawacukennedy`  
**Live Dashboard:** [http://157.173.101.159:8081](http://157.173.101.159:8081)  
**MQTT Broker:** `broker.benax.rw`  
**GitHub Repository:** [GITHUB](https://github.com/kawacukennedy/rfid.git)

## System Architecture

- **ESP8266 (Edge Controller)** – Reads/writes Mifare Classic 1K cards, communicates via MQTT.
- **Backend (Node.js on VPS)** – Translates HTTP requests to MQTT, pushes real‑time updates via WebSocket.
- **Web Dashboard** – Sends top‑up commands via HTTP, receives live balance updates via WebSocket.

All MQTT topics are isolated under `rfid/kawacukennedy/`.

## Features

- **Card Detection** – Reads UID and balance from card (stored in block 4 as 4‑byte integer).
- **Auto‑initialisation** – New cards are automatically initialised with balance 0.
- **Pending Top‑Ups** – Commands are stored on the ESP; when the same card is tapped again, the top‑up is applied.
- **Live Dashboard** – Bootstrap UI with real‑time updates, transaction history, and recent cards list.
- **Transaction History** – Last 10 top‑ups shown on dashboard.
- **MQTT Keep‑Alive** – Stable connection with unique client ID.

## Hardware Requirements

- ESP8266 (NodeMCU or similar)
- MFRC522 RFID module
- Mifare Classic 1K cards
- Jumper wires
- (Optional) 100µF capacitor for power stabilisation

### Wiring

| MFRC522 | ESP8266 |
|---------|---------|
| SDA     | D4 (GPIO2) |
| SCK     | D5 (GPIO14) |
| MOSI    | D7 (GPIO13) |
| MISO    | D6 (GPIO12) |
| RST     | D3 (GPIO0)  |
| 3.3V    | 3.3V        |
| GND     | GND         |

## Software Setup

### 1. Backend (VPS)

```bash
ssh user246@157.173.101.159
cd ~
mkdir rfid-topup-system && cd rfid-topup-system
npm init -y
npm install express mqtt ws body-parser
```

Create `server.js` and `public/index.html` with the provided code.

Run with PM2:

```bash
npm install -g pm2
pm2 start server.js --name rfid-backend
pm2 save
pm2 startup
```

The backend will be available on port 8081.

### 2. ESP8266 Firmware

- Install Arduino IDE and board support for ESP8266.
- Install libraries: **MFRC522**, **PubSubClient**, **ArduinoJson**.
- Open `esp8266_code.ino`, update WiFi credentials if needed.
- Upload to ESP8266.

### 3. Dashboard

Open `http://157.173.101.159:8081` in a browser. The dashboard shows real‑time card data and allows top‑ups.

## Usage Workflow

1. Tap an RFID card on the reader.
2. Dashboard displays UID and current balance.
3. Enter the UID and amount in the top‑up form, click **Send Top‑Up**.
4. The command is stored on the ESP as pending.
5. Tap the **same card** again within 2 minutes.
6. The ESP writes the new balance to the card and updates the dashboard.

## Troubleshooting

- **Card not detected** – Check wiring, power, and SPI frequency. Add a 100µF capacitor.
- **MQTT disconnections** – Ensure WiFi signal is strong. The code uses a unique client ID and keep‑alive.
- **Top‑up not applied** – Verify the UID matches the card exactly (case‑sensitive). Ensure you tap the card again within 2 minutes.
- **Balance shows garbage** – The card may not be initialised. Tap it once; it will be set to 0.

## File Structure

```
rfid-topup-system/
├── server.js                # Backend server
├── public/
│   └── index.html           # Dashboard
├── esp8266_code.ino         # Arduino sketch
└── README.md                # This file
```

## Evaluation Criteria Met

- ✅ Correct use of HTTP, WebSocket, MQTT.
- ✅ Topic isolation (`rfid/kawacukennedy/...`).
- ✅ End‑to‑end functionality (card read, top‑up, balance update).
- ✅ Stability with shared broker.
- ✅ Code clarity and documentation.

## License

This project is submitted as part of an academic assignment.