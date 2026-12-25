#include "web_server.h"
#include "web_index_gz.h"
#include "config.h"
#include "weather.h"
#include "nas_monitor.h"
#include "display_ui.h"

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <Updater.h>
#include <time.h>

static ESP8266WebServer s_server(80);
static File s_uploadFile;
static String s_uploadPath;
static bool s_uploadOk = false;
static String s_uploadErr;
static bool s_rebootPending = false;
static uint32_t s_rebootAtMs = 0;

static void scheduleReboot(uint32_t delayMs = 800) {
    s_rebootPending = true;
    s_rebootAtMs = millis() + delayMs;
}

static String sanitizeFontName(String raw) {
    int slash = raw.lastIndexOf('/');
    if (slash >= 0) raw = raw.substring(slash + 1);
    slash = raw.lastIndexOf('\\');
    if (slash >= 0) raw = raw.substring(slash + 1);
    String out;
    for (size_t i = 0; i < raw.length() && out.length() < 28; i++) {
        char c = raw[i];
        if (isalnum((unsigned char)c) || c == '_' || c == '-' || c == '.') out += c;
    }
    if (!out.endsWith(".vlw")) out += ".vlw";
    if (out.length() <= 4) out = "custom.vlw";
    return "/fonts/" + out;
}

static void handleRoot() {
    s_server.sendHeader("Content-Encoding", "gzip");
    s_server.sendHeader("Cache-Control", "no-cache");
    s_server.send_P(200, "text/html; charset=utf-8",
                    reinterpret_cast<const char*>(WEB_INDEX_GZ), WEB_INDEX_GZ_LEN);
}

static void handleGetConfig() {
    s_server.send(200, "application/json; charset=utf-8", configToJson(false));
}

static void handlePostConfig() {
    if (!s_server.hasArg("plain")) {
        s_server.send(400, "text/plain; charset=utf-8", "Empty body");
        return;
    }
    String oldNtp1 = g_cfg.ntp1, oldNtp2 = g_cfg.ntp2, oldNtp3 = g_cfg.ntp3;
    String oldLat = g_cfg.wxLat, oldLon = g_cfg.wxLon;
    String oldProv = g_cfg.wxProvider, oldMod = g_cfg.wxModel, oldKey = g_cfg.kmaKey;
    bool oldWx = g_cfg.wxEnabled;

    if (!configFromJson(s_server.arg("plain"))) {
        s_server.send(400, "text/plain; charset=utf-8", "Invalid JSON");
        return;
    }
    configSave();
    displayApplySettings();

    if (oldNtp1 != g_cfg.ntp1 || oldNtp2 != g_cfg.ntp2 || oldNtp3 != g_cfg.ntp3) {
        applyNtpConfig();
    }
    if (oldLat != g_cfg.wxLat || oldLon != g_cfg.wxLon || oldProv != g_cfg.wxProvider ||
        oldMod != g_cfg.wxModel || oldKey != g_cfg.kmaKey || (!oldWx && g_cfg.wxEnabled)) {
        weatherInit();
    }
    s_server.send(200, "application/json", "{\"ok\":true}");
}

static void handleStatus() {
    JsonDocument doc;
    doc["host"] = g_devId;
    doc["ip"] = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
    doc["apMode"] = (WiFi.status() != WL_CONNECTED);

    time_t now = time(nullptr);
    if (now > 1700000000UL) {
        struct tm t;
        localtime_r(&now, &t);
        char buf[64];
        snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
                 t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
                 t.tm_hour, t.tm_min, t.tm_sec);
        doc["time"] = buf;
    } else {
        doc["time"] = "동기화 중";
    }

    doc["wxValid"] = g_wx.valid;
    doc["wxTemp"] = g_wx.temp;
    doc["wxDesc"] = g_wx.valid ? weatherDescKr(g_wx.weatherCode) : "";
    doc["wxError"] = g_wx.lastError;
    doc["wxProvider"] = g_cfg.wxProvider;
    doc["freeHeap"] = ESP.getFreeHeap();

    FSInfo fsInfo;
    if (LittleFS.info(fsInfo)) {
        doc["fsTotal"] = fsInfo.totalBytes;
        doc["fsFree"] = fsInfo.totalBytes - fsInfo.usedBytes;
    }

    // Embed NAS active list
    JsonDocument nasDoc;
    deserializeJson(nasDoc, nasSummaryJson());
    doc["nas"] = nasDoc.as<JsonArray>();

    String out;
    serializeJson(doc, out);
    s_server.send(200, "application/json; charset=utf-8", out);
}

