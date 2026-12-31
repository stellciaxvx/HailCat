// ===========================================================================
// HailCat AxonDetect - police body-camera detector (BLE + WiFi).
// Signatures are facts only, written fresh for this MIT project.
#include "bluetooth_attacks.h"
#include "ble/ble_common.h"
#include "shared.h"
#include "touch_buttons.h"
#include "utils.h"
#include "icon.h"
#include <BLEDevice.h>
#include <BLEAdvertising.h>
#include <WiFi.h>
#include "esp_gap_ble_api.h"
#include "esp_bt.h"

// ===========================================================================

namespace AxonDetect {

#define AX_MAX_HITS        40
#define AX_MAX_VISIBLE     10
#define AX_LINE_HEIGHT     18
#define AX_SCAN_DURATION   4
#define AX_RESCAN_INTERVAL 5000
#define AX_STALE_MS        20000
#define AX_REDRAW_MS       500
// 10 entries: 32 overflowed static DRAM; loop drains every iteration
#define AX_BLE_QUEUE_SIZE  10
#define AX_ICON_SIZE       16

enum : uint8_t { GRADE_LOW = 0, GRADE_MED = 1, GRADE_HIGH = 2 };
enum : uint8_t { SRC_BLE = 0, SRC_WIFI = 1 };
enum : uint8_t { SCAN_IDLE = 0, SCAN_BLE = 1, SCAN_WIFI = 2 };

struct Hit {
    uint8_t mac[6];
    uint8_t source;
    uint8_t grade;
    const char* label;
    const char* reason;
    int rssi;
    unsigned long firstSeen;
    unsigned long lastSeen;
    bool isNew;
};

struct Match {
    int grade;
    const char* label;
    const char* reason;
};

struct OuiRule {
    uint8_t oui[3];
    uint8_t grade;
    bool wifi;
    const char* label;
    const char* reason;
};

static const OuiRule OUI_RULES[] = {
    // HIGH
    {{0x00, 0x25, 0xDF}, GRADE_HIGH, true,  "Axon",         "OUI 00:25:DF"},
    // MEDIUM
    {{0x00, 0x1D, 0x96}, GRADE_MED,  true,  "WatchGuard",   "OUI 00:1D:96"},
    {{0x00, 0x23, 0xBD}, GRADE_MED,  true,  "DigitalAlly",  "OUI 00:23:BD"},
    {{0x00, 0x09, 0xBC}, GRADE_MED,  true,  "BodyWorn",     "OUI 00:09:BC"},
    {{0x00, 0x16, 0xED}, GRADE_MED,  true,  "BodyWorn",     "OUI 00:16:ED"},
    {{0xFC, 0x01, 0x9E}, GRADE_MED,  true,  "VIEVU",        "OUI FC:01:9E"},
    {{0x9C, 0x83, 0xBF}, GRADE_MED,  true,  "PRO-VISION",   "OUI 9C:83:BF"},
    {{0x48, 0x46, 0x8D}, GRADE_MED,  true,  "Zepcam",       "OUI 48:46:8D"},
    {{0x00, 0x24, 0x39}, GRADE_MED,  true,  "DigitalBarr",  "OUI 00:24:39"},
    // LOW - BLE public address only
    {{0xE4, 0x05, 0x40}, GRADE_LOW,  false, "Axon-Body",    "OUI E4:05:40"},
    {{0x28, 0x24, 0xFF}, GRADE_LOW,  false, "Axon-Signal",  "OUI 28:24:FF"},
};

static const uint16_t AXON_UUIDS[3] = {0xFC81, 0xFE6B, 0xFE6C};
static const char* AXON_UUID_REASONS[3] = {"UUID FC81", "UUID FE6B", "UUID FE6C"};

struct SsidRule {
    const char* prefix;
    const char* label;
    const char* reason;
};

static const SsidRule SSID_RULES[] = {
    {"AB2-",  "Axon-Body2", "SSID AB2-"},
    {"AB3-",  "Axon-Body3", "SSID AB3-"},
    {"AB4-",  "Axon-Body4", "SSID AB4-"},
    {"AXON-", "Axon-Field", "SSID AXON-"},
};

static Hit hits[AX_MAX_HITS];
static int hitCount = 0;
static int currentIndex = 0;
static int listStartIndex = 0;

static bool initialized = false;
static bool exitRequested = false;
static bool scanning = false;
static uint8_t scanPhase = SCAN_IDLE;
static bool detailView = false;
static bool alertFlash = false;
static unsigned long lastCycleEnd = 0;
static unsigned long alertStart = 0;
static unsigned long lastRedraw = 0;
static int totalScans = 0;
static bool uiDirty = true;
static bool bleInitialized = false;
static bool heapAfterFirstScan = false;

static BLEScan* pAxScan = nullptr;

// ===========================================================================
// HELPERS
// ===========================================================================

static String macToStr(const uint8_t* mac) {
    char buf[18];
    snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return String(buf);
}

static const char* gradeChar(uint8_t grade) {
    if (grade == GRADE_HIGH) return "H";
    if (grade == GRADE_MED) return "M";
    return "L";
}

static const char* gradeStr(uint8_t grade) {
    if (grade == GRADE_HIGH) return "HIGH";
    if (grade == GRADE_MED) return "MED";
    return "LOW";
}

static uint16_t gradeColor(uint8_t grade) {
    if (grade == GRADE_HIGH) return HALEHOUND_HOTPINK;
    if (grade == GRADE_MED) return HALEHOUND_YELLOW;
    return HALEHOUND_GUNMETAL;
}

static const char* proximityStr(int rssi) {
    if (rssi > -40) return "< 1m";
    if (rssi > -55) return "1-3m";
    if (rssi > -70) return "3-8m";
    if (rssi > -85) return "8-15m";
    return "> 15m";
}

static void formatAge(unsigned long ageMs, char* buf, size_t len) {
    unsigned long secs = ageMs / 1000;
    if (secs < 60) snprintf(buf, len, "%lus", secs);
    else snprintf(buf, len, "%lum", secs / 60);
}

static int liveCount() {
    unsigned long now = millis();
    int count = 0;
    for (int i = 0; i < hitCount; i++) {
        if (now - hits[i].lastSeen < AX_STALE_MS) count++;
    }
    return count;
}

static void applyMatch(Match& best, int grade, const char* label, const char* reason) {
    if (grade > best.grade) {
        best.grade = grade;
        best.label = label;
        best.reason = reason;
    }
}

static bool containsCI(const std::string& s, const char* needle) {
    size_t nlen = strlen(needle);
    if (s.size() < nlen) return false;
    for (size_t i = 0; i + nlen <= s.size(); i++) {
        bool ok = true;
        for (size_t j = 0; j < nlen; j++) {
            if (tolower((unsigned char)s[i + j]) != tolower((unsigned char)needle[j])) {
                ok = false;
                break;
            }
        }
        if (ok) return true;
    }
    return false;
}

static bool payloadContains(const uint8_t* payload, size_t len, const char* needle) {
    size_t nlen = strlen(needle);
    if (!payload || len < nlen) return false;
    for (size_t i = 0; i + nlen <= len; i++) {
        if (memcmp(payload + i, needle, nlen) == 0) return true;
    }
    return false;
}

static void checkOui(const uint8_t* mac, bool isWifi, Match& best) {
    for (size_t i = 0; i < sizeof(OUI_RULES) / sizeof(OUI_RULES[0]); i++) {
        const OuiRule& r = OUI_RULES[i];
        if (isWifi && !r.wifi) continue;
        if (memcmp(mac, r.oui, 3) == 0) {
            applyMatch(best, r.grade, r.label, r.reason);
        }
    }
}

static void checkServiceUuid(BLEUUID uuid, Match& best) {
    if (uuid.bitSize() != 16) return;
    for (int i = 0; i < 3; i++) {
        if (uuid.equals(BLEUUID(AXON_UUIDS[i]))) {
            applyMatch(best, GRADE_HIGH, "Axon", AXON_UUID_REASONS[i]);
        }
    }
}

// Find hit by (source, mac), returns index or -1
static int findHit(uint8_t source, const uint8_t* mac) {
    for (int i = 0; i < hitCount; i++) {
        if (hits[i].source == source && memcmp(hits[i].mac, mac, 6) == 0) return i;
    }
    return -1;
}

static bool recordHit(uint8_t source, const uint8_t* mac, int rssi, const Match& m) {
    int idx = findHit(source, mac);
    if (idx >= 0) {
        Hit& h = hits[idx];
        h.rssi = rssi;
        h.lastSeen = millis();
        h.isNew = false;
        // Upgrade strong hits only, never downgrade
        if (m.grade > h.grade) {
            h.grade = m.grade;
            h.label = m.label;
            h.reason = m.reason;
        }
        return false;
    }
    if (hitCount >= AX_MAX_HITS) return false;

    Hit& h = hits[hitCount];
    memcpy(h.mac, mac, 6);
    h.source = source;
    h.grade = m.grade;
    h.label = m.label;
    h.reason = m.reason;
    h.rssi = rssi;
    h.firstSeen = millis();
    h.lastSeen = h.firstSeen;
    h.isNew = true;
    hitCount++;
    return true;
}

// ===========================================================================
// UI DRAWING
// ===========================================================================

static int refreshIconX() {
    return SCREEN_WIDTH - 30;
}

static void drawIconBar() {
    tft.drawLine(0, 19, SCREEN_WIDTH, 19, HALEHOUND_MAGENTA);
    tft.fillRect(0, 20, SCREEN_WIDTH, 16, HALEHOUND_PANEL);
    tft.drawBitmap(10, 20, bitmap_icon_go_back, AX_ICON_SIZE, AX_ICON_SIZE, HALEHOUND_MAGENTA);
    tft.drawBitmap(refreshIconX(), 20, bitmap_icon_undo, AX_ICON_SIZE, AX_ICON_SIZE, HALEHOUND_MAGENTA);
    tft.drawLine(0, 36, SCREEN_WIDTH, 36, HALEHOUND_HOTPINK);
}

static void drawTitle() {
    tft.drawLine(0, 38, SCREEN_WIDTH, 38, HALEHOUND_HOTPINK);
    drawGlitchTitle(58, "AXON");
    tft.drawLine(0, 62, SCREEN_WIDTH, 62, HALEHOUND_HOTPINK);
}

static void drawListHeader() {
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_VIOLET);
    tft.setCursor(5, 67);
    tft.printf("HITS: %d", hitCount);
    tft.setCursor(60, 67);
    tft.printf("LIVE: %d", liveCount());

