#include <MFRC522v2.h>
#include <MFRC522DriverSPI.h>
#include <MFRC522DriverPinSimple.h>
#include <MFRC522Debug.h>
#include <LittleFS.h>
#include <SPI.h>
#include <WiFi.h>
#include <WebServer.h>
#include <map>
#include <time.h>
#include <PubSubClient.h> //for MQTT
#define HALT for(;;);

std::map<String, bool> cardInside; // Status of each card: true -> is timed, false -> is not timed

MFRC522DriverPinSimple ss_pin(5);
MFRC522DriverSPI driver{ss_pin}; // Create SPI driver
MFRC522 mfrc522{driver};         // Create MFRC522 instance

const char* const SSID = "YOUR_NETWORK";
const char* const PASSWORD = "YOUR_PASSWORD";

WebServer server(80);

String lastUID = "";
unsigned long lastReadTime = 0;
const unsigned long readCooldown = 2000; //2 seconds
String lastValidUID = "";  // store the last valid card UID

enum SystemState {
  SYS_IDLE,              // wait card
  SYS_INVALID_CARD,      // invalid card → error
  SYS_VALID_WAIT_BUTTON  // valid card → wait button 
};


SystemState systemState = SYS_IDLE;
unsigned long validCardTime = 0;
const unsigned long buttonTimeout = 10000; // 10 seconds


enum LedState {
  LED_IDLE,
  LED_GREEN_ON,
  LED_RED_ON,
  LED_BLUE_ON
};

LedState ledState = LED_IDLE;
unsigned long ledStartTime = 0;
const unsigned long ledDuration = 2000; // 2 seconds

// Pins LED RGB
const int redPin = 16;
const int greenPin = 17;
const int bluePin = 22;

const int buzzerPin = 4;
const int buttonPin = 2;


bool buzzerActive = false;
unsigned long buzzerStartTime = 0;
const unsigned long buzzerDuration = 300; // ms


//FOR CONNECTION TO SERVER VIA MQTT
const char* mqttServer = "10.10.10.229"; // the IP address of the informatica2 server, but it must be in the same network as esp32 for it to work!!
const int mqttPort = 1883; // default port for MQTT without TLS
WiFiClient espClient;
PubSubClient client(espClient);
unsigned long lastMqttReconnect = 0;
void ensureMQTT() { // NON-BLOCKING reconnect function
  if (client.connected()) return;

  unsigned long now = millis();
  if (now - lastMqttReconnect < 5000) return; // retry at 5 sec

  lastMqttReconnect = now;
  Serial.print("Connecting to MQTT... ");

  if (client.connect("ESP32_Pontaj")) {
    Serial.println("connected");
  } else {
    Serial.print("failed, rc=");
    Serial.println(client.state());
  }
}



// function that publishes messages to MQTT
void sendMQTT(String uid, String action) {
  if (!client.connected()) {
    Serial.println("MQTT not connected, message skipped");
    return;
  }

  String payload = "{";
  payload += "\"uid\":\"" + uid + "\",";
  payload += "\"action\":\"" + action + "\",";
  payload += "\"timestamp\":\"" + getTimestamp() + "\"";
  payload += "}";

  client.publish("V_Andrei/pontaj/mesaj", payload.c_str()); // topic and message
  Serial.println("MQTT published: " + payload);
}


void startBuzzer() {
  digitalWrite(buzzerPin, HIGH);
  buzzerActive = true;
  buzzerStartTime = millis();
}

void updateBuzzer() {
  if (!buzzerActive) return;

  if (millis() - buzzerStartTime >= buzzerDuration) {
    digitalWrite(buzzerPin, LOW);
    buzzerActive = false;
  }
}



bool isButtonPressed() {
  return digitalRead(buttonPin) == LOW;
}



void initDirectories() {
  if(!LittleFS.exists("/config")) {
    LittleFS.mkdir("/config");
  }

  if(!LittleFS.exists("/logs")) {
    LittleFS.mkdir("/logs");
  }
}



void startGreenLed() {
  rgbGreen();
  ledState = LED_GREEN_ON;
  ledStartTime = millis();
}

void startRedLed() {
  rgbRed();
  ledState = LED_RED_ON;
  ledStartTime = millis();
}