static void handleWeatherRefresh() {
    bool ok = weatherFetchNow();
    JsonDocument doc;
    doc["ok"] = ok;
    doc["error"] = g_wx.lastError;
    String out;
    serializeJson(doc, out);
    s_server.send(200, "application/json; charset=utf-8", out);
}

static void handleListFonts() {
    JsonDocument doc;
    JsonArray arr = doc["fonts"].to<JsonArray>();
    Dir dir = LittleFS.openDir("/fonts");
    while (dir.next()) {
        if (!dir.isFile()) continue;
        String name = dir.fileName();
        if (!name.endsWith(".vlw")) continue;
        JsonObject o = arr.add<JsonObject>();
        o["name"] = name;
        o["path"] = "/fonts/" + name;
        o["size"] = dir.fileSize();
    }
    String out;
    serializeJson(doc, out);
    s_server.send(200, "application/json; charset=utf-8", out);
}

static void handleFontUploadData() {
    HTTPUpload& up = s_server.upload();
    if (up.status == UPLOAD_FILE_START) {
        LittleFS.mkdir("/fonts");
        String reqName = s_server.hasArg("name") ? s_server.arg("name") : up.filename;
        s_uploadPath = sanitizeFontName(reqName);
        s_uploadOk = false;
        s_uploadErr = "";
        s_uploadFile = LittleFS.open(s_uploadPath, "w");
        if (!s_uploadFile) {
            s_uploadErr = "파일 생성 실패";
        }
    } else if (up.status == UPLOAD_FILE_WRITE) {
        if (s_uploadFile) {
            if (s_uploadFile.size() + up.currentSize > 400000) {
                s_uploadErr = "파일이 너무 큽니다 (최대 400KB)";
                s_uploadFile.close();
                LittleFS.remove(s_uploadPath);
            } else {
                s_uploadFile.write(up.buf, up.currentSize);
            }
        }
    } else if (up.status == UPLOAD_FILE_END) {
        if (s_uploadFile) {
            s_uploadFile.close();
            if (displayValidateVlw(s_uploadPath, s_uploadErr)) {
                s_uploadOk = true;
            } else {
                LittleFS.remove(s_uploadPath);
                s_uploadOk = false;
            }
        }
    }
}

static void handleFontUploadDone() {
    if (s_uploadOk) {
        displayInvalidateAll();
        s_server.send(200, "text/plain; charset=utf-8", "OK: " + s_uploadPath);
    } else {
        s_server.send(400, "text/plain; charset=utf-8", s_uploadErr.length() ? s_uploadErr : "업로드 실패");
    }
}

static void handleFontDelete() {
    String path = s_server.arg("path");
    if (!path.startsWith("/fonts/") || path.indexOf("..") >= 0) {
        s_server.send(400, "text/plain", "Invalid path");
        return;
    }
    LittleFS.remove(path);
    bool changed = false;
    if (g_cfg.clockFont == path) { g_cfg.clockFont = ""; changed = true; }
    if (g_cfg.secFont == path)   { g_cfg.secFont = ""; changed = true; }
    if (g_cfg.uiFont == path)    { g_cfg.uiFont = ""; changed = true; }
    if (changed) configSave();
    displayInvalidateAll();
    s_server.send(200, "text/plain", "OK");
}

static void handleViewSwitch() {
    int v = s_server.arg("v").toInt();
    displayForceView(v);
    s_server.send(200, "text/plain", "OK");
}

static void handleThemeQuick() {
    int t = constrain(s_server.arg("t").toInt(), 0, 2);
    g_cfg.theme = (uint8_t)t;
    g_cfg.themeAuto = false;
    configSave();
    displaySetThemeNow((uint8_t)t);
    s_server.send(200, "application/json", "{\"ok\":true}");
}

static void handleReboot() {
    s_server.send(200, "text/plain", "Rebooting...");
    scheduleReboot(700);
}

static void handleReset() {
    configReset();
    s_server.send(200, "text/plain", "Resetting...");
    scheduleReboot(700);
}

// --- Web OTA Firmware Update (/update) --------------------------------------
static size_t s_otaWritten = 0;
static size_t s_otaTotal = 0;

