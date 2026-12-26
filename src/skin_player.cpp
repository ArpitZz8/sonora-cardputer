// Player theme: large cover art (or music-note placeholder) on left,
// scrolling title + artist + album on right, elapsed/total + progress + volume +
// battery + play/pause + mode/bass/lofi badges at bottom. No bar graph or record.
#include "skins.h"
#include "skin_math.h"
#include <string.h>

static const int W = 240, H = 135;
static const int ART_X = 6, ART_Y = 8, ART_SZ = 86;
static const int INFO_X = 98, INFO_W = W - INFO_X - 6;

static void drawMusicNoteArt(M5Canvas* c, int x, int y, int sz) {
    c->fillRoundRect(x, y, sz, sz, 6, skinRgb(18, 14, 38));
    c->drawRoundRect(x, y, sz, sz, 6, skinRgb(65, 45, 110));
    int cx = x + sz / 2;
    int cy = y + sz / 2 + 2;
    uint16_t col = skinRgb(0, 229, 255);
    c->fillCircle(cx - 11, cy + 12, 7, col);
    c->fillCircle(cx + 11, cy + 8, 7, col);
    c->fillRect(cx - 6, cy - 16, 3, 28, col);
    c->fillRect(cx + 16, cy - 20, 3, 28, col);
    c->fillRect(cx - 6, cy - 18, 25, 5, col);
}

static void drawBatteryMini(M5Canvas* c, int x, int y, int pct, bool plugged) {
    uint16_t frame = plugged ? skinRgb(120, 255, 160) : skinRgb(180, 190, 225);
    c->drawRect(x, y, 18, 8, frame);
    c->fillRect(x + 18, y + 2, 2, 4, frame);
    int p = pct < 0 ? 0 : (pct > 100 ? 100 : pct);
    int fillW = (p * 14) / 100;
    if (fillW > 0) {
        uint16_t fc = (p <= 20 && !plugged) ? skinRgb(255, 70, 70)
                    : (plugged ? skinRgb(90, 255, 140) : skinRgb(0, 229, 255));
        c->fillRect(x + 2, y + 2, fillW, 4, fc);
    }
}

