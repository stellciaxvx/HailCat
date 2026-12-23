#ifndef UI_STATE_H
#define UI_STATE_H

#include <Arduino.h>
#include "cyd_config.h"
#include "shared.h"

// ═══════════════════════════════════════════════════════════════════════════
// HailCat UI State — shared across the src/ui/ module tree
//
// These were file-local to main.ino until Stage 2. They are now defined once in
// ui_state.cpp and declared extern here. Mirrors the existing shared.h pattern.
// ═══════════════════════════════════════════════════════════════════════════

// ── Menu navigation state ──────────────────────────────────────────────────
extern int current_menu_index;
extern int current_submenu_index;
extern int last_menu_index;
extern int last_submenu_index;
extern int submenu_page;        // 0-based submenu page index
extern bool menu_initialized;
extern unsigned long last_interaction_time;

// ── Active submenu pointer table ───────────────────────────────────────────
extern const char **active_submenu_items;
extern int active_submenu_size;
extern const unsigned char **active_submenu_icons;

// ── Settings ───────────────────────────────────────────────────────────────
extern int brightness_level;
extern int screen_timeout_seconds;
extern bool screen_asleep;
extern bool color_order_rgb;
extern bool display_inverted;
extern uint8_t color_mode;
extern uint8_t screen_rotation;

// ── PIN lock ───────────────────────────────────────────────────────────────
extern uint16_t device_pin;
extern bool pin_enabled;
extern bool device_locked;

#endif // UI_STATE_H
