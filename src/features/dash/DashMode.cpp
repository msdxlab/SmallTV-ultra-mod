#include "DashMode.h"
#include <Arduino_GFX_Library.h>
#include <math.h>
#include "Gfx.h"
#include "Clock.h"
#include "WeatherClient.h"
#include "UsageClient.h"
#include "CodexClient.h"

DashMode g_dashMode;

#define C_AMBER   0xFD20   // clock accent (the minutes, matching the stock face)
#define C_CLAUDE  0xDBAA   // Claude terra-cotta #d97757
#define C_TEAL    0x150F   // Codex teal #10a37f
#define C_LGREEN  0x87E0
#define C_DIMW    0x8410
#define C_BARBG   0x2124
#define C_RULE    0x2124

// Bands. Everything is fixed: no element moves between redraws, so a repaint
// never shifts the layout under you.
#define Y_HEAD     4       // city / country / temp / condition
#define Y_TIME    28       // clock + weather icon
#define Y_SUB     74       // date + weekday + humidity
#define Y_RULE    96
#define Y_CLAUDE 102       // "CLAUDE" label, rows below
#define Y_CODEX  176       // "CODEX" label, row below
#define ROW_H     30
#define TIME_SZ    4       // 6x8 font x4 => 24 px per char, "HH:MM" = 120 px

// Meter row geometry. The reset countdown is the actionable number ("when do I
// get capacity back"), so it gets text size 2; the window label is a constant
// and drops to size 1. The bar gives up the width that costs.
#define LBL_X      6
#define PCT_R     76       // percentage is right-aligned to this x
#define BAR_X     82
#define BAR_W     76
#define RST_X    164

