#pragma once
// Automated serial test harness compiled ONLY in [env:sonora-test] (-DSONORA_TEST=1).
// Never included in release [env:sonora].

#include <Arduino.h>
#include <esp_system.h>
#include <esp_heap_caps.h>
#include <string.h>
#include <stdlib.h>

static char testLastError[96] = "none";
static bool testHasKey = false;
static Keyboard_Class::KeysState testKs = {};
static char testHeldChar = 0;
static uint32_t testHoldUntilMs = 0;

// Synthetic gyro injection state for shake-skip testing
struct TestGyroSample {
    float ax, ay, az;
    float gx, gy, gz;
};
static const int TEST_GYRO_MAX = 320;
static TestGyroSample testGyroBuf[TEST_GYRO_MAX];
static volatile int  testGyroCount = 0;
static volatile int  testGyroIdx = 0;
static volatile bool testGyroInjectActive = false;
static char testCmdBuf[192];
static int  testCmdLen = 0;
static volatile bool testCmdPending = false;
static char testCmdName[32] = "";
static uint32_t testCmdStartMs = 0;
static TaskHandle_t testHbHandle = nullptr;

static void testBeginCmd(const char* name) {
    testCmdPending = true;
    testCmdStartMs = millis();
    strncpy(testCmdName, name ? name : "cmd", sizeof(testCmdName) - 1);
    testCmdName[sizeof(testCmdName) - 1] = '\0';
}

static void testHbTaskFn(void* arg) {
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        uint32_t fh  = ESP.getFreeHeap();
        uint32_t mb  = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        uint32_t astk = audioTaskHandle ? (uint32_t)(uxTaskGetStackHighWaterMark(audioTaskHandle) * sizeof(StackType_t)) : 0;
        uint32_t istk = imuTaskHandle   ? (uint32_t)(uxTaskGetStackHighWaterMark(imuTaskHandle)   * sizeof(StackType_t)) : 0;
        Serial.printf("[HB] t=%lu step=%s scr=%s key=%s heap=%u maxblk=%u astk=%u istk=%u underrun=%u sdMax=%luus\n",
                      (unsigned long)millis(), testLastStep ? testLastStep : "?",
                      lastScreenTag, lastKeyTag, (unsigned)fh, (unsigned)mb,
                      (unsigned)astk, (unsigned)istk, (unsigned)underrunCount, (unsigned long)maxSdReadUs);
    }
}

static void testStartHeartbeat() {
    if (!testHbHandle) {
        xTaskCreatePinnedToCore(testHbTaskFn, "sonora_hb", 2560, nullptr, 4, &testHbHandle, APP_CPU_NUM);
    }
}

static char testResolveKeyChar(const char* name) {
    if (!name || !name[0]) return 0;
    if (strcasecmp(name, "up") == 0)       return KEY_UP;
    if (strcasecmp(name, "down") == 0)     return KEY_DOWN;
    if (strcasecmp(name, "left") == 0)     return KEY_BACK;
    if (strcasecmp(name, "right") == 0)    return KEY_OPEN;
    if (strcasecmp(name, "esc") == 0)      return '`';
    if (strcasecmp(name, "backtick") == 0) return '`';
    if (strcasecmp(name, "space") == 0)    return ' ';
    if (name[1] == '\0')                   return name[0];
    return 0;
}

static void testQueueKey(const char* name) {
    memset(&testKs, 0, sizeof(testKs));
    if (strcasecmp(name, "enter") == 0)      { testKs.enter = true; }
    else if (strcasecmp(name, "del") == 0)   { testKs.del = true; }
    else if (strcasecmp(name, "tab") == 0)   { testKs.tab = true; }
    else if (strcasecmp(name, "space") == 0) { testKs.space = true; testKs.word.push_back(' '); }
    else {
        char ch = testResolveKeyChar(name);
        if (!ch) {
            snprintf(testLastError, sizeof(testLastError), "unknown key: %s", name);
            Serial.printf("ERR unknown key %s\n", name);
            return;
        }
        testKs.word.push_back(ch);
    }
    testHasKey = true;
}

