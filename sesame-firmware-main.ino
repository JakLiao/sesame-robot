#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Wire.h>
#include <ESP32Servo.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Preferences.h>
#include "face-bitmaps.h"
#include "movement-sequences.h"
#include "captive-portal.h"
#include <strings.h>  // strcasecmp (POSIX, not in standard C)

// --- Access Point Configuration ---
// This is the network the Robot will create
#define AP_SSID  "Sesame-Controller"
#define AP_PASS  "12345678" // Must be at least 8 characters

// --- Station Mode Configuration (Optional) ---
// Set these to connect to your home/office WiFi network
// Leave NETWORK_SSID empty to disable station mode
#define NETWORK_SSID "Echo"  // Your WiFi network name
#define NETWORK_PASS "12345678"  // Your WiFi password
#define ENABLE_NETWORK_MODE true  // Set to true to enable network connection attempts

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
#define OLED_I2C_ADDR 0x3C

// I2C Pins for Distro Board V2
//#define I2C_SDA 8
//#define I2C_SCL 9

// I2C Pins for Distro Board
//#define I2C_SDA 21
//#define I2C_SCL 22

// I2C Pins for S2 Mini Board
#define I2C_SDA 33
#define I2C_SCL 35


// DNS Server for Captive Portal
DNSServer dnsServer;
const byte DNS_PORT = 53;

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);
WebServer server(80);
Preferences preferences;

// Global state for animations
char currentCommand[16] = {0};
const char* currentFaceName = "default";
const unsigned char* const* currentFaceFrames = nullptr;
uint8_t currentFaceFrameCount = 0;
uint8_t currentFaceFrameIndex = 0;
unsigned long lastFaceFrameMs = 0;
int faceFps = 8;
FaceAnimMode currentFaceMode = FACE_ANIM_LOOP;
int8_t faceFrameDirection = 1;
bool faceAnimFinished = false;
int currentFaceFps = 0;
bool idleActive = false;
bool idleBlinkActive = false;
unsigned long nextIdleBlinkMs = 0;
uint8_t idleBlinkRepeatsLeft = 0;

// WiFi Info Scrolling
unsigned long lastInputTime = 0;
bool firstInputReceived = false;
bool showingWifiInfo = false;
int wifiScrollPos = 0;
unsigned long lastWifiScrollMs = 0;
char wifiInfoText[256] = {0};

// Network Mode
bool networkConnected = false;
IPAddress networkIP;
const char* deviceHostname = "sesame-robot";
unsigned long lastWifiCheck = 0;
const unsigned long WIFI_RECONNECT_INTERVAL = 30000;
unsigned long wifiReconnectStart = 0;  // 记录断线开始时间，用于超时放弃
unsigned long movementStartTime = 0;
const unsigned long MOVEMENT_TIMEOUT = 30000;

// Servo Pins for Distro Board
// ======================================================================
// Pin numbers are coorisponding to the ESP32 GPIO pins and may differ based on which board you use.
// If you are using a different board, please adjust the servoPins array accordingly.
// ======================================================================
Servo servos[8];
// Sesame Distro Board V2 Pinout
//const int servoPins[8] = {4, 5, 6, 7, 15, 16, 17, 18};

// Sesame Distro Board Pinout
//const int servoPins[8] = {15, 2, 23, 19, 4, 16, 17, 18};

// Lolin S2 Mini Pinout
const int servoPins[8] = {1, 2, 4, 6, 8, 10, 13, 14};

// Subtrim values for each servo (offset in degrees)
int8_t servoSubtrim[8] = {0, 0, 0, 0, 0, 0, 0, 0};


// Animation constants
int frameDelay = 100;
int walkCycles = 10;
int motorCurrentDelay = 20; // ms delay between motor movements to prevent over-current

struct FaceEntry {
  const char* name;
  const unsigned char* const* frames;
  uint8_t maxFrames;
};

static const uint8_t MAX_FACE_FRAMES = 6;

#define MAKE_FACE_FRAMES(name) \
  const unsigned char* const face_##name##_frames[] = { \
    epd_bitmap_##name, epd_bitmap_##name##_1, epd_bitmap_##name##_2, \
    epd_bitmap_##name##_3, epd_bitmap_##name##_4, epd_bitmap_##name##_5 \
  };

#define X(name) MAKE_FACE_FRAMES(name)
FACE_LIST
#undef X
#undef MAKE_FACE_FRAMES

const FaceEntry faceEntries[] = {
#define X(name) { #name, face_##name##_frames, MAX_FACE_FRAMES },
  FACE_LIST
#undef X
  { "default", face_defualt_frames, MAX_FACE_FRAMES }
};

struct FaceFpsEntry {
  const char* name;
  uint8_t fps;
};

