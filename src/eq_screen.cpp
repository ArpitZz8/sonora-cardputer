#include "eq_screen.h"
#include "skin_math.h"
#include <math.h>

bool eqDraw(LovyanGFX* d, const int8_t g[DSP_BANDS], const float bandLevels[DSP_BANDS],
            int sel, const char* preset, float headroomDb,
            const char* bassName, int saveSlot, const char* notice) {
    M5Canvas* c = skinCanvas(d);
    if (!c) return false;
    const int W = 240, H = 135;
    const int top = 30, bot = 96, mid = (top + bot) / 2;      // 33 px each way over 12 dB
    const float pxPerDb = (bot - top) / 2.0f / DSP_GAIN_MAX;
    static const char* names[DSP_BANDS] = {
        "31", "62", "125", "250", "500", "1k", "2k", "4k", "8k", "16k"
    };

    static float dispY[DSP_BANDS];
    static float glow[DSP_BANDS] = {};
    static bool init = false;

    const int colW = W / DSP_BANDS;
    if (!init) {
        for (int i = 0; i < DSP_BANDS; i++) dispY[i] = (float)mid - (float)g[i] * pxPerDb;
        init = true;
    }

    // Glide dots toward target EQ positions & update fast-fading frequency glow
    int dotX[DSP_BANDS], dotY[DSP_BANDS];
    for (int i = 0; i < DSP_BANDS; i++) {
        float tgtY = (float)mid - (float)g[i] * pxPerDb;
        dispY[i] += (tgtY - dispY[i]) * 0.35f;
        if (fabsf(tgtY - dispY[i]) < 0.25f) dispY[i] = tgtY;
        dotX[i] = colW * i + colW / 2;
        dotY[i] = (int)lrintf(dispY[i]);

        float lvl = bandLevels ? clamp01(bandLevels[i]) : 0.0f;
        glow[i] *= 0.76f;   // fade quickly
        if (lvl > glow[i]) glow[i] = lvl;
    }

    c->fillScreen(skinRgb(14, 10, 28));
    c->setFont(&fonts::FreeSansBold9pt7b);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(255, 43, 214));
    c->drawString("EQ", 6, 3);
    c->setTextDatum(top_right);
    c->setTextColor(skinRgb(0, 229, 255));
    c->drawString(preset, W - 6, 3);

    c->drawFastHLine(4, mid, W - 8, skinRgb(70, 50, 110));

    // Slider tracks, selection box, and labels
    for (int i = 0; i < DSP_BANDS; i++) {
        int cx = dotX[i];
        int ky = dotY[i];
        bool isSel = (i == sel);
        c->fillRoundRect(cx - 2, top, 4, bot - top, 2, skinRgb(40, 30, 70));
        uint16_t fillCol = g[i] >= 0 ? skinRgb(255, 43, 214) : skinRgb(0, 229, 255);
        if (ky < mid) c->fillRect(cx - 2, ky, 4, mid - ky, fillCol);
        else c->fillRect(cx - 2, mid, 4, ky - mid, fillCol);
        if (isSel) c->drawRoundRect(colW * i + 1, top - 6, colW - 2, bot - top + 34, 4, skinRgb(0, 229, 255));

        char v[8];
        snprintf(v, sizeof v, "%+d", (int)g[i]);
        c->setFont(&fonts::Font0);
        c->setTextDatum(top_center);
        c->setTextColor(isSel ? skinRgb(255, 255, 255) : skinRgb(170, 160, 210));
        c->drawString(v, cx, bot + 5);
        c->setTextColor(isSel ? skinRgb(255, 43, 214) : skinRgb(0, 229, 255));
        c->drawString(names[i], cx, bot + 15);
    }

    // Line joining the gliding dots
    for (int i = 0; i < DSP_BANDS - 1; i++) {
        c->drawLine(dotX[i], dotY[i], dotX[i + 1], dotY[i + 1], skinRgb(0, 229, 255));
    }

    // Round dots + reactive frequency glow halos
    for (int i = 0; i < DSP_BANDS; i++) {
        int cx = dotX[i];
        int ky = dotY[i];
        bool isSel = (i == sel);
        float gl = glow[i];
        if (gl > 0.18f) {
            uint8_t rOuter = (uint8_t)(80 + gl * 175);
            uint8_t gOuter = (uint8_t)(160 + gl * 95);
            uint8_t bOuter = 255;
            c->drawCircle(cx, ky, 7, skinRgb(rOuter / 2, gOuter / 2, bOuter / 2));
            c->fillCircle(cx, ky, 5, skinRgb(rOuter, gOuter, bOuter));
        }
        uint16_t dotCol = isSel ? skinRgb(255, 255, 255) : skinRgb(255, 90, 225);
        c->fillCircle(cx, ky, 4, dotCol);
        c->drawCircle(cx, ky, 4, skinRgb(255, 255, 255));
    }

    c->setFont(&fonts::Font0);
    c->setTextDatum(top_left);
    if (notice && notice[0]) {
        c->setTextColor(skinRgb(0, 229, 255));
        c->drawString(notice, 4, H - 9);
    } else {
        c->setTextColor(skinRgb(130, 120, 170));
        char ftr[48];
        snprintf(ftr, sizeof ftr, "W preset  E bass:%s  3 lofi  HoldENT->C%d", bassName ? bassName : "Off", saveSlot + 1);
        c->drawString(ftr, 4, H - 9);
    }
    if (bassName && bassName[0]) {
        char bbuf[20];
        snprintf(bbuf, sizeof bbuf, "Bass:%s", bassName);
        c->setTextDatum(top_left);
        c->setTextColor(skinRgb(255, 190, 90));
        c->drawString(bbuf, 4, 19);
    }
    if (headroomDb < -0.05f) {
        char h[24];
        snprintf(h, sizeof h, "headroom %.1f dB", headroomDb);
        c->setTextDatum(top_right);
        c->setTextColor(skinRgb(130, 120, 170));
        c->drawString(h, W - 4, 19);
    }
    skinSetReveal(240);
    skinPush(d);
    return true;
}
