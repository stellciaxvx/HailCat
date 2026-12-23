#include "ui_state.h"

// ═══════════════════════════════════════════════════════════════════════════
// HailCat UI State - definitions for the src/ui/ module tree
// Moved verbatim from main.ino (Stage 2). Declarations live in ui_state.h.
// ═══════════════════════════════════════════════════════════════════════════

// Menu state - matches original ESP32-DIV
int current_menu_index = 0;
int current_submenu_index = 0;

int last_menu_index = -1;
int last_submenu_index = -1;
int submenu_page = 0;
bool menu_initialized = false;

unsigned long last_interaction_time = 0;

// Active submenu pointers
const char **active_submenu_items = nullptr;
int active_submenu_size = 0;
const unsigned char **active_submenu_icons = nullptr;

// Settings
int brightness_level = 255;
int screen_timeout_seconds = 60;
bool screen_asleep = false;
bool color_order_rgb = false;  // false = BGR (default), true = RGB (swapped panels)
bool display_inverted = false; // false = normal, true = inverted (for 2USB/inverted panels)
uint8_t color_mode = 0;       // 0 = Default, 1 = Colorblind, 2 = High Contrast
uint8_t screen_rotation = 0;  // 0 = Standard (USB down), 2 = Flipped 180 (USB up)
uint16_t batteryDividerX10 = 20;  // Battery sense divider ratio ×10 (2.0:1, measured on E32R28T)

// PIN lock
uint16_t device_pin = 0;       // 4-digit PIN (0-9999), stored as number
bool pin_enabled = false;       // PIN lock feature on/off
bool device_locked = false;     // Current lock state (not persisted)