const FaceFpsEntry faceFpsEntries[] = {
  { "walk", 1 },
  { "rest", 1 },
  { "swim", 1 },
  { "dance", 1 },
  { "wave", 1 },
  { "point", 5 },
  { "stand", 1 },
  { "cute", 1 },
  { "pushup", 1 },
  { "freaky", 1 },
  { "bow", 1 },
  { "worm", 1 },
  { "shake", 1 },
  { "shrug", 1 },
  { "dead", 2 },
  { "crab", 1 },
  { "idle", 1 },
  { "idle_blink", 7 },
  { "default", 1 },
  // Conversational faces (manually controlled by Python - no auto-animation)
  { "happy", 1 },
  { "talk_happy", 1 },
  { "sad", 1 },
  { "talk_sad", 1 },
  { "angry", 1 },
  { "talk_angry", 1 },
  { "surprised", 1 },
  { "talk_surprised", 1 },
  { "sleepy", 1 },
  { "talk_sleepy", 1 },
  { "love", 1 },
  { "talk_love", 1 },
  { "excited", 1 },
  { "talk_excited", 1 },
  { "confused", 1 },
  { "talk_confused", 1 },
  { "thinking", 1 },
  { "talk_thinking", 1 },
};


// Prototypes
void setServoAngle(uint8_t channel, int angle);
void updateFaceBitmap(const unsigned char* bitmap);
void setFace(const char* faceName);
void setFaceMode(FaceAnimMode mode);
void setFaceWithMode(const char* faceName, FaceAnimMode mode);
void updateAnimatedFace();
void delayWithFace(unsigned long ms);
void enterIdle();
void exitIdle();
void updateIdleBlink();
int getFaceFpsForName(const char* faceName);
bool pressingCheck(const char* cmd, int ms);
void handleGetSettings();
void handleSetSettings();
void handleGetStatus();
void handleApiCommand();
void updateWifiInfoScroll();
void recordInput();

void handleRoot() {
  server.send(200, "text/html", index_html);
}

void handleCommandWeb() {
  // We send 200 OK immediately so the web browser doesn't hang waiting for animation to finish
  if (server.hasArg("pose")) {
    strncpy(currentCommand, server.arg("pose").c_str(), 15);
    currentCommand[15] = '\0';
    recordInput();
    exitIdle();
    server.send(200, "text/plain", "OK"); 
  } 
  else if (server.hasArg("go")) {
    strncpy(currentCommand, server.arg("go").c_str(), 15);
    currentCommand[15] = '\0';
    recordInput();
    exitIdle();
    server.send(200, "text/plain", "OK");
  } 
  else if (server.hasArg("stop")) {
    currentCommand[0] = '\0';
    recordInput();
    server.send(200, "text/plain", "OK");
  }
  else if (server.hasArg("motor") && server.hasArg("value")) {
    int motorNum = server.arg("motor").toInt();
    int servoIdx = servoNameToIndex(server.arg("motor").c_str());
    int angle = server.arg("value").toInt();
    if (motorNum >= 1 && motorNum <= 8 && angle >= 0 && angle <= 180) {
      setServoAngle(motorNum - 1, angle); // Convert 1-based to 0-based index
      recordInput();
      server.send(200, "text/plain", "OK");
    } else if (servoIdx != -1 && angle >= 0 && angle <= 180) {
      setServoAngle(servoIdx, angle);
      recordInput();
      server.send(200, "text/plain", "OK");
    } else {
      server.send(400, "text/plain", "Invalid motor or angle");
    }
  }
  else {
    server.send(400, "text/plain", "Bad Args");
  }
}

void handleGetSettings() {
  char json[128];
  snprintf(json, sizeof(json), 
           "{\"frameDelay\":%d,\"walkCycles\":%d,\"motorCurrentDelay\":%d,\"faceFps\":%d}",
           frameDelay, walkCycles, motorCurrentDelay, faceFps);
  server.send(200, "application/json", json);
}

void handleSetSettings() {
  if (server.hasArg("frameDelay")) frameDelay = server.arg("frameDelay").toInt();
  if (server.hasArg("walkCycles")) walkCycles = server.arg("walkCycles").toInt();
  if (server.hasArg("motorCurrentDelay")) motorCurrentDelay = server.arg("motorCurrentDelay").toInt();
  if (server.hasArg("faceFps")) faceFps = (int)max(1L, server.arg("faceFps").toInt());
  server.send(200, "text/plain", "OK");
}

