#include "CodexMode.h"
#include <Arduino_GFX_Library.h>
#include <math.h>
#include "Gfx.h"
#include "CodexClient.h"

CodexMode g_codexMode;

// Codex palette: the OpenAI teal on the same dark card as the Claude page, so
// the two screens read as one family while staying instantly distinguishable.
#define C_XACCENT 0x150F   // teal 0x10a37f
#define C_XPANEL  0x18E3   // card fill 0x1f1f1e
#define C_XBARBG  0x2945   // unfilled bar track 0x2a2a28
#define C_XDIM    0xB574   // secondary text 0xb0aea5

#define IDLE_DOTS      12
#define IDLE_FRAME_MS  90

static void fmtReset(int mins, char* out, size_t n) {
  if (mins <= 0) { strlcpy(out, "now", n); return; }
  int d = mins / 1440, h = (mins % 1440) / 60, m = mins % 60;
  if (d > 0)      snprintf(out, n, "%dd %dh", d, h);
  else if (h > 0) snprintf(out, n, "%dh %02dm", h, m);
  else            snprintf(out, n, "%dm", m);
}

// Codex brand teal, with the same red exception the other meters use at 90%+.
static uint16_t barColor(float pct) {
  return (pct >= 90) ? C_RED : C_XACCENT;
}

// The Codex knot, cheaply: six dots on a hexagon. No PROGMEM asset, and it
// still reads as the mark at 20 px.
static void drawMark(Arduino_GFX* gfx, int cx, int cy, int r) {
  for (int i = 0; i < 6; i++) {
    float a = (float)i * (float)(M_PI / 3.0);
    int x = cx + (int)lroundf(cosf(a) * r);
    int y = cy + (int)lroundf(sinf(a) * r);
    gfx->fillCircle(x, y, 2, C_XACCENT);
  }
  gfx->drawCircle(cx, cy, r, C_XACCENT);
}

// One usage card. Same geometry as the Claude page so the carousel doesn't
// jump; `h` varies because the single-window layout gets a taller card.
static void drawMeter(Arduino_GFX* gfx, int top, int h, const char* label,
                      float pct, int resetMins) {
  const int x = 8, w = 224;
  gfx->fillRoundRect(x, top, w, h, 8, C_XPANEL);

  char pc[8];
  snprintf(pc, sizeof(pc), "%d%%", (int)lroundf(constrain(pct, 0.0f, 100.0f)));
  uint8_t sz = gfxFitSize(pc, 150, (h >= 100) ? 7 : 5);
  gfx->setTextSize(sz);
  gfx->setTextColor(C_WHITE);
  gfx->setCursor(x + 14, top + 10);
  gfx->print(pc);

  int lw = gfxTextW(label, 2);
  gfx->setTextSize(2);
  gfx->setTextColor(C_XDIM);
  gfx->setCursor(x + w - lw - 14, top + 12);
  gfx->print(label);

  int bx = x + 14, by = top + h - 30, bw = w - 28, bh = 12;
  gfx->fillRoundRect(bx, by, bw, bh, bh / 2, C_XBARBG);
  int fw = (int)(bw * constrain(pct, 0.0f, 100.0f) / 100.0f);
  if (fw >= bh)     gfx->fillRoundRect(bx, by, fw, bh, bh / 2, barColor(pct));
  else if (fw > 0)  gfx->fillRect(bx, by, fw, bh, barColor(pct));

  char rs[16], line[28];
  fmtReset(resetMins, rs, sizeof(rs));
  snprintf(line, sizeof(line), "Resets in %s", rs);
  gfx->setTextSize(2);
  gfx->setTextColor(C_XDIM);
  gfx->setCursor(x + 14, top + h - 18);
  gfx->print(line);
}

// Stats screen: mark + title, then the windows this plan actually has.
static void drawCodex(const CodexData& d) {
  Arduino_GFX* gfx = gfxDev();
  if (!gfx) return;
  gfx->fillScreen(C_BLACK);

  drawMark(gfx, 22, 22, 12);
  gfx->setTextSize(3);
  gfx->setTextColor(C_WHITE);
  gfx->setCursor(56, 12);
  gfx->print("CODEX");

  if (!d.valid) {
    gfxDrawCentered(d.error ? "daemon error" : "waiting...", 120, 2, C_XDIM);
    return;
  }

  // A non-"allowed" status (warning / rejected) gets a small accent flag.
  if (d.status[0] && strncmp(d.status, "allowed", 7) != 0)
    gfx->fillCircle(228, 18, 5, C_XACCENT);

  if (d.hasSession()) {
    drawMeter(gfx, 50,  82, "5h", d.sessionPct, d.sessionResetMin);
    drawMeter(gfx, 138, 82, "7d", d.weeklyPct,  d.weeklyResetMin);
  } else {
    // Plans without a rolling 5-hour window get one tall weekly card instead of
    // a card that would always read 0%.
    drawMeter(gfx, 50, 140, "7d", d.weeklyPct, d.weeklyResetMin);
    if (d.plan[0]) {
      gfx->setTextSize(2);
      gfx->setTextColor(C_XDIM);
      gfx->setCursor(8 + 14, 200);
      gfx->print(d.plan);
    }
  }
}

