#ifndef HIDDEN_PAGE_H
#define HIDDEN_PAGE_H

#include <Arduino.h>
#include "cyd_config.h"
#include "shared.h"

// ═══════════════════════════════════════════════════════════════════════════
// HailCat hidden page - declarations for hidden_page.cpp
//
// This module is intentionally NOT called from anywhere in the firmware. Its
// payload is deliberately obfuscated and is retained for historical record only.
// The tap gesture that used to reach it was removed from device_info.cpp; the
// code is kept so the record stays intact, not so it can be triggered.
// Do not deobfuscate, reword or re-encode the payload. Any change to the
// encoding is a separate, deliberate task.
// ═══════════════════════════════════════════════════════════════════════════

void _svcRenderDiag();
void _svcDiagA();
void _svcDiagB();
void _svcRunDiag();

#endif // HIDDEN_PAGE_H