#include "file_server.h"
#include "shared.h"
#include "utils.h"
#include "touch_buttons.h"
#include "icon.h"
#include "cyd_config.h"
#include "spi_manager.h"
#include "../ui/menu.h"
#include "../ui/text_input.h"
#include <SD.h>
#include <SPI.h>
#include <WiFi.h>
#include <WebServer.h>
#include <vector>
#include <algorithm>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <sys/time.h>
#include "file_server_page.h"

#define FS_AP_SSID "HailCat-FS"
#define FS_MAX_NETS 16

static WebServer server(80);
static bool serverStarted = false;
static bool apMode = false;
static IPAddress serverIP;
static char joinedSSID[33] = "";
static uint32_t requestsServed = 0;

// STA scan results
static char scanSSID[FS_MAX_NETS][33];
static int scanRSSI[FS_MAX_NETS];
static int scanCount = 0;
static int scanPage = 0;

// Mode screen layout
static const int FS_BTN_X = SCALE_X(20);
static const int FS_BTN_W = SCREEN_WIDTH - 2 * FS_BTN_X;
static const int FS_BTN_H = SCALE_H(40);
static const int FS_AP_Y = SCALE_Y(100);
static const int FS_STA_Y = SCALE_Y(160);
static const int FS_BACK_Y = SCALE_Y(240);
static const int FS_BACK_H = SCALE_H(30);

static const int FS_LIST_Y = SCALE_Y(104);
static const int FS_ROW_H = SCALE_H(20);
static const int FS_NAV_Y = SCALE_Y(288);
static const int FS_NAV_H = SCALE_H(26);

// ═══════════════════════════════════════════════════════════════════════════
// SD CARD
// ═══════════════════════════════════════════════════════════════════════════

static bool initSDCard() {
    spiDeselect();
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);
    if (!SD.begin(SD_CS)) {
        SPI.begin(18, 19, 23, SD_CS);
        if (!SD.begin(SD_CS, SPI, 4000000)) return false;
    }
    return true;
}

static void drawNoSDScreen() {
    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawInoIconBar();
    drawGlitchTitle(SCALE_Y(48), "FILE SERVER");
    drawCenteredText(SCALE_Y(120), "NO SD CARD", HALEHOUND_HOTPINK, 2);
    drawCenteredText(SCALE_Y(155), "Insert SD card and retry", HALEHOUND_GUNMETAL, 1);
}

static void waitForBackTap() {
    while (true) {
        touchButtonsUpdate();
        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) return;
        delay(20);
    }
}

static void waitTapOrBack() {
    while (true) {
        touchButtonsUpdate();
        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) return;
        if (isTouchInArea(0, CONTENT_Y_START, SCREEN_WIDTH, SCREEN_HEIGHT - CONTENT_Y_START)) {
            waitForTouchRelease();
            return;
        }
        delay(20);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// MODE SELECTION SCREEN
// ═══════════════════════════════════════════════════════════════════════════

static void drawModeButton(int y, const char* label, int textSize) {
    tft.fillRoundRect(FS_BTN_X, y, FS_BTN_W, FS_BTN_H, 5, HALEHOUND_DARK);
    tft.drawRoundRect(FS_BTN_X, y, FS_BTN_W, FS_BTN_H, 5, HALEHOUND_MAGENTA);
    tft.setTextSize(textSize);
    tft.setTextColor(HALEHOUND_MAGENTA);
    int tw = strlen(label) * 6 * textSize;
    tft.setCursor(FS_BTN_X + (FS_BTN_W - tw) / 2, y + (FS_BTN_H - 8 * textSize) / 2);
    tft.print(label);
}

static void drawModeScreen() {
    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawInoIconBar();
    drawGlitchTitle(SCALE_Y(48), "FILE SERVER");

    int ts = (FS_BTN_W >= 18 * 12 + 12) ? 2 : 1;
    drawModeButton(FS_AP_Y, "START ACCESS POINT", ts);
    drawModeButton(FS_STA_Y, "CONNECT TO WiFi", ts);

    tft.fillRoundRect(FS_BTN_X, FS_BACK_Y, FS_BTN_W, FS_BACK_H, 5, HALEHOUND_DARK);
    tft.drawRoundRect(FS_BTN_X, FS_BACK_Y, FS_BTN_W, FS_BACK_H, 5, HALEHOUND_HOTPINK);
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_HOTPINK);
    int bw = strlen("Back") * 6;
    tft.setCursor(FS_BTN_X + (FS_BTN_W - bw) / 2, FS_BACK_Y + (FS_BACK_H - 8) / 2);
    tft.print("Back");
}

