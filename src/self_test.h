#pragma once
#include <M5Cardputer.h>
#include <stdint.h>

#ifndef SONORA_ENABLE_SELFTEST
#define SONORA_ENABLE_SELFTEST 1
#endif

#ifndef SONORA_VERSION
#define SONORA_VERSION "1.0.0-offline"
#endif

struct SelfTestContext {
    const char* musicDir;
    const char* audioOutLabel;
    bool        sdMissing;
    void (*sdLock)();
    void (*sdUnlock)();
    void (*i2cLock)();
    void (*i2cUnlock)();
    void (*stopPlaybackFn)();
    bool (*probeDecodeFn)(const char* path);
    void (*playQuietToneFn)();
};

void selfTestLoadState();
bool selfTestIsDone();
bool selfTestHasFailWarning();
void selfTestDismissFailWarning();
void selfTestRun(const SelfTestContext& ctx, bool forceFromSettings);