static void testStartGyroPattern(const char* pat) {
    testGyroInjectActive = false;
    testGyroCount = 0;
    testGyroIdx = 0;
    if (strcasecmp(pat, "off") == 0) {
        Serial.println("OK inject_gyro off");
        return;
    }
    if (strcasecmp(pat, "twist_next") == 0 || strcasecmp(pat, "twist_prev") == 0) {
        float dir = (strcasecmp(pat, "twist_next") == 0) ? 1.0f : -1.0f;
        // 1.1s steady hold -> 200ms twist one way -> 200ms twist back -> 100ms settle (at 125 Hz = 8ms/sample)
        int nSteady = 140;
        for (int i = 0; i < nSteady && testGyroCount < TEST_GYRO_MAX; i++) {
            testGyroBuf[testGyroCount++] = { 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f };
        }
        for (int i = 0; i < 24 && testGyroCount < TEST_GYRO_MAX; i++) {
            float g = dir * 280.0f * sinf((float)M_PI * (float)i / 23.0f);
            testGyroBuf[testGyroCount++] = { 0.0f, 0.0f, 1.0f, 0.0f, g, 0.0f };
        }
        for (int i = 0; i < 24 && testGyroCount < TEST_GYRO_MAX; i++) {
            float g = -dir * 280.0f * sinf((float)M_PI * (float)i / 23.0f);
            testGyroBuf[testGyroCount++] = { 0.0f, 0.0f, 1.0f, 0.0f, g, 0.0f };
        }
        for (int i = 0; i < 16 && testGyroCount < TEST_GYRO_MAX; i++) {
            testGyroBuf[testGyroCount++] = { 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f };
        }
        testGyroInjectActive = true;
        Serial.printf("OK inject_gyro %s (%d samples)\n", pat, testGyroCount);
        return;
    }
    if (strcasecmp(pat, "walk") == 0) {
        // 2.4s periodic walking motion (2 Hz steps, multi-axis)
        for (int i = 0; i < 300 && testGyroCount < TEST_GYRO_MAX; i++) {
            float t = i * 0.008f;
            float a = 1.0f + 0.45f * sinf(2.0f * (float)M_PI * 2.0f * t);
            float gx = 75.0f * sinf(2.0f * (float)M_PI * 2.0f * t);
            float gy = 65.0f * cosf(2.0f * (float)M_PI * 2.0f * t);
            testGyroBuf[testGyroCount++] = { 0.0f, 0.0f, a, gx, gy, 40.0f };
        }
        testGyroInjectActive = true;
        Serial.printf("OK inject_gyro walk (%d samples)\n", testGyroCount);
        return;
    }
    if (strcasecmp(pat, "bump") == 0) {
        for (int i = 0; i < 140 && testGyroCount < TEST_GYRO_MAX; i++) {
            testGyroBuf[testGyroCount++] = { 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f };
        }
        for (int i = 0; i < 8 && testGyroCount < TEST_GYRO_MAX; i++) {
            testGyroBuf[testGyroCount++] = { 0.6f, 0.5f, 1.8f, 190.0f, 160.0f, 150.0f };
        }
        for (int i = 0; i < 20 && testGyroCount < TEST_GYRO_MAX; i++) {
            testGyroBuf[testGyroCount++] = { 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f };
        }
        testGyroInjectActive = true;
        Serial.printf("OK inject_gyro bump (%d samples)\n", testGyroCount);
        return;
    }
    if (strcasecmp(pat, "pickup") == 0) {
        for (int i = 0; i < 180 && testGyroCount < TEST_GYRO_MAX; i++) {
            float gy = (i >= 100 && i < 160) ? 75.0f : 0.0f;
            testGyroBuf[testGyroCount++] = { 0.1f, 0.1f, 1.05f, 20.0f, gy, 15.0f };
        }
        testGyroInjectActive = true;
        Serial.printf("OK inject_gyro pickup (%d samples)\n", testGyroCount);
        return;
    }
    // Try CSV: gx,gy,gz[,ax,ay,az]
    float gx = 0, gy = 0, gz = 0, ax = 0, ay = 0, az = 1.0f;
    int parsed = sscanf(pat, "%f,%f,%f,%f,%f,%f", &gx, &gy, &gz, &ax, &ay, &az);
    if (parsed >= 3) {
        testGyroBuf[0] = { ax, ay, az, gx, gy, gz };
        testGyroCount = 1;
        testGyroInjectActive = true;
        Serial.println("OK inject_gyro csv");
        return;
    }
    snprintf(testLastError, sizeof(testLastError), "bad gyro pattern: %s", pat);
    Serial.printf("ERR bad gyro pattern: %s\n", pat);
}

