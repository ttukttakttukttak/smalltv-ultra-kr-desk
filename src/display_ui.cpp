#include "display_ui.h"
#include "config.h"
#include "weather.h"
#include "nas_monitor.h"
#include "fonts/font_clock_default.h"
#include "fonts/font_temp_default.h"
#include "fonts/font_ui_default.h"

#include <TFT_eSPI.h>
#include <LittleFS.h>
#include <ESP8266WiFi.h>
#include <time.h>

static constexpr int PIN_BL = 5; // Active-LOW backlight PWM on SmallTV-Ultra
static constexpr time_t VALID_EPOCH = 1700000000UL;

static TFT_eSPI tft;

enum FontSlot : uint8_t {
    FONT_NONE = 0,
    FONT_CLOCK = 1,
    FONT_SEC = 2,
    FONT_TEMP = 3,
    FONT_UI = 4
};

enum ViewKind : uint8_t {
    VIEW_CLOCK = 0,
    VIEW_NAS_HOST = 1,
    VIEW_NAS_LIST = 2
};

static FontSlot s_loadedFont = FONT_NONE;
static bool s_otaActive = false;
static uint32_t s_bannerUntilMs = 0;

static ViewKind s_view = VIEW_CLOCK;
static int s_nasSlot = -1;
static int s_nasPage = 0;
static uint32_t s_viewStartMs = 0;
static uint8_t s_activeTheme = 0;
static uint32_t s_themeStartMs = 0;

// Cached render state for zero-flicker partial redraws
static bool s_screenDirty = true;
static String s_lastHm = "";
static String s_lastSec = "";
static String s_lastAmPm = "";
static int s_lastClockTotalW = -1;
static int s_lastClockSecX = 0;
static int s_lastClockSecW = 0;
static String s_lastDate = "";
static uint32_t s_lastWxAt = 0;
static int s_lastBlPwm = -1;

enum WxCardMode : uint8_t {
    WX_MODE_NONE = 0,
    WX_MODE_DISABLED = 1,
    WX_MODE_LOADING = 2,
    WX_MODE_VALID = 3
};

struct HourlyCellCache {
    bool valid = false;
    int8_t hour = -1;
    int8_t iconKind = -1;
    bool isDay = true;
    String tempStr;
    String popStr;
};

static WxCardMode s_lastWxMode = WX_MODE_NONE;
static String s_lastWxErr = "";
// Theme 0 (Dashboard) weather card cache
static int8_t s_lastDashIcon = -1;
static bool s_lastDashDay = true;
static String s_lastDashTop = "";
static int s_lastDashTempW = 0;
static String s_lastDashMin = "";
static String s_lastDashMax = "";
static String s_lastDashBot = "";
// Theme 1 (Hourly) header & 4-column cache
static bool s_lastHdrDrawn = false;
static int s_lastHdrLocW = 0;
static String s_lastHdrMinMax = "";
static String s_lastHdrCur = "";
static int s_lastHdrCurRx = 0;
static int8_t s_lastHdrWifi = -1;
static HourlyCellCache s_lastHourly[4];
// Theme 2 (Minimal) weather line cache
static String s_lastMinWx = "";
static uint16_t s_lastMinCol = 0;

static void resetWxRenderCache() {
    s_lastWxMode = WX_MODE_NONE;
    s_lastWxErr = "";
    s_lastDashIcon = -1;
    s_lastDashDay = true;
    s_lastDashTop = "";
    s_lastDashTempW = 0;
    s_lastDashMin = "";
    s_lastDashMax = "";
    s_lastDashBot = "";
    s_lastHdrDrawn = false;
    s_lastHdrLocW = 0;
    s_lastHdrMinMax = "";
    s_lastHdrCur = "";
    s_lastHdrCurRx = 0;
    s_lastHdrWifi = -1;
    for (int i = 0; i < 4; i++) {
        s_lastHourly[i].valid = false;
        s_lastHourly[i].hour = -1;
        s_lastHourly[i].iconKind = -1;
        s_lastHourly[i].isDay = true;
        s_lastHourly[i].tempStr = "";
        s_lastHourly[i].popStr = "";
    }
    s_lastMinWx = "";
    s_lastMinCol = 0;
}

static uint32_t s_lastNasSeq = 0;
static uint32_t s_lastNasListAt = 0;
static int s_lastNasCount = -1;
static String s_lastFooterClock = "";
static String s_lastNasHeader = "";
static String s_lastNasSummary = "";
static String s_lastNasMeta = "";
static String s_lastNasRows[6];
static int s_lastNasRowCount = 0;

// Theme colors cache (adapts automatically for dark vs light/white backgrounds)
static uint16_t cBg, cCard, cBorder, cBarTrack, cClock, cSec, cDate, cAccent, cTemp;
static uint16_t cText, cCardText, cSub, cMuted;
static uint16_t cBlue, cRed, cGreen, cYellow, cOrange;
static uint16_t cCloudLight, cCloudMid, cCloudDark, cSnow;

static const char* const WEEKDAY_KR[7] = {"일", "월", "화", "수", "목", "금", "토"};

static bool isLightColor565(uint16_t c) {
    uint32_t r = ((c >> 11) & 0x1F) * 255U / 31U;
    uint32_t g = ((c >> 5)  & 0x3F) * 255U / 63U;
    uint32_t b = (c         & 0x1F) * 255U / 31U;
    return ((r * 299U + g * 587U + b * 114U) / 1000U) >= 145U;
}

static void refreshThemeColors() {
    cBg     = hexToRgb565(g_cfg.colorBg, 0x0862);
    cCard   = hexToRgb565(g_cfg.colorCard, 0x10E4);
    cClock  = hexToRgb565(g_cfg.colorClock, 0xFFFF);
    cSec    = hexToRgb565(g_cfg.colorSec, 0x3DF9);
    cDate   = hexToRgb565(g_cfg.colorDate, 0xCEBA);
    cAccent = hexToRgb565(g_cfg.colorAccent, 0x3DF9);
    cTemp   = hexToRgb565(g_cfg.colorTemp, 0xFE65);

    bool lightBg = isLightColor565(cBg);
    cCardText = isLightColor565(cCard) ? 0x08A5 : 0xFFFF; // #0F172A vs #FFFFFF

    if (lightBg) {
        cBorder     = 0xCEBC; // #CBD5E1
        cText       = 0x08A5; // #0F172A
        cSub        = 0x320A; // #334155
        cMuted      = 0x63B1; // #64748B
        cBlue       = 0x231D; // #2563EB
        cRed        = 0xD924; // #DC2626
        cGreen      = 0x1509; // #16A34A
        cYellow     = 0xF4E1; // #F59E0B
        cOrange     = 0xEAC1; // #EA580C
        cCloudLight = 0x9517; // #94A3B8
        cCloudMid   = 0x9517; // #94A3B8
        cCloudDark  = 0x63B1; // #64748B
        cSnow       = 0x3DFF; // #38BDF8
    } else {
        cBorder     = 0x2188; // #243044
        cText       = 0xFFFF; // #FFFFFF
        cSub        = 0xCE79; // #CCCCCC
        cMuted      = 0x8410; // #848284
        cBlue       = 0x653F; // #60A5FA
        cRed        = 0xFB8E; // #F87171
        cGreen      = 0x470E; // #4ADE80
        cYellow     = 0xFE65; // #FACC15
        cOrange     = 0xFC87; // #FB923C
        cCloudLight = 0xFFFF; // #FFFFFF
        cCloudMid   = 0xCE79; // #CCCCCC
        cCloudDark  = 0x8410; // #848284
        cSnow       = 0xFFFF; // #FFFFFF
    }
    cBarTrack = (cCard == cBg) ? cBorder : cCard;
}

