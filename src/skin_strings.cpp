#include "skins.h"
#include "skin_math.h"
#include <math.h>
#include <stdio.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static inline uint16_t lerpColor(uint8_t r0, uint8_t g0, uint8_t b0, float bright) {
    float k = 0.28f + 0.72f * clamp01(bright);
    uint8_t r = (uint8_t)(r0 * k);
    uint8_t g = (uint8_t)(g0 * k);
    uint8_t b = (uint8_t)(b0 * k);
    return skinRgb(r, g, b);
}

void stringsDraw(LovyanGFX* display, const SkinState& s) {
    M5Canvas* c = skinCanvas(display);
    if (!c) return;

    const int W = 240, H = 135;
    static float env[10] = {};
    static float phase[10] = {};
    static uint32_t lastMs = 0;

    float dt = (lastMs == 0) ? 0.05f : (float)(s.nowMs - lastMs) * 0.001f;
    lastMs = s.nowMs;
    if (dt < 0.001f) dt = 0.001f;
    if (dt > 0.12f)  dt = 0.12f;

    c->fillScreen(skinRgb(6, 8, 16));

    // ---- Slim top bar (y 0..11) ----
    c->fillRect(0, 0, W, 12, skinRgb(12, 16, 30));
    c->drawFastHLine(0, 12, W, skinRgb(28, 36, 62));

    c->setFont(&fonts::Font0);
    // Play mode badge at top-right
    static const char* pmTags[5] = { "LP", "SH", "CT", "CS", "FD" };
    const char* pm = pmTags[s.playMode < 5 ? s.playMode : 0];
    uint16_t pmCol = (s.playMode == 0) ? skinRgb(255, 43, 214) : skinRgb(0, 229, 255);
    c->fillRoundRect(W - 18, 2, 16, 8, 2, pmCol);
    c->setTextDatum(middle_center);
    c->setTextColor(skinRgb(8, 10, 20));
    c->drawString(pm, W - 10, 6);

    // Elapsed time before mode badge
    char el[10];
    fmtTime(el, sizeof el, s.elapsedMs);
    c->setTextDatum(top_right);
    c->setTextColor(skinRgb(190, 215, 240));
    c->drawString(el, W - 22, 2);

    // Song title on the left (slim scrolling)
    int titleMaxW = W - 22 - c->textWidth(el) - 8;
    if (titleMaxW < 40) titleMaxW = 40;
    skinDrawScrollTitle(c, s.title, 4, 2, titleMaxW, 9, s.nowMs, skinRgb(230, 240, 255), false);

    // ---- 10 horizontal strings (31 Hz top -> 16 kHz bottom) ----
    static const char* bandLbl[10] = { "31", "62", "125", "250", "500", "1K", "2K", "4K", "8K", "16K" };
    static const uint8_t pal[10][3] = {
        { 255,  88,  48 }, // 31 Hz  warm red-orange
        { 255, 138,  40 }, // 62 Hz  amber-orange
        { 255, 196,  48 }, // 125 Hz gold
        { 205, 235,  64 }, // 250 Hz warm lime
        {  90, 235, 130 }, // 500 Hz emerald
        {  40, 235, 200 }, // 1K Hz  teal
        {  40, 220, 255 }, // 2K Hz  cyan
        {  85, 165, 255 }, // 4K Hz  sky blue
        { 140, 120, 255 }, // 8K Hz  indigo
        { 210, 105, 255 }, // 16K Hz violet
    };

    const int X0 = 23, X1 = 231, SPAN = X1 - X0;
    const float decayK = expf(-6.0f * dt);

    for (int b = 0; b < 10; b++) {
        int yc = 19 + b * 12;
        float target = (s.playing && s.eqLevels) ? clamp01(s.eqLevels[b]) : 0.0f;
        if (target > env[b]) env[b] += (target - env[b]) * 0.50f;
        else                  env[b] *= decayK;
        if (env[b] < 0.005f) env[b] = 0.0f;

        if (s.playing || env[b] > 0.01f) {
            phase[b] += dt * (4.5f + b * 2.4f);
            if (phase[b] > 62.83185f) phase[b] -= 62.83185f;
        }

        uint16_t col = lerpColor(pal[b][0], pal[b][1], pal[b][2], env[b]);
        uint16_t lblCol = lerpColor(pal[b][0], pal[b][1], pal[b][2], 0.25f + env[b] * 0.75f);

        // Tiny frequency label on the left
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_left);
        c->setTextColor(lblCol);
        c->drawString(bandLbl[b], 2, yc);

        // Anchor pegs
        c->fillCircle(X0, yc, 1, skinRgb(90, 100, 130));
        c->fillCircle(X1, yc, 1, skinRgb(90, 100, 130));

        // EQ boost marker at right end of string
        if (s.eqGains && s.eqGains[b] > 0) {
            uint16_t mkCol = skinRgb(pal[b][0], pal[b][1], pal[b][2]);
            c->fillRect(X1 + 3, yc - 1, 3, 3, mkCol);
        }

        bool thick = (b <= 3) || (b <= 5 && env[b] > 0.35f);
        if (env[b] < 0.02f) {
            c->drawFastHLine(X0, yc, SPAN, col);
            if (b <= 1) c->drawFastHLine(X0, yc + 1, SPAN, col);
        } else {
            float amp = env[b] * 5.2f;
            float cycles = 1.5f + (float)b * 0.65f;
            float k = 2.0f * (float)M_PI * cycles;
            int pxPrev = X0;
            int pyPrev = yc;
            const int step = 3;
            for (int x = X0 + step; x <= X1; x += step) {
                float t = (float)(x - X0) / (float)SPAN;
                float win = sinf((float)M_PI * t); // pinned at both ends
                float yOff = amp * win * sinf(k * t - phase[b]);
                int py = yc + (int)lroundf(yOff);
                if (py < 13) py = 13;
                if (py > H - 2) py = H - 2;
                c->drawLine(pxPrev, pyPrev, x, py, col);
                if (thick && py + 1 <= H - 2 && pyPrev + 1 <= H - 2) {
                    c->drawLine(pxPrev, pyPrev + 1, x, py + 1, col);
                }
                pxPrev = x;
                pyPrev = py;
            }
            if (pxPrev < X1) {
                c->drawLine(pxPrev, pyPrev, X1, yc, col);
            }
        }
        sonoraAudioPump();
    }

    // ---- Overlays ----
    skinDrawSleepOverlay(c, s.sleepRemSec);

    if (s.statusMsg && s.statusMsg[0]) {
        c->fillRoundRect(30, 56, 180, 22, 4, skinRgb(10, 12, 24));
        c->drawRoundRect(30, 56, 180, 22, 4, skinRgb(255, 220, 40));
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(255, 220, 40));
        c->drawString(s.statusMsg, W / 2, 67);
    }
    if (s.volPopup) {
        char buf[16];
        snprintf(buf, sizeof buf, "VOL %d%%", s.volumePct);
        c->fillRoundRect(74, 56, 92, 22, 4, skinRgb(10, 12, 24));
        c->drawRoundRect(74, 56, 92, 22, 4, skinRgb(0, 229, 255));
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(255, 255, 255));
        c->drawString(buf, 120, 67);
    } else if (s.popupMsg && s.popupMsg[0]) {
        c->fillRoundRect(48, 56, 144, 22, 4, skinRgb(10, 12, 24));
        c->drawRoundRect(48, 56, 144, 22, 4, skinRgb(0, 229, 255));
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(255, 255, 255));
        c->drawString(s.popupMsg, 120, 67);
    }

    skinPush(display);
}
