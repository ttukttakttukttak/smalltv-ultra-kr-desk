#include "weather.h"
#include "config.h"
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <ArduinoJson.h>
#include <cmath>
#include <ctime>
#include <functional>

WeatherData g_wx;
static uint32_t s_nextFetchMs = 0;
static int s_lastFetchedHour = -1;

// Daily TMN/TMX cache for KMA (avoids re-fetching 02:00 forecast every 10 min)
static String s_kmaDailyDate = "";
static int s_kmaDailyNx = -1, s_kmaDailyNy = -1;
static bool s_kmaDailyValid = false;
static float s_kmaDailyMin = 0.0f, s_kmaDailyMax = 0.0f;

void weatherInit() {
    s_nextFetchMs = 0;
    s_lastFetchedHour = -1;
    s_kmaDailyValid = false;
}

uint8_t weatherIconKind(int c) {
    if (c == 0) return 0;                        // 맑음
    if (c == 1 || c == 2) return 1;              // 구름조금
    if (c == 3) return 2;                        // 흐림
    if (c == 45 || c == 48) return 3;            // 안개
    if ((c >= 71 && c <= 77) || c == 85 || c == 86) return 5; // 눈
    if (c >= 95) return 6;                       // 뇌우
    if (c >= 51) return 4;                       // 비/이슬비/소나기
    return 2;
}

const char* weatherDescKr(int c) {
    switch (c) {
        case 0: return "맑음";
        case 1:
        case 2: return "구름조금";
        case 3: return "흐림";
        case 45:
        case 48: return "안개";
        case 51:
        case 53:
        case 55:
        case 56:
        case 57: return "이슬비";
        case 61:
        case 63:
        case 65:
        case 66:
        case 67: return "비";
        case 71:
        case 73:
        case 75:
        case 77:
        case 85:
        case 86: return "눈";
        case 80:
        case 81:
        case 82: return "소나기";
        case 95:
        case 96:
        case 99: return "뇌우";
        default: return "흐림";
    }
}

// --- KMA Lambert Conformal Conic (lat/lon -> nx, ny) ------------------------
static void latLonToKmaGrid(double lat, double lon, int& nx, int& ny) {
    constexpr double RE = 6371.00877, GRID = 5.0;
    constexpr double SLAT1 = 30.0, SLAT2 = 60.0, OLON = 126.0, OLAT = 38.0;
    constexpr double XO = 43.0, YO = 136.0;
    constexpr double DEGRAD = 3.14159265358979323846 / 180.0;

    double re = RE / GRID;
    double slat1 = SLAT1 * DEGRAD, slat2 = SLAT2 * DEGRAD;
    double olon = OLON * DEGRAD, olat = OLAT * DEGRAD;

    double sn = log(cos(slat1) / cos(slat2)) /
                log(tan(M_PI * 0.25 + slat2 * 0.5) / tan(M_PI * 0.25 + slat1 * 0.5));
    double sf = pow(tan(M_PI * 0.25 + slat1 * 0.5), sn) * cos(slat1) / sn;
    double ro = re * sf / pow(tan(M_PI * 0.25 + olat * 0.5), sn);
    double ra = re * sf / pow(tan(M_PI * 0.25 + lat * DEGRAD * 0.5), sn);
    double theta = lon * DEGRAD - olon;
    if (theta > M_PI) theta -= 2.0 * M_PI;
    if (theta < -M_PI) theta += 2.0 * M_PI;
    theta *= sn;

    nx = (int)floor(ra * sin(theta) + XO + 0.5);
    ny = (int)floor(ro - ra * cos(theta) + YO + 0.5);
}

static int kmaSkyPtyToWmo(int sky, int pty) {
    switch (pty) {
        case 1: return 61; // 비
        case 2: return 71; // 비/눈
        case 3: return 71; // 눈
        case 4: return 80; // 소나기
        case 5: return 51; // 빗방울(이슬비)
        case 6: return 71; // 빗방울눈날림
        case 7: return 71; // 눈날림
        default: break;
    }
    if (sky <= 1) return 0; // 맑음
    if (sky <= 3) return 2; // 구름많음/조금
    return 3;               // 흐림
}

