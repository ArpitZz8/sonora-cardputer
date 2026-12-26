#include "skins.h"
#include "skin_math.h"
#include <time.h>
#include <string.h>

void skinTrimUtf8(M5Canvas* c, char* buf, int maxW, bool ellipsis) {
    if (!c || !buf || !buf[0]) return;
    struct TrimCacheEntry {
        char in[128];
        char out[128];
        const void* font;
        int maxW;
        bool ellipsis;
    };
    static TrimCacheEntry cache[4];
    static int cacheNext = 0;
    const void* curFont = c->getFont();
    size_t origLen = strlen(buf);
    for (int i = 0; i < 4; i++) {
        if (cache[i].font == curFont && cache[i].maxW == maxW && cache[i].ellipsis == ellipsis &&
            strncmp(cache[i].in, buf, sizeof(cache[i].in) - 1) == 0) {
            size_t outLen = strlen(cache[i].out);
            if (outLen <= origLen) {
                memcpy(buf, cache[i].out, outLen + 1);
                return;
            }
        }
    }
    char orig[128];
    strncpy(orig, buf, sizeof(orig) - 1);
    orig[sizeof(orig) - 1] = '\0';

    if (c->textWidth(buf) > maxW) {
        // Collect UTF-8 codepoint start offsets for O(log N) binary search
        uint8_t cpOff[128];
        int cpCnt = 0;
        size_t slen = origLen;
        if (slen >= 128) slen = 127;
        for (size_t i = 0; i < slen; i++) {
            if ((((uint8_t)buf[i]) & 0xC0) != 0x80) cpOff[cpCnt++] = (uint8_t)i;
        }
        int ellW = ellipsis ? c->textWidth("...") : 0;
        int targetW = maxW - ellW;
        if (targetW < 0) targetW = 0;
        int lo = 1, hi = cpCnt, best = 1;
        while (lo <= hi) {
            int mid = (lo + hi) / 2;
            size_t cut = (mid < cpCnt) ? cpOff[mid] : slen;
            char saved = buf[cut];
            buf[cut] = '\0';
            int w = c->textWidth(buf);
            buf[cut] = saved;
            if (w <= targetW) {
                best = mid;
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        }
        size_t cut = (best < cpCnt) ? cpOff[best] : slen;
        if (ellipsis) {
            while (best > 1 && cut + 3 > origLen) {
                best--;
                cut = cpOff[best];
            }
        }
        buf[cut] = '\0';
        if (ellipsis && cut + 3 <= origLen) memcpy(buf + cut, "...", 4);
    }

    TrimCacheEntry& e = cache[cacheNext];
    cacheNext = (cacheNext + 1) & 3;
    strncpy(e.in, orig, sizeof(e.in) - 1);   e.in[sizeof(e.in) - 1] = '\0';
    strncpy(e.out, buf, sizeof(e.out) - 1);  e.out[sizeof(e.out) - 1] = '\0';
    e.font = curFont;
    e.maxW = maxW;
    e.ellipsis = ellipsis;
}

void skinDrawScrollTitle(M5Canvas* c, const char* title, int x, int y, int maxW, int h,
                         uint32_t nowMs, uint16_t fg, bool centered) {
    if (!c) return;
    const char* txt = (title && title[0]) ? title : "SONORA";
    static char lastTitle[128] = "";
    static const void* lastFont = nullptr;
    static int cachedTw = 0;
    static uint32_t scrollStartMs = 0;
    const void* curFont = c->getFont();
    if (strncmp(lastTitle, txt, sizeof(lastTitle) - 1) != 0) {
        strncpy(lastTitle, txt, sizeof(lastTitle) - 1);
        lastTitle[sizeof(lastTitle) - 1] = '\0';
        scrollStartMs = nowMs;
        lastFont = nullptr;
    }
    if (lastFont != curFont) {
        lastFont = curFont;
        cachedTw = c->textWidth(txt);
    }
    int tw = cachedTw;
    c->setClipRect(x, y, maxW, h);
    c->setTextColor(fg);
    if (tw <= maxW) {
        c->setTextDatum(centered ? top_center : top_left);
        c->drawString(txt, centered ? (x + maxW / 2) : x, y);
    } else {
        int overflow = tw - maxW + 10;
        const float speed = 24.0f;
        const uint32_t pauseMs = 900;
        uint32_t scrollMs = (uint32_t)((overflow / speed) * 1000.0f);
        uint32_t cycleMs = pauseMs + scrollMs + pauseMs;
        uint32_t phase = cycleMs > 0 ? ((nowMs - scrollStartMs) % cycleMs) : 0;
        int offset = 0;
        if (phase > pauseMs) {
            uint32_t mv = phase - pauseMs;
            offset = (mv < scrollMs) ? (int)(mv * speed * 0.001f) : overflow;
        }
        c->setTextDatum(top_left);
        c->drawString(txt, x - offset, y);
    }
    c->clearClipRect();
}

void skinDrawSleepOverlay(M5Canvas* c, uint32_t sleepRemSec) {
    if (!c || sleepRemSec == 0) return;
    const int x = 180, y = 15, w = 56, h = 22;
    c->fillRoundRect(x, y, w, h, 4, skinRgb(10, 8, 22));
    c->drawRoundRect(x, y, w, h, 4, skinRgb(65, 65, 110));
    // Dim crescent moon
    c->fillCircle(x + 9, y + 10, 5, skinRgb(150, 145, 115));
    c->fillCircle(x + 11, y + 9, 4, skinRgb(10, 8, 22));

    c->setFont(&fonts::Font0);
    c->setTextDatum(top_right);
    c->setTextColor(skinRgb(165, 175, 210));
    char rem[12];
    snprintf(rem, sizeof rem, "%u:%02u", (unsigned)(sleepRemSec / 60), (unsigned)(sleepRemSec % 60));
    c->drawString(rem, x + w - 4, y + 3);

    time_t now = time(nullptr);
    if (now >= 1700000000L) {
        struct tm ti;
        localtime_r(&now, &ti);
        char clk[10];
        snprintf(clk, sizeof clk, "%02d:%02d", ti.tm_hour, ti.tm_min);
        c->setTextColor(skinRgb(120, 130, 165));
        c->drawString(clk, x + w - 4, y + 12);
    }
}

void skinDrawPlayPauseOverlay(M5Canvas* c, bool playing, uint16_t fgCol, bool drawCenterPause) {
    (void)c; (void)playing; (void)fgCol; (void)drawCenterPause;
}

static M5Canvas* canvas = nullptr;

M5Canvas* skinCanvas(LovyanGFX* display) {
    if (canvas) return canvas;
    canvas = new M5Canvas(display);
    canvas->setPsram(false);          // board has no PSRAM
    canvas->setColorDepth(8);         // RGB332: 32 KB instead of 64 KB
    if (!canvas->createSprite(240, 135)) { delete canvas; canvas = nullptr; return nullptr; }
    return canvas;
}

void skinCanvasFree() {
    // Shared canvas is allocated once at startup and reused across all screens.
}

static int revealW = 240;
void skinSetReveal(int w) { revealW = w < 0 ? 0 : (w > 240 ? 240 : w); }
void skinPush(LovyanGFX* d) {
    (void)d;
    if (!canvas) return;
    sonoraAudioPump();
    canvas->pushSprite(0, 0);
    sonoraAudioPump();
}

uint16_t skinRgb(uint8_t r, uint8_t g, uint8_t b) {
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

static bool commonInit(LovyanGFX* d) { return skinCanvas(d) != nullptr; }
static void commonRelease() {}

// forward draw functions defined in the skin files
void playerDraw(LovyanGFX*, const SkinState&);
void terminalDraw(LovyanGFX*, const SkinState&);
void driveDraw(LovyanGFX*, const SkinState&);
void trainDraw(LovyanGFX*, const SkinState&);
void tapeDraw(LovyanGFX*, const SkinState&);
void scopeDraw(LovyanGFX*, const SkinState&);
void stringsDraw(LovyanGFX*, const SkinState&);
void reelDraw(LovyanGFX*, const SkinState&);

const Skin SKIN_PLAYER   = { "Player",    commonInit, playerDraw,   commonRelease };
const Skin SKIN_TERMINAL = { "Terminal",  commonInit, terminalDraw, commonRelease };
const Skin SKIN_DRIVE    = { "Drive",     commonInit, driveDraw,    commonRelease };
const Skin SKIN_TRAIN    = { "Train",     commonInit, trainDraw,    commonRelease };
const Skin SKIN_TAPE     = { "Tape deck", commonInit, tapeDraw,     commonRelease };
const Skin SKIN_SCOPE    = { "Waveform",  commonInit, scopeDraw,    commonRelease };
const Skin SKIN_STRINGS  = { "Strings",   commonInit, stringsDraw,  commonRelease };
const Skin SKIN_REEL     = { "Reel",      commonInit, reelDraw,     commonRelease };
const Skin* const SKINS[SKIN_COUNT] = {
#if SONORA_THEME_PLAYER
    &SKIN_PLAYER,
#endif
#if SONORA_THEME_TERMINAL
    &SKIN_TERMINAL,
#endif
#if SONORA_THEME_DRIVE
    &SKIN_DRIVE,
#endif
#if SONORA_THEME_TRAIN
    &SKIN_TRAIN,
#endif
#if SONORA_THEME_TAPE
    &SKIN_TAPE,
#endif
#if SONORA_THEME_SCOPE
    &SKIN_SCOPE,
#endif
#if SONORA_THEME_STRINGS
    &SKIN_STRINGS,
#endif
#if SONORA_THEME_REEL
    &SKIN_REEL,
#endif
};

bool skinIsDrive(int idx)    { return idx >= 0 && idx < SKIN_COUNT && SKINS[idx] == &SKIN_DRIVE; }
bool skinIsReel(int idx)     { return idx >= 0 && idx < SKIN_COUNT && SKINS[idx] == &SKIN_REEL; }
bool skinIsTerminal(int idx) { return idx >= 0 && idx < SKIN_COUNT && SKINS[idx] == &SKIN_TERMINAL; }
bool skinIsStrings(int idx)  { return idx >= 0 && idx < SKIN_COUNT && SKINS[idx] == &SKIN_STRINGS; }
