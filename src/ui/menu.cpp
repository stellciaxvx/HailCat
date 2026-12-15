#include "menu.h"
#include "utils.h"
#include "touch_buttons.h"
#include "icon.h"
#include "skull_bg.h"

// ═══════════════════════════════════════════════════════════════════════════
// HailCat menu layer - moved verbatim from main.ino (Stage 2)
// ═══════════════════════════════════════════════════════════════════════════

// ═══════════════════════════════════════════════════════════════════════════
// MENU DEFINITIONS - EXACT MATCH TO ORIGINAL ESP32-DIV
// ═══════════════════════════════════════════════════════════════════════════

const char *menu_items[NUM_MENU_ITEMS] = {
    "WiFi",
    "Bluetooth",
    "2.4GHz",
    "SubGHz",
    "RFID",
    "Jam Detect",
    "SIGINT",
    "Tools",
    "Setting",
    "About"
};

const unsigned char *bitmap_icons[NUM_MENU_ITEMS] = {
    bitmap_icon_skull_wifi,
    bitmap_icon_skull_bluetooth,
    bitmap_icon_skull_jammer,
    bitmap_icon_skull_subghz,
    bitmap_icon_skull_rfid,
    bitmap_icon_skull_tools,
    bitmap_icon_skull_ir,
    bitmap_icon_skull_tools,
    bitmap_icon_skull_setting,
    bitmap_icon_skull_about
};

const char *submenu_items[NUM_SUBMENU_ITEMS] = {
    "Packet Monitor",
    "Beacon Spammer",
    "WiFi Deauther",
    "Probe Sniffer",
    "WiFi Scanner",
    "Captive Portal",
    "Station Scanner",
    "Auth Flood",
    "Back to Main Menu"
};

const unsigned char *wifi_submenu_icons[NUM_SUBMENU_ITEMS] = {
    bitmap_icon_wifi,
    bitmap_icon_antenna,
    bitmap_icon_wifi_jammer,
    bitmap_icon_skull_wifi,
    bitmap_icon_jammer,
    bitmap_icon_bash,
    bitmap_icon_graph,
    bitmap_icon_nuke,
    bitmap_icon_go_back
};

const char *bluetooth_submenu_items[bluetooth_NUM_SUBMENU_ITEMS] = {
    "BLE Jammer",
    "BLE Spoofer",
    "BLE Beacon",
    "Sniffer",
    "BLE Scanner",
    "WhisperPair",
    "AirTag",
    "Lunatic Fringe",
    "BLE Ducky",
    "Back to Main Menu"
};

const unsigned char *bluetooth_submenu_icons[bluetooth_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_ble_jammer,
    bitmap_icon_spoofer,
    bitmap_icon_signal,
    bitmap_icon_analyzer,
    bitmap_icon_graph,
    bitmap_icon_eye,
    bitmap_icon_apple,
    bitmap_icon_scanner,
    bitmap_icon_key,            // BLE Ducky - key icon
    bitmap_icon_go_back
};

extern const char * const airtag_submenu_items_flash[] = {
    "AirTag Detect",
    "Phantom Flood",
    "AirTag Replay",
    "Back"
};

extern const unsigned char * const airtag_submenu_icons_flash[] = {
    bitmap_icon_scanner,
    bitmap_icon_nuke,
    bitmap_icon_antenna,
    bitmap_icon_go_back
};

const char *nrf_submenu_items[nrf_NUM_SUBMENU_ITEMS] = {
    "Scanner",
    "Spectrum Analyzer",
    "NRF Sniffer",
    "MouseJack",
    "WLAN Jammer",
    "Proto Kill",
    "Back to Main Menu"
};

const unsigned char *nrf_submenu_icons[nrf_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_scanner,
    bitmap_icon_analyzer,
    bitmap_icon_eye,            // NRF Sniffer - eye icon
    bitmap_icon_nuke,           // MouseJack - nuke icon
    bitmap_icon_wifi_jammer,
    bitmap_icon_skull_jammer,   // Proto Kill - skull jammer icon
    bitmap_icon_go_back
};

