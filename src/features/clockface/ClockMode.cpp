#include "ClockMode.h"
#include <Arduino_GFX_Library.h>
#include <math.h>
#include "Gfx.h"
#include "Clock.h"
#include "Net.h"
#include "WeatherClient.h"

ClockFaceMode g_clockMode;

// Palette lifted (by eye) from the stock GeekMagic weather face: amber accent,
// bright green for the weekday + country badge, white body text on black.
// The stock firmware is a binary-only distribution with no source or licence,
// so nothing here is copied from it — the layout is reproduced, not extracted.
#define C_AMBER  0xFD20
#define C_LGREEN 0x87E0
#define C_DIMW   0x8410
#define C_BARBG  0x2124
#define C_TBLUE  0x2C9F
#define C_SUN    0xFD20
#define C_MOON   0xC618
#define C_CLOUD  0xAD75
#define C_RAIN   0x449F
#define C_SNOW   0xDFFF
#define C_BOLT   0xFFE0

// Stock-face bands (240x240).
#define Y_CITY    6
#define Y_IP     32
#define Y_TIME   58
#define Y_DATE  118
#define Y_TEMP  148
#define Y_HUM   178
#define TIME_SZ   6     // 6x8 font x6 => 36 px per char, "HH:MM" = 180 px
#define RIGHT_X 188     // condition box + seconds column

