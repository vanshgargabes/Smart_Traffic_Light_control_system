/*
  Smart Traffic Light Control System
  Board: ESP32 DevKit
  IDE: Arduino IDE

  Features:
  - Four IR vehicle-presence sensors
  - Four sets of Red/Yellow/Green LEDs
  - Round-robin road selection
  - Green -> Yellow -> All-Red sequence
  - Optional Blynk IoT monitoring

  IMPORTANT:
  1. Replace the Blynk and Wi-Fi placeholders below.
  2. Confirm whether your IR sensor output is active LOW or active HIGH.
  3. Use one current-limiting resistor (220-330 ohm) per LED.
  4. Ensure no sensor output connected to an ESP32 GPIO exceeds 3.3V.
  5. This is an educational prototype, not a road-deployment controller.
*/

#define BLYNK_TEMPLATE_ID   "YOUR_TEMPLATE_ID"
#define BLYNK_TEMPLATE_NAME "Smart Traffic System"
#define BLYNK_AUTH_TOKEN    "YOUR_AUTH_TOKEN"

#include <WiFi.h>
#include <BlynkSimpleEsp32.h>

char ssid[] = "YOUR_WIFI_NAME";
char pass[] = "YOUR_WIFI_PASSWORD";

// IR sensor pins: Road 1 to Road 4
const int sensorPins[4] = {32, 33, 34, 35};

// LED pins for each road: Red, Yellow, Green
const int redPins[4]    = {13, 17, 21, 25};
const int yellowPins[4] = {14, 18, 22, 26};
const int greenPins[4]  = {16, 19, 23, 27};

// Set to HIGH if your IR sensor output goes HIGH when a vehicle is detected.
const int SENSOR_ACTIVE = LOW;

// Signal timing (milliseconds)
const unsigned long GREEN_TIME   = 8000;
const unsigned long YELLOW_TIME  = 2000;
const unsigned long ALL_RED_TIME = 1000;

bool demand[4] = {false, false, false, false};

enum SignalState {
  ALL_RED,
  GREEN,
  YELLOW
};

SignalState currentState = ALL_RED;

int activeRoad = -1;
int nextRoad = 0;

unsigned long phaseStart = 0;
unsigned long lastWiFiAttempt = 0;
unsigned long lastBlynkAttempt = 0;

BlynkTimer timer;

// Set every road to RED.
void allRed() {
  for (int i = 0; i < 4; i++) {
    digitalWrite(redPins[i], HIGH);
    digitalWrite(yellowPins[i], LOW);
    digitalWrite(greenPins[i], LOW);
  }
}

// Read the four IR sensors.
void readSensors() {
  for (int i = 0; i < 4; i++) {
    demand[i] = (digitalRead(sensorPins[i]) == SENSOR_ACTIVE);
  }
}

// Select the next road with detected demand, starting at nextRoad.
// If no demand is detected, serve nextRoad as a safe default cycle.
int selectRoad() {
  for (int i = 0; i < 4; i++) {
    int road = (nextRoad + i) % 4;
    if (demand[road]) {
      return road;
    }
  }

  return nextRoad;
}

// Start the GREEN phase for one road. All other roads remain RED.
void startGreen(int road) {
  allRed();

  activeRoad = road;
  digitalWrite(redPins[road], LOW);
  digitalWrite(greenPins[road], HIGH);

  currentState = GREEN;
  phaseStart = millis();

  Serial.print("Road ");
  Serial.print(road + 1);
  Serial.println(" GREEN");
}

// Change the active road from GREEN to YELLOW.
void startYellow() {
  allRed();

  if (activeRoad >= 0 && activeRoad < 4) {
    digitalWrite(redPins[activeRoad], LOW);
    digitalWrite(yellowPins[activeRoad], HIGH);
  }

  currentState = YELLOW;
  phaseStart = millis();

  Serial.print("Road ");
  Serial.print(activeRoad + 1);
  Serial.println(" YELLOW");
}

// Send sensor and signal information to Blynk.
void sendDashboardData() {
  if (!Blynk.connected()) {
    return;
  }

  for (int i = 0; i < 4; i++) {
    Blynk.virtualWrite(V0 + i, demand[i] ? 1 : 0);
  }

  Blynk.virtualWrite(V4, activeRoad + 1);

  String phase = "ALL RED";
  if (currentState == GREEN) {
    phase = "GREEN";
  } else if (currentState == YELLOW) {
    phase = "YELLOW";
  }

  Blynk.virtualWrite(V5, phase);
}

void setup() {
  Serial.begin(115200);

  // Configure sensor inputs and LED outputs.
  for (int i = 0; i < 4; i++) {
    pinMode(sensorPins[i], INPUT);

    pinMode(redPins[i], OUTPUT);
    pinMode(yellowPins[i], OUTPUT);
    pinMode(greenPins[i], OUTPUT);
  }

  // Start in the safe all-red state.
  allRed();
  currentState = ALL_RED;
  phaseStart = millis();

  // Start Wi-Fi connection without waiting for it to complete.
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, pass);

  // Configure Blynk. Local signal control works without cloud access.
  Blynk.config(BLYNK_AUTH_TOKEN);

  timer.setInterval(1000L, readSensors);
  timer.setInterval(2000L, sendDashboardData);

  Serial.println("Smart Traffic Light Controller started.");
}

void loop() {
  unsigned long now = millis();

  // Retry Wi-Fi periodically if disconnected.
  if (WiFi.status() != WL_CONNECTED &&
      now - lastWiFiAttempt >= 10000UL) {
    lastWiFiAttempt = now;
    WiFi.begin(ssid, pass);
  }

  // Retry Blynk connection periodically.
  if (WiFi.status() == WL_CONNECTED) {
    if (!Blynk.connected() &&
        now - lastBlynkAttempt >= 5000UL) {
      lastBlynkAttempt = now;
      Blynk.connect(100);
    }

    if (Blynk.connected()) {
      Blynk.run();
    }
  }

  timer.run();

  // Non-blocking traffic signal state machine.
  switch (currentState) {
    case ALL_RED:
      if (now - phaseStart >= ALL_RED_TIME) {
        readSensors();
        int road = selectRoad();
        startGreen(road);
      }
      break;

    case GREEN:
      if (now - phaseStart >= GREEN_TIME) {
        startYellow();
      }
      break;

    case YELLOW:
      if (now - phaseStart >= YELLOW_TIME) {
        allRed();

        // Next cycle starts after the currently served road.
        nextRoad = (activeRoad + 1) % 4;
        activeRoad = -1;

        currentState = ALL_RED;
        phaseStart = now;

        Serial.println("All roads RED - clearance interval");
      }
      break;
  }
}
