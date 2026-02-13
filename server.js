const express = require('express');
const http = require('http');
const WebSocket = require('ws');
const mqtt = require('mqtt');
const bodyParser = require('body-parser');

const app = express();
const server = http.createServer(app);
const wss = new WebSocket.Server({ server });

app.use(bodyParser.json());
app.use(express.static('public'));

// ---------- MQTT ----------
const MQTT_BROKER = 'mqtt://broker.benax.rw';
const TEAM_ID = 'kawacukennedy';

const mqttClient = mqtt.connect(MQTT_BROKER);

mqttClient.on('connect', () => {
    console.log('Connected to MQTT');
    mqttClient.subscribe(`rfid/${TEAM_ID}/card/status`);
    mqttClient.subscribe(`rfid/${TEAM_ID}/card/balance`);
});

// ---------- WebSocket clients ----------
const wsClients = new Set();

wss.on('connection', (ws) => {
    wsClients.add(ws);
    ws.on('close', () => wsClients.delete(ws));
});

// ---------- In‑memory transaction history ----------
let transactionHistory = [];

function addTransaction(uid, amount, newBalance) {
    transactionHistory.unshift({
        uid,
        amount,
        newBalance,
        timestamp: new Date().toISOString()
    });
    if (transactionHistory.length > 10) transactionHistory.pop();
    broadcastHistory();
}

function broadcastHistory() {
    const payload = JSON.stringify({
        type: 'history',
        data: transactionHistory
    });
    wsClients.forEach(ws => {
        if (ws.readyState === WebSocket.OPEN) ws.send(payload);
    });
}

// ---------- MQTT message handling ----------
mqttClient.on('message', (topic, message) => {
    const payload = message.toString();
    console.log(`MQTT << ${topic}: ${payload}`);

    let parsed;
    try {
        parsed = JSON.parse(payload);
    } catch (e) {
        return;
    }

    // Forward to all browsers
    const wsMessage = JSON.stringify({ topic, payload: parsed });
    wsClients.forEach(ws => {
        if (ws.readyState === WebSocket.OPEN) ws.send(wsMessage);
    });

    // If it's a balance update, add to history
    if (topic.includes('/card/balance')) {
        addTransaction(parsed.uid, 'topup', parsed.new_balance);
    }
});

// ---------- HTTP endpoints ----------
app.post('/topup', (req, res) => {
    const { uid, amount } = req.body;
    if (!uid || !amount) {
        return res.status(400).json({ error: 'uid and amount required' });
    }

    const topic = `rfid/${TEAM_ID}/card/topup`;
    const command = JSON.stringify({ uid, amount });
    mqttClient.publish(topic, command, (err) => {
        if (err) {
            console.error('MQTT publish error', err);
            return res.status(500).json({ error: 'Failed to send command' });
        }
        res.json({ status: 'topup command sent' });
    });
});

app.get('/history', (req, res) => {
    res.json(transactionHistory);
});

// ---------- Start server ----------
const PORT = 8081;
server.listen(PORT, '0.0.0.0', () => {
    console.log(`Backend running on http://0.0.0.0:${PORT}`);
});