static const char* const WDAY[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

// ---- weather icons: drawn, not stored --------------------------------------
static void iconSun(Arduino_GFX* g, int cx, int cy, int r, uint16_t col) {
  g->fillCircle(cx, cy, r, col);
  for (int i = 0; i < 8; i++) {
    float a = (float)i * (float)(M_PI / 4.0);
    g->drawLine(cx + (int)lroundf(cosf(a) * (r + 3)), cy + (int)lroundf(sinf(a) * (r + 3)),
                cx + (int)lroundf(cosf(a) * (r + 6)), cy + (int)lroundf(sinf(a) * (r + 6)), col);
  }
}

static void iconMoon(Arduino_GFX* g, int cx, int cy, int r, uint16_t col) {
  g->fillCircle(cx, cy, r, col);
  g->fillCircle(cx + r / 2, cy - r / 3, r, C_BLACK);
}

static void iconCloud(Arduino_GFX* g, int cx, int cy, uint16_t col) {
  g->fillCircle(cx - 5, cy + 2, 5, col);
  g->fillCircle(cx + 2, cy - 2, 7, col);
  g->fillCircle(cx + 9, cy + 2, 5, col);
  g->fillRect(cx - 5, cy + 2, 15, 5, col);
}

static void drawWxIcon(Arduino_GFX* g, int cx, int cy, uint8_t kind, bool isDay) {
  switch (kind) {
    case WX_CLEAR:
      isDay ? iconSun(g, cx, cy, 11, C_SUN) : iconMoon(g, cx, cy, 11, C_MOON);
      break;
    case WX_PARTLY:
      isDay ? iconSun(g, cx - 3, cy - 5, 7, C_SUN) : iconMoon(g, cx - 3, cy - 5, 7, C_MOON);
      iconCloud(g, cx + 2, cy + 4, C_CLOUD);
      break;
    case WX_CLOUD: iconCloud(g, cx, cy, C_CLOUD); break;
    case WX_FOG:
      iconCloud(g, cx, cy - 4, C_CLOUD);
      for (int i = 0; i < 3; i++) g->drawFastHLine(cx - 9, cy + 7 + i * 4, 20, C_DIMW);
      break;
    case WX_DRIZZLE:
    case WX_RAIN:
      iconCloud(g, cx, cy - 4, C_CLOUD);
      for (int i = 0; i < 3; i++)
        g->drawLine(cx - 7 + i * 7, cy + 7, cx - 10 + i * 7, cy + 13, C_RAIN);
      break;
    case WX_SNOW:
      iconCloud(g, cx, cy - 4, C_CLOUD);
      for (int i = 0; i < 3; i++) g->fillCircle(cx - 7 + i * 7, cy + 10, 2, C_SNOW);
      break;
    case WX_STORM:
      iconCloud(g, cx, cy - 4, C_CLOUD);
      g->fillTriangle(cx - 2, cy + 6, cx + 4, cy + 6, cx - 1, cy + 14, C_BOLT);
      break;
    default:
      g->drawCircle(cx, cy, 10, C_DIMW);
      break;
  }
}

// Thermometer and droplet glyphs for the two reading rows.
static void iconThermo(Arduino_GFX* g, int x, int y) {
  g->fillRoundRect(x + 4, y, 5, 13, 2, C_WHITE);
  g->fillCircle(x + 6, y + 15, 5, C_RED);
  g->fillRect(x + 5, y + 6, 3, 8, C_RED);
}

static void iconDrop(Arduino_GFX* g, int x, int y) {
  g->fillTriangle(x + 6, y, x + 1, y + 10, x + 11, y + 10, C_LGREEN);
  g->fillCircle(x + 6, y + 12, 6, C_LGREEN);
}

// The stock face pairs each reading with a small filled track.
static void miniBar(Arduino_GFX* g, int x, int y, int w, int h, float frac, uint16_t col) {
  g->fillRoundRect(x, y, w, h, h / 2, C_BARBG);
  int fw = (int)lroundf(w * constrain(frac, 0.0f, 1.0f));
  if (fw >= h)     g->fillRoundRect(x, y, fw, h, h / 2, col);
  else if (fw > 0) g->fillRect(x, y, fw, h, col);
}

// ---- face ------------------------------------------------------------------
// Seconds live in their own column so the per-second repaint never touches the
// big digits (which would flicker on this panel).
static void drawSeconds(Arduino_GFX* g, const struct tm& t, const WeatherSettings& w) {
  const int x = RIGHT_X, y = Y_TIME + 26;
  g->fillRect(x, y, TFT_WIDTH - x, 30, C_BLACK);
  if (w.showSeconds) {
    char sb[4];
    snprintf(sb, sizeof(sb), "%02d", t.tm_sec);
    g->setTextSize(4);
    g->setTextColor(C_WHITE);
    g->setCursor(x, y);
    g->print(sb);
  } else if (!w.format24h) {
    g->setTextSize(3);
    g->setTextColor(C_DIMW);
    g->setCursor(x, y + 4);
    g->print(t.tm_hour < 12 ? "AM" : "PM");
  }
}

static void drawFace(const Settings& s, const struct tm& t, bool haveTime) {
  Arduino_GFX* g = gfxDev();
  if (!g) return;
  const WeatherSettings& w = s.weather;
  const WeatherData& d = weatherGet();
  bool wxOn = w.enabled && !(w.lat == 0.0f && w.lon == 0.0f);

  g->fillScreen(C_BLACK);

  // --- header: city, country badge, condition icon ---
  int x = 8;
  if (w.city.length()) {
    g->setTextSize(2);
    g->setTextColor(C_AMBER);
    g->setCursor(x, Y_CITY + 2);
    g->print(w.city);
    x += gfxTextW(w.city.c_str(), 2) + 10;
  }
  if (w.country.length()) {
    int bw = gfxTextW(w.country.c_str(), 2) + 12;
    g->fillRoundRect(x, Y_CITY, bw, 20, 5, C_LGREEN);
    g->setTextSize(2);
    g->setTextColor(C_BLACK);
    g->setCursor(x + 6, Y_CITY + 2);
    g->print(w.country);
  }
  if (wxOn && d.valid) drawWxIcon(g, 214, Y_CITY + 12, d.kind, d.isDay);

  // --- IP line (the stock face's second row) ---
  if (w.showIp) {
    g->setTextSize(2);
    g->setTextColor(C_WHITE);
    g->setCursor(8, Y_IP);
    g->print(netIP());
  }

  // --- time: hours white, minutes amber, like stock ---
  if (haveTime) {
    int h = t.tm_hour;
    if (!w.format24h) { h = h % 12; if (h == 0) h = 12; }
    char hb[4], mb[4];
    snprintf(hb, sizeof(hb), "%02d", h);
    snprintf(mb, sizeof(mb), "%02d", t.tm_min);

    g->setTextSize(TIME_SZ);
    g->setCursor(6, Y_TIME);
    g->setTextColor(C_WHITE);
    g->print(hb);
    g->print(":");
    g->setTextColor(C_AMBER);
    g->print(mb);
  } else {
    g->setTextSize(TIME_SZ);
    g->setTextColor(C_DIMW);
    g->setCursor(6, Y_TIME);
    g->print("--:--");
  }

  // --- condition label box + seconds, right column ---
  if (wxOn && d.valid) {
    const char* lbl = wxLabel(d.kind);
    int bw = gfxTextW(lbl, 1) + 8;
    if (bw > TFT_WIDTH - RIGHT_X) bw = TFT_WIDTH - RIGHT_X;
    g->fillRoundRect(RIGHT_X, Y_TIME, bw, 16, 3, C_WHITE);
    g->setTextSize(1);
    g->setTextColor(C_BLACK);
    g->setCursor(RIGHT_X + 4, Y_TIME + 5);
    g->print(lbl);
  }
  if (haveTime) drawSeconds(g, t, w);

  // --- date + weekday ---
  if (w.showDate && haveTime) {
    char db[16];
    snprintf(db, sizeof(db), "%02d/%02d/%04d", t.tm_mday, t.tm_mon + 1, t.tm_year + 1900);
    g->setTextSize(2);
    g->setTextColor(C_WHITE);
    g->setCursor(8, Y_DATE);
    g->print(db);
    g->setTextColor(C_LGREEN);
    g->setCursor(8 + gfxTextW(db, 2) + 10, Y_DATE);
    g->print(WDAY[t.tm_wday % 7]);
  }

  if (!w.enabled) return;
  if (!wxOn) {
    g->setTextSize(2);
    g->setTextColor(C_DIMW);
    g->setCursor(8, Y_TEMP);
    g->print("set location");
    return;
  }
  if (!d.valid) {
    g->setTextSize(2);
    g->setTextColor(C_DIMW);
    g->setCursor(8, Y_TEMP);
    g->print(d.error ? "weather n/a" : "weather...");
    return;
  }

  // --- temperature row: glyph, track, value ---
  iconThermo(g, 8, Y_TEMP);
  // Track spans a plausible ambient range so the fill actually moves:
  // -10..40 C, or 14..104 F.
  float lo = w.unitsF ? 14.0f : -10.0f, hi = w.unitsF ? 104.0f : 40.0f;
  miniBar(g, 34, Y_TEMP + 5, 56, 10, (d.tempNow - lo) / (hi - lo), C_TBLUE);
  char tb[12];
  snprintf(tb, sizeof(tb), "%d%c", (int)lroundf(d.tempNow), w.unitsF ? 'F' : 'C');
  g->setTextSize(2);
  g->setTextColor(C_WHITE);
  g->setCursor(100, Y_TEMP + 2);
  g->print(tb);

  // --- humidity row ---
  if (w.showHumidity && d.humidity >= 0) {
    iconDrop(g, 8, Y_HUM);
    miniBar(g, 34, Y_HUM + 5, 56, 10, d.humidity / 100.0f, C_LGREEN);
    char hb2[8];
    snprintf(hb2, sizeof(hb2), "%d%%", d.humidity);
    g->setTextSize(2);
    g->setTextColor(C_WHITE);
    g->setCursor(100, Y_HUM + 2);
    g->print(hb2);
  }

  // --- the little doodle the stock face parks in the corner ---
  g->drawCircle(212, Y_HUM + 6, 9, C_DIMW);
  g->fillCircle(216, Y_HUM + 2, 8, C_BLACK);
  g->fillCircle(228, Y_HUM - 8, 1, C_WHITE);
  g->fillCircle(204, Y_HUM - 6, 1, C_WHITE);
  g->fillCircle(232, Y_HUM + 12, 1, C_WHITE);
}

// ---- DisplayMode -----------------------------------------------------------
void ClockFaceMode::begin(const Settings& s) {
  weatherInit(s);
  lastMin_ = lastSec_ = -1;
  wxRendered_ = 0xFFFFFFFF;
  needRender_ = true;
}

void ClockFaceMode::invalidate(const Settings& s) {
  lastMin_ = lastSec_ = -1;
  wxRendered_ = 0xFFFFFFFF;
  needRender_ = true;
  weatherInit(s);
  weatherForceRefresh();
}

void ClockFaceMode::service(const Settings& s) {
  if (s.weather.enabled && !(s.weather.lat == 0.0f && s.weather.lon == 0.0f))
    weatherService(s);

  struct tm t;
  bool haveTime = clockNow(t);

  const WeatherData& d = weatherGet();
  bool wxChanged = d.valid && d.lastOkMs != wxRendered_;
  bool minChanged = haveTime && t.tm_min != lastMin_;

  if (needRender_ || wxChanged || minChanged || (!haveTime && lastMin_ != -1)) {
    drawFace(s, t, haveTime);
    needRender_ = false;
    wxRendered_ = d.lastOkMs;
    lastMin_ = haveTime ? t.tm_min : -1;
    lastSec_ = haveTime ? t.tm_sec : -1;
    return;
  }

  // Cheap per-second repaint of just the seconds column.
  if (haveTime && s.weather.showSeconds && t.tm_sec != lastSec_) {
    lastSec_ = t.tm_sec;
    Arduino_GFX* g = gfxDev();
    if (g) drawSeconds(g, t, s.weather);
  }
}
