// Tape deck: clean retro cassette with toothed hubs, moving tape pack, and elapsed time.
#include "skins.h"
#include "skin_math.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static float    tapeAngle = 0.0f;
static float    tapeSpeed = 0.0f;
static uint32_t tapeLastMs = 0;

static void drawToothedReel(M5Canvas* c, int cx, int cy, float rTape, float angle) {
    uint16_t tapeCol  = skinRgb(34, 24, 20);
    uint16_t tapeEdge = skinRgb(68, 50, 42);
    uint16_t hubCol   = skinRgb(225, 222, 214);
    uint16_t holeCol  = skinRgb(18, 18, 24);

    int rt = (int)lroundf(rTape);
    if (rt > 19) rt = 19;
    if (rt > 8) {
        c->fillCircle(cx, cy, rt, tapeCol);
        c->drawCircle(cx, cy, rt, tapeEdge);
    }

    // Inner hub (radius 8) + 6 rotating teeth
    c->fillCircle(cx, cy, 8, hubCol);
    c->fillCircle(cx, cy, 4, holeCol);
    for (int i = 0; i < 6; i++) {
        float a = angle + i * 1.0471975f;
        int tx = cx + (int)lroundf(cosf(a) * 6.0f);
        int ty = cy + (int)lroundf(sinf(a) * 6.0f);
        c->fillRect(tx - 1, ty - 1, 2, 2, holeCol);
    }
}

void tapeDraw(LovyanGFX* display, const SkinState& s) {
    M5Canvas* c = skinCanvas(display);
    if (!c) return;

    if (tapeLastMs == 0) tapeLastMs = s.nowMs;
    float dt = (float)(s.nowMs - tapeLastMs) * 0.001f;
    tapeLastMs = s.nowMs;
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.1f) dt = 0.1f;

    float target = s.playing ? 1.0f : 0.0f;
    tapeSpeed += (target - tapeSpeed) * (dt * 6.0f > 1.0f ? 1.0f : dt * 6.0f);
    if (!s.playing && tapeSpeed < 0.01f) tapeSpeed = 0.0f;
    tapeAngle += tapeSpeed * dt * 2.6f;

    const int W = 240, H = 135;
    uint16_t shellCol   = skinRgb(42, 46, 56);
    uint16_t shellEdge  = skinRgb(88, 94, 110);
    uint16_t screwCol   = skinRgb(165, 172, 184);
    uint16_t creamCol   = skinRgb(242, 232, 206);
    uint16_t redCol     = skinRgb(210, 46, 46);
    uint16_t inkDark    = skinRgb(28, 24, 24);
    uint16_t winBg      = skinRgb(16, 18, 24);

    c->fillScreen(skinRgb(10, 10, 14));
    sonoraAudioPump();

    // Rounded cassette shell + 4 corner screws
    c->fillRoundRect(2, 2, W - 4, H - 4, 8, shellCol);
    c->drawRoundRect(2, 2, W - 4, H - 4, 8, shellEdge);
    const int sx[4] = { 9, W - 10, 9, W - 10 };
    const int sy[4] = { 8, 8, H - 9, H - 9 };
    for (int i = 0; i < 4; i++) {
        c->fillCircle(sx[i], sy[i], 3, screwCol);
        c->drawLine(sx[i] - 2, sy[i], sx[i] + 2, sy[i], inkDark);
    }

    // Cream label y 9..62 with red stripe y 9..20 ("SIDE A", "C60")
    c->fillRoundRect(16, 9, W - 32, 53, 3, creamCol);
    c->fillRect(16, 9, W - 32, 12, redCol);
    c->setFont(&fonts::Font0);
    c->setTextColor(creamCol);
    c->setTextDatum(top_left);
    c->drawString("SIDE A", 22, 11);
    c->setTextDatum(top_right);
    c->drawString("C60", W - 22, 11);

    // Centred title y 24..40 (bold) and artist y 44..52 (shortened with "..." if long)
    char ti[96];
    strncpy(ti, (s.title && s.title[0]) ? s.title : "SONORA", sizeof(ti) - 1);
    ti[sizeof(ti) - 1] = '\0';
    c->setFont(&fonts::lgfxJapanGothic_16);
    skinTrimUtf8(c, ti, W - 44, true);
    c->setTextDatum(top_center);
    c->setTextColor(inkDark);
    c->drawString(ti, W / 2, 24);

    const char* artSrc = (s.artist && s.artist[0]) ? s.artist : ((s.folder && s.folder[0]) ? s.folder : "Tape Deck");
    char ar[64];
    strncpy(ar, artSrc, sizeof(ar) - 1);
    ar[sizeof(ar) - 1] = '\0';
    c->setFont(&fonts::Font0);
    skinTrimUtf8(c, ar, W - 48, true);
    c->setTextColor(skinRgb(86, 74, 68));
    c->drawString(ar, W / 2, 46);
    c->drawFastHLine(24, 57, W - 48, skinRgb(200, 186, 154));

    // Reel window y 67..108
    c->fillRoundRect(42, 67, W - 84, 42, 6, winBg);
    c->drawRoundRect(42, 67, W - 84, 42, 6, shellEdge);

    float p = clamp01(s.progress);
    float rL = reelRadiusLeft(p);
    float rR = reelRadiusRight(p);
    if (rL > 19.0f) rL = 19.0f;
    if (rR > 19.0f) rR = 19.0f;
    drawToothedReel(c, 72,  88, rL, tapeAngle);
    drawToothedReel(c, 168, 88, rR, tapeAngle * 1.05f);

    // Elapsed time centred between reels
    char el[12];
    fmtTime(el, sizeof el, s.elapsedMs);
    c->setFont(&fonts::Font0);
    c->setTextDatum(middle_center);
    c->setTextColor(skinRgb(220, 225, 240));
    c->drawString(el, 120, 88);

    // Trapezoid head area y 113..128
    c->fillTriangle(48, 128, 62, 113, 178, 113, skinRgb(26, 28, 36));
    c->fillTriangle(48, 128, 178, 113, 192, 128, skinRgb(26, 28, 36));
    c->drawLine(48, 128, 62, 113, shellEdge);
    c->drawLine(62, 113, 178, 113, shellEdge);
    c->drawLine(178, 113, 192, 128, shellEdge);
    c->fillCircle(76, 121, 2, screwCol);
    c->fillCircle(164, 121, 2, screwCol);
    c->fillRect(108, 116, 24, 9, skinRgb(60, 66, 80));

    if (s.sleepRemSec > 0) skinDrawSleepOverlay(c, s.sleepRemSec);
    if (s.statusMsg && s.statusMsg[0]) {
        c->fillRoundRect(30, 74, 180, 22, 4, winBg);
        c->drawRoundRect(30, 74, 180, 22, 4, creamCol);
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(creamCol);
        c->drawString(s.statusMsg, W / 2, 85);
    }
    if (s.volPopup) {
        char buf[16];
        snprintf(buf, sizeof buf, "VOL %d%%", s.volumePct);
        c->fillRoundRect(74, 74, 92, 22, 4, winBg);
        c->drawRoundRect(74, 74, 92, 22, 4, creamCol);
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(creamCol);
        c->drawString(buf, 120, 85);
    } else if (s.popupMsg && s.popupMsg[0]) {
        c->fillRoundRect(52, 74, 136, 22, 4, winBg);
        c->drawRoundRect(52, 74, 136, 22, 4, creamCol);
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(creamCol);
        c->drawString(s.popupMsg, 120, 85);
    }

    skinPush(display);
}