// Returns 0 = cancel, 1 = access point, 2 = WiFi station
static int chooseMode() {
    drawModeScreen();
    while (true) {
        touchButtonsUpdate();
        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) return 0;

        if (isTouchInArea(FS_BTN_X, FS_AP_Y, FS_BTN_W, FS_BTN_H)) {
            delay(150);
            waitForTouchRelease();
            return 1;
        }
        if (isTouchInArea(FS_BTN_X, FS_STA_Y, FS_BTN_W, FS_BTN_H)) {
            delay(150);
            waitForTouchRelease();
            return 2;
        }
        if (isTouchInArea(FS_BTN_X, FS_BACK_Y, FS_BTN_W, FS_BACK_H)) {
            delay(150);
            waitForTouchRelease();
            return 0;
        }
        delay(20);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// WiFi SCAN / PICKER / CONNECT
// ═══════════════════════════════════════════════════════════════════════════

static void doWifiScan() {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    delay(100);

    int n = WiFi.scanNetworks(false, false);
    scanCount = 0;
    for (int i = 0; i < n && scanCount < FS_MAX_NETS; i++) {
        String ssid = WiFi.SSID(i);
        if (ssid.length() == 0) continue;
        strncpy(scanSSID[scanCount], ssid.c_str(), 32);
        scanSSID[scanCount][32] = '\0';
        scanRSSI[scanCount] = WiFi.RSSI(i);
        scanCount++;
    }
    WiFi.scanDelete();
    scanPage = 0;
}

static int scanPerPage() {
    int per = (SCALE_Y(282) - FS_LIST_Y) / FS_ROW_H;
    return (per < 1) ? 1 : per;
}

static void drawNavButton(int x, int y, int w, int h, const char* label, uint16_t border) {
    tft.fillRoundRect(x, y, w, h, 3, HALEHOUND_DARK);
    tft.drawRoundRect(x, y, w, h, 3, border);
    tft.setTextSize(1);
    tft.setTextColor(border);
    int tw = strlen(label) * 6;
    tft.setCursor(x + (w - tw) / 2, y + (h - 8) / 2);
    tft.print(label);
}

static void drawScanScreen() {
    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawInoIconBar();
    drawGlitchTitle(SCALE_Y(48), "WiFi");
    drawGlitchStatus(SCALE_Y(84), "SELECT NETWORK", HALEHOUND_HOTPINK);

    int per = scanPerPage();
    int first = scanPage * per;
    if (scanCount == 0) {
        drawCenteredText(SCALE_Y(140), "No networks found", HALEHOUND_GUNMETAL, 1);
    }

    int maxChars = (SCREEN_WIDTH - SCALE_X(38)) / 6;
    if (maxChars > 32) maxChars = 32;
    for (int i = 0; i < per; i++) {
        int idx = first + i;
        if (idx >= scanCount) break;
        int y = FS_LIST_Y + i * FS_ROW_H;
        if (y + FS_ROW_H > SCALE_Y(282)) break;

        char nameBuf[34];
        strncpy(nameBuf, scanSSID[idx], maxChars);
        nameBuf[maxChars] = '\0';

        tft.setTextSize(1);
        tft.setTextColor(HALEHOUND_CYAN);
        tft.setCursor(SCALE_X(5), y + (FS_ROW_H - 8) / 2);
        tft.print(nameBuf);

        char rssiBuf[8];
        snprintf(rssiBuf, sizeof(rssiBuf), "%d", scanRSSI[idx]);
        int rw = strlen(rssiBuf) * 6;
        tft.setTextColor(HALEHOUND_GUNMETAL);
        tft.setCursor(SCREEN_WIDTH - SCALE_X(5) - rw, y + (FS_ROW_H - 8) / 2);
        tft.print(rssiBuf);
    }

    int navW = SCREEN_WIDTH / 2 - SCALE_X(15);
    drawNavButton(SCALE_X(10), FS_NAV_Y, navW, FS_NAV_H, "Rescan", HALEHOUND_HOTPINK);
    int totalPages = (scanCount + per - 1) / per;
    if (totalPages > 1) {
        drawNavButton(SCREEN_WIDTH / 2 + SCALE_X(5), FS_NAV_Y, navW, FS_NAV_H, "Next", HALEHOUND_MAGENTA);
    }
}

static void drawConnectingScreen(const char* ssid) {
    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawInoIconBar();
    drawGlitchTitle(SCALE_Y(48), "WiFi");
    drawGlitchStatus(SCALE_Y(86), "CONNECTING...", HALEHOUND_HOTPINK);

    char nameBuf[34];
    strncpy(nameBuf, ssid, 32);
    nameBuf[32] = '\0';
    int w = strlen(nameBuf) * 6;
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_CYAN);
    tft.setCursor((SCREEN_WIDTH - w) / 2, SCALE_Y(130));
    tft.print(nameBuf);
}

