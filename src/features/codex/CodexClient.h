// CodexClient.h — Codex usage fetch/parse (pull) + push apply.
//
// Mirrors UsageClient: the daemon either POSTs to /api/usage2 (push) or the
// device GETs codex.usageUrl (pull). Same JSON contract as the Claude payload
// plus an optional "pl" (plan) field; "s" may be absent when the plan has no
// 5-hour window.
#pragma once
#include <Arduino.h>
#include "Settings.h"
#include "CodexData.h"

void            codexInit(const Settings& s);
void            codexService(const Settings& s);      // poll when codex.usageUrl is set
void            codexForceRefresh();
const CodexData& codexGet();
bool            codexFresh(uint32_t withinMs);
bool            codexApply(const String& body);       // pushed payload (POST /api/usage2)
