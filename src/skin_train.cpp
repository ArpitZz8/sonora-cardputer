// Bullet Train with Day & Night sky:
// White aerodynamic Shinkansen-style 3-car train with long pointed nose,
// dark curved cockpit window, blue stripe, lit windows, hidden wheels,
// overhead catenary wire & poles, parallax mountains, speed lines, tunnel ridge,
// and time-of-day sky (06-08 sunrise, 08-17 day, 17-19 sunset, 19-06 night).
#include "skins.h"
#include "skin_math.h"
#include <math.h>

static const int W = 240, H = 135;
static const int WIRE_Y  = 72;
static const int TRACK_Y = 104;
static const int CAR_TOP = 83, CAR_H = 18;

enum TodPhase { TOD_NIGHT, TOD_SUNRISE, TOD_DAY, TOD_SUNSET };

static uint16_t lerpRgb(uint8_t r0, uint8_t g0, uint8_t b0, uint8_t r1, uint8_t g1, uint8_t b1, float t) {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return skinRgb((uint8_t)(r0 + (r1 - r0) * t),
                   (uint8_t)(g0 + (g1 - g0) * t),
                   (uint8_t)(b0 + (b1 - b0) * t));
}

static TodPhase getTodPhase(const SkinState& s, float& hOut) {
    if (!s.dayNight) { hOut = 22.0f; return TOD_NIGHT; }
    float h = (float)s.hour24 + (float)s.minute / 60.0f;
    hOut = h;
    if (h >= 6.0f && h < 8.0f)   return TOD_SUNRISE;
    if (h >= 8.0f && h < 17.0f)  return TOD_DAY;
    if (h >= 17.0f && h < 19.0f) return TOD_SUNSET;
    return TOD_NIGHT;
}

static void drawSkyAndCelestials(M5Canvas* c, TodPhase tod, float hourF, float animSec) {
    uint8_t tr, tg, tb, br, bg, bb;
    if (tod == TOD_SUNRISE) {
        tr = 28; tg = 32; tb = 88;
        br = 250; bg = 148; bb = 92;
    } else if (tod == TOD_DAY) {
        tr = 46; tg = 128; tb = 224;
        br = 152; bg = 212; bb = 252;
    } else if (tod == TOD_SUNSET) {
        tr = 44; tg = 24; tb = 84;
        br = 242; bg = 112; bb = 72;
    } else {
        tr = 6; tg = 10; tb = 28;
        br = 16; bg = 22; bb = 56;
    }

    for (int y = 0; y < TRACK_Y; y += 2) {
        float t = (float)y / (float)TRACK_Y;
        uint16_t col = lerpRgb(tr, tg, tb, br, bg, bb, t);
        c->fillRect(0, y, W, 2, col);
    }

    if (tod == TOD_NIGHT) {
        static const uint8_t sx[] = { 18, 44, 76, 102, 134, 158, 174, 62, 122, 148, 212, 90 };
        static const uint8_t sy[] = { 12, 28,  9,  22,  14,  30,  10, 42,  36,  46,  18, 52 };
        for (int i = 0; i < 12; i++) {
            uint16_t col = (i & 1) ? skinRgb(160, 175, 220) : skinRgb(230, 240, 255);
            c->drawPixel(sx[i], sy[i], col);
        }
        // Moon arcs from right-to-left across 19:00..06:00 (11h)
        float nightProg = (hourF >= 19.0f) ? (hourF - 19.0f) / 11.0f : (hourF + 5.0f) / 11.0f;
        if (nightProg < 0.0f) nightProg = 0.0f;
        if (nightProg > 1.0f) nightProg = 1.0f;
        int mx = 216 - (int)(nightProg * 150.0f);
        int my = 52 - (int)(32.0f * sinf(nightProg * (float)M_PI));
        c->fillCircle(mx, my, 18, skinRgb(24, 28, 64));
        c->fillCircle(mx, my, 13, skinRgb(44, 48, 94));
        c->fillCircle(mx, my, 10, skinRgb(238, 238, 214));
        c->fillCircle(mx - 3, my - 2, 2, skinRgb(205, 205, 180));
        c->fillCircle(mx + 3, my + 3, 2, skinRgb(205, 205, 180));
    } else {
        // Sun arcs across 06:00..19:00 (13h)
        float dayProg = (hourF - 6.0f) / 13.0f;
        if (dayProg < 0.0f) dayProg = 0.0f;
        if (dayProg > 1.0f) dayProg = 1.0f;
        int sunX = 220 - (int)(dayProg * 150.0f);
        int sunY = 64 - (int)(44.0f * sinf(dayProg * (float)M_PI));
        uint16_t haloCol = (tod == TOD_DAY) ? skinRgb(255, 244, 180) : skinRgb(255, 180, 100);
        uint16_t sunCol  = (tod == TOD_DAY) ? skinRgb(255, 250, 215) : skinRgb(255, 205, 110);
        c->fillCircle(sunX, sunY, 15, haloCol);
        c->fillCircle(sunX, sunY, 10, sunCol);

        // Soft drifting clouds during day/sunrise/sunset
        if (tod == TOD_DAY) {
            for (int ci = 0; ci < 3; ci++) {
                int cx = ((W + 50) - (int)fmodf(animSec * (8.0f + ci * 3.0f) + ci * 88.0f, (float)(W + 80)));
                int cy = 20 + ci * 13;
                uint16_t cc = skinRgb(242, 248, 255);
                c->fillRoundRect(cx, cy, 26, 7, 3, cc);
                c->fillCircle(cx + 8, cy, 5, cc);
                c->fillCircle(cx + 16, cy + 1, 4, cc);
            }
        }
    }
}

