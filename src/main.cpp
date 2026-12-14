#include <Arduino.h>
#include <LittleFS.h>
#include <PubSubClient.h>
#include <WiFi.h>

#include "config.h"
#include "NodeStatus.h"

#if ENABLE_SERIAL_DEBUG
#define DEBUG_PRINTLN(...) Serial.println(__VA_ARGS__)
#define DEBUG_PRINTF(...) Serial.printf(__VA_ARGS__)
#else
#define DEBUG_PRINTLN(...) ((void)0)
#define DEBUG_PRINTF(...) ((void)0)
#endif

struct Input {
  uint8_t pin;
  const char *highTopic;
  const char *highPayload;
  const char *lowTopic;
  const char *lowPayload;
  bool retain;
  int stableState;
  int lastReading;
  unsigned long lastChange;
  bool pending;
};

Input inputs[] = {
    {INPUT_1_PIN, INPUT_1_HIGH_TOPIC, INPUT_1_HIGH_PAYLOAD, INPUT_1_LOW_TOPIC, INPUT_1_LOW_PAYLOAD, INPUT_1_RETAIN},
    {INPUT_2_PIN, INPUT_2_HIGH_TOPIC, INPUT_2_HIGH_PAYLOAD, INPUT_2_LOW_TOPIC, INPUT_2_LOW_PAYLOAD, INPUT_2_RETAIN},
};

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
String host, ssid, password;
bool configured = false;
unsigned long lastWifiAttempt = 0;
unsigned long lastMqttAttempt = 0;
#if ENABLE_SERIAL_DEBUG
unsigned long lastWifiDiagnostic = 0;
#endif
wl_status_t lastWifiStatus = WL_DISCONNECTED;

// Node status: 0 = not configured, 1 = connecting, 2 = running
// Node error: 0 = none, 1 = missing config, 2 = LittleFS, 3 = Wi-Fi setup
int nodeError = 0;
int getUpTimeMinutes() { return static_cast<int>(millis() / 60000UL); }
int getRssi() { return WiFi.RSSI(); }
int getNodeStatus() { return configured ? (mqtt.connected() ? 2 : 1) : 0; }
int getNodeError() { return nodeError; }

NodeStatus nodeStatus("node2C", "node2C-status", IPAddress(192, 168, 0, 2));

#if ENABLE_SERIAL_DEBUG
void onWifiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  switch (event) {
    case ARDUINO_EVENT_WIFI_STA_CONNECTED:
      Serial.printf("[%lu ms] Wi-Fi associated; waiting for IP\n", millis());
      break;
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
      Serial.printf("[%lu ms] Wi-Fi obtained an IP address\n", millis());
      break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED: {
      const uint8_t reason = info.wifi_sta_disconnected.reason;
      Serial.printf("[%lu ms] Wi-Fi disconnected: reason %u (%s)\n", millis(),
                    static_cast<unsigned int>(reason),
                    WiFi.disconnectReasonName(static_cast<wifi_err_reason_t>(reason)));
      break;
    }
    default:
      break;
  }
}
#endif

bool readSetting(const char *path, String &value) {
  File file = LittleFS.open(path, "r");
  if (!file) {
    DEBUG_PRINTF("Missing configuration file: %s\n", path);
    return false;
  }
  value = file.readString();
  while (value.endsWith("\n") || value.endsWith("\r")) {
    value.remove(value.length() - 1);
  }
  return true;
}