    char right[16];
    if (scanning) {
        strcpy(right, scanPhase == SCAN_WIFI ? "SCAN WiFi" : "SCAN BLE");
    } else {
        snprintf(right, sizeof(right), "SCANS: %d", totalScans);
    }
    tft.setTextColor(scanning ? HALEHOUND_HOTPINK : HALEHOUND_VIOLET);
    tft.setCursor(SCREEN_WIDTH - 5 - (int)strlen(right) * 6, 67);
    tft.print(right);
}

static void drawFooter(const char* text) {
    tft.setTextColor(HALEHOUND_GUNMETAL);
    tft.setCursor(5, SCREEN_HEIGHT - 12);
    tft.print(text);
}

static void drawHitList() {
    tft.fillRect(0, 63, SCREEN_WIDTH, SCREEN_HEIGHT - 63, HALEHOUND_BLACK);
    drawListHeader();

    if (hitCount == 0) {
        tft.setTextColor(HALEHOUND_MAGENTA);
        tft.setCursor(10, 100);
        tft.print("No body cameras detected");
        tft.setTextColor(HALEHOUND_GUNMETAL);
        tft.setCursor(10, 120);
        tft.print("Scanning BLE + WiFi...");
        drawFooter("UP/DN=Nav SELECT=Details");
        return;
    }

    unsigned long now = millis();
    int y = 80;
    for (int i = 0; i < AX_MAX_VISIBLE && i + listStartIndex < hitCount; i++) {
        int idx = i + listStartIndex;
        Hit& h = hits[idx];
        bool stale = (now - h.lastSeen) >= AX_STALE_MS;

        if (idx == currentIndex) {
            tft.fillRect(0, y - 2, SCREEN_WIDTH, AX_LINE_HEIGHT, HALEHOUND_DARK);
        }

        // Confidence
        tft.setTextColor(gradeColor(h.grade));
        tft.setCursor(4, y + 2);
        tft.print(gradeChar(h.grade));

        // Source
        tft.setTextColor(stale ? HALEHOUND_GUNMETAL : HALEHOUND_VIOLET);
        tft.setCursor(18, y + 2);
        tft.print(h.source == SRC_WIFI ? "W" : "B");

        // Label
        uint16_t labelColor = stale ? HALEHOUND_GUNMETAL
                                    : ((idx == currentIndex) ? HALEHOUND_HOTPINK : HALEHOUND_MAGENTA);
        tft.setTextColor(labelColor);
        tft.setCursor(32, y + 2);
        tft.print(h.label);

        // Age (right-aligned before RSSI)
        char age[10];
        formatAge(now - h.lastSeen, age, sizeof(age));
        tft.setTextColor(stale ? HALEHOUND_GUNMETAL : HALEHOUND_BRIGHT);
        tft.setCursor(SCREEN_WIDTH - 56 - (int)strlen(age) * 6, y + 2);
        tft.print(age);

        // RSSI
        tft.setTextColor(stale ? HALEHOUND_GUNMETAL : HALEHOUND_BRIGHT);
        tft.setCursor(SCREEN_WIDTH - 52, y + 2);
        tft.printf("%ddB", h.rssi);

        // New indicator
        if (h.isNew) {
            tft.fillCircle(SCREEN_WIDTH - 8, y + 5, 3, HALEHOUND_HOTPINK);
        }

        y += AX_LINE_HEIGHT;
    }

    drawFooter("UP/DN=Nav SELECT=Details");
}