static void drawBigMessage(const char* title, const char* msg, const char* hint) {
    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawInoIconBar();
    drawGlitchTitle(SCALE_Y(48), title);
    drawCenteredText(SCALE_Y(130), msg, HALEHOUND_HOTPINK, 2);
    drawCenteredText(SCALE_Y(165), hint, HALEHOUND_GUNMETAL, 1);
}

// Returns selected network index or -1 when back is pressed
static int scanPickerLoop() {
    drawScanScreen();
    while (true) {
        touchButtonsUpdate();
        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) return -1;

        int per = scanPerPage();
        int first = scanPage * per;
        for (int i = 0; i < per; i++) {
            int idx = first + i;
            if (idx >= scanCount) break;
            int y = FS_LIST_Y + i * FS_ROW_H;
            if (y + FS_ROW_H > SCALE_Y(282)) break;
            if (isTouchInArea(SCALE_X(5), y, SCREEN_WIDTH - SCALE_X(10), FS_ROW_H)) {
                delay(120);
                waitForTouchRelease();
                return idx;
            }
        }

        int navW = SCREEN_WIDTH / 2 - SCALE_X(15);
        if (isTouchInArea(SCALE_X(10), FS_NAV_Y, navW, FS_NAV_H)) {
            delay(120);
            waitForTouchRelease();
            doWifiScan();
            drawScanScreen();
            continue;
        }
        int totalPages = (scanCount + per - 1) / per;
        if (totalPages > 1 && isTouchInArea(SCREEN_WIDTH / 2 + SCALE_X(5), FS_NAV_Y, navW, FS_NAV_H)) {
            scanPage = (scanPage + 1) % totalPages;
            drawScanScreen();
            delay(120);
            waitForTouchRelease();
        }
        delay(20);
    }
}

static bool wifiStationConnect() {
    doWifiScan();

    while (true) {
        int idx = scanPickerLoop();
        if (idx < 0) return false;

        char pass[65];
        pass[0] = '\0';
        char title[48];
        snprintf(title, sizeof(title), "Password: %.20s", scanSSID[idx]);
        if (!textInputScreen(title, pass, 63, true)) {
            drawScanScreen();
            continue;
        }

        drawConnectingScreen(scanSSID[idx]);
        WiFi.mode(WIFI_STA);
        WiFi.disconnect();
        delay(100);
        if (pass[0] != '\0') WiFi.begin(scanSSID[idx], pass);
        else WiFi.begin(scanSSID[idx]);

        unsigned long t0 = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
            delay(250);
        }

        if (WiFi.status() == WL_CONNECTED) {
            configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
            unsigned long ntpStart = millis();
            while (time(nullptr) <= (time_t)1700000000 && millis() - ntpStart < 5000) {
                delay(250);
            }
            serverIP = WiFi.localIP();
            strncpy(joinedSSID, scanSSID[idx], 32);
            joinedSSID[32] = '\0';
            apMode = false;
            return true;
        }

        WiFi.disconnect();
        drawBigMessage("WiFi", "CONNECT FAILED", "Tap to continue");
        waitTapOrBack();
        drawScanScreen();
    }
}

static bool startAccessPoint() {
    WiFi.mode(WIFI_AP);
    const char* pass = (strlen(web_password) >= 8) ? web_password : "hailcatfs";
    if (!WiFi.softAP(FS_AP_SSID, pass)) return false;
    serverIP = WiFi.softAPIP();
    apMode = true;
    joinedSSID[0] = '\0';
    return true;
}

// ═══════════════════════════════════════════════════════════════════════════
// SERVER STATUS SCREEN
// ═══════════════════════════════════════════════════════════════════════════

static void drawInfoRow(int y, const char* label, const char* value) {
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_GUNMETAL);
    tft.setCursor(SCALE_X(8), y);
    tft.print(label);
    int lw = strlen(label) * 6;
    tft.setTextColor(HALEHOUND_CYAN);
    tft.setCursor(SCALE_X(8) + lw, y);
    tft.print(value);
}

