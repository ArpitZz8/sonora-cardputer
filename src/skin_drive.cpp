// Drive: synthwave sunset, scrolling grid, palms, a wedge car steering left and right.
#include "skins.h"
#include "skin_math.h"
#include <math.h>
#include <string.h>

// ============================================================================
// Layout constants (240x135) -- adjust positions and sizes here
// ============================================================================
static const int SCREEN_W        = 240;
static const int SCREEN_H        = 135;

// Status bar: y 0..12
static const int STATUS_Y        = 0;
static const int STATUS_H        = 13;
static const int STATUS_PAD_X    = 3;
static const int STATUS_TEXT_Y   = 2;
static const int BATT_W          = 15;
static const int BATT_H          = 8;
static const int BATT_NUB_W      = 2;
static const int BATT_NUB_H      = 4;
static const int BATT_X          = SCREEN_W - STATUS_PAD_X - BATT_W - BATT_NUB_W;
static const int BATT_Y          = 2;
static const int VOL_TEXT_X      = BATT_X - 5;

// Song title (large): y 13..28
static const int TITLE_Y         = 13;
static const int TITLE_H         = 16;
static const int TITLE_PAD_X     = 4;
static const int TITLE_MAX_W     = SCREEN_W - TITLE_PAD_X * 2;
static const uint32_t TITLE_PAUSE_MS   = 1200;
static const float    TITLE_SPEED_PX_S = 28.0f;

// Artist / folder fallback (small): y 29..39
static const int ARTIST_Y        = 29;
static const int ARTIST_H        = 11;
static const int ARTIST_TEXT_Y   = 30;
static const int ARTIST_PAD_X    = 4;
static const int ARTIST_MAX_W    = SCREEN_W - ARTIST_PAD_X * 2;

// Car and road scene: y 40..118
static const int SCENE_TOP       = 40;
static const int SCENE_BOT       = 118;
static const int HORIZON_Y       = 72;
static const int SUN_CX          = 120;
static const int SUN_CY          = 60;
static const int SUN_BASE_R      = 23;
static const int CAR_BASE_Y      = 98;
static const float CAR_STEER_AMP = 32.0f;

// Bottom bar (elapsed, progress bar, shuffle/repeat, total time): y 119..134
static const int BOT_Y           = 119;
static const int BOT_H           = 16;
static const int BOT_PAD_X       = 3;
static const int TIME_TEXT_Y     = 123;
static const int PROG_X          = 36;
static const int PROG_Y          = 125;
static const int PROG_W          = 145;
static const int PROG_H          = 4;
static const int ICON_SHUFFLE_X  = 185;
static const int ICON_REPEAT_X   = 196;
static const int ICON_Y          = 123;

// Volume popup overlay (1s, does not shift layout)
static const int VOL_POP_W       = 108;
static const int VOL_POP_H       = 26;
static const int VOL_POP_X       = (SCREEN_W - VOL_POP_W) / 2;
static const int VOL_POP_Y       = 54;

// Missing SD / music alert box
static const int MSG_BOX_X       = 16;
static const int MSG_BOX_Y       = 50;
static const int MSG_BOX_W       = SCREEN_W - 32;
static const int MSG_BOX_H       = 44;

// ============================================================================
// Smooth animation state (ramps down to 0 when paused)
// ============================================================================
static float    animPos    = 0.0f;
static float    animSpeed  = 0.0f;
static uint32_t lastAnimMs = 0;

bool driveIsAnimating() {
    return animSpeed > 0.005f;
}

static void drawOutlinedString(M5Canvas* c, const char* txt, int x, int y, uint16_t fg, uint16_t outline) {
    c->setTextColor(outline);
    c->drawString(txt, x - 1, y);
    c->drawString(txt, x + 1, y);
    c->drawString(txt, x, y - 1);
    c->drawString(txt, x, y + 1);
    c->setTextColor(fg);
    c->drawString(txt, x, y);
}

