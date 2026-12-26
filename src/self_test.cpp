#include "self_test.h"
#if SONORA_ENABLE_SELFTEST
#include "skins.h"
#include <SD.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <string.h>
#include <stdio.h>

namespace {

enum StStatus : uint8_t { ST_SKIP = 0, ST_PASS = 1, ST_FAIL = 2 };

struct StItem {
    const char* name;
    StStatus    status;
    char        reason[36];
    const char* tip;
};

static bool stLoaded = false;
static bool stDone = false;
static bool stFailWarn = false;

static const char* statusStr(StStatus s) {
    return (s == ST_PASS) ? "PASS" : (s == ST_FAIL ? "FAIL" : "SKIP");
}

static uint16_t statusCol(StStatus s) {
    return (s == ST_PASS) ? skinRgb(60, 235, 130)
         : (s == ST_FAIL) ? skinRgb(255, 70, 85)
                          : skinRgb(245, 200, 70);
}

static bool hasExtCI(const char* name, const char* ext) {
    size_t nl = strlen(name), el = strlen(ext);
    return nl >= el && strcasecmp(name + nl - el, ext) == 0;
}

static int fmtIdx(const char* name) {
    if (hasExtCI(name, ".mp3"))  return 0;
    if (hasExtCI(name, ".flac")) return 1;
    if (hasExtCI(name, ".wav") || hasExtCI(name, ".wave")) return 2;
    if (hasExtCI(name, ".aac"))  return 3;
    if (hasExtCI(name, ".opus")) return 4;
    return -1;
}

static bool checkSkipPressed(bool& skipAll) {
    M5Cardputer.update();
    if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
        auto ks = M5Cardputer.Keyboard.keysState();
        for (char c : ks.word) {
            if (c == '`') { skipAll = true; return true; }
        }
        return true;
    }
    return false;
}

static void drawStepBanner(M5Canvas* c, int step, const char* title, const char* sub) {
    c->fillScreen(skinRgb(10, 8, 22));
    c->fillRect(0, 0, 240, 16, skinRgb(24, 14, 48));
    c->drawFastHLine(0, 16, 240, skinRgb(0, 229, 255));
    c->setFont(&fonts::Font0);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(255, 43, 214));
    char hdr[36];
    snprintf(hdr, sizeof hdr, "SELF-TEST %d/8: %s", step, title);
    c->drawString(hdr, 4, 4);
    c->setTextDatum(top_right);
    c->setTextColor(skinRgb(0, 229, 255));
    c->drawString("` skip", 236, 4);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(220, 225, 255));
    c->drawString(sub, 6, 26);
}

static void scanMusicSamples(const char* dirPath, int depth, int& totalSongs,
                             char firstPaths[5][128], bool found[5]) {
    if (depth > 3 || totalSongs >= 500) return;
    File dir = SD.open(dirPath && dirPath[0] ? dirPath : "/");
    if (!dir || !dir.isDirectory()) { if (dir) dir.close(); return; }
    File e = dir.openNextFile();
    while (e) {
        const char* nm = e.name();
        const char* bn = strrchr(nm, '/');
        bn = bn ? (bn + 1) : nm;
        if (bn[0] != '.') {
            if (e.isDirectory()) {
                char sub[128];
                if (strcmp(dirPath, "/") == 0) snprintf(sub, sizeof sub, "/%s", bn);
                else snprintf(sub, sizeof sub, "%s/%s", dirPath, bn);
                scanMusicSamples(sub, depth + 1, totalSongs, firstPaths, found);
            } else {
                int fi = fmtIdx(bn);
                if (fi >= 0) {
                    totalSongs++;
                    if (!found[fi]) {
                        found[fi] = true;
                        if (strcmp(dirPath, "/") == 0) snprintf(firstPaths[fi], 128, "/%s", bn);
                        else snprintf(firstPaths[fi], 128, "%s/%s", dirPath, bn);
                    }
                }
            }
        }
        e.close();
        e = dir.openNextFile();
    }
    dir.close();
}

}  // namespace

void selfTestLoadState() {
    if (stLoaded) return;
    stLoaded = true;
    Preferences p;
    p.begin("sonora_st", true);
    stDone = p.getBool("done", false);
    stFailWarn = p.getBool("failWarn", false);
    p.end();
}

bool selfTestIsDone() {
    selfTestLoadState();
    return stDone;
}

bool selfTestHasFailWarning() {
    selfTestLoadState();
    return stFailWarn;
}

void selfTestDismissFailWarning() {
    stFailWarn = false;
    Preferences p;
    p.begin("sonora_st", false);
    p.putBool("failWarn", false);
    p.end();
}