void playerDraw(LovyanGFX* d, const SkinState& s) {
    M5Canvas* c = skinCanvas(d);
    if (!c) return;

    c->fillScreen(skinRgb(10, 8, 22));

    // Left: cover art or clean music-note placeholder
    if (s.coverThumb) {
        s.coverThumb->pushSprite(c, ART_X, ART_Y);
        c->drawRoundRect(ART_X, ART_Y, ART_SZ, ART_SZ, 4, skinRgb(75, 50, 125));
    } else {
        drawMusicNoteArt(c, ART_X, ART_Y, ART_SZ);
    }

    // Top-right status row: track index (left), volume + battery (right)
    c->setFont(&fonts::Font0);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(150, 165, 205));
    char trk[16];
    if (s.trackTotal > 0 && s.trackNum > 0) snprintf(trk, sizeof trk, "%d/%d", s.trackNum, s.trackTotal);
    else snprintf(trk, sizeof trk, "--/--");
    c->drawString(trk, INFO_X, 7);

    char vol[10];
    snprintf(vol, sizeof vol, "V%d%%", s.volumePct);
    c->setTextDatum(top_right);
    c->setTextColor(skinRgb(210, 220, 255));
    c->drawString(vol, W - 28, 7);
    drawBatteryMini(c, W - 24, 7, s.batteryPct, s.pluggedIn);

    // Right: Title (scrolls if long), Artist, Album
    c->setFont(&fonts::lgfxJapanGothic_16);
    skinDrawScrollTitle(c, (s.title && s.title[0]) ? s.title : "SONORA", INFO_X, 22, INFO_W, 18, s.nowMs, skinRgb(255, 255, 255), false);

    const char* artistRaw = (s.artist && s.artist[0]) ? s.artist
                          : ((s.folder && s.folder[0]) ? s.folder : "--");
    char buf[64];
    strncpy(buf, artistRaw, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    c->setFont(&fonts::lgfxJapanGothic_12);
    skinTrimUtf8(c, buf, INFO_W, true);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(0, 229, 255));
    c->drawString(buf, INFO_X, 43);

    if (s.album && s.album[0]) {
        strncpy(buf, s.album, sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = '\0';
        skinTrimUtf8(c, buf, INFO_W, true);
        c->setTextColor(skinRgb(160, 155, 195));
        c->drawString(buf, INFO_X, 59);
    }

    // Play mode + Bass + Lo-Fi badges
    int bx = INFO_X;
    int by = 78;

    c->setFont(&fonts::Font0);
    static const char* pmTags[4] = { "LP", "SH", "CT", "CS" };
    const char* pm = pmTags[s.playMode < 4 ? s.playMode : 0];
    uint16_t pmCol = (s.playMode == 0) ? skinRgb(255, 43, 214) : skinRgb(0, 229, 255);
    c->fillRoundRect(bx, by, 18, 9, 2, pmCol);
    c->setTextDatum(middle_center);
    c->setTextColor(skinRgb(10, 14, 30));
    c->drawString(pm, bx + 9, by + 4);
    bx += 22;

    if (s.bassLevel > 0) {
        char bb[4]; snprintf(bb, sizeof bb, "B%d", (int)s.bassLevel);
        c->fillRoundRect(bx, by, 18, 9, 2, skinRgb(0, 229, 255));
        c->setTextColor(skinRgb(10, 14, 30));
        c->drawString(bb, bx + 9, by + 4);
        bx += 22;
    }
    if (s.lofi > 0) {
        char lb[4]; snprintf(lb, sizeof lb, "L%d", (int)s.lofi);
        c->fillRoundRect(bx, by, 18, 9, 2, skinRgb(255, 43, 214));
        c->setTextColor(skinRgb(255, 255, 255));
        c->drawString(lb, bx + 9, by + 4);
    }

    // Bottom: elapsed / total time + progress bar
    c->fillRect(0, 100, W, 35, skinRgb(14, 10, 30));
    c->drawFastHLine(0, 100, W, skinRgb(50, 26, 85));

    char el[12], tot[12];
    fmtTime(el, sizeof el, s.elapsedMs);
    if (s.totalMs > 0) fmtTime(tot, sizeof tot, s.totalMs);
    else snprintf(tot, sizeof tot, "--:--");

    c->setFont(&fonts::Font0);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(220, 225, 255));
    c->drawString(el, 8, 105);
    c->setTextDatum(top_right);
    c->drawString(tot, W - 8, 105);

    const int px = 8, py = 118, pw = W - 16, ph = 7;
    c->fillRoundRect(px, py, pw, ph, 2, skinRgb(30, 18, 56));
    c->drawRoundRect(px, py, pw, ph, 2, skinRgb(85, 45, 130));
    int fw = (int)(clamp01(s.progress) * (pw - 2));
    if (fw > 0) c->fillRect(px + 1, py + 1, fw, ph - 2, skinRgb(255, 43, 214));
    if (s.abA >= 0.0f) {
        int ax = px + 1 + (int)(clamp01(s.abA) * (pw - 3));
        c->drawFastVLine(ax, py - 2, ph + 4, skinRgb(0, 229, 255));
    }
    if (s.abB >= 0.0f) {
        int bxPos = px + 1 + (int)(clamp01(s.abB) * (pw - 3));
        c->drawFastVLine(bxPos, py - 2, ph + 4, skinRgb(255, 220, 40));
    }

    if (s.statusMsg && s.statusMsg[0]) {
        c->fillRoundRect(26, 48, 188, 28, 5, skinRgb(12, 6, 26));
        c->drawRoundRect(26, 48, 188, 28, 5, skinRgb(255, 43, 214));
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(255, 255, 255));
        c->drawString(s.statusMsg, W / 2, 62);
    }
    if (s.sleepRemSec > 0) skinDrawSleepOverlay(c, s.sleepRemSec);
    skinDrawPlayPauseOverlay(c, s.playing, skinRgb(0, 229, 255), true);
    if (s.volPopup) {
        c->fillRoundRect(48, 46, 144, 24, 5, skinRgb(10, 4, 22));
        c->drawRoundRect(48, 46, 144, 24, 5, skinRgb(0, 229, 255));
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(255, 255, 255));
        char vbuf[16];
        snprintf(vbuf, sizeof vbuf, "VOLUME %d%%", s.volumePct);
        c->drawString(vbuf, W / 2, 58);
    } else if (s.popupMsg && s.popupMsg[0]) {
        c->fillRoundRect(36, 46, 168, 24, 5, skinRgb(10, 4, 22));
        c->drawRoundRect(36, 46, 168, 24, 5, skinRgb(255, 43, 214));
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(255, 255, 255));
        c->drawString(s.popupMsg, W / 2, 58);
    }

    skinPush(d);
}
