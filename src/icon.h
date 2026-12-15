#ifndef ICON_H
#define ICON_H

#include <Arduino.h>   // PROGMEM

// 'random', 16x16px
extern const unsigned char bitmap_icon_random[];
// 'graph', 16x16px
extern const unsigned char bitmap_icon_graph[];
// 'list', 16x16px
extern const unsigned char bitmap_icon_list[];
// 'no_signal', 16x16px
extern const unsigned char bitmap_icon_no_signal[];
// 'signals', 16x16px
extern const unsigned char bitmap_icon_signals[];
// 'wifi_jammer', 16x16px
extern const unsigned char bitmap_icon_wifi_jammer[];
// 'bash', 16x16px
extern const unsigned char bitmap_icon_bash[];
// 'eye', 16x16px
extern const unsigned char bitmap_icon_eye[];
// 'eye2', 16x16px
extern const unsigned char bitmap_icon_eye2[];
// 'floppy2', 16x16px
extern const unsigned char bitmap_icon_floppy2[];
// 'go_back', 16x16px
extern const unsigned char bitmap_icon_go_back[];
// 'DOWN', 16x16px
extern const unsigned char bitmap_icon_DOWN[];
// 'UP', 16x16px
extern const unsigned char bitmap_icon_UP[];
// 'RIGHT', 16x16px
extern const unsigned char bitmap_icon_RIGHT[];
// 'LEFT', 16x16px
extern const unsigned char bitmap_icon_LEFT[];
// 'nuke', 16x16px
extern const unsigned char bitmap_icon_nuke[];
// 'led', 16x16px
extern const unsigned char bitmap_icon_led[];
// 'floppy', 16x16px
extern const unsigned char bitmap_icon_floppy[];
// 'antenna', 16x16px
extern const unsigned char bitmap_icon_antenna[];
// 'flash', 16x16px
extern const unsigned char bitmap_icon_flash[];
// 'back', 16x16px
extern const unsigned char bitmap_icon_back[];
// 'undo', 16x16px
extern const unsigned char bitmap_icon_undo[];
// 'start', 16x16px
extern const unsigned char bitmap_icon_start[];
// 'power', 16x16px
extern const unsigned char bitmap_icon_power[];
// 'sort_down_minus', 16x16px
extern const unsigned char bitmap_icon_sort_down_minus[];
// 'sort_up_plus', 16x16px
extern const unsigned char bitmap_icon_sort_up_plus[];
// 'recycle', 16x16px
extern const unsigned char bitmap_icon_recycle[];
// 'nullsdcard', 16x16px
extern const unsigned char bitmap_icon_nullsdcard[];
// 'temp', 16x16px
extern const unsigned char bitmap_icon_temp[];
// 'sdcard', 16x16px
extern const unsigned char bitmap_icon_sdcard[];
// 'ble jammer', 16x16px
extern const unsigned char bitmap_icon_ble_jammer[];
// 'icon_scanner', 16x16px
extern const unsigned char bitmap_icon_scanner[];
// 'character', 16x16px
extern const unsigned char bitmap_icon_character[];
// 'apple', 16x16px
extern const unsigned char bitmap_icon_apple[];
// 'brain', 16x16px
extern const unsigned char bitmap_icon_brain[];
// 'ble', 16x16px
extern const unsigned char bitmap_icon_ble[];
// 'jammer', 16x16px
extern const unsigned char bitmap_icon_jammer[];
// 'follow', 16x16px
extern const unsigned char bitmap_icon_follow[];
// 'kill', 16x16px
extern const unsigned char bitmap_icon_kill[];
// 'key', 16x16px
extern const unsigned char bitmap_icon_key[];
// 'dialog', 16x16px
extern const unsigned char bitmap_icon_dialog[];
// 'question', 16x16px
extern const unsigned char bitmap_icon_question[];
// 'save', 16x16px
extern const unsigned char bitmap_icon_save[];
// 'spoofer', 16x16px
extern const unsigned char bitmap_icon_spoofer[];
// 'setting', 16x16px
extern const unsigned char bitmap_icon_setting[];
// 'skull', 16x16px
extern const unsigned char bitmap_icon_skull[];
// 'stat', 16x16px
extern const unsigned char bitmap_icon_stat[];
// 'sword', 16x16px
extern const unsigned char bitmap_icon_sword[];
// 'signal', 16x16px
extern const unsigned char bitmap_icon_signal[];
// 'analyzer', 16x16px
extern const unsigned char bitmap_icon_analyzer[];
// 'wifi', 16x16px
extern const unsigned char bitmap_icon_wifi[];
// 'wifi2', 16x16px
extern const unsigned char bitmap_icon_wifi2[];

// 'Untitled-1', 150x150px
extern const unsigned char bitmap_icon_cifer[];

// 'skull_loading_1', 100x120px
extern const unsigned char bitmap_icon_skull_loading_1[];
// 'skull_loading_2', 100x120px
extern const unsigned char bitmap_icon_skull_loading_2[];
// 'skull_loading_4', 100x120px
extern const unsigned char bitmap_icon_skull_loading_4[];
// 'skull_loading_5', 100x120px
extern const unsigned char bitmap_icon_skull_loading_5[];
// 'skull_loading_3', 100x120px
extern const unsigned char bitmap_icon_skull_loading_3[];
// 'skull_loading_6', 100x120px
extern const unsigned char bitmap_icon_skull_loading_6[];
// 'skull_loading_7', 100x120px
extern const unsigned char bitmap_icon_skull_loading_7[];
// 'skull_loading_8', 100x120px
extern const unsigned char bitmap_icon_skull_loading_8[];
// 'skull_loading_10', 100x120px
extern const unsigned char bitmap_icon_skull_loading_10[];
// 'skull_loading_9', 100x120px
extern const unsigned char bitmap_icon_skull_loading_9[];


// ========== HALEHOUND SPLASH SCREEN ==========
// Skull Stack - 240x320 monochrome (aspect ratio preserved)
#define HALEHOUND_SPLASH_WIDTH 240
#define HALEHOUND_SPLASH_HEIGHT 320
extern const unsigned char bitmap_halehound_splash[];


// ========== HALEHOUND SKULL MENU ICONS ==========
extern const unsigned char bitmap_icon_skull_wifi[];
extern const unsigned char bitmap_icon_skull_bluetooth[];
extern const unsigned char bitmap_icon_skull_jammer[];
extern const unsigned char bitmap_icon_skull_subghz[];
extern const unsigned char bitmap_icon_skull_ir[];
extern const unsigned char bitmap_icon_skull_tools[];
extern const unsigned char bitmap_icon_skull_setting[];
extern const unsigned char bitmap_icon_skull_about[];

// RFID/NFC main menu skull icon — skull #9 from HaleHound sheet (16x16)
extern const unsigned char bitmap_icon_skull_rfid[];

// RFID submenu icon — contactless card waves (16x16)
extern const unsigned char bitmap_icon_rfid[];

// ═══════════════════════════════════════════════════════════════════════════
// VALHALLA PROTOCOL — Disclaimer skull (120x160px) + panic button icon (24x24px)
// Converted from Jesse's custom flaming skull PNGs
// ═══════════════════════════════════════════════════════════════════════════

// 'bitmap_disclaimer_skull', 120x160px — single flaming skull (Jesse's art)
extern const unsigned char bitmap_disclaimer_skull[];


// 'bitmap_valhalla_skull', 20x24px — skull vector for VALHALLA panic bar
extern const unsigned char bitmap_valhalla_skull[];

#endif // ICON_H