static void drawHitDetail() {
    tft.fillRect(0, 63, SCREEN_WIDTH, SCREEN_HEIGHT - 63, HALEHOUND_BLACK);
    if (hitCount == 0 || currentIndex >= hitCount) return;

    Hit& h = hits[currentIndex];
    int y = 72;

    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, y);
    tft.print(h.source == SRC_WIFI ? "BSSID: " : "MAC: ");
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.print(macToStr(h.mac));
    y += 18;

    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, y);
    tft.print("Source: ");
    tft.setTextColor(HALEHOUND_BRIGHT);
    tft.print(h.source == SRC_WIFI ? "WiFi" : "BLE");
    y += 18;

    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, y);
    tft.print("Type: ");
    tft.setTextColor(HALEHOUND_BRIGHT);
    tft.print(h.label);
    y += 18;

    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, y);
    tft.print("Confidence: ");
    tft.setTextColor(gradeColor(h.grade));
    tft.print(gradeStr(h.grade));
    y += 18;

    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, y);
    tft.print("Signature: ");
    tft.setTextColor(HALEHOUND_VIOLET);
    tft.print(h.reason);
    y += 18;

    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, y);
    tft.print("RSSI: ");
    tft.setTextColor(HALEHOUND_BRIGHT);
    tft.printf("%d dBm (%s)", h.rssi, proximityStr(h.rssi));
    y += 18;

    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, y);
    tft.print("First seen: ");
    tft.setTextColor(HALEHOUND_BRIGHT);
    unsigned long elapsed = (millis() - h.firstSeen) / 1000;
    if (elapsed < 60) {
        tft.printf("%lus ago", elapsed);
    } else {
        tft.printf("%lum %lus ago", elapsed / 60, elapsed % 60);
    }
    y += 18;

    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, y);
    tft.print("Last seen: ");
    tft.setTextColor(HALEHOUND_BRIGHT);
    tft.printf("%lus ago", (millis() - h.lastSeen) / 1000);

    drawFooter("BACK=Return to list");
}