static void drawServerStatus() {
    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawInoIconBar();
    drawGlitchTitle(SCALE_Y(48), "FILE SERVER");

    int y = SCALE_Y(92);
    int lh = SCALE_H(18);

    drawInfoRow(y, "Mode: ", apMode ? "ACCESS POINT" : "WiFi STATION");
    y += lh;
    if (!apMode) {
        char ssidBuf[40];
        snprintf(ssidBuf, sizeof(ssidBuf), "%.32s", joinedSSID);
        drawInfoRow(y, "SSID: ", ssidBuf);
        y += lh;
    }

    char urlBuf[40];
    snprintf(urlBuf, sizeof(urlBuf), "http://%s", serverIP.toString().c_str());
    drawInfoRow(y, "URL:  ", urlBuf);
    y += lh;

    drawInfoRow(y, "Pass: ", apMode ? web_password : "n/a");
    y += lh;

    char clientsBuf[16];
    snprintf(clientsBuf, sizeof(clientsBuf), "%d", apMode ? WiFi.softAPgetStationNum() : 1);
    drawInfoRow(y, "Clients: ", clientsBuf);
    y += lh;

    char reqBuf[16];
    snprintf(reqBuf, sizeof(reqBuf), "%lu", (unsigned long)requestsServed);
    drawInfoRow(y, "Requests: ", reqBuf);

    drawCenteredText(SCREEN_HEIGHT - SCALE_Y(24), "Back = stop server", HALEHOUND_GUNMETAL, 1);
}

// ═══════════════════════════════════════════════════════════════════════════
// THEME COLOURS FOR THE PAGE
// ═══════════════════════════════════════════════════════════════════════════

static char themeHex[10][8];

static void rgb565ToHex(uint16_t c, char* out) {
    uint8_t r5 = (c >> 11) & 0x1F;
    uint8_t g6 = (c >> 5) & 0x3F;
    uint8_t b5 = c & 0x1F;
    uint8_t r8 = (r5 << 3) | (r5 >> 2);
    uint8_t g8 = (g6 << 2) | (g6 >> 4);
    uint8_t b8 = (b5 << 3) | (b5 >> 2);
    snprintf(out, 8, "#%02X%02X%02X", r8, g8, b8);
}

static void buildThemeColors() {
    rgb565ToHex(HALEHOUND_MAGENTA, themeHex[0]);
    rgb565ToHex(HALEHOUND_HOTPINK, themeHex[1]);
    rgb565ToHex(HALEHOUND_BRIGHT, themeHex[2]);
    rgb565ToHex(HALEHOUND_VIOLET, themeHex[3]);
    rgb565ToHex(HALEHOUND_CYAN, themeHex[4]);
    rgb565ToHex(HALEHOUND_GREEN, themeHex[5]);
    rgb565ToHex(HALEHOUND_DARK, themeHex[6]);
    rgb565ToHex(HALEHOUND_GUNMETAL, themeHex[7]);
    rgb565ToHex(HALEHOUND_PANEL, themeHex[8]);
    rgb565ToHex(HALEHOUND_BLACK, themeHex[9]);
}

static String buildIndexHtml() {
    String html;
    html.reserve(strlen_P(FILE_SERVER_PAGE) + 256);
    html += FPSTR(FILE_SERVER_PAGE);
    html.replace("{{MAGENTA}}", themeHex[0]);
    html.replace("{{HOTPINK}}", themeHex[1]);
    html.replace("{{BRIGHT}}", themeHex[2]);
    html.replace("{{VIOLET}}", themeHex[3]);
    html.replace("{{CYAN}}", themeHex[4]);
    html.replace("{{GREEN}}", themeHex[5]);
    html.replace("{{DARK}}", themeHex[6]);
    html.replace("{{GUNMETAL}}", themeHex[7]);
    html.replace("{{PANEL}}", themeHex[8]);
    html.replace("{{BLACK}}", themeHex[9]);
    html.replace("{{FW_VERSION}}", FW_VERSION);
    return html;
}

// ═══════════════════════════════════════════════════════════════════════════
// HTTP API HELPERS
// ═══════════════════════════════════════════════════════════════════════════

// server.arg() is already URL-decoded by WebServer
static bool validPath(const String& p) {
    if (p.length() == 0 || p[0] != '/') return false;
    for (size_t i = 0; i < p.length(); i++) {
        unsigned char c = (unsigned char)p[i];
        if (c < 0x20 || c == '\\') return false;
    }
    int start = 1;
    while (start <= (int)p.length()) {
        int slash = p.indexOf('/', start);
        String seg = (slash < 0) ? p.substring(start) : p.substring(start, slash);
        if (seg == "..") return false;
        if (slash < 0) break;
        start = slash + 1;
    }
    return true;
}

