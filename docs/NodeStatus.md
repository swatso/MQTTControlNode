# NodeStatus Overview

`NodeStatus` ([include/NodeStatus.h](../include/NodeStatus.h), [src/NodeStatus.cpp](../src/NodeStatus.cpp)) publishes node health information to MQTT once a minute. It owns its own `WiFiClient`/`PubSubClient` and has no dependency on the rest of the application; Wi-Fi setup is left to the app.

## Topics

Published (non-retained) to `<root>/<parameter>`:

| Parameter | Type  | Meaning                  |
|-----------|-------|--------------------------|
| UpTime    | int   | Uptime in minutes        |
| RSSI      | int   | Wi-Fi signal in dBm      |
| Status    | int   | Node status              |
| Error     | int   | Node error code          |
| Battery   | float | Optional battery level   |

A parameter is only published if a callback is registered for it.

## Usage

```cpp
NodeStatus nodeStatus("track/sensor/node2B", "node2B-status", IPAddress(192, 168, 0, 2));

nodeStatus.onUpTime(getUpTimeMinutes);   // int (*)()
nodeStatus.onRSSI(getRssi);
nodeStatus.onStatus(getNodeStatus);
nodeStatus.onError(getNodeError);

void loop() { nodeStatus.loop(); }       // no-op while Wi-Fi is down
```

## Application wiring ([src/main.cpp](../src/main.cpp))

- Status: 0 = not configured, 1 = connecting, 2 = running (main MQTT connected).
- Error: 0 = none, 1 = missing config files, 2 = LittleFS mount failed, 3 = Wi-Fi start failed.

## Notes

- Values are published on connect and then every 60 s.
- Last Will: MQTT permits only one will per connection, so the "0" will is set on one topic (Status, else the first registered parameter), not on every parameter.
- The root is not length-limited in code; the spec suggests at most 10 characters.