static void sun(M5Canvas* c, float bass) {
    const int r = SUN_BASE_R + (int)(bass * 3.0f);
    for (int y = SUN_CY - r; y <= SUN_CY + r; y++) {
        if (y < STATUS_H) continue;
        if (y >= HORIZON_Y) break;
        float t = (float)(y - (SUN_CY - r)) / (2 * r);
        int dy = y - SUN_CY;
        int hw = (int)sqrtf((float)(r * r - dy * dy));
        int band = (y - (SUN_CY - r)) % 7;
        int gap = (int)(t * 3.5f);
        if (t > 0.45f && band < gap) continue;
        uint16_t col = skinRgb(255, (uint8_t)(220 - t * 160), (uint8_t)(60 + t * 120));
        c->drawFastHLine(SUN_CX - hw, y, 2 * hw + 1, col);
    }
}

static void mountains(M5Canvas* c) {
    uint16_t dark = skinRgb(40, 12, 70), edge = skinRgb(255, 43, 214);
    for (int x = 0; x < SCREEN_W; x++) {
        float h = 13 + 9 * sinf(x * 0.045f) + 6 * sinf(x * 0.13f + 1.0f);
        int y = HORIZON_Y - (int)h;
        c->drawFastVLine(x, y, HORIZON_Y - y, dark);
        c->drawPixel(x, y, edge);
    }
}

static void palm(M5Canvas* c, int x, int y, float s) {
    int h = (int)(22 * s);
    if (h < 3) return;
    uint16_t trunk = skinRgb(60, 30, 40), leaf = skinRgb(0, 200, 150);
    c->drawLine(x, y, x + 1, y - h, trunk);
    int tx = x + 1, ty = y - h;
    int l = (int)(9 * s) + 1;
    c->drawLine(tx, ty, tx - l, ty + l / 2, leaf);
    c->drawLine(tx, ty, tx + l, ty + l / 2, leaf);
    c->drawLine(tx, ty, tx - l / 2, ty - l / 2, leaf);
    c->drawLine(tx, ty, tx + l / 2, ty - l / 2, leaf);
}

static void drawWheel(M5Canvas* c, int x, int y, int w, int h, int phase) {
    c->fillRect(x, y, w, h, skinRgb(10, 10, 20));
    c->drawRect(x, y, w, h, skinRgb(60, 60, 80));
    // Animated tread bars
    uint16_t tread = skinRgb(110, 110, 140);
    for (int ty = phase % 3; ty < h - 1; ty += 3) {
        c->drawFastHLine(x + 1, y + ty, w - 2, tread);
    }
}

static void car(M5Canvas* c, int cx, int cy, float roll, bool blink, float bass, int wheelPhase) {
    int by = cy - (int)(bass * 2.0f);
    int r = (int)roll;
    uint16_t body = skinRgb(30, 10, 60), trim = skinRgb(0, 229, 255), tail = skinRgb(255, 43, 214);
    // wedge body
    c->fillTriangle(cx - 22, by + 8 + r, cx + 22, by + 8 - r, cx, by - 6, body);
    c->fillRect(cx - 22, by + 6 + r / 2, 45, 9, body);
    // rear wing with end plates
    c->fillRect(cx - 19, by - 4 + r / 2, 38, 3, trim);
    c->fillRect(cx - 20, by - 7 + r / 2, 2, 7, trim);
    c->fillRect(cx + 18, by - 7 - r / 2, 2, 7, trim);
    // taillight bar + plate
    c->fillRect(cx - 18, by + 5 + r / 2, 36, 3, tail);
    c->fillRect(cx - 5, by + 10, 10, 4, skinRgb(255, 220, 40));
    // exhaust
    c->fillTriangle(cx - 14, by + 15, cx - 10, by + 15, cx - 12, by + 19, trim);
    c->fillTriangle(cx + 10, by + 15, cx + 14, by + 15, cx + 12, by + 19, trim);
    // wheels with animated tread
    drawWheel(c, cx - 25, by + 10 + r, 5, 7, wheelPhase);
    drawWheel(c, cx + 21, by + 10 - r, 5, 7, wheelPhase);
    if (blink) c->fillRect(r < 0 ? cx - 22 : cx + 18, by + 8, 4, 3, skinRgb(255, 170, 0));
}