static bool validName(const String& n) {
    if (n.length() == 0 || n.length() > 255) return false;
    if (n == "." || n == "..") return false;
    for (size_t i = 0; i < n.length(); i++) {
        unsigned char c = (unsigned char)n[i];
        if (c < 0x20 || c == '/' || c == '\\') return false;
    }
    return true;
}

static String normDir(String d) {
    if (d.length() == 0) return "/";
    if (d[0] != '/') d = "/" + d;
    while (d.length() > 1 && d.endsWith("/")) d.remove(d.length() - 1);
    return d;
}

static String joinPath(const String& dir, const String& name) {
    if (dir.length() == 0 || dir == "/") return "/" + name;
    if (dir.endsWith("/")) return dir + name;
    return dir + "/" + name;
}

static String baseName(const String& p) {
    int slash = p.lastIndexOf('/');
    return (slash < 0) ? p : p.substring(slash + 1);
}

static String parentDir(const String& p) {
    int slash = p.lastIndexOf('/');
    return (slash <= 0) ? "/" : p.substring(0, slash);
}

static String jsonEscape(const String& s) {
    String out;
    out.reserve(s.length() + 8);
    for (size_t i = 0; i < s.length(); i++) {
        char c = s[i];
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if ((unsigned char)c < 0x20) {
                    char b[8];
                    snprintf(b, sizeof(b), "\\u%04x", (unsigned char)c);
                    out += b;
                } else {
                    out += c;
                }
        }
    }
    return out;
}

static String htmlEscape(const String& s) {
    String out;
    out.reserve(s.length() + 16);
    for (size_t i = 0; i < s.length(); i++) {
        char c = s[i];
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else if (c == '\'') out += "&#39;";
        else out += c;
    }
    return out;
}

static void sendJsonError(int code, const char* msg) {
    String resp = "{\"ok\":false,\"error\":\"";
    resp += jsonEscape(String(msg));
    resp += "\"}";
    server.send(code, "application/json", resp);
}

static void sendJsonOk(const String& extra = String()) {
    String resp = "{\"ok\":true";
    if (extra.length() > 0) {
        resp += ",";
        resp += extra;
    }
    resp += "}";
    server.send(200, "application/json", resp);
}

// ═══════════════════════════════════════════════════════════════════════════
// HTTP HANDLERS
// ═══════════════════════════════════════════════════════════════════════════

static void handleRoot() {
    requestsServed++;
    server.send(200, "text/html", buildIndexHtml());
}

struct FsEntry {
    String name;
    bool isDir;
    uint32_t size;
    uint32_t mtime;
};

static void handleList() {
    requestsServed++;
    String dir = normDir(server.arg("dir"));
    if (!validPath(dir)) { sendJsonError(400, "bad path"); return; }

    File d = SD.open(dir);
    if (!d || !d.isDirectory()) {
        if (d) d.close();
        sendJsonError(404, "not a folder");
        return;
    }

    std::vector<FsEntry> entries;
    File e;
    while ((e = d.openNextFile())) {
        const char* n = e.name();
        if (n && n[0] != '\0') {
            FsEntry f;
            f.name = String(n);
            f.isDir = e.isDirectory();
            f.size = f.isDir ? 0 : (uint32_t)e.size();
            f.mtime = (uint32_t)e.getLastWrite();
            entries.push_back(f);
        }
        e.close();
    }
    d.close();

    std::sort(entries.begin(), entries.end(), [](const FsEntry& a, const FsEntry& b) {
        if (a.isDir != b.isDir) return a.isDir > b.isDir;
        return strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
    });

    String resp;
    resp.reserve(128 + entries.size() * 64);
    resp = "{\"ok\":true,\"dir\":\"";
    resp += jsonEscape(dir);
    resp += "\",\"items\":[";
    for (size_t i = 0; i < entries.size(); i++) {
        if (i > 0) resp += ",";
        resp += "{\"name\":\"";
        resp += jsonEscape(entries[i].name);
        resp += "\",\"isDir\":";
        resp += entries[i].isDir ? "true" : "false";
        resp += ",\"size\":";
        resp += String(entries[i].size);
        resp += ",\"mtime\":";
        resp += String(entries[i].mtime);
        resp += "}";
    }
    resp += "]}";
    server.send(200, "application/json", resp);
}