const char *subghz_submenu_items[subghz_NUM_SUBMENU_ITEMS] = {
    "Replay Attack",
    "Brute Force",
    "SubGHz Jammer",
    "Spectrum Analyzer",
    "Saved Profile",
    "Back to Main Menu"
};

const unsigned char *subghz_submenu_icons[subghz_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_antenna,
    bitmap_icon_skull_subghz,
    bitmap_icon_no_signal,
    bitmap_icon_analyzer,
    bitmap_icon_list,
    bitmap_icon_go_back
};

const char *rfid_submenu_items[rfid_NUM_SUBMENU_ITEMS] = {
    "Card Scanner",
    "Card Reader",
    "Card Clone",
    "Key Brute Force",
    "Card Emulate",
    "Back to Main Menu"
};

const unsigned char *rfid_submenu_icons[rfid_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_scanner,
    bitmap_icon_list,
    bitmap_icon_floppy,
    bitmap_icon_key,
    bitmap_icon_rfid,
    bitmap_icon_go_back
};

const char *jamdetect_submenu_items[jamdetect_NUM_SUBMENU_ITEMS] = {
    "WiFi Guardian",
    "SubGHz Sentinel",
    "2.4GHz Watchdog",
    "Full Spectrum",
    "Back to Main Menu"
};

const unsigned char *jamdetect_submenu_icons[jamdetect_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_skull_wifi,      // WiFi Guardian
    bitmap_icon_skull_subghz,    // SubGHz Sentinel
    bitmap_icon_skull_jammer,    // 2.4GHz Watchdog
    bitmap_icon_analyzer,        // Full Spectrum
    bitmap_icon_go_back
};

const char *sigint_submenu_items[sigint_NUM_SUBMENU_ITEMS] = {
    "EAPOL Capture",
    "Karma Attack",
    "Wardriving",
    "Saved Captures",
    "IoT Recon",
    "Loot",
    "Back to Main Menu"
};

const unsigned char *sigint_submenu_icons[sigint_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_key,
    bitmap_icon_spoofer,
    bitmap_icon_follow,
    bitmap_icon_floppy2,
    bitmap_icon_scanner,
    bitmap_icon_floppy,
    bitmap_icon_go_back
};

const char *tools_submenu_items[tools_NUM_SUBMENU_ITEMS] = {
    "Serial Monitor",
    "Update Firmware",
    "Touch Calibrate",
    "GPS",
    "Radio Test",
    "Back to Main Menu"
};

const unsigned char *tools_submenu_icons[tools_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_bash,
    bitmap_icon_follow,
    bitmap_icon_stat,
    bitmap_icon_antenna,
    bitmap_icon_signal,
    bitmap_icon_go_back
};

const char *settings_submenu_items[settings_NUM_SUBMENU_ITEMS] = {
    "Brightness",
    "Screen Timeout",
    "Swap Colors",
    "Invert Display",
    "Color Mode",
    "Rotation",
    "Device Info",
    "Set PIN",
    "CC1101 Module",
    "Back to Main Menu"
};

const unsigned char *settings_submenu_icons[settings_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_led,
    bitmap_icon_eye2,
    bitmap_icon_led,
    bitmap_icon_led,
    bitmap_icon_led,
    bitmap_icon_follow,
    bitmap_icon_stat,
    bitmap_icon_eye2,
    bitmap_icon_antenna,
    bitmap_icon_go_back
};

const char *about_submenu_items[about_NUM_SUBMENU_ITEMS] = {
    "Back to Main Menu"
};

const unsigned char *about_submenu_icons[about_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_go_back
};

// Draw simple icon bar with back icon - MATCHES ORIGINAL HALEHOUND
void drawInoIconBar() {
    tft.drawLine(0, ICON_BAR_TOP, SCREEN_WIDTH, ICON_BAR_TOP, HALEHOUND_MAGENTA);
    tft.fillRect(0, ICON_BAR_Y, SCREEN_WIDTH, ICON_BAR_H, HALEHOUND_DARK);
    tft.drawBitmap(10, ICON_BAR_Y, bitmap_icon_go_back, INO_ICON_SIZE, INO_ICON_SIZE, HALEHOUND_MAGENTA);
    tft.drawLine(0, ICON_BAR_BOTTOM, SCREEN_WIDTH, ICON_BAR_BOTTOM, HALEHOUND_HOTPINK);
}