// API endpoint for network clients to get robot status
void handleGetStatus() {
  char json[256];
  char apIPStr[16];
  char networkIPStr[16];
  
  IPAddress apIP = WiFi.softAPIP();
  snprintf(apIPStr, sizeof(apIPStr), "%d.%d.%d.%d", apIP[0], apIP[1], apIP[2], apIP[3]);
  
  if (networkConnected) {
    snprintf(networkIPStr, sizeof(networkIPStr), "%d.%d.%d.%d", 
             networkIP[0], networkIP[1], networkIP[2], networkIP[3]);
    snprintf(json, sizeof(json),
             "{\"currentCommand\":\"%s\",\"currentFace\":\"%s\",\"networkConnected\":%s,\"apIP\":\"%s\",\"networkIP\":\"%s\"}",
             currentCommand, currentFaceName, networkConnected ? "true" : "false", apIPStr, networkIPStr);
  } else {
    snprintf(json, sizeof(json),
             "{\"currentCommand\":\"%s\",\"currentFace\":\"%s\",\"networkConnected\":%s,\"apIP\":\"%s\"}",
             currentCommand, currentFaceName, networkConnected ? "true" : "false", apIPStr);
  }
  server.send(200, "application/json", json);
}

// API endpoint for network clients to send commands (JSON-based)
void handleApiCommand() {
  if (server.method() != HTTP_POST) {
    server.send(405, "application/json", "{\"error\":\"Method not allowed\"}");
    return;
  }
  
  String body = server.arg("plain");
  
  Serial.println("API Command received:");
  Serial.println(body);
  
  // Check for face-only command (no movement)
  int faceOnlyStart = body.indexOf("\"face\":\"");
  if (faceOnlyStart == -1) {
    faceOnlyStart = body.indexOf("\"face\": \"");
  }
  
  // If we have a face but no command field, it's face-only
  bool faceOnly = (faceOnlyStart > 0 && body.indexOf("\"command\":") == -1 && body.indexOf("\"command\": ") == -1);
  
  char command[32] = {0};
  char face[32] = {0};

  // Parse face
  if (faceOnlyStart > 0) {
    faceOnlyStart = body.indexOf("\"", faceOnlyStart + 6) + 1;
    int faceEnd = body.indexOf("\"", faceOnlyStart);
    if (faceEnd > faceOnlyStart) {
      strncpy(face, body.substring(faceOnlyStart, faceEnd).c_str(), 31);
      face[31] = '\0';
      Serial.print("Parsed face: ");
      Serial.println(face);
    }
  }

  // Parse command (if not face-only)
  if (!faceOnly) {
    int cmdStart = body.indexOf("\"command\":\"");
    if (cmdStart == -1) {
      cmdStart = body.indexOf("\"command\": \"");
    }

    if (cmdStart == -1) {
      Serial.println("Error: command field not found");
      server.send(400, "application/json", "{\"error\":\"Missing command field\"}");
      return;
    }

    cmdStart = body.indexOf("\"", cmdStart + 10) + 1;
    int cmdEnd = body.indexOf("\"", cmdStart);

    if (cmdEnd <= cmdStart) {
      Serial.println("Error: invalid command format");
      server.send(400, "application/json", "{\"error\":\"Invalid command format\"}");
      return;
    }

    strncpy(command, body.substring(cmdStart, cmdEnd).c_str(), 31);
    command[31] = '\0';
    Serial.print("Parsed command: ");
    Serial.println(command);
  }

  // Set face if provided
  if (face[0] != '\0') {
    setFace(face);
  }
  
  // If face-only, just acknowledge
  if (faceOnly) {
    recordInput();
    server.send(200, "application/json", "{\"status\":\"ok\",\"message\":\"Face updated\"}");
    return;
  }
  
  // Execute command
  if (strcmp(command, "stop") == 0) {
    currentCommand[0] = '\0';
    recordInput();
    server.send(200, "application/json", "{\"status\":\"ok\",\"message\":\"Command stopped\"}");
  } else {
    strncpy(currentCommand, command, 15);
    currentCommand[15] = '\0';
    recordInput();
    exitIdle();
    server.send(200, "application/json", "{\"status\":\"ok\",\"message\":\"Command executed\"}");
  }
}

