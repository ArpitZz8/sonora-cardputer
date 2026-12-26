// Reel: retro reel-to-reel tape machine in pure amber line art (240x135).
#include "skins.h"
#include "skin_math.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// ============================================================================
// Layout constants (240x135)
// ============================================================================
static const int SCREEN_W       = 240;
static const int SCREEN_H       = 135;

// Top bar (small title + elapsed time)
static const int TOP_Y          = 3;
static const int TITLE_X        = 14;
static const int TIME_RIGHT_X   = 235;
static const int TITLE_MAX_W    = 176;

// Volume vertical slider (far left)
static const int VOL_X          = 7;
static const int VOL_TOP_Y      = 19;
static const int VOL_BOT_Y      = 112;

// Two large open reels (left higher & bigger than right)
static const int REEL_L_CX      = 73;
static const int REEL_L_CY      = 55;
static const int REEL_L_OUT_R   = 37;
static const int REEL_L_HUB_R   = 11;
static const int REEL_L_TAPE_MIN = 14;
static const int REEL_L_TAPE_MAX = 34;

static const int REEL_R_CX      = 168;
static const int REEL_R_CY      = 61;
static const int REEL_R_OUT_R   = 32;
static const int REEL_R_HUB_R   = 10;
static const int REEL_R_TAPE_MIN = 13;
static const int REEL_R_TAPE_MAX = 29;

// Tape guides & tape head along the bottom
static const int GUIDE_L1_X     = 34;
static const int GUIDE_L1_Y     = 99;
static const int GUIDE_L2_X     = 84;
static const int GUIDE_L2_Y     = 108;
static const int GUIDE_R2_X     = 156;
static const int GUIDE_R2_Y     = 108;
static const int GUIDE_R1_X     = 205;
static const int GUIDE_R1_Y     = 100;
static const int GUIDE_R        = 3;

static const int HEAD_CX        = 120;
static const int HEAD_Y         = 103;
static const int HEAD_W         = 20;
static const int HEAD_H         = 10;

// Segmented progress bar along the bottom
static const int SEG_Y          = 123;
static const int SEG_H          = 7;
static const int SEG_COUNT      = 26;
static const int SEG_W          = 6;
static const int SEG_GAP        = 2;
static const int SEG_START_X    = 17; // 26 * 8 - 2 = 206 px wide (17..223)

// ============================================================================
// Animation state
// ============================================================================
static float    angleL      = 0.0f;
static float    angleR      = 0.4f;
static float    angVel      = 0.0f;
static float    headPulse   = 0.0f;
static uint32_t lastAnimMs  = 0;

bool reelIsAnimating() {
    return fabsf(angVel) > 0.02f || headPulse > 0.03f;
}

static void drawCutoutWindow(M5Canvas* c, int cx, int cy, float aMid, float rIn, float rOut,
                             float halfAng, uint16_t col) {
    float a0 = aMid - halfAng;
    float a1 = aMid + halfAng;
    int x0i = cx + (int)lroundf(cosf(a0) * rIn);
    int y0i = cy + (int)lroundf(sinf(a0) * rIn);
    int x1i = cx + (int)lroundf(cosf(a1) * rIn);
    int y1i = cy + (int)lroundf(sinf(a1) * rIn);
    int x0o = cx + (int)lroundf(cosf(a0) * rOut);
    int y0o = cy + (int)lroundf(sinf(a0) * rOut);
    int x1o = cx + (int)lroundf(cosf(a1) * rOut);
    int y1o = cy + (int)lroundf(sinf(a1) * rOut);
    int xmO = cx + (int)lroundf(cosf(aMid) * (rOut + 1.0f));
    int ymO = cy + (int)lroundf(sinf(aMid) * (rOut + 1.0f));

    c->drawLine(x0i, y0i, x0o, y0o, col);
    c->drawLine(x1i, y1i, x1o, y1o, col);
    c->drawLine(x0i, y0i, x1i, y1i, col);
    c->drawLine(x0o, y0o, xmO, ymO, col);
    c->drawLine(xmO, ymO, x1o, y1o, col);
}

