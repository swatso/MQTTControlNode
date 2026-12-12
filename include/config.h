#pragma once

#ifndef ENABLE_SERIAL_DEBUG
#define ENABLE_SERIAL_DEBUG 0
#endif

#define INPUT_1_PIN 0
#define INPUT_2_PIN 1

#define INPUT_1_HIGH_TOPIC "node2B/KeepAlive"
#define INPUT_1_HIGH_PAYLOAD "F"
#define INPUT_1_LOW_TOPIC "node2B/KeepAlive"
#define INPUT_1_LOW_PAYLOAD "T"
#define INPUT_1_RETAIN false
#define INPUT_2_HIGH_TOPIC "node2B/Attach"
#define INPUT_2_HIGH_PAYLOAD "F"
#define INPUT_2_LOW_TOPIC "node2B/Attach"
#define INPUT_2_LOW_PAYLOAD "T"
#define INPUT_2_RETAIN true

#define WIFI_LED_PIN 8
#define WIFI_LED_ON LOW
#define WIFI_LED_OFF HIGH
#define WIFI_TX_POWER WIFI_POWER_7dBm
#define DEBOUNCE_MS 50
