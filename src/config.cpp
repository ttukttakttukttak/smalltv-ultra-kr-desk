#include "config.h"
#include <LittleFS.h>
#include <ArduinoJson.h>

AppConfig g_cfg;
String g_devId;

static const char* CONFIG_PATH = "/config.json";

uint16_t hexToRgb565(const String& hex, uint16_t fallback) {
    if (hex.length() < 6) return fallback;
    const char* p = hex.c_str();
    if (*p == '#') p++;
    if (strlen(p) < 6) return fallback;
    char* end = nullptr;
    uint32_t rgb = strtoul(p, &end, 16);
    if (!end || end == p) return fallback;
    uint8_t r = (rgb >> 16) & 0xFF;
    uint8_t g = (rgb >> 8) & 0xFF;
    uint8_t b = rgb & 0xFF;
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

String configToJson(bool includeSecrets) {
    JsonDocument doc;
    doc["wifiSsid"] = g_cfg.wifiSsid;
    if (includeSecrets) {
        doc["wifiPass"] = g_cfg.wifiPass;
        doc["otaPass"] = g_cfg.otaPass;
        doc["kmaKey"] = g_cfg.kmaKey;
    } else {
        doc["hasWifiPass"] = g_cfg.wifiPass.length() > 0;
        doc["hasOtaPass"] = g_cfg.otaPass.length() > 0;
        doc["hasKmaKey"] = g_cfg.kmaKey.length() > 0;
    }
    doc["ntp1"] = g_cfg.ntp1;
    doc["ntp2"] = g_cfg.ntp2;
    doc["ntp3"] = g_cfg.ntp3;

    doc["wxEnabled"] = g_cfg.wxEnabled;
    doc["wxProvider"] = g_cfg.wxProvider;
    doc["wxModel"] = g_cfg.wxModel;
    doc["wxLocation"] = g_cfg.wxLocation;
    doc["wxLat"] = g_cfg.wxLat;
    doc["wxLon"] = g_cfg.wxLon;
    doc["wxIntervalMin"] = g_cfg.wxIntervalMin;

    doc["theme"] = g_cfg.theme;
    doc["themeAuto"] = g_cfg.themeAuto;
    doc["themeMask"] = g_cfg.themeMask;
    doc["themeSec"] = g_cfg.themeSec;
    doc["use24h"] = g_cfg.use24h;
    doc["showSeconds"] = g_cfg.showSeconds;
    doc["rotation"] = g_cfg.rotation;
    doc["colorBgr"] = g_cfg.colorBgr;
    doc["brightness"] = g_cfg.brightness;
    doc["nightEnabled"] = g_cfg.nightEnabled;
    doc["nightStart"] = g_cfg.nightStart;
    doc["nightEnd"] = g_cfg.nightEnd;
    doc["nightBrightness"] = g_cfg.nightBrightness;

    doc["clockFont"] = g_cfg.clockFont;
    doc["secFont"] = g_cfg.secFont;
    doc["uiFont"] = g_cfg.uiFont;

    doc["colorBg"] = g_cfg.colorBg;
    doc["colorCard"] = g_cfg.colorCard;
    doc["colorClock"] = g_cfg.colorClock;
    doc["colorSec"] = g_cfg.colorSec;
    doc["colorDate"] = g_cfg.colorDate;
    doc["colorAccent"] = g_cfg.colorAccent;
    doc["colorTemp"] = g_cfg.colorTemp;

    doc["nasMode"] = g_cfg.nasMode;
    doc["nasShowList"] = g_cfg.nasShowList;
    doc["nasClockSec"] = g_cfg.nasClockSec;
    doc["nasHostSec"] = g_cfg.nasHostSec;
    doc["nasListSec"] = g_cfg.nasListSec;
    doc["nasFilter"] = g_cfg.nasFilter;
    doc["nasTargets"] = g_cfg.nasTargets;

    String out;
    serializeJson(doc, out);
    return out;
}

static void applyStr(JsonDocument& doc, const char* key, String& dst, bool allowEmpty = true) {
    if (!doc[key].is<const char*>()) return;
    String v = doc[key].as<String>();
    v.trim();
    if (!allowEmpty && v.isEmpty()) return;
    dst = v;
}

bool configFromJson(const String& json) {
    JsonDocument doc;
    if (deserializeJson(doc, json) != DeserializationError::Ok) return false;

    applyStr(doc, "wifiSsid", g_cfg.wifiSsid);
    if (doc["wifiPass"].is<const char*>()) {
        String wp = doc["wifiPass"].as<String>();
        if (wp.length() > 0) g_cfg.wifiPass = wp;
    }
    if (doc["clearWifiPass"].is<bool>() && doc["clearWifiPass"].as<bool>()) {
        g_cfg.wifiPass = "";
    }
    if (doc["otaPass"].is<const char*>()) {
        String op = doc["otaPass"].as<String>();
        if (op.length() > 0) g_cfg.otaPass = op;
    }
    if (doc["clearOtaPass"].is<bool>() && doc["clearOtaPass"].as<bool>()) {
        g_cfg.otaPass = "";
    }

    applyStr(doc, "ntp1", g_cfg.ntp1, false);
    applyStr(doc, "ntp2", g_cfg.ntp2);
    applyStr(doc, "ntp3", g_cfg.ntp3);

    if (doc["wxEnabled"].is<bool>()) g_cfg.wxEnabled = doc["wxEnabled"].as<bool>();
    applyStr(doc, "wxProvider", g_cfg.wxProvider, false);
    applyStr(doc, "wxModel", g_cfg.wxModel, false);
    if (doc["kmaKey"].is<const char*>()) {
        String kk = doc["kmaKey"].as<String>();
        kk.trim();
        // If user pasted full URL containing authKey=..., extract just the key value
        int ak = kk.indexOf("authKey=");
        if (ak >= 0) {
            kk = kk.substring(ak + 8);
            int amp = kk.indexOf('&');
            if (amp >= 0) kk = kk.substring(0, amp);
            kk.trim();
        }
        if (kk.length() > 0) g_cfg.kmaKey = kk;
    }
    if (doc["clearKmaKey"].is<bool>() && doc["clearKmaKey"].as<bool>()) {
        g_cfg.kmaKey = "";
    }
    applyStr(doc, "wxLocation", g_cfg.wxLocation, false);
    applyStr(doc, "wxLat", g_cfg.wxLat, false);
    applyStr(doc, "wxLon", g_cfg.wxLon, false);
    if (doc["wxIntervalMin"].is<int>()) {
        int iv = doc["wxIntervalMin"].as<int>();
        g_cfg.wxIntervalMin = constrain(iv, 3, 120);
    }

    if (doc["theme"].is<int>()) {
        int th = doc["theme"].as<int>();
        if (th == 4) th = 2; // Migrate previous Theme 5 (Minimal) cleanly
        g_cfg.theme = constrain(th, 0, 2);
    }
    if (doc["themeAuto"].is<bool>()) g_cfg.themeAuto = doc["themeAuto"].as<bool>();
    if (doc["themeMask"].is<int>()) {
        int m = doc["themeMask"].as<int>() & 0x07;
        g_cfg.themeMask = m ? (uint8_t)m : 0x02;
    }
    if (doc["themeSec"].is<int>()) g_cfg.themeSec = constrain(doc["themeSec"].as<int>(), 5, 600);
    if (doc["use24h"].is<bool>()) g_cfg.use24h = doc["use24h"].as<bool>();
    if (doc["showSeconds"].is<bool>()) g_cfg.showSeconds = doc["showSeconds"].as<bool>();
    if (doc["rotation"].is<int>()) g_cfg.rotation = doc["rotation"].as<int>() & 3;
    if (doc["colorBgr"].is<bool>()) g_cfg.colorBgr = doc["colorBgr"].as<bool>();
    else if (doc["colorBgr"].is<int>()) g_cfg.colorBgr = (doc["colorBgr"].as<int>() != 0);
    if (doc["brightness"].is<int>()) g_cfg.brightness = constrain(doc["brightness"].as<int>(), 1, 100);
    if (doc["nightEnabled"].is<bool>()) g_cfg.nightEnabled = doc["nightEnabled"].as<bool>();
    if (doc["nightStart"].is<int>()) g_cfg.nightStart = constrain(doc["nightStart"].as<int>(), 0, 23);
    if (doc["nightEnd"].is<int>()) g_cfg.nightEnd = constrain(doc["nightEnd"].as<int>(), 0, 23);
    if (doc["nightBrightness"].is<int>()) g_cfg.nightBrightness = constrain(doc["nightBrightness"].as<int>(), 1, 100);

    applyStr(doc, "clockFont", g_cfg.clockFont);
    applyStr(doc, "secFont", g_cfg.secFont);
    applyStr(doc, "uiFont", g_cfg.uiFont);

    applyStr(doc, "colorBg", g_cfg.colorBg, false);
    applyStr(doc, "colorCard", g_cfg.colorCard, false);
    applyStr(doc, "colorClock", g_cfg.colorClock, false);
    applyStr(doc, "colorSec", g_cfg.colorSec, false);
    applyStr(doc, "colorDate", g_cfg.colorDate, false);
    applyStr(doc, "colorAccent", g_cfg.colorAccent, false);
    applyStr(doc, "colorTemp", g_cfg.colorTemp, false);

    if (doc["nasMode"].is<int>()) g_cfg.nasMode = constrain(doc["nasMode"].as<int>(), 0, 2);
    if (doc["nasShowList"].is<bool>()) g_cfg.nasShowList = doc["nasShowList"].as<bool>();
    if (doc["nasClockSec"].is<int>()) g_cfg.nasClockSec = constrain(doc["nasClockSec"].as<int>(), 3, 120);
    if (doc["nasHostSec"].is<int>()) g_cfg.nasHostSec = constrain(doc["nasHostSec"].as<int>(), 3, 60);
    if (doc["nasListSec"].is<int>()) g_cfg.nasListSec = constrain(doc["nasListSec"].as<int>(), 3, 60);
    applyStr(doc, "nasFilter", g_cfg.nasFilter, false);
    applyStr(doc, "nasTargets", g_cfg.nasTargets);

    return true;
}

bool configLoad() {
    if (!LittleFS.exists(CONFIG_PATH)) return false;
    File f = LittleFS.open(CONFIG_PATH, "r");
    if (!f) return false;
    String content = f.readString();
    f.close();
    return configFromJson(content);
}

bool configSave() {
    File f = LittleFS.open(CONFIG_PATH, "w");
    if (!f) return false;
    String json = configToJson(true);
    size_t written = f.print(json);
    f.close();
    return written == json.length();
}

void configReset() {
    g_cfg = AppConfig();
    LittleFS.remove(CONFIG_PATH);
    configSave();
}