void setup() {
#if ENABLE_SERIAL_DEBUG
  Serial.begin(115200);
  while (!Serial); // Wait for serial to be ready
#endif
  delay(1000);
  DEBUG_PRINTLN("Starting setup...");
  pinMode(WIFI_LED_PIN, OUTPUT);
  digitalWrite(WIFI_LED_PIN, WIFI_LED_OFF);

  for (Input &input : inputs) {
    pinMode(input.pin, INPUT_PULLUP);
    input.stableState = input.lastReading = digitalRead(input.pin);
    input.lastChange = millis();
    input.pending = true;
  }
  if (!LittleFS.begin()) {
    DEBUG_PRINTLN("Could not mount LittleFS");
    nodeError = 2;
    return;
  }
  bool haveHost = readSetting("/host.txt", host);
  bool haveSsid = readSetting("/ssid.txt", ssid);
  bool havePassword = readSetting("/pass.txt", password);
  if (!haveHost || !haveSsid || !havePassword || host.isEmpty() || ssid.isEmpty()) {
    DEBUG_PRINTLN("Configure host.txt, ssid.txt and pass.txt in LittleFS");
    nodeError = 1;
    return;
  }

#if ENABLE_SERIAL_DEBUG
  WiFi.onEvent(onWifiEvent);
#endif
  if (!WiFi.mode(WIFI_STA) || !(WiFi.waitStatusBits(STA_STARTED_BIT, 5000) & STA_STARTED_BIT)) {
    DEBUG_PRINTLN("Could not start Wi-Fi station");
    nodeError = 3;
    return;
  }
  if (!WiFi.setTxPower(WIFI_TX_POWER)) {
    DEBUG_PRINTLN("Could not set Wi-Fi transmit power");
    return;
  }
  DEBUG_PRINTF("Wi-Fi max TX power requested: %.2f dBm\n", WIFI_TX_POWER / 4.0);
  if (!WiFi.setHostname(host.c_str())) {
    DEBUG_PRINTLN("Invalid Wi-Fi hostname");
    return;
  }
  mqtt.setServer(IPAddress(192, 168, 0, 2), 1883);
  nodeStatus.onUpTime(getUpTimeMinutes);
  nodeStatus.onRSSI(getRssi);
  nodeStatus.onStatus(getNodeStatus);
  nodeStatus.onError(getNodeError);
  configured = true;
  DEBUG_PRINTF("[%lu ms] Starting Wi-Fi connection\n", millis());
  wl_status_t initialStatus = WiFi.begin(ssid.c_str(), password.c_str());
  DEBUG_PRINTF("Wi-Fi.begin immediate status: %d\n", static_cast<int>(initialStatus));
  (void)initialStatus;
  lastWifiAttempt = millis();
  DEBUG_PRINTLN("Setup complete");
}

void loop() {
  const unsigned long now = millis();
  for (Input &input : inputs) {
    int reading = digitalRead(input.pin);
    if (reading != input.lastReading) {
      input.lastReading = reading;
      input.lastChange = now;
    }
    if (reading != input.stableState && now - input.lastChange >= DEBOUNCE_MS) {
      input.stableState = reading;
      input.pending = true;
    }
  }

  wl_status_t wifiStatus = configured ? WiFi.status() : WL_DISCONNECTED;
  bool wifiConnected = configured && wifiStatus == WL_CONNECTED;
  digitalWrite(WIFI_LED_PIN, wifiConnected ? WIFI_LED_ON : WIFI_LED_OFF);
  if (!configured) {
    return;
  }
  if (wifiStatus == WL_IDLE_STATUS && lastWifiStatus != WL_IDLE_STATUS) {
    lastWifiAttempt = now;
  }
  lastWifiStatus = wifiStatus;
#if ENABLE_SERIAL_DEBUG
  if (now - lastWifiDiagnostic >= 5000) {
    lastWifiDiagnostic = now;
    if (wifiConnected) {
      Serial.printf("Wi-Fi RSSI: %ld dBm, channel: %ld\n",
                    static_cast<long>(WiFi.RSSI()), static_cast<long>(WiFi.channel()));
    } else {
      Serial.printf("Wi-Fi not connected (status %d); RSSI and channel unavailable\n",
                    static_cast<int>(wifiStatus));
    }
  }
#endif
  if (!wifiConnected) {
    if (now - lastWifiAttempt >= 10000) {
      DEBUG_PRINTF("[%lu ms] Restarting Wi-Fi connection attempt\n", millis());
      WiFi.disconnect();
      wl_status_t retryStatus = WiFi.begin(ssid.c_str(), password.c_str());
      DEBUG_PRINTF("Wi-Fi.begin immediate status: %d\n", static_cast<int>(retryStatus));
      (void)retryStatus;
      lastWifiAttempt = now;
    }
    return;
  }

  nodeStatus.loop();
  if (!mqtt.connected()) {
    if (now - lastMqttAttempt < 5000) {
      return;
    }
    lastMqttAttempt = now;
    if (!mqtt.connect(host.c_str())) {
      return;
    }
    for (Input &input : inputs) {
      input.pending = true;
    }
  }
  mqtt.loop();
  for (Input &input : inputs) {
    if (input.pending) {
      const bool high = input.stableState == HIGH;
      if (mqtt.publish(high ? input.highTopic : input.lowTopic,
                       high ? input.highPayload : input.lowPayload, input.retain)) {
        input.pending = false;
      }
    }
  }
}