static const char* const WDAY[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

// Short reset form: the dedicated screens have room for "Resets in 2h 05m",
// this one does not.
static void fmtShort(int mins, char* out, size_t n) {
  if (mins <= 0) { strlcpy(out, "now", n); return; }
  int d = mins / 1440, h = (mins % 1440) / 60, m = mins % 60;
  if (d > 0)      snprintf(out, n, "%dd%dh", d, h);
  else if (h > 0) snprintf(out, n, "%dh%02dm", h, m);
  else            snprintf(out, n, "%dm", m);
}

// The bar carries the brand: terra-cotta for Claude, teal for Codex. The one
// exception is a nearly-exhausted window, which goes red — losing that signal
// entirely would make 95% look like 20% at a glance.
static uint16_t barColor(float pct, uint16_t brand) {
  return (pct >= 90) ? C_RED : brand;
}

// One meter line: window label, percentage, track, reset countdown.
static void drawRow(Arduino_GFX* g, int ty, const char* label, float pct, int resetMin,
                    uint16_t brand) {
  g->setTextSize(1);
  g->setTextColor(C_DIMW);
  g->setCursor(LBL_X, ty + 11);
  g->print(label);

  char pc[8];
  snprintf(pc, sizeof(pc), "%d%%", (int)lroundf(constrain(pct, 0.0f, 100.0f)));
  int pw = gfxTextW(pc, 3);
  g->setTextSize(3);
  g->setTextColor(C_WHITE);
  g->setCursor(PCT_R - pw, ty + 3);   // right-aligned so the bar always starts at BAR_X
  g->print(pc);

  const int bh = 10;
  int by = ty + 8;
  g->fillRoundRect(BAR_X, by, BAR_W, bh, bh / 2, C_BARBG);
  int fw = (int)lroundf(BAR_W * constrain(pct, 0.0f, 100.0f) / 100.0f);
  uint16_t col = barColor(pct, brand);
  if (fw >= bh)     g->fillRoundRect(BAR_X, by, fw, bh, bh / 2, col);
  else if (fw > 0)  g->fillRect(BAR_X, by, fw, bh, col);

  char rs[12];
  fmtShort(resetMin, rs, sizeof(rs));
  g->setTextSize(2);
  g->setTextColor(C_WHITE);
  g->setCursor(RST_X, ty + 6);
  g->print(rs);
}

static void drawBrand(Arduino_GFX* g, int y, const char* name, uint16_t col, const char* note) {
  g->setTextSize(1);
  g->setTextColor(col);
  g->setCursor(8, y);
  g->print(name);
  if (note) {
    g->setTextColor(C_DIMW);
    g->setCursor(8 + gfxTextW(name, 1) + 8, y);
    g->print(note);
  }
}

// Small condition glyph — a reduced version of the clock face's icon set, since
// this header has ~28 px to give it.
static void drawMiniIcon(Arduino_GFX* g, int cx, int cy, uint8_t kind, bool isDay) {
  switch (kind) {
    case WX_CLEAR:
      if (isDay) {
        g->fillCircle(cx, cy, 8, C_AMBER);
        for (int i = 0; i < 8; i++) {
          float a = (float)i * (float)(M_PI / 4.0);
          g->drawLine(cx + (int)lroundf(cosf(a) * 10), cy + (int)lroundf(sinf(a) * 10),
                      cx + (int)lroundf(cosf(a) * 13), cy + (int)lroundf(sinf(a) * 13), C_AMBER);
        }
      } else {
        g->fillCircle(cx, cy, 8, 0xC618);
        g->fillCircle(cx + 4, cy - 3, 8, C_BLACK);
      }
      break;
    case WX_PARTLY:
    case WX_CLOUD:
    case WX_FOG:
      g->fillCircle(cx - 5, cy + 2, 5, 0xAD75);
      g->fillCircle(cx + 2, cy - 2, 7, 0xAD75);
      g->fillCircle(cx + 8, cy + 2, 5, 0xAD75);
      g->fillRect(cx - 5, cy + 2, 14, 5, 0xAD75);
      break;
    case WX_DRIZZLE:
    case WX_RAIN:
      g->fillCircle(cx - 4, cy - 2, 5, 0xAD75);
      g->fillCircle(cx + 3, cy - 4, 6, 0xAD75);
      g->fillRect(cx - 4, cy - 4, 8, 5, 0xAD75);
      for (int i = 0; i < 3; i++)
        g->drawLine(cx - 6 + i * 6, cy + 4, cx - 8 + i * 6, cy + 10, 0x449F);
      break;
    case WX_SNOW:
      g->fillCircle(cx, cy - 3, 7, 0xAD75);
      for (int i = 0; i < 3; i++) g->fillCircle(cx - 6 + i * 6, cy + 7, 2, 0xDFFF);
      break;
    case WX_STORM:
      g->fillCircle(cx, cy - 3, 7, 0xAD75);
      g->fillTriangle(cx - 2, cy + 3, cx + 4, cy + 3, cx - 1, cy + 11, C_YELLOW);
      break;
    default:
      break;
  }
}

// ---------------------------------------------------------------------------
// The face is painted in two independent bands so a change on one never blanks
// the other. Each band clears only its own rectangle — a full fillScreen() is
// what the eye reads as a flicker.
static void drawTop(const Settings& s) {
  Arduino_GFX* g = gfxDev();
  if (!g) return;
  const WeatherSettings& w = s.weather;
  const WeatherData& wx = weatherGet();
  bool wxOn = w.enabled && !(w.lat == 0.0f && w.lon == 0.0f) && wx.valid;

  struct tm t;
  bool haveTime = clockNow(t);

  g->fillRect(0, 0, TFT_WIDTH, Y_RULE, C_BLACK);

  // --- header: city + badge (left), temperature + condition (right) ---
  int x = 6;
  if (w.city.length()) {
    g->setTextSize(2);
    g->setTextColor(C_AMBER);
    g->setCursor(x, Y_HEAD + 2);
    g->print(w.city);
    x += gfxTextW(w.city.c_str(), 2) + 8;
  }
  if (w.country.length()) {
    int bw = gfxTextW(w.country.c_str(), 2) + 10;
    g->fillRoundRect(x, Y_HEAD, bw, 20, 5, C_LGREEN);
    g->setTextSize(2);
    g->setTextColor(C_BLACK);
    g->setCursor(x + 5, Y_HEAD + 2);
    g->print(w.country);
  }
  if (wxOn) {
    char tb[10];
    snprintf(tb, sizeof(tb), "%d%c", (int)lroundf(wx.tempNow), w.unitsF ? 'F' : 'C');
    int tw = gfxTextW(tb, 2);
    g->setTextSize(2);
    g->setTextColor(C_WHITE);
    g->setCursor(TFT_WIDTH - 6 - tw, Y_HEAD + 2);
    g->print(tb);

    const char* lbl = wxLabel(wx.kind);
    int lw = gfxTextW(lbl, 1);
    g->setTextSize(1);
    g->setTextColor(C_DIMW);
    g->setCursor(TFT_WIDTH - 6 - tw - 8 - lw, Y_HEAD + 8);
    g->print(lbl);
  }

  // --- time (left) + condition icon (right) ---
  if (haveTime) {
    int h = t.tm_hour;
    if (!w.format24h) { h = h % 12; if (h == 0) h = 12; }
    char hb[4], mb[4];
    snprintf(hb, sizeof(hb), "%02d", h);
    snprintf(mb, sizeof(mb), "%02d", t.tm_min);
    g->setTextSize(TIME_SZ);
    g->setCursor(8, Y_TIME);
    g->setTextColor(C_WHITE);
    g->print(hb);
    g->print(":");
    g->setTextColor(C_AMBER);
    g->print(mb);
    // AM/PM rides along only in 12-hour mode, small, sitting on the digits'
    // baseline so it reads as a suffix rather than a third number.
    if (!w.format24h) {
      g->setTextSize(2);
      g->setTextColor(C_DIMW);
      g->setCursor(8 + gfxTextW("00:00", TIME_SZ) + 6, Y_TIME + TIME_SZ * 8 - 16);
      g->print(t.tm_hour < 12 ? "AM" : "PM");
    }
  } else {
    g->setTextSize(TIME_SZ);
    g->setTextColor(C_DIMW);
    g->setCursor(8, Y_TIME);
    g->print("--:--");
  }
  if (wxOn) drawMiniIcon(g, 202, Y_TIME + 18, wx.kind, wx.isDay);

  // --- date + weekday (left), humidity (right) ---
  if (haveTime) {
    char db[12];
    snprintf(db, sizeof(db), "%02d/%02d", t.tm_mday, t.tm_mon + 1);
    g->setTextSize(2);
    g->setTextColor(C_WHITE);
    g->setCursor(8, Y_SUB);
    g->print(db);
    g->setTextColor(C_LGREEN);
    g->setCursor(8 + gfxTextW(db, 2) + 8, Y_SUB);
    g->print(WDAY[t.tm_wday % 7]);
  }
  if (wxOn && w.showHumidity && wx.humidity >= 0) {
    char hb2[8];
    snprintf(hb2, sizeof(hb2), "%d%%", wx.humidity);
    int hw = gfxTextW(hb2, 2);
    g->setTextSize(2);
    g->setTextColor(C_DIMW);
    g->setCursor(TFT_WIDTH - 6 - hw, Y_SUB);
    g->print(hb2);
  }

}

static void drawMeters(const Settings& s) {
  Arduino_GFX* g = gfxDev();
  if (!g) return;

  g->fillRect(0, Y_RULE, TFT_WIDTH, TFT_HEIGHT - Y_RULE, C_BLACK);
  g->drawFastHLine(6, Y_RULE, TFT_WIDTH - 12, C_RULE);

  // --- Claude half ---
  uint32_t uStale = (uint32_t)s.usage.pollSec * 1000UL * 2UL + USAGE_STALE_GRACE_MS;
  const UsageData& u = usageGet();
  if (usageFresh(uStale)) {
    drawBrand(g, Y_CLAUDE, "CLAUDE", C_CLAUDE, nullptr);
    drawRow(g, Y_CLAUDE + 10, "5h", u.sessionPct, u.sessionResetMin, C_CLAUDE);
    drawRow(g, Y_CLAUDE + 10 + ROW_H + 2, "7d", u.weeklyPct, u.weeklyResetMin, C_CLAUDE);
  } else {
    drawBrand(g, Y_CLAUDE, "CLAUDE", C_CLAUDE, u.error ? "daemon error" : "waiting...");
  }

  // --- Codex half. A plan without a 5-hour window contributes one row, so the
  // layout is the same three lines either way.
  uint32_t cStale = (uint32_t)s.codex.pollSec * 1000UL * 2UL + USAGE_STALE_GRACE_MS;
  const CodexData& c = codexGet();
  if (codexFresh(cStale)) {
    drawBrand(g, Y_CODEX, "CODEX", C_TEAL, c.plan[0] ? c.plan : nullptr);
    if (c.hasSession()) {
      // Both windows present: the weekly row moves up into the spare line.
      drawRow(g, Y_CODEX + 10, "5h", c.sessionPct, c.sessionResetMin, C_TEAL);
      g->setTextSize(1);
      g->setTextColor(C_DIMW);
      g->setCursor(194, Y_CODEX + 4);
      char rs[12];
      fmtShort(c.weeklyResetMin, rs, sizeof(rs));
      g->print(rs);
      // Compact weekly summary on the brand line when space is tight.
      char wb[16];
      snprintf(wb, sizeof(wb), "7d %d%%", (int)lroundf(c.weeklyPct));
      g->setTextSize(1);
      g->setTextColor(C_WHITE);
      g->setCursor(120, Y_CODEX + 4);
      g->print(wb);
    } else {
      drawRow(g, Y_CODEX + 10, "7d", c.weeklyPct, c.weeklyResetMin, C_TEAL);
    }
  } else {
    drawBrand(g, Y_CODEX, "CODEX", C_TEAL, c.error ? "daemon error" : "waiting...");
  }
}

// ---- DisplayMode -----------------------------------------------------------
void DashMode::begin(const Settings& s) {
  weatherInit(s);
  usageInit(s);
  codexInit(s);
  topSig_ = meterSig_ = 0xFFFFFFFF;
  needRender_ = true;
}

// Cheap order-sensitive hash of the values a band actually draws. Two payloads
// carrying the same numbers hash the same, so a re-push repaints nothing.
static inline uint32_t mix(uint32_t h, int32_t v) {
  return (h * 31u) ^ (uint32_t)v;
}

void DashMode::invalidate(const Settings& s) {
  begin(s);
  weatherForceRefresh();
  usageForceRefresh();
  codexForceRefresh();
}

void DashMode::service(const Settings& s) {
  // Pull mode for whichever sources have a URL set; push mode feeds the same
  // globals from the web handlers, so nothing is needed there.
  if (s.usage.usageUrl.length() >= 8) usageService(s);
  if (s.codex.usageUrl.length() >= 8) codexService(s);
  if (s.weather.enabled && !(s.weather.lat == 0.0f && s.weather.lon == 0.0f))
    weatherService(s);

  struct tm t;
  bool haveTime = clockNow(t);
  const UsageData& u = usageGet();
  const CodexData& c = codexGet();
  const WeatherData& wx = weatherGet();

  bool uFresh = usageFresh((uint32_t)s.usage.pollSec * 1000UL * 2UL + USAGE_STALE_GRACE_MS);
  bool cFresh = codexFresh((uint32_t)s.codex.pollSec * 1000UL * 2UL + USAGE_STALE_GRACE_MS);

  // Top band: minute, date, and the weather figures as drawn (rounded).
  uint32_t ts = 2166136261u;
  ts = mix(ts, haveTime ? (t.tm_hour * 60 + t.tm_min) : -1);
  ts = mix(ts, haveTime ? t.tm_yday : -1);
  ts = mix(ts, wx.valid ? (int)lroundf(wx.tempNow) : -999);
  ts = mix(ts, wx.valid ? wx.humidity : -1);
  ts = mix(ts, wx.valid ? (int)wx.kind : -1);
  ts = mix(ts, wx.valid ? (int)wx.isDay : -1);

  // Meter band: the percentages and countdowns exactly as rendered, plus each
  // half's freshness so a daemon dropping out repaints once and then settles.
  uint32_t ms = 2166136261u;
  ms = mix(ms, uFresh ? 1 : 0);
  ms = mix(ms, uFresh ? (int)lroundf(u.sessionPct) : -1);
  ms = mix(ms, uFresh ? u.sessionResetMin : -1);
  ms = mix(ms, uFresh ? (int)lroundf(u.weeklyPct) : -1);
  ms = mix(ms, uFresh ? u.weeklyResetMin : -1);
  ms = mix(ms, u.error ? 1 : 0);
  ms = mix(ms, cFresh ? 1 : 0);
  ms = mix(ms, cFresh ? (int)lroundf(c.sessionPct) : -1);
  ms = mix(ms, cFresh ? c.sessionResetMin : -1);
  ms = mix(ms, cFresh ? (int)lroundf(c.weeklyPct) : -1);
  ms = mix(ms, cFresh ? c.weeklyResetMin : -1);
  ms = mix(ms, c.error ? 1 : 0);

  if (needRender_) {
    Arduino_GFX* g = gfxDev();
    if (g) g->fillScreen(C_BLACK);
  }
  if (needRender_ || ts != topSig_)   { drawTop(s);    topSig_ = ts; }
  if (needRender_ || ms != meterSig_) { drawMeters(s); meterSig_ = ms; }
  needRender_ = false;
}