static void drawMountainLayer(M5Canvas* c, float offset, int baseH, float amp1, float amp2, uint16_t fillCol, uint16_t ridgeCol) {
    for (int x = 0; x < W; x++) {
        float px = (float)x + offset;
        float h = (float)baseH + amp1 * sinf(px * 0.032f) + amp2 * sinf(px * 0.079f + 1.4f);
        int y = TRACK_Y - (int)h;
        if (y < 24) y = 24;
        if (y < TRACK_Y) {
            c->drawFastVLine(x, y, TRACK_Y - y, fillCol);
            c->drawPixel(x, y, ridgeCol);
        }
    }
}

static void drawBulletTrain(M5Canvas* c, float flashX, TodPhase tod) {
    const uint16_t bodyCol   = (tod == TOD_DAY) ? skinRgb(245, 248, 255) : skinRgb(218, 224, 242);
    const uint16_t bellyCol  = (tod == TOD_DAY) ? skinRgb(185, 195, 215) : skinRgb(120, 130, 160);
    const uint16_t stripeCol = skinRgb(22, 96, 215);
    const uint16_t winCol    = (tod == TOD_DAY) ? skinRgb(75, 120, 165) : skinRgb(255, 224, 105);
    const uint16_t glassCol  = skinRgb(16, 24, 46);
    const uint16_t skirtCol  = skinRgb(42, 48, 68);
    const uint16_t flashCol  = (tod == TOD_NIGHT) ? skinRgb(220, 245, 255)
                             : (tod == TOD_DAY)   ? skinRgb(255, 255, 255)
                                                  : skinRgb(255, 225, 160);

    // 2 passenger cars + 1 aerodynamic nose car (total x=16..226)
    const int carW = 58, gap = 3;
    const int x0 = 16;

    // Overhead catenary pantograph on middle car
    int pantoX = x0 + carW + gap + 28;
    c->drawLine(pantoX - 6, CAR_TOP, pantoX, WIRE_Y + 5, skinRgb(150, 160, 190));
    c->drawLine(pantoX, WIRE_Y + 5, pantoX - 4, WIRE_Y, skinRgb(180, 195, 225));
    c->drawFastHLine(pantoX - 9, WIRE_Y, 10, skinRgb(210, 220, 245));

    // Helper for sweeping diagonal light flash clipped to a horizontal span
    auto applyFlash = [&](int sx, int sw) {
        if (flashX <= -30.0f) return;
        for (int dy = 0; dy < CAR_H; dy++) {
            int fx = (int)flashX - dy;
            int xs = fx, xe = fx + 7;
            if (xe < sx || xs >= sx + sw) continue;
            if (xs < sx) xs = sx;
            if (xe >= sx + sw) xe = sx + sw - 1;
            if (xe >= xs) c->drawFastHLine(xs, CAR_TOP + dy, xe - xs + 1, flashCol);
        }
    };

    // Rear & middle passenger cars
    for (int car = 0; car < 2; car++) {
        int cx = x0 + car * (carW + gap);
        c->fillRoundRect(cx, CAR_TOP, carW, CAR_H - 3, 2, bodyCol);
        c->fillRect(cx, CAR_TOP + CAR_H - 5, carW, 4, skirtCol);   // hidden/skirted wheels
        c->fillRect(cx, CAR_TOP + 10, carW, 2, stripeCol);          // blue stripe
        c->drawFastHLine(cx, CAR_TOP + CAR_H - 6, carW, bellyCol);
        applyFlash(cx, carW);
        for (int w = 0; w < 6; w++) {
            c->fillRect(cx + 5 + w * 9, CAR_TOP + 4, 6, 4, winCol);
        }
        // Flexible gangway bellows between cars
        c->fillRect(cx + carW, CAR_TOP + 2, gap, CAR_H - 5, skinRgb(65, 72, 96));
    }

    // Front aerodynamic nose car (long pointed Shinkansen nose)
    int nx = x0 + 2 * (carW + gap);
    int bodyLen = 46;
    int noseLen = 28;
    c->fillRect(nx, CAR_TOP, bodyLen, CAR_H - 3, bodyCol);
    // Tapered nose profile
    for (int dx = 0; dx < noseLen; dx++) {
        float t = (float)dx / (float)noseLen;
        int topOff = (int)(t * t * 11.0f);
        int hCol = (CAR_H - 3) - topOff;
        if (hCol > 1) c->drawFastVLine(nx + bodyLen + dx, CAR_TOP + topOff, hCol, bodyCol);
    }
    // Skirted underbody + blue stripe extending into nose
    c->fillRect(nx, CAR_TOP + CAR_H - 5, bodyLen + noseLen - 4, 4, skirtCol);
    c->fillRect(nx, CAR_TOP + 10, bodyLen + 14, 2, stripeCol);
    applyFlash(nx, bodyLen + noseLen);

    // Passenger windows on nose car
    for (int w = 0; w < 4; w++) {
        c->fillRect(nx + 5 + w * 9, CAR_TOP + 4, 6, 4, winCol);
    }
    // Dark curved cockpit window + specular reflection
    c->fillTriangle(nx + bodyLen - 4, CAR_TOP + 2,
                    nx + bodyLen + 10, CAR_TOP + 5,
                    nx + bodyLen - 4, CAR_TOP + 7, glassCol);
    c->drawLine(nx + bodyLen - 2, CAR_TOP + 3, nx + bodyLen + 6, CAR_TOP + 5, skinRgb(120, 210, 255));
    // Headlight at tip
    c->fillRect(nx + bodyLen + noseLen - 5, CAR_TOP + 11, 4, 2, skinRgb(255, 248, 200));
}

