#pragma once
#include <Arduino.h>

void displayInit();
void displayApplySettings();
void displayUpdateBrightness();
void displayInvalidateAll();
void displayLoop();

void displayShowBoot(const String& line1, const String& line2 = "");
void displayShowWifiInfo(const String& ip, const String& host);
void displayShowApSetup(const String& apSsid);
void displayShowOtaProgress(uint8_t percent, const String& label = "업데이트 중");
void displaySetOtaActive(bool active);
void displayForceView(int viewKind); // 0=clock, 1=nas
void displaySetThemeNow(uint8_t themeIdx);

// Validate a LittleFS .vlw file before loading or after upload
bool displayValidateVlw(const String& fsPath, String& errOut);
