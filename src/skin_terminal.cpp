// Terminal: Winamp ASCII-art inspired skin (240x135, 6x8 Font0, zero heap allocations).
#include "skins.h"
#include "skin_math.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// Smooth runtime state (no allocations)
static float    specBars[14]    = {};
static float    specPeak        = 0.35f;
static float    eqGlide[10]     = {};
static float    eqGlow[10]      = {};
static float    panSmooth       = 0.5f;
static uint32_t termLastMs      = 0;

static void drawDashedH(M5Canvas* c, int x0, int x1, int y, uint16_t col) {
    for (int x = x0; x <= x1; x += 5) {
        int len = (x + 2 <= x1) ? 3 : (x1 - x + 1);
        c->drawFastHLine(x, y, len, col);
    }
}

static void drawDashedV(M5Canvas* c, int x, int y0, int y1, uint16_t col) {
    for (int y = y0; y <= y1; y += 5) {
        int len = (y + 2 <= y1) ? 3 : (y1 - y + 1);
        c->drawFastVLine(x, y, len, col);
    }
}

static void drawDottedH(M5Canvas* c, int x0, int x1, int y, uint16_t col) {
    for (int x = x0; x <= x1; x += 3) c->drawPixel(x, y, col);
}

static void drawDottedV(M5Canvas* c, int x, int y0, int y1, uint16_t col) {
    for (int y = y0; y <= y1; y += 3) c->drawPixel(x, y, col);
}