static bool looksBinary(const uint8_t* buf, size_t n) {
    for (size_t i = 0; i < n; i++) {
        uint8_t c = buf[i];
        if (c == 0) return true;
        if (c < 0x09 || (c > 0x0D && c < 0x20)) return true;
    }
    return false;
}

static void handlePreview() {
    requestsServed++;
    String path = server.arg("path");
    if (!validPath(path)) { server.send(400, "text/plain", "Bad path"); return; }

    File f = SD.open(path, FILE_READ);
    if (!f) { server.send(404, "text/plain", "File not found"); return; }
    if (f.isDirectory()) {
        f.close();
        server.send(200, "text/plain", "(folder)");
        return;
    }

    char* buf = (char*)malloc(4097);
    if (!buf) { f.close(); server.send(500, "text/plain", "Out of memory"); return; }
    size_t total = f.size();
    size_t n = f.read((uint8_t*)buf, 4096);
    f.close();

    if (looksBinary((const uint8_t*)buf, n)) {
        free(buf);
        server.send(200, "text/plain", "Binary file - preview not available");
        return;
    }

    String text;
    text.reserve(n + 24);
    for (size_t i = 0; i < n; i++) text += buf[i];
    free(buf);
    if (total > n) text += "\n[truncated]";
    server.send(200, "text/plain", htmlEscape(text));
}

static void handleDownload() {
    requestsServed++;
    String path = server.arg("path");
    if (!validPath(path)) { sendJsonError(400, "bad path"); return; }

    File f = SD.open(path, FILE_READ);
    if (!f || f.isDirectory()) {
        if (f) f.close();
        sendJsonError(404, "not a file");
        return;
    }

    String safe;
    String name = baseName(path);
    for (size_t i = 0; i < name.length(); i++) {
        char c = name[i];
        if (c != '"' && c != '\r' && c != '\n') safe += c;
    }
    server.sendHeader("Content-Disposition", "attachment; filename=\"" + safe + "\"");
    server.streamFile(f, "application/octet-stream");
    f.close();
}

static File uploadFile;
static String uploadPath;
static bool uploadStarted = false;
static bool uploadFailed = false;

static void handleUploadChunk() {
    HTTPUpload& up = server.upload();
    if (up.status == UPLOAD_FILE_START) {
        uploadStarted = false;
        uploadFailed = false;
        uploadPath = "";

        String dir = normDir(server.arg("dir"));
        String fname = up.filename;
        int slash = fname.lastIndexOf('/');
        int bslash = fname.lastIndexOf('\\');
        int cut = (slash > bslash) ? slash : bslash;
        if (cut >= 0) fname = fname.substring(cut + 1);

        if (!validPath(dir) || !validName(fname)) {
            uploadFailed = true;
            return;
        }
        uploadPath = joinPath(dir, fname);
        uploadFile = SD.open(uploadPath, FILE_WRITE);
        if (!uploadFile) {
            uploadFailed = true;
            uploadPath = "";
            return;
        }
        uploadStarted = true;
    } else if (up.status == UPLOAD_FILE_WRITE) {
        if (uploadStarted && uploadFile && !uploadFailed) {
            if (uploadFile.write(up.buf, up.currentSize) != up.currentSize) uploadFailed = true;
        }
    } else if (up.status == UPLOAD_FILE_END) {
        if (uploadFile) uploadFile.close();
        if (uploadFailed && uploadPath.length() > 0) {
            SD.remove(uploadPath);
            uploadPath = "";
        }
    } else if (up.status == UPLOAD_FILE_ABORTED) {
        if (uploadFile) uploadFile.close();
        if (uploadPath.length() > 0) SD.remove(uploadPath);
        uploadPath = "";
        uploadFailed = true;
    }
}

static void handleUploadDone() {
    requestsServed++;
    if (uploadFailed || uploadPath.length() == 0) {
        uploadPath = "";
        uploadFailed = false;
        uploadStarted = false;
        sendJsonError(400, "upload failed");
        return;
    }
    String extra = "\"path\":\"";
    extra += jsonEscape(uploadPath);
    extra += "\"";
    uploadPath = "";
    uploadFailed = false;
    uploadStarted = false;
    sendJsonOk(extra);
}

static void handleRename() {
    requestsServed++;
    String path = server.arg("path");
    String name = server.arg("name");
    if (!validPath(path) || path == "/" || !validName(name)) {
        sendJsonError(400, "bad path or name");
        return;
    }
    String newPath = joinPath(parentDir(path), name);
    if (newPath == path) { sendJsonOk(); return; }
    if (!SD.rename(path, newPath)) { sendJsonError(500, "rename failed"); return; }
    String extra = "\"path\":\"";
    extra += jsonEscape(newPath);
    extra += "\"";
    sendJsonOk(extra);
}

