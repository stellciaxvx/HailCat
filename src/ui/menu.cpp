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
    MENU_LABEL_WIFI,
    MENU_LABEL_BLUETOOTH,
    MENU_LABEL_2G4,
    MENU_LABEL_SUBGHZ,
    MENU_LABEL_SETTING,
    MENU_LABEL_RFID,
    MENU_LABEL_JAMMING,
    MENU_LABEL_SIGINT,
    MENU_LABEL_COUNTER,
    MENU_LABEL_TOOLS
};

const unsigned char *bitmap_icons[NUM_MENU_ITEMS] = {
    bitmap_icon_snowflake,
    bitmap_icon_snowflake,
    bitmap_icon_snowflake,
    bitmap_icon_snowflake,
    bitmap_icon_snowflake,
    bitmap_icon_snowflake,
    bitmap_icon_snowflake,
    bitmap_icon_snowflake,
    bitmap_icon_snowflake,
    bitmap_icon_snowflake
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
    "EAPOL Capture",
    "Karma Attack"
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
    bitmap_icon_key,
    bitmap_icon_spoofer
};

const char *bluetooth_submenu_items[bluetooth_NUM_SUBMENU_ITEMS] = {
    "BLE Jammer",
    "BLE Spoofer",
    "BLE Beacon",
    "Sniffer",
    "BLE Scanner",
    "WhisperPair",
    "AirTag",
    "BLE Ducky"
};

const unsigned char *bluetooth_submenu_icons[bluetooth_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_ble_jammer,
    bitmap_icon_spoofer,
    bitmap_icon_signal,
    bitmap_icon_analyzer,
    bitmap_icon_graph,
    bitmap_icon_eye,
    bitmap_icon_apple,
    bitmap_icon_key             // BLE Ducky - key icon
};

extern const char * const airtag_submenu_items_flash[] = {
    "Phantom Flood",
    "AirTag Replay"
};

extern const unsigned char * const airtag_submenu_icons_flash[] = {
    bitmap_icon_nuke,
    bitmap_icon_antenna
};

const char *nrf_submenu_items[nrf_NUM_SUBMENU_ITEMS] = {
    "Scanner",
    "Spectrum Analyzer",
    "NRF Sniffer",
    "MouseJack"
};

const unsigned char *nrf_submenu_icons[nrf_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_scanner,
    bitmap_icon_analyzer,
    bitmap_icon_eye,            // NRF Sniffer - eye icon
    bitmap_icon_nuke            // MouseJack - nuke icon
};

const char *subghz_submenu_items[subghz_NUM_SUBMENU_ITEMS] = {
    "Replay Attack",
    "Brute Force",
    "Spectrum Analyzer",
    "Saved Profile"
};

const unsigned char *subghz_submenu_icons[subghz_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_antenna,
    bitmap_icon_skull_subghz,
    bitmap_icon_analyzer,
    bitmap_icon_list
};

const char *rfid_submenu_items[rfid_NUM_SUBMENU_ITEMS] = {
    "Card Scanner",
    "Card Reader",
    "Card Clone",
    "Key Brute Force",
    "Card Emulate"
};

const unsigned char *rfid_submenu_icons[rfid_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_scanner,
    bitmap_icon_list,
    bitmap_icon_floppy,
    bitmap_icon_key,
    bitmap_icon_rfid
};

const char *jamming_submenu_items[jamming_NUM_SUBMENU_ITEMS] = {
    "Attack",
    "Detect"
};

const unsigned char *jamming_submenu_icons[jamming_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_skull_jammer,    // Attack
    bitmap_icon_analyzer         // Detect
};

const char *jamming_attack_submenu_items[jamming_attack_NUM_SUBMENU_ITEMS] = {
    "WLAN Jammer",
    "SubGHz Jammer",
    "Wifi Jammer",
    "Bluetooth Jammer",
    "Video TX Jammer",
    "RC Jammer",
    "USB Jammer",
    "Zigbee Jammer",
    "NRF24"
};

