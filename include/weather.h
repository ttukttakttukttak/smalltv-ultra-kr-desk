#pragma once
#include <Arduino.h>

struct HourlySlot {
    uint8_t hour = 0;
    float temp = 0.0f;
    uint8_t precipProb = 0;
    int weatherCode = 0;
    bool isDay = true;
};

struct WeatherData {
    bool valid = false;
    float temp = 0.0f;
    float apparent = 0.0f;
    int humidity = 0;
    int weatherCode = 0;
    bool isDay = true;
    float tempMax = 0.0f;
    float tempMin = 0.0f;
    int precipProb = 0;
    bool hourlyValid = false;
    HourlySlot hourly[4];
    uint32_t updatedAtMs = 0;
    String lastError = "";
};

extern WeatherData g_wx;

void weatherInit();
void weatherLoop();
bool weatherFetchNow();
// Returns 0:맑음 1:구름조금 2:흐림 3:안개 4:비 5:눈 6:뇌우
uint8_t weatherIconKind(int wmoCode);
const char* weatherDescKr(int wmoCode);