static void drawAlertFlash() {
    if (!alertFlash) return;
    if (millis() - alertStart > 800) {
        alertFlash = false;
        return;
    }
    bool on = ((millis() - alertStart) / 100) % 2 == 0;
    uint16_t color = on ? HALEHOUND_HOTPINK : HALEHOUND_BLACK;
    tft.drawRect(0, 63, SCREEN_WIDTH, 3, color);
    tft.drawRect(0, SCREEN_HEIGHT - 15, SCREEN_WIDTH, 3, color);
}

// ===========================================================================
// SCANNING
// ===========================================================================

// ---------------------------------------------------------------------------
// BLE callback path (Bluetooth task) -> fixed ring queue -> loop task
// ---------------------------------------------------------------------------

static void matchBleDevice(BLEAdvertisedDevice& device, Match& best) {
    // HIGH: BWCDEVICE in raw payload, forward or reversed
    uint8_t* payload = device.getPayload();
    size_t payloadLen = device.getPayloadLength();
    if (payloadContains(payload, payloadLen, "BWCDEVICE") ||
        payloadContains(payload, payloadLen, "ECIVEDCWB")) {
        applyMatch(best, GRADE_HIGH, "Axon-BWC", "BWCDEVICE tag");
    }

    // HIGH: service UUIDs (advertised + service-data)
    for (int s = 0; s < device.getServiceUUIDCount(); s++) {
        checkServiceUuid(device.getServiceUUID(s), best);
    }
    for (int s = 0; s < device.getServiceDataUUIDCount(); s++) {
        checkServiceUuid(device.getServiceDataUUID(s), best);
    }

    // HIGH: manufacturer company ID 0x034D (little-endian 4D 03)
    if (device.haveManufacturerData()) {
        std::string mfg = device.getManufacturerData();
        if (mfg.length() >= 2 &&
            (uint8_t)mfg[0] == 0x4D && (uint8_t)mfg[1] == 0x03) {
            applyMatch(best, GRADE_HIGH, "Axon", "Company 034D");
        }
    }

    // HIGH: name contains BodyWorn (active scan gets scan-response names)
    if (device.haveName() && containsCI(device.getName(), "BodyWorn")) {
        applyMatch(best, GRADE_HIGH, "BodyWorn", "Name BodyWorn");
    }

    // OUI rules only for PUBLIC addresses
    uint8_t mac[6];
    memcpy(mac, *device.getAddress().getNative(), 6);
    if (device.getAddressType() == BLE_ADDR_TYPE_PUBLIC) {
        checkOui(mac, false, best);
    }
}

