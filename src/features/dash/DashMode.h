// DashMode.h — the "Everything" screen (see Mode.h).
//
// One static face carrying the whole device: clock + weather header, then the
// Claude and Codex meters stacked below. It owns no data of its own — it reads
// the same UsageClient / CodexClient / WeatherClient globals the dedicated
// screens use, so whichever transport is feeding them also feeds this.
#pragma once
#include "Mode.h"
#include "config.h"

class DashMode : public DisplayMode {
 public:
  const char* id() const override { return "all"; }
  uint8_t modeConst() const override { return MODE_ALL; }

  void begin(const Settings& s) override;
  void service(const Settings& s) override;
  void invalidate(const Settings& s) override;
  void wake(const Settings& s) override { needRender_ = true; }

 private:
  // Repaint is driven by what is actually on screen, not by when a payload
  // arrived: the daemons re-push the same numbers every 20 s, and treating each
  // push as a change made the whole screen flash every few seconds.
  uint32_t topSig_ = 0xFFFFFFFF;     // clock + weather band
  uint32_t meterSig_ = 0xFFFFFFFF;   // Claude + Codex band
  bool     needRender_ = true;       // full repaint (first draw, carousel wake)
};

extern DashMode g_dashMode;