static float calcApparentTemp(float tempC, int rh, float windMs) {
    if (tempC <= 10.0f && windMs >= 1.3f) {
        float vKmh = windMs * 3.6f;
        float vp = powf(vKmh, 0.16f);
        return 13.12f + 0.6215f * tempC - 11.37f * vp + 0.3965f * tempC * vp;
    }
    // Steadman apparent temperature
    float e = (rh / 100.0f) * 6.105f * expf((17.27f * tempC) / (237.7f + tempC));
    return tempC + 0.33f * e - 0.70f * windMs - 4.0f;
}

static bool isKoreanDaytime(int hour) {
    return hour >= 6 && hour < 19;
}

static int readStreamByte(WiFiClient* stream, uint32_t timeoutMs = 4000) {
    uint32_t start = millis();
    while (millis() - start < timeoutMs) {
        if (stream->available()) return stream->read();
        if (!stream->connected()) return -1;
        delay(1);
        yield();
    }
    return -1;
}

// Low-RAM streaming parser for KMA JSON {"response":{"body":{"items":{"item":[{...},...]}}}}
// Frames one {...} JSON object at a time into a tiny stack buffer (~400 bytes RAM!)
static bool streamKmaItems(
    const String& url,
    const std::function<void(const char* cat, const char* fDate, const char* fTime, const char* val)>& onItem,
    String& errOut
) {
    WiFiClient client;
    HTTPClient http;
    http.setTimeout(8000);
    http.useHTTP10(true); // Prevents chunked transfer encoding
    if (!http.begin(client, url)) {
        errOut = "KMA 연결 실패";
        return false;
    }

    int code = http.GET();
    if (code != HTTP_CODE_OK) {
        errOut = (code == 401 || code == 403) ? "KMA 인증키 오류(401)" : (String("KMA HTTP ") + code);
        http.end();
        return false;
    }

    WiFiClient* stream = http.getStreamPtr();
    stream->setTimeout(5000);

    if (!stream->find("\"item\":[")) {
        errOut = "KMA 데이터 없음(활용신청 확인)";
        http.end();
        return false;
    }

    JsonDocument itemDoc;
    char objBuf[384];
    int parsed = 0;

    while (parsed < 400) {
        yield();
        // Advance to next '{' or end ']'
        int c;
        do {
            c = readStreamByte(stream, 4000);
        } while (c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == ',');
        if (c != '{') break; // Reached ']' or EOF

        // Read balanced JSON object {...} into objBuf
        size_t pos = 0;
        objBuf[pos++] = '{';
        int depth = 1;
        bool inStr = false;
        bool esc = false;
        while (depth > 0 && pos < sizeof(objBuf) - 1) {
            c = readStreamByte(stream, 4000);
            if (c < 0) break;
            char ch = (char)c;
            objBuf[pos++] = ch;
            if (inStr) {
                if (esc) esc = false;
                else if (ch == '\\') esc = true;
                else if (ch == '"') inStr = false;
            } else {
                if (ch == '"') inStr = true;
                else if (ch == '{') depth++;
                else if (ch == '}') depth--;
            }
        }
        objBuf[pos] = '\0';
        if (depth != 0) break;

        itemDoc.clear();
        if (deserializeJson(itemDoc, objBuf) != DeserializationError::Ok) continue;

        const char* cat = itemDoc["category"] | "";
        const char* fDate = itemDoc["fcstDate"] | "";
        const char* fTime = itemDoc["fcstTime"] | "";
        const char* val = itemDoc["fcstValue"].is<const char*>()
            ? itemDoc["fcstValue"].as<const char*>()
            : (itemDoc["obsrValue"] | "");
        onItem(cat, fDate, fTime, val);
        parsed++;
    }

    http.end();
    if (parsed == 0) {
        errOut = "KMA 응답 파싱 실패";
        return false;
    }
    return true;
}