struct BleQueueRec {
    uint8_t mac[6];
    int8_t rssi;
    uint8_t grade;
    const char* label;
    const char* reason;
};

static BleQueueRec bleQueue[AX_BLE_QUEUE_SIZE];
static volatile uint8_t bleQueueHead = 0;
static volatile uint8_t bleQueueTail = 0;
static portMUX_TYPE bleQueueMux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool bleScanDone = false;
static volatile bool bleActive = false;

static void pushBleRecord(const uint8_t* mac, int rssi, const Match& m) {
    portENTER_CRITICAL(&bleQueueMux);
    if (bleActive) {
        uint8_t next = (uint8_t)((bleQueueHead + 1) % AX_BLE_QUEUE_SIZE);
        if (next != bleQueueTail) {  // drop when full
            BleQueueRec& rec = bleQueue[bleQueueHead];
            memcpy(rec.mac, mac, 6);
            rec.rssi = (int8_t)rssi;
            rec.grade = (uint8_t)m.grade;
            rec.label = m.label;
            rec.reason = m.reason;
            bleQueueHead = next;
        }
    }
    portEXIT_CRITICAL(&bleQueueMux);
}

static void clearBleQueue() {
    portENTER_CRITICAL(&bleQueueMux);
    bleQueueHead = 0;
    bleQueueTail = 0;
    portEXIT_CRITICAL(&bleQueueMux);
}

class AxonBleCallbacks : public BLEAdvertisedDeviceCallbacks {
public:
    void onResult(BLEAdvertisedDevice advertisedDevice) override {
        if (!bleActive) return;
        Match best = {-1, nullptr, nullptr};
        matchBleDevice(advertisedDevice, best);
        if (best.grade < 0) return;
        uint8_t mac[6];
        memcpy(mac, *advertisedDevice.getAddress().getNative(), 6);
        pushBleRecord(mac, advertisedDevice.getRSSI(), best);
    }
};

static AxonBleCallbacks axonBleCallbacks;

static void bleScanDoneCallback(BLEScanResults results) {
    (void)results;
    if (bleActive) bleScanDone = true;
}

// Runs in the loop task: never touch hits[]/TFT/Serial from the BLE callback
static void drainBleQueue() {
    for (;;) {
        BleQueueRec rec;
        bool has = false;
        portENTER_CRITICAL(&bleQueueMux);
        if (bleQueueTail != bleQueueHead) {
            rec = bleQueue[bleQueueTail];
            bleQueueTail = (uint8_t)((bleQueueTail + 1) % AX_BLE_QUEUE_SIZE);
            has = true;
        }
        portEXIT_CRITICAL(&bleQueueMux);
        if (!has) break;

        Match m = {(int)rec.grade, rec.label, rec.reason};
        if (recordHit(SRC_BLE, rec.mac, rec.rssi, m)) {
            alertFlash = true;
            alertStart = millis();
            #if CYD_DEBUG
            Serial.printf("[AXON] NEW BLE %s %s (%s) RSSI:%d\n",
                          macToStr(rec.mac).c_str(), rec.label, rec.reason, rec.rssi);
            #endif
        }
        uiDirty = true;
    }
}