static void applyRotationAndColorOrder() {
    uint8_t rot = g_cfg.rotation & 3;
    tft.setRotation(rot);
    static const uint8_t ROT_BITS[4] = {
        0x00,
        TFT_MAD_MX | TFT_MAD_MV,
        TFT_MAD_MX | TFT_MAD_MY,
        TFT_MAD_MV | TFT_MAD_MY
    };
    tft.writecommand(TFT_MADCTL);
    tft.writedata(ROT_BITS[rot] | (g_cfg.colorBgr ? TFT_MAD_BGR : TFT_MAD_RGB));
}

static uint32_t readBE32(File& f) {
    uint8_t b[4];
    if (f.read(b, 4) != 4) return 0;
    return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
}

bool displayValidateVlw(const String& fsPath, String& errOut) {
    if (!LittleFS.exists(fsPath)) {
        errOut = "파일 없음";
        return false;
    }
    File f = LittleFS.open(fsPath, "r");
    if (!f) {
        errOut = "열기 실패";
        return false;
    }
    size_t sz = f.size();
    if (sz < 24 || sz > 400000) {
        f.close();
        errOut = "크기 오류 (24B~400KB)";
        return false;
    }
    uint32_t gCount = readBE32(f);
    uint32_t version = readBE32(f);
    uint32_t fontSize = readBE32(f);
    f.close();
    if (version != 11) {
        errOut = "VLW v11 형식이 아님";
        return false;
    }
    if (gCount == 0 || gCount > 1200) {
        errOut = "글자 수 제한 초과 (최대 1200자)";
        return false;
    }
    if (fontSize < 8 || fontSize > 96) {
        errOut = "폰트 크기 범위 오류";
        return false;
    }
    if (sz < 24 + gCount * 28) {
        errOut = "손상된 VLW 파일";
        return false;
    }
    return true;
}

// Convert "/fonts/foo.vlw" -> "fonts/foo" for TFT_eSPI::loadFont(name, LittleFS)
static String toTftFontName(String path) {
    if (path.startsWith("/")) path = path.substring(1);
    if (path.endsWith(".vlw")) path = path.substring(0, path.length() - 4);
    return path;
}

static void useFont(FontSlot slot) {
    if (s_loadedFont == slot) return;
    if (s_loadedFont != FONT_NONE) {
        tft.unloadFont();
        s_loadedFont = FONT_NONE;
    }

    String customPath;
    const uint8_t* fallbackArr = FONT_UI_DEFAULT;
    if (slot == FONT_CLOCK) {
        customPath = g_cfg.clockFont;
        fallbackArr = FONT_CLOCK_DEFAULT;
    } else if (slot == FONT_SEC) {
        // Default to same font/size as clock (HH:MM:SS uniform!) unless user picked a separate secFont
        customPath = g_cfg.secFont.length() ? g_cfg.secFont : g_cfg.clockFont;
        fallbackArr = FONT_CLOCK_DEFAULT;
    } else if (slot == FONT_TEMP) {
        fallbackArr = FONT_TEMP_DEFAULT;
    } else {
        customPath = g_cfg.uiFont;
        fallbackArr = FONT_UI_DEFAULT;
    }

    if (customPath.length() > 0) {
        String err;
        if (displayValidateVlw(customPath, err)) {
            tft.loadFont(toTftFontName(customPath), LittleFS);
            s_loadedFont = slot;
            return;
        }
    }
    tft.loadFont(fallbackArr);
    s_loadedFont = slot;
}

void displayUpdateBrightness() {
    uint8_t brt = g_cfg.brightness;
    if (g_cfg.nightEnabled) {
        time_t now = time(nullptr);
        if (now > VALID_EPOCH) {
            struct tm t;
            localtime_r(&now, &t);
            int h = t.tm_hour;
            bool inNight = (g_cfg.nightStart > g_cfg.nightEnd)
                ? (h >= g_cfg.nightStart || h < g_cfg.nightEnd)
                : (h >= g_cfg.nightStart && h < g_cfg.nightEnd);
            if (inNight) brt = g_cfg.nightBrightness;
        }
    }
    brt = constrain(brt, 1, 100);
    uint8_t pwm = (uint8_t)((brt * 255U) / 100U);
    // Active LOW backlight on SmallTV-Ultra
    uint8_t targetPwm = (uint8_t)(255 - pwm);
    if (targetPwm != s_lastBlPwm) {
        analogWrite(PIN_BL, targetPwm);
        s_lastBlPwm = targetPwm;
    }
}

void displayInit() {
    pinMode(PIN_BL, OUTPUT);
    analogWriteRange(255);
    analogWriteFreq(1000);
    analogWrite(PIN_BL, 255); // Off during init
    s_lastBlPwm = 255;

    tft.init();
    applyRotationAndColorOrder();
    tft.setSwapBytes(true);
    s_activeTheme = g_cfg.theme % 3;
    s_themeStartMs = millis();
    refreshThemeColors();
    tft.fillScreen(cBg);
    displayUpdateBrightness();
}

void displayInvalidateAll() {
    if (s_loadedFont != FONT_NONE) {
        tft.unloadFont();
        s_loadedFont = FONT_NONE;
    }
    s_screenDirty = true;
    s_lastHm = "";
    s_lastSec = "";
    s_lastAmPm = "";
    s_lastClockTotalW = -1;
    s_lastClockSecX = 0;
    s_lastClockSecW = 0;
    s_lastDate = "";
    s_lastWxAt = 0;
    resetWxRenderCache();
    s_lastNasSeq = 0;
    s_lastNasListAt = 0;
    s_lastNasCount = -1;
    s_lastFooterClock = "";
    s_lastNasHeader = "";
    s_lastNasSummary = "";
    s_lastNasMeta = "";
    for (int i = 0; i < 6; i++) s_lastNasRows[i] = "";
    s_lastNasRowCount = 0;
}

void displayApplySettings() {
    refreshThemeColors();
    applyRotationAndColorOrder();
    displayUpdateBrightness();
    if (!g_cfg.themeAuto) {
        s_activeTheme = g_cfg.theme % 3;
    } else if (!(g_cfg.themeMask & (1U << s_activeTheme))) {
        for (uint8_t i = 0; i < 3; i++) {
            if (g_cfg.themeMask & (1U << i)) { s_activeTheme = i; break; }
        }
    }
    s_themeStartMs = millis();
    displayInvalidateAll();
}

void displaySetThemeNow(uint8_t themeIdx) {
    s_activeTheme = themeIdx % 3;
    s_themeStartMs = millis();
    s_view = VIEW_CLOCK;
    s_viewStartMs = millis();
    displayInvalidateAll();
}

void displaySetOtaActive(bool active) {
    s_otaActive = active;
    if (!active) displayInvalidateAll();
}

void displayForceView(int viewKind) {
    s_bannerUntilMs = 0;
    if (viewKind == 1 && nasActiveCount() > 0) {
        for (int i = 0; i < NAS_MAX_HOSTS; i++) {
            if (nasHostActive(i)) {
                s_view = VIEW_NAS_HOST;
                s_nasSlot = i;
                s_nasPage = 0;
                s_viewStartMs = millis();
                displayInvalidateAll();
                return;
            }
        }
    }
    s_view = VIEW_CLOCK;
    s_viewStartMs = millis();
    displayInvalidateAll();
}

// --- Vector Weather Icons (58x58) -------------------------------------------
static void drawSun(int cx, int cy, int r) {
    for (int a = 0; a < 8; a++) {
        float ang = a * (PI / 4.0f);
        float c = cosf(ang), s = sinf(ang);
        int x1 = cx + (int)(c * (r + 4));
        int y1 = cy + (int)(s * (r + 4));
        int x2 = cx + (int)(c * (r + 9));
        int y2 = cy + (int)(s * (r + 9));
        tft.drawWideLine(x1, y1, x2, y2, 2.2f, cYellow, cBg);
    }
    tft.fillCircle(cx, cy, r, cYellow);
}

static void drawMoon(int cx, int cy, int r) {
    tft.fillCircle(cx, cy, r, cYellow);
    tft.fillCircle(cx + r / 2, cy - r / 3, r - 1, cBg);
}