void startBlueLed() {
  rgbBlue();
  ledState = LED_BLUE_ON;
  ledStartTime = millis();
}

void updateLed() {
  if (ledState == LED_IDLE) return;

  if (millis() - ledStartTime >= ledDuration) {
    rgbOff();
    ledState = LED_IDLE;
  }
}




void rgbOff() { // function that turns off the LED
  digitalWrite(redPin, LOW);
  digitalWrite(greenPin, LOW);
  digitalWrite(bluePin, LOW);
}

void rgbRed() { // function that turns on the red LED
  digitalWrite(redPin, HIGH);
  digitalWrite(greenPin, LOW);
  digitalWrite(bluePin, LOW);
}

void rgbGreen() { // function that turns on the green LED
  digitalWrite(redPin, LOW);
  digitalWrite(greenPin, HIGH);
  digitalWrite(bluePin, LOW);
}

void rgbBlue() { // function that turns on the blue LED
  digitalWrite(redPin, LOW);
  digitalWrite(greenPin, LOW);
  digitalWrite(bluePin, HIGH);
}

// Date and time function (NTP)
void initTime() {
  configTime(2 * 3600, 0, "pool.ntp.org", "time.nist.gov");

  struct tm timeinfo;
  int retries = 0;

  while (!getLocalTime(&timeinfo) && retries < 10) {
    Serial.print(".");
    delay(500);
    retries++;
  }

  if (retries >= 10) {
    Serial.println("\nFailed to obtain time.");
  } else {
    Serial.println("\nTime successfully synchronized.");
  }
}

// function that returns a string with the current date and time
String getTimestamp() {
  struct tm timeinfo;
  if(!getLocalTime(&timeinfo)) {
    return "0000-00-00 00:00:00";
  }

  char buffer[25];
  strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &timeinfo);
  return String(buffer);
}

// ACCESS LOGGING FUNCTION: IN/OUT
void logAccess(String uid, String action) {
  File file = LittleFS.open("/logs/access_log.txt", FILE_APPEND);
  if(!file) {
    Serial.println("Failed to open access_log.txt");
    return;
  }

  String line = getTimestamp() + " | UID: " + uid + " | " + action;
  file.println(line);
  file.close();

  Serial.println("LOG: " + line);
}

void setup() {
  Serial.begin(115200);  // Initialize serial communication
  while (!Serial);       // Do nothing if no serial port is opened.

  Serial.println("Init...");

  // MOUNT LITTLEFS
  Serial.println("Init...");

  if (!LittleFS.begin()) { // init LittleFS
    Serial.println("LittleFS mount failed... trying to format...");
    if (!LittleFS.format()) {
      Serial.println("LittleFS format failed!\nSystem halted!");
      HALT;
    }
    if(!LittleFS.begin()) {
      Serial.println("Could not mount LittleFS even after formatting!\nSystem halted!");
      HALT;
    }
  }
  Serial.println("LittleFS mounted successfully");

  initDirectories(); //make the directories

  // create empty files if they don't exist
  if (!LittleFS.exists("/config/cards.txt")) {
    File f = LittleFS.open("/config/cards.txt", FILE_WRITE);
    f.close();
  }

  if (!LittleFS.exists("/logs/access_log.txt")) {
    File f = LittleFS.open("/logs/access_log.txt", FILE_WRITE);
    f.close();
  }

  //LED RGB pins as OUTPUT
  pinMode(redPin, OUTPUT);
  pinMode(greenPin, OUTPUT);
  pinMode(bluePin, OUTPUT);

  pinMode(buzzerPin, OUTPUT);

  pinMode(buttonPin, INPUT_PULLUP); // Button configuration with internal resistance

  //turn off the LED when starting.
  digitalWrite(redPin, LOW);
  digitalWrite(greenPin, LOW);
  digitalWrite(bluePin, LOW);


  mfrc522.PCD_Init();    // Init MFRC522 board.
	Serial.println(F("\nScan PICC to see UID"));

  // Connect to WiFi as client
  WiFi.begin(SSID, PASSWORD);
  Serial.print("Connecting to " + String(SSID) + ".");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nConnected to " + String(SSID) + " having IP: " + WiFi.localIP().toString());

  initTime();

  server.on("/", handleRoot);
  server.on("/api/status", handleStatus);
  server.on("/api/logs", handleLogsApi);
  server.on("/cards", handleCardsPage);
  server.on("/api/cards", handleCardsApi);
  server.on("/api/add-card", HTTP_POST, handleAddCard);
  server.on("/api/delete-card", HTTP_POST, handleDeleteCard);
  server.begin();
  Serial.println("Web server started");

  client.setServer(mqttServer, mqttPort); // set the MQTT server
}