void setup() {
  Serial.begin(115200);
  randomSeed(micros());
  
  // I2C Init for ESP32
  Wire.begin(I2C_SDA, I2C_SCL);

  // OLED Init
  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDR)) {
    Serial.println(F("SSD1306 allocation failed."));
    while (1);
  }
  
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0,0);
  display.println(F("Setting up WiFi..."));
  display.display();

  preferences.begin("sesame", false);
  for (int i = 0; i < 8; i++) {
    char key[8];
    snprintf(key, sizeof(key), "trim%d", i);
    servoSubtrim[i] = preferences.getChar(key, 0);
  }

  // --- WIFI CONFIGURATION ---
  // Try to connect to network first if configured
  if (ENABLE_NETWORK_MODE && strlen(NETWORK_SSID) > 0) {
    Serial.print("Attempting to connect to network: ");
    Serial.println(NETWORK_SSID);
    WiFi.mode(WIFI_AP_STA); // Enable both AP and Station modes
    WiFi.setHostname(deviceHostname);
    WiFi.begin(NETWORK_SSID, NETWORK_PASS);
    
    // Wait up to 10 seconds for connection
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
      delay(500);
      Serial.print(".");
      attempts++;
    }
    
    if (WiFi.status() == WL_CONNECTED) {
      networkConnected = true;
      networkIP = WiFi.localIP();
      Serial.println();
      Serial.print("Connected to network! IP: ");
      Serial.println(networkIP);
    } else {
      Serial.println();
      Serial.println("Failed to connect to network. Running in AP-only mode.");
      WiFi.mode(WIFI_AP); // Fall back to AP-only
    }
  } else {
    WiFi.mode(WIFI_AP);
    Serial.println("Network mode disabled. Running in AP-only mode.");
  }
  
  // --- ACCESS POINT CONFIGURATION ---
  WiFi.softAP(AP_SSID, AP_PASS);
  IPAddress myIP = WiFi.softAPIP();
  
  Serial.print("AP Created. IP: ");
  Serial.println(myIP);

  // Build WiFi info text for scrolling
  char myIPStr[16];
  char networkIPStr[16];
  snprintf(myIPStr, sizeof(myIPStr), "%d.%d.%d.%d", myIP[0], myIP[1], myIP[2], myIP[3]);
  
  if (networkConnected) {
    snprintf(networkIPStr, sizeof(networkIPStr), "%d.%d.%d.%d", 
             networkIP[0], networkIP[1], networkIP[2], networkIP[3]);
    snprintf(wifiInfoText, sizeof(wifiInfoText),
             "AP: %s (%s)  |  Network: %s (%s) or %s.local  |  ",
             AP_SSID, myIPStr, NETWORK_SSID, networkIPStr, deviceHostname);
  } else {
    snprintf(wifiInfoText, sizeof(wifiInfoText),
             "Connect to WiFi: %s  |  Pass: %s  |  IP: %s  |  Captive Portal will auto-open!  |  ",
             AP_SSID, AP_PASS, myIPStr);
  }
  
  // Initialize input tracking
  lastInputTime = millis();
  firstInputReceived = false;
  showingWifiInfo = false;

  // Start mDNS responder for local network discovery
  if (MDNS.begin(deviceHostname)) {
    Serial.println("mDNS responder started");
    Serial.print("Access controller at: http://");
    Serial.print(deviceHostname);
    Serial.println(".local");
    MDNS.addService("http", "tcp", 80);
  } else {
    Serial.println("Error setting up mDNS responder!");
  }

  // Start DNS Server for Captive Portal
  // This redirects ALL domain requests to the ESP32's IP
  dnsServer.start(DNS_PORT, "*", myIP);

  // Web Server Routes
  server.on("/", handleRoot);
  server.on("/cmd", handleCommandWeb);
  server.on("/getSettings", handleGetSettings);
  server.on("/setSettings", handleSetSettings);
  
  // API endpoints for network communication
  server.on("/api/status", handleGetStatus);
  server.on("/api/command", handleApiCommand);
  
  // Catch-all route for captive portal
  // This ensures any URL redirects to the controller page
  server.onNotFound(handleRoot);
  
  server.begin();

  // PWM Init
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  
  for (int i = 0; i < 8; i++) {
    servos[i].setPeriodHertz(50);
    // Map 0-180 to approx 732-2929us
    servos[i].attach(servoPins[i], 732, 2929);
  }
  delay(10);
  
  // Show rest face on startup without moving motors
  setFace("rest");
  
  Serial.println(F("HTTP server & Captive Portal started."));
}