static void drawCloud(int x, int y, uint16_t col) {
    tft.fillCircle(x + 15, y + 18, 11, col);
    tft.fillCircle(x + 30, y + 13, 13, col);
    tft.fillCircle(x + 43, y + 20, 9, col);
    tft.fillRoundRect(x + 4, y + 18, 48, 12, 6, col);
}

static void drawWeatherIcon(int x, int y, uint8_t kind, bool isDay) {
    tft.fillRect(x, y, 58, 58, cBg);
    switch (kind) {
        case 0: // 맑음
            if (isDay) drawSun(x + 29, y + 29, 13);
            else drawMoon(x + 29, y + 29, 15);
            break;
        case 1: // 구름조금
            if (isDay) drawSun(x + 38, y + 18, 9);
            else drawMoon(x + 40, y + 18, 10);
            drawCloud(x + 1, y + 22, cCloudLight);
            break;
        case 2: // 흐림
            drawCloud(x + 6, y + 8, cCloudDark);
            drawCloud(x + 1, y + 20, cCloudMid);
            break;
        case 3: // 안개
            for (int i = 0; i < 4; i++) {
                tft.fillRoundRect(x + 5 + (i % 2) * 7, y + 11 + i * 11, 42, 5, 2, cCloudMid);
            }
            break;
        case 4: // 비
            drawCloud(x + 1, y + 6, cCloudMid);
            for (int i = 0; i < 3; i++) {
                int rx = x + 14 + i * 14;
                tft.drawWideLine(rx, y + 40, rx - 4, y + 51, 2.2f, cBlue, cBg);
            }
            break;
        case 5: // 눈
            drawCloud(x + 1, y + 6, cCloudLight);
            for (int i = 0; i < 3; i++) {
                tft.fillCircle(x + 13 + i * 15, y + 44 + (i % 2) * 5, 3, cSnow);
            }
            break;
        case 6: // 뇌우
            drawCloud(x + 1, y + 5, cCloudDark);
            tft.fillTriangle(x + 31, y + 34, x + 21, y + 45, x + 29, y + 45, cYellow);
            tft.fillTriangle(x + 27, y + 44, x + 36, y + 44, x + 23, y + 56, cYellow);
            break;
    }
}

// --- Boot / Setup / OTA Screens ---------------------------------------------
void displayShowBoot(const String& line1, const String& line2) {
    tft.fillScreen(cBg);
    useFont(FONT_UI);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(cAccent, cBg, true);
    tft.drawString("SmallTV-Ultra", 120, 82);
    tft.setTextColor(cText, cBg, true);
    tft.drawString(line1, 120, 122);
    if (line2.length()) {
        tft.setTextColor(cMuted, cBg, true);
        tft.drawString(line2, 120, 152);
    }
    tft.setTextDatum(TL_DATUM);
}

void displayShowWifiInfo(const String& ip, const String& host) {
    s_bannerUntilMs = millis() + 7000UL;
    tft.fillScreen(cBg);
    useFont(FONT_UI);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(cGreen, cBg, true);
    tft.drawString("Wi-Fi 연결됨", 120, 62);
    tft.setTextColor(cText, cBg, true);
    tft.drawString("http://" + ip, 120, 108);
    tft.setTextColor(cAccent, cBg, true);
    tft.drawString(host + ".local", 120, 140);
    tft.setTextColor(cMuted, cBg, true);
    tft.drawString("설정 페이지 접속 주소", 120, 182);
    tft.setTextDatum(TL_DATUM);
    displayInvalidateAll();
}

void displayShowApSetup(const String& apSsid) {
    s_bannerUntilMs = 0;
    tft.fillScreen(cBg);
    useFont(FONT_UI);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(cYellow, cBg, true);
    tft.drawString("Wi-Fi 설정 모드", 120, 56);
    tft.setTextColor(cText, cBg, true);
    tft.drawString("AP: " + apSsid, 120, 102);
    tft.setTextColor(cAccent, cBg, true);
    tft.drawString("http://192.168.4.1", 120, 136);
    tft.setTextColor(cMuted, cBg, true);
    tft.drawString("비밀번호 없음", 120, 174);
    tft.setTextDatum(TL_DATUM);
}

void displayShowOtaProgress(uint8_t percent, const String& label) {
    if (!s_otaActive) {
        s_otaActive = true;
        tft.fillScreen(cBg);
        useFont(FONT_UI);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(cAccent, cBg, true);
        tft.drawString(label, 120, 86);
        tft.drawRoundRect(20, 118, 200, 22, 6, cMuted);
        tft.setTextDatum(TL_DATUM);
    }
    uint8_t p = constrain(percent, 0, 100);
    int w = (int)((196U * p) / 100U);
    if (w > 0) tft.fillRoundRect(22, 120, w, 18, 4, cGreen);
    useFont(FONT_TEMP);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(cText, cBg, true);
    tft.setTextPadding(90);
    tft.drawString(String(p) + "%", 120, 166);
    tft.setTextPadding(0);
    tft.setTextDatum(TL_DATUM);
}

// --- Clock & Weather Main View ----------------------------------------------
static void drawClockHeaderAndBadge(int nasCount) {
    useFont(FONT_UI);
    tft.fillRect(0, 0, 240, 30, cBg);
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(cAccent, cBg, true);
    tft.drawString(g_cfg.wxLocation, 12, 8);

    // Status indicators on top-right
    int rx = 226;
    uint16_t wifiCol = (WiFi.status() == WL_CONNECTED) ? cGreen : cRed;
    tft.fillCircle(rx, 16, 4, wifiCol);
    if (nasCount > 0) {
        tft.setTextDatum(TR_DATUM);
        tft.setTextColor(cGreen, cBg, true);
        tft.drawString(String("NAS ") + nasCount, rx - 10, 8);
        tft.setTextDatum(TL_DATUM);
    }
}