static void testPrintStatusJson() {
    uint32_t fh  = ESP.getFreeHeap();
    uint32_t mfh = ESP.getMinFreeHeap();
    uint32_t mb  = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t astk = audioTaskHandle ? (uint32_t)(uxTaskGetStackHighWaterMark(audioTaskHandle) * sizeof(StackType_t)) : 0;
    uint32_t istk = imuTaskHandle   ? (uint32_t)(uxTaskGetStackHighWaterMark(imuTaskHandle)   * sizeof(StackType_t)) : 0;
    uint32_t mstk = (uint32_t)(uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t));
    const char* scr = (uiMode == MODE_SKIN && activeSkin >= 0 && activeSkin < SKIN_COUNT)
                    ? SKINS[activeSkin]->name
                    : lastScreenTag;
    Serial.printf(
        "{\"screen\":\"%s\",\"skin\":%d,\"playing\":%s,\"heap\":%u,\"min_heap\":%u,\"max_block\":%u,"
        "\"stack\":{\"audio\":%u,\"imu\":%u,\"main\":%u},\"underruns\":%u,\"clipped\":%lu,"
        "\"frame_ms\":%lu,\"loop_us\":%lu,\"uptime_ms\":%lu,\"reset_reason\":\"%s\",\"last_error\":\"%s\"}\n",
        scr, activeSkin, (playState == PLAYING ? "true" : "false"),
        (unsigned)fh, (unsigned)mfh, (unsigned)mb,
        (unsigned)astk, (unsigned)istk, (unsigned)mstk,
        (unsigned)underrunCount, (unsigned long)dspClipCount(),
        (unsigned long)lastFrameRenderMs, (unsigned long)loopMaxUs,
        (unsigned long)millis(), resetReasonName(esp_reset_reason()), testLastError);
}