void loop() {
  dnsServer.processNextRequest();
  server.handleClient();
  updateAnimatedFace();
  updateIdleBlink();
  updateWifiInfoScroll();
  checkWiFiConnection();
  checkMovementTimeout();

  if (currentCommand[0] != '\0') {
    char cmd[16];
    strncpy(cmd, currentCommand, 15);
    cmd[15] = '\0';
    if (strcmp(cmd, "forward") == 0) { runWalkPose(); resetMovementTimer(); }
    else if (strcmp(cmd, "backward") == 0) { runWalkBackward(); resetMovementTimer(); }
    else if (strcmp(cmd, "left") == 0) { runTurnLeft(); resetMovementTimer(); }
    else if (strcmp(cmd, "right") == 0) { runTurnRight(); resetMovementTimer(); }
    else if (strcmp(cmd, "rest") == 0) { runRestPose(); if (strcmp(currentCommand, "rest") == 0) { currentCommand[0] = '\0'; resetMovementTimer(); } }
    else if (strcmp(cmd, "stand") == 0) { runStandPose(1); if (strcmp(currentCommand, "stand") == 0) { currentCommand[0] = '\0'; resetMovementTimer(); } }
    else if (strcmp(cmd, "wave") == 0) { runWavePose(); resetMovementTimer(); }
    else if (strcmp(cmd, "dance") == 0) { runDancePose(); resetMovementTimer(); }
    else if (strcmp(cmd, "swim") == 0) { runSwimPose(); resetMovementTimer(); }
    else if (strcmp(cmd, "point") == 0) { runPointPose(); resetMovementTimer(); }
    else if (strcmp(cmd, "pushup") == 0) { runPushupPose(); resetMovementTimer(); }
    else if (strcmp(cmd, "bow") == 0) { runBowPose(); resetMovementTimer(); }
    else if (strcmp(cmd, "cute") == 0) { runCutePose(); resetMovementTimer(); }
    else if (strcmp(cmd, "freaky") == 0) { runFreakyPose(); resetMovementTimer(); }
    else if (strcmp(cmd, "worm") == 0) { runWormPose(); resetMovementTimer(); }
    else if (strcmp(cmd, "shake") == 0) { runShakePose(); resetMovementTimer(); }
    else if (strcmp(cmd, "shrug") == 0) { runShrugPose(); resetMovementTimer(); }
    else if (strcmp(cmd, "dead") == 0) { runDeadPose(); resetMovementTimer(); }
    else if (strcmp(cmd, "crab") == 0) { runCrabPose(); resetMovementTimer(); }
    else if (strcmp(cmd, "kick") == 0) { runRightFrontKickPose(); resetMovementTimer(); }
  }
  
  // Serial CLI for debugging (can be used to diagnose servo position issues and wiring)
  if (Serial.available()) {
    static char command_buffer[32];
    static byte buffer_pos = 0;
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (buffer_pos > 0) {
        command_buffer[buffer_pos] = '\0';
        int motorNum, angle;
        recordInput();
        if(strcmp(command_buffer, "run walk") == 0 || strcmp(command_buffer, "rn wf") == 0) { strncpy(currentCommand, "forward", 15); currentCommand[15] = '\0'; runWalkPose(); currentCommand[0] = '\0'; }
        else if(strcmp(command_buffer, "rn wb") == 0) { strncpy(currentCommand, "backward", 15); currentCommand[15] = '\0'; runWalkBackward(); currentCommand[0] = '\0'; }
        else if(strcmp(command_buffer, "rn tl") == 0) { strncpy(currentCommand, "left", 15); currentCommand[15] = '\0'; runTurnLeft(); currentCommand[0] = '\0'; }
        else if(strcmp(command_buffer, "rn tr") == 0) { strncpy(currentCommand, "right", 15); currentCommand[15] = '\0'; runTurnRight(); currentCommand[0] = '\0'; }
        else if(strcmp(command_buffer, "run rest") == 0 || strcmp(command_buffer, "rn rs") == 0) runRestPose();
        else if(strcmp(command_buffer, "run stand") == 0 || strcmp(command_buffer, "rn st") == 0) runStandPose(1);
        else if(strcmp(command_buffer, "rn wv") == 0) { strncpy(currentCommand, "wave", 15); currentCommand[15] = '\0'; runWavePose(); }
        else if(strcmp(command_buffer, "rn dn") == 0) { strncpy(currentCommand, "dance", 15); currentCommand[15] = '\0'; runDancePose(); }
        else if(strcmp(command_buffer, "rn sw") == 0) { strncpy(currentCommand, "swim", 15); currentCommand[15] = '\0'; runSwimPose(); }
        else if(strcmp(command_buffer, "rn pt") == 0) { strncpy(currentCommand, "point", 15); currentCommand[15] = '\0'; runPointPose(); }
        else if(strcmp(command_buffer, "rn pu") == 0) { strncpy(currentCommand, "pushup", 15); currentCommand[15] = '\0'; runPushupPose(); }
        else if(strcmp(command_buffer, "rn bw") == 0) { strncpy(currentCommand, "bow", 15); currentCommand[15] = '\0'; runBowPose(); }
        else if(strcmp(command_buffer, "rn ct") == 0) { strncpy(currentCommand, "cute", 15); currentCommand[15] = '\0'; runCutePose(); }
        else if(strcmp(command_buffer, "rn fk") == 0) { strncpy(currentCommand, "freaky", 15); currentCommand[15] = '\0'; runFreakyPose(); }
        else if(strcmp(command_buffer, "rn wm") == 0) { strncpy(currentCommand, "worm", 15); currentCommand[15] = '\0'; runWormPose(); }
        else if(strcmp(command_buffer, "rn sk") == 0) { strncpy(currentCommand, "shake", 15); currentCommand[15] = '\0'; runShakePose(); }
        else if(strcmp(command_buffer, "rn sg") == 0) { strncpy(currentCommand, "shrug", 15); currentCommand[15] = '\0'; runShrugPose(); }
        else if(strcmp(command_buffer, "rn dd") == 0) { strncpy(currentCommand, "dead", 15); currentCommand[15] = '\0'; runDeadPose(); }
        else if(strcmp(command_buffer, "rn cb") == 0) { strncpy(currentCommand, "crab", 15); currentCommand[15] = '\0'; runCrabPose(); }
        else if(strcmp(command_buffer, "rn rfk") == 0) { strncpy(currentCommand, "kick", 15); currentCommand[15] = '\0'; runRightFrontKickPose(); resetMovementTimer(); }
        else if (strcmp(command_buffer, "subtrim") == 0) {
          Serial.println("Subtrim values:");
          for (int i = 0; i < 8; i++) {
            Serial.print("Motor "); Serial.print(i); Serial.print(": ");
            if (servoSubtrim[i] >= 0) Serial.print("+");
            Serial.println(servoSubtrim[i]);
          }
        }
        else if (strcmp(command_buffer, "subtrim save") == 0) {
          Serial.println("Copy and paste this into your code:");
          Serial.print("int8_t servoSubtrim[8] = {");
          for (int i = 0; i < 8; i++) {
            Serial.print(servoSubtrim[i]);
            if (i < 7) Serial.print(", ");
          }
          Serial.println("};");
        }
        else if (strcmp(command_buffer, "subtrim reset") == 0) {
          eraseSubtrim();
        }
        else if (strncmp(command_buffer, "subtrim ", 8) == 0) {
          int trimMotor, trimValue;
          if (sscanf(command_buffer + 8, "%d %d", &trimMotor, &trimValue) == 2) {
            if (trimMotor >= 0 && trimMotor < 8) {
              servoSubtrim[trimMotor] = constrain(trimValue, -90, 90);
              saveSubtrim(trimMotor);
              Serial.print("Motor "); Serial.print(trimMotor); Serial.print(" subtrim set to ");
              if (servoSubtrim[trimMotor] >= 0) Serial.print("+");
              Serial.println(servoSubtrim[trimMotor]);
            } else {
              Serial.println("Invalid motor number (0-7)");
            }
          } else {
            Serial.println("Usage: subtrim <motor 0-7> <value -90 to 90>");
          }
        }
        else if (strncmp(command_buffer, "all ", 4) == 0) {
             if (sscanf(command_buffer + 4, "%d", &angle) == 1) {
                 for (int i = 0; i < 8; i++) setServoAngle(i, angle);
                 Serial.print("All servos set to "); Serial.println(angle);
             }
        }
        else if (sscanf(command_buffer, "%d %d", &motorNum, &angle) == 2) {
             if (motorNum >= 0 && motorNum < 8) {
                 setServoAngle(motorNum, angle);
                 Serial.print("Servo "); Serial.print(motorNum); Serial.print(" set to "); Serial.println(angle);
             } else {
                 Serial.println("Invalid motor number (0-7)");
             }
        }
        buffer_pos = 0;
      }
    } else if (buffer_pos < sizeof(command_buffer) - 1) {
      command_buffer[buffer_pos++] = c;
    }
  }
}