static void drawWeatherCard(bool forceFull) {
    const int cy = 132, ch = 104;
    WxCardMode mode = !g_cfg.wxEnabled ? WX_MODE_DISABLED : (!g_wx.valid ? WX_MODE_LOADING : WX_MODE_VALID);

    if (mode != WX_MODE_VALID) {
        if (!forceFull && mode == s_lastWxMode && (mode != WX_MODE_LOADING || g_wx.lastError == s_lastWxErr)) {
            return;
        }
        if (!forceFull) tft.fillRect(0, cy, 240, ch, cBg);
        useFont(FONT_UI);
        tft.setTextDatum(MC_DATUM);
        if (mode == WX_MODE_DISABLED) {
            tft.setTextColor(cMuted, cBg, true);
            tft.drawString("날씨 표시 꺼짐", 120, cy + ch / 2);
        } else {
            tft.setTextColor(cMuted, cBg, true);
            tft.drawString("날씨 불러오는 중...", 120, cy + 38);
            if (g_wx.lastError.length()) {
                tft.setTextColor(cRed, cBg, true);
                tft.drawString(g_wx.lastError, 120, cy + 64);
            }
        }
        tft.setTextDatum(TL_DATUM);
        s_lastWxMode = mode;
        s_lastWxErr = g_wx.lastError;
        s_lastDashIcon = -1;
        s_lastDashTop = "";
        s_lastDashTempW = 0;
        s_lastDashMin = "";
        s_lastDashMax = "";
        s_lastDashBot = "";
        return;
    }

    bool firstValid = forceFull || (s_lastWxMode != WX_MODE_VALID);
    if (firstValid) {
        if (!forceFull) tft.fillRect(0, cy, 240, ch, cBg);
        // Subtle divider
        tft.drawFastHLine(16, cy + 68, 208, cBorder);
        s_lastDashIcon = -1;
        s_lastDashTop = "";
        s_lastDashTempW = 0;
        s_lastDashMin = "";
        s_lastDashMax = "";
        s_lastDashBot = "";
        s_lastWxMode = WX_MODE_VALID;
        s_lastWxErr = "";
    }

    // Left: vector weather icon directly on seamless background
    uint8_t ik = weatherIconKind(g_wx.weatherCode);
    if (firstValid || (int8_t)ik != s_lastDashIcon || g_wx.isDay != s_lastDashDay) {
        drawWeatherIcon(14, cy + 8, ik, g_wx.isDay);
        s_lastDashIcon = (int8_t)ik;
        s_lastDashDay = g_wx.isDay;
    }

    // Right top: Current temperature (24px) + Korean weather description (18px)
    char tempBuf[16];
    snprintf(tempBuf, sizeof(tempBuf), "%.1f°", g_wx.temp);
    const char* desc = weatherDescKr(g_wx.weatherCode);
    String topKey = String(tempBuf) + "|" + desc;
    if (firstValid || topKey != s_lastDashTop) {
        useFont(FONT_TEMP);
        int tempW = tft.textWidth(tempBuf);
        tft.setTextDatum(TL_DATUM);
        tft.setTextColor(cTemp, cBg, true);
        tft.setTextPadding(max(tempW + 8, s_lastDashTempW));
        tft.drawString(tempBuf, 82, cy + 12);
        tft.setTextPadding(0);

        useFont(FONT_UI);
        int descX = 82 + tempW + 8;
        int descPad = max(0, 238 - descX);
        tft.setTextColor(cText, cBg, true);
        tft.setTextPadding(descPad);
        tft.drawString(desc, descX, cy + 16);
        tft.setTextPadding(0);
        s_lastDashTop = topKey;
        s_lastDashTempW = tempW;
    }

    // Right middle: Low / High
    useFont(FONT_UI);
    tft.setTextDatum(TL_DATUM);
    char minBuf[16], maxBuf[16];
    snprintf(minBuf, sizeof(minBuf), "최저 %.0f°", g_wx.tempMin);
    if (firstValid || s_lastDashMin != minBuf) {
        tft.setTextColor(cBlue, cBg, true);
        tft.setTextPadding(72);
        tft.drawString(minBuf, 82, cy + 44);
        tft.setTextPadding(0);
        s_lastDashMin = minBuf;
    }

    snprintf(maxBuf, sizeof(maxBuf), "최고 %.0f°", g_wx.tempMax);
    if (firstValid || s_lastDashMax != maxBuf) {
        tft.setTextColor(cOrange, cBg, true);
        tft.setTextPadding(82);
        tft.drawString(maxBuf, 156, cy + 44);
        tft.setTextPadding(0);
        s_lastDashMax = maxBuf;
    }

    // Bottom detail line: 체감 / 습도 / 강수 (lifted clear of bottom bezel)
    char botBuf[48];
    snprintf(botBuf, sizeof(botBuf), "체감%.0f° · 습도%d%% · 강수%d%%",
             g_wx.apparent, g_wx.humidity, g_wx.precipProb);
    if (firstValid || s_lastDashBot != botBuf) {
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(cSub, cBg, true);
        tft.setTextPadding(232);
        tft.drawString(botBuf, 120, cy + 84);
        tft.setTextPadding(0);
        tft.setTextDatum(TL_DATUM);
        s_lastDashBot = botBuf;
    }
}

