// WeatherClient.h — current conditions for the clock face.
//
// Two sources, picked in the web UI (mirrors the radar feature):
//   direct  — the device fetches api.open-meteo.com itself (no API key)
//   webhook — a LAN proxy returns the same JSON shape (robust on the ESP8266,
//             which is tight on RAM for a modern TLS handshake)
#pragma once
#include <Arduino.h>
#include "Settings.h"
#include "WeatherData.h"

void               weatherInit(const Settings& s);
void               weatherService(const Settings& s);
void               weatherForceRefresh();
const WeatherData& weatherGet();

// Last-attempt diagnostics, surfaced in /api/status. The device has no exposed
// UART, so without this a failing fetch is invisible: the screen can only say
// "weather n/a" and there is nothing to read back.
int         weatherLastCode();     // HTTPClient result (<0 = client/TLS error), 0 = never tried
const char* weatherLastStage();    // where it stopped: "heap", "begin", "http", "parse", "ok"
uint32_t    weatherLastTryMs();    // millis() of the last attempt