static void drawOpenReel(M5Canvas* c, int cx, int cy, int rOut, int rHub, float rTape,
                         float angle, uint16_t colBright, uint16_t colMid, uint16_t colDim) {
    // 2 px outer rim outline
    c->drawCircle(cx, cy, rOut, colBright);
    c->drawCircle(cx, cy, rOut - 1, colMid);

    // Wound tape pack (shrinks on left, grows on right)
    int rT = (int)lroundf(rTape);
    if (rT > rHub + 2) {
        c->drawCircle(cx, cy, rT, colMid);
        for (int r = rHub + 4; r < rT - 1; r += 4) {
            c->drawCircle(cx, cy, r, colDim);
        }
    }

    // Inner flange ring + 3 rotating cut-out windows
    c->drawCircle(cx, cy, rOut - 4, colDim);
    const float cutIn  = (float)rHub + 3.0f;
    const float cutOut = (float)rOut - 6.0f;
    for (int i = 0; i < 3; i++) {
        float a = angle + i * 2.0943951f; // 120 deg
        drawCutoutWindow(c, cx, cy, a, cutIn, cutOut, 0.36f, colBright);
    }

    // Hub + center spindle + 3 mounting screws
    c->drawCircle(cx, cy, rHub, colBright);
    c->drawCircle(cx, cy, rHub - 1, colMid);
    c->drawCircle(cx, cy, 3, colBright);
    for (int i = 0; i < 3; i++) {
        float a = angle + 1.0471975f + i * 2.0943951f;
        int sx = cx + (int)lroundf(cosf(a) * (rHub - 4));
        int sy = cy + (int)lroundf(sinf(a) * (rHub - 4));
        c->drawPixel(sx, sy, colBright);
    }
}