// Shared helper: draw "2026년 12월 18일 금" centered at y
static void drawKoreanDateLine(int y, const struct tm& t, bool validTime) {
    String dateStr;
    uint16_t wdColor = cDate;
    if (validTime) {
        char dbuf[48];
        snprintf(dbuf, sizeof(dbuf), "%04d년 %d월 %d일 ",
                 t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
        dateStr = String(dbuf) + WEEKDAY_KR[t.tm_wday % 7];
        if (t.tm_wday == 0) wdColor = cRed;
        else if (t.tm_wday == 6) wdColor = cBlue;
    } else {
        dateStr = "NTP 시간 동기화 중...";
        wdColor = cMuted;
    }
    if (dateStr == s_lastDate) return;
    s_lastDate = dateStr;

    tft.fillRect(0, y - 4, 240, 26, cBg);
    useFont(FONT_UI);
    if (validTime) {
        char headBuf[48];
        snprintf(headBuf, sizeof(headBuf), "%04d년 %d월 %d일 ",
                 t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
        String head(headBuf);
        String wd(WEEKDAY_KR[t.tm_wday % 7]);
        int totalW = tft.textWidth(head) + tft.textWidth(wd);
        int sx = (240 - totalW) / 2;
        tft.setTextDatum(TL_DATUM);
        tft.setTextColor(cDate, cBg, true);
        tft.drawString(head, sx, y);
        tft.setTextColor(wdColor, cBg, true);
        tft.drawString(wd, sx + tft.textWidth(head), y);
    } else {
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(wdColor, cBg, true);
        tft.drawString(dateStr, 120, y + 9);
        tft.setTextDatum(TL_DATUM);
    }
}

// Shared helper: draw uniform tightly joined HH:MM:SS at clockY (100% locked X-position!)
static void drawUniformClockAt(int clockY, const String& hmStr, const String& secStr) {
    if (g_cfg.showSeconds) {
        if (hmStr == s_lastHm && secStr == s_lastSec) return;
        bool separateSecFont = g_cfg.secFont.length() > 0 && g_cfg.secFont != g_cfg.clockFont;

        // Lock geometry using fixed reference "88:88" and ":88" so digits NEVER shift left/right!
        if (s_lastClockTotalW < 0) {
            useFont(FONT_CLOCK);
            int refHmW = tft.textWidth("88:88");
            int refSecW;
            if (separateSecFont) {
                useFont(FONT_SEC);
                refSecW = tft.textWidth(":88");
            } else {
                refSecW = tft.textWidth(":88");
            }
            s_lastClockTotalW = refHmW + refSecW;
            s_lastClockSecX = (240 - s_lastClockTotalW) / 2 + refHmW;
            s_lastClockSecW = refSecW;
        }
        int sx = (240 - s_lastClockTotalW) / 2;
        int secX = s_lastClockSecX;
        int hmPad = secX - sx;

        if (s_lastHm.isEmpty()) {
            tft.fillRect(0, clockY - 2, 240, 60, cBg);
        }

        if (hmStr != s_lastHm) {
            // Zero-flicker in-place HH:MM update (no full-band erase flash!)
            useFont(FONT_CLOCK);
            tft.setTextDatum(TL_DATUM);
            tft.setTextColor(cClock, cBg, true);
            tft.setTextPadding(hmPad);
            tft.drawString(hmStr, sx, clockY);
            tft.setTextPadding(0);
            s_lastHm = hmStr;
        }
        if (secStr != s_lastSec) {
            // Zero-flicker, zero-shift seconds-only update at locked secX!
            if (separateSecFont) useFont(FONT_SEC);
            else useFont(FONT_CLOCK);
            tft.setTextDatum(TL_DATUM);
            tft.setTextColor(cSec, cBg, true);
            tft.setTextPadding(s_lastClockSecW + 2);
            tft.drawString(secStr, secX, clockY);
            tft.setTextPadding(0);
            s_lastSec = secStr;
        }
    } else {
        if (hmStr == s_lastHm) return;
        bool firstDraw = s_lastHm.isEmpty();
        s_lastHm = hmStr;
        if (firstDraw) tft.fillRect(0, clockY - 2, 240, 60, cBg);
        useFont(FONT_CLOCK);
        int refHmW = tft.textWidth("88:88");
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(cClock, cBg, true);
        tft.setTextPadding(refHmW + 6);
        tft.drawString(hmStr, 120, clockY + 24);
        tft.setTextPadding(0);
        tft.setTextDatum(TL_DATUM);
    }
}

// Theme 0: Weather Clock Dashboard (Default)
static void renderDashboardTheme(const struct tm& t, bool validTime, const String& hmStr, const String& secStr, const String& ampm) {
    int nasCount = nasActiveCount();
    if (s_screenDirty) {
        tft.fillScreen(cBg);
        drawClockHeaderAndBadge(nasCount);
        tft.drawFastHLine(12, 125, 216, cBorder);
        drawWeatherCard(true);
        s_lastNasCount = nasCount;
        s_lastWxAt = g_wx.updatedAtMs;
        s_lastDate = "";
        s_lastHm = "";
        s_lastSec = "";
        s_lastAmPm = "";
        s_lastClockTotalW = -1;
        s_screenDirty = false;
    } else {
        if (nasCount != s_lastNasCount) {
            drawClockHeaderAndBadge(nasCount);
            s_lastNasCount = nasCount;
        }
        if (g_wx.updatedAtMs != s_lastWxAt || (!g_wx.valid && g_wx.lastError != s_lastWxErr)) {
            drawWeatherCard(false);
            s_lastWxAt = g_wx.updatedAtMs;
        }
    }

    drawKoreanDateLine(36, t, validTime);
    if (ampm != s_lastAmPm) {
        s_lastAmPm = ampm;
        tft.fillRect(156, 8, 52, 20, cBg);
        if (ampm.length()) {
            useFont(FONT_UI);
            tft.setTextDatum(TR_DATUM);
            tft.setTextColor(cDate, cBg, true);
            tft.drawString(ampm, 208, 8);
            tft.setTextDatum(TL_DATUM);
        }
    }
    drawUniformClockAt(60, hmStr, secStr);
}

// --- Mini Vector Weather Icons (28x28 centered at cx, cy) for 4h Forecast ---
static void drawMiniCloud(int cx, int cy, uint16_t col) {
    tft.fillCircle(cx - 7, cy + 2, 6, col);
    tft.fillCircle(cx + 1, cy - 1, 7, col);
    tft.fillCircle(cx + 8, cy + 3, 5, col);
    tft.fillRoundRect(cx - 13, cy + 2, 26, 7, 3, col);
}

static void drawMiniWeatherIcon(int cx, int cy, uint8_t kind, bool isDay) {
    switch (kind) {
        case 0: // 맑음
            if (isDay) {
                for (int a = 0; a < 8; a++) {
                    float ang = a * (PI / 4.0f);
                    tft.drawLine(cx + (int)(cosf(ang) * 9), cy + (int)(sinf(ang) * 9),
                                 cx + (int)(cosf(ang) * 12), cy + (int)(sinf(ang) * 12), cYellow);
                }
                tft.fillCircle(cx, cy, 7, cYellow);
            } else {
                tft.fillCircle(cx, cy, 8, cYellow);
                tft.fillCircle(cx + 4, cy - 3, 7, cBg);
            }
            break;
        case 1: // 구름조금
            if (isDay) {
                tft.fillCircle(cx + 6, cy - 5, 5, cYellow);
            } else {
                tft.fillCircle(cx + 7, cy - 6, 6, cYellow);
                tft.fillCircle(cx + 10, cy - 8, 5, cBg);
            }
            drawMiniCloud(cx - 1, cy + 2, cCloudLight);
            break;
        case 2: // 흐림
            drawMiniCloud(cx + 2, cy - 3, cCloudDark);
            drawMiniCloud(cx - 1, cy + 2, cCloudMid);
            break;
        case 3: // 안개
            for (int i = 0; i < 3; i++) {
                tft.fillRoundRect(cx - 11 + (i % 2) * 3, cy - 7 + i * 6, 20, 3, 1, cCloudMid);
            }
            break;
        case 4: // 비
            drawMiniCloud(cx, cy - 4, cCloudMid);
            for (int i = -1; i <= 1; i++) {
                int rx = cx + i * 7;
                tft.drawLine(rx, cy + 7, rx - 2, cy + 12, cBlue);
                tft.drawLine(rx + 1, cy + 7, rx - 1, cy + 12, cBlue);
            }
            break;
        case 5: // 눈
            drawMiniCloud(cx, cy - 4, cCloudLight);
            for (int i = -1; i <= 1; i++) {
                tft.fillCircle(cx + i * 7, cy + 10 + (i == 0 ? 2 : 0), 2, cSnow);
            }
            break;
        case 6: // 뇌우
            drawMiniCloud(cx, cy - 5, cCloudDark);
            tft.fillTriangle(cx + 1, cy + 4, cx - 5, cy + 10, cx, cy + 10, cYellow);
            tft.fillTriangle(cx - 1, cy + 9, cx + 4, cy + 9, cx - 3, cy + 15, cYellow);
            break;
    }
}

// Theme 1: Hourly 4-Hour Forecast (Samsung Weather + wonjj6768 style)
// Keeps Location + Current Temp + Today Min/Max on top, Big HH:MM:SS in middle, 4-hour columns below
static void drawHourlyHeader(bool forceFull) {
    useFont(FONT_UI);
    if (forceFull || !s_lastHdrDrawn) {
        if (!forceFull) tft.fillRect(0, 0, 240, 28, cBg);
        tft.setTextDatum(TL_DATUM);
        tft.setTextColor(cAccent, cBg, true);
        tft.drawString(g_cfg.wxLocation, 8, 6);
        s_lastHdrLocW = tft.textWidth(g_cfg.wxLocation);
        s_lastHdrMinMax = "";
        s_lastHdrCur = "";
        s_lastHdrCurRx = 0;
        s_lastHdrWifi = -1;
        s_lastHdrDrawn = true;
    }

    int clearX = min(234, 8 + s_lastHdrLocW + 4);

    if (!g_cfg.wxEnabled || !g_wx.valid) {
        int8_t wState = (WiFi.status() == WL_CONNECTED) ? 1 : 0;
        if (!forceFull && s_lastHdrMinMax.isEmpty() && s_lastHdrWifi == wState) {
            return;
        }
        if (!s_lastHdrMinMax.isEmpty()) {
            tft.fillRect(clearX, 0, 240 - clearX, 28, cBg);
            s_lastHdrMinMax = "";
            s_lastHdrCur = "";
            s_lastHdrCurRx = 0;
        }
        uint16_t wifiCol = wState ? cGreen : cRed;
        tft.fillCircle(228, 15, 4, wifiCol);
        s_lastHdrWifi = wState;
        return;
    }

    // Right-aligned: [현재 3.5°] [↓-1°] [↑10°]
    char maxBuf[12], minBuf[12], curBuf[12];
    snprintf(maxBuf, sizeof(maxBuf), "%.0f°", g_wx.tempMax);
    snprintf(minBuf, sizeof(minBuf), "%.0f°", g_wx.tempMin);
    snprintf(curBuf, sizeof(curBuf), "%.1f°", g_wx.temp);
    String minMaxKey = String(minBuf) + "|" + maxBuf;
    String curKey = curBuf;

    if (!forceFull && minMaxKey == s_lastHdrMinMax && curKey == s_lastHdrCur) {
        return;
    }

    if (!forceFull && minMaxKey == s_lastHdrMinMax && s_lastHdrCurRx > clearX) {
        tft.setTextDatum(TR_DATUM);
        tft.setTextColor(cTemp, cBg, true);
        tft.setTextPadding(min(64, s_lastHdrCurRx - clearX));
        tft.drawString(curBuf, s_lastHdrCurRx, 6);
        tft.setTextPadding(0);
        tft.setTextDatum(TL_DATUM);
        s_lastHdrCur = curKey;
        return;
    }

    if (!forceFull) tft.fillRect(clearX, 0, 240 - clearX, 28, cBg);

    int rx = 234;
    tft.setTextDatum(TR_DATUM);

    // Max temp (orange) + tiny upward triangle
    tft.setTextColor(cOrange, cBg, true);
    tft.drawString(maxBuf, rx, 6);
    rx -= tft.textWidth(maxBuf) + 2;
    tft.fillTriangle(rx - 3, 10, rx - 6, 16, rx, 16, cOrange);
    rx -= 9;

    // Min temp (blue) + tiny downward triangle
    tft.setTextColor(cBlue, cBg, true);
    tft.drawString(minBuf, rx, 6);
    rx -= tft.textWidth(minBuf) + 2;
    tft.fillTriangle(rx - 3, 17, rx - 6, 11, rx, 11, cBlue);
    rx -= 11;

    // Current temp (warm gold)
    s_lastHdrCurRx = rx;
    tft.setTextColor(cTemp, cBg, true);
    tft.drawString(curBuf, rx, 6);
    tft.setTextDatum(TL_DATUM);
    s_lastHdrMinMax = minMaxKey;
    s_lastHdrCur = curKey;
    s_lastHdrWifi = -1;
}

static void drawHourlyForecastCard(bool forceFull) {
    const int cy0 = 116, ch = 122;
    WxCardMode mode = !g_cfg.wxEnabled ? WX_MODE_DISABLED : ((!g_wx.valid || !g_wx.hourlyValid) ? WX_MODE_LOADING : WX_MODE_VALID);

    if (mode != WX_MODE_VALID) {
        if (!forceFull && mode == s_lastWxMode) return;
        if (!forceFull) tft.fillRect(0, cy0 - 2, 240, ch + 2, cBg);
        tft.drawFastHLine(10, cy0 - 2, 220, cBorder);
        useFont(FONT_UI);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(cMuted, cBg, true);
        tft.drawString(mode == WX_MODE_DISABLED ? "날씨 표시 꺼짐" : "시간대별 예보 불러오는 중...", 120, cy0 + ch / 2);
        tft.setTextDatum(TL_DATUM);
        s_lastWxMode = mode;
        for (int i = 0; i < 4; i++) s_lastHourly[i].valid = false;
        return;
    }

    bool firstValid = forceFull || (s_lastWxMode != WX_MODE_VALID);
    if (firstValid) {
        if (!forceFull) tft.fillRect(0, cy0 - 2, 240, ch + 2, cBg);
        tft.drawFastHLine(10, cy0 - 2, 220, cBorder);
        // 4 equal borderless columns (60px each) with clean vertical dividers
        for (int col = 1; col < 4; col++) {
            int vx = col * 60;
            tft.drawFastVLine(vx, cy0 + 6, ch - 22, cBorder);
        }
        for (int i = 0; i < 4; i++) s_lastHourly[i].valid = false;
        s_lastWxMode = WX_MODE_VALID;
    }

    useFont(FONT_UI);
    tft.setTextDatum(MC_DATUM);
    for (int i = 0; i < 4; i++) {
        const HourlySlot& s = g_wx.hourly[i];
        HourlyCellCache& c = s_lastHourly[i];
        int midX = i * 60 + 30;
        uint8_t ik = weatherIconKind(s.weatherCode);

        // 1. Hour ("20시")
        if (!c.valid || c.hour != (int8_t)s.hour) {
            char hBuf[12];
            snprintf(hBuf, sizeof(hBuf), "%02d시", s.hour);
            tft.setTextColor(cAccent, cBg, true);
            tft.setTextPadding(54);
            tft.drawString(hBuf, midX, cy0 + 14);
            tft.setTextPadding(0);
            c.hour = (int8_t)s.hour;
        }

        // 2. Mini vector weather icon
        if (!c.valid || c.iconKind != (int8_t)ik || c.isDay != s.isDay) {
            if (c.valid) tft.fillRect(midX - 16, cy0 + 32, 33, 31, cBg);
            drawMiniWeatherIcon(midX, cy0 + 46, ik, s.isDay);
            c.iconKind = (int8_t)ik;
            c.isDay = s.isDay;
        }

        // 3. Hourly temp ("6°")
        char tBuf[12];
        snprintf(tBuf, sizeof(tBuf), "%.0f°", s.temp);
        if (!c.valid || c.tempStr != tBuf) {
            tft.setTextColor(cText, cBg, true);
            tft.setTextPadding(54);
            tft.drawString(tBuf, midX, cy0 + 78);
            tft.setTextPadding(0);
            c.tempStr = tBuf;
        }

        // 4. Precipitation probability ("30%", lifted clear of bottom bezel)
        char pBuf[12];
        snprintf(pBuf, sizeof(pBuf), "%d%%", s.precipProb);
        if (!c.valid || c.popStr != pBuf) {
            uint16_t pCol = (s.precipProb >= 30) ? cBlue : cMuted;
            tft.setTextColor(pCol, cBg, true);
            tft.setTextPadding(54);
            tft.drawString(pBuf, midX, cy0 + 101);
            tft.setTextPadding(0);
            c.popStr = pBuf;
        }

        c.valid = true;
    }
    tft.setTextDatum(TL_DATUM);
}

static void renderHourlyTheme(const struct tm& t, bool validTime, const String& hmStr, const String& secStr) {
    if (s_screenDirty) {
        tft.fillScreen(cBg);
        drawHourlyHeader(true);
        drawHourlyForecastCard(true);
        s_lastWxAt = g_wx.updatedAtMs;
        s_lastDate = "";
        s_lastHm = "";
        s_lastSec = "";
        s_lastClockTotalW = -1;
        s_screenDirty = false;
    } else if (g_wx.updatedAtMs != s_lastWxAt || !g_wx.valid) {
        drawHourlyHeader(false);
        drawHourlyForecastCard(false);
        s_lastWxAt = g_wx.updatedAtMs;
    }

    drawKoreanDateLine(30, t, validTime);
    drawUniformClockAt(52, hmStr, secStr);
}

// Theme 2: Pure Minimalist Desk Clock
static void drawMinimalWeatherLine(bool forceFull) {
    String line;
    uint16_t col;
    if (g_cfg.wxEnabled && g_wx.valid) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%s · %.1f° %s",
                 g_cfg.wxLocation.c_str(), g_wx.temp, weatherDescKr(g_wx.weatherCode));
        line = buf;
        col = cSub;
    } else {
        line = g_cfg.wxLocation;
        col = cAccent;
    }
    if (!forceFull && line == s_lastMinWx && col == s_lastMinCol) {
        return;
    }
    useFont(FONT_UI);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(col, cBg, true);
    tft.setTextPadding(236);
    tft.drawString(line, 120, 194);
    tft.setTextPadding(0);
    tft.setTextDatum(TL_DATUM);
    s_lastMinWx = line;
    s_lastMinCol = col;
}