// Function to update the robot's face
void updateFaceBitmap(const unsigned char* bitmap) {
  display.clearDisplay();
  display.drawBitmap(0, 0, bitmap, 128, 64, SSD1306_WHITE);
  display.display();
}

uint8_t countFrames(const unsigned char* const* frames, uint8_t maxFrames) {
  if (frames == nullptr || frames[0] == nullptr) return 0;
  uint8_t count = 0;
  for (uint8_t i = 0; i < maxFrames; i++) {
    if (frames[i] == nullptr) break;
    count++;
  }
  return count;
}

void setFace(const char* faceName) {
  if (strcmp(faceName, currentFaceName) == 0 && currentFaceFrames != nullptr) return;

  currentFaceName = faceName;
  currentFaceFrameIndex = 0;
  lastFaceFrameMs = 0;
  faceFrameDirection = 1;
  faceAnimFinished = false;
  currentFaceFps = getFaceFpsForName(faceName);

  currentFaceFrames = face_defualt_frames;
  currentFaceFrameCount = countFrames(face_defualt_frames, MAX_FACE_FRAMES);

  for (size_t i = 0; i < (sizeof(faceEntries) / sizeof(faceEntries[0])); i++) {
    if (strcasecmp(faceName, faceEntries[i].name) == 0) {
      currentFaceFrames = faceEntries[i].frames;
      currentFaceFrameCount = countFrames(faceEntries[i].frames, faceEntries[i].maxFrames);
      break;
    }
  }

  if (currentFaceFrameCount == 0) {
    currentFaceFrames = face_defualt_frames;
    currentFaceFrameCount = countFrames(face_defualt_frames, MAX_FACE_FRAMES);
    currentFaceName = "default";
    currentFaceFps = getFaceFpsForName(currentFaceName);
  }

  if (currentFaceFrameCount > 0 && currentFaceFrames[0] != nullptr) {
    updateFaceBitmap(currentFaceFrames[0]);
  }
}