static bool fetchKmaWeather() {
    if (g_cfg.kmaKey.isEmpty()) {
        g_wx.lastError = "기상청 인증키 미입력";
        s_nextFetchMs = millis() + 60000UL;
        return false;
    }

    time_t now = time(nullptr);
    if (now < 1700000000UL) {
        g_wx.lastError = "NTP 시간 대기 중";
        s_nextFetchMs = millis() + 5000UL;
        return false;
    }

    int nx = 60, ny = 127;
    latLonToKmaGrid(g_cfg.wxLat.toDouble(), g_cfg.wxLon.toDouble(), nx, ny);

    struct tm nowTm;
    localtime_r(&now, &nowTm);
    char todayDate[12];
    snprintf(todayDate, sizeof(todayDate), "%04d%02d%02d",
             nowTm.tm_year + 1900, nowTm.tm_mon + 1, nowTm.tm_mday);

    // 1) 초단기실황 (getUltraSrtNcst) — published at HH:00, ready after HH:10
    time_t ncstT = now - 15 * 60;
    struct tm ncstTm;
    localtime_r(&ncstT, &ncstTm);
    char ncstDate[12], ncstTime[8];
    snprintf(ncstDate, sizeof(ncstDate), "%04d%02d%02d",
             ncstTm.tm_year + 1900, ncstTm.tm_mon + 1, ncstTm.tm_mday);
    snprintf(ncstTime, sizeof(ncstTime), "%02d00", ncstTm.tm_hour);

    String base = F("http://apihub.kma.go.kr/api/typ02/openApi/VilageFcstInfoService_2.0/");
    String ncstUrl = base + F("getUltraSrtNcst?pageNo=1&numOfRows=16&dataType=JSON&base_date=") +
                     ncstDate + F("&base_time=") + ncstTime +
                     F("&nx=") + nx + F("&ny=") + ny + F("&authKey=") + g_cfg.kmaKey;

    bool gotT1H = false;
    float curTemp = 0.0f, curWsd = 0.0f;
    int curRh = 50, curPty = 0;
    String err;

    if (!streamKmaItems(ncstUrl, [&](const char* cat, const char*, const char*, const char* val) {
        if (strcmp(cat, "T1H") == 0) { curTemp = atof(val); gotT1H = true; }
        else if (strcmp(cat, "REH") == 0) { curRh = atoi(val); }
        else if (strcmp(cat, "PTY") == 0) { curPty = atoi(val); }
        else if (strcmp(cat, "WSD") == 0) { curWsd = atof(val); }
    }, err)) {
        g_wx.lastError = err;
        s_nextFetchMs = millis() + 60000UL;
        return false;
    }
    if (!gotT1H) {
        g_wx.lastError = "KMA 실황 기온 없음";
        s_nextFetchMs = millis() + 60000UL;
        return false;
    }

    // 2) 단기예보 (getVilageFcst) — latest base_time among 02,05,08,11,14,17,20,23 (ready +15m)
    time_t fcstRef = now - 15 * 60;
    struct tm fcstTm;
    localtime_r(&fcstRef, &fcstTm);
    int bHour = fcstTm.tm_hour;
    int baseH = ((bHour - 2 + 24) / 3) * 3 + 2;
    if (bHour < 2) {
        time_t yest = fcstRef - 86400;
        localtime_r(&yest, &fcstTm);
        baseH = 23;
    } else {
        baseH = ((bHour - 2) / 3) * 3 + 2;
    }
    char vfDate[12], vfTime[8];
    snprintf(vfDate, sizeof(vfDate), "%04d%02d%02d",
             fcstTm.tm_year + 1900, fcstTm.tm_mon + 1, fcstTm.tm_mday);
    snprintf(vfTime, sizeof(vfTime), "%02d00", baseH);

    // Prepare target 4 future hours (now + 1h, +2h, +3h, +4h)
    char targetDates[4][10], targetTimes[4][6];
    int targetHours[4];
    time_t curHourEpoch = now - (nowTm.tm_min * 60 + nowTm.tm_sec);
    for (int i = 0; i < 4; i++) {
        time_t ht = curHourEpoch + (i + 1) * 3600;
        struct tm htm;
        localtime_r(&ht, &htm);
        snprintf(targetDates[i], sizeof(targetDates[i]), "%04d%02d%02d",
                 htm.tm_year + 1900, htm.tm_mon + 1, htm.tm_mday);
        snprintf(targetTimes[i], sizeof(targetTimes[i]), "%02d00", htm.tm_hour);
        targetHours[i] = htm.tm_hour;
    }

    struct SlotAcc {
        bool hasTmp = false;
        float tmp = 0.0f;
        int sky = 1, pty = 0, pop = 0;
    } acc[4];

    int curSky = 1, curPop = 0;
    bool gotCurSky = false;
    float fallbackMin = curTemp, fallbackMax = curTemp;

    String vfUrl = base + F("getVilageFcst?pageNo=1&numOfRows=110&dataType=JSON&base_date=") +
                   vfDate + F("&base_time=") + vfTime +
                   F("&nx=") + nx + F("&ny=") + ny + F("&authKey=") + g_cfg.kmaKey;

    String vfErr;
    streamKmaItems(vfUrl, [&](const char* cat, const char* fDate, const char* fTime, const char* val) {
        if (strcmp(fDate, todayDate) == 0) {
            if (strcmp(cat, "TMN") == 0) { s_kmaDailyMin = atof(val); s_kmaDailyValid = true; }
            else if (strcmp(cat, "TMX") == 0) { s_kmaDailyMax = atof(val); s_kmaDailyValid = true; }
        }
        // Match next 4 hours
        for (int i = 0; i < 4; i++) {
            if (strcmp(fDate, targetDates[i]) == 0 && strcmp(fTime, targetTimes[i]) == 0) {
                if (strcmp(cat, "TMP") == 0) {
                    acc[i].tmp = atof(val); acc[i].hasTmp = true;
                    if (acc[i].tmp < fallbackMin) fallbackMin = acc[i].tmp;
                    if (acc[i].tmp > fallbackMax) fallbackMax = acc[i].tmp;
                } else if (strcmp(cat, "SKY") == 0) {
                    acc[i].sky = atoi(val);
                    if (i == 0 && !gotCurSky) { curSky = acc[i].sky; gotCurSky = true; }
                } else if (strcmp(cat, "PTY") == 0) {
                    acc[i].pty = atoi(val);
                } else if (strcmp(cat, "POP") == 0) {
                    acc[i].pop = atoi(val);
                    if (i == 0) curPop = acc[i].pop;
                }
                break;
            }
        }
    }, vfErr);

    // 3) Daily TMN/TMX from today's 02:00 forecast (cached once per day per grid!)
    if (!s_kmaDailyValid || s_kmaDailyDate != todayDate || s_kmaDailyNx != nx || s_kmaDailyNy != ny) {
        String dDate = todayDate;
        String dTime = "0200";
        if (nowTm.tm_hour < 2 || (nowTm.tm_hour == 2 && nowTm.tm_min < 15)) {
            time_t yest = now - 86400;
            struct tm ytm;
            localtime_r(&yest, &ytm);
            char ybuf[12];
            snprintf(ybuf, sizeof(ybuf), "%04d%02d%02d",
                     ytm.tm_year + 1900, ytm.tm_mon + 1, ytm.tm_mday);
            dDate = ybuf;
            dTime = "2300";
        }
        String dUrl = base + F("getVilageFcst?pageNo=1&numOfRows=220&dataType=JSON&base_date=") +
                      dDate + F("&base_time=") + dTime +
                      F("&nx=") + nx + F("&ny=") + ny + F("&authKey=") + g_cfg.kmaKey;
        bool gotMin = false, gotMax = false;
        float tMin = fallbackMin, tMax = fallbackMax;
        String dErr;
        streamKmaItems(dUrl, [&](const char* cat, const char* fDate, const char*, const char* val) {
            if (strcmp(fDate, todayDate) != 0) return;
            if (strcmp(cat, "TMN") == 0) { tMin = atof(val); gotMin = true; }
            else if (strcmp(cat, "TMX") == 0) { tMax = atof(val); gotMax = true; }
            else if (strcmp(cat, "TMP") == 0) {
                float tv = atof(val);
                if (!gotMin && tv < tMin) tMin = tv;
                if (!gotMax && tv > tMax) tMax = tv;
            }
        }, dErr);
        s_kmaDailyMin = tMin;
        s_kmaDailyMax = tMax;
        s_kmaDailyDate = todayDate;
        s_kmaDailyNx = nx;
        s_kmaDailyNy = ny;
        s_kmaDailyValid = true;
    }

    // Commit live KMA snapshot
    g_wx.temp = curTemp;
    g_wx.humidity = constrain(curRh, 0, 100);
    g_wx.apparent = calcApparentTemp(curTemp, g_wx.humidity, curWsd);
    g_wx.weatherCode = kmaSkyPtyToWmo(curSky, curPty);
    g_wx.isDay = isKoreanDaytime(nowTm.tm_hour);
    g_wx.tempMin = min(s_kmaDailyMin, curTemp);
    g_wx.tempMax = max(s_kmaDailyMax, curTemp);
    g_wx.precipProb = constrain(curPop, 0, 100);

    bool allHours = true;
    for (int i = 0; i < 4; i++) {
        if (!acc[i].hasTmp) { allHours = false; break; }
        g_wx.hourly[i].hour = (uint8_t)targetHours[i];
        g_wx.hourly[i].temp = acc[i].tmp;
        g_wx.hourly[i].precipProb = (uint8_t)constrain(acc[i].pop, 0, 100);
        g_wx.hourly[i].weatherCode = kmaSkyPtyToWmo(acc[i].sky, acc[i].pty);
        g_wx.hourly[i].isDay = isKoreanDaytime(targetHours[i]);
    }
    g_wx.hourlyValid = allHours;
    g_wx.valid = true;
    g_wx.updatedAtMs = millis();
    g_wx.lastError = "";

    uint32_t intervalMs = (uint32_t)g_cfg.wxIntervalMin * 60000UL;
    if (intervalMs < 180000UL) intervalMs = 180000UL;
    s_nextFetchMs = millis() + intervalMs;
    return true;
}