static void drawShuffleIcon(M5Canvas* c, int x, int y, uint16_t col) {
    // Crossing arrows (8x7)
    c->drawLine(x, y + 1, x + 6, y + 5, col);
    c->drawLine(x, y + 5, x + 6, y + 1, col);
    c->drawPixel(x + 5, y, col);
    c->drawPixel(x + 5, y + 6, col);
}

static void drawRepeatIcon(M5Canvas* c, int x, int y, uint16_t col) {
    // Loop rectangle with arrowhead (8x7)
    c->drawRect(x, y + 1, 7, 5, col);
    c->drawPixel(x + 6, y, col);
    c->drawPixel(x + 7, y + 1, col);
}

static void drawStatusBar(M5Canvas* c, const SkinState& s) {
    c->fillRect(0, STATUS_Y, SCREEN_W, STATUS_H, skinRgb(10, 4, 22));
    c->drawFastHLine(0, STATUS_Y + STATUS_H - 1, SCREEN_W, skinRgb(70, 20, 110));

    c->setFont(&fonts::Font0);
    c->setTextColor(skinRgb(0, 229, 255));
    c->setTextDatum(top_left);

    char trk[20];
    if (s.trackTotal > 0 && s.trackNum > 0) snprintf(trk, sizeof trk, "%d/%d", s.trackNum, s.trackTotal);
    else snprintf(trk, sizeof trk, "--/--");
    c->drawString(trk, STATUS_PAD_X, STATUS_TEXT_Y);

    // Volume % on right, left of battery icon
    int ix = VOL_TEXT_X - 48;
    if (s.lofi > 0) {
        char lb[4]; snprintf(lb, sizeof lb, "L%d", (int)s.lofi);
        c->fillRoundRect(ix, 2, 16, 9, 2, skinRgb(255, 43, 214));
        c->setTextDatum(top_center);
        c->setTextColor(skinRgb(255, 255, 255));
        c->drawString(lb, ix + 8, 3);
        ix -= 18;
    }
    if (s.bassLevel > 0) {
        char bb[4]; snprintf(bb, sizeof bb, "B%d", (int)s.bassLevel);
        c->fillRoundRect(ix, 2, 16, 9, 2, skinRgb(0, 229, 255));
        c->setTextDatum(top_center);
        c->setTextColor(skinRgb(10, 14, 30));
        c->drawString(bb, ix + 8, 3);
    }
    char vol[12];
    snprintf(vol, sizeof vol, "V%d%%", s.volumePct);
    c->setTextDatum(top_right);
    c->setTextColor(skinRgb(220, 220, 255));
    c->drawString(vol, VOL_TEXT_X, STATUS_TEXT_Y);

    // Battery icon
    c->drawRect(BATT_X, BATT_Y, BATT_W, BATT_H, skinRgb(0, 229, 255));
    c->fillRect(BATT_X + BATT_W, BATT_Y + (BATT_H - BATT_NUB_H) / 2, BATT_NUB_W, BATT_NUB_H, skinRgb(0, 229, 255));
    int innerW = BATT_W - 2;
    int innerH = BATT_H - 2;
    if (s.pluggedIn) {
        int cx = BATT_X + 1 + innerW / 2;
        int cy = BATT_Y + 1 + innerH / 2;
        c->drawFastHLine(cx - 2, cy, 5, skinRgb(255, 220, 40));
        c->drawFastVLine(cx, cy - 2, 5, skinRgb(255, 220, 40));
    } else if (s.batteryPct >= 0) {
        int fillW = (s.batteryPct * innerW + 50) / 100;
        if (fillW > innerW) fillW = innerW;
        uint16_t bcol = s.batteryPct <= 20 ? skinRgb(255, 60, 80) : skinRgb(0, 235, 140);
        if (fillW > 0) c->fillRect(BATT_X + 1, BATT_Y + 1, fillW, innerH, bcol);
    }
}