static void drawNearRidgeSweep(M5Canvas* c, float sweepProgress, TodPhase tod) {
    int centerX = (int)((W + 50) - sweepProgress * (W + 170));
    const int halfW = 68;
    const int peakH = 54;
    uint16_t darkHill = (tod == TOD_DAY) ? skinRgb(26, 46, 74) : skinRgb(8, 10, 22);
    uint16_t ridgeCol = (tod == TOD_DAY) ? skinRgb(90, 145, 190) : skinRgb(150, 175, 230);

    for (int dx = -halfW; dx <= halfW; dx++) {
        int x = centerX + dx;
        if (x < 0 || x >= W) continue;
        float t = (float)dx / (float)halfW;
        float shape = cosf(t * (float)M_PI * 0.5f);
        int h = (int)(peakH * shape * shape + 6.0f * sinf(dx * 0.14f));
        int topY = (TRACK_Y + 6) - h;
        if (topY < 38) topY = 38;
        c->drawFastVLine(x, topY, (TRACK_Y + 12) - topY, darkHill);
        c->drawPixel(x, topY, ridgeCol);
    }
}

void trainDraw(LovyanGFX* d, const SkinState& s) {
    M5Canvas* c = skinCanvas(d);
    if (!c) return;

    static float animSec = 0.0f;
    static float trainSpeed = 0.0f;
    static uint32_t lastMs = 0;
    float dt = (lastMs == 0) ? 0.0f : (float)(s.nowMs - lastMs) * 0.001f;
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.1f) dt = 0.1f;
    lastMs = s.nowMs;
    if (!s.playing) {
        trainSpeed = 0.0f;
    } else if (dt > 0.0f) {
        trainSpeed += (1.0f - trainSpeed) * (dt * 6.0f > 1.0f ? 1.0f : dt * 6.0f);
        animSec += dt * trainSpeed;
    }

    float hourF = 22.0f;
    TodPhase tod = getTodPhase(s, hourF);
    drawSkyAndCelestials(c, tod, hourF, animSec);

    // Slow parallax mountains
    if (tod == TOD_DAY) {
        drawMountainLayer(c, animSec * 10.0f, 34, 14.0f, 5.0f, skinRgb(72, 114, 156), skinRgb(105, 152, 194));
        drawMountainLayer(c, animSec * 24.0f, 22, 10.0f, 4.0f, skinRgb(48, 86, 122), skinRgb(76, 120, 158));
    } else if (tod == TOD_SUNRISE || tod == TOD_SUNSET) {
        drawMountainLayer(c, animSec * 10.0f, 34, 14.0f, 5.0f, skinRgb(58, 34, 68), skinRgb(145, 86, 98));
        drawMountainLayer(c, animSec * 24.0f, 22, 10.0f, 4.0f, skinRgb(34, 22, 52), skinRgb(96, 56, 84));
    } else {
        drawMountainLayer(c, animSec * 10.0f, 34, 14.0f, 5.0f, skinRgb(16, 20, 44), skinRgb(36, 44, 82));
        drawMountainLayer(c, animSec * 24.0f, 22, 10.0f, 4.0f, skinRgb(10, 12, 30), skinRgb(24, 30, 62));
    }

    // Overhead catenary power line + fast scrolling poles
    uint16_t wireCol = (tod == TOD_DAY) ? skinRgb(55, 75, 105) : skinRgb(95, 115, 155);
    uint16_t poleCol = (tod == TOD_DAY) ? skinRgb(75, 92, 120) : skinRgb(60, 70, 100);
    c->drawFastHLine(0, WIRE_Y, W, wireCol);
    const int poleSpacing = 72;
    int poleOff = ((int)(animSec * 125.0f)) % poleSpacing;
    for (int px = W - poleOff; px >= -10; px -= poleSpacing) {
        c->drawFastVLine(px, WIRE_Y - 2, TRACK_Y - (WIRE_Y - 2), poleCol);
        c->drawFastHLine(px - 4, WIRE_Y, 8, poleCol);
    }

    sonoraAudioPump();

    // Diagonal light flash every ~3 seconds
    float flashCycle = fmodf(animSec, 3.0f);
    float flashX = (flashCycle < 0.9f) ? (-20.0f + (flashCycle / 0.9f) * 290.0f) : -100.0f;

    drawBulletTrain(c, flashX, tod);

    // Short horizontal speed lines when moving
    if (s.playing) {
        uint16_t spCol = (tod == TOD_DAY) ? skinRgb(225, 240, 255) : skinRgb(130, 175, 235);
        for (int i = 0; i < 6; i++) {
            int sx = W - (((int)(animSec * 210.0f) + i * 47) % (W + 30));
            int sy = 76 + (i % 4) * 7;
            if (sy < CAR_TOP || sy > TRACK_Y - 2) c->drawFastHLine(sx, sy, 10 + (i & 3) * 4, spCol);
        }
    }

    // Fast moving rails & sleepers
    c->fillRect(0, TRACK_Y, W, H - TRACK_Y, (tod == TOD_DAY) ? skinRgb(42, 48, 62) : skinRgb(8, 8, 18));
    c->drawFastHLine(0, TRACK_Y, W, (tod == TOD_DAY) ? skinRgb(180, 195, 215) : skinRgb(110, 125, 165));
    c->drawFastHLine(0, TRACK_Y + 2, W, (tod == TOD_DAY) ? skinRgb(95, 108, 130) : skinRgb(50, 58, 90));
    int tieOff = ((int)(animSec * 150.0f)) % 10;
    for (int x = -tieOff; x < W; x += 10) {
        c->fillRect(x, TRACK_Y + 3, 4, 3, (tod == TOD_DAY) ? skinRgb(75, 82, 98) : skinRgb(36, 40, 66));
    }

    // Near mountain / tunnel sweep every ~13s
    float sweepCycle = fmodf(animSec, 13.0f);
    if (sweepCycle >= 9.6f) {
        drawNearRidgeSweep(c, (sweepCycle - 9.6f) / 3.4f, tod);
    }