static bool deletePath(const String& path) {
    File f = SD.open(path, FILE_READ);
    if (!f) return false;
    if (!f.isDirectory()) {
        f.close();
        return SD.remove(path);
    }
    f.close();

    File dir = SD.open(path, FILE_READ);
    if (!dir) return false;
    std::vector<String> names;
    File e;
    while ((e = dir.openNextFile())) {
        String name = e.name();
        e.close();
        if (name.length() > 0) names.push_back(name);
    }
    dir.close();
    for (size_t i = 0; i < names.size(); i++) {
        if (!deletePath(joinPath(path, names[i]))) return false;
    }
    return SD.rmdir(path);
}

static void handleDelete() {
    requestsServed++;
    String path = server.arg("path");
    if (!validPath(path) || path == "/") { sendJsonError(400, "bad path"); return; }
    if (!deletePath(path)) { sendJsonError(500, "delete failed"); return; }
    sendJsonOk();
}

static void handleMkdir() {
    requestsServed++;
    String dir = normDir(server.arg("dir"));
    String name = server.arg("name");
    if (!validPath(dir) || !validName(name)) { sendJsonError(400, "bad path or name"); return; }
    String path = joinPath(dir, name);
    File existing = SD.open(path);
    if (existing) {
        existing.close();
        sendJsonError(409, "already exists");
        return;
    }
    if (!SD.mkdir(path)) { sendJsonError(500, "mkdir failed"); return; }
    String extra = "\"path\":\"";
    extra += jsonEscape(path);
    extra += "\"";
    sendJsonOk(extra);
}

static bool copyPath(const String& src, const String& dst) {
    static uint8_t copyBuf[512];
    File s = SD.open(src, FILE_READ);
    if (!s) return false;

    if (s.isDirectory()) {
        s.close();
        if (!SD.mkdir(dst)) {
            File d = SD.open(dst, FILE_READ);
            if (!d || !d.isDirectory()) {
                if (d) d.close();
                return false;
            }
            d.close();
        }
        File dir = SD.open(src, FILE_READ);
        if (!dir) return false;
        File e;
        while ((e = dir.openNextFile())) {
            String name = e.name();
            e.close();
            if (name.length() == 0) continue;
            if (!copyPath(joinPath(src, name), joinPath(dst, name))) {
                dir.close();
                return false;
            }
        }
        dir.close();
        return true;
    }

    File d = SD.open(dst, FILE_WRITE);
    if (!d) { s.close(); return false; }
    bool ok = true;
    size_t n;
    while ((n = s.read(copyBuf, sizeof(copyBuf))) > 0) {
        if (d.write(copyBuf, n) != n) { ok = false; break; }
    }
    s.close();
    d.close();
    if (!ok) SD.remove(dst);
    return ok;
}

static void handleCopy() {
    requestsServed++;
    String src = server.arg("src");
    String dst = server.arg("dst");
    if (!validPath(src) || !validPath(dst) || src == "/" || dst == "/") {
        sendJsonError(400, "bad path");
        return;
    }
    if (src == dst) { sendJsonOk(); return; }
    File s = SD.open(src, FILE_READ);
    if (!s) { sendJsonError(404, "source not found"); return; }
    bool dir = s.isDirectory();
    s.close();
    if (dir && dst.startsWith(src + "/")) {
        sendJsonError(400, "cannot copy folder into itself");
        return;
    }
    if (!copyPath(src, dst)) { sendJsonError(500, "copy failed"); return; }
    String extra = "\"path\":\"";
    extra += jsonEscape(dst);
    extra += "\"";
    sendJsonOk(extra);
}

static void handleMove() {
    requestsServed++;
    String src = server.arg("src");
    String dst = server.arg("dst");
    if (!validPath(src) || !validPath(dst) || src == "/" || dst == "/") {
        sendJsonError(400, "bad path");
        return;
    }
    if (src == dst) { sendJsonOk(); return; }
    File s = SD.open(src, FILE_READ);
    if (!s) { sendJsonError(404, "source not found"); return; }
    bool dir = s.isDirectory();
    s.close();
    if (dir && dst.startsWith(src + "/")) {
        sendJsonError(400, "cannot move folder into itself");
        return;
    }
    bool ok = SD.rename(src, dst);
    if (!ok) {
        ok = copyPath(src, dst);
        if (ok) ok = deletePath(src);
    }
    if (!ok) { sendJsonError(500, "move failed"); return; }
    String extra = "\"path\":\"";
    extra += jsonEscape(dst);
    extra += "\"";
    sendJsonOk(extra);
}