static void processWifiResults(int n) {
    bool foundNew = false;

    for (int i = 0; i < n; i++) {
        uint8_t* bssid = WiFi.BSSID(i);
        if (!bssid) continue;

        Match best = {-1, nullptr, nullptr};

        // HIGH: SSID prefixes
        String ssid = WiFi.SSID(i);
        for (size_t r = 0; r < sizeof(SSID_RULES) / sizeof(SSID_RULES[0]); r++) {
            const char* prefix = SSID_RULES[r].prefix;
            size_t plen = strlen(prefix);
            if (ssid.length() >= (int)plen &&
                strncasecmp(ssid.c_str(), prefix, plen) == 0) {
                applyMatch(best, GRADE_HIGH, SSID_RULES[r].label, SSID_RULES[r].reason);
            }
        }

        checkOui(bssid, true, best);

        if (best.grade < 0) continue;
        if (recordHit(SRC_WIFI, bssid, WiFi.RSSI(i), best)) {
            foundNew = true;
            #if CYD_DEBUG
            Serial.printf("[AXON] NEW WiFi %s %s (%s) RSSI:%d\n",
                          macToStr(bssid).c_str(), best.label, best.reason, WiFi.RSSI(i));
            #endif
        }
    }

    if (foundNew) {
        alertFlash = true;
        alertStart = millis();
        uiDirty = true;
    }
}

// ---------------------------------------------------------------------------
// Non-blocking scan state machine
// ---------------------------------------------------------------------------

static void startBleScan() {
    scanPhase = SCAN_BLE;
    scanning = true;
    bleScanDone = false;
    bleActive = true;
    uiDirty = true;

    if (!pAxScan || !pAxScan->start(AX_SCAN_DURATION, bleScanDoneCallback, false)) {
        #if CYD_DEBUG
        Serial.println("[AXON] BLE scan start failed");
        #endif
        bleActive = false;
        scanPhase = SCAN_IDLE;
        scanning = false;
        lastCycleEnd = millis();
        uiDirty = true;
        return;
    }
    totalScans++;
}

static void startWifiScan() {
    scanPhase = SCAN_WIFI;
    scanning = true;
    uiDirty = true;

    if (WiFi.scanNetworks(true, true) == WIFI_SCAN_FAILED) {
        #if CYD_DEBUG
        Serial.println("[AXON] WiFi scan start failed");
        #endif
        scanPhase = SCAN_IDLE;
        scanning = false;
        lastCycleEnd = millis();
        uiDirty = true;
    }
}

static void updateScanState() {
    if (scanPhase == SCAN_IDLE) {
        if (millis() - lastCycleEnd >= AX_RESCAN_INTERVAL) {
            startBleScan();
        }
    } else if (scanPhase == SCAN_BLE) {
        if (bleScanDone) {
            bleScanDone = false;
            bleActive = false;
            startWifiScan();
        }
    } else if (scanPhase == SCAN_WIFI) {
        int16_t n = WiFi.scanComplete();
        if (n == WIFI_SCAN_RUNNING) return;
        if (n >= 0) {
            if (n > 0) processWifiResults(n);
            WiFi.scanDelete();
            #if CYD_DEBUG
            if (!heapAfterFirstScan) {
                heapAfterFirstScan = true;
                Serial.printf("[AXON] heap after first scan: %u\n", ESP.getFreeHeap());
            }
            #endif
        } else {  // WIFI_SCAN_FAILED
            #if CYD_DEBUG
            Serial.println("[AXON] WiFi scan failed");
            #endif
            WiFi.scanDelete();
        }
        scanPhase = SCAN_IDLE;
        scanning = false;
        lastCycleEnd = millis();
        uiDirty = true;
    }
}

// ===========================================================================
// SETUP AND LOOP
// ===========================================================================

