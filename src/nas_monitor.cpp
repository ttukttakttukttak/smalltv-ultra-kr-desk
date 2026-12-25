#include "nas_monitor.h"
#include "config.h"
#include <ESP8266WiFi.h>
#include <WiFiUdp.h>
#include <ArduinoJson.h>

static constexpr uint16_t NAS_UDP_PORT = 4210;
static constexpr uint16_t NAS_BEACON_PORT = 4211;
static constexpr uint32_t NAS_BEACON_MS = 5000;

NasHost g_nasHosts[NAS_MAX_HOSTS];
static WiFiUDP s_udp;
static bool s_udpStarted = false;
static uint32_t s_lastBeaconMs = 0;

void nasInit() {
    s_udpStarted = false;
    s_lastBeaconMs = 0;
}

static String extractHostName(const String& line) {
    // "HOST nas|..." or "LIST nas|..." -> "nas"
    int bar = line.indexOf('|');
    if (bar < 0) return line.substring(5);
    return line.substring(5, bar);
}

static int findOrAllocSlot(const String& name, bool create) {
    int freeSlot = -1;
    int oldestSlot = 0;
    for (int i = 0; i < NAS_MAX_HOSTS; i++) {
        if (g_nasHosts[i].updatedAtMs && g_nasHosts[i].name == name) return i;
        if (!g_nasHosts[i].updatedAtMs && freeSlot < 0) freeSlot = i;
    }
    if (!create) return -1;
    if (freeSlot >= 0) return freeSlot;
    for (int i = 1; i < NAS_MAX_HOSTS; i++) {
        if (g_nasHosts[i].updatedAtMs < g_nasHosts[oldestSlot].updatedAtMs) oldestSlot = i;
    }
    g_nasHosts[oldestSlot].pageCount = 0;
    return oldestSlot;
}

static void storeHostLine(const String& line) {
    String name = extractHostName(line);
    name.trim();
    if (name.isEmpty()) return;
    int idx = findOrAllocSlot(name, true);
    if (idx < 0) return;
    NasHost& h = g_nasHosts[idx];
    if (h.name != name) {
        h.pageCount = 0;
        h.listAtMs = 0;
    }
    h.name = name;
    h.rawLine = line;
    h.updatedAtMs = millis();
    if (h.updatedAtMs == 0) h.updatedAtMs = 1;
    h.seq++;
}

static void storeListLine(const String& line) {
    // "LIST nas|1/2|Docker|...|summary|row1|row2"
    String name = extractHostName(line);
    name.trim();
    if (name.isEmpty()) return;
    int idx = findOrAllocSlot(name, false);
    if (idx < 0) return;
    int b1 = line.indexOf('|');
    int sl = line.indexOf('/', b1 + 1);
    int b2 = line.indexOf('|', b1 + 1);
    if (b1 < 0 || sl < 0 || b2 < 0 || sl > b2) return;
    int pageNum = line.substring(b1 + 1, sl).toInt();
    int totalPages = line.substring(sl + 1, b2).toInt();
    if (pageNum < 1 || totalPages < 1 || pageNum > NAS_MAX_PAGES) return;
    if (totalPages > NAS_MAX_PAGES) totalPages = NAS_MAX_PAGES;
    NasHost& h = g_nasHosts[idx];
    h.pageCount = (uint8_t)totalPages;
    h.listPages[pageNum - 1] = line.substring(b2 + 1);
    h.listAtMs = millis();
    if (h.listAtMs == 0) h.listAtMs = 1;
}

static void sendBeaconTo(const IPAddress& ip) {
    s_udp.beginPacket(ip, NAS_BEACON_PORT);
    s_udp.print(F("DISPLAY "));
    s_udp.print(g_devId);
    s_udp.print('\n');
    s_udp.endPacket();
}

static void sendBeacons() {
    // Broadcast on local subnet
    IPAddress local = WiFi.localIP();
    IPAddress mask = WiFi.subnetMask();
    IPAddress bcast(
        (local[0] & mask[0]) | (~mask[0] & 0xFF),
        (local[1] & mask[1]) | (~mask[1] & 0xFF),
        (local[2] & mask[2]) | (~mask[2] & 0xFF),
        (local[3] & mask[3]) | (~mask[3] & 0xFF)
    );
    sendBeaconTo(bcast);

    // Optional explicit unicast targets (comma-separated IPs)
    if (g_cfg.nasTargets.length() > 0) {
        int start = 0;
        while (start < (int)g_cfg.nasTargets.length()) {
            int comma = g_cfg.nasTargets.indexOf(',', start);
            String tok = (comma < 0) ? g_cfg.nasTargets.substring(start)
                                     : g_cfg.nasTargets.substring(start, comma);
            tok.trim();
            IPAddress ip;
            if (tok.length() > 0 && ip.fromString(tok)) {
                sendBeaconTo(ip);
            }
            if (comma < 0) break;
            start = comma + 1;
        }
    }
}

void nasLoop() {
    if (g_cfg.nasMode == 0 || WiFi.status() != WL_CONNECTED) return;

    if (!s_udpStarted) {
        s_udpStarted = s_udp.begin(NAS_UDP_PORT);
        if (!s_udpStarted) return;
    }

    uint32_t now = millis();
    if (s_lastBeaconMs == 0 || now - s_lastBeaconMs >= NAS_BEACON_MS) {
        s_lastBeaconMs = now;
        sendBeacons();
    }

    int pktLen;
    int budget = 6;
    while (budget-- > 0 && (pktLen = s_udp.parsePacket()) > 0) {
        static char buf[1024];
        int n = s_udp.read(buf, sizeof(buf) - 1);
        if (n <= 0) continue;
        buf[n] = '\0';
        String line(buf);
        line.trim();
        if (line.startsWith(F("HOST "))) {
            storeHostLine(line);
        } else if (line.startsWith(F("LIST "))) {
            storeListLine(line);
        }
    }
}

bool nasHostActive(int idx) {
    if (idx < 0 || idx >= NAS_MAX_HOSTS) return false;
    const NasHost& h = g_nasHosts[idx];
    if (!h.updatedAtMs || h.name.isEmpty()) return false;
    if (millis() - h.updatedAtMs > NAS_STALE_MS) return false;
    if (g_cfg.nasFilter.length() > 0 && !g_cfg.nasFilter.equalsIgnoreCase(F("all"))) {
        return h.name.equalsIgnoreCase(g_cfg.nasFilter);
    }
    return true;
}

int nasActiveCount() {
    int c = 0;
    for (int i = 0; i < NAS_MAX_HOSTS; i++) {
        if (nasHostActive(i)) c++;
    }
    return c;
}

uint8_t nasActiveListPages(int idx) {
    if (!nasHostActive(idx)) return 0;
    const NasHost& h = g_nasHosts[idx];
    if (!h.pageCount || !h.listAtMs) return 0;
    if (millis() - h.listAtMs > NAS_LIST_TTL_MS) return 0;
    return h.pageCount;
}

String nasSummaryJson() {
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    uint32_t now = millis();
    for (int i = 0; i < NAS_MAX_HOSTS; i++) {
        if (!nasHostActive(i)) continue;
        JsonObject o = arr.add<JsonObject>();
        o["name"] = g_nasHosts[i].name;
        o["ageSec"] = (now - g_nasHosts[i].updatedAtMs) / 1000;
        o["pages"] = nasActiveListPages(i);
    }
    String out;
    serializeJson(doc, out);
    return out;
}