static void renderMinimalTheme(const struct tm& t, bool validTime, const String& hmStr, const String& secStr) {
    if (s_screenDirty) {
        tft.fillScreen(cBg);
        tft.fillRoundRect(70, 30, 100, 3, 1, cAccent);
        tft.fillRoundRect(70, 166, 100, 3, 1, cBorder);
        drawMinimalWeatherLine(true);
        s_lastWxAt = g_wx.updatedAtMs;
        s_lastDate = "";
        s_lastHm = "";
        s_lastSec = "";
        s_lastClockTotalW = -1;
        s_screenDirty = false;
    } else if (g_wx.updatedAtMs != s_lastWxAt) {
        drawMinimalWeatherLine(false);
        s_lastWxAt = g_wx.updatedAtMs;
    }
    drawKoreanDateLine(48, t, validTime);
    drawUniformClockAt(88, hmStr, secStr);
}

// Theme auto-rotation helper (3 themes: 0, 1, 2)
static void advanceThemeIfNeeded() {
    if (!g_cfg.themeAuto) {
        uint8_t target = g_cfg.theme % 3;
        if (s_activeTheme != target) {
            s_activeTheme = target;
            displayInvalidateAll();
        }
        return;
    }
    uint32_t now = millis();
    uint32_t durMs = (uint32_t)max<uint16_t>(5, g_cfg.themeSec) * 1000UL;
    if (now - s_themeStartMs < durMs) return;

    for (uint8_t step = 1; step <= 3; step++) {
        uint8_t cand = (s_activeTheme + step) % 3;
        if (g_cfg.themeMask & (1U << cand)) {
            if (cand != s_activeTheme) {
                s_activeTheme = cand;
                displayInvalidateAll();
            }
            break;
        }
    }
    s_themeStartMs = now;
}

