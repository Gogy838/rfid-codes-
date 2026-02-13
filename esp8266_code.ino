#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <MFRC522.h>
#include <SPI.h>
#include <ArduinoJson.h>

// WiFi
const char* ssid = "EdNet";
const char* password = "Huawei@123";

// MQTT
const char* mqtt_server = "broker.benax.rw";
const char* team_id = "kawacukennedy";

// RFID pins
#define RST_PIN D3
#define SS_PIN D4
MFRC522 mfrc522(SS_PIN, RST_PIN);

// Storage block
const int balanceBlock = 4;
const int defaultBalance = 0;
const int maxRetries = 5;
const int retryDelay = 100;

WiFiClient espClient;
PubSubClient client(espClient);

String lastUid = "";
int lastBalance = 0;
unsigned long lastCardTime = 0;

// ---------- Pending top‑up structure ----------
struct PendingTopup {
  String uid;
  int amount;
  unsigned long timestamp;
} pendingTopup = {"", 0, 0};

const unsigned long pendingTimeout = 120000; // 2 minutes

// -------------------------------------------------------------------
void setup_wifi() {
  delay(10);
  Serial.begin(115200);
  Serial.println();
  Serial.print("Connecting to WiFi ");
  Serial.println(ssid);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected");
  Serial.print("IP: ");
  Serial.println(WiFi.localIP());
}

// -------------------------------------------------------------------
void reconnect() {
  while (!client.connected()) {
    Serial.print("Connecting to MQTT...");
    String clientId = "ESP8266Client-";
    clientId += String(random(0xffff), HEX);
    if (client.connect(clientId.c_str())) {
      Serial.println("connected");
      String topic = String("rfid/") + team_id + "/card/topup";
      client.subscribe(topic.c_str());
      Serial.print("Subscribed to: ");
      Serial.println(topic);
    } else {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" retry in 5s");
      delay(5000);
    }
  }
}

// -------------------------------------------------------------------
void publishCardStatus(String uid, int balance, bool isNew = false) {
  String topic = String("rfid/") + team_id + "/card/status";
  StaticJsonDocument<256> doc;
  doc["uid"] = uid;
  doc["balance"] = balance;
  if (isNew) doc["newCard"] = true;
  char buffer[256];
  serializeJson(doc, buffer);
  client.publish(topic.c_str(), buffer);
  Serial.print("Published status: ");
  Serial.println(buffer);
}

void publishBalanceUpdate(String uid, int newBalance) {
  String topic = String("rfid/") + team_id + "/card/balance";
  StaticJsonDocument<200> doc;
  doc["uid"] = uid;
  doc["new_balance"] = newBalance;
  char buffer[256];
  serializeJson(doc, buffer);
  client.publish(topic.c_str(), buffer);
  Serial.print("Published balance update: ");
  Serial.println(buffer);
}

// -------------------------------------------------------------------
int readBalance(byte* buffer, byte size) {
  if (size < 4) return 0;
  return buffer[0] | (buffer[1] << 8) | (buffer[2] << 16) | (buffer[3] << 24);
}

void writeBalance(int balance, byte* buffer) {
  buffer[0] = balance & 0xFF;
  buffer[1] = (balance >> 8) & 0xFF;
  buffer[2] = (balance >> 16) & 0xFF;
  buffer[3] = (balance >> 24) & 0xFF;
}

// -------------------------------------------------------------------
bool tryReadBalance(int block, int &balance) {
  MFRC522::MIFARE_Key key;
  for (byte i = 0; i < 6; i++) key.keyByte[i] = 0xFF;

  byte status = mfrc522.PCD_Authenticate(MFRC522::PICC_CMD_MF_AUTH_KEY_A, block, &key, &(mfrc522.uid));
  if (status != MFRC522::STATUS_OK) {
    Serial.print("Auth failed for read: ");
    Serial.println(mfrc522.GetStatusCodeName((MFRC522::StatusCode)status));
    return false;
  }

  byte buffer[18];
  byte size = sizeof(buffer);
  status = mfrc522.MIFARE_Read(block, buffer, &size);
  if (status != MFRC522::STATUS_OK) {
    Serial.print("Read failed: ");
    Serial.println(mfrc522.GetStatusCodeName((MFRC522::StatusCode)status));
    return false;
  }
  balance = readBalance(buffer, 4);
  return true;
}