// Waiting animation: a rotating ring of dots. No frame assets — the whole point
// of this page is that it costs almost nothing in flash.
static void drawIdle(uint8_t phase, bool full) {
  Arduino_GFX* gfx = gfxDev();
  if (!gfx) return;
  const int cx = TFT_WIDTH / 2, cy = TFT_HEIGHT / 2, R = 46;

  if (full) {
    gfx->fillScreen(C_BLACK);
    gfx->setTextSize(2);
    gfx->setTextColor(C_XDIM);
    int w = gfxTextW("CODEX", 2);
    gfx->setCursor(cx - w / 2, cy + R + 30);
    gfx->print("CODEX");
  }

  for (int i = 0; i < IDLE_DOTS; i++) {
    float a = (float)i * (float)(2.0 * M_PI / IDLE_DOTS) - (float)(M_PI / 2);
    int x = cx + (int)lroundf(cosf(a) * R);
    int y = cy + (int)lroundf(sinf(a) * R);
    // Distance behind the head of the comet, in dot steps.
    int back = (phase - i + IDLE_DOTS * 2) % IDLE_DOTS;
    uint16_t col = (back == 0) ? C_XACCENT : (back == 1) ? 0x0C87 : (back == 2) ? 0x0843 : C_BLACK;
    gfx->fillCircle(x, y, 4, col);
  }
}

// ---- DisplayMode ----------------------------------------------------------
void CodexMode::begin(const Settings& s) {
  codexInit(s);
  renderedOk_ = 0xFFFFFFFF;
  idle_ = false;
  needRender_ = true;
}

void CodexMode::invalidate(const Settings& s) {
  needRender_ = true;
  idle_ = false;
  renderedOk_ = 0xFFFFFFFF;
  codexInit(s);
  codexForceRefresh();
}

void CodexMode::service(const Settings& s) {
  // Pull mode: poll the daemon when a Codex URL is set. Push mode: leave it
  // blank and the daemon POSTs to /api/usage2.
  if (s.codex.usageUrl.length() >= 8) codexService(s);

  const CodexData& d = codexGet();

  // Considered stale after ~2 missed polls (plus a grace) — then show the ring.
  uint32_t staleMs = (uint32_t)s.codex.pollSec * 1000UL * 2UL + USAGE_STALE_GRACE_MS;

  if (codexFresh(staleMs)) {
    if (idle_) { idle_ = false; needRender_ = true; }
    // Same reason as the Claude page: hash what is drawn, so an identical
    // re-push (every 20 s) repaints nothing.
    uint32_t sig = 2166136261u;
    sig = (sig * 31u) ^ (uint32_t)(int)lroundf(d.sessionPct);
    sig = (sig * 31u) ^ (uint32_t)d.sessionResetMin;
    sig = (sig * 31u) ^ (uint32_t)(int)lroundf(d.weeklyPct);
    sig = (sig * 31u) ^ (uint32_t)d.weeklyResetMin;
    for (const char* p = d.status; *p; p++) sig = (sig * 31u) ^ (uint8_t)*p;
    for (const char* p = d.plan; *p; p++)   sig = (sig * 31u) ^ (uint8_t)*p;
    if (sig != renderedOk_) { renderedOk_ = sig; needRender_ = true; }
    if (needRender_) { drawCodex(d); needRender_ = false; }
  } else {
    if (!idle_) {
      idle_ = true;
      renderedOk_ = 0xFFFFFFFF;
      idlePhase_ = 0;
      idleTickMs_ = millis();
      drawIdle(idlePhase_, /*full=*/true);
    } else if (millis() - idleTickMs_ >= IDLE_FRAME_MS) {
      idleTickMs_ = millis();
      idlePhase_ = (uint8_t)((idlePhase_ + 1) % IDLE_DOTS);
      drawIdle(idlePhase_, /*full=*/false);
    }
  }
}