void setFaceMode(FaceAnimMode mode) {
  currentFaceMode = mode;
  faceFrameDirection = 1;
  faceAnimFinished = false;
}

void setFaceWithMode(const char* faceName, FaceAnimMode mode) {
  setFaceMode(mode);
  setFace(faceName);
}

int getFaceFpsForName(const char* faceName) {
  for (size_t i = 0; i < (sizeof(faceFpsEntries) / sizeof(faceFpsEntries[0])); i++) {
    if (strcasecmp(faceName, faceFpsEntries[i].name) == 0) {
      return faceFpsEntries[i].fps;
    }
  }
  return faceFps;
}

void updateAnimatedFace() {
  if (currentFaceFrames == nullptr || currentFaceFrameCount <= 1) return;
  if (currentFaceMode == FACE_ANIM_ONCE && faceAnimFinished) return;

  unsigned long now = millis();
  int fps = max(1, (currentFaceFps > 0 ? currentFaceFps : faceFps));
  unsigned long interval = 1000UL / fps;
  if (now - lastFaceFrameMs >= interval) {
    lastFaceFrameMs = now;
    if (currentFaceMode == FACE_ANIM_LOOP) {
      currentFaceFrameIndex = (currentFaceFrameIndex + 1) % currentFaceFrameCount;
    } else if (currentFaceMode == FACE_ANIM_ONCE) {
      if (currentFaceFrameIndex + 1 >= currentFaceFrameCount) {
        currentFaceFrameIndex = currentFaceFrameCount - 1;
        faceAnimFinished = true;
      } else {
        currentFaceFrameIndex++;
      }
    } else {
      if (faceFrameDirection > 0) {
        if (currentFaceFrameIndex + 1 >= currentFaceFrameCount) {
          faceFrameDirection = -1;
          if (currentFaceFrameIndex > 0) currentFaceFrameIndex--;
        } else {
          currentFaceFrameIndex++;
        }
      } else {
        if (currentFaceFrameIndex == 0) {
          faceFrameDirection = 1;
          if (currentFaceFrameCount > 1) currentFaceFrameIndex++;
        } else {
          currentFaceFrameIndex--;
        }
      }
    }
    updateFaceBitmap(currentFaceFrames[currentFaceFrameIndex]);
  }
}

void delayWithFace(unsigned long ms) {
  unsigned long start = millis();
  while (millis() - start < ms) {
    updateAnimatedFace();
    server.handleClient();
    dnsServer.processNextRequest();
    delay(5);
  }
}

void scheduleNextIdleBlink(unsigned long minMs, unsigned long maxMs) {
  unsigned long now = millis();
  unsigned long interval = (unsigned long)random(minMs, maxMs);
  nextIdleBlinkMs = now + interval;
}

void enterIdle() {
  idleActive = true;
  idleBlinkActive = false;
  idleBlinkRepeatsLeft = 0;
  setFaceWithMode("idle", FACE_ANIM_BOOMERANG);
  scheduleNextIdleBlink(3000, 7000);
}

void exitIdle() {
  idleActive = false;
  idleBlinkActive = false;
}

void updateIdleBlink() {
  if (!idleActive) return;

  if (!idleBlinkActive) {
    if (millis() >= nextIdleBlinkMs) {
      idleBlinkActive = true;
      if (idleBlinkRepeatsLeft == 0 && random(0, 100) < 30) {
        idleBlinkRepeatsLeft = 1; // double blink
      }
      setFaceWithMode("idle_blink", FACE_ANIM_ONCE);
    }
    return;
  }

  if (currentFaceMode == FACE_ANIM_ONCE && faceAnimFinished) {
    idleBlinkActive = false;
    setFaceWithMode("idle", FACE_ANIM_BOOMERANG);
    if (idleBlinkRepeatsLeft > 0) {
      idleBlinkRepeatsLeft--;
      scheduleNextIdleBlink(120, 220);
    } else {
      scheduleNextIdleBlink(3000, 7000);
    }
  }
}