bool tryWriteBalance(int block, int newBalance) {
  MFRC522::MIFARE_Key key;
  for (byte i = 0; i < 6; i++) key.keyByte[i] = 0xFF;

  byte status = mfrc522.PCD_Authenticate(MFRC522::PICC_CMD_MF_AUTH_KEY_A, block, &key, &(mfrc522.uid));
  if (status != MFRC522::STATUS_OK) {
    Serial.print("Auth failed for write: ");
    Serial.println(mfrc522.GetStatusCodeName((MFRC522::StatusCode)status));
    return false;
  }

  byte data[16] = {0};
  writeBalance(newBalance, data);
  status = mfrc522.MIFARE_Write(block, data, 16);
  if (status != MFRC522::STATUS_OK) {
    Serial.print("Write failed: ");
    Serial.println(mfrc522.GetStatusCodeName((MFRC522::StatusCode)status));
    return false;
  }
  return true;
}

// -------------------------------------------------------------------
void handleCard() {
  if (!mfrc522.PICC_IsNewCardPresent() || !mfrc522.PICC_ReadCardSerial()) {
    return;
  }

  // Card detected
  String uid = "";
  for (byte i = 0; i < mfrc522.uid.size; i++) {
    if (mfrc522.uid.uidByte[i] < 0x10) uid += "0";
    uid += String(mfrc522.uid.uidByte[i], HEX);
  }
  uid.toUpperCase();
  Serial.print("Card UID: ");
  Serial.println(uid);

  delay(100); // stability

  int balance = 0;
  bool readOK = false;

  for (int retry = 0; retry < maxRetries; retry++) {
    if (tryReadBalance(balanceBlock, balance)) {
      readOK = true;
      break;
    }
    delay(retryDelay);
  }

  if (!readOK) {
    Serial.println("Read failed – initialising new card...");
    for (int retry = 0; retry < maxRetries; retry++) {
      if (tryWriteBalance(balanceBlock, defaultBalance)) {
        balance = defaultBalance;
        readOK = true;
        Serial.println("New card initialised");
        break;
      }
      delay(retryDelay);
    }

    if (!readOK) {
      Serial.println("Failed to initialise card – check wiring/power");
      mfrc522.PICC_HaltA();
      mfrc522.PCD_StopCrypto1();
      return;
    }
  }

  // Check for pending top‑up
  if (pendingTopup.uid == uid && (millis() - pendingTopup.timestamp < pendingTimeout)) {
    Serial.print("Applying pending top‑up of ");
    Serial.print(pendingTopup.amount);
    Serial.println(" to card");
    int newBalance = balance + pendingTopup.amount;
    bool writeOK = false;
    for (int retry = 0; retry < maxRetries; retry++) {
      if (tryWriteBalance(balanceBlock, newBalance)) {
        writeOK = true;
        break;
      }
      delay(retryDelay);
    }
    if (writeOK) {
      balance = newBalance;
      publishBalanceUpdate(uid, newBalance);
      Serial.println("Pending top‑up applied");
    } else {
      Serial.println("Failed to apply pending top‑up – card write error");
    }
    // Clear pending regardless (if write failed, user can retry later)
    pendingTopup = {"", 0, 0};
  }

  lastUid = uid;
  lastBalance = balance;
  lastCardTime = millis();

  publishCardStatus(uid, balance, !readOK);
  mfrc522.PICC_HaltA();
  mfrc522.PCD_StopCrypto1();
}

// -------------------------------------------------------------------
void callback(char* topic, byte* payload, unsigned int length) {
  Serial.print("MQTT command received: ");
  Serial.println(topic);

  char message[length + 1];
  memcpy(message, payload, length);
  message[length] = '\0';
  Serial.print("Payload: ");
  Serial.println(message);

  StaticJsonDocument<200> doc;
  DeserializationError error = deserializeJson(doc, message);
  if (error) {
    Serial.print("JSON parse failed: ");
    Serial.println(error.f_str());
    return;
  }

  const char* uid_str = doc["uid"];
  int amount = doc["amount"];

  if (!uid_str || amount == 0) {
    Serial.println("Invalid command");
    return;
  }

  String cmdUid = String(uid_str);

  // Store as pending top‑up
  pendingTopup.uid = cmdUid;
  pendingTopup.amount = amount;
  pendingTopup.timestamp = millis();
  Serial.print("Pending top‑up stored for UID ");
  Serial.print(cmdUid);
  Serial.print(" amount ");
  Serial.println(amount);
}

// -------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  SPI.begin();
  SPI.setFrequency(250000);
  mfrc522.PCD_Init();
  delay(100);
  setup_wifi();
  client.setServer(mqtt_server, 1883);
  client.setCallback(callback);
  client.setKeepAlive(60);
  reconnect();
}

// -------------------------------------------------------------------
void loop() {
  if (!client.connected()) {
    reconnect();
  }
  client.loop();
  handleCard();
  delay(10);
}
