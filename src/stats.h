#pragma once
#include <SD.h>
#include <stdint.h>
#include <string.h>

static const int STATS_MAX_TRACKS = 48;
static const int STATS_RECENT_MAX = 8;

struct StatsTrackEntry {
    char     name[48];
    uint16_t plays;
};

struct SonoraStatsData {
    uint32_t        magic;          // 0x534E5331 ("SNS1")
    uint32_t        totalListenSec;
    uint16_t        trackCount;
    StatsTrackEntry tracks[STATS_MAX_TRACKS];
    uint16_t        recentCount;
    char            recent[STATS_RECENT_MAX][48];
    uint32_t        crc;
};

static SonoraStatsData gStats;
static bool statsDirty = false;
static uint32_t statsLastSaveMs = 0;

inline uint32_t statsComputeCrc(const SonoraStatsData& d) {
    const uint8_t* p = (const uint8_t*)&d;
    size_t len = sizeof(SonoraStatsData) - sizeof(uint32_t);
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < len; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

inline void statsResetData() {
    memset(&gStats, 0, sizeof(gStats));
    gStats.magic = 0x534E5331u;
    statsDirty = false;
}

inline bool statsLoadFile(const char* path) {
    File f = SD.open(path, FILE_READ);
    if (!f) return false;
    SonoraStatsData tmp;
    size_t r = f.read((uint8_t*)&tmp, sizeof(tmp));
    f.close();
    if (r != sizeof(tmp) || tmp.magic != 0x534E5331u) return false;
    if (tmp.trackCount > STATS_MAX_TRACKS || tmp.recentCount > STATS_RECENT_MAX) return false;
    if (statsComputeCrc(tmp) != tmp.crc) return false;
    gStats = tmp;
    return true;
}

inline void statsLoad() {
    statsResetData();
    if (!statsLoadFile("/.sonora/stats.dat") && !statsLoadFile("/.sonora/stats.bak")) {
        if (!statsLoadFile("/stats.dat")) {
            statsLoadFile("/stats.bak");
        }
    }
}

inline void statsSaveAtomic() {
    if (!statsDirty) return;
    if (!SD.exists("/.sonora")) SD.mkdir("/.sonora");
    gStats.magic = 0x534E5331u;
    gStats.crc = statsComputeCrc(gStats);

    File f = SD.open("/.sonora/stats.tmp", FILE_WRITE);
    if (!f) return;
    size_t w = f.write((const uint8_t*)&gStats, sizeof(gStats));
    f.flush();
    f.close();
    if (w != sizeof(gStats)) {
        SD.remove("/.sonora/stats.tmp");
        return;
    }
    SD.remove("/.sonora/stats.bak");
    if (SD.exists("/.sonora/stats.dat")) SD.rename("/.sonora/stats.dat", "/.sonora/stats.bak");
    SD.rename("/.sonora/stats.tmp", "/.sonora/stats.dat");
    statsDirty = false;
}

inline void statsRecordPlay(const char* trackName) {
    if (!trackName || !trackName[0]) return;
    char shortName[48];
    strncpy(shortName, trackName, sizeof(shortName) - 1);
    shortName[sizeof(shortName) - 1] = '\0';

    // Update most played
    int idx = -1;
    for (int i = 0; i < (int)gStats.trackCount; i++) {
        if (strcmp(gStats.tracks[i].name, shortName) == 0) { idx = i; break; }
    }
    if (idx >= 0) {
        if (gStats.tracks[idx].plays < 65535) gStats.tracks[idx].plays++;
    } else if (gStats.trackCount < STATS_MAX_TRACKS) {
        idx = gStats.trackCount++;
        strncpy(gStats.tracks[idx].name, shortName, 47);
        gStats.tracks[idx].name[47] = '\0';
        gStats.tracks[idx].plays = 1;
    } else {
        // Replace lowest play count if full
        int minIdx = 0;
        for (int i = 1; i < STATS_MAX_TRACKS; i++) {
            if (gStats.tracks[i].plays < gStats.tracks[minIdx].plays) minIdx = i;
        }
        strncpy(gStats.tracks[minIdx].name, shortName, 47);
        gStats.tracks[minIdx].name[47] = '\0';
        gStats.tracks[minIdx].plays = 1;
        idx = minIdx;
    }
    // Keep tracks sorted descending by play count
    while (idx > 0 && gStats.tracks[idx].plays > gStats.tracks[idx - 1].plays) {
        StatsTrackEntry tmp = gStats.tracks[idx];
        gStats.tracks[idx] = gStats.tracks[idx - 1];
        gStats.tracks[idx - 1] = tmp;
        idx--;
    }

    // Update recently played (most recent at index 0)
    int recIdx = -1;
    for (int i = 0; i < (int)gStats.recentCount; i++) {
        if (strcmp(gStats.recent[i], shortName) == 0) { recIdx = i; break; }
    }
    if (recIdx < 0) {
        int lim = (gStats.recentCount < STATS_RECENT_MAX) ? gStats.recentCount : (STATS_RECENT_MAX - 1);
        for (int i = lim; i > 0; i--) memcpy(gStats.recent[i], gStats.recent[i - 1], 48);
        if (gStats.recentCount < STATS_RECENT_MAX) gStats.recentCount++;
    } else {
        for (int i = recIdx; i > 0; i--) memcpy(gStats.recent[i], gStats.recent[i - 1], 48);
    }
    memcpy(gStats.recent[0], shortName, 48);
    statsDirty = true;
}