void reelDraw(LovyanGFX* display, const SkinState& s) {
    M5Canvas* c = skinCanvas(display);
    if (!c) return;

    // ---- Time delta & smooth physics ----
    if (lastAnimMs == 0) lastAnimMs = s.nowMs;
    float dt = (float)(s.nowMs - lastAnimMs) * 0.001f;
    lastAnimMs = s.nowMs;
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.12f) dt = 0.12f;

    float p = clamp01(s.progress);
    float rTapeL = (float)REEL_L_TAPE_MAX - ((float)(REEL_L_TAPE_MAX - REEL_L_TAPE_MIN) * p);
    float rTapeR = (float)REEL_R_TAPE_MIN + ((float)(REEL_R_TAPE_MAX - REEL_R_TAPE_MIN) * p);

    float targetVel = 0.0f;
    if (s.seekDir != 0) {
        targetVel = (float)s.seekDir * 9.0f;
    } else if (s.playing) {
        targetVel = 2.1f;
    }
    float ease = dt * 6.5f;
    if (ease > 1.0f) ease = 1.0f;
    angVel += (targetVel - angVel) * ease;
    if (!s.playing && s.seekDir == 0 && fabsf(angVel) < 0.02f) angVel = 0.0f;

    // Smaller tape pack turns slightly faster to match linear tape speed
    float ratioL = (float)REEL_L_TAPE_MAX / (rTapeL > 8.0f ? rTapeL : 8.0f);
    float ratioR = (float)REEL_R_TAPE_MAX / (rTapeR > 8.0f ? rTapeR : 8.0f);
    angleL += angVel * (0.75f + 0.25f * ratioL) * dt;
    angleR += angVel * (0.75f + 0.25f * ratioR) * dt;

    if (s.playing && s.beat) {
        headPulse = 1.0f;
    } else {
        headPulse -= dt * 5.5f;
        if (headPulse < 0.0f) headPulse = 0.0f;
    }

    // ---- Monochrome amber palette ----
    uint16_t bg        = skinRgb(0, 0, 0);
    uint16_t colBright = skinRgb(255, 184, 32);
    uint16_t colMid    = skinRgb(195, 128, 16);
    uint16_t colDim    = skinRgb(96, 60, 8);

    c->fillSprite(bg);
    sonoraAudioPump();

    // ---- Top bar: small title (left) + elapsed time (right) ----
    char el[16];
    fmtTime(el, sizeof el, s.elapsedMs);
    c->setFont(&fonts::Font0);
    c->setTextDatum(top_right);
    c->setTextColor(colBright);
    c->drawString(el, TIME_RIGHT_X, TOP_Y);

    int timeW = c->textWidth(el);
    int titleMaxW = TIME_RIGHT_X - TITLE_X - timeW - 8;
    if (titleMaxW > TITLE_MAX_W) titleMaxW = TITLE_MAX_W;
    skinDrawScrollTitle(c, s.title, TITLE_X, TOP_Y, titleMaxW, 9, s.nowMs, colBright, false);

    // ---- Far-left thin vertical volume slider ----
    c->drawFastVLine(VOL_X, VOL_TOP_Y, VOL_BOT_Y - VOL_TOP_Y + 1, colDim);
    c->drawFastHLine(VOL_X - 2, VOL_TOP_Y, 5, colDim);
    c->drawFastHLine(VOL_X - 2, VOL_BOT_Y, 5, colDim);
    int vPct = s.volumePct < 0 ? 0 : (s.volumePct > 100 ? 100 : s.volumePct);
    int knobY = VOL_BOT_Y - ((vPct * (VOL_BOT_Y - VOL_TOP_Y)) / 100);
    c->drawFastVLine(VOL_X, knobY, VOL_BOT_Y - knobY + 1, colMid);
    c->drawRect(VOL_X - 3, knobY - 2, 7, 5, colBright);
    c->fillRect(VOL_X - 2, knobY - 1, 5, 3, bg);
    c->drawFastHLine(VOL_X - 2, knobY, 5, colBright);

    // ---- Two open reels ----
    drawOpenReel(c, REEL_L_CX, REEL_L_CY, REEL_L_OUT_R, REEL_L_HUB_R, rTapeL, angleL, colBright, colMid, colDim);
    drawOpenReel(c, REEL_R_CX, REEL_R_CY, REEL_R_OUT_R, REEL_R_HUB_R, rTapeR, angleR, colBright, colMid, colDim);

    // ---- Tape path through small guides and pulsing tape head ----
    int lTanX = REEL_L_CX - (int)lroundf(rTapeL * 0.88f);
    int lTanY = REEL_L_CY + (int)lroundf(rTapeL * 0.47f);
    int rTanX = REEL_R_CX + (int)lroundf(rTapeR * 0.88f);
    int rTanY = REEL_R_CY + (int)lroundf(rTapeR * 0.47f);

    int pulsePx = (headPulse > 0.35f) ? 2 : ((headPulse > 0.12f) ? 1 : 0);
    int headTopY = HEAD_Y - pulsePx;
    int headBotY = HEAD_Y + HEAD_H;

    // Tape line
    c->drawLine(lTanX, lTanY, GUIDE_L1_X - GUIDE_R, GUIDE_L1_Y, colBright);
    c->drawLine(GUIDE_L1_X, GUIDE_L1_Y + GUIDE_R, GUIDE_L2_X, GUIDE_L2_Y + GUIDE_R, colBright);
    c->drawLine(GUIDE_L2_X, GUIDE_L2_Y + GUIDE_R, HEAD_CX - HEAD_W / 2, headTopY + 3, colBright);
    c->drawLine(HEAD_CX - HEAD_W / 2, headTopY + 3, HEAD_CX + HEAD_W / 2, headTopY + 3, colBright);
    c->drawLine(HEAD_CX + HEAD_W / 2, headTopY + 3, GUIDE_R2_X, GUIDE_R2_Y + GUIDE_R, colBright);
    c->drawLine(GUIDE_R2_X, GUIDE_R2_Y + GUIDE_R, GUIDE_R1_X, GUIDE_R1_Y + GUIDE_R, colBright);
    c->drawLine(GUIDE_R1_X + GUIDE_R, GUIDE_R1_Y, rTanX, rTanY, colBright);

    // 4 small guide rollers
    const int gx[4] = { GUIDE_L1_X, GUIDE_L2_X, GUIDE_R2_X, GUIDE_R1_X };
    const int gy[4] = { GUIDE_L1_Y, GUIDE_L2_Y, GUIDE_R2_Y, GUIDE_R1_Y };
    for (int i = 0; i < 4; i++) {
        c->fillCircle(gx[i], gy[i], GUIDE_R - 1, bg);
        c->drawCircle(gx[i], gy[i], GUIDE_R, colBright);
        c->drawPixel(gx[i], gy[i], colMid);
    }

    // Tape head block (pulses slightly upward on strong beats)
    int hx = HEAD_CX - HEAD_W / 2 - pulsePx;
    int hw = HEAD_W + pulsePx * 2;
    int hh = headBotY - headTopY;
    c->fillRect(hx, headTopY, hw, hh, bg);
    c->drawRect(hx, headTopY, hw, hh, colBright);
    c->drawFastVLine(HEAD_CX, headTopY + 2, hh - 4, pulsePx > 0 ? colBright : colMid);

    // ---- Bottom segmented progress bar ----
    int filledSegs = (int)lroundf(p * (float)SEG_COUNT);
    if (filledSegs < 0) filledSegs = 0;
    if (filledSegs > SEG_COUNT) filledSegs = SEG_COUNT;
    for (int i = 0; i < SEG_COUNT; i++) {
        int sx = SEG_START_X + i * (SEG_W + SEG_GAP);
        if (i < filledSegs) {
            c->fillRect(sx, SEG_Y, SEG_W, SEG_H, colBright);
        } else {
            c->drawRect(sx, SEG_Y, SEG_W, SEG_H, colDim);
        }
    }
    if (s.abA >= 0.0f) {
        int ax = SEG_START_X + (int)(clamp01(s.abA) * (SEG_COUNT * (SEG_W + SEG_GAP) - SEG_GAP));
        c->drawFastVLine(ax, SEG_Y - 3, 3, colBright);
    }
    if (s.abB >= 0.0f) {
        int bx = SEG_START_X + (int)(clamp01(s.abB) * (SEG_COUNT * (SEG_W + SEG_GAP) - SEG_GAP));
        c->drawFastVLine(bx, SEG_Y - 3, 3, colBright);
    }

    // ---- Overlays ----
    if (s.sleepRemSec > 0) skinDrawSleepOverlay(c, s.sleepRemSec);
    skinDrawPlayPauseOverlay(c, s.playing, colBright, true);

    if (s.statusMsg && s.statusMsg[0]) {
        const int bw = 180, bh = 22;
        const int bx = (SCREEN_W - bw) / 2, by = 56;
        c->fillRect(bx, by, bw, bh, bg);
        c->drawRect(bx, by, bw, bh, colBright);
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(colBright);
        c->drawString(s.statusMsg, SCREEN_W / 2, by + bh / 2);
    }

    if (s.volPopup) {
        char buf[16];
        snprintf(buf, sizeof buf, "VOL %d%%", s.volumePct);
        c->fillRect(72, 54, 96, 22, bg);
        c->drawRect(72, 54, 96, 22, colBright);
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(colBright);
        c->drawString(buf, 120, 65);
    } else if (s.popupMsg && s.popupMsg[0]) {
        c->fillRect(68, 54, 104, 22, bg);
        c->drawRect(68, 54, 104, 22, colBright);
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(colBright);
        c->drawString(s.popupMsg, 120, 65);
    }

    skinPush(display);
}
