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
const int Y_SPACING = SCALE_Y(54);

// ═══════════════════════════════════════════════════════════════════════════
// ICON BAR HELPER - MATCHES ORIGINAL HALEHOUND
// ═══════════════════════════════════════════════════════════════════════════

#define INO_ICON_SIZE 16

// ═══════════════════════════════════════════════════════════════════════════
// MENU DEFINITIONS - EXACT MATCH TO ORIGINAL ESP32-DIV
// ═══════════════════════════════════════════════════════════════════════════

const int NUM_MENU_ITEMS = 10;
// WiFi Submenu - 10 items
const int NUM_SUBMENU_ITEMS = 10;
// Bluetooth Submenu - 8 items
const int bluetooth_NUM_SUBMENU_ITEMS = 8;
// AirTag Hub Submenu - 2 items (const * const → .rodata/flash, saves DRAM)
const int airtag_NUM_SUBMENU_ITEMS = 2;
// NRF24 2.4GHz Submenu - 4 items
const int nrf_NUM_SUBMENU_ITEMS = 4;
// SubGHz Submenu - 4 items
const int subghz_NUM_SUBMENU_ITEMS = 4;
// RFID Submenu - 5 items
const int rfid_NUM_SUBMENU_ITEMS = 5;
// Jamming hub - 2 items (Attack, Detect)
const int jamming_NUM_SUBMENU_ITEMS = 2;
// Jamming Attack - 9 items
const int jamming_attack_NUM_SUBMENU_ITEMS = 9;
// Jamming Detect - 4 items
const int jamming_detect_NUM_SUBMENU_ITEMS = 4;
// SIGINT Submenu - 4 items
const int sigint_NUM_SUBMENU_ITEMS = 4;
// Tools Submenu - 5 items
const int tools_NUM_SUBMENU_ITEMS = 5;
// Settings Submenu - 12 items
const int settings_NUM_SUBMENU_ITEMS = 12;
// Counter Surveillance Submenu - 2 items
const int counter_NUM_SUBMENU_ITEMS = 2;

// ── Layout limit ──
// displaySubmenu() pages the item list: SUBMENU_ITEMS_PER_PAGE items per page plus a
// fixed Back row that carries the prev/next arrows, so no submenu can outgrow the panel.
// The Back row is the last renderable row, and its 16px icon has to stay on-panel.
static_assert(SUBMENU_ITEMS_PER_PAGE >= 1,
              "SUBMENU_MAX_ROWS must leave at least one item row per page");
static_assert(SUBMENU_ITEMS_PER_PAGE * SUBMENU_Y_SPACING + SUBMENU_Y_START + SUBMENU_LAST_GAP + 16
                  <= CYD_SCREEN_HEIGHT,
              "Submenu page layout overflows the panel: see SUBMENU_Y_* in cyd_config.h");

// ── Main menu labels ──
// Single source of truth: menu_items in menu.cpp uses these, and the width guard
// below measures them. Keeping the literals here is what makes the guard binding --
// if the array and the guard both reference these macros, they cannot disagree.
// '\n' splits a label across two centred lines (see drawMenuLabel in menu.cpp).
#define MENU_LABEL_WIFI        "WiFi"
#define MENU_LABEL_BLUETOOTH   "Bluetooth"
#define MENU_LABEL_2G4         "2.4GHz"
#define MENU_LABEL_SUBGHZ      "SubGHz"
#define MENU_LABEL_RFID        "RFID"
#define MENU_LABEL_JAMMING     "Jamming"
#define MENU_LABEL_SIGINT      "SIGINT"
#define MENU_LABEL_TOOLS       "Tools"
#define MENU_LABEL_SETTING     "Settings"
#define MENU_LABEL_COUNTER     "Counter\nSurveillance"

// Length of the longest '\n'-separated line of a label, at compile time.
// sizeof() cannot measure a multi-line label: it returns the whole string including
// the '\n' (20 for MENU_LABEL_COUNTER), while drawMenuLabel centres each line on its
// own and the cell only has to fit the longest of them.
constexpr int menuLabelLongestLine(const char *label, int line = 0, int longest = 0) {
    return *label == '\0' ? (line > longest ? line : longest)
         : *label == '\n' ? menuLabelLongestLine(label + 1, 0, line > longest ? line : longest)
                          : menuLabelLongestLine(label + 1, line + 1, longest);
}

