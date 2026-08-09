// CodexMode.h — the Codex usage DisplayMode (see Mode.h).
#pragma once
#include "Mode.h"
#include "config.h"

class CodexMode : public DisplayMode {
 public:
  const char* id() const override { return "codex"; }
  uint8_t modeConst() const override { return MODE_CODEX; }

  void begin(const Settings& s) override;
  void service(const Settings& s) override;
  void invalidate(const Settings& s) override;
  void wake(const Settings& s) override { needRender_ = true; idle_ = false; }

 private:
  uint32_t renderedOk_ = 0xFFFFFFFF;   // lastOkMs of the reading currently on screen
  uint32_t idleTickMs_ = 0;            // last idle-animation frame time
  uint8_t  idlePhase_ = 0;             // idle ring rotation
  bool     idle_ = false;              // showing the waiting animation
  bool     needRender_ = true;
};

extern CodexMode g_codexMode;