static void renderClockView() {
    advanceThemeIfNeeded();

    time_t now = time(nullptr);
    bool validTime = (now > VALID_EPOCH);
    struct tm t;
    if (validTime) {
        localtime_r(&now, &t);
    } else {
        memset(&t, 0, sizeof(t));
    }

    int hourVal = t.tm_hour;
    String ampm = "";
    if (!g_cfg.use24h && validTime) {
        ampm = (hourVal >= 12) ? "오후" : "오전";
        hourVal = hourVal % 12;
        if (hourVal == 0) hourVal = 12;
    }

    char hmBuf[8], secBuf[8];
    if (validTime) {
        snprintf(hmBuf, sizeof(hmBuf), "%02d:%02d", hourVal, t.tm_min);
        snprintf(secBuf, sizeof(secBuf), ":%02d", t.tm_sec);
    } else {
        strcpy(hmBuf, "--:--");
        strcpy(secBuf, ":--");
    }
    String hmStr(hmBuf), secStr(secBuf);

    switch (s_activeTheme) {
        case 1: renderHourlyTheme(t, validTime, hmStr, secStr); break;
        case 2: renderMinimalTheme(t, validTime, hmStr, secStr); break;
        default: renderDashboardTheme(t, validTime, hmStr, secStr, ampm); break;
    }
}

// --- NAS Monitor Views (MyHostinfo Protocol Compatible) ---------------------
static int extractPercent(const String& s) {
    // 1) Explicit "xx%" (e.g., "CPU 16% 38C", "VOL1 54% 3.9/7.3T")
    int p = s.indexOf('%');
    if (p > 0) {
        int i = p - 1;
        while (i >= 0 && (isdigit((unsigned char)s[i]) || s[i] == '.')) i--;
        if (i < p - 1) {
            return constrain((int)roundf(s.substring(i + 1, p).toFloat()), 0, 100);
        }
    }
    // 2) Ratio "used/total" (e.g., "RAM 7.6/15G")
    int sl = s.indexOf('/');
    if (sl > 0 && sl < (int)s.length() - 1) {
        int l = sl - 1;
        while (l >= 0 && (isdigit((unsigned char)s[l]) || s[l] == '.')) l--;
        int r = sl + 1;
        while (r < (int)s.length() && (isdigit((unsigned char)s[r]) || s[r] == '.')) r++;
        if (l < sl - 1 && r > sl + 1) {
            float used = s.substring(l + 1, sl).toFloat();
            float tot  = s.substring(sl + 1, r).toFloat();
            if (tot > 0.01f) return constrain((int)roundf((used * 100.0f) / tot), 0, 100);
        }
    }
    return -1;
}

static uint16_t pctColor(int pct) {
    if (pct >= 90) return cRed;
    if (pct >= 70) return cYellow;
    return cGreen;
}