static void drawTitleAndArtist(M5Canvas* c, const SkinState& s) {
    // Large song title (y 13..28), scroll only if it doesn't fit
    const char* title = (s.title && s.title[0]) ? s.title : "SONORA";
    static char lastTitle[128] = "";
    static uint32_t scrollStartMs = 0;
    if (strncmp(lastTitle, title, sizeof(lastTitle) - 1) != 0) {
        strncpy(lastTitle, title, sizeof(lastTitle) - 1);
        lastTitle[sizeof(lastTitle) - 1] = '\0';
        scrollStartMs = s.nowMs;
    }

    c->setFont(&fonts::lgfxJapanGothic_16);
    c->setTextDatum(top_left);
    int tw = c->textWidth(title);
    int offset = 0;
    if (tw > TITLE_MAX_W) {
        int overflow = tw - TITLE_MAX_W + 12;
        uint32_t elapsed = s.nowMs - scrollStartMs;
        uint32_t scrollMs = (uint32_t)((overflow / TITLE_SPEED_PX_S) * 1000.0f);
        uint32_t cycleMs = TITLE_PAUSE_MS + scrollMs + TITLE_PAUSE_MS;
        uint32_t phase = cycleMs > 0 ? (elapsed % cycleMs) : 0;
        if (phase > TITLE_PAUSE_MS) {
            uint32_t move = phase - TITLE_PAUSE_MS;
            if (move < scrollMs) offset = (int)(move * TITLE_SPEED_PX_S * 0.001f);
            else offset = overflow;
        }
    }

    c->setClipRect(TITLE_PAD_X, TITLE_Y, TITLE_MAX_W, TITLE_H);
    drawOutlinedString(c, title, TITLE_PAD_X - offset, TITLE_Y, skinRgb(255, 255, 255), skinRgb(10, 4, 22));
    c->clearClipRect();

    // Small artist (y 29..39), fallback to folder name
    const char* artist = (s.artist && s.artist[0]) ? s.artist
                       : ((s.folder && s.folder[0]) ? s.folder : "SD");
    char ar[64];
    strncpy(ar, artist, sizeof(ar) - 1);
    ar[sizeof(ar) - 1] = '\0';
    c->setFont(&fonts::lgfxJapanGothic_12);
    skinTrimUtf8(c, ar, ARTIST_MAX_W, true);
    c->setClipRect(ARTIST_PAD_X, ARTIST_Y, ARTIST_MAX_W, ARTIST_H);
    drawOutlinedString(c, ar, ARTIST_PAD_X, ARTIST_TEXT_Y - 1, skinRgb(0, 229, 255), skinRgb(10, 4, 22));
    c->clearClipRect();
}

static void drawBottomBar(M5Canvas* c, const SkinState& s) {
    c->fillRect(0, BOT_Y, SCREEN_W, BOT_H, skinRgb(10, 4, 22));
    c->drawFastHLine(0, BOT_Y, SCREEN_W, skinRgb(70, 20, 110));

    c->setFont(&fonts::Font0);
    char el[12], tot[12];
    fmtTime(el, sizeof el, s.elapsedMs);
    if (s.totalMs > 0) fmtTime(tot, sizeof tot, s.totalMs);
    else snprintf(tot, sizeof tot, "--:--");

    c->setTextColor(skinRgb(220, 220, 255));
    c->setTextDatum(top_left);
    c->drawString(el, BOT_PAD_X, TIME_TEXT_Y);

    c->setTextDatum(top_right);
    c->drawString(tot, SCREEN_W - BOT_PAD_X, TIME_TEXT_Y);

    // Play mode icon (LP / SH / CT / CS)
    {
        static const char* pmTags[4] = { "LP", "SH", "CT", "CS" };
        const char* pm = pmTags[s.playMode < 4 ? s.playMode : 0];
        uint16_t pmCol = (s.playMode == 0) ? skinRgb(255, 43, 214) : skinRgb(0, 229, 255);
        c->fillRoundRect(ICON_SHUFFLE_X, ICON_Y, 16, 9, 2, pmCol);
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(10, 14, 30));
        c->drawString(pm, ICON_SHUFFLE_X + 8, ICON_Y + 4);
        c->setTextDatum(top_left);
    }

    // Progress bar
    c->fillRect(PROG_X, PROG_Y, PROG_W, PROG_H, skinRgb(30, 16, 54));
    c->drawRect(PROG_X, PROG_Y, PROG_W, PROG_H, skinRgb(90, 40, 130));
    int fillW = (int)(clamp01(s.progress) * (PROG_W - 2));
    if (fillW > 0) c->fillRect(PROG_X + 1, PROG_Y + 1, fillW, PROG_H - 2, skinRgb(255, 43, 214));
    if (s.abA >= 0.0f) {
        int ax = PROG_X + 1 + (int)(clamp01(s.abA) * (PROG_W - 3));
        c->drawFastVLine(ax, PROG_Y - 2, PROG_H + 4, skinRgb(0, 229, 255));
    }
    if (s.abB >= 0.0f) {
        int bx = PROG_X + 1 + (int)(clamp01(s.abB) * (PROG_W - 3));
        c->drawFastVLine(bx, PROG_Y - 2, PROG_H + 4, skinRgb(255, 220, 40));
    }
}