void terminalDraw(LovyanGFX* display, const SkinState& s) {
    M5Canvas* c = skinCanvas(display);
    if (!c) return;

    if (termLastMs == 0) termLastMs = s.nowMs;
    float dt = (float)(s.nowMs - termLastMs) * 0.001f;
    termLastMs = s.nowMs;
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.1f) dt = 0.1f;

    const uint16_t BG      = skinRgb(0, 0, 0);
    const uint16_t CYAN    = skinRgb(0x19, 0xE6, 0xE6);
    const uint16_t DIMCYAN = skinRgb(0x0B, 0x58, 0x58);
    const uint16_t WHITE   = skinRgb(0xFF, 0xFF, 0xFF);
    const uint16_t YELLOW  = skinRgb(0xFF, 0xE0, 0x00);
    const uint16_t MAGENTA = skinRgb(0xFF, 0x4F, 0xD8);
    const uint16_t BLUE    = skinRgb(0x6A, 0x7C, 0xFF);
    const uint16_t GREEN   = skinRgb(0x3C, 0xFF, 0x5A);
    const uint16_t GREY    = skinRgb(0x7A, 0x8A, 0xA0);

    c->fillScreen(BG);
    sonoraAudioPump();
    c->setFont(&fonts::Font0);
    c->setTextDatum(top_left);

    // ---- Row y=0: "*-----[ SONORA ]---------------------o=x" ----
    c->setTextColor(CYAN);
    c->drawString("*-----[ ", 1, 0);
    c->setTextColor(WHITE);
    c->drawString("SONORA", 49, 0);
    c->setTextColor(CYAN);
    c->drawString(" ]---------------------o=x", 85, 0);

    // ---- Outer dashed cyan frame: left x=1, right x=239, bottom y=133, from y=9 ----
    drawDashedV(c, 1, 9, 133, CYAN);
    drawDashedV(c, 239, 9, 133, CYAN);
    drawDashedH(c, 1, 239, 133, CYAN);

    // ---- Elapsed time "mm:ss" at x=18, y=10 at 2x size (white) ----
    char el[10];
    fmtTime(el, sizeof el, s.elapsedMs);
    c->setTextSize(2, 2);
    c->setTextColor(WHITE);
    c->drawString(el, 18, 10);
    c->setTextSize(1, 1);

    // ---- x=84, y=8: "n. Title - Artist" (up to 22 chars = 132 px, scrolls if longer) ----
    char line1[160];
    const char* art = (s.artist && s.artist[0]) ? s.artist : ((s.folder && s.folder[0]) ? s.folder : "");
    if (s.trackNum > 0 && art[0]) {
        snprintf(line1, sizeof line1, "%d. %s - %s", s.trackNum, s.title, art);
    } else if (s.trackNum > 0) {
        snprintf(line1, sizeof line1, "%d. %s", s.trackNum, s.title);
    } else {
        snprintf(line1, sizeof line1, "%s", s.title);
    }
    skinDrawScrollTitle(c, line1, 84, 8, 22 * 6, 9, s.nowMs, WHITE, false);

    // ---- x=84, y=16: real bitrate & sample rate; x=192, y=16: "BASS n" ----
    char rateBuf[28];
    uint32_t khz = (s.sampleRate > 0 ? s.sampleRate : 44100) / 1000;
    if (s.bitrateKbps > 0) snprintf(rateBuf, sizeof rateBuf, "%u Kb/S  %u Khz", (unsigned)s.bitrateKbps, (unsigned)khz);
    else                   snprintf(rateBuf, sizeof rateBuf, "-- Kb/S  %u Khz", (unsigned)khz);
    c->setTextColor(CYAN);
    c->drawString(rateBuf, 84, 16);

    char bassTop[12];
    if (s.bassLevel > 0) snprintf(bassTop, sizeof bassTop, "BASS %d", (int)s.bassLevel);
    else                 snprintf(bassTop, sizeof bassTop, "BASS -");
    c->setTextColor(s.bassLevel > 0 ? MAGENTA : GREY);
    c->drawString(bassTop, 192, 16);

    // ---- Spectrum: dashed rounded box x 12..76, y 26..40 with 14 bars (3 px wide, 4 px pitch, up to 10 px) ----
    drawDashedH(c, 14, 74, 26, DIMCYAN);
    drawDashedH(c, 14, 74, 40, DIMCYAN);
    drawDashedV(c, 12, 28, 38, DIMCYAN);
    drawDashedV(c, 76, 28, 38, DIMCYAN);

    float rawSpec[14] = {};
    float frameMax = 0.0f;
    if (s.playing && s.eqLevels) {
        for (int i = 0; i < 14; i++) {
            float pos = (float)i * (9.0f / 13.0f);
            int b0 = (int)pos;
            int b1 = (b0 < 9) ? (b0 + 1) : 9;
            float frac = pos - (float)b0;
            float val = s.eqLevels[b0] * (1.0f - frac) + s.eqLevels[b1] * frac;
            // Perceptual frequency weighting: tame sub-bass pinning and lift mids/highs
            float tilt = 0.65f + 0.16f * pos;
            float v = powf(clamp01(val * tilt), 0.72f);
            rawSpec[i] = v;
            if (v > frameMax) frameMax = v;
        }
    }
    if (frameMax > specPeak) specPeak = frameMax;
    else {
        specPeak -= dt * 0.18f;
        if (specPeak < 0.25f) specPeak = 0.25f;
    }
    float gain = (specPeak > 0.01f) ? (0.95f / specPeak) : 1.0f;
    if (gain > 2.4f) gain = 2.4f;

    float fall = dt * 3.6f;
    float rise = dt * 28.0f;
    if (rise > 1.0f) rise = 1.0f;
    for (int i = 0; i < 14; i++) {
        float tgt = clamp01(rawSpec[i] * gain);
        if (tgt > specBars[i]) specBars[i] += (tgt - specBars[i]) * rise;
        else { specBars[i] -= fall; if (specBars[i] < 0.0f) specBars[i] = 0.0f; }

        int bh = (int)lroundf(clamp01(specBars[i]) * 10.0f);
        if (bh > 0) {
            int bx = 17 + i * 4;
            uint16_t bc = (bh >= 8) ? YELLOW : ((bh >= 5) ? GREEN : CYAN);
            c->fillRect(bx, 39 - bh, 3, bh, bc);
        }
    }

    // ---- x=84, y=26 VOL + x=84, y=34 PAN ----
    c->setTextColor(CYAN);
    c->drawString("VOL", 84, 26);
    drawDottedH(c, 108, 170, 29, DIMCYAN);
    int vx = 108 + ((s.volumePct < 0 ? 0 : (s.volumePct > 100 ? 100 : s.volumePct)) * (170 - 108)) / 100;
    c->setTextColor(YELLOW);
    c->drawString("+", vx - 2, 26);

    c->setTextColor(CYAN);
    c->drawString("PAN", 84, 34);
    drawDottedH(c, 108, 170, 37, DIMCYAN);
    float bal = 0.5f;
    if (s.playing && (s.levelL + s.levelR) > 0.01f) {
        bal = clamp01(0.5f + 0.5f * ((s.levelR - s.levelL) / (s.levelL + s.levelR)));
    }
    panSmooth += (bal - panSmooth) * (dt * 12.0f > 1.0f ? 1.0f : dt * 12.0f);
    int px = 108 + (int)lroundf(panSmooth * (170 - 108));
    c->setTextColor(YELLOW);
    c->drawString("+", px - 2, 34);

    // ---- x=192, y=24 SH / LP; x=192, y=32 LYR ON ----
    c->setTextColor(s.shuffle ? YELLOW : GREY);
    c->drawString("SH", 192, 24);
    c->setTextColor(s.repeat ? YELLOW : GREY);
    c->drawString("LP", 210, 24);
    if (s.hasLyrics) {
        c->setTextColor(GREEN);
        c->drawString("LYR ON", 192, 32);
    } else {
        c->setTextColor(GREY);
        c->drawString("LYR --", 192, 32);
    }

    // ---- Seek bar: double line y=44 & y=46 from x=6 to x=234, white "<-->" marker ----
    int pMarkerX = 6 + (int)lroundf(clamp01(s.progress) * (234 - 6 - 24));
    if (pMarkerX > 6) {
        c->drawFastHLine(6, 44, pMarkerX - 6, YELLOW);
        c->drawFastHLine(6, 46, pMarkerX - 6, YELLOW);
    }
    int afterX = pMarkerX + 24;
    if (afterX < 234) {
        c->drawFastHLine(afterX, 44, 234 - afterX, DIMCYAN);
        c->drawFastHLine(afterX, 46, 234 - afterX, DIMCYAN);
    }
    c->setTextColor(WHITE);
    c->drawString("<-->", pMarkerX, 42);

    // ---- Controls row y=50: "<<", "->", "::", "[]", ">>", "/\" + BASS n + LOFI n ----
    c->setTextColor((s.seekDir < 0) ? YELLOW : DIMCYAN);   c->drawString("<<", 12, 50);
    if (s.playing && s.seekDir == 0) {
        c->setTextColor(GREEN);
        c->drawString("->", 36, 50);
        c->drawFastHLine(36, 59, 12, GREEN);
    } else {
        c->setTextColor(DIMCYAN);
        c->drawString("->", 36, 50);
    }
    if (!s.playing && !s.stopped && s.seekDir == 0) {
        c->setTextColor(YELLOW);
        c->drawString("::", 60, 50);
        c->drawFastHLine(60, 59, 12, YELLOW);
    } else {
        c->setTextColor(DIMCYAN);
        c->drawString("::", 60, 50);
    }
    c->setTextColor(s.stopped ? WHITE : DIMCYAN);          c->drawString("[]", 84, 50);
    c->setTextColor((s.seekDir > 0) ? YELLOW : DIMCYAN);   c->drawString(">>", 108, 50);
    c->setTextColor(s.abActive ? MAGENTA : DIMCYAN);       c->drawString("/\\", 132, 50);

    char bStr[10], lStr[10];
    if (s.bassLevel > 0) snprintf(bStr, sizeof bStr, "BASS %d", (int)s.bassLevel);
    else                 snprintf(bStr, sizeof bStr, "BASS -");
    if (s.lofi > 0)      snprintf(lStr, sizeof lStr, "LOFI %d", (int)s.lofi);
    else                 snprintf(lStr, sizeof lStr, "LOFI -");
    c->setTextColor(s.bassLevel > 0 ? MAGENTA : GREY);
    c->drawString(bStr, 156, 50);
    c->setTextColor(s.lofi > 0 ? BLUE : GREY);
    c->drawString(lStr, 198, 50);

    // ---- Dashed separator at y=62 ----
    drawDashedH(c, 2, 238, 62, CYAN);

    // ---- Equalizer header y=64 ----
    c->setTextColor(WHITE);
    c->drawString("Equalizer", 6, 64);
    drawDashedH(c, 64, 150, 67, DIMCYAN);
    c->setTextDatum(top_right);
    c->setTextColor(YELLOW);
    c->drawString(s.eqPreset ? s.eqPreset : "Flat", 226, 64);
    c->setTextDatum(top_left);
    c->setTextColor(CYAN);
    c->drawString("x", 230, 64);

    // ---- 10 sliders at x = 25 + 21*i, y=75..107, zero at y=91, labels at y=109 ----
    static const char* bandLbl[10] = { "31", "62", "125", "250", "500", "1K", "2K", "4K", "8K", "16K" };
    drawDottedH(c, 18, 224, 91, DIMCYAN);

    float gEase = dt * 14.0f > 1.0f ? 1.0f : dt * 14.0f;
    int prevKx = -1, prevKy = -1;
    for (int i = 0; i < 10; i++) {
        int sx = 25 + 21 * i;
        drawDottedV(c, sx, 75, 107, DIMCYAN);
        float tgtG = s.eqGains ? (float)s.eqGains[i] : 0.0f;
        eqGlide[i] += (tgtG - eqGlide[i]) * gEase;
        int ky = (int)lroundf(91.0f - eqGlide[i] * 1.3f);
        if (ky < 75) ky = 75;
        if (ky > 107) ky = 107;

        if (prevKx >= 0) c->drawLine(prevKx, prevKy, sx, ky, CYAN);
        prevKx = sx; prevKy = ky;

        float rawLvl = (s.playing && s.eqLevels) ? s.eqLevels[i] : 0.0f;
        float lvl = clamp01(rawLvl * (0.72f + 0.14f * (float)i));
        if (lvl > 0.45f && lvl > eqGlow[i]) eqGlow[i] = lvl;
        else { eqGlow[i] -= dt * 3.0f; if (eqGlow[i] < 0.0f) eqGlow[i] = 0.0f; }
        if (eqGlow[i] > 0.1f) {
            int rad = 3 + (int)((1.0f - eqGlow[i]) * 4.0f);
            c->drawCircle(sx, ky, rad, YELLOW);
        }

        c->setTextColor(YELLOW);
        c->drawString("+", sx - 2, ky - 3);
        c->setTextDatum(top_center);
        c->setTextColor(GREY);
        c->drawString(bandLbl[i], sx, 109);
        c->setTextDatum(top_left);
    }

    // ---- Status row y=121: "n/total" white, "elapsed/total" yellow, "NEXT: ..." cyan ----
    char trk[14], tm[18];
    if (s.trackTotal > 0 && s.trackNum > 0) snprintf(trk, sizeof trk, "%d/%d", s.trackNum, s.trackTotal);
    else snprintf(trk, sizeof trk, "--/--");
    char tot[10];
    fmtTime(tot, sizeof tot, s.totalMs);
    snprintf(tm, sizeof tm, "%s/%s", el, tot);

    c->setTextColor(WHITE);
    c->drawString(trk, 6, 121);
    int tx = 6 + c->textWidth(trk) + 6;
    c->setTextColor(YELLOW);
    c->drawString(tm, tx, 121);
    int nx = tx + c->textWidth(tm) + 6;
    char nxt[96];
    snprintf(nxt, sizeof nxt, "NEXT:%s", (s.nextTitle && s.nextTitle[0]) ? s.nextTitle : "-");
    skinDrawScrollTitle(c, nxt, nx, 121, 234 - nx, 9, s.nowMs, CYAN, false);

    if (s.statusMsg && s.statusMsg[0]) {
        c->fillRect(28, 56, 184, 20, BG);
        drawDashedH(c, 28, 212, 56, YELLOW);
        drawDashedH(c, 28, 212, 76, YELLOW);
        c->setTextDatum(middle_center);
        c->setTextColor(YELLOW);
        c->drawString(s.statusMsg, 120, 66);
    }
    if (s.volPopup) {
        char buf[16];
        snprintf(buf, sizeof buf, "VOL %d%%", s.volumePct);
        c->fillRect(72, 56, 96, 20, BG);
        c->drawRect(72, 56, 96, 20, YELLOW);
        c->setTextDatum(middle_center);
        c->setTextColor(YELLOW);
        c->drawString(buf, 120, 66);
    } else if (s.popupMsg && s.popupMsg[0]) {
        c->fillRect(48, 56, 144, 20, BG);
        c->drawRect(48, 56, 144, 20, YELLOW);
        c->setTextDatum(middle_center);
        c->setTextColor(YELLOW);
        c->drawString(s.popupMsg, 120, 66);
    }
    if (s.sleepRemSec > 0) skinDrawSleepOverlay(c, s.sleepRemSec);

    skinPush(display);
}