// Check if back icon was tapped (y=20-36, x=10-26)
bool isInoBackTapped() {
    uint16_t tx, ty;
    if (getTouchPoint(&tx, &ty)) {
        if (ty >= ICON_BAR_TOUCH_TOP && ty <= ICON_BAR_TOUCH_BOTTOM && tx >= 10 && tx < 26) {
            consumeTouch();  // One tap = one action
            delay(150);
            return true;
        }
    }
    return false;
}

// ═══════════════════════════════════════════════════════════════════════════
// UPDATE ACTIVE SUBMENU
// ═══════════════════════════════════════════════════════════════════════════

void updateActiveSubmenu() {
    switch (current_menu_index) {
        case 0: // WiFi
            active_submenu_items = submenu_items;
            active_submenu_size = NUM_SUBMENU_ITEMS;
            active_submenu_icons = wifi_submenu_icons;
            break;
        case 1: // Bluetooth
            active_submenu_items = bluetooth_submenu_items;
            active_submenu_size = bluetooth_NUM_SUBMENU_ITEMS;
            active_submenu_icons = bluetooth_submenu_icons;
            break;
        case 2: // 2.4GHz (NRF)
            active_submenu_items = nrf_submenu_items;
            active_submenu_size = nrf_NUM_SUBMENU_ITEMS;
            active_submenu_icons = nrf_submenu_icons;
            break;
        case 3: // SubGHz
            active_submenu_items = subghz_submenu_items;
            active_submenu_size = subghz_NUM_SUBMENU_ITEMS;
            active_submenu_icons = subghz_submenu_icons;
            break;
        case 4: // RFID
            active_submenu_items = rfid_submenu_items;
            active_submenu_size = rfid_NUM_SUBMENU_ITEMS;
            active_submenu_icons = rfid_submenu_icons;
            break;
        case 5: // Jam Detect
            active_submenu_items = jamdetect_submenu_items;
            active_submenu_size = jamdetect_NUM_SUBMENU_ITEMS;
            active_submenu_icons = jamdetect_submenu_icons;
            break;
        case 6: // SIGINT
            active_submenu_items = sigint_submenu_items;
            active_submenu_size = sigint_NUM_SUBMENU_ITEMS;
            active_submenu_icons = sigint_submenu_icons;
            break;
        case 7: // Tools
            active_submenu_items = tools_submenu_items;
            active_submenu_size = tools_NUM_SUBMENU_ITEMS;
            active_submenu_icons = tools_submenu_icons;
            break;
        case 8: // Settings
            active_submenu_items = settings_submenu_items;
            active_submenu_size = settings_NUM_SUBMENU_ITEMS;
            active_submenu_icons = settings_submenu_icons;
            break;
        case 9: // About
            active_submenu_items = about_submenu_items;
            active_submenu_size = about_NUM_SUBMENU_ITEMS;
            active_submenu_icons = about_submenu_icons;
            break;
        default:
            active_submenu_items = nullptr;
            active_submenu_size = 0;
            active_submenu_icons = nullptr;
            break;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// DISPLAY SUBMENU - MATCHES ORIGINAL STYLE
// ═══════════════════════════════════════════════════════════════════════════

void displaySubmenu() {
    menu_initialized = false;
    last_menu_index = -1;

    tft.setTextFont(2);
    tft.setTextSize(TEXT_SIZE_BODY);

    if (!submenu_initialized) {
        tft.fillScreen(TFT_BLACK);

        for (int i = 0; i < active_submenu_size; i++) {
            int yPos = SUBMENU_Y_START + i * SUBMENU_Y_SPACING;
            if (i == active_submenu_size - 1) yPos += SUBMENU_LAST_GAP;

            tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
            tft.drawBitmap(10, yPos, active_submenu_icons[i], 16, 16, HALEHOUND_MAGENTA);
            tft.setCursor(30, yPos);
            if (i < active_submenu_size - 1) {
                tft.print("| ");
            }
            tft.print(active_submenu_items[i]);
        }

        submenu_initialized = true;
        last_submenu_index = -1;
    }

    // Highlight current selection
    if (last_submenu_index != current_submenu_index) {
        // Unhighlight previous
        if (last_submenu_index >= 0) {
            int prev_yPos = SUBMENU_Y_START + last_submenu_index * SUBMENU_Y_SPACING;
            if (last_submenu_index == active_submenu_size - 1) prev_yPos += SUBMENU_LAST_GAP;

            tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
            tft.drawBitmap(10, prev_yPos, active_submenu_icons[last_submenu_index], 16, 16, HALEHOUND_MAGENTA);
            tft.setCursor(30, prev_yPos);
            if (last_submenu_index < active_submenu_size - 1) {
                tft.print("| ");
            }
            tft.print(active_submenu_items[last_submenu_index]);
        }

        // Highlight current
        int new_yPos = SUBMENU_Y_START + current_submenu_index * SUBMENU_Y_SPACING;
        if (current_submenu_index == active_submenu_size - 1) new_yPos += SUBMENU_LAST_GAP;

        tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
        tft.drawBitmap(10, new_yPos, active_submenu_icons[current_submenu_index], 16, 16, HALEHOUND_HOTPINK);
        tft.setCursor(30, new_yPos);
        if (current_submenu_index < active_submenu_size - 1) {
            tft.print("| ");
        }
        tft.print(active_submenu_items[current_submenu_index]);

        last_submenu_index = current_submenu_index;
    }

    drawStatusBar();
}

// ═══════════════════════════════════════════════════════════════════════════
// DISPLAY MAIN MENU - MATCHES ORIGINAL WITH SKULL BACKGROUND
// ═══════════════════════════════════════════════════════════════════════════

void displayMenu() {
    submenu_initialized = false;
    last_submenu_index = -1;
    tft.setTextFont(2);
    tft.setTextSize(TEXT_SIZE_BODY);

    if (!menu_initialized) {
        // Black background with skull in magenta
        tft.fillScreen(TFT_BLACK);

        // Flaming skulls watermark - pushed down behind menu
        tft.drawBitmap(0, 0, skull_bg_bitmap, SKULL_BG_WIDTH, SKULL_BG_HEIGHT, 0x2945);  // Dark cyan watermark

        // Draw menu buttons — left column (0-4): 5 items, right column (5-9): 5 items
        for (int i = 0; i < NUM_MENU_ITEMS; i++) {
            int column = (i < 5) ? 0 : 1;
            int row = (i < 5) ? i : (i - 5);
            int x_position = (column == 0) ? X_OFFSET_LEFT : X_OFFSET_RIGHT;
            int y_position = Y_START + row * Y_SPACING;

            // Button - icon and text only, no border
            tft.drawBitmap(x_position + MENU_ICON_OFFSET_X, y_position + 10, bitmap_icons[i], 16, 16, HALEHOUND_MAGENTA);

            tft.setTextColor(HALEHOUND_MAGENTA);
            int textWidth = TEXT_CHAR_W * strlen(menu_items[i]);
            int textX = x_position + (MENU_BTN_W - textWidth) / 2;
            int textY = y_position + MENU_TEXT_OFFSET_Y;
            tft.setCursor(textX, textY);
            tft.print(menu_items[i]);
        }
        menu_initialized = true;
        last_menu_index = -1;
    }

    // Highlight current selection
    if (last_menu_index != current_menu_index) {
        for (int i = 0; i < NUM_MENU_ITEMS; i++) {
            int column = (i < 5) ? 0 : 1;
            int row = (i < 5) ? i : (i - 5);
            int x_position = (column == 0) ? X_OFFSET_LEFT : X_OFFSET_RIGHT;
            int y_position = Y_START + row * Y_SPACING;

            if (i == last_menu_index) {
                // Deselected - redraw icon in cyan (no border)
                tft.fillRoundRect(x_position, y_position, MENU_BTN_W, MENU_BTN_H, 5, TFT_BLACK);
                tft.drawBitmap(x_position + MENU_ICON_OFFSET_X, y_position + 10, bitmap_icons[last_menu_index], 16, 16, HALEHOUND_MAGENTA);
                tft.setTextColor(HALEHOUND_MAGENTA);
                int textWidth = TEXT_CHAR_W * strlen(menu_items[last_menu_index]);
                int textX = x_position + (MENU_BTN_W - textWidth) / 2;
                int textY = y_position + MENU_TEXT_OFFSET_Y;
                tft.setCursor(textX, textY);
                tft.print(menu_items[last_menu_index]);
            }
        }

        // Highlight current
        int column = (current_menu_index < 5) ? 0 : 1;
        int row = (current_menu_index < 5) ? current_menu_index : (current_menu_index - 5);
        int x_position = (column == 0) ? X_OFFSET_LEFT : X_OFFSET_RIGHT;
        int y_position = Y_START + row * Y_SPACING;

        // Selected button - hot pink icon and text (no border)
        tft.drawBitmap(x_position + MENU_ICON_OFFSET_X, y_position + 10, bitmap_icons[current_menu_index], 16, 16, HALEHOUND_HOTPINK);
        tft.setTextColor(HALEHOUND_HOTPINK);
        int textWidth = TEXT_CHAR_W * strlen(menu_items[current_menu_index]);
        int textX = x_position + (MENU_BTN_W - textWidth) / 2;
        int textY = y_position + MENU_TEXT_OFFSET_Y;
        tft.setCursor(textX, textY);
        tft.print(menu_items[current_menu_index]);

        last_menu_index = current_menu_index;
    }

    // VALHALLA / BLUE TEAM banner — bottom of home screen
    {
        int barY = SCREEN_HEIGHT - 22;
        int barH = 20;
        bool btm = blue_team_mode;
        uint16_t borderOuter = btm ? VALHALLA_BLUE : HALEHOUND_MAGENTA;
        uint16_t borderInner = btm ? VALHALLA_BLUE : HALEHOUND_VIOLET;

        // Bar background + double border
        tft.fillRect(2, barY, SCREEN_WIDTH - 4, barH, HALEHOUND_DARK);
        tft.drawRect(2, barY, SCREEN_WIDTH - 4, barH, borderOuter);
        tft.drawRect(4, barY + 2, SCREEN_WIDTH - 8, barH - 4, borderInner);

        // Nosifer 10pt glitch text centered
        const char* label = btm ? "BLUE TEAM" : "VALHALLA";
        tft.setFreeFont(&Nosifer_Regular10pt7b);
        int tw = tft.textWidth(label);
        int tx = (SCREEN_WIDTH - tw) / 2;
        int ty = barY + 16;

        // Glitch pass 1
        tft.setTextColor(btm ? VALHALLA_BLUE : HALEHOUND_MAGENTA);
        tft.setCursor(tx - 1, ty - 1);
        tft.print(label);

        // Glitch pass 2
        tft.setTextColor(btm ? VALHALLA_PURPLE : HALEHOUND_HOTPINK);
        tft.setCursor(tx + 1, ty + 1);
        tft.print(label);

        // Glitch pass 3: main text
        tft.setTextColor(TFT_WHITE);
        tft.setCursor(tx, ty);
        tft.print(label);

        tft.setFreeFont(NULL);
    }

    // Lock icon — top-right corner, only when PIN is enabled
    if (pin_enabled) {
        tft.drawBitmap(SCREEN_WIDTH - 20, 2, bitmap_icon_eye2, 16, 16, HALEHOUND_HOTPINK);
    }

    drawStatusBar();
}

// ═══════════════════════════════════════════════════════════════════════════
// FEATURE RUNNER HELPER
// ═══════════════════════════════════════════════════════════════════════════

void returnToSubmenu() {
    in_sub_menu = true;
    is_main_menu = false;
    submenu_initialized = false;
    feature_active = false;
    feature_exit_requested = false;
    last_interaction_time = millis();
    displaySubmenu();
    delay(200);
}

void returnToMainMenu() {
    in_sub_menu = false;
    feature_active = false;
    feature_exit_requested = false;
    menu_initialized = false;
    last_interaction_time = millis();
    displayMenu();
    is_main_menu = false;
}