const unsigned char *jamming_attack_submenu_icons[jamming_attack_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_wifi_jammer,
    bitmap_icon_no_signal,
    bitmap_icon_skull_wifi,
    bitmap_icon_skull_bluetooth,
    bitmap_icon_skull_ir,
    bitmap_icon_signal,
    bitmap_icon_skull_jammer,
    bitmap_icon_jammer,
    bitmap_icon_antenna
};

const char *jamming_detect_submenu_items[jamming_detect_NUM_SUBMENU_ITEMS] = {
    "WiFi Guardian",
    "SubGHz Sentinel",
    "2.4GHz Watchdog",
    "Full Spectrum"
};

const unsigned char *jamming_detect_submenu_icons[jamming_detect_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_skull_wifi,      // WiFi Guardian
    bitmap_icon_skull_subghz,    // SubGHz Sentinel
    bitmap_icon_skull_jammer,    // 2.4GHz Watchdog
    bitmap_icon_analyzer         // Full Spectrum
};

const char *sigint_submenu_items[sigint_NUM_SUBMENU_ITEMS] = {
    "Wardriving",
    "Saved Captures",
    "IoT Recon",
    "Loot"
};

const unsigned char *sigint_submenu_icons[sigint_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_follow,
    bitmap_icon_floppy2,
    bitmap_icon_scanner,
    bitmap_icon_floppy
};

const char *tools_submenu_items[tools_NUM_SUBMENU_ITEMS] = {
    "Serial Monitor",
    "Update Firmware",
    "Touch Calibrate",
    "GPS",
    "Radio Test",
    "File Server"
};

const unsigned char *tools_submenu_icons[tools_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_bash,
    bitmap_icon_follow,
    bitmap_icon_stat,
    bitmap_icon_antenna,
    bitmap_icon_signal,
    bitmap_icon_sdcard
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
    "About",
    "Battery Divider",
    "Enable Jamming",
    "Web Password"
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
    bitmap_icon_skull_about,    // About - same icon the main menu used
    bitmap_icon_led,
    bitmap_icon_jammer,         // Enable Jamming
    bitmap_icon_key             // Web Password
};

const char *counter_submenu_items[counter_NUM_SUBMENU_ITEMS] = {
    "AirTag Detect",
    "Lunatic Fringe",
    "Axon Detector"
};