static void drawVolumePopup(M5Canvas* c, int volumePct) {
    c->fillRoundRect(VOL_POP_X, VOL_POP_Y, VOL_POP_W, VOL_POP_H, 5, skinRgb(10, 4, 22));
    c->drawRoundRect(VOL_POP_X, VOL_POP_Y, VOL_POP_W, VOL_POP_H, 5, skinRgb(0, 229, 255));
    c->setFont(&fonts::Font0);
    c->setTextDatum(top_center);
    c->setTextColor(skinRgb(255, 255, 255));
    char buf[16];
    snprintf(buf, sizeof buf, "VOLUME %d%%", volumePct);
    c->drawString(buf, VOL_POP_X + VOL_POP_W / 2, VOL_POP_Y + 5);
    int barX = VOL_POP_X + 10, barY = VOL_POP_Y + 16, barW = VOL_POP_W - 20;
    c->fillRect(barX, barY, barW, 5, skinRgb(30, 16, 54));
    c->fillRect(barX, barY, (barW * volumePct) / 100, 5, skinRgb(0, 229, 255));
}

static void drawStatusOverlay(M5Canvas* c, const char* msg) {
    c->fillRoundRect(MSG_BOX_X, MSG_BOX_Y, MSG_BOX_W, MSG_BOX_H, 6, skinRgb(12, 6, 26));
    c->drawRoundRect(MSG_BOX_X, MSG_BOX_Y, MSG_BOX_W, MSG_BOX_H, 6, skinRgb(255, 43, 214));
    c->setFont(&fonts::Font0);
    c->setTextDatum(middle_center);
    c->setTextColor(skinRgb(255, 255, 255));
    c->drawString(msg, SCREEN_W / 2, MSG_BOX_Y + 15);
    c->setTextColor(skinRgb(0, 229, 255));
    c->drawString("6: files   A: anims   2: EQ", SCREEN_W / 2, MSG_BOX_Y + 31);
}