static void drawNasFooter() {
    time_t now = time(nullptr);
    char tbuf[16] = "--:--:--";
    if (now > VALID_EPOCH) {
        struct tm t;
        localtime_r(&now, &t);
        snprintf(tbuf, sizeof(tbuf), "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
    }
    String ft(tbuf);
    if (ft == s_lastFooterClock) return;
    s_lastFooterClock = ft;
    useFont(FONT_UI);
    tft.setTextDatum(TR_DATUM);
    tft.setTextColor(cAccent, cBg, true);
    tft.setTextPadding(84);
    tft.drawString(ft, 232, 207);
    tft.setTextPadding(0);
    tft.setTextDatum(TL_DATUM);
}

static void renderNasHostView(int slot) {
    const NasHost& h = g_nasHosts[slot];
    if (!s_screenDirty && h.seq == s_lastNasSeq) {
        drawNasFooter();
        return;
    }
    bool fullInit = s_screenDirty;
    s_screenDirty = false;
    s_lastNasSeq = h.seq;

    // Parse "HOST name|ip|CPU ...|RAM ...|VOL1 ...|VOL3 ...|up ..."
    String fields[10];
    int nFields = 0;
    String rest = h.rawLine.substring(5);
    while (rest.length() && nFields < 10) {
        int bar = rest.indexOf('|');
        String f = (bar < 0) ? rest : rest.substring(0, bar);
        if (!f.startsWith("@")) fields[nFields++] = f;
        if (bar < 0) break;
        rest = rest.substring(bar + 1);
    }

    // Optional Docker/VM summary from page 0
    String summary;
    if (nasActiveListPages(slot) > 0 && h.listPages[0].length()) {
        const String& p = h.listPages[0];
        int b1 = p.indexOf('|');
        int b2 = (b1 >= 0) ? p.indexOf('|', b1 + 1) : -1;
        int b3 = (b2 >= 0) ? p.indexOf('|', b2 + 1) : -1;
        if (b2 >= 0) summary = (b3 < 0) ? p.substring(b2 + 1) : p.substring(b2 + 1, b3);
    }

    // Extract "up ..." field so it shares the compact IP line on top!
    String uptimeStr;
    for (int i = 1; i < nFields; i++) {
        if (fields[i].startsWith("up ")) {
            uptimeStr = fields[i];
            break;
        }
    }

    useFont(FONT_UI);

    if (fullInit) {
        tft.fillScreen(cBg);
        tft.fillRect(0, 0, 240, 30, cCard);
        tft.drawFastHLine(0, 30, 240, cBorder);
        tft.drawFastHLine(8, 201, 224, cBorder);
        tft.setTextDatum(TL_DATUM);
        tft.setTextColor(cMuted, cBg, true);
        tft.drawString("NAS 모니터", 10, 207);
        s_lastFooterClock = "";
        s_lastNasHeader = "";
        s_lastNasSummary = "";
        s_lastNasMeta = "";
        for (int i = 0; i < 6; i++) s_lastNasRows[i] = "";
        s_lastNasRowCount = 0;
    }

    // Header hostname (update in place only if changed)
    String hdr = (nFields > 0) ? fields[0] : h.name;
    if (fullInit || hdr != s_lastNasHeader) {
        s_lastNasHeader = hdr;
        tft.setTextDatum(TL_DATUM);
        tft.setTextColor(cCardText, cCard, true);
        tft.setTextPadding(140);
        tft.drawString(hdr, 10, 6);
        tft.setTextPadding(0);
    }

    // Header summary badge (e.g. "D 51/51")
    if (fullInit || summary != s_lastNasSummary) {
        s_lastNasSummary = summary;
        tft.setTextDatum(TR_DATUM);
        bool alert = summary.startsWith("!");
        tft.setTextColor(alert ? cRed : cGreen, cCard, true);
        tft.setTextPadding(84);
        tft.drawString(summary, 230, 6);
        tft.setTextPadding(0);
        tft.setTextDatum(TL_DATUM);
    }

    // Top meta row: IP (left) + uptime (right)
    int y = 35;
    if (nFields > 1) {
        String metaKey = fields[1] + "|" + uptimeStr;
        if (fullInit || metaKey != s_lastNasMeta) {
            s_lastNasMeta = metaKey;
            tft.setTextDatum(TL_DATUM);
            tft.setTextColor(cAccent, cBg, true);
            tft.setTextPadding(130);
            tft.drawString(fields[1], 10, y);
            tft.setTextDatum(TR_DATUM);
            tft.setTextColor(cMuted, cBg, true);
            tft.setTextPadding(96);
            tft.drawString(uptimeStr, 230, y);
            tft.setTextPadding(0);
            tft.setTextDatum(TL_DATUM);
        }
        y += 22;
    }

    // Metric rows (CPU / RAM / VOL1 / VOL3 ...) — zero-flicker in-place redraw!
    int rowIdx = 0;
    for (int i = 2; i < nFields && y < 194 && rowIdx < 6; i++) {
        const String& row = fields[i];
        if (row.startsWith("up ")) continue;
        int pct = extractPercent(row);
        bool changed = fullInit || (row != s_lastNasRows[rowIdx]);
        if (changed) {
            s_lastNasRows[rowIdx] = row;
            tft.setTextDatum(TL_DATUM);
            tft.setTextColor(pct >= 0 ? cSub : cMuted, cBg, true);
            tft.setTextPadding(220);
            tft.drawString(row, 10, y);
            tft.setTextPadding(0);
            if (pct >= 0) {
                int barY = y + 20;
                int fillW = (220 * pct) / 100;
                uint16_t col = pctColor(pct);
                // Seamless split bar: draw filled left + empty right without full erase flash
                if (fillW > 0) tft.fillRect(10, barY, fillW, 7, col);
                if (fillW < 220) tft.fillRect(10 + fillW, barY, 220 - fillW, 7, cBarTrack);
            }
        }
        y += (pct >= 0) ? 34 : 21;
        rowIdx++;
    }

    // If row count shrank compared to previous packet, clear remaining area cleanly
    if (rowIdx < s_lastNasRowCount && y < 199) {
        tft.fillRect(0, y, 240, 200 - y, cBg);
        for (int k = rowIdx; k < 6; k++) s_lastNasRows[k] = "";
    }
    s_lastNasRowCount = rowIdx;

    drawNasFooter();
}

static void renderNasListView(int slot, int page) {
    const NasHost& h = g_nasHosts[slot];
    if (!s_screenDirty && h.listAtMs == s_lastNasListAt) {
        drawNasFooter();
        return;
    }
    s_screenDirty = false;
    s_lastNasListAt = h.listAtMs;
    s_lastFooterClock = "";

    const String& raw = h.listPages[page];
    // "title|right|summary|row1|row2|..."
    int b1 = raw.indexOf('|');
    int b2 = (b1 >= 0) ? raw.indexOf('|', b1 + 1) : -1;
    int b3 = (b2 >= 0) ? raw.indexOf('|', b2 + 1) : -1;
    String title = (b1 >= 0) ? raw.substring(0, b1) : h.name;
    String right = (b1 >= 0 && b2 >= 0) ? raw.substring(b1 + 1, b2) : "";

    tft.fillScreen(cBg);
    tft.fillRect(0, 0, 240, 30, cCard);
    tft.drawFastHLine(0, 30, 240, cBorder);
    useFont(FONT_UI);
    tft.setTextColor(cCardText, cCard, true);
    tft.drawString(title, 10, 6);
    if (right.length()) {
        tft.setTextDatum(TR_DATUM);
        tft.setTextColor(cAccent, cCard, true);
        tft.drawString(right, 230, 6);
        tft.setTextDatum(TL_DATUM);
    }

    int y = 36;
    if (b3 >= 0) {
        String rest = raw.substring(b3 + 1);
        while (rest.length() && y < 194) {
            int bar = rest.indexOf('|');
            String item = (bar < 0) ? rest : rest.substring(0, bar);
            if (item.startsWith("#")) {
                tft.setTextColor(cMuted, cBg, true);
                tft.drawString(item.substring(1), 10, y);
                y += 19;
            } else if (item.length() > 1) {
                char st = item[0];
                uint16_t stCol = cMuted;
                if (st == 'g') stCol = cGreen;
                else if (st == 'y') stCol = cYellow;
                else if (st == 'r') stCol = cRed;

                String body = item.substring(1);
                int t1 = body.indexOf('~');
                int t2 = (t1 >= 0) ? body.indexOf('~', t1 + 1) : -1;
                String name = (t1 >= 0) ? body.substring(0, t1) : body;
                String val  = (t1 >= 0) ? ((t2 >= 0) ? body.substring(t1 + 1, t2) : body.substring(t1 + 1)) : "";

                if (name.length() > 16) name = name.substring(0, 15) + ".";
                tft.fillCircle(12, y + 9, 4, stCol);
                tft.setTextColor(st == 'r' ? cRed : cText, cBg, true);
                tft.drawString(name, 22, y);
                if (val.length()) {
                    tft.setTextDatum(TR_DATUM);
                    tft.setTextColor(cSub, cBg, true);
                    tft.drawString(val, 232, y);
                    tft.setTextDatum(TL_DATUM);
                }
                y += 21;
            }
            if (bar < 0) break;
            rest = rest.substring(bar + 1);
        }
    }

    tft.drawFastHLine(8, 201, 224, cBorder);
    tft.setTextColor(cMuted, cBg, true);
    tft.drawString(h.name, 10, 207);
    drawNasFooter();
}

// --- View Rotation Scheduler ------------------------------------------------
static int findNextActiveNas(int afterSlot) {
    for (int i = afterSlot + 1; i < NAS_MAX_HOSTS; i++) {
        if (nasHostActive(i)) return i;
    }
    return -1;
}

static void advanceViewIfNeeded() {
    uint32_t now = millis();
    if (g_cfg.nasMode == 0 || nasActiveCount() == 0) {
        if (s_view != VIEW_CLOCK) {
            s_view = VIEW_CLOCK;
            s_viewStartMs = now;
            displayInvalidateAll();
        }
        return;
    }

    uint32_t durMs = (uint32_t)g_cfg.nasClockSec * 1000UL;
    if (s_view == VIEW_NAS_HOST) durMs = (uint32_t)g_cfg.nasHostSec * 1000UL;
    else if (s_view == VIEW_NAS_LIST) durMs = (uint32_t)g_cfg.nasListSec * 1000UL;

    bool stillValid = (s_view == VIEW_CLOCK) ||
        (s_view == VIEW_NAS_HOST && nasHostActive(s_nasSlot)) ||
        (s_view == VIEW_NAS_LIST && g_cfg.nasShowList && nasHostActive(s_nasSlot) && s_nasPage < nasActiveListPages(s_nasSlot));

    if (stillValid && (now - s_viewStartMs < durMs)) return;

    ViewKind prevView = s_view;
    int prevSlot = s_nasSlot;
    int prevPage = s_nasPage;

    // Transition to next view
    if (stillValid && s_view == VIEW_NAS_HOST && g_cfg.nasShowList && nasActiveListPages(s_nasSlot) > 0) {
        s_view = VIEW_NAS_LIST;
        s_nasPage = 0;
    } else if (stillValid && s_view == VIEW_NAS_LIST && g_cfg.nasShowList && s_nasPage + 1 < nasActiveListPages(s_nasSlot)) {
        s_nasPage++;
    } else {
        int nextSlot = (s_view == VIEW_CLOCK) ? findNextActiveNas(-1) : findNextActiveNas(s_nasSlot);
        if (nextSlot >= 0) {
            s_view = VIEW_NAS_HOST;
            s_nasSlot = nextSlot;
            s_nasPage = 0;
        } else if (g_cfg.nasMode == 2) {
            // NAS priority: loop straight to first NAS
            int first = findNextActiveNas(-1);
            if (first >= 0) {
                s_view = VIEW_NAS_HOST;
                s_nasSlot = first;
                s_nasPage = 0;
            } else {
                s_view = VIEW_CLOCK;
            }
        } else {
            s_view = VIEW_CLOCK;
        }
    }
    s_viewStartMs = now;
    if (s_view != prevView || s_nasSlot != prevSlot || s_nasPage != prevPage) {
        displayInvalidateAll();
    }
}

void displayLoop() {
    if (s_otaActive) return;
    if (s_bannerUntilMs) {
        if ((int32_t)(millis() - s_bannerUntilMs) < 0) return;
        s_bannerUntilMs = 0;
        displayInvalidateAll();
    }

    static uint32_t lastTickMs = 0;
    static uint32_t lastBrtMs = 0;
    uint32_t now = millis();
    if (now - lastBrtMs >= 30000UL) {
        lastBrtMs = now;
        displayUpdateBrightness();
    }
    if (!s_screenDirty && now - lastTickMs < 200) return;
    lastTickMs = now;

    advanceViewIfNeeded();

    if (s_view == VIEW_NAS_HOST && nasHostActive(s_nasSlot)) {
        renderNasHostView(s_nasSlot);
    } else if (s_view == VIEW_NAS_LIST && nasHostActive(s_nasSlot) && s_nasPage < nasActiveListPages(s_nasSlot)) {
        renderNasListView(s_nasSlot, s_nasPage);
    } else {
        renderClockView();
    }
}
