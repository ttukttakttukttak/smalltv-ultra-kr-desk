#pragma once
#include <Arduino.h>

static constexpr int NAS_MAX_HOSTS = 6;
static constexpr int NAS_MAX_PAGES = 4;
static constexpr uint32_t NAS_STALE_MS = 25000;
static constexpr uint32_t NAS_LIST_TTL_MS = 60000;

struct NasHost {
    String name;
    String rawLine;
    String listPages[NAS_MAX_PAGES];
    uint8_t pageCount = 0;
    uint32_t updatedAtMs = 0;
    uint32_t listAtMs = 0;
    uint32_t seq = 0;
};

extern NasHost g_nasHosts[NAS_MAX_HOSTS];

void nasInit();
void nasLoop();
bool nasHostActive(int idx);
int nasActiveCount();
uint8_t nasActiveListPages(int idx);
String nasSummaryJson();