static void testProcessLine(char* line) {
    while (*line == ' ' || *line == '\t') line++;
    if (!*line) return;
    char* sp = strchr(line, ' ');
    const char* arg = "";
    if (sp) {
        *sp = '\0';
        arg = sp + 1;
        while (*arg == ' ' || *arg == '\t') arg++;
    }

    if (strcasecmp(line, "status") == 0) {
        testPrintStatusJson();
    } else if (strcasecmp(line, "reset") == 0) {
        Serial.println("OK reset");
        Serial.flush();
        ESP.restart();
    } else if (strcasecmp(line, "next") == 0) {
        testBeginCmd("next");
        testQueueKey("0");
    } else if (strcasecmp(line, "prev") == 0 || strcasecmp(line, "previous") == 0) {
        testBeginCmd("prev");
        testQueueKey("1");
    } else if (strcasecmp(line, "playpause") == 0 || strcasecmp(line, "pause") == 0 || (strcasecmp(line, "play") == 0 && !arg[0])) {
        testBeginCmd("playpause");
        testQueueKey("enter");
    } else if (strcasecmp(line, "back") == 0) {
        testBeginCmd("back");
        testQueueKey("`");
    } else if (strcasecmp(line, "scroll") == 0) {
        testBeginCmd(arg[0] ? arg : "scroll");
        if (strcasecmp(arg, "up") == 0) testQueueKey("up");
        else testQueueKey("down");
    } else if (strcasecmp(line, "open") == 0) {
        char nm[32];
        snprintf(nm, sizeof(nm), "open_%s", arg[0] ? arg : "?");
        testBeginCmd(nm);
        if      (strcasecmp(arg, "browser") == 0 || strcasecmp(arg, "files") == 0) testQueueKey("6");
        else if (strcasecmp(arg, "eq") == 0)       testQueueKey("2");
        else if (strcasecmp(arg, "lyrics") == 0)   testQueueKey("4");
        else if (strcasecmp(arg, "queue") == 0)    testQueueKey("5");
        else if (strcasecmp(arg, "favs") == 0)     testQueueKey("7");
        else if (strcasecmp(arg, "settings") == 0) testQueueKey("9");
        else if (strcasecmp(arg, "search") == 0)   testQueueKey("y");
        else if (strcasecmp(arg, "skin") == 0 || strcasecmp(arg, "theme") == 0) testQueueKey("a");
        else testQueueKey(arg);
    } else if (strcasecmp(line, "key") == 0) {
        char nm[32];
        snprintf(nm, sizeof(nm), "key_%s", arg[0] ? arg : "?");
        testBeginCmd(nm);
        testQueueKey(arg);
        Serial.printf("OK key %s\n", arg);
    } else if (strcasecmp(line, "hold") == 0) {
        char kname[24] = "";
        uint32_t ms = 500;
        if (sscanf(arg, "%23s %lu", kname, (unsigned long*)&ms) >= 1) {
            if (ms > 10000) ms = 10000;
            char ch = testResolveKeyChar(kname);
            if (strcasecmp(kname, "enter") == 0) ch = '\n';
            if (ch) {
                testHeldChar = ch;
                testHoldUntilMs = millis() + ms;
                Serial.printf("OK hold %s %lu\n", kname, (unsigned long)ms);
            } else {
                snprintf(testLastError, sizeof(testLastError), "unknown hold key: %s", kname);
                Serial.printf("ERR hold %s\n", kname);
            }
        }
    } else if (strcasecmp(line, "theme") == 0) {
        int n = atoi(arg);
        if (n >= 0 && n < SKIN_COUNT) {
            uiMode = MODE_SKIN;
            activeSkin = n;
            markSettingsDirty();
            needsRedraw = true;
            Serial.printf("OK theme %d\n", n);
        } else {
            snprintf(testLastError, sizeof(testLastError), "bad theme %d", n);
            Serial.printf("ERR theme %d\n", n);
        }
    } else if (strcasecmp(line, "play") == 0) {
        if (!arg[0]) { Serial.println("ERR play empty"); return; }
        int found = -1;
        const char* bn = baseName(arg);
        for (int i = 0; i < queueCount; i++) {
            if (strcmp(queueName(i), bn) == 0) { found = i; break; }
        }
        if (found >= 0) {
            playQueuePos(found, false, gaplessEnabled);
            Serial.printf("OK play queue %d\n", found);
        } else {
            // Load parent folder of <path> into queue and play
            char dir[MY_PATH_MAX];
            strncpy(dir, arg, sizeof(dir) - 1);
            dir[sizeof(dir) - 1] = '\0';
            char* sl = strrchr(dir, '/');
            if (sl == dir) dir[1] = '\0';
            else if (sl) *sl = '\0';
            else strcpy(dir, "/");
            buildQueue(dir);
            int idx = -1;
            for (int i = 0; i < queueCount; i++) {
                if (strcmp(queueName(i), bn) == 0) { idx = i; break; }
            }
            if (idx >= 0) {
                playQueuePos(idx, false, false);
                Serial.printf("OK play %s\n", arg);
            } else {
                snprintf(testLastError, sizeof(testLastError), "play not found: %s", arg);
                Serial.printf("ERR play %s\n", arg);
            }
        }
    } else if (strcasecmp(line, "seek") == 0) {
        if (strcasecmp(arg, "fwd") == 0 || strcasecmp(arg, "right") == 0) {
            testBeginCmd("seek_fwd");
            testQueueKey("right");
        } else if (strcasecmp(arg, "back") == 0 || strcasecmp(arg, "left") == 0) {
            testBeginCmd("seek_back");
            testQueueKey("left");
        } else {
            int sec = atoi(arg);
            testBeginCmd(sec >= 0 ? "seek_fwd" : "seek_back");
            seekBySeconds(sec);
            Serial.printf("OK seek %d\n", sec);
        }
    } else if (strcasecmp(line, "volume") == 0) {
        int pct = atoi(arg);
        if (pct < 0) pct = 0;
        if (pct > 100) pct = 100;
        volume = (pct * 255) / 100;
        applyHardwareVolume(volume);
        markSettingsDirty();
        needsRedraw = true;
        Serial.printf("OK volume %d\n", pct);
    } else if (strcasecmp(line, "eq") == 0) {
        int p = atoi(arg);
        if (arg[0] && (arg[0] < '0' || arg[0] > '9')) {
            for (int i = 0; i < DSP_PRESET_COUNT; i++) {
                if (strcasecmp(arg, dspPresetName((DspPreset)i)) == 0) { p = i; break; }
            }
        }
        if (p >= 0 && p < DSP_PRESET_COUNT + CUSTOM_EQ_SLOTS) {
            selectEqPreset(p);
            Serial.printf("OK eq %d\n", p);
        } else {
            snprintf(testLastError, sizeof(testLastError), "bad eq %s", arg);
            Serial.printf("ERR eq %s\n", arg);
        }
    } else if (strcasecmp(line, "bass") == 0) {
        int b = atoi(arg);
        if (b >= 0 && b < BASS_MODE_COUNT) {
            bassMode = (BassMode)b;
            eqApply();
            Serial.printf("OK bass %d\n", b);
        } else {
            Serial.printf("ERR bass %d\n", b);
        }
    } else if (strcasecmp(line, "lofi") == 0) {
        int l = atoi(arg);
        if (l >= 0 && l < LOFI_MODE_COUNT) {
            lofiMode = (LofiMode)l;
            sonoraAudioLock();
            if (out) out->dspDirty();
            if (playState != PLAYING) dspSetLofiMode(lofiMode, curSpkRate);
            sonoraAudioUnlock();
            markSettingsDirty();
            Serial.printf("OK lofi %d\n", l);
        } else {
            Serial.printf("ERR lofi %d\n", l);
        }
    } else if (strcasecmp(line, "mode") == 0) {
        int m = atoi(arg);
        if (m >= 0 && m < PM_COUNT) {
            playMode = (PlayMode)m;
            markSettingsDirty();
            needsRedraw = true;
            Serial.printf("OK mode %d\n", m);
        } else {
            Serial.printf("ERR mode %d\n", m);
        }
    } else if (strcasecmp(line, "inject_gyro") == 0) {
        testStartGyroPattern(arg);
    } else {
        snprintf(testLastError, sizeof(testLastError), "unknown cmd: %s", line);
        Serial.printf("ERR unknown cmd %s\n", line);
    }
}

