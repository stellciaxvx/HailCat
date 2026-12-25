#include "text_input.h"
#include "cyd_config.h"
#include "shared.h"
#include "utils.h"
#include "touch_buttons.h"
#include "icon.h"
#include "menu.h"

// 4-row keyboard shared by WiFi password entry and the Web Password setting
static const char* tiLower[]  = { "1234567890", "qwertyuiop", "asdfghjkl^", "zxcvbnm._<" };
static const char* tiUpper[]  = { "1234567890", "QWERTYUIOP", "ASDFGHJKL^", "ZXCVBNM._<" };
static const char* tiSymbol[] = { "!@#$%&*()-", "~`+=[]{}|^", ";:'\",.<>?/", "\\-!@#$%_<" };

static const int TI_KEY_W   = SCALE_W(21);
static const int TI_KEY_H   = SCALE_H(18);
static const int TI_KEY_GAP = 2;
static const int TI_KEY_X   = SCALE_X(5);
static const int TI_KEY_Y   = SCALE_Y(85);

static const int TI_BTN_W   = SCALE_W(70);
static const int TI_BTN_H   = SCALE_H(22);
static const int TI_BTN_Y   = SCALE_Y(170);
static const int TI_BACK_X  = SCALE_X(5);
static const int TI_CLEAR_X = SCALE_X(85);
static const int TI_OK_X    = SCALE_X(165);

static const char* const* tiLayout(int mode) {
    return (mode == 0) ? tiLower : (mode == 1) ? tiUpper : tiSymbol;
}

static void tiDrawButton(int x, const char* label, uint16_t border) {
    tft.fillRoundRect(x, TI_BTN_Y, TI_BTN_W, TI_BTN_H, 3, HALEHOUND_DARK);
    tft.drawRoundRect(x, TI_BTN_Y, TI_BTN_W, TI_BTN_H, 3, border);
    tft.setTextSize(1);
    tft.setTextColor(border);
    int tw = strlen(label) * 6;
    tft.setCursor(x + (TI_BTN_W - tw) / 2, TI_BTN_Y + TI_BTN_H / 3);
    tft.print(label);
}

static void tiDraw(const char* title, const String& input, int mode, bool masked) {
    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawInoIconBar();

    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setCursor(SCALE_X(5), SCALE_Y(42));
    tft.print(title);

    int boxX = SCALE_X(10);
    int boxY = SCALE_Y(55);
    int boxW = SCREEN_WIDTH - SCALE_X(20);
    int boxH = SCALE_H(25);
    tft.fillRect(boxX, boxY, boxW, boxH, HALEHOUND_DARK);
    tft.drawRect(boxX, boxY, boxW, boxH, HALEHOUND_HOTPINK);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(SCALE_X(15), boxY + SCALE_H(7));
    if (masked) {
        for (unsigned int i = 0; i < input.length(); i++) tft.print('*');
    } else {
        tft.print(input);
    }

    const char* const* layout = tiLayout(mode);
    int y = TI_KEY_Y;
    for (int row = 0; row < 4; row++) {
        int x = TI_KEY_X;
        for (int col = 0; layout[row][col]; col++) {
            tft.fillRect(x, y, TI_KEY_W, TI_KEY_H, HALEHOUND_DARK);
            tft.drawRect(x, y, TI_KEY_W, TI_KEY_H, HALEHOUND_PANEL);
            tft.setTextColor(HALEHOUND_MAGENTA);
            tft.setTextSize(1);
            tft.setCursor(x + TI_KEY_W / 3, y + TI_KEY_H / 4);
            tft.print(layout[row][col]);
            x += TI_KEY_W + TI_KEY_GAP;
        }
        y += TI_KEY_H + TI_KEY_GAP;
    }

    tiDrawButton(TI_BACK_X, "Back", HALEHOUND_HOTPINK);
    tiDrawButton(TI_CLEAR_X, "Clear", HALEHOUND_MAGENTA);
    tiDrawButton(TI_OK_X, "OK", HALEHOUND_MAGENTA);

    tft.setTextColor(HALEHOUND_GUNMETAL);
    tft.setTextSize(1);
    tft.setCursor(TI_KEY_X, SCALE_Y(198));
    tft.print("^ abc/ABC/!@#  < Bksp  _ Space");
}

bool textInputScreen(const char* title, char* buf, size_t maxLen, bool masked) {
    String input = buf ? String(buf) : String("");
    if (input.length() > maxLen) input = input.substring(0, maxLen);
    int mode = 0;

    tiDraw(title, input, mode, masked);

    while (true) {
        touchButtonsUpdate();

        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            return false;
        }

        const char* const* layout = tiLayout(mode);
        char key = 0;
        int y = TI_KEY_Y;
        for (int row = 0; row < 4 && !key; row++) {
            int x = TI_KEY_X;
            for (int col = 0; layout[row][col]; col++) {
                if (isTouchInArea(x, y, TI_KEY_W, TI_KEY_H)) {
                    key = layout[row][col];
                    break;
                }
                x += TI_KEY_W + TI_KEY_GAP;
            }
            y += TI_KEY_H + TI_KEY_GAP;
        }

        if (key) {
            if (key == '<') {
                if (input.length() > 0) input = input.substring(0, input.length() - 1);
            } else if (key == '^') {
                mode = (mode + 1) % 3;
            } else if (key == '_') {
                if (input.length() < maxLen) input += ' ';
            } else {
                if (input.length() < maxLen) input += key;
            }
            tiDraw(title, input, mode, masked);
            waitForTouchRelease();
            continue;
        }

        if (isTouchInArea(TI_BACK_X, TI_BTN_Y, TI_BTN_W, TI_BTN_H)) {
            return false;
        }
        if (isTouchInArea(TI_CLEAR_X, TI_BTN_Y, TI_BTN_W, TI_BTN_H)) {
            input = "";
            tiDraw(title, input, mode, masked);
            waitForTouchRelease();
            continue;
        }
        if (isTouchInArea(TI_OK_X, TI_BTN_Y, TI_BTN_W, TI_BTN_H)) {
            size_t n = input.length();
            if (n > maxLen) n = maxLen;
            memcpy(buf, input.c_str(), n);
            buf[n] = '\0';
            waitForTouchRelease();
            return true;
        }

        delay(20);
    }
}
