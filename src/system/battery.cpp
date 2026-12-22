// ═══════════════════════════════════════════════════════════════════════════
// HailCat Battery Indicator (E32R28T / E32R35T — TP4854 charge IC)
// Reads the 1S LiPo cell voltage on CYD_BATTERY_ADC and draws it in the
// status bar. Compiled out entirely on boards without battery hardware.
// ═══════════════════════════════════════════════════════════════════════════

#include "battery.h"

#if CYD_HAS_BATTERY

#include "shared.h"
#include "utils.h"

#define BATTERY_SAMPLES 16
#define BATTERY_MV_MIN  2500   // below = floating pin / no cell
#define BATTERY_MV_MAX  4500   // above = divider fault; headroom for charge voltage

// Resting LiPo cell voltage vs state of charge (approximate, 1S).
// Interpolate linearly between adjacent entries.
static const struct { uint16_t mv; uint8_t pct; } LIPO_CURVE[] = {
    {4200, 100}, {4100, 90}, {4000, 80}, {3900, 70}, {3850, 60},
    {3800, 50},  {3750, 40}, {3700, 30}, {3650, 20}, {3600, 10},
    {3450, 5},   {3300, 0},
};

static uint8_t lipoPercent(uint16_t mv) {
    const size_t n = sizeof(LIPO_CURVE) / sizeof(LIPO_CURVE[0]);

    if (mv >= LIPO_CURVE[0].mv) return LIPO_CURVE[0].pct;
    for (size_t i = 1; i < n; i++) {
        if (mv >= LIPO_CURVE[i].mv) {
            uint16_t hiMv = LIPO_CURVE[i - 1].mv, loMv = LIPO_CURVE[i].mv;
            uint8_t hiPct = LIPO_CURVE[i - 1].pct, loPct = LIPO_CURVE[i].pct;
            return loPct + (uint8_t)(((uint32_t)(mv - loMv) * (hiPct - loPct)) / (hiMv - loMv));
        }
    }
    return LIPO_CURVE[n - 1].pct;   // <= 3300 mV
}

bool batteryRead(uint16_t &millivolts, uint8_t &percent) {
    // analogReadMilliVolts applies the factory eFuse calibration (core 2.x).
    (void)analogReadMilliVolts(CYD_BATTERY_ADC);   // discard first read after channel switch

    uint32_t sum = 0;
    for (int i = 0; i < BATTERY_SAMPLES; i++) {
        sum += analogReadMilliVolts(CYD_BATTERY_ADC);
    }
    // Divider is runtime-configurable (Settings > Battery Divider).
    // Stored ×10, so 20 means 2.0:1. Integer math keeps the hot path float-free.
    uint16_t div = batteryDividerX10;
    if (div < 10 || div > 100) div = 20;   // sane range 1.0 .. 10.0

    uint32_t avg = sum / BATTERY_SAMPLES;
    uint16_t mv = (uint16_t)((avg * div) / 10);

    if (mv < BATTERY_MV_MIN || mv > BATTERY_MV_MAX) return false;

    millivolts = mv;
    percent = lipoPercent(mv);
    return true;
}

// Status-bar text: "4.1V/93%", or "bat: ?" when the reading is implausible.
void drawBatteryIndicator(int x, int y) {
    uint16_t mv;
    uint8_t pct;

    // Always draw something — a silent no-draw is what hid this bug.
    if (!batteryRead(mv, pct)) {
        tft.setTextColor(HALEHOUND_GUNMETAL);
        tft.setTextSize(1);
        tft.setCursor(x, y);
        tft.print("bat: ?");
        return;
    }

    uint16_t color = (pct > 50) ? HALEHOUND_GREEN
                   : (pct >= 20) ? HALEHOUND_MAGENTA
                                 : TFT_RED;

    // Format as "4.1V/93%"
    char buf[20];
    snprintf(buf, sizeof(buf), "%u.%uV/%u%%",
             (unsigned)(mv / 1000), (unsigned)((mv % 1000) / 100),
             (unsigned)pct);

    tft.setTextColor(color);
    tft.setTextSize(1);
    tft.setCursor(x, y);
    tft.print(buf);
}

#endif // CYD_HAS_BATTERY
