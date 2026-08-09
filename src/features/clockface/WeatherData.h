// WeatherData.h — runtime (volatile) weather snapshot for the clock face.
#pragma once
#include <Arduino.h>

// Coarse sky condition, collapsed from the WMO weather code the API returns.
// The renderer draws one small vector icon per bucket — no bitmap assets.
enum WxKind : uint8_t {
  WX_CLEAR = 0,
  WX_PARTLY,
  WX_CLOUD,
  WX_FOG,
  WX_DRIZZLE,
  WX_RAIN,
  WX_SNOW,
  WX_STORM,
  WX_UNKNOWN,
};

struct WeatherData {
  float    tempNow;      // current temperature, in the configured unit
  float    tempMax;      // today's high
  float    tempMin;      // today's low
  int      humidity;     // relative humidity %, -1 when the source omits it
  uint8_t  kind;         // WxKind
  bool     isDay;        // drives sun vs moon on the clear/partly icons

  bool     valid;
  bool     error;
  uint32_t lastOkMs;

  void clear() {
    tempNow = tempMax = tempMin = 0;
    humidity = -1;
    kind = WX_UNKNOWN;
    isDay = true;
    valid = false;
    error = false;
    lastOkMs = 0;
  }
};

// Short condition word for the stock-style label box (<=7 chars keeps it inside).
static inline const char* wxLabel(uint8_t kind) {
  switch (kind) {
    case WX_CLEAR:   return "Clear";
    case WX_PARTLY:  return "Partly";
    case WX_CLOUD:   return "Cloudy";
    case WX_FOG:     return "Fog";
    case WX_DRIZZLE: return "Drizzle";
    case WX_RAIN:    return "Rain";
    case WX_SNOW:    return "Snow";
    case WX_STORM:   return "Storm";
    default:         return "--";
  }
}

// WMO 4677 code -> bucket. Codes are grouped, so ranges do the job.
static inline uint8_t wxKindFromCode(int code) {
  if (code == 0) return WX_CLEAR;
  if (code == 1 || code == 2) return WX_PARTLY;
  if (code == 3) return WX_CLOUD;
  if (code == 45 || code == 48) return WX_FOG;
  if (code >= 51 && code <= 57) return WX_DRIZZLE;
  if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return WX_RAIN;
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return WX_SNOW;
  if (code >= 95 && code <= 99) return WX_STORM;
  return WX_UNKNOWN;
}
