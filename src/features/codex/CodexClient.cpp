#include "CodexClient.h"
#include "Platform.h"
#include <ArduinoJson.h>
#include <math.h>

static CodexData g_codex;
static uint32_t  g_nextPollMs = 0;
static bool      g_inited = false;

// ---------------------------------------------------------------------------
void codexInit(const Settings& s) {
  (void)s;
  g_codex.clear();
  g_nextPollMs = millis();
  g_inited = true;
}

void codexForceRefresh() { g_nextPollMs = millis(); }

const CodexData& codexGet() { return g_codex; }

bool codexFresh(uint32_t withinMs) {
  return g_codex.valid && (millis() - g_codex.lastOkMs) <= withinMs;
}

// ---- parse: codex contract -------------------------------------------------
// { "s":12, "sr":142, "w":16, "wr":9876, "st":"allowed", "ok":true, "pl":"pro" }
//   s  = 5h utilization %        sr = minutes until 5h reset
//        (absent / negative => the plan has no 5-hour window)
//   w  = 7d utilization %        wr = minutes until 7d reset
//   st = rate-limit status       pl = plan token
//   ok = false => explicit "no data"
static void codexFilter(JsonDocument& f) {
  f["s"] = true; f["sr"] = true; f["w"] = true;
  f["wr"] = true; f["st"] = true; f["ok"] = true; f["pl"] = true;
}

static bool applyCodexDoc(CodexData& d, JsonDocument& doc) {
  if (doc["ok"].is<bool>() && doc["ok"].as<bool>() == false) return false;
  // The weekly window is the one every plan has, so it is what we require.
  if (!doc["w"].is<float>() && !doc["w"].is<int>()) return false;

  d.weeklyPct      = constrain(doc["w"].as<float>(), 0.0f, 100.0f);
  d.weeklyResetMin = doc["wr"] | 0;

  // A missing or negative "s" means this plan has no rolling 5-hour window.
  if (doc["s"].is<float>() || doc["s"].is<int>()) {
    float sp = doc["s"].as<float>();
    d.sessionPct = (sp < 0.0f) ? CODEX_NO_WINDOW : constrain(sp, 0.0f, 100.0f);
  } else {
    d.sessionPct = CODEX_NO_WINDOW;
  }
  d.sessionResetMin = doc["sr"] | 0;

  strlcpy(d.status, doc["st"] | "", sizeof(d.status));
  strlcpy(d.plan,   doc["pl"] | "", sizeof(d.plan));

  d.valid = true;
  d.error = false;
  d.lastOkMs = millis();
  return true;
}

static bool parseCodex(CodexData& d, Stream& stream) {
  JsonDocument filter; codexFilter(filter);
  JsonDocument doc;
  if (deserializeJson(doc, stream, DeserializationOption::Filter(filter))) return false;
  return applyCodexDoc(d, doc);
}

// Pushed payload (POST /api/usage2): same contract, parsed from a String body.
bool codexApply(const String& body) {
  JsonDocument filter; codexFilter(filter);
  JsonDocument doc;
  if (deserializeJson(doc, body, DeserializationOption::Filter(filter))) return false;
  return applyCodexDoc(g_codex, doc);
}

// ---- one HTTP(S) GET + parse (mirrors UsageClient::fetchUsage) --------------
static bool fetchCodex(const Settings& s) {
  const String& url = s.codex.usageUrl;
  if (url.length() < 8) return false;
  bool https = url.startsWith("https://");

  std::unique_ptr<NetClient> client;
  if (https) {
    if (ESP.getFreeHeap() < 20000) return false;   // too little heap for TLS; skip, don't crash
    client.reset(platformMakeSecureClient(2048));   // LAN / self-hosted endpoint
  } else {
    client.reset(new WiFiClient());
  }

  HTTPClient http;
  http.setTimeout(s.httpTimeout);
  http.setReuse(false);
  if (!http.begin(*client, url)) return false;
  http.addHeader("Accept", "application/json");

  int code = http.GET();
  if (code != HTTP_CODE_OK) { http.end(); return false; }

  bool ok = parseCodex(g_codex, http.getStream());
  http.end();
  return ok;
}

// ---------------------------------------------------------------------------
void codexService(const Settings& s) {
  if (!g_inited) codexInit(s);
  if ((int32_t)(millis() - g_nextPollMs) < 0) return;

  if (!fetchCodex(s)) g_codex.error = true;   // keep stale data, flag the error

  g_nextPollMs = millis() + (uint32_t)s.codex.pollSec * 1000UL;
}
