#pragma once
#include <Arduino.h>

struct AppConfig {
    // Wi-Fi (empty = try ESP8266 SDK saved credentials first)
    String wifiSsid = "";
    String wifiPass = "";
    String otaPass = "";

    // NTP (KRISS primary, no China servers)
    String ntp1 = "ntp.kriss.re.kr";
    String ntp2 = "kr.pool.ntp.org";
    String ntp3 = "time.google.com";

    // Weather (Open-Meteo or KMA APIHub, default: 서울특별시)
    bool wxEnabled = true;
    String wxProvider = "openmeteo"; // "openmeteo" or "kma"
    String wxModel = "auto";         // Open-Meteo model: "auto" or "ecmwf_ifs025"
    String kmaKey = "";              // KMA APIHub authKey (apihub.kma.go.kr)
    String wxLocation = "서울특별시";
    String wxLat = "37.5665";
    String wxLon = "126.9780";
    uint16_t wxIntervalMin = 10;

    // Clock & Display
    uint8_t theme = 1;            // 0=Dashboard, 1=Hourly 4h Forecast, 2=Minimal
    bool themeAuto = false;       // Auto-rotate selected themes
    uint8_t themeMask = 0x07;     // Bitmask of themes included in auto-rotation (bits 0..2)
    uint16_t themeSec = 15;       // Seconds per theme when themeAuto is enabled
    bool use24h = true;
    bool showSeconds = true;
    uint8_t rotation = 0;         // 0..3
    bool colorBgr = true;         // true=BGR (SmallTV-Ultra ST7789 default), false=RGB
    uint8_t brightness = 80;      // 1..100
    bool nightEnabled = false;
    uint8_t nightStart = 23;      // 0..23
    uint8_t nightEnd = 7;         // 0..23
    uint8_t nightBrightness = 12; // 1..100

    // Custom Fonts (LittleFS paths like "/fonts/clock_xxx.vlw", empty = built-in Pretendard)
    String clockFont = "";
    String secFont = "";
    String uiFont = "";

    // Theme Colors (#RRGGBB)
    String colorBg = "#0B0E14";
    String colorCard = "#151B26";
    String colorClock = "#FFFFFF";
    String colorSec = "#38BDF8";
    String colorDate = "#CBD5E1";
    String colorAccent = "#38BDF8";
    String colorTemp = "#FACC15";

    // NAS Monitor (MyHostinfo UDP 4210/4211 compatible)
    uint8_t nasMode = 1;       // 0=Clock Only, 1=Auto Rotate when NAS active, 2=NAS Priority
    bool nasShowList = true;   // Show Docker/Proxmox LIST pages after HOST view
    uint8_t nasClockSec = 10;  // seconds on clock screen during rotation
    uint8_t nasHostSec = 8;    // seconds per NAS host screen
    uint8_t nasListSec = 6;    // seconds per Docker/VM list page
    String nasFilter = "all";  // "all" or specific hostname
    String nasTargets = "";    // comma-separated server IPs for unicast beacon (optional)
};

extern AppConfig g_cfg;
extern String g_devId;

bool configLoad();
bool configSave();
void configReset();
String configToJson(bool includeSecrets = false);
bool configFromJson(const String& json);
uint16_t hexToRgb565(const String& hex, uint16_t fallback = 0xFFFF);