void selfTestRun(const SelfTestContext& ctx, bool forceFromSettings) {
    (void)forceFromSettings;
    selfTestLoadState();
    if (ctx.stopPlaybackFn) ctx.stopPlaybackFn();

    M5Canvas* c = skinCanvas(&M5Cardputer.Display);
    if (!c) return;

    const uint32_t startMs = millis();
    const uint32_t HARD_LIMIT_MS = 20000;
    auto timeLeft = [&]() -> int32_t {
        return (int32_t)HARD_LIMIT_MS - (int32_t)(millis() - startMs);
    };

    StItem items[8] = {
        { "Display",  ST_SKIP, "skipped", "" },
        { "Keyboard", ST_SKIP, "skipped", "Check keyboard ribbon" },
        { "SD card",  ST_SKIP, "skipped", "Check FAT32 microSD card" },
        { "Music",    ST_SKIP, "skipped", "Add MP3/FLAC/WAV/AAC/Opus" },
        { "Audio",    ST_SKIP, "skipped", "Check volume & 3.5mm jack" },
        { "Motion",   ST_SKIP, "skipped", "BMI270 IMU not responding" },
        { "Battery",  ST_SKIP, "skipped", "Check battery / USB power" },
        { "Memory",   ST_SKIP, "skipped", "Reboot if heap is low" }
    };
    bool skipAll = false;

    // 1. Display: colour bars
    {
        drawStepBanner(c, 1, "Display", "Colour bars check...");
        const uint16_t bars[8] = {
            TFT_WHITE, TFT_YELLOW, TFT_CYAN, TFT_GREEN,
            TFT_MAGENTA, TFT_RED, TFT_BLUE, skinRgb(30, 30, 30)
        };
        for (int i = 0; i < 8; i++) c->fillRect(8 + i * 28, 42, 26, 62, bars[i]);
        c->pushSprite(0, 0);
        items[0].status = ST_PASS;
        snprintf(items[0].reason, sizeof(items[0].reason), "240x135 RGB bars OK");
        uint32_t w0 = millis();
        while (millis() - w0 < 450 && timeLeft() > 0) {
            if (checkSkipPressed(skipAll) && skipAll) break;
            delay(20);
        }
    }

    // 2. Keyboard: ask for 3 key presses
    if (!skipAll && timeLeft() > 1500) {
        int pressed = 0;
        uint32_t k0 = millis();
        while (pressed < 3 && (millis() - k0 < 4500) && timeLeft() > 1000) {
            char sub[40];
            snprintf(sub, sizeof sub, "Press any 3 keys: %d/3", pressed);
            drawStepBanner(c, 2, "Keyboard", sub);
            c->pushSprite(0, 0);
            M5Cardputer.update();
            if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
                auto ks = M5Cardputer.Keyboard.keysState();
                bool esc = false;
                for (char ch : ks.word) if (ch == '`') esc = true;
                if (esc) { skipAll = true; break; }
                pressed++;
            }
            delay(20);
        }
        if (pressed >= 3) {
            items[1].status = ST_PASS;
            snprintf(items[1].reason, sizeof(items[1].reason), "3/3 keys OK");
        } else if (skipAll) {
            items[1].status = ST_SKIP;
            snprintf(items[1].reason, sizeof(items[1].reason), "skipped by user");
        } else {
            items[1].status = ST_FAIL;
            snprintf(items[1].reason, sizeof(items[1].reason), "%d/3 keys (timeout)", pressed);
        }
    }

    // 3. SD card: mount, read, free space, safe write+delete
    if (!skipAll && timeLeft() > 500) {
        drawStepBanner(c, 3, "SD card", "Checking mount, read & write...");
        c->pushSprite(0, 0);
        ctx.sdLock();
        bool ok = (!ctx.sdMissing && SD.cardType() != CARD_NONE);
        if (ok) {
            uint64_t totMB = SD.totalBytes() / (1024ULL * 1024ULL);
            uint64_t freeMB = (SD.totalBytes() > SD.usedBytes())
                            ? ((SD.totalBytes() - SD.usedBytes()) / (1024ULL * 1024ULL)) : 0;
            File f = SD.open("/selftest.tmp", FILE_WRITE);
            bool wrOk = false;
            if (f) {
                const char* sig = "SONORA_ST_OK";
                size_t wn = f.write((const uint8_t*)sig, 12);
                f.flush();
                f.close();
                File r = SD.open("/selftest.tmp", FILE_READ);
                char rb[16] = {};
                if (r) { r.read((uint8_t*)rb, 12); r.close(); }
                wrOk = (wn == 12 && memcmp(rb, sig, 12) == 0);
                SD.remove("/selftest.tmp");
            }
            if (wrOk && freeMB > 0) {
                items[2].status = ST_PASS;
                snprintf(items[2].reason, sizeof(items[2].reason), "%lluMB free, RW OK", (unsigned long long)freeMB);
            } else if (wrOk) {
                items[2].status = ST_FAIL;
                snprintf(items[2].reason, sizeof(items[2].reason), "0MB free (%lluMB tot)", (unsigned long long)totMB);
            } else {
                items[2].status = ST_FAIL;
                snprintf(items[2].reason, sizeof(items[2].reason), "SD write test failed");
            }
        } else {
            items[2].status = ST_FAIL;
            snprintf(items[2].reason, sizeof(items[2].reason), "SD not mounted");
        }
        ctx.sdUnlock();
        checkSkipPressed(skipAll);
    }

    // 4. Music: count songs & probe decode 1 file per format
    if (!skipAll && items[2].status == ST_PASS && timeLeft() > 800) {
        drawStepBanner(c, 4, "Music", "Scanning & probing codecs...");
        c->pushSprite(0, 0);
        int totalSongs = 0;
        char firstPaths[5][128] = {};
        bool found[5] = {};
        ctx.sdLock();
        scanMusicSamples((ctx.musicDir && ctx.musicDir[0]) ? ctx.musicDir : "/", 0, totalSongs, firstPaths, found);
        ctx.sdUnlock();

        const char* fnames[5] = { "MP3", "FLAC", "WAV", "AAC", "Opus" };
        int tested = 0, passed = 0;
        char failedFmts[24] = "";
        for (int i = 0; i < 5 && !skipAll && timeLeft() > 400; i++) {
            if (!found[i]) continue;
            tested++;
            if (ctx.probeDecodeFn && ctx.probeDecodeFn(firstPaths[i])) {
                passed++;
            } else {
                if (failedFmts[0]) strncat(failedFmts, ",", sizeof(failedFmts) - strlen(failedFmts) - 1);
                strncat(failedFmts, fnames[i], sizeof(failedFmts) - strlen(failedFmts) - 1);
            }
            checkSkipPressed(skipAll);
        }
        if (totalSongs == 0) {
            items[3].status = ST_SKIP;
            snprintf(items[3].reason, sizeof(items[3].reason), "0 songs on SD");
        } else if (passed == tested) {
            items[3].status = ST_PASS;
            snprintf(items[3].reason, sizeof(items[3].reason), "%d songs, %d/%d fmts OK", totalSongs, passed, tested);
        } else {
            items[3].status = ST_FAIL;
            snprintf(items[3].reason, sizeof(items[3].reason), "%d/%d OK (fail:%s)", passed, tested, failedFmts);
        }
    }

    // 5. Audio output: short quiet tone + ask user
    if (!skipAll && timeLeft() > 1200) {
        char sub[44];
        snprintf(sub, sizeof sub, "Tone on %s. Heard? (Y/N)", ctx.audioOutLabel ? ctx.audioOutLabel : "Audio");
        drawStepBanner(c, 5, "Audio", sub);
        c->pushSprite(0, 0);
        if (ctx.playQuietToneFn) ctx.playQuietToneFn();

        uint32_t a0 = millis();
        int ans = -1; // 1=yes, 0=no
        while (millis() - a0 < 3000 && timeLeft() > 500) {
            M5Cardputer.update();
            if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
                auto ks = M5Cardputer.Keyboard.keysState();
                for (char ch : ks.word) {
                    if (ch == 'y' || ch == 'Y') ans = 1;
                    else if (ch == 'n' || ch == 'N') ans = 0;
                    else if (ch == '`') { skipAll = true; break; }
                }
                if (ans >= 0 || skipAll) break;
            }
            delay(20);
        }
        if (ans == 1) {
            items[4].status = ST_PASS;
            snprintf(items[4].reason, sizeof(items[4].reason), "%s confirmed", ctx.audioOutLabel);
        } else if (ans == 0) {
            items[4].status = ST_FAIL;
            snprintf(items[4].reason, sizeof(items[4].reason), "%s not heard", ctx.audioOutLabel);
        } else {
            items[4].status = ST_SKIP;
            snprintf(items[4].reason, sizeof(items[4].reason), "%s (no reply)", ctx.audioOutLabel);
        }
    }

    // 6. Motion sensor
    if (!skipAll && timeLeft() > 200) {
        ctx.i2cLock();
        bool imuOk = M5.Imu.isEnabled();
        float gx = 0, gy = 0, gz = 0;
        if (imuOk) {
            M5.Imu.update();
            M5.Imu.getGyro(&gx, &gy, &gz);
        }
        ctx.i2cUnlock();
        if (!imuOk) {
            items[5].status = ST_SKIP;
            snprintf(items[5].reason, sizeof(items[5].reason), "sensor not found");
        } else {
            items[5].status = ST_PASS;
            snprintf(items[5].reason, sizeof(items[5].reason), "IMU OK (z=%.1f)", gz);
        }
    }

    // 7. Battery
    if (!skipAll && timeLeft() > 150) {
        ctx.i2cLock();
        int lvl = M5Cardputer.Power.getBatteryLevel();
        bool usb = M5Cardputer.Power.getVBUSVoltage() > 1000;
        ctx.i2cUnlock();
        if (lvl < 0) {
            items[6].status = ST_SKIP;
            snprintf(items[6].reason, sizeof(items[6].reason), "reading unavailable");
        } else if (lvl <= 100) {
            items[6].status = ST_PASS;
            snprintf(items[6].reason, sizeof(items[6].reason), "%d%%%s", lvl, usb ? " (USB)" : "");
        } else {
            items[6].status = ST_FAIL;
            snprintf(items[6].reason, sizeof(items[6].reason), "out of range (%d%%)", lvl);
        }
    }

    // 8. Memory
    {
        uint32_t fh = ESP.getFreeHeap();
        uint32_t mb = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        bool memOk = (fh >= 30720 && mb >= 16384);
        items[7].status = memOk ? ST_PASS : ST_FAIL;
        snprintf(items[7].reason, sizeof(items[7].reason), "%uKB free / %uKB blk", (unsigned)(fh / 1024), (unsigned)(mb / 1024));
    }

    // Tally & save flags (never reset on settings reset)
    bool anyFailed = false;
    for (int i = 0; i < 8; i++) if (items[i].status == ST_FAIL) anyFailed = true;

    stDone = true;
    stFailWarn = anyFailed;
    Preferences p;
    p.begin("sonora_st", false);
    p.putBool("done", true);
    p.putBool("failWarn", anyFailed);
    p.end();

    // Print report to Serial & save atomically to SD (/selftest.txt)
    Serial.printf("\n=== SONORA SELF-TEST (%s) ===\n", SONORA_VERSION);
    for (int i = 0; i < 8; i++) {
        Serial.printf("[%s] %-8s : %s\n", statusStr(items[i].status), items[i].name, items[i].reason);
        if (items[i].status == ST_FAIL && items[i].tip[0]) {
            Serial.printf("       Tip: %s\n", items[i].tip);
        }
    }
    if (!ctx.sdMissing && SD.cardType() != CARD_NONE) {
        ctx.sdLock();
        if (!SD.exists("/.sonora")) SD.mkdir("/.sonora");
        File tf = SD.open("/.sonora/selftest_rep.tmp", FILE_WRITE);
        if (tf) {
            tf.printf("SONORA Self-Test Report (%s)\n", SONORA_VERSION);
            for (int i = 0; i < 8; i++) {
                tf.printf("[%s] %-8s : %s\n", statusStr(items[i].status), items[i].name, items[i].reason);
                if (items[i].status == ST_FAIL && items[i].tip[0]) {
                    tf.printf("  Tip: %s\n", items[i].tip);
                }
            }
            tf.flush();
            tf.close();
            SD.remove("/.sonora/selftest.txt");
            SD.rename("/.sonora/selftest_rep.tmp", "/.sonora/selftest.txt");
        }
        ctx.sdUnlock();
    }

    // Draw Result Screen
    c->fillScreen(skinRgb(10, 8, 22));
    c->fillRect(0, 0, 240, 15, skinRgb(24, 14, 48));
    c->drawFastHLine(0, 15, 240, skinRgb(0, 229, 255));
    c->setFont(&fonts::Font0);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(255, 43, 214));
    c->drawString("SELF-TEST RESULTS", 4, 4);
    c->setTextDatum(top_right);
    c->setTextColor(skinRgb(160, 175, 210));
    c->drawString(SONORA_VERSION, 236, 4);

    c->setTextDatum(top_left);
    const char* firstTip = nullptr;
    for (int i = 0; i < 8; i++) {
        int y = 18 + i * 12;
        c->setTextColor(statusCol(items[i].status));
        c->drawString(statusStr(items[i].status), 4, y);
        c->setTextColor(skinRgb(220, 225, 255));
        c->drawString(items[i].name, 34, y);
        c->setTextColor(skinRgb(155, 165, 195));
        c->drawString(items[i].reason, 86, y);
        if (items[i].status == ST_FAIL && !firstTip && items[i].tip[0]) firstTip = items[i].tip;
    }
    if (firstTip) {
        c->setTextColor(skinRgb(255, 170, 80));
        c->drawString(firstTip, 4, 115);
    }
    c->setTextColor(skinRgb(0, 229, 255));
    c->drawString("Saved /.sonora/selftest.txt | Enter/`", 4, 125);
    c->pushSprite(0, 0);

    uint32_t r0 = millis();
    while (millis() - r0 < 5000) {
        M5Cardputer.update();
        if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) break;
        delay(25);
    }
}
#else
void selfTestLoadState() {}
bool selfTestIsDone() { return true; }
bool selfTestHasFailWarning() { return false; }
void selfTestDismissFailWarning() {}
void selfTestRun(const SelfTestContext&, bool) {}
#endif