void driveDraw(LovyanGFX* d, const SkinState& s) {
    M5Canvas* c = skinCanvas(d);
    if (!c) return;

    // Update smooth speed/position
    float dt = (lastAnimMs == 0) ? 0.0f : (float)(s.nowMs - lastAnimMs) * 0.001f;
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.1f) dt = 0.1f;
    lastAnimMs = s.nowMs;

    static float smoothBass = 0.0f;
    float targetSpeed = s.playing ? 1.0f : 0.0f;
    if (dt > 0.0f) {
        animSpeed += (targetSpeed - animSpeed) * (1.0f - expf(-dt * 4.5f));
        if (!s.playing && animSpeed < 0.005f) animSpeed = 0.0f;
        animPos += dt * animSpeed;
        float tgtBass = s.playing ? s.bass : 0.0f;
        smoothBass += (tgtBass - smoothBass) * (1.0f - expf(-dt * 10.0f));
    }

    // Background sky & ground
    c->fillRect(0, 0, SCREEN_W, HORIZON_Y, skinRgb(24, 6, 48));
    for (int y = STATUS_H; y < HORIZON_Y; y += 6) {
        c->drawFastHLine(0, y, SCREEN_W, skinRgb(30 + y / 3, 8, 60 + y / 2));
    }
    sun(c, smoothBass);
    mountains(c);
    sonoraAudioPump();
    c->fillRect(0, HORIZON_Y, SCREEN_W, BOT_Y - HORIZON_Y, skinRgb(14, 4, 30));

    // Scrolling grid (clipped to scene area y 40..118)
    c->setClipRect(0, SCENE_TOP, SCREEN_W, SCENE_BOT - SCENE_TOP + 1);
    uint16_t gridC = skinRgb(150, 30, 200);
    float scroll = fmodf(animPos * 0.9f, 1.0f);
    for (int i = 0; i < 9; i++) {
        float z = ((float)i + scroll) / 9.0f;
        int y = (int)gridY(z, HORIZON_Y);
        if (y <= SCENE_BOT) c->drawFastHLine(0, y, SCREEN_W, gridC);
    }
    for (int i = -8; i <= 8; i++) c->drawLine(120, HORIZON_Y, 120 + i * 40, SCENE_BOT, gridC);

    // Road
    c->fillTriangle(120 - 6, HORIZON_Y, 120 + 6, HORIZON_Y, 120 - 70, SCENE_BOT, skinRgb(18, 14, 34));
    c->fillTriangle(120 + 6, HORIZON_Y, 120 + 70, SCENE_BOT, 120 - 70, SCENE_BOT, skinRgb(18, 14, 34));
    c->drawLine(120 - 6, HORIZON_Y, 120 - 70, SCENE_BOT, skinRgb(0, 229, 255));
    c->drawLine(120 + 6, HORIZON_Y, 120 + 70, SCENE_BOT, skinRgb(0, 229, 255));
    for (int i = 0; i < 6; i++) {
        float z = ((float)i + scroll) / 6.0f, z2 = z + 0.07f;
        int y1 = (int)gridY(z, HORIZON_Y), y2 = (int)gridY(z2, HORIZON_Y);
        if (y2 <= SCENE_BOT) c->drawLine(120, y1, 120, y2, skinRgb(255, 220, 40));
    }

    // Palms rushing past, alternating sides
    for (int i = 0; i < 8; i++) {
        float z = fmodf((float)i / 8.0f + scroll / 8.0f, 1.0f);
        int y = (int)gridY(z, HORIZON_Y);
        float sc = 0.15f + z * 1.15f;
        int off = 10 + (int)(z * 105);
        palm(c, (i & 1) ? 120 + off : 120 - off, y, sc);
    }

    // Car strictly inside y 40..118
    float steer = sinf(animPos * 0.55f);
    float vel = cosf(animPos * 0.55f) * 0.55f * CAR_STEER_AMP * animSpeed;
    int wheelPhase = (int)(animPos * 20.0f);
    bool blink = fabsf(vel) > 8.0f && ((s.nowMs / 250) & 1);
    car(c, 120 + (int)(CAR_STEER_AMP * steer), CAR_BASE_Y, steer * -3.0f, blink, smoothBass, wheelPhase);
    c->clearClipRect();

    // Overlays
    drawStatusBar(c, s);
    drawTitleAndArtist(c, s);
    drawBottomBar(c, s);

    if (s.statusMsg && s.statusMsg[0]) drawStatusOverlay(c, s.statusMsg);
    else if (!s.playing) {
        c->fillRoundRect(108, 44, 24, 18, 4, skinRgb(10, 4, 22));
        c->drawRoundRect(108, 44, 24, 18, 4, skinRgb(255, 220, 40));
        c->fillRect(115, 48, 3, 10, skinRgb(255, 220, 40));
        c->fillRect(122, 48, 3, 10, skinRgb(255, 220, 40));
    }
    if (s.sleepRemSec > 0) skinDrawSleepOverlay(c, s.sleepRemSec);
    skinDrawPlayPauseOverlay(c, s.playing, skinRgb(0, 229, 255), false);
    if (s.volPopup) drawVolumePopup(c, s.volumePct);
    else if (s.popupMsg && s.popupMsg[0]) {
        c->fillRoundRect(VOL_POP_X - 18, VOL_POP_Y, VOL_POP_W + 36, 22, 5, skinRgb(10, 4, 22));
        c->drawRoundRect(VOL_POP_X - 18, VOL_POP_Y, VOL_POP_W + 36, 22, 5, skinRgb(255, 43, 214));
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(255, 255, 255));
        c->drawString(s.popupMsg, SCREEN_W / 2, VOL_POP_Y + 11);
    }

    skinPush(d);
}