// ── Main menu label width ──
// displayMenu() centres each label in a MENU_BTN_W cell with no clipping, so a
// label wider than the cell overflows into the neighbouring column and off the
// panel edge. Labels may contain '\n'; each line is measured separately.
// MENU_BTN_W / TEXT_CHAR_W is the character budget per line.
//
// The labels come from the MENU_LABEL_* macros above, which menu_items also uses,
// so this guard cannot drift from the array. A label longer than the budget fails
// the build.
static_assert(menuLabelLongestLine(MENU_LABEL_WIFI) <= (MENU_BTN_W / TEXT_CHAR_W) &&
              menuLabelLongestLine(MENU_LABEL_BLUETOOTH) <= (MENU_BTN_W / TEXT_CHAR_W) &&
              menuLabelLongestLine(MENU_LABEL_2G4) <= (MENU_BTN_W / TEXT_CHAR_W) &&
              menuLabelLongestLine(MENU_LABEL_SUBGHZ) <= (MENU_BTN_W / TEXT_CHAR_W) &&
              menuLabelLongestLine(MENU_LABEL_RFID) <= (MENU_BTN_W / TEXT_CHAR_W) &&
              menuLabelLongestLine(MENU_LABEL_JAMMING) <= (MENU_BTN_W / TEXT_CHAR_W) &&
              menuLabelLongestLine(MENU_LABEL_SIGINT) <= (MENU_BTN_W / TEXT_CHAR_W) &&
              menuLabelLongestLine(MENU_LABEL_TOOLS) <= (MENU_BTN_W / TEXT_CHAR_W) &&
              menuLabelLongestLine(MENU_LABEL_SETTING) <= (MENU_BTN_W / TEXT_CHAR_W) &&
              menuLabelLongestLine(MENU_LABEL_COUNTER) <= (MENU_BTN_W / TEXT_CHAR_W),
              "A main menu label is wider than its cell: see MENU_BTN_W in cyd_config.h");

// ── Main menu row pitch ──
// A two-line label runs y+30..y+62 and the next icon starts y+10, so the pitch
// must keep them apart and the last row on-panel.
static_assert(Y_SPACING >= MENU_TEXT_OFFSET_Y + 2 * TEXT_CHAR_H - 10,
              "Main menu row pitch too small: a two-line label overlaps the next row's icon");
static_assert(Y_START + 4 * Y_SPACING + MENU_TEXT_OFFSET_Y + TEXT_CHAR_H <= SCREEN_HEIGHT,
              "Main menu rows run off the bottom of the panel");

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
extern const char * jamming_submenu_items[jamming_NUM_SUBMENU_ITEMS];
extern const unsigned char * jamming_submenu_icons[jamming_NUM_SUBMENU_ITEMS];
extern const char * jamming_attack_submenu_items[jamming_attack_NUM_SUBMENU_ITEMS];
extern const unsigned char * jamming_attack_submenu_icons[jamming_attack_NUM_SUBMENU_ITEMS];
extern const char * jamming_detect_submenu_items[jamming_detect_NUM_SUBMENU_ITEMS];
extern const unsigned char * jamming_detect_submenu_icons[jamming_detect_NUM_SUBMENU_ITEMS];
extern const char * sigint_submenu_items[sigint_NUM_SUBMENU_ITEMS];
extern const unsigned char * sigint_submenu_icons[sigint_NUM_SUBMENU_ITEMS];
extern const char * tools_submenu_items[tools_NUM_SUBMENU_ITEMS];
extern const unsigned char * tools_submenu_icons[tools_NUM_SUBMENU_ITEMS];
extern const char * settings_submenu_items[settings_NUM_SUBMENU_ITEMS];
extern const unsigned char * settings_submenu_icons[settings_NUM_SUBMENU_ITEMS];
extern const char * counter_submenu_items[counter_NUM_SUBMENU_ITEMS];
extern const unsigned char * counter_submenu_icons[counter_NUM_SUBMENU_ITEMS];

// ── Function definitions live in menu.cpp ──
void drawInoIconBar();
bool isInoBackTapped();
void updateActiveSubmenu();
void displaySubmenu();
void displayMenu();
void returnToSubmenu();
void returnToMainMenu();

// ── Submenu pagination helpers (defined in menu.cpp) ──
// submenu_page is 0-based; the Back row is a fixed virtual row outside the item arrays.
int submenuPageFirst();     // global index of the first item on the current page
int submenuPageLast();      // one past the global index of the last item on the page
int submenuLastPage();      // index of the last page for the active submenu

#endif // MENU_H