static void sonoraTestTick() {
    while (Serial.available() > 0) {
        char ch = (char)Serial.read();
        if (ch == '\r') continue;
        if (ch == '\n') {
            testCmdBuf[testCmdLen] = '\0';
            testProcessLine(testCmdBuf);
            testCmdLen = 0;
        } else if (testCmdLen + 1 < (int)sizeof(testCmdBuf)) {
            testCmdBuf[testCmdLen++] = ch;
        }
    }
    if (testHeldChar && (int32_t)(millis() - testHoldUntilMs) >= 0) {
        testHeldChar = 0;
    }
}

static void sonoraTestLoopEnd() {
    if (testCmdPending && !testHasKey && !needsRedraw && pendingTrackPos < 0 && postTrackStage == 0) {
        testCmdPending = false;
        uint32_t dt = millis() - testCmdStartMs;
        uint32_t fh = ESP.getFreeHeap();
        uint32_t mb = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        uint32_t astk = audioTaskHandle ? (uint32_t)(uxTaskGetStackHighWaterMark(audioTaskHandle) * sizeof(StackType_t)) : 0;
        uint32_t istk = imuTaskHandle   ? (uint32_t)(uxTaskGetStackHighWaterMark(imuTaskHandle)   * sizeof(StackType_t)) : 0;
        uint32_t mstk = (uint32_t)(uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t));
        Serial.printf("DONE %s ms=%lu scr=%s heap=%u maxblk=%u astk=%u istk=%u mstk=%u underrun=%u\n",
                      testCmdName, (unsigned long)dt, lastScreenTag,
                      (unsigned)fh, (unsigned)mb, (unsigned)astk, (unsigned)istk, (unsigned)mstk,
                      (unsigned)underrunCount);
    }
}