static void handleSetTime() {
    requestsServed++;
    String epochStr = server.arg("epoch");
    bool digits = (epochStr.length() > 0 && epochStr.length() <= 10);
    for (size_t i = 0; digits && i < epochStr.length(); i++) {
        char c = epochStr[i];
        if (c < '0' || c > '9') digits = false;
    }
    if (!digits) { sendJsonError(400, "bad epoch"); return; }
    unsigned long epoch = strtoul(epochStr.c_str(), nullptr, 10);
    if (epoch <= 1700000000UL || epoch >= 4000000000UL) {
        sendJsonError(400, "epoch out of range");
        return;
    }
    struct timeval tv;
    tv.tv_sec = (time_t)epoch;
    tv.tv_usec = 0;
    settimeofday(&tv, nullptr);
    sendJsonOk();
}

static void handleNotFound() {
    sendJsonError(404, "not found");
}

static void setupWebServer() {
    server.on("/", HTTP_GET, handleRoot);
    server.on("/api/list", HTTP_GET, handleList);
    server.on("/api/preview", HTTP_GET, handlePreview);
    server.on("/api/download", HTTP_GET, handleDownload);
    server.on("/api/upload", HTTP_POST, handleUploadDone, handleUploadChunk);
    server.on("/api/rename", HTTP_POST, handleRename);
    server.on("/api/delete", HTTP_POST, handleDelete);
    server.on("/api/mkdir", HTTP_POST, handleMkdir);
    server.on("/api/copy", HTTP_POST, handleCopy);
    server.on("/api/move", HTTP_POST, handleMove);
    server.on("/api/time", HTTP_POST, handleSetTime);
    server.onNotFound(handleNotFound);
}

// ═══════════════════════════════════════════════════════════════════════════
// SERVER START / STOP
// ═══════════════════════════════════════════════════════════════════════════

static void startFileServer() {
    buildThemeColors();
    setupWebServer();
    Serial.printf("[FILE_SERVER] heap free before server.begin: %u\n", (unsigned)ESP.getFreeHeap());
    server.begin();
    serverStarted = true;
    Serial.printf("[FILE_SERVER] heap free after server.begin: %u\n", (unsigned)ESP.getFreeHeap());
    Serial.printf("[FILE_SERVER] URL http://%s\n", serverIP.toString().c_str());
}

static void stopFileServer() {
    if (serverStarted) {
        server.stop();
        serverStarted = false;
    }
    if (apMode) WiFi.softAPdisconnect(true);
    else WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    joinedSSID[0] = '\0';
}

// ═══════════════════════════════════════════════════════════════════════════
// ENTRY POINT
// ═══════════════════════════════════════════════════════════════════════════

void fileServerScreen() {
    apMode = false;
    serverStarted = false;
    requestsServed = 0;
    joinedSSID[0] = '\0';

    if (!initSDCard()) {
        drawNoSDScreen();
        waitForBackTap();
        SD.end();
        spiDeselect();
        return;
    }

    int choice = chooseMode();
    if (choice == 0) {
        SD.end();
        spiDeselect();
        return;
    }

    bool ready = false;
    if (choice == 1) {
        if (!startAccessPoint()) {
            drawBigMessage("FILE SERVER", "AP START FAILED", "Tap to continue");
            waitTapOrBack();
        } else {
            ready = true;
        }
    } else {
        ready = wifiStationConnect();
    }

    if (!ready) {
        WiFi.mode(WIFI_OFF);
        SD.end();
        spiDeselect();
        return;
    }

    startFileServer();
    drawServerStatus();

    uint32_t shownRequests = requestsServed;
    int shownClients = apMode ? WiFi.softAPgetStationNum() : 1;
    unsigned long lastUi = millis();

    while (true) {
        server.handleClient();
        touchButtonsUpdate();
        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) break;

        if (millis() - lastUi >= 1000) {
            lastUi = millis();
            int clients = apMode ? WiFi.softAPgetStationNum() : 1;
            if (requestsServed != shownRequests || clients != shownClients) {
                shownRequests = requestsServed;
                shownClients = clients;
                drawServerStatus();
            }
        }
        delay(2);
    }

    stopFileServer();
    SD.end();
    spiDeselect();
}
