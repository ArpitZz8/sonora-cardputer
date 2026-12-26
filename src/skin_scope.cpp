// Scope: 20 fps min/max oscilloscope synced to real output delay (~30 ms window, auto-gain, zero-crossing trigger).
#include "skins.h"
#include "skin_math.h"
#include <math.h>

static const int W = 240, H = 135;

void scopeDraw(LovyanGFX* d, const SkinState& s) {
    M5Canvas* c = skinCanvas(d);
    if (!c) return;

    static float envTop[W];
    static float envBot[W];
    static float autoPeak = 4000.0f;
    static bool init = false;
    const float midY = H * 0.5f;

    if (!init) {
        for (int x = 0; x < W; x++) envTop[x] = envBot[x] = midY;
        init = true;
    }

    float colMin[W], colMax[W];
    for (int x = 0; x < W; x++) colMin[x] = colMax[x] = 0.0f;

    const int ringLen = (s.raw && s.rawFrames > 0) ? s.rawFrames : 0;
    const uint32_t fsHalf = (s.sampleRate > 0 ? s.sampleRate : 44100) / 2;
    const int winSamples = (int)((30ULL * fsHalf) / 1000ULL);   // ~30 ms window
    bool silent = !s.playing || ringLen <= winSamples + 64;

    if (!silent) {
        int delaySamp = (int)(((uint64_t)s.outputDelayMs * fsHalf) / 1000ULL);
        if (delaySamp + winSamples + 128 >= ringLen) delaySamp = ringLen - winSamples - 129;
        if (delaySamp < 0) delaySamp = 0;

        // Start of the 30 ms window currently being heard at the DAC/speaker
        int baseIdx = s.rawWriteIdx - delaySamp - winSamples - 64;
        while (baseIdx < 0) baseIdx += ringLen;

        // Align to a rising zero crossing within the first 64 samples
        int trigOff = 0;
        for (int i = 1; i < 64; i++) {
            int i0 = (baseIdx + i - 1) % ringLen;
            int i1 = (baseIdx + i) % ringLen;
            if (s.raw[i0] <= 0 && s.raw[i1] > 0) { trigOff = i; break; }
        }
        int startIdx = (baseIdx + trigOff) % ringLen;

        // Find window peak for gentle auto-gain & silence gate
        int16_t winPeak = 0;
        for (int i = 0; i < winSamples; i++) {
            int16_t v = s.raw[(startIdx + i) % ringLen];
            int16_t av = (v < 0) ? -v : v;
            if (av > winPeak) winPeak = av;
        }

        if (winPeak < 120) {
            silent = true;
        } else {
            float targetPeak = (float)winPeak;
            if (targetPeak > autoPeak) autoPeak += (targetPeak - autoPeak) * 0.35f;
            else                       autoPeak += (targetPeak - autoPeak) * 0.06f;
            if (autoPeak < 1800.0f) autoPeak = 1800.0f;

            for (int x = 0; x < W; x++) {
                int s0 = (x * winSamples) / W;
                int s1 = ((x + 1) * winSamples) / W;
                if (s1 <= s0) s1 = s0 + 1;
                int16_t mn = 32767, mx = -32768;
                for (int k = s0; k < s1; k++) {
                    int16_t v = s.raw[(startIdx + k) % ringLen];
                    if (v < mn) mn = v;
                    if (v > mx) mx = v;
                }
                colMin[x] = (float)mn / autoPeak;
                colMax[x] = (float)mx / autoPeak;
                if (colMin[x] < -1.0f) colMin[x] = -1.0f;
                if (colMax[x] >  1.0f) colMax[x] =  1.0f;
            }
        }
    }

    // Fast rise (0.65), slightly slower fall (0.35) per column (freeze waveform when paused)
    if (s.playing) {
        const float maxHalfH = 44.0f;
        for (int x = 0; x < W; x++) {
            float tgtTop = silent ? midY : (midY - colMax[x] * maxHalfH);
            float tgtBot = silent ? midY : (midY - colMin[x] * maxHalfH);
            if (tgtTop < 24.0f) tgtTop = 24.0f;
            if (tgtBot > H - 15.0f) tgtBot = H - 15.0f;
            envTop[x] += (tgtTop - envTop[x]) * ((tgtTop < envTop[x]) ? 0.65f : 0.35f);
            envBot[x] += (tgtBot - envBot[x]) * ((tgtBot > envBot[x]) ? 0.65f : 0.35f);
        }
    }

    c->fillScreen(skinRgb(0, 10, 4));
    uint16_t grat = skinRgb(0, 44, 18);
    for (int x = 0; x <= W; x += 24) c->drawFastVLine(x, 14, H - 26, grat);
    for (int y = 14; y <= H - 12; y += 22) c->drawFastHLine(0, y, W, grat);
    c->drawFastHLine(0, H / 2, W, skinRgb(0, 80, 32));

    sonoraAudioPump();

    uint16_t bright = skinRgb(90, 255, 130);
    for (int x = 0; x < W; x++) {
        int yTop = (int)lrintf(envTop[x]);
        int yBot = (int)lrintf(envBot[x]);
        if (yBot < yTop) { int t = yTop; yTop = yBot; yBot = t; }
        int span = yBot - yTop;
        c->drawFastVLine(x, yTop, span < 2 ? 2 : span + 1, bright);
    }

    c->fillRect(0, 0, W, 22, skinRgb(0, 10, 4));
    c->setFont(&fonts::lgfxJapanGothic_12);
    skinDrawScrollTitle(c, (s.title && s.title[0]) ? s.title : "SONORA", 3, 1, W - 92, 12, s.nowMs, bright, false);

    const char* artistRaw = (s.artist && s.artist[0]) ? s.artist
                          : ((s.folder && s.folder[0]) ? s.folder : "--");
    char arBuf[48];
    strncpy(arBuf, artistRaw, sizeof(arBuf) - 1);
    arBuf[sizeof(arBuf) - 1] = '\0';
    skinTrimUtf8(c, arBuf, W - 92, true);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(60, 180, 95));
    c->drawString(arBuf, 3, 12);

    c->setFont(&fonts::Font0);
    c->setTextColor(bright);
    char tm[20], el[10], tot[10];
    fmtTime(el, sizeof el, s.elapsedMs);
    if (s.totalMs > 0) fmtTime(tot, sizeof tot, s.totalMs);
    else snprintf(tot, sizeof tot, "--:--");
    snprintf(tm, sizeof tm, "%s/%s", el, tot);
    c->setTextDatum(top_right);
    c->drawString(tm, W - 3, 2);
    char vol[10];
    snprintf(vol, sizeof vol, "V%d%%", s.volumePct);
    c->drawString(vol, W - 3, 12);

    c->fillRect(0, H - 12, W, 12, skinRgb(0, 10, 4));
    c->fillRect(W - 80, H - 8, (int)(clamp01(s.progress) * 76), 4, bright);
    c->drawRect(W - 80, H - 8, 76, 4, skinRgb(0, 120, 50));

    int ix = W - 102;
    {
        static const char* pmTags[4] = { "LP", "SH", "CT", "CS" };
        const char* pm = pmTags[s.playMode < 4 ? s.playMode : 0];
        uint16_t pmCol = (s.playMode == 0) ? skinRgb(255, 43, 214) : bright;
        c->fillRoundRect(ix, H - 10, 16, 9, 2, pmCol);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(0, 10, 4));
        c->drawString(pm, ix + 8, H - 6);
        ix -= 18;
    }
    if (s.lofi > 0) {
        char lb[4]; snprintf(lb, sizeof lb, "L%d", (int)s.lofi);
        c->fillRoundRect(ix, H - 10, 16, 9, 2, bright);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(0, 10, 4));
        c->drawString(lb, ix + 8, H - 6);
        ix -= 18;
    }
    if (s.bassLevel > 0) {
        char bb[4]; snprintf(bb, sizeof bb, "B%d", (int)s.bassLevel);
        c->fillRoundRect(ix, H - 10, 16, 9, 2, skinRgb(0, 229, 255));
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(0, 10, 4));
        c->drawString(bb, ix + 8, H - 6);
    }
    if (s.sleepRemSec > 0) skinDrawSleepOverlay(c, s.sleepRemSec);
    if (s.statusMsg && s.statusMsg[0]) {
        c->fillRoundRect(30, 52, 180, 26, 5, skinRgb(0, 10, 4));
        c->drawRoundRect(30, 52, 180, 26, 5, bright);
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(bright);
        c->drawString(s.statusMsg, W / 2, 65);
    } else if (!s.playing) {
        c->fillRoundRect(108, 44, 24, 18, 4, skinRgb(0, 10, 4));
        c->drawRoundRect(108, 44, 24, 18, 4, skinRgb(255, 220, 40));
        c->fillRect(115, 48, 3, 10, skinRgb(255, 220, 40));
        c->fillRect(122, 48, 3, 10, skinRgb(255, 220, 40));
    }
    if (s.popupMsg && s.popupMsg[0]) {
        c->fillRoundRect(40, 54, 160, 22, 5, skinRgb(0, 10, 4));
        c->drawRoundRect(40, 54, 160, 22, 5, bright);
        c->setTextDatum(middle_center);
        c->setTextColor(bright);
        c->drawString(s.popupMsg, W / 2, 65);
    }
    skinDrawPlayPauseOverlay(c, s.playing, bright, false);
    skinPush(d);
}