// ====== HELPERS ======
void saveSubtrim(uint8_t motor) {
  if (motor < 8) {
    char key[8];
    snprintf(key, sizeof(key), "trim%d", motor);
    preferences.putChar(key, servoSubtrim[motor]);
  }
}

void eraseSubtrim() {
  preferences.clear();
  for (int i = 0; i < 8; i++) servoSubtrim[i] = 0;
  Serial.println("All subtrim values erased and reset to 0");
}

void setServoAngle(uint8_t channel, int angle) { 
  if (channel < 8) {
    int adjustedAngle = constrain(angle + servoSubtrim[channel], 0, 180);
    servos[channel].write(adjustedAngle);
    delayWithFace(motorCurrentDelay);
  }
}

bool pressingCheck(const char* cmd, int ms) {
  unsigned long start = millis();
  while (millis() - start < ms) {
    server.handleClient();
    dnsServer.processNextRequest();
    updateAnimatedFace();
    if (strcmp(currentCommand, cmd) != 0) {
      runStandPose(1);
      return false;
    }
    yield();
  }
  return true;
}

void recordInput() {
  lastInputTime = millis();
  if (!firstInputReceived) {
    firstInputReceived = true;
    showingWifiInfo = false;
  }
}

void checkWiFiConnection() {
  if (!ENABLE_NETWORK_MODE || strlen(NETWORK_SSID) == 0) return;

  unsigned long now = millis();
  if (now - lastWifiCheck < WIFI_RECONNECT_INTERVAL) return;
  lastWifiCheck = now;

  // 断开检测
  if (WiFi.status() != WL_CONNECTED && networkConnected) {
    Serial.println("WiFi disconnected, will retry...");
    networkConnected = false;
    wifiReconnectStart = now;  // 记录断线时间
    return;
  }

  // 尝试重连（非阻塞，每次 loop 只尝试一次）
  if (!networkConnected && strlen(NETWORK_SSID) > 0) {
    if (WiFi.status() == WL_CONNECTED) {
      networkConnected = true;
      networkIP = WiFi.localIP();
      Serial.print("WiFi reconnected! IP: ");
      Serial.println(networkIP);
      wifiReconnectStart = 0;
      return;
    }
    // 每次 loop 尝试一次 reconnect（不等待结果）
    WiFi.reconnect();
    // 断线超过 5 分钟则停止重试，避免一直打印日志
    if (wifiReconnectStart > 0 && now - wifiReconnectStart > 300000) {
      Serial.println("WiFi reconnect timeout, giving up");
      wifiReconnectStart = 0;
    }
  }
}

void checkMovementTimeout() {
  if (currentCommand[0] != '\0' && movementStartTime == 0) {
    movementStartTime = millis();
  }

  if (movementStartTime > 0 && millis() - movementStartTime > MOVEMENT_TIMEOUT) {
    Serial.println("Movement timeout, stopping...");
    currentCommand[0] = '\0';
    movementStartTime = 0;
    runStandPose(1);
  }
}

void resetMovementTimer() {
  movementStartTime = 0;
}

void updateWifiInfoScroll() {
  // Don't show WiFi info if first input has been received
  if (firstInputReceived) {
    if (showingWifiInfo) {
      showingWifiInfo = false;
      // Restore the current face
      if (currentFaceFrames != nullptr && currentFaceFrameCount > 0) {
        updateFaceBitmap(currentFaceFrames[currentFaceFrameIndex]);
      }
    }
    return;
  }
  
  unsigned long now = millis();
  
  // Check if 30 seconds have passed without input
  if (!showingWifiInfo && (now - lastInputTime >= 30000)) {
    showingWifiInfo = true;
    wifiScrollPos = 0;
    lastWifiScrollMs = now;
  }
  
  if (!showingWifiInfo) return;
  
  // Update scroll every 150ms
  if (now - lastWifiScrollMs >= 150) {
    lastWifiScrollMs = now;
    
    // Clear and redraw with current face in background
    display.clearDisplay();
    
    // Draw the face bitmap in the background
    if (currentFaceFrames != nullptr && currentFaceFrameCount > 0) {
      display.drawBitmap(0, 0, currentFaceFrames[currentFaceFrameIndex], 128, 64, SSD1306_WHITE);
    }
    
    // Draw black bar for text background on top row
    display.fillRect(0, 0, 128, 10, SSD1306_BLACK);
    
    // Draw scrolling text
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setCursor(-wifiScrollPos, 1);
    display.print(wifiInfoText);
    display.setTextWrap(true);
    
    display.display();
    
    // Advance scroll position
    wifiScrollPos += 2;
    if (wifiScrollPos >= (int)(strlen(wifiInfoText) * 6)) {
      wifiScrollPos = 0;
    }
  }
}
