#ifndef MENU_H
#define MENU_H

#include <Arduino.h>
#include "cyd_config.h"
#include "shared.h"
#include "ui_state.h"

// ═══════════════════════════════════════════════════════════════════════════
// HailCat menu layer - declarations for menu.cpp
// Moved verbatim from main.ino (Stage 2). Item counts live here so every
// translation unit can size loops and the array declarations below.
// ═══════════════════════════════════════════════════════════════════════════

// ═══════════════════════════════════════════════════════════════════════════
// MENU LAYOUT CONSTANTS - MATCHES ORIGINAL
// ═══════════════════════════════════════════════════════════════════════════

const int COLUMN_WIDTH = SCREEN_WIDTH / 2;
const int X_OFFSET_LEFT = 10;
const int X_OFFSET_RIGHT = X_OFFSET_LEFT + COLUMN_WIDTH;
const int Y_START = 30;
const int Y_SPACING = (SCREEN_HEIGHT - CONTENT_Y_START - BUTTON_BAR_H) / 5;

// ═══════════════════════════════════════════════════════════════════════════
// ICON BAR HELPER - MATCHES ORIGINAL HALEHOUND
// ═══════════════════════════════════════════════════════════════════════════

#define INO_ICON_SIZE 16

// ═══════════════════════════════════════════════════════════════════════════
// MENU DEFINITIONS - EXACT MATCH TO ORIGINAL ESP32-DIV
// ═══════════════════════════════════════════════════════════════════════════

const int NUM_MENU_ITEMS = 10;
// WiFi Submenu - 11 items
const int NUM_SUBMENU_ITEMS = 11;
// Bluetooth Submenu - 10 items
const int bluetooth_NUM_SUBMENU_ITEMS = 10;
// AirTag Hub Submenu - 4 items (const * const → .rodata/flash, saves DRAM)
const int airtag_NUM_SUBMENU_ITEMS = 4;
// NRF24 2.4GHz Submenu - 7 items
const int nrf_NUM_SUBMENU_ITEMS = 7;
// SubGHz Submenu - 5 items
const int subghz_NUM_SUBMENU_ITEMS = 6;
// RFID Submenu - 6 items
const int rfid_NUM_SUBMENU_ITEMS = 6;
// Jam Detect Submenu - 5 items
const int jamdetect_NUM_SUBMENU_ITEMS = 5;
// SIGINT Submenu - 5 items
const int sigint_NUM_SUBMENU_ITEMS = 5;
// Tools Submenu - 6 items
const int tools_NUM_SUBMENU_ITEMS = 6;
// Settings Submenu - 11 items
const int settings_NUM_SUBMENU_ITEMS = 11;
// About Submenu - 1 item
const int about_NUM_SUBMENU_ITEMS = 1;

// ── Layout limit ──
// displaySubmenu() renders every row at once (there is no submenu scrolling), so a
// submenu longer than the fixed layout can show would draw rows off-panel silently.
// SUBMENU_MAX_ROWS derives the ceiling from SUBMENU_Y_* in cyd_config.h (11 on both
// panels today). Reducing the pitch makes the 25px touch hitboxes overlap, so going
// past this needs the scrolling mechanism described in the README.
static_assert(NUM_SUBMENU_ITEMS <= SUBMENU_MAX_ROWS &&
              bluetooth_NUM_SUBMENU_ITEMS <= SUBMENU_MAX_ROWS &&
              airtag_NUM_SUBMENU_ITEMS <= SUBMENU_MAX_ROWS &&
              nrf_NUM_SUBMENU_ITEMS <= SUBMENU_MAX_ROWS &&
              subghz_NUM_SUBMENU_ITEMS <= SUBMENU_MAX_ROWS &&
              rfid_NUM_SUBMENU_ITEMS <= SUBMENU_MAX_ROWS &&
              jamdetect_NUM_SUBMENU_ITEMS <= SUBMENU_MAX_ROWS &&
              sigint_NUM_SUBMENU_ITEMS <= SUBMENU_MAX_ROWS &&
              tools_NUM_SUBMENU_ITEMS <= SUBMENU_MAX_ROWS &&
              settings_NUM_SUBMENU_ITEMS <= SUBMENU_MAX_ROWS &&
              about_NUM_SUBMENU_ITEMS <= SUBMENU_MAX_ROWS,
              "A submenu has more rows than the fixed layout can render: see SUBMENU_Y_SPACING / SUBMENU_MAX_ROWS in cyd_config.h");

// ── Table definitions live in menu.cpp ──
extern const char * menu_items[NUM_MENU_ITEMS];
extern const unsigned char * bitmap_icons[NUM_MENU_ITEMS];
extern const char * submenu_items[NUM_SUBMENU_ITEMS];
extern const unsigned char * wifi_submenu_icons[NUM_SUBMENU_ITEMS];
extern const char * bluetooth_submenu_items[bluetooth_NUM_SUBMENU_ITEMS];
extern const unsigned char * bluetooth_submenu_icons[bluetooth_NUM_SUBMENU_ITEMS];
extern const char * const airtag_submenu_items_flash[airtag_NUM_SUBMENU_ITEMS];
extern const unsigned char * const airtag_submenu_icons_flash[airtag_NUM_SUBMENU_ITEMS];
extern const char * nrf_submenu_items[nrf_NUM_SUBMENU_ITEMS];
extern const unsigned char * nrf_submenu_icons[nrf_NUM_SUBMENU_ITEMS];
extern const char * subghz_submenu_items[subghz_NUM_SUBMENU_ITEMS];
extern const unsigned char * subghz_submenu_icons[subghz_NUM_SUBMENU_ITEMS];
extern const char * rfid_submenu_items[rfid_NUM_SUBMENU_ITEMS];
extern const unsigned char * rfid_submenu_icons[rfid_NUM_SUBMENU_ITEMS];
extern const char * jamdetect_submenu_items[jamdetect_NUM_SUBMENU_ITEMS];
extern const unsigned char * jamdetect_submenu_icons[jamdetect_NUM_SUBMENU_ITEMS];
extern const char * sigint_submenu_items[sigint_NUM_SUBMENU_ITEMS];
extern const unsigned char * sigint_submenu_icons[sigint_NUM_SUBMENU_ITEMS];
extern const char * tools_submenu_items[tools_NUM_SUBMENU_ITEMS];
extern const unsigned char * tools_submenu_icons[tools_NUM_SUBMENU_ITEMS];
extern const char * settings_submenu_items[settings_NUM_SUBMENU_ITEMS];
extern const unsigned char * settings_submenu_icons[settings_NUM_SUBMENU_ITEMS];
extern const char * about_submenu_items[about_NUM_SUBMENU_ITEMS];
extern const unsigned char * about_submenu_icons[about_NUM_SUBMENU_ITEMS];

// ── Function definitions live in menu.cpp ──
void drawInoIconBar();
bool isInoBackTapped();
void updateActiveSubmenu();
void displaySubmenu();
void displayMenu();
void returnToSubmenu();
void returnToMainMenu();

#endif // MENU_H