static bool fetchOpenMeteoWeather() {
    String url = F("http://api.open-meteo.com/v1/forecast?latitude=");
    url += g_cfg.wxLat;
    url += F("&longitude=");
    url += g_cfg.wxLon;
    url += F("&current=temperature_2m,relative_humidity_2m,apparent_temperature,weather_code,is_day"
             "&hourly=temperature_2m,precipitation_probability,weather_code,is_day"
             "&daily=temperature_2m_max,temperature_2m_min,precipitation_probability_max"
             "&timezone=Asia%2FSeoul&forecast_days=1&forecast_hours=5");
    if (g_cfg.wxModel.length() > 0 && g_cfg.wxModel != "auto") {
        url += F("&models=");
        url += g_cfg.wxModel;
    }

    WiFiClient client;
    HTTPClient http;
    http.setTimeout(6000);
    if (!http.begin(client, url)) {
        g_wx.lastError = "HTTP begin failed";
        s_nextFetchMs = millis() + 60000UL;
        return false;
    }

    int code = http.GET();
    if (code != HTTP_CODE_OK) {
        g_wx.lastError = String("HTTP ") + code;
        http.end();
        s_nextFetchMs = millis() + 60000UL;
        return false;
    }

    String payload = http.getString();
    http.end();

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, payload);
    if (err) {
        g_wx.lastError = String("JSON: ") + err.c_str();
        s_nextFetchMs = millis() + 60000UL;
        return false;
    }

    JsonObject cur = doc["current"];
    JsonObject day = doc["daily"];
    if (cur.isNull() || day.isNull() || cur["temperature_2m"].isNull()) {
        g_wx.lastError = "Missing fields";
        s_nextFetchMs = millis() + 60000UL;
        return false;
    }

    g_wx.temp = cur["temperature_2m"] | 0.0f;
    g_wx.apparent = cur["apparent_temperature"] | g_wx.temp;
    g_wx.humidity = cur["relative_humidity_2m"] | 0;
    g_wx.weatherCode = cur["weather_code"] | 0;
    g_wx.isDay = (cur["is_day"] | 1) != 0;
    g_wx.tempMax = day["temperature_2m_max"][0] | g_wx.temp;
    g_wx.tempMin = day["temperature_2m_min"][0] | g_wx.temp;
    g_wx.precipProb = day["precipitation_probability_max"][0] | 0;

    JsonObject hr = doc["hourly"];
    g_wx.hourlyValid = false;
    if (!hr.isNull()) {
        JsonArray hTime = hr["time"];
        JsonArray hTemp = hr["temperature_2m"];
        JsonArray hPop  = hr["precipitation_probability"];
        JsonArray hCode = hr["weather_code"];
        JsonArray hDay  = hr["is_day"];
        size_t cnt = hTime.size();
        if (cnt >= 4) {
            size_t base = (cnt >= 5) ? 1 : 0;
            for (int i = 0; i < 4; i++) {
                const char* ts = hTime[base + i] | "";
                int hh = 0;
                const char* tp = strchr(ts, 'T');
                if (tp) hh = atoi(tp + 1);
                g_wx.hourly[i].hour = (uint8_t)constrain(hh, 0, 23);
                g_wx.hourly[i].temp = hTemp[base + i] | g_wx.temp;
                g_wx.hourly[i].precipProb = (uint8_t)constrain((int)(hPop[base + i] | 0), 0, 100);
                g_wx.hourly[i].weatherCode = hCode[base + i] | g_wx.weatherCode;
                g_wx.hourly[i].isDay = (hDay[base + i] | 1) != 0;
            }
            g_wx.hourlyValid = true;
        }
    }

    g_wx.valid = true;
    g_wx.updatedAtMs = millis();
    g_wx.lastError = "";

    uint32_t intervalMs = (uint32_t)g_cfg.wxIntervalMin * 60000UL;
    if (intervalMs < 180000UL) intervalMs = 180000UL;
    s_nextFetchMs = millis() + intervalMs;
    return true;
}