#if SONORA_ENABLE_WEATHER
    if (s.trainScene == 1) {
        uint16_t rainCol = skinRgb(140, 185, 235);
        for (int i = 0; i < 24; i++) {
            int rx = ((i * 37 + (int)(animSec * 140.0f)) % (W + 16)) - 8;
            int ry = (i * 23 + (int)(animSec * 220.0f)) % (H - 12);
            c->drawLine(rx, ry, rx - 3, ry + 6, rainCol);
        }
    } else if (s.trainScene == 2) {
        uint16_t snowCol = skinRgb(235, 245, 255);
        for (int i = 0; i < 22; i++) {
            int sway = (int)(4.0f * sinf(animSec * 1.8f + i));
            int sx = ((i * 29 + (int)(animSec * 22.0f) + sway) % W + W) % W;
            int sy = (i * 19 + (int)(animSec * (24.0f + (i % 3) * 8.0f))) % (H - 8);
            if ((i % 4) == 0) c->fillCircle(sx, sy, 1, snowCol);
            else c->drawPixel(sx, sy, snowCol);
        }
    }
#endif

    // HUD: Title & Artist top-left, Volume & Play/Pause top-right
    const int textMaxW = 148;
    uint16_t titleCol = (tod == TOD_DAY) ? skinRgb(15, 24, 52) : skinRgb(235, 240, 255);
    uint16_t artCol   = (tod == TOD_DAY) ? skinRgb(30, 52, 96) : skinRgb(165, 185, 225);
    c->setFont(&fonts::lgfxJapanGothic_16);
    skinDrawScrollTitle(c, (s.title && s.title[0]) ? s.title : "SONORA", 4, 2, textMaxW, 17, s.nowMs, titleCol, false);

    const char* artistRaw = (s.artist && s.artist[0]) ? s.artist
                          : ((s.folder && s.folder[0]) ? s.folder : "--");
    char arBuf[64];
    strncpy(arBuf, artistRaw, sizeof(arBuf) - 1);
    arBuf[sizeof(arBuf) - 1] = '\0';
    c->setFont(&fonts::lgfxJapanGothic_12);
    skinTrimUtf8(c, arBuf, textMaxW, true);
    c->setTextDatum(top_left);
    c->setTextColor(artCol);
    c->drawString(arBuf, 4, 19);

    c->setFont(&fonts::Font0);
    c->setTextDatum(top_right);
    c->setTextColor(titleCol);
    char vol[12];
    snprintf(vol, sizeof vol, "V%d%%", s.volumePct);
    c->drawString(vol, 190, 4);

    // Bottom progress bar + elapsed/total + badges
    c->fillRect(0, H - 7, W, 7, skinRgb(8, 8, 18));
    c->fillRect(4, H - 5, W - 8, 3, skinRgb(28, 30, 52));
    int progW = (int)(clamp01(s.progress) * (W - 8));
    if (progW > 0) c->fillRect(4, H - 5, progW, 3, skinRgb(255, 222, 95));

    c->setFont(&fonts::Font0);
    char tbuf[20], el[10], tot[10];
    fmtTime(el, sizeof el, s.elapsedMs);
    if (s.totalMs > 0) fmtTime(tot, sizeof tot, s.totalMs);
    else snprintf(tot, sizeof tot, "--:--");
    snprintf(tbuf, sizeof tbuf, "%s/%s", el, tot);
    c->setTextDatum(bottom_left);
    c->setTextColor(skinRgb(220, 230, 255));
    c->drawString(tbuf, 4, H - 9);

    int ix = 76;
    if (s.lofi > 0) {
        char lb[4]; snprintf(lb, sizeof lb, "L%d", (int)s.lofi);
        c->fillRoundRect(ix, H - 18, 16, 9, 2, skinRgb(255, 43, 214));
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(255, 255, 255));
        c->drawString(lb, ix + 8, H - 14);
        ix += 18;
    }
    if (s.bassLevel > 0) {
        char bb[4]; snprintf(bb, sizeof bb, "B%d", (int)s.bassLevel);
        c->fillRoundRect(ix, H - 18, 16, 9, 2, skinRgb(0, 229, 255));
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(8, 10, 22));
        c->drawString(bb, ix + 8, H - 14);
    }
    {
        static const char* pmTags[4] = { "LP", "SH", "CT", "CS" };
        const char* pm = pmTags[s.playMode < 4 ? s.playMode : 0];
        uint16_t pmCol = (s.playMode == 0) ? skinRgb(255, 43, 214) : skinRgb(0, 229, 255);
        c->fillRoundRect(W - 20, H - 18, 16, 9, 2, pmCol);
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(8, 10, 22));
        c->drawString(pm, W - 12, H - 14);
    }
    if (s.sleepRemSec > 0) skinDrawSleepOverlay(c, s.sleepRemSec);
    if (s.statusMsg && s.statusMsg[0]) {
        c->fillRoundRect(30, 52, 180, 26, 5, skinRgb(10, 10, 26));
        c->drawRoundRect(30, 52, 180, 26, 5, skinRgb(255, 222, 95));
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(255, 255, 255));
        c->drawString(s.statusMsg, W / 2, 65);
    } else if (!s.playing) {
        c->fillRoundRect(108, 44, 24, 18, 4, skinRgb(10, 10, 26));
        c->drawRoundRect(108, 44, 24, 18, 4, skinRgb(255, 220, 40));
        c->fillRect(115, 48, 3, 10, skinRgb(255, 220, 40));
        c->fillRect(122, 48, 3, 10, skinRgb(255, 220, 40));
    }
    if (s.popupMsg && s.popupMsg[0]) {
        c->fillRoundRect(40, 54, 160, 22, 5, skinRgb(10, 10, 26));
        c->drawRoundRect(40, 54, 160, 22, 5, skinRgb(255, 222, 95));
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(255, 255, 255));
        c->drawString(s.popupMsg, W / 2, 65);
    }
    skinDrawPlayPauseOverlay(c, s.playing, skinRgb(0, 229, 255), false);
    skinPush(d);
}
