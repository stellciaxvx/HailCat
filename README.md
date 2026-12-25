```
 ▄▄▄▄ ▄▄▄▄   ▄▄▄▄▄▄▄▄▄  ▄▄▄▄▄  ▄▄▄▄        ▄▄▄▄▄▄▄▄▄▄  ▄▄▄▄▄▄▄▄▄   ▄▄▄▄▄▄▄▄▄▄
█████ █████ █▄███████▄█ █████ █████       █▄█████████ █▄███████▄█ ███████████
█▓▓▓█ █▓▓▓█ █▓▓▓▓▓▓▓▓▓█ █▓▓▓█ █▓▓▓█       █▓▓▓▓▓▓▓▓▓█ █▓▓▓▓▓▓▓▓▓█ █▓▓▓▓▓▓▓▓▓█
█▒▒▒█ █▒▒▒█ █▒▒▒█▀█▒▒▒█ █▒▒▒█ █▒▒▒█       █▒▒▒█▀█▒▒▒█ █▒▒▒█▀█▒▒▒█ █▒▒▒█▀█▒▒▒█
█░░░█▄█░░░█ █░░░█▄█░░░█ █░░░█ █░░░█       █░░░█ ▀▀▀▀▀ █░░░█▄█░░░█ █░░░█ ▀▀▀▀▀
█░░░░░░░░░█ █░░░░░░░░░█ █░░░█ █░░░█ ▄▄▄▄▄ █░░░█ ▄▄▄▄▄ █░░░░░░░░░█ █░░░█      
█▒▒▒▒▒▒▒▒▒█ █▒▒▒▒▒▒▒▒▒█ █▒▒▒█ █▒▒▒█▄█▒▒▒█ █▒▒▒█▄█▒▒▒█ █▒▒▒▒▒▒▒▒▒█ █▒▒▒█      
█▓▓▓█▀█▓▓▓█ █▓▓▓█▀█▓▓▓█ █▓▓▓█ █▓▓▓▓▓▓▓▓▓█ █▓▓▓▓▓▓▓▓▓█ █▓▓▓█▀█▓▓▓█ █▓▓▓█      
█████ █████ █████ █████ █████ ███████████ ███████████ █████ █████ █████      
▀▀▀▀▀ ▀▀▀▀▀ ▀▀▀▀▀ ▀▀▀▀▀ ▀▀▀▀▀ ▀▀▀▀▀▀▀▀▀▀▀ ▀▀▀▀▀▀▀▀▀▀▀ ▀▀▀▀▀ ▀▀▀▀▀ ▀▀▀▀▀      
```

<h1 align="center">HailCat</h1>
<h3 align="center">Open Source <b>Now</b>,</h3>
<h3 align="center">Open Source <b>Forever</b>.</h3>

**ESP32-CYD Offensive Security Testing Firmware**

