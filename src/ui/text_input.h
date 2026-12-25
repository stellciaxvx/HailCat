#ifndef TEXT_INPUT_H
#define TEXT_INPUT_H

#include <Arduino.h>

// Blocking on-screen keyboard. Returns true on OK, false on back.
// buf has room for maxLen characters plus the NUL terminator.
bool textInputScreen(const char* title, char* buf, size_t maxLen, bool masked = false);

#endif // TEXT_INPUT_H