void handleRoot() {
  if (!LittleFS.exists("/index.html")) {
    server.send(404, "text/plain", "index.html not found");
    return;
  }

  File file = LittleFS.open("/index.html", FILE_READ);
  server.streamFile(file, "text/html"); // send index.html to browser
  file.close();
}


void handleStatus() { //sends JSON with date and time to JS from index.html.
  String json = "{";
  json += "\"time\":\"" + getTimestamp() + "\",";
  json += "\"status\":\"RUNNING\"";
  json += "}";

  server.send(200, "application/json", json);
}

void handleLogsApi() { // send JSON with the structure: {"time":"2026-01-07 12:52:51", "uid": "D9 94 34 12", "action": "CHECK-IN"} to JS from index.html.
  File file = LittleFS.open("/logs/access_log.txt", FILE_READ);
  if(!file) {
    server.send(500, "application/json", "[]");
    return;
  }

  String json = "[";
  bool first = true;

  while(file.available()) {
    String line = file.readStringUntil('\n');
    line.trim();
    if(line.length() == 0) continue;

    // Expected format:
    // 2026-01-07 11:50:04 | UID: A6 74 9F B8 | CHECK-IN
    int p1 = line.indexOf('|');
    int p2 = line.lastIndexOf('|');

    String time = line.substring(0, p1 - 1);
    String uid  = line.substring(p1 + 7, p2 - 1);
    String act  = line.substring(p2 + 2);

    if(!first) json += ",";
    first = false;

    json += "{";
    json += "\"time\":\"" + time + "\",";
    json += "\"uid\":\"" + uid + "\",";
    json += "\"action\":\"" + act + "\"";
    json += "}";
  }

  json += "]";
  file.close();

  server.send(200, "application/json", json);
}

void handleCardsPage() {
  if (!LittleFS.exists("/cards.html")) {
    server.send(404, "text/plain", "cards.html not found");
    return;
  }

  File file = LittleFS.open("/cards.html", FILE_READ);
  server.streamFile(file, "text/html");
  file.close();
}

// Read cards.txt file and send JSON to page cards.html
void handleCardsApi() {
  File file = LittleFS.open("/config/cards.txt", FILE_READ);
  if (!file) {
    server.send(500, "application/json", "[]");
    return;
  }

  String json = "[";
  bool first = true;

  while (file.available()) {
    String line = file.readStringUntil('\n');
    line.trim();
    if (line.length() == 0) continue;

    if (!first) json += ",";
    json += "\"" + line + "\"";
    first = false;
  }

  json += "]";
  file.close();

  server.send(200, "application/json", json);
}

//receives JSON { "uid": "A6 74 9F B8" } and adds the UID to the cards.txt file
void handleAddCard() {
  if (!server.hasArg("plain")) {
    server.send(400, "text/plain", "No body");
    return;
  }

  String body = server.arg("plain");
  int start = body.indexOf(":\"") + 2;
  int end = body.lastIndexOf("\"");
  if (start < 0 || end <= start) {
    server.send(400, "text/plain", "Invalid JSON");
    return;
  }

  String uid = body.substring(start, end);
  uid.trim();

  File file = LittleFS.open("/config/cards.txt", FILE_APPEND);
  if (!file) {
    server.send(500, "text/plain", "File error");
    return;
  }

  file.println(uid);
  file.close();

  server.send(200, "text/plain", "OK");
}