const unsigned char *counter_submenu_icons[counter_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_scanner,        // same icon AirTag Detect used in the hub
    bitmap_icon_eye,            // Lunatic Fringe - distinct from AirTag Detect
    bitmap_icon_badge           // Axon Detector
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
    submenu_page = 0;   // every entry into a submenu starts on its first page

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
        case 4: // Settings
            active_submenu_items = settings_submenu_items;
            active_submenu_size = settings_NUM_SUBMENU_ITEMS;
            active_submenu_icons = settings_submenu_icons;
            break;
        case 5: // RFID
            active_submenu_items = rfid_submenu_items;
            active_submenu_size = rfid_NUM_SUBMENU_ITEMS;
            active_submenu_icons = rfid_submenu_icons;
            break;
        case 6: // Jamming
            active_submenu_items = jamming_submenu_items;
            active_submenu_size = jamming_NUM_SUBMENU_ITEMS;
            active_submenu_icons = jamming_submenu_icons;
            break;
        case 7: // SIGINT
            active_submenu_items = sigint_submenu_items;
            active_submenu_size = sigint_NUM_SUBMENU_ITEMS;
            active_submenu_icons = sigint_submenu_icons;
            break;
        case 8: // Counter Surveillance
            active_submenu_items = counter_submenu_items;
            active_submenu_size = counter_NUM_SUBMENU_ITEMS;
            active_submenu_icons = counter_submenu_icons;
            break;
        case 9: // Tools
            active_submenu_items = tools_submenu_items;
            active_submenu_size = tools_NUM_SUBMENU_ITEMS;
            active_submenu_icons = tools_submenu_icons;
            break;
        default:
            active_submenu_items = nullptr;
            active_submenu_size = 0;
            active_submenu_icons = nullptr;
            break;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// SUBMENU PAGINATION HELPERS
// The Back row is a fixed virtual row at index SUBMENU_ITEMS_PER_PAGE: it is not
// in the item arrays, so every submenu pages and no index has to be special-cased.
// ═══════════════════════════════════════════════════════════════════════════

// Global index of the first item on the current page
int submenuPageFirst() {
    return submenu_page * SUBMENU_ITEMS_PER_PAGE;
}

// One past the global index of the last item on the current page
int submenuPageLast() {
    return min(submenuPageFirst() + SUBMENU_ITEMS_PER_PAGE, active_submenu_size);
}

// Index of the last page (0 for a submenu that fits on one page, or is empty)
int submenuLastPage() {
    return (active_submenu_size - 1) / SUBMENU_ITEMS_PER_PAGE;
}

// ═══════════════════════════════════════════════════════════════════════════
// DISPLAY SUBMENU - MATCHES ORIGINAL STYLE
// ═══════════════════════════════════════════════════════════════════════════

void displaySubmenu() {
    menu_initialized = false;
    last_menu_index = -1;

    tft.setTextFont(2);
    tft.setTextSize(TEXT_SIZE_BODY);

    // The active submenu can change under a stale page index: clamp before drawing
    if (submenu_page < 0) submenu_page = 0;
    if (submenu_page > submenuLastPage()) submenu_page = submenuLastPage();

    if (!submenu_initialized) {
        tft.fillScreen(TFT_BLACK);

        int first = submenuPageFirst();
        int last = submenuPageLast();

        for (int i = first; i < last; i++) {
            int yPos = SUBMENU_Y_START + (i - first) * SUBMENU_Y_SPACING;

            tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
            tft.drawBitmap(10, yPos, active_submenu_icons[i], 16, 16, HALEHOUND_MAGENTA);
            tft.setCursor(30, yPos);
            tft.print("| ");
            tft.print(active_submenu_items[i]);
        }

        // Back row — fixed, no "| " prefix, never highlighted
        tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
        tft.drawBitmap(10, SUBMENU_BACK_Y, bitmap_icon_go_back, 16, 16, HALEHOUND_MAGENTA);
        tft.setCursor(30, SUBMENU_BACK_Y);
        tft.print("Back to Main Menu");

        // Page arrows: magenta when that page exists, gunmetal when it does not.
        // ASCII only — setTextFont(2) drops every glyph outside 32..127.
        tft.setTextColor(submenu_page > 0 ? HALEHOUND_MAGENTA : HALEHOUND_GUNMETAL, TFT_BLACK);
        tft.setCursor(SUBMENU_ARROW_PREV_X, SUBMENU_BACK_Y);
        tft.print("<");
        tft.setTextColor(submenu_page < submenuLastPage() ? HALEHOUND_MAGENTA : HALEHOUND_GUNMETAL, TFT_BLACK);
        tft.setCursor(SUBMENU_ARROW_NEXT_X, SUBMENU_BACK_Y);
        tft.print(">");

        submenu_initialized = true;
        last_submenu_index = -1;
    }

    // Highlight current selection — current_submenu_index is a GLOBAL item index,
    // so it has to be mapped back to a row on this page
    if (last_submenu_index != current_submenu_index) {
        // Unhighlight previous
        int lastRow = last_submenu_index - submenuPageFirst();
        if (last_submenu_index >= 0 && lastRow >= 0 && lastRow < SUBMENU_ITEMS_PER_PAGE) {
            int prev_yPos = SUBMENU_Y_START + lastRow * SUBMENU_Y_SPACING;

            tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
            tft.drawBitmap(10, prev_yPos, active_submenu_icons[last_submenu_index], 16, 16, HALEHOUND_MAGENTA);
            tft.setCursor(30, prev_yPos);
            tft.print("| ");
            tft.print(active_submenu_items[last_submenu_index]);
        }

        // Highlight current (only if it is on this page)
        int newRow = current_submenu_index - submenuPageFirst();
        if (newRow >= 0 && newRow < SUBMENU_ITEMS_PER_PAGE && current_submenu_index < active_submenu_size) {
            int new_yPos = SUBMENU_Y_START + newRow * SUBMENU_Y_SPACING;

            tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
            tft.drawBitmap(10, new_yPos, active_submenu_icons[current_submenu_index], 16, 16, HALEHOUND_HOTPINK);
            tft.setCursor(30, new_yPos);
            tft.print("| ");
            tft.print(active_submenu_items[current_submenu_index]);

            last_submenu_index = current_submenu_index;
        } else {
            last_submenu_index = -1;    // selection lives on another page
        }
    }

    drawStatusBar();
}

// ═══════════════════════════════════════════════════════════════════════════
// MAIN MENU LABEL
// ═══════════════════════════════════════════════════════════════════════════

// Draw a main menu item's label, centred in its cell.
// Labels containing '\n' are drawn as multiple centred lines.
static void drawMenuLabel(int x_position, int y_position, const char *label, uint16_t color) {
    tft.setTextColor(color);

    // Holds any line the width guard in menu.h allows (MENU_BTN_W / TEXT_CHAR_W chars)
    char line[MENU_BTN_W / TEXT_CHAR_W + 1];
    int lineY = y_position + MENU_TEXT_OFFSET_Y;

    while (*label) {
        int len = 0;
        while (label[len] && label[len] != '\n' && len < (int)sizeof(line) - 1) {
            line[len] = label[len];
            len++;
        }
        line[len] = '\0';

        tft.setCursor(x_position + (MENU_BTN_W - TEXT_CHAR_W * len) / 2, lineY);
        tft.print(line);

        lineY += TEXT_CHAR_H;
        label += len;
        if (*label == '\n') label++;
    }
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
        tft.drawBitmap(0, 0, skull_bg_bitmap, SKULL_BG_WIDTH, SKULL_BG_HEIGHT, HALEHOUND_WATERMARK);  // Dark cyan watermark

        // Draw menu buttons — left column (0-4): 5 items, right column (5-9): 5 items
        for (int i = 0; i < NUM_MENU_ITEMS; i++) {
            int column = (i < 5) ? 0 : 1;
            int row = (i < 5) ? i : (i - 5);
            int x_position = (column == 0) ? X_OFFSET_LEFT : X_OFFSET_RIGHT;
            int y_position = Y_START + row * Y_SPACING;

            // Button - icon and text only, no border
            tft.drawBitmap(x_position + MENU_ICON_OFFSET_X, y_position + 10, bitmap_icons[i], 16, 16, HALEHOUND_MAGENTA);

            drawMenuLabel(x_position, y_position, menu_items[i], HALEHOUND_MAGENTA);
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

                drawMenuLabel(x_position, y_position, menu_items[last_menu_index], HALEHOUND_MAGENTA);
            }
        }

        // Highlight current
        int column = (current_menu_index < 5) ? 0 : 1;
        int row = (current_menu_index < 5) ? current_menu_index : (current_menu_index - 5);
        int x_position = (column == 0) ? X_OFFSET_LEFT : X_OFFSET_RIGHT;
        int y_position = Y_START + row * Y_SPACING;

        // Selected button - hot pink icon and text (no border)
        tft.drawBitmap(x_position + MENU_ICON_OFFSET_X, y_position + 10, bitmap_icons[current_menu_index], 16, 16, HALEHOUND_HOTPINK);

        drawMenuLabel(x_position, y_position, menu_items[current_menu_index], HALEHOUND_HOTPINK);

        last_menu_index = current_menu_index;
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
