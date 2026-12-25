#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <DNSServer.h>
#include <ArduinoOTA.h>
#include <LittleFS.h>
#include <time.h>

#include "config.h"
#include "weather.h"
#include "nas_monitor.h"
#include "display_ui.h"
#include "web_server.h"

static DNSServer s_dns;
static bool s_apMode = false;
static bool s_otaStarted = false;
static uint32_t s_wifiRetryMs = 0;

void applyNtpConfig() {
    // KST (UTC+9, no DST) — Primary: ntp.kriss.re.kr (KRISS), NO China servers
    const char* s1 = g_cfg.ntp1.length() ? g_cfg.ntp1.c_str() : "ntp.kriss.re.kr";
    const char* s2 = g_cfg.ntp2.length() ? g_cfg.ntp2.c_str() : nullptr;
    const char* s3 = g_cfg.ntp3.length() ? g_cfg.ntp3.c_str() : nullptr;
    configTime("KST-9", s1, s2, s3);
}

static void startArduinoOta() {
    if (s_otaStarted) return;
    ArduinoOTA.setHostname(g_devId.c_str());
    if (g_cfg.otaPass.length() > 0) {
        ArduinoOTA.setPassword(g_cfg.otaPass.c_str());
    }
    ArduinoOTA.onStart([]() {
        displayShowOtaProgress(0, "OTA 업데이트");
    });
    ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
        uint8_t pct = total ? (uint8_t)((progress * 100U) / total) : 0;
        displayShowOtaProgress(pct, "OTA 업데이트");
    });
    ArduinoOTA.onEnd([]() {
        displayShowOtaProgress(100, "업데이트 완료!");
    });
    ArduinoOTA.onError([](ota_error_t) {
        displaySetOtaActive(false);
    });
    ArduinoOTA.begin();
    s_otaStarted = true;
}

static void startApMode() {
    s_apMode = true;
    String apName = "SmallTV-Clock";
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(apName.c_str());
    s_dns.start(53, "*", WiFi.softAPIP());
    displayShowApSetup(apName);
}

static bool connectWifi(uint32_t timeoutMs) {
    WiFi.mode(WIFI_STA);
    WiFi.hostname(g_devId);
    WiFi.setAutoReconnect(true);

    if (g_cfg.wifiSsid.length() > 0) {
        displayShowBoot("Wi-Fi 연결 중...", g_cfg.wifiSsid);
        WiFi.begin(g_cfg.wifiSsid.c_str(), g_cfg.wifiPass.c_str());
    } else {
        // Try ESP8266 SDK saved Wi-Fi credentials (seamless migration from stock firmware!)
        String sdkSsid = WiFi.SSID();
        if (sdkSsid.length() == 0) return false;
        displayShowBoot("Wi-Fi 자동 연결 중...", sdkSsid);
        WiFi.begin();
    }

    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
        delay(150);
        yield();
    }
    return WiFi.status() == WL_CONNECTED;
}

void setup() {
    Serial.begin(115200);
    Serial.println(F("\n[SmallTV-Ultra Korean Custom Firmware]"));

    char idBuf[24];
    snprintf(idBuf, sizeof(idBuf), "smalltv-%06x", ESP.getChipId() & 0xFFFFFF);
    g_devId = idBuf;

    // Mount LittleFS (auto-format if first boot after stock firmware)
    if (!LittleFS.begin()) {
        LittleFS.format();
        LittleFS.begin();
    }
    LittleFS.mkdir("/fonts");
    configLoad();

    displayInit();
    displayShowBoot("부팅 중...", g_devId);

    bool connected = connectWifi(16000);
    if (connected) {
        s_apMode = false;
        applyNtpConfig();
        MDNS.begin(g_devId.c_str());
        MDNS.addService("http", "tcp", 80);
        startArduinoOta();
        weatherInit();
        nasInit();
        displayShowWifiInfo(WiFi.localIP().toString(), g_devId);
    } else {
        startApMode();
    }

    webServerInit();
}

void loop() {
    webServerLoop();

    if (s_apMode) {
        s_dns.processNextRequest();
        // If Wi-Fi connects in background (e.g. router came back), switch to normal mode
        if (WiFi.status() == WL_CONNECTED) {
            s_dns.stop();
            WiFi.softAPdisconnect(true);
            WiFi.mode(WIFI_STA);
            s_apMode = false;
            applyNtpConfig();
            MDNS.begin(g_devId.c_str());
            startArduinoOta();
            weatherInit();
            nasInit();
            displayShowWifiInfo(WiFi.localIP().toString(), g_devId);
        }
        return;
    }

    if (WiFi.status() == WL_CONNECTED) {
        if (s_otaStarted) ArduinoOTA.handle();
        MDNS.update();
        weatherLoop();
        nasLoop();
    } else if (millis() - s_wifiRetryMs > 30000UL) {
        s_wifiRetryMs = millis();
        WiFi.reconnect();
    }

    displayLoop();
    yield();
}