void handleDeleteCard() {
  if (!server.hasArg("plain")) {
    server.send(400, "text/plain", "No body");
    return;
  }

  String body = server.arg("plain");
  int start = body.indexOf(":\"") + 2;
  int end = body.lastIndexOf("\"");
  if (start < 0 || end <= start) {
    server.send(400, "text/plain", "Invalid JSON");
    return;
  }

  String uidToDelete = body.substring(start, end);
  uidToDelete.trim();

  // Read all cards
  File file = LittleFS.open("/config/cards.txt", FILE_READ);
  if (!file) {
    server.send(500, "text/plain", "File error");
    return;
  }

  std::vector<String> cards;
  while (file.available()) {
    String line = file.readStringUntil('\n');
    line.trim();
    if (line.length() > 0 && line != uidToDelete) {
      cards.push_back(line);
    }
  }
  file.close();

  // Rewrite file without deleted UID
  File fileOut = LittleFS.open("/config/cards.txt", FILE_WRITE);
  if (!fileOut) {
    server.send(500, "text/plain", "File write error");
    return;
  }

  for (auto &c : cards) {
    fileOut.println(c);
  }
  fileOut.close();

  server.send(200, "text/plain", "OK");
}



bool isCardValid(String uid) {
  File file = LittleFS.open("/config/cards.txt", FILE_READ);
  if(!file) {
    Serial.println("Failed to open cards.txt");
    return false;
  }

  while(file.available()) {
    String line = file.readStringUntil('\n');
    line.trim(); // remove \r, spaces, etc.

    if(line == uid) {
      file.close();
      return true;
    }
  }

  file.close();
  return false;
}







void loop() {
  server.handleClient(); // checks for HTTP requests from clients
  ensureMQTT(); // we make sure we are connected to MQTT (non-blocking operation)
  client.loop(); //for MQTT
  unsigned long now = millis();

  // Update LED and buzzer
  updateLed();
  updateBuzzer();

  // --- Check button if waiting for valid card ---
  if (systemState == SYS_VALID_WAIT_BUTTON) {
    if (isButtonPressed()) {

      bool inside = cardInside[lastValidUID];

      if(!inside) {
        logAccess(lastValidUID, "CHECK-IN");
        cardInside[lastValidUID] = true;
        sendMQTT(lastValidUID, "CHECK-IN"); //send to MQTT server
        Serial.println("✔️ Employee CHECKE-IN");
      }
      else {
        logAccess(lastValidUID, "CHECK-OUT");
        cardInside[lastValidUID] = false;
        sendMQTT(lastValidUID, "CHECK-OUT"); // send to MQTT server
        Serial.println("✔️ Employee CHECKE-OUT");
      }

      startGreenLed();
      systemState = SYS_IDLE;
      lastValidUID = ""; // clear
      delay(200); // small debounce
    }
    else if (now - validCardTime >= buttonTimeout) {
      Serial.print("❌ Timeout! Button not pressed for UID: ");
      Serial.println(lastValidUID);
      startRedLed();
      startBuzzer();
      systemState = SYS_IDLE;
      lastValidUID = "";
    }
    // while waiting for button, skip reading new card
    return;
  }

  // --- Check for new card only if idle ---
  if (!mfrc522.PICC_IsNewCardPresent()) return;
  if (!mfrc522.PICC_ReadCardSerial()) return;

  // Build UID string
  String uidString = "";
  for (byte i = 0; i < mfrc522.uid.size; i++) {
    if (mfrc522.uid.uidByte[i] < 0x10) uidString += "0";
    uidString += String(mfrc522.uid.uidByte[i], HEX);
    if (i < mfrc522.uid.size - 1) uidString += " ";
  }
  uidString.toUpperCase();

  // Prevent reading same card too quickly
  if(uidString == lastUID && (now - lastReadTime) < readCooldown) {
    mfrc522.PICC_HaltA();
    mfrc522.PCD_StopCrypto1();
    return;
  }

  // Update last UID read
  lastUID = uidString;
  lastReadTime = now;

  // --- Check if card is valid ---
  if (isCardValid(uidString)) {
    Serial.print("VALID UID read: ");
    Serial.print(uidString);
    Serial.println(". Please press the confirmation button!");
    startBlueLed();
    systemState = SYS_VALID_WAIT_BUTTON;
    lastValidUID = uidString;
    validCardTime = now;  // start 10s countdown

  } else {
    Serial.print("❌ INVALID UID read: ");
    Serial.println(uidString);
    startRedLed();
    startBuzzer();
    // stay in idle for next card
    systemState = SYS_IDLE;
  }

  mfrc522.PICC_HaltA();
  mfrc522.PCD_StopCrypto1();
}