Version **v0.1.0** (HailCat)
By [Stella](https://github.com/stellciaxvx)

---

<h2 align="center">--- Overview ---</h1>

HailCat is a multi-protocol wireless testing toolkit for ESP32 "Cheap Yellow Display"
boards. It combines WiFi, Bluetooth LE, 2.4 GHz, SubGHz, and NFC/RFID attacks with
GPS wardriving, passive jamming detection, and a touch-driven UI — all on a single
$15 dev board with external radios.

Forked from HaleHound-CYD and open-sourced under MIT. See [Credits](#credits).


> [!WARNING]
> This project is intended for **educational and research purposes only**. Use only on networks and devices you own or have explicit permission to test. Unauthorized use may violate local laws.

---

<details>
<summary><strong>Hardware Requirements</strong></summary>

## Supported Boards

| Board | Build Target | Display | Touch | Status |
|-------|-------------|---------|-------|--------|
| ESP32-2432S028 (2.8") | `esp32-cyd` | 240x320 ILI9341 | XPT2046 Resistive | Supported |
| QDtech E32R35T (3.5") | `esp32-e32r35t` | 320x480 ST7796 | XPT2046 Resistive | Supported |
| QDtech E32R28T (2.8") | `esp32-e32r28t` | 240x320 ILI9341 | XPT2046 Resistive | **Fully Tested** |
| NM-RF-Hat (2.8") | `esp32-cyd-hat` | 240x320 ILI9341 | XPT2046 Resistive | Supported |
For more details refer to wiki

---

### External Modules (All Required for Full Functionality)

| Module | Model | Purpose |
|--------|-------|---------|
| SubGHz Radio | CC1101 HW-863 (red board) | 300-928 MHz signal capture/replay/jam |
| 2.4GHz Radio | NRF24L01+PA+LNA | WiFi/BLE/Zigbee jamming, MouseJack |
| NFC/RFID | PN532 V3 (Elechouse) | 13.56 MHz card scan/read/clone/brute |
| GPS | GT-U7 or NEO-6M | Wardriving, location logging |

### Optional

| Component | Purpose |
|-----------|---------|
| 10uF capacitor | NRF24 power stability (across VCC/GND at module) |
| MicroSD card | Payload storage, PCAP saves, wardriving logs |
| LiPo battery + boost converter | Portable operation |
| External antenna (u.FL) | Extended range (if using ESP32-WROOM-32UE) |

</details>
<details>
<summary><strong>Menu Tree</strong></summary>

```
HailCat v0.1.0
│
├── WiFi ──────────────────────────────────────────────────
│   ├── Packet Monitor ......... Real-time 802.11 frame capture
│   ├── Beacon Spammer ......... Flood SSIDs (custom or random)
│   ├── WiFi Deauther .......... Target deauth with network scan
│   ├── Probe Sniffer .......... Capture probe requests → Evil Twin
│   ├── WiFi Scanner ........... Scan APs → Tap-to-Deauth/Clone
│   ├── Captive Portal ......... GARMR Evil Twin credential harvest
│   ├── Station Scanner ........ Enumerate connected clients
│   ├── Auth Flood ............. 802.11 auth frame flood attack
│   ├── EAPOL Capture .......... WPA handshake/PMKID capture
│   └── Karma Attack ........... Auto-respond to probe requests
│
├── Bluetooth ─────────────────────────────────────────────
│   ├── BLE Jammer ............. 2.4GHz BLE channel flood (NRF24)
│   ├── BLE Spoofer ............ Multi-platform BLE spam engine
│   ├── BLE Beacon ............. iBeacon / Eddystone transmitter
│   ├── Sniffer ................ Passive BLE advertisement monitor
│   ├── BLE Scanner ............ Discover nearby BLE devices
│   ├── WhisperPair ............ CVE-2025-36911 Fast Pair exploit
│   ├── AirTag Hub ─────────── Apple FindMy attack suite
│   │   ├── Phantom Flood ...... FindMy OF advertisement flood
│   │   ├── AirTag Replay ...... Sniff & replay AirTag identity
│   │   └── Find You ........... Stealth AirTag clone (P-224 keys)
│   └── BLE Ducky .............. BLE HID keyboard injection
│
├── 2.4GHz (NRF24) ───────────────────────────────────────
│   ├── Scanner ................ Channel activity scanner
│   ├── Spectrum Analyzer ...... Visual RF spectrum display
│   ├── NRF Sniffer ............ Promiscuous 2.4GHz packet capture
│   └── MouseJack .............. Wireless keyboard injection
│
├── SubGHz (CC1101) ──────────────────────────────────────
│   ├── Replay Attack .......... Record and replay RF signals
│   ├── Brute Force ............ Automated code generation
│   ├── Spectrum Analyzer ...... SubGHz RF spectrum display
│   └── Saved Profile .......... Load saved signal profiles
│
├── Settings ──────────────────────────────────────────────
│   ├── Brightness ............. Backlight PWM control
│   ├── Screen Timeout ......... 30s / 1m / 2m / 5m / 10m / Never
│   ├── Swap Colors ............ BGR / RGB panel toggle
│   ├── Invert Display ......... Invert panel colors
│   ├── Color Mode ............. Default / Colorblind / High Contrast
│   ├── Rotation ............... Portrait orientation (0°/180°/90CW/90CCW)
│   ├── Device Info ............ Hardware stats
│   ├── Set PIN ................ 4-digit lock PIN (optional)
│   ├── CC1101 Module .......... Standard / E07 PA module toggle
│   ├── About .................. Full-screen about page with armed module list
│   ├── Battery Divider ........ ADC ratio for the battery sense (presets)
│   ├── Enable Jamming ......... Allow Jamming Attack modules (default off)
│   └── Web Password ........... AP WPA2 / web server password (default hailcatfs)
│
├── RFID (PN532) ──────────────────────────────────────────
│   ├── NFC Scanner ............ Detect & identify cards in range
│   ├── Card Reader ............ Read MIFARE block data
│   ├── Card Clone ............. Clone UID to writable card
│   ├── Brute Force ............ MIFARE key bruteforce (A/B)
│   └── Card Emulator .......... Emulate captured card UID
│
├── Jamming ───────────────────────────────────────────────
│   ├── Attack ────────────────────────────────────────────
│   │   ├── WLAN Jammer ........ 2.4GHz broadband disruption
│   │   ├── SubGHz Jammer ...... Wideband SubGHz disruption
│   │   ├── Wifi Jammer ........ Proto Kill — WiFi mode
│   │   ├── Bluetooth Jammer ... Proto Kill — Bluetooth mode
│   │   ├── Video TX Jammer .... Proto Kill — video transmitter mode
│   │   ├── RC Jammer .......... Proto Kill — RC mode
│   │   ├── USB Jammer ......... Proto Kill — USB wireless mode
│   │   ├── Zigbee Jammer ...... Proto Kill — Zigbee mode
│   │   └── NRF24 .............. Proto Kill — NRF24 mode
│   └── Detect ────────────────────────────────────────────
│       ├── WiFi Guardian ...... Detect 802.11 deauth floods
│       ├── SubGHz Sentinel .... Detect SubGHz carrier jamming
│       ├── 2.4GHz Watchdog .... Detect elevated 2.4GHz noise floor
│       └── Full Spectrum ...... Sweep all 85 NRF24 channels
│
├── SIGINT ────────────────────────────────────────────────
│   ├── Wardriving ............. GPS-tagged AP scanning
│   ├── Saved Captures ......... Browse captured handshakes
│   ├── IoT Recon .............. Automated LAN attack suite
│   └── Loot ................... SD-card loot hub (5 categories)
│
├── Counter Surveillance ──────────────────────────────────
│   ├── AirTag Detect ......... FindMy tracker detection
│   └── Lunatic Fringe ......... Multi-platform tracker scanner
│
└── Tools ─────────────────────────────────────────────────
    ├── Serial Monitor ......... UART passthrough terminal
    ├── Update Firmware ........ Flash .bin from SD card
    ├── Touch Calibrate ........ Touchscreen recalibration
    ├── GPS .................... Live satellite view & NMEA data
    ├── Radio Test ............. NRF24 / CC1101 / GPS / PN532 verification
    └── File Server ............ Web file manager over WiFi (AP or STA)
```

**Pagination:** submenus show 10 items per page. The fixed `Back to Main Menu` row at the
bottom carries two page arrows at its right end, `<` and `>` (ASCII: the body font has no
glyphs past 127). Tap `<` for the previous page, `>` for the next; a grey arrow means
there is no page in that direction. Tapping anywhere else on that row goes back.

</details>
<details>
<summary><strong>SD Card Structure</strong></summary>
Insert a MicroSD card (FAT32 formatted) for data capture and OTA updates.

```
/sd/
├── eapol/              ← EAPOL/PMKID captures (.hc22000)
├── wardriving/         ← Wigle-format AP logs
│   └── hailcat_wardrive_20260215.csv
├── wp_loot/            ← WhisperPair attack reports
└── firmware/           ← OTA update binaries
    └── HailCat-CYD-v<version>.bin
```
</details>
<details>
<summary><strong>TX Power Config</strong></summary>
Every attack radio is configured for maximum transmission power.

| Radio | Setting | Power Level | Verified |
|-------|---------|-------------|----------|
| WiFi Beacon Spammer | `esp_wifi_set_max_tx_power(82)` + `WIFI_PS_NONE` | +20.5 dBm | Yes |
| WiFi Deauther | `esp_wifi_set_max_tx_power(82)` + `WIFI_PS_NONE` | +20.5 dBm | Yes |
| NRF24 (all modes) | `RF24_PA_MAX` | +20 dBm (with PA+LNA) | Yes |
| CC1101 Replay | `setPA(12)` | +12 dBm | Yes |
| CC1101 Jammer | `setPA(12)` | +12 dBm | Yes |
| CC1101 Brute Force | `setPA(12)` | +12 dBm | Yes |
| BLE (all modes) | `ESP_PWR_LVL_P9` | +9 dBm | Yes |

Passive-only modules (Packet Monitor, Probe Sniffer, Station Scanner, BLE Scanner) do not set TX power as they only receive.
</details>
<details>
<summary><strong>Project Structure</strong></summary>

```
HailCat/
├── platformio.ini .............. Build configuration
├── README.md ................... Documentation
├── LICENSE ..................... License (see Credits)
├── idf_component.yml ........... ESP-IDF component manifest
│
├── src/ ........................ Firmware sources (all .cpp/.h plus main.ino)
│   ├── main.ino .................... Main firmware, setup/loop
│   ├── cyd_config.h ................ Master pin configuration
│   ├── shared.h .................... Shared state variables (includes theme.h)
│   ├── theme.h / theme.cpp ......... Colour palette and colour modes
│   │
│   ├── ui/ ......................... UI layer extracted from main.ino:
│   │                                ui_state, menu, touch_routing,
│   │                                settings_screens, device_info, hidden_page
│   │
│   ├── wifi_attacks.cpp/h .......... WiFi umbrella header (thin .cpp)
│   ├── wifi/ ....................... One .cpp per WiFi module - Packet Monitor,
│   │                                Beacon Spammer, Deauther, Auth Flood,
│   │                                Deauth Detect, WiFi Scan, Captive Portal,
│   │                                Station Scan, EAPOL Capture, Karma Attack
│   ├── bluetooth_attacks.cpp/h ..... BLE attack umbrella header (thin .cpp)
│   ├── ble/ ........................ One .cpp per BLE module - Spoofer, Beacon,
│   │                                Scanner, AirTag Detect, Lunatic Fringe,
│   │                                Phantom Flood, AirTag Replay, Jammer,
│   │                                Sniffer, WhisperPair, BLE Ducky
│   ├── nrf24_attacks.cpp/h ......... 2.4GHz umbrella header (thin .cpp)
│   ├── nrf24/ ...................... One .cpp per 2.4GHz module - Scanner,
│   │                                Analyzer, WLAN Jammer, Proto Kill,
│   │                                NRF Sniffer, MouseJack
│   ├── subghz_attacks.cpp/h ........ SubGHz umbrella header (thin .cpp)
│   ├── subghz/ ..................... One .cpp per SubGHz module - Replay Attack,
│   │                                SubJammer, SubBrute, SubAnalyzer
│   ├── subconfig.cpp/h ............. CC1101 initialization and SPI setup
│   │
│   ├── rfid_attacks.cpp/h .......... PN532 umbrella header (thin .cpp)
│   ├── rfid/ ....................... One .cpp per RFID module - Scanner,
│   │                                Reader, Clone, Brute Force, Emulator
│   │
│   ├── attacks/ .................... Single-file attack modules - jam_detect
│   │                                (WiFi/BLE/SubGHz jam detection)
│   ├── recon/ ...................... GPS-tagged scanning and network recon - iot_recon
│   │                                (LAN attack suite: subnet scan + cred brute force),
│   │                                wardriving (GPS-tagged AP scan engine),
│   │                                wardriving_screen (wardriving display and UI),
│   │                                gps_module (GPS setup, NMEA parsing, display),
│   │                                gps.h (GPS type definitions)
│   ├── storage/ .................... SD card loot and capture browsing - loot_manager
│   │                                (unified loot hub for SD card attack loot),
│   │                                saved_captures (browse saved handshakes on SD),
│   │                                wp_loot_viewer (WhisperPair loot viewer, /wp_loot/)
│   ├── system/ ..................... Hardware lifecycle and tooling - firmware_update
│   │                                (OTA update from SD card), serial_monitor (UART
│   │                                passthrough terminal), radio_test (SPI radio
│   │                                diagnostics + wiring diagrams), spi_manager (VSPI bus
│   │                                arbitration), subconfig (CC1101 init and SPI setup),
│   │                                nrf24_config (NRF24 init and SPI setup)
│   │
│   ├── touch_buttons.cpp/h ......... Touch input, zones, calibration
│   ├── CYD28_TouchscreenR.cpp/h .... Custom XPT2046 driver (polling mode)
│   ├── utils.cpp/h ................. Glitch text (FreeSans tables from TFT_eSPI), helpers
│   │
│   ├── icon.h/.cpp ................. Menu and module icon bitmaps
│   ├── skull_bg.h/.cpp ............. Background watermark bitmap (1 bpp)
│   ├── nuke_icon.h/.cpp ............ NUKE cloud animation icon
│   ├── portal_pages.h .............. Captive portal HTML pages
│   ├── ble_database.h .............. BLE device name database (PROGMEM)
│   ├── findyou_keys.h .............. Find You P-224 public keys (PROGMEM)
│
├── include/
│   └── User_Setup.h ................ TFT_eSPI display driver config
│
├── assets/
│   ├── background/ ................. Background watermark source (RGBA, alpha = ink)
│   ├── fonts/ ...................... Font source (GL-StellaMystica)
│   └── icons/ ...................... Icon sources (snowflake)
├── docs/
├── tools/
├── Local/
├── flash_package/ .............. Pre-built firmware binaries
└── .pio/ ....................... PlatformIO build artifacts
    └── libdeps/esp32-cyd/ .......... Auto-downloaded libraries
```

</details>


---

<h2 align="center">--- Features ---</h2>

- Offensive Wireless Attack toolkit targeting BLE, WiFi, NRF 2.4GHz, RFIF/NFC and 300-928MHz Devices
- Defensive/Recon systems allowing inspection of wireless communication and detection of suspicious activity
- WarDriving
- SD Card Management

<p align="center">~ WiFi 2.4GHz (5GHz thru esp32 c5 node coming soon:3), BLE, ~<br> ~ NRF 2.4GHz, SubGHz(300-928MHz), NFC, RFID ~</p>


<details>
<summary><strong>All Modules List</strong></summary>

<h3 align="center">Offensive</h3>

#### WiFi Attacks:
|         Module            |    Description           |
|---------------------------|--------------------------|
| Beacon Spammer      | Floods the airspace with fake WiFi network names.|
| Deauth              | Sends deauthentication frames to disconnect all clients from configured AP(s).|
| Evil Twin           | Select any probed SSID to instantly spawn a GARMR Evil Twin captive portal impersonating that network.|
| Captive Portal      | Standalone captive portal that creates a fake AP and captures credentials.|
| Auth Flood          | Overwhelms a target AP's client table by flooding it with 802.11 authentication frames from random MAC addresses.|
| EAPOL Capture       | Captures WPA/WPA2 4-way handshakes and PMKID from nearby networks. Forces a deauthentication to trigger reauthentication, then captures the EAPOL exchange.|
| Karma Attack        | Automatically responds to all probe requests with matching beacon frames, tricking devices into connecting|

#### Bluetooth Attacks:
|         Module            |    Description           |
|---------------------------|--------------------------|
|BLE Jammer           | Floods BLE advertisement channels (37, 38, 39) with garbage data to disrupt nearby BLE connections.|
| BLE Spoofer         | Clones the identity of a nearby BLE device.|
| BLE Beacon          | Broadcasts custom BLE beacon advertisements. Can impersonate AirTags, Tiles, or custom iBeacon/Eddystone payloads.|
| WhisperPair (CVE-2025-36911) | Scans for Google Fast Pair devices and probes for the WhisperPair vulnerability (CVE-2025-36911).|
| Phantom Flood       | Broadcasts fake FindMy OF (Owner-Finding) advertisements with random 28-byte public keys.|
| AirTag Replay       | Captures real AirTag and FindMy BLE advertisements (MAC address + full 31-byte payload), then replays them.|
| FindYou (Stealth AirTag Clone) | Stealth AirTag clone using pre-generated P-224 elliptic curve keypairs. Keys rotate every 15-120 seconds, staying below Apple's anti-stalking detection window.|
| BLE Ducky           | ESP32 acts as a BLE HID keyboard using the ESP32-BLE-Keyboard library.|

#### 2.4GHz NRF24 Attacks:
|         Module            |    Description           |
|---------------------------|--------------------------|
| Mouse Jack          | Keystroke injection into Logitech Unifying, Dell, and Microsoft wireless keyboards via NRF24.|

#### SubGHz CC1101 Attacks:
|         Module            |    Description           |
|---------------------------|--------------------------|
| Replay Attack       | Record a SubGHz signal, then replay it on demand. Works with garage doors, car key fobs (fixed code), gate openers, and other devices operating in the 300-928 MHz range.|
| Brute Force         | Automated code generation for fixed-code systems. Iterates through possible code combinations and transmits each one.|

#### Jamming Attacks:
|         Module            |    Description           |
|---------------------------|--------------------------|
| WLAN Jammer         | Broadband 2.4GHz disruption. The NRF24+PA+LNA rapidly cycles through channels transmitting noise.|
| SubGHz Jammer       | Wideband jamming on configurable SubGHz frequencies.|
| Proto Kill          | Multi-protocol attack suite that combines channel hopping with protocol-specific disruption patterns. Targets specific 2.4GHz protocols with optimized jamming patterns. Attack modes: Wifi, Bluetooth, Video TX, RC, USB, Zigbee, NRF24 (BLE mode stays in the Bluetooth submenu).|
#### RFID/NFC:
|         Module            |    Description           |
|---------------------------|--------------------------|
| Card Scanner        |  Detects and identifies ISO14443A cards in range. Reports UID, SAK, ATQA, and the resolved card type (MIFARE Classic 1K/4K, Ultralight, NTAG, etc.). Live card-flash animation on detection. |
| Card Reader         | Reads MIFARE Classic block data sector by sector with a scrollable hex view. Shows which key unlocked each sector. |
| Card Clone          |Writes a captured UID to a writable "magic" card. Displays source and target side by side. |
| Key Brute Force     | MIFARE Classic key recovery. Tries an 8-key default set (FFFFFFFFFFFF, A0A1A2A3A4A5, etc.) against sector A and B keys. |
| Card Emulate        | Emulates a captured card UID so an external reader sees it as the original card. |
         


<h3 align="center">Defensive/Recon</h3>

#### WiFi Recon:
|         Module            |    Description           |
|---------------------------|--------------------------|
| Wifi Scanner        | Full AP scanner with signal strength bars, channel info, encryption type, and vendor OUI lookup.|
| Packet Monitor      | Puts the WiFi radio into promiscuous mode and displays real-time 802.11 frame statistics.|
| Probe Sniffer       | Captures probe request frames from nearby devices, revealing the SSIDs they're looking for.|
| Station Scanner     | Scans for connected clients (stations) on nearby networks. Shows client MAC, associated AP, and RSSI.|

#### Bluetooth Recon:
|         Module            |    Description           |
|---------------------------|--------------------------|
| BLE Sniffer         | Passive BLE traffic analyzer. Displays advertisement data, RSSI, device names, and manufacturer data in real time.|
| BLE Scanner         | Discovery tool that lists all nearby BLE devices with their names, MAC addresses, RSSI, and advertised services.|
| AirTag Detect       | Passive BLE scanner that detects AirTags, FindMy accessories, and compatible third-party trackers. Filters for Apple manufacturer data (0x4C) with FindMy type bytes (0x12/0x19).|
| Lunatic Fringe      | Scans for commercial BLE tracking devices across all major platforms.|

#### 2.4GHz NRF24 Recon:
|         Module            |    Description           |
|---------------------------|--------------------------|
| Scanner             | Scans all 126 NRF24 channels (2400-2525 MHz) and displays active channel activity.|
| Spectrum Analyzer   | Real-time visual spectrum display of the 2.4GHz band using the NRF24 as a wideband receiver.|
| NRF Sniffer         | Travis Goodspeed promiscuous receive mode on the NRF24L01+PA+LNA. Captures raw 2.4GHz packets from any device.|

#### SubGHz CC1101 Recon:
|         Module            |    Description           |
|---------------------------|--------------------------|
| Spectrum Analyzer   | Real-time SubGHz 300-928MHz spectrum display.|

#### Jamming — Detect:
|         Module            |    Description           |
|---------------------------|--------------------------|
| WiFi Guardian       | Monitors 802.11 traffic in promiscuous mode and counts deauth, disassoc, and beacon frames per second. Alerts when counts exceed thresholds. Flags hidden SSIDs, duplicate networks, and unusual channels. |
| SubGHz Sentinel     |Sweeps 33 SubGHz frequencies on the CC1101 and measures RSSI per band. Detects a continuous carrier — the signature of a SubGHz jammer. |
| 2.4GHz Watchdog     |Sweeps all 85 NRF24 channels with a scanner-style bar graph. Detects elevated noise floor across the band. |
| Full Spectrum       |  Sweeps all 85 NRF24 channels with a scanner-style bar graph. Detects elevated noise floor across the band. |

<h3 align="center">Other</h3>

### SIGINT Operations:
|         Module            |    Description           |
|---------------------------|--------------------------|
| Wardriving         | GPS-tagged WiFi scanning. Scans for access points while recording GPS coordinates, creating a log of every network and its physical location.|
| Loot               |Unified hub for all SD-card loot across five categories: Wardriving, EAPOL, WhisperPair, IoT Recon, and harvested credentials. Wardriving gets a built-in CSV viewer with summary statistics. |

| IoT Recon          | Automated LAN attack suite. Pipeline: WiFi connect → subnet port scan → banner identification → credential brute force (telnet/HTTP/MQTT)

### Tools: 
|         Module            |    Description           |
|---------------------------|--------------------------|
| Saved Captures     | Browse and manage previously captured EAPOL handshakes and PMKID hashes stored on the SD card.|
| Serial Monitor     | UART passthrough terminal for hardware hacking.|
| Update Firmware    | Flash a new firmware `.bin` file directly from the SD card without a computer.|
| Touch Calibrate    | Interactive 4-corner touchscreen calibration tool.|
| GPS                | Live GPS satellite view with NMEA data parsing via TinyGPSPlus.|
| Radio Test         | Interactive hardware verification tool for NRF24L01+, CC1101, GPS, and PN532 modules.|
| File Server        | Web file manager over WiFi. Creates the `HailCat-FS` access point (WPA2, default password `hailcatfs`) or joins an existing network, then serves the SD card in a browser.|

##### Web File Server:
Select **Tools > File Server** on the device. Choose **START ACCESS POINT** (SSID `HailCat-FS`, WPA2 with the Web Password, IP `192.168.4.1`) or **CONNECT TO WiFi** (scan, pick a network, enter its password, then use the DHCP address).

While the server runs the device screen shows the mode, URL, password (AP mode only), joined SSID (STA mode only), connected clients and requests served. Open the URL in a browser on a phone or computer on the same network to browse the SD card: expandable file tree, text preview, file details, download, upload (drag and drop), rename, copy, cut, paste, delete and new folder. The page takes its colours from the active Color Mode. Back on the device stops the server.

</details>


<h3 align="center">Settings</h1>

<details>
<summary><strong>Brightness</strong></summary>
Backlight PWM control with DARKER/BRIGHTER touch buttons. Range: 10-255. Saved to EEPROM.
</details>
<details>
<summary><strong>Screen Timeout</strong></summary>
Auto-dim after inactivity. Options: 30 sec, 1 min, 2 min, 5 min, 10 min, Never. Touch or BOOT button to wake. Saved to EEPROM.
</details>
<details>
<summary><strong>Swap Colors</strong></summary>
Toggle between BGR (default) and RGB color order for the ILI9341 display. Some CYD board batches have panels wired with swapped color channels, causing reds to appear blue and vice versa. This setting writes the MADCTL register directly and is saved to EEPROM.
</details>
<details>
<summary><strong>Invert Display</strong></summary>
Invert panel colors — fixes inverted panels
</details>
<details>
<summary><strong>Color Mode</strong></summary>
Default / Colorblind / High Contrast
</details>
<details>
<summary><strong>Rotation</strong></summary>
Different CYD manufacturers mount the LCD panel in different orientations. If your display appears upside-down or sideways after flashing, use this setting to correct it. The UI is **portrait only** (taller than wide) — this setting rotates the portrait layout to compensate for how your board's panel is physically mounted.

| Option | Use When |
|--------|----------|
| Standard (0°) | Display is correct — most common |
| Flipped 180° | Display is upside-down |
| 90° CW | Panel is mounted sideways (clockwise) |
| 90° CCW | Panel is mounted sideways (counter-clockwise) |

Touch input automatically recalibrates after every rotation change. The selected rotation is saved to EEPROM and persists across power cycles.

**Note:** 90° CW and 90° CCW exist only to compensate for sideways-mounted LCD panels. They are **not** a landscape mode.
</details>
<details>
<summary><strong>Device Info</strong></summary>
Hardware information page showing: device name, firmware version, free heap, CPU frequency, flash size, and board type.
</details>
<details>
<summary><strong>Set Pin</strong></summary>
4-digit lock PIN (optional)
</details>
<details>
<summary><strong>CC1101 Module</strong></summary>
Standard HW-863 ⇄ E07 PA module
</details>
<details>
<summary><strong>Battery Divider</strong></summary>
ADC ratio for the on-board battery sense (E32R28T / E32R35T). Presets: 1.0, 1.5, 2.0, 2.5, 3.0, 4.0, 5.0, 10.0. Default 2.0:1, the measured value for the E32R28T. If the status bar shows `bat: ?`, cycle the presets until the voltage matches a multimeter reading at the battery terminals. Saved to EEPROM as ratio × 10.
</details>
<details>
<summary><strong>Enable Jamming</strong></summary>
Master switch for the Jamming Attack submenu. Default off. When off, every Attack module refuses to open and shows "Jamming Disabled, You can change this in settings". Detect modules remain available. Saved to EEPROM.
</details>
<details>
<summary><strong>Web Password</strong></summary>
Passphrase used for the web file server and its `HailCat-FS` WPA2 access point. Default `hailcatfs`. Minimum 8 characters, maximum 32 printable characters. Saved to EEPROM; tap CHANGE to enter a new one with the on-screen keyboard.
</details>

---

<h2 align="center">--- Navigation ---</h2>

The CYD has no physical buttons except BOOT (GPIO 0). All navigation is touchscreen-based.

> [!NOTE] all art used in this project is *hand drawn* by me or my gf btw B))

### Main Menu

The main menu displays 10 categories in a 2x5 grid with snowflake icons. **Tap any icon** to enter that submenu.

### Submenus

Submenus display as vertical lists. **Tap any item** to launch that module.

### Menu Capacity

Submenus are **paged**: `SUBMENU_ITEMS_PER_PAGE` items per page (10 on both panels,
derived from `SUBMENU_MAX_ROWS - 1` in `cyd_config.h`) plus the fixed `Back to Main Menu`
row, which carries the `<` / `>` page arrows. So a submenu can hold any number of items
and the item count is no longer a layout constraint.

What still constrains the layout is the Back row: it sits at
`SUBMENU_Y_START + SUBMENU_ITEMS_PER_PAGE * SUBMENU_Y_SPACING + SUBMENU_LAST_GAP`
(y=300 on the 320 px panel, y=450 on the 480 px panel) and its 16 px icon has to stay
on-panel. `src/ui/menu.h` carries a `static_assert` on that sum, and on
`SUBMENU_ITEMS_PER_PAGE >= 1`, so a pitch change that would push the Back row off the
panel fails the build instead of silently drawing it off-screen. The UP/DOWN zones
described below scroll content *inside* modules, not submenus.

### Inside Modules

| Action | Method |
|--------|--------|
| **Exit module** | Tap BACK icon (top-left, below status bar) |
| **Exit module** | Press BOOT button (GPIO 0) |
| **Scroll** | Tap UP zone (top-left) or DOWN zone (bottom-left). List-based modules only; submenus page instead, see Menu Capacity |
| **Select** | Tap center of screen |
| **Wake from sleep** | Tap anywhere or press BOOT |

### Touch Zones (2.8" Portrait)

```
┌────────────┬────────────────┬────────────┐
│   UP       │                │   BACK     │  y: 0-60
│  (0-80)    │                │ (160-240)  │
├────────────┤                ├────────────┤
│            │                │            │
│            │    SELECT      │            │
│            │   (80-160,     │            │
│            │   130-190)     │            │
│            │                │            │
├────────────┤                ├────────────┤
│   DOWN     │                │            │  y: 260-320
│  (0-80)    │                │            │
└────────────┴────────────────┴────────────┘
```

These are the virtual button zones defined in `cyd_config.h` (`TOUCH_BTN_*`) and wired
up in `touch_buttons.cpp`, so `buttonPressed(BTN_UP)`, `BTN_DOWN`, `BTN_SELECT` and
`BTN_BACK` fire when the matching zone is tapped. Modules with lists use UP/DOWN to page
through their own content; they do not scroll submenus.

### Battery Indicator

Boards with an on-board LiPo charger — **QDtech E32R28T** and **E32R35T** — show
battery status in the top-right of the status bar. Boards without battery hardware
(plain CYD, NM-RF-Hat) show nothing: the code is compiled out entirely, not greyed
out or placeholdered.

The display reads `4.1V/93%`, or `bat: ?` when the ADC reading is outside the
plausible window (2.5–4.5 V), which means the firmware is not seeing a battery.

#### Voltage Divider

GPIO 34 (input-only, 12-bit ADC) reads the cell **through a 2:1 voltage divider**.
This is correct board design — a direct 4.2 V connection would exceed the ADC's
~3.1 V measurable ceiling at 11 dB attenuation and produce a clipped,
plausible-looking but wrong reading.

| Board | Divider | Default setting |
|---|---|---|
| E32R28T | 2:1 (measured) | `2.0:1` |
| E32R35T | assumed 2:1 | `2.0:1` |

The ratio is a runtime setting, not a compile-time define: pick it in Settings →
Battery Divider (1.0, 1.5, 2.0, 2.5, 3.0, 4.0, 5.0, 10.0). It is stored in EEPROM as
ratio × 10, so a second unit with a different divider needs no recompile.

The percentage uses a **non-linear LiPo discharge curve** rather than a linear
voltage-to-percentage map, since LiPo voltage sags non-linearly across the charge
range. It reflects resting voltage, so it reads low under heavy radio load and
recovers when idle — treat it as an indicator, not a fuel gauge.

**If the indicator shows:** `bat: ?`, the divider ratio doesn't match your board. Go to Settings → Battery Divider and cycle through the presets until the voltage matches a multimeter reading at the battery terminals.

### Feature Flags
Set in `cyd_config.h`:

| Flag | Default | Meaning |
|------|---------|---------|
| `CYD_HAS_CC1101` | 1 | CC1101 SubGHz radio connected |
| `CYD_HAS_NRF24` | 1 | NRF24L01+PA+LNA connected |
| `CYD_HAS_GPS` | 1 | GPS module connected |
| `CYD_HAS_SDCARD` | 1 | SD card enabled |
| `CYD_HAS_RGB_LED` | 0 | Disabled (pins used for NRF24) |
| `CYD_HAS_SPEAKER` | 0 | Disabled (GPIO 26 used for serial mon) |
| `CYD_HAS_PCF8574` | 0 | No I2C button expander (CYD uses touch) |
| `CYD_HAS_SERIAL_MON` | 1 | UART serial monitor enabled |



---
---
<h2 align="center">--- Setup ---</h2>


<details>
<summary align="center" style="font-size: 20px;"><strong>Wiring Guide</strong></summary>


| CYD 2.8" GPIO | E32R28T GPIO | E32R35T GPIO | Module |
|---------------|--------------|--------------|--------|
|---|---|---|**CC1101 SubGHz**|
| 3.3V          | 3.3V         | 3.3V         | VCC|
| GND           | GND          | GND          | GND|
| GPIO 18       | GPIO 18      | GPIO 18      | SCK|
| GPIO 23       | GPIO 23      | GPIO 23      | MOSI|
| GPIO 19       | GPIO 19      | GPIO 19      | MISO|
| GPIO 27       | GPIO 27      | GPIO **21**      | CS|
| GPIO 22       | GPIO 22      | GPIO 22      | GDO0 (TX)|
| GPIO 35       | GPIO 35      | GPIO 35      | GDO2 (RX)|
| ---|---|---| **NRF24L01+PA+LNA**|
| 3.3V          | 3.3V         | 3.3V         | VCC|
| GND           | GND          | GND          | GND|
| GPIO 18       | GPIO 18      | GPIO 18      | SCK|
| GPIO 23       | GPIO 23      | GPIO 23      | MOSI|
| GPIO 19       | GPIO 19      | GPIO 19      | MISO|
| GPIO **4**    | GPIO 26      | GPIO 26      | CSN|
| GPIO 16       | GPIO 16      | GPIO 16      | CE|
| -             | -            | -            | IRQ|
| **!NOTE!**| Solder a 10-100uF|capacitor between| VCC & GND|
| ---|---|---| **PN532 NFC/RFID**|
| 3.3V          | 3.3V         | 3.3V         | VCC|
| GND           | GND          | GND          | GND|
| GPIO 18       | GPIO 18      | GPIO 18      | SCK|
| GPIO 23       | GPIO 23      | GPIO 23      | MOSI|
| GPIO 19       | GPIO 19      | GPIO 19      | MISO|
| GPIO 17       | GPIO 17      | GPIO 17      | SS|
|**!NOTE!**| Set Dip switches| to SPI mode:|CH1=OFF, CH2=ON|
| ---|---|---| **GPS**|
| VIN(5V)       | VIN(5V)      | VIN(5V)      | VCC|
| GND           | GND          | GND          | GND|
| GPIO 3        | GPIO 3       | GPIO 3       | RX|
| GPIO 1        | GPIO 1       | GPIO 1       | TX|

</details>


---

<details>
<summary><strong>CYD 2.8" Schematic</strong></summary>

- To-Do
 
</details>
<details>
<summary><strong>E32R28T (2.8") Schematic</strong></summary>

- To-Do

</details>
<details>
<summary><strong>E32R35T (3.5") Schematic</strong></summary>

- To-Do 

</details>

---

<details>
<summary><strong>Pin Reference Table</strong></summary>

### Pins In Use

| GPIO | Function | Bus | Connector | Notes |
|------|----------|-----|-----------|-------|
| 0 | BOOT Button | - | PCB | Active LOW, strapping pin |
| 1 | USB Serial TX | UART0 | P1 | Shared with GPS TX (unused) |
| 2 | TFT DC | HSPI | PCB | Data/Command select |
| 3 | GPS RX / USB Serial RX | UART2 | P1 | Shared — Serial.end() workaround |
| 4 | NRF24 CSN | VSPI | Wire | Was RGB Red LED |
| 5 | SD Card CS | VSPI | PCB | Built-in MicroSD slot |
| 12 | TFT MISO | HSPI | PCB | Display data in |
| 13 | TFT MOSI | HSPI | PCB | Display data out |
| 14 | TFT SCLK | HSPI | PCB | Display clock |
| 15 | TFT CS | HSPI | PCB | Display chip select |
| 16 | NRF24 CE | - | Wire | Was RGB Green LED |
| 17 | NRF24 IRQ | - | Wire | Was RGB Blue LED (optional) |
| 18 | VSPI SCK | VSPI | Wire | Shared: SD + CC1101 + NRF24 |
| 19 | VSPI MISO | VSPI | Wire | Shared: SD + CC1101 + NRF24 |
| 21 | TFT Backlight | PWM | PCB | PWM channel 0 |
| 22 | CC1101 GDO0 (TX) | - | P3 | Data TO radio |
| 23 | VSPI MOSI | VSPI | Wire | Shared: SD + CC1101 + NRF24 |
| 25 | Touch CLK | Bit-bang | PCB | XPT2046 touch SPI |
| 26 | Speaker / UART Mon | - | P4 | 8002A amp output (RX-only serial) |
| 27 | CC1101 CS | VSPI | CN1 | CC1101 chip select |
| 32 | Touch MOSI | Bit-bang | PCB | XPT2046 touch SPI |
| 33 | Touch CS | Bit-bang | PCB | XPT2046 touch chip select |
| 34 | LDR / Battery ADC | ADC | PCB | Input only. LDR on stock CYD; battery sense on E32R28T/E32R35T (via 2:1 divider) |
| 35 | CC1101 GDO2 (RX) | - | P3 | Data FROM radio (input only) |
| 36 | Touch IRQ | - | PCB | XPT2046 touch interrupt |
| 39 | Touch MISO | Bit-bang | PCB | XPT2046 touch SPI (input only) |

### Pins NOT Available

| GPIO | Reason |
|------|--------|
| 6-11 | Connected to SPI flash — **never use** |
| 34, 36, 39 | Input only — no internal pull-up/down.  GPIO 34 is in use as battery sense on E32R28T/E32R35T |

</details>

---

### Flashing:

> [!NOTE] The Switch powering all the external modules and cyd itself needs to be turned **off** for flashing, or the flash won't work reporting serial noise/corruption.

--------- **PlatformIO** (recommended)

The simplest method; PlatformIO handles the bootloader, partition table, and offsets:

```bash
pio run -e esp32-cyd --target upload
```

Pick the environment matching your board. If the port is not auto-detected:

```bash
# Linux
pio run -e esp32-cyd --target upload --upload-port /dev/ttyUSB0

# macOS
pio run -e esp32-cyd --target upload --upload-port /dev/cu.usbserial-0001

# Windows
pio run -e esp32-cyd --target upload --upload-port COM3
```

**Build, Flash, and Monitor**

```bash
pio run -e esp32-cyd --target upload && pio device monitor -b 115200
```

--------- **EspTool** (manual)

Use the artifacts from `flash_package/` — see [Release Packaging](#release-packaging)
for how they are produced.

**Single-file method** (easiest — works on most boards):

```bash
esptool.py --chip esp32 --baud 115200 write_flash 0x0 HailCat-CYD-v<version>-FULL.bin
```

**Four-file method** (works on all boards, including DIO/QIO-incompatible ones):

```bash
esptool.py --chip esp32 --baud 115200 write_flash \
  0x1000  bootloader.bin \
  0x8000  partitions.bin \
  0xe000  boot_app0.bin \
  0x10000 HailCat-CYD-v<version>.bin
```

Substitute the filename for your board — `CYD`, `CYD-HAT`, `E32R28T`, or `E32R35T`.

**Erase first if the board won't boot after flashing:**

```bash
esptool.py --chip esp32 erase_flash
```

--------- **ESP Web Flasher** (no install)

1. Open [esp.huhn.me](https://esp.huhn.me) in **Chrome**, **Edge**, or **Opera**
   (Firefox and Safari are not supported — they lack Web Serial)
2. Click **Connect** and select the board's serial port
3. **Single-file:** set address `0x0`, select `HailCat-<BOARD>-v<version>-FULL.bin`
4. **Four-file:** add all four entries at the addresses listed above
5. Click **Program**, wait for completion
6. Power cycle the board (unplug and replug USB)

--------- **If Flash Fails:**

**Linux permissions** — if upload fails with a permission error, add yourself to the
serial group and log back in:

```bash
sudo usermod -aG uucp $USER     # Artix / Arch
sudo usermod -aG dialout $USER  # Debian / Ubuntu
```

**"Failed to connect"** — hold the BOOT button while starting the flash, release once
it begins. Some boards need this because the auto-reset circuit is unreliable.

**Wrong binary flashed** — the firmware shows a warning screen naming the correct
`.bin` for your board. See [Board Variants](#board-variants-are-separate-binaries).

--------- **CH340 USB Serial Driver**
| OS | Status | Install |
|---|---|---|
| **Linux** | Built into kernel 5.x+ | Nothing to do. Check with `ls /dev/ttyUSB*` |
| **Windows 10/11** | Often needs the driver | [CH341SER.EXE](https://www.wch-ic.com/downloads/CH341SER_EXE.html) |
| **macOS** | Needs the driver on recent versions | [CH341SER_MAC.ZIP](https://www.wch-ic.com/downloads/CH341SER_MAC_ZIP.html) |

**Symptoms of a missing driver:**

- No new device appears in Device Manager / `lsusb` when you plug the board in
- The port never appears in the PlatformIO or web-flasher port list
- Device Manager shows an unknown device with a yellow warning triangle

**If the port still doesn't appear:**

1. Try a different USB cable — **charge-only cables have no data lines** and are the
   most common cause
2. Try a different USB port, preferably directly on the machine rather than a hub
3. On Linux, confirm you're in the `uucp`/`dialout` group (see above)
4. Some E32R28T/E32R35T revisions use a **CP2102** instead of CH340 — install the
   [CP210x driver](https://www.silabs.com/developer-tools/usb-to-uart-bridge-vcp-drivers)
   in that case. Check which chip you have with `lsusb` (CH340 = `1a86:7523`,
   CP2102 = `10c4:ea60`)

---
### Build From Source

#### Prerequisites

- [PlatformIO](https://platformio.org/) — CLI or IDE
- **Python 3.13** for PlatformIO. Python 3.14 removes `distutils` and `pkg_resources`,
  which the `espressif32` platform needs, and breaks the build. If you installed
  PlatformIO with pipx:
  ```bash
  pipx uninstall platformio
  pipx install --python /usr/bin/python3.13 platformio
  ```
- USB **data** cable (charge-only cables will not enumerate)

#### Build Targets

| Environment | Board |
|---|---|
| `esp32-cyd` | ESP32-2432S028 — 2.8" CYD (default) |
| `esp32-cyd-hat` | 2.8" CYD with NM-RF-Hat |
| `esp32-e32r28t` | QDtech E32R28T — 2.8" |
| `esp32-e32r35t` | QDtech E32R35T — 3.5" |

```bash
pio run -e esp32-cyd          # 2.8" CYD
pio run -e esp32-cyd-hat      # NM-RF-Hat
pio run -e esp32-e32r28t      # E32R28T
pio run -e esp32-e32r35t      # E32R35T 3.5"
```

#### Build All Targets

```bash
pio run -t all
```

Builds all four environments and refreshes the release artifacts in one pass.
Equivalent without the custom target:

```bash
pio run -e esp32-cyd -e esp32-cyd-hat -e esp32-e32r28t -e esp32-e32r35t
```

#### Release Packaging

When `firmware.bin` is regenerated, a post-build hook automatically writes
ready-to-flash artifacts into `flash_package/`:

| File | Flash address | Purpose |
|---|---|---|
| `HailCat-<BOARD>-v<version>-FULL.bin` | `0x0` | Merged image — single file, easiest method |
| `HailCat-<BOARD>-v<version>.bin` | `0x10000` | Application only — needs the 3 shared boot files |
| `bootloader.bin` | `0x1000` | Shared bootloader (identical across boards) |
| `partitions.bin` | `0x8000` | Shared partition table |

`<BOARD>` is one of `CYD`, `CYD-HAT`, `E32R28T`, `E32R35T`. `<version>` is the
firmware version from `FW_VERSION` in `src/cyd_config.h`; the packaging hook appends it
to every artifact name, so it tracks `tools/bump_version.py`.

The `-FULL.bin` images are produced with `esptool merge_bin` against the
`huge_app.csv` partition layout, so the flash offsets are already baked in.

> **Note:** `flash_package/` is gitignored — it is generated locally and never
> committed.
>
> The hook fires **only when `firmware.bin` is rebuilt**. A no-change build packages
> nothing, which is deliberate (it prevents stale artifacts). If you need to be sure
> the package is current — before publishing, or after changing only `platformio.ini`
> — run `pio run -t all`.

--------------------------

**Partition Scheme**

Uses `huge_app.csv` for maximum application space. The firmware is large due to the
number of attack modules, embedded bitmaps, and custom fonts. Current usage is
approximately 72% of a 4 MB flash.

**Build Tooling**

| File | Role |
|---|---|
| `tools/make_flash_package.py` | Post-build hook — writes `flash_package/` |
| `tools/all_target.py` | Registers the `pio run -t all` target |
| `tools/bump_version.py` | Updates the version string everywhere it appears |
| `tools/verify_release.py` | Verifies a release before publishing |
| `tools/ttf2gfxfont.py` | Converts a TrueType font into Adafruit-GFX tables |

The first two are wired in through `extra_scripts` in `platformio.ini`. The packaging hook
registers itself with `AddPostAction` on the firmware binary target; it must **not**
be called at import time, because PlatformIO executes `extra_scripts` during SCons
configuration — before compilation — which would package the *previous* build's
`firmware.bin`.

**Board Variants Are Separate Binaries**

Each build target produces a **different binary**. The 2.8" and 3.5" boards use
different display controllers (ILI9341 vs ST7796), different screen dimensions
(240×320 vs 320×480), and different pin maps. Flashing the wrong one will produce a
blank or garbled display.

If you flash the wrong variant, the firmware shows a warning screen naming the correct
`.bin` for your board. You can also identify the target from the boot banner
(`FW_EDITION`).

<details>
<summary><strong>Libraries</strong></summary>

Managed by PlatformIO (`lib_deps` in `platformio.ini`):

| Library | Version | Purpose |
|---------|---------|---------|
| TFT_eSPI | ^2.5.43 | ILI9341 display driver |
| ArduinoJson | ^7.0.0 | JSON parsing for configs/profiles |
| TinyGPSPlus | ^1.0.3 | NMEA GPS sentence parsing |
| EspSoftwareSerial | ^8.2.0 | Software serial for GPS |
| rc-switch | ^2.6.4 | SubGHz protocol encoding/decoding |
| arduinoFFT | ^2.0.2 | FFT for spectrum analyzers |
| RF24 | ^1.4.9 | NRF24L01 driver |
| XPT2046_Touchscreen | git | Touch controller driver |
| SmartRC-CC1101-Driver-Lib | ^2.5.7 | CC1101 radio driver |
| ESP32 BLE Keyboard | ^0.3.2 | BLE HID keyboard for BLE Ducky |
| Adafruit PN532 | ^1.3.3 | PN532 NFC/RFID module driver |

</details>

---

<h2 align="center">--- Troubleshooting ---</h2>


| Problem | Solution |
|---------|----------|
| Black screen after single-file flash | Use the four-file method instead |
| Display sideways or upside-down | Go to Settings > Rotation and select the correct orientation |
| Touch backwards or offset | Change rotation in Settings, or use Tools > Touch Calibrate |
| "Failed to connect" error | Hold BOOT button while clicking Program |
| Browser doesn't show serial port | Use Chrome/Edge/Opera and install CH340 driver |
| Flashing completes but won't boot | Erase flash first: `esptool.py --chip esp32 erase_flash` then reflash|
| Battery indicator shows 'bat: ?' | change the divider ratio in settings (see [Voltage Divider](#voltage-divider)


<details>
<summary><strong>Known Issues</strong></summary>

| Issue | Status | Workaround |
|-------|--------|------------|
| GPIO 26 cannot be used for GPS UART | Confirmed | Use GPIO 3 (P1). GPIO 26 feeds through 8002A amp IC |
| GPS shares GPIO 3 with USB serial | By design | Firmware calls Serial.end() during GPS, restores on exit |
| RGB LED unavailable | By design | Pins repurposed for NRF24 CE/CSN and PN532 CS |
| Speaker unavailable (2.8") | By design | GPIO 26 repurposed for serial monitor RX |
| Speaker unavailable (E32R28T/E32R35T) | By design | GPIO 26 = NRF24 CSN on E32R28T/E32R35T |
| Python 3.14 breaks PlatformIO build | Platform bug | Reinstall PlatformIO Core against Python 3.13 (`pipx install --python /usr/bin/python3.13 platformio`) |
| NRF24+PA+LNA random resets | Power issue | Add 10uF capacitor between VCC/GND at module |
| CYD boards have different LCD panel orientations | Hardware variance | Use Settings > Rotation to select the correct portrait orientation |
| Touch mapping varies between 2.8" CYD boards | Hardware variance | Auto-calibrates on first boot; recalibrate via Tools → Touch Calibrate |
| PN532 uses LSBFIRST SPI | By design | Adafruit library handles byte order in beginTransaction; SPI manager deconflicts bus |

</details>

--- 
<h2 align="center">--- Credits ---</h2>

HailCat is a fork, and it carries three layers of authorship. All three are
acknowledged here in full.

### Lineage

```
cifertech/ESP32-DIV                    MIT, 2023 — original upstream
        │
        └── JesseCHale/HaleHound-CYD   HaleHound-CYD Edition, Feb 2026
                    │                  (source later withdrawn)
                    └── HonestLocksmith/HaleHound-CYD   public snapshot, Mar 2026
                                │                       v2.5.0 → v3.4.0 history
                                └── stellciaxvx/HailCat  ← this project
```

### Direct parent

**HailCat is forked from [HonestLocksmith/HaleHound-CYD](https://github.com/HonestLocksmith/HaleHound-CYD)**,
not from JesseCHale's repository directly. That fork preserved the full pre-closure
development history (v2.5.0 through v3.4.0, ~95 commits) of HaleHound-CYD, and it is
the source this project was built from

### Upstream Authors and Repos

**HonestLocksmith** — [github.com/HonestLocksmith](https://github.com/HonestLocksmith)
GitHub: [github.com/HonestLocksmith/HaleHound-CYD](https://github.com/HonestLocksmith/HaleHound-CYD)

**HaleHound-CYD** by [JesseCHale](https://github.com/JesseCHale)
GitHub: [github.com/JesseCHale/HaleHound-CYD](https://github.com/JesseCHale/HaleHound-CYD)

**ESP32-DIV** by [CiferTech](https://github.com/cifertech)
GitHub: [github.com/cifertech/esp32-div](https://github.com/cifertech/esp32-div)

### This fork

**HailCat** by Stella — [github.com/stellciaxvx](https://github.com/stellciaxvx)

Changes made in this fork are documented in the git history

### On the rebrand

This fork uses the name **HailCat**. That is a rename, not a claim of authorship.
HaleHound-CYD is Jesse C. Hale's work and is credited as such throughout this
repository. Nothing here is intended to obscure where the code came from.

### Identifier names vs branding

Some `HaleHound` strings remain in the source. None are user-visible branding.