void setup() {
    if (initialized) return;

    #if CYD_DEBUG
    Serial.println("[AXON] Initializing detector...");
    #endif

    hitCount = 0;
    currentIndex = 0;
    listStartIndex = 0;
    totalScans = 0;
    exitRequested = false;
    detailView = false;
    alertFlash = false;
    scanPhase = SCAN_IDLE;
    scanning = false;
    bleScanDone = false;
    bleActive = false;
    uiDirty = true;
    lastRedraw = 0;
    lastCycleEnd = 0;
    heapAfterFirstScan = false;
    clearBleQueue();

    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawIconBar();
    drawTitle();

    // Tear down WiFi before BLE init
    WiFi.mode(WIFI_OFF);
    delay(50);

    releaseClassicBtMemory();
    BLEDevice::init("");
    bleInitialized = true;
    delay(150);

    pAxScan = BLEDevice::getScan();
    if (!pAxScan) {
        #if CYD_DEBUG
        Serial.println("[AXON] ERROR: getScan() returned NULL");
        #endif
        tft.setTextColor(HALEHOUND_HOTPINK);
        tft.setCursor(10, 100);
        tft.print("BLE INIT FAILED");
        exitRequested = true;
        return;
    }
    pAxScan->setActiveScan(true);  // active scan: scan-response names (BodyWorn)
    pAxScan->setInterval(100);
    pAxScan->setWindow(99);
    pAxScan->setAdvertisedDeviceCallbacks(&axonBleCallbacks, true, true);

    // Bring WiFi up once and keep it in STA mode for the detector lifetime
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    #if CYD_DEBUG
    Serial.printf("[AXON] heap after wifi init: %u\n", ESP.getFreeHeap());
    #endif

    initialized = true;

    // First cycle starts non-blocking from setup
    startBleScan();
    waitForTouchRelease();

    #if CYD_DEBUG
    Serial.println("[AXON] Detector ready");
    #endif
}

void loop() {
    if (!initialized) return;

    touchButtonsUpdate();
    drainBleQueue();
    updateScanState();

    static unsigned long lastIconTap = 0;
    if (millis() - lastIconTap > 200) {
        uint16_t tx, ty;
        if (getTouchPoint(&tx, &ty)) {
            if (ty >= 20 && ty <= 36) {
                int rx = refreshIconX();
                if (tx >= 10 && tx < 26) {
                    if (detailView) {
                        detailView = false;
                        uiDirty = true;
                    } else {
                        exitRequested = true;
                    }
                    lastIconTap = millis();
                    return;
                }
                else if (tx >= rx && tx < rx + AX_ICON_SIZE) {
                    if (scanPhase == SCAN_IDLE) startBleScan();
                    lastIconTap = millis();
                    return;
                }
            }
        }
    }

    if (buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
        if (detailView) {
            detailView = false;
            uiDirty = true;
        } else {
            exitRequested = true;
        }
        return;
    }

    if (detailView) {
        if (buttonPressed(BTN_LEFT)) {
            detailView = false;
            uiDirty = true;
        }
    } else {
        if (buttonPressed(BTN_UP)) {
            if (currentIndex > 0) {
                currentIndex--;
                if (currentIndex < listStartIndex) listStartIndex--;
                uiDirty = true;
            }
        }

        if (buttonPressed(BTN_DOWN)) {
            if (currentIndex < hitCount - 1) {
                currentIndex++;
                if (currentIndex >= listStartIndex + AX_MAX_VISIBLE) listStartIndex++;
                uiDirty = true;
            }
        }

        if (buttonPressed(BTN_RIGHT) || buttonPressed(BTN_SELECT)) {
            if (hitCount > 0) {
                detailView = true;
                uiDirty = true;
            }
        }

        int touched = getTouchedMenuItem(80, AX_LINE_HEIGHT,
                                        min(AX_MAX_VISIBLE, hitCount - listStartIndex));
        if (touched >= 0) {
            currentIndex = listStartIndex + touched;
            detailView = true;
            uiDirty = true;
        }
    }

    // Redraw on UI changes and on a periodic timer for ages/LIVE/stale colours
    if (uiDirty || millis() - lastRedraw >= AX_REDRAW_MS) {
        lastRedraw = millis();
        uiDirty = false;
        if (detailView) drawHitDetail(); else drawHitList();
    }

    drawAlertFlash();
}

bool isExitRequested() { return exitRequested; }

void cleanup() {
    scanPhase = SCAN_IDLE;
    scanning = false;
    uiDirty = false;
    bleActive = false;
    bleScanDone = false;

    if (pAxScan) pAxScan->setAdvertisedDeviceCallbacks(nullptr, false);
    if (pAxScan) pAxScan->stop();
    if (bleInitialized) {
        BLEDevice::deinit(false);
        bleInitialized = false;
    }
    pAxScan = nullptr;
    WiFi.scanDelete();
    WiFi.disconnect();
    WiFi.mode(WIFI_OFF);

    clearBleQueue();
    bleScanDone = false;
    initialized = false;
    exitRequested = false;
    hitCount = 0;

    #if CYD_DEBUG
    Serial.println("[AXON] Cleanup complete");
    #endif
}

}  // namespace AxonDetect