static void handleOtaGet() {
    s_server.send(200, "text/html; charset=utf-8",
        F("<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
          "<title>OTA Update</title></head><body style='font-family:sans-serif;background:#0b0e14;color:#fff;padding:24px'>"
          "<h2>SmallTV-Ultra 펌웨어 OTA 업데이트</h2>"
          "<form method='POST' action='/update' enctype='multipart/form-data'>"
          "<input type='file' name='firmware' accept='.bin,.bin.gz' required><br><br>"
          "<button type='submit' style='padding:10px 18px;font-size:15px'>업데이트 시작</button>"
          "</form><p><a href='/' style='color:#38bdf8'>← 설정으로 돌아가기</a></p></body></html>"));
}

static void handleOtaUpload() {
    HTTPUpload& up = s_server.upload();
    if (up.status == UPLOAD_FILE_START) {
        s_otaWritten = 0;
        s_otaTotal = s_server.header("Content-Length").toInt();
        displayShowOtaProgress(0, "펌웨어 업데이트");
        uint32_t maxSpace = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
        if (!Update.begin(maxSpace, U_FLASH)) {
            Update.printError(Serial);
        }
    } else if (up.status == UPLOAD_FILE_WRITE) {
        if (Update.write(up.buf, up.currentSize) != up.currentSize) {
            Update.printError(Serial);
        }
        s_otaWritten += up.currentSize;
        uint8_t pct = (s_otaTotal > 0) ? (uint8_t)min<size_t>(99, (s_otaWritten * 100U) / s_otaTotal) : 50;
        displayShowOtaProgress(pct, "펌웨어 업데이트");
        yield();
    } else if (up.status == UPLOAD_FILE_END) {
        if (Update.end(true)) {
            displayShowOtaProgress(100, "업데이트 완료!");
        } else {
            Update.printError(Serial);
            displaySetOtaActive(false);
        }
    } else if (up.status == UPLOAD_FILE_ABORTED) {
        Update.end();
        displaySetOtaActive(false);
    }
}

static void handleOtaDone() {
    bool ok = !Update.hasError();
    s_server.sendHeader("Connection", "close");
    if (ok) {
        s_server.send(200, "text/html; charset=utf-8",
            F("<!doctype html><html><head><meta charset='utf-8'><meta http-equiv='refresh' content='10;url=/'></head>"
              "<body style='font-family:sans-serif;background:#0b0e14;color:#4ade80;padding:24px'>"
              "<h2>업데이트 성공! 재부팅 중입니다...</h2><p>10초 후 자동으로 이동합니다.</p></body></html>"));
        scheduleReboot(1000);
    } else {
        s_server.send(500, "text/plain; charset=utf-8", String("OTA Failed: ") + Update.getErrorString());
    }
}

void webServerInit() {
    s_server.on("/", HTTP_GET, handleRoot);
    s_server.on("/api/config", HTTP_GET, handleGetConfig);
    s_server.on("/api/config", HTTP_POST, handlePostConfig);
    s_server.on("/api/status", HTTP_GET, handleStatus);
    s_server.on("/api/weather/refresh", HTTP_POST, handleWeatherRefresh);
    s_server.on("/api/fonts", HTTP_GET, handleListFonts);
    s_server.on("/api/fonts/upload", HTTP_POST, handleFontUploadDone, handleFontUploadData);
    s_server.on("/api/fonts/delete", HTTP_POST, handleFontDelete);
    s_server.on("/api/view", HTTP_POST, handleViewSwitch);
    s_server.on("/api/theme", HTTP_POST, handleThemeQuick);
    s_server.on("/api/reboot", HTTP_POST, handleReboot);
    s_server.on("/api/reset", HTTP_POST, handleReset);

    s_server.on("/update", HTTP_GET, handleOtaGet);
    s_server.on("/update", HTTP_POST, handleOtaDone, handleOtaUpload);

    // Captive portal redirect in AP mode
    s_server.onNotFound([]() {
        s_server.sendHeader("Location", String("http://") + s_server.client().localIP().toString() + "/", true);
        s_server.send(302, "text/plain", "");
    });

    s_server.collectHeaders("Content-Length");
    s_server.begin();
}

void webServerLoop() {
    s_server.handleClient();
    if (s_rebootPending && (int32_t)(millis() - s_rebootAtMs) >= 0) {
        delay(100);
        ESP.restart();
    }
}