bool weatherFetchNow() {
    if (!g_cfg.wxEnabled || WiFi.status() != WL_CONNECTED) return false;
    bool ok = (g_cfg.wxProvider == "kma") ? fetchKmaWeather() : fetchOpenMeteoWeather();
    if (ok) {
        time_t now = time(nullptr);
        if (now > 1700000000UL) {
            struct tm t;
            localtime_r(&now, &t);
            s_lastFetchedHour = t.tm_hour;
        }
    }
    return ok;
}

void weatherLoop() {
    if (!g_cfg.wxEnabled || WiFi.status() != WL_CONNECTED) return;

    // Trigger immediate rollover refresh right at HH:00:03 so hourly slots shift immediately!
    uint32_t now = millis();
    static uint32_t s_rolloverCooldownMs = 0;
    time_t nowEpoch = time(nullptr);
    if (nowEpoch > 1700000000UL && s_lastFetchedHour >= 0 && (int32_t)(now - s_rolloverCooldownMs) >= 0) {
        struct tm t;
        localtime_r(&nowEpoch, &t);
        if (t.tm_hour != s_lastFetchedHour && t.tm_sec >= 3) {
            s_rolloverCooldownMs = now + 30000UL;
            weatherFetchNow();
            return;
        }
    }

    if (s_nextFetchMs == 0 || (int32_t)(now - s_nextFetchMs) >= 0) {
        weatherFetchNow();
    }
}
