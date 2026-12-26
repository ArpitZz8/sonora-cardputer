#include "../../src/dsp.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); fails++; } } while (0)

static double gainDb(const int8_t g[DSP_BANDS], uint32_t rate, double hz, double amp = 3000) {
    dspSetGains(g, rate);
    const int N = rate;
    double inE = 0, outE = 0;
    for (int i = 0; i < N; i++) {
        int16_t f[2];
        f[0] = f[1] = (int16_t)(amp * sin(2 * M_PI * hz * i / rate));
        int16_t in = f[0];
        dspProcess(f);
        if (i > N / 2) { inE += (double)in * in; outE += (double)f[0] * f[0]; }
    }
    return 10 * log10(outE / inE);
}

int main() {
    // Flat + Bass off is untouched bit-identical
    dspSetBassMode(BASS_OFF, 44100);
    int8_t flat[DSP_BANDS] = {};
    dspSetGains(flat, 44100);
    srand(1);
    bool same = true;
    for (int i = 0; i < 1000; i++) {
        int16_t f[2] = { (int16_t)(rand() - 16384 * 2), (int16_t)(rand() - 16384 * 2) };
        int16_t g[2] = { f[0], f[1] };
        dspProcess(f);
        if (f[0] != g[0] || f[1] != g[1]) same = false;
    }
    CHECK(same, "flat_is_bit_identical");

    // Bass Light/Medium/Heavy boosts lows (+3.5/+5.5/+7.5 dB on headphones) on top of headroom without clipping
    dspSetBassMode(BASS_LIGHT, 44100);
    CHECK(fabsf(dspHeadroomDb() + 3.5f) < 0.25f, "bass_light_reduces_headroom");
    dspSetBassMode(BASS_MEDIUM, 44100);
    CHECK(fabsf(dspHeadroomDb() + 5.5f) < 0.25f, "bass_medium_reduces_headroom");
    dspSetBassMode(BASS_HEAVY, 44100);
    CHECK(fabsf(dspHeadroomDb() + 7.5f) < 0.25f, "bass_heavy_reduces_headroom");
    dspSetBassMode(BASS_OFF, 44100);

    // Lo-Fi Off/Soft/Medium/Strong: Off is bit-identical, levels keep midband level & cut highs cleanly
    dspSetLofiMode(LOFI_OFF, 44100);
    {
        int16_t f[2] = { 1234, -5678 };
        dspProcess(f);
        CHECK(f[0] == 1234 && f[1] == -5678, "lofi_off_is_bit_identical");
    }
    dspSetLofiMode(LOFI_SOFT, 44100);
    double lofi1kSoft = gainDb(flat, 44100, 1000.0);
    double lofi12kSoft = gainDb(flat, 44100, 12000.0);
    CHECK(fabs(lofi1kSoft) < 1.5 && lofi12kSoft < -4.0, "lofi_soft_keeps_level_and_cuts_highs");
    dspSetLofiMode(LOFI_MEDIUM, 44100);
    double lofi1kMed = gainDb(flat, 44100, 1000.0);
    double lofi10kMed = gainDb(flat, 44100, 10000.0);
    CHECK(fabs(lofi1kMed) < 1.5 && lofi10kMed < -6.0, "lofi_medium_keeps_level_and_cuts_highs");
    dspSetLofiMode(LOFI_STRONG, 44100);
    double lofi1kStr = gainDb(flat, 44100, 1000.0);
    double lofi6kStr = gainDb(flat, 44100, 6000.0);
    CHECK(fabs(lofi1kStr) < 1.5 && lofi6kStr < -7.0, "lofi_strong_keeps_level_and_cuts_highs");
    dspSetLofiMode(LOFI_OFF, 44100);

    // one band at +6 dB on 1 kHz (index 5): combined peak is +6 dB => headroom -6.0 dB => centre ~0 dB
    int8_t one[DSP_BANDS] = {0, 0, 0, 0, 0, 6, 0, 0, 0, 0};
    double c = gainDb(one, 44100, DSP_BAND_HZ[5]);
    printf("1k band +6: centre %.2f dB (headroom %.2f dB)\n", c, dspHeadroomDb());
    CHECK(fabs(c - 0.0) < 0.5, "band_centre_gain_normalized_by_peak");
    double far = gainDb(one, 44100, DSP_BAND_HZ[0]);
    printf("1k band +6: 31Hz %.2f dB (want ~-6.0)\n", far);
    CHECK(fabs(far + 6.0) < 0.9, "far_band_only_gets_headroom_cut");

    // combined boost of adjacent bands reduces headroom below max single band
    int8_t adj[DSP_BANDS] = {6, 8, 0, 0, 0, 0, 0, 0, 0, 0};
    double adjPeak = gainDb(adj, 44100, DSP_BAND_HZ[1]);
    printf("31+62Hz boost: 62Hz %.2f dB, headroom %.2f dB\n", adjPeak, dspHeadroomDb());
    CHECK(dspHeadroomDb() < -8.0f, "combined_headroom_exceeds_single_band");
    CHECK(adjPeak <= 0.3, "combined_boost_never_exceeds_0db");

    // cut only: no headroom reduction needed
    int8_t cut[DSP_BANDS] = {0, 0, 0, 0, 0, -6, 0, 0, 0, 0};
    double cc = gainDb(cut, 44100, DSP_BAND_HZ[5]);
    CHECK(fabs(dspHeadroomDb()) < 0.01f, "cut_only_has_zero_headroom");
    CHECK(fabs(cc + 6.0) < 0.5, "cut_is_exact");

    // gains outside +-12 are clamped
    int8_t big[DSP_BANDS] = {0, 0, 0, 0, 0, 40, 0, 0, 0, 0};
    int8_t got[DSP_BANDS];
    dspSetGains(big, 44100);
    dspGetGains(got);
    CHECK(got[5] == 12, "gain_clamped_to_12");

    // all 8 presets: Flat is zeros, names exist
    int8_t p[DSP_BANDS];
    dspPresetGains(DSP_FLAT, p);
    bool allZero = true;
    for (int i = 0; i < DSP_BANDS; i++) if (p[i] != 0) allZero = false;
    CHECK(allZero, "flat_preset_is_zeros");
    for (int i = 0; i < DSP_PRESET_COUNT; i++) {
        const char* nm = dspPresetName((DspPreset)i);
        CHECK(nm != nullptr && nm[0] != '\0', "preset_has_name");
    }
    dspPresetGains(DSP_FRESH_BASS, p);
    CHECK(p[0] > 0 && p[1] > 0, "fresh_bass_boosts_lows");

    // filter history preserved across live gain change (step response doesn't reset to 0)
    dspSetGains(one, 44100);
    for (int i = 0; i < 200; i++) { int16_t f[2] = {10000, 10000}; dspProcess(f); }
    int8_t one2[DSP_BANDS] = {0, 0, 0, 0, 0, 7, 0, 0, 0, 0};
    dspSetGains(one2, 44100);
    int16_t nextF[2] = {10000, 10000};
    dspProcess(nextF);
    CHECK(nextF[0] > 1000, "filter_history_preserved_on_gain_change");

    // limiter never wraps with the strongest preset and full-scale bass
    dspPresetGains(DSP_BASS_BOOST, p);
    dspSetGains(p, 44100);
    int peak = 0;
    for (int i = 0; i < 88200; i++) {
        int16_t f[2]; f[0] = f[1] = (int16_t)(32767 * sin(2 * M_PI * 62 * i / 44100.0));
        dspProcess(f);
        peak = std::max(peak, abs((int)f[0]));
    }
    printf("limiter peak %d\n", peak);
    CHECK(peak <= 32000, "limiter_never_wraps");

    // other sample rates keep the same centre gain
    double c48 = gainDb(one, 48000, DSP_BAND_HZ[5]);
    CHECK(fabs(c48 - 0.0) < 0.5, "rate_change_recomputes_48k");
    double c22 = gainDb(one, 22050, DSP_BAND_HZ[5]);
    CHECK(fabs(c22 - 0.0) < 0.6, "rate_change_recomputes_22k");

    // silence stays silence (after any prior IIR tail decays)
    dspSetGains(p, 44100);
    for (int i = 0; i < 44100; i++) { int16_t f[2] = {0, 0}; dspProcess(f); }
    int mx = 0;
    for (int i = 0; i < 4410; i++) { int16_t f[2] = {0, 0}; dspProcess(f); mx = std::max(mx, abs((int)f[0])); }
    CHECK(mx == 0, "silence_stays_silence");

    // Stage isolation / bypass test
    dspSetGains(p, 44100);
    dspSetBassMode(BASS_HEAVY, 44100);
    dspSetLofiMode(LOFI_STRONG, 44100);
    dspSetBypass(true);
    {
        int16_t f[2] = { 12345, -23456 };
        dspProcess(f);
        CHECK(f[0] == 12345 && f[1] == -23456, "debug_bypass_is_bit_identical");
    }
    dspSetBypass(false);
    dspSetStageMask(DSP_STAGE_ALL);

    // Exhaustive matrix: 9 presets x 4 bass x 4 lofi x 3 rates (22050, 44100, 48000 Hz)
    const uint32_t rates[3] = { 22050, 44100, 48000 };
    uint32_t totalCombos = 0, totalClip = 0, totalLim = 0;
    int globalMaxPeak = 0;
    double maxSineThdPct = 0.0;

    printf("\n=== MATRIX SUMMARY (432 combos: sine + sweep + loud music) ===\n");
    for (int ri = 0; ri < 3; ri++) {
        uint32_t fs = rates[ri];
        int ratePeak = 0;
        uint32_t rateClip = 0, rateLim = 0;
        const int N = (int)(fs / 2); // 0.5 s per signal
        for (int pr = 0; pr < DSP_PRESET_COUNT; pr++) {
            int8_t pg[DSP_BANDS];
            dspPresetGains((DspPreset)pr, pg);
            for (int bs = 0; bs < BASS_MODE_COUNT; bs++) {
                for (int lf = 0; lf < LOFI_MODE_COUNT; lf++) {
                    totalCombos++;
                    dspResetStats();
                    dspSetSpeakerHpf(false, fs);
                    dspSetLofiMode((LofiMode)lf, fs);
                    dspSetBassMode((BassMode)bs, fs);
                    dspSetGains(pg, fs);

                    int comboPeak = 0;
                    // 1. 1 kHz sine (-1 dBFS) + THD check when Lo-Fi is off
                    double fundRe = 0, fundIm = 0, totSq = 0;
                    for (int i = 0; i < N; i++) {
                        double ang = 2.0 * M_PI * 1000.0 * i / fs;
                        int16_t v = (int16_t)(29200.0 * sin(ang));
                        int16_t f[2] = { v, v };
                        dspProcess(f);
                        int a = std::max(abs((int)f[0]), abs((int)f[1]));
                        if (a > comboPeak) comboPeak = a;
                        if (i >= N / 2) {
                            double y = f[0];
                            totSq += y * y;
                            fundRe += y * cos(ang);
                            fundIm += y * sin(ang);
                        }
                    }
                    if (lf == LOFI_OFF) {
                        double halfN = N - (N / 2);
                        double fundPow = 2.0 * (fundRe * fundRe + fundIm * fundIm) / (halfN * halfN);
                        double totPow = totSq / halfN;
                        double distPow = std::max(0.0, totPow - fundPow);
                        double thd = (fundPow > 1.0) ? (100.0 * sqrt(distPow / fundPow)) : 0.0;
                        if (thd > maxSineThdPct) maxSineThdPct = thd;
                    }

                    // 2. Log-like sweep (30 Hz -> 0.4*fs)
                    double phase = 0.0;
                    double f0 = 30.0, f1 = fs * 0.4;
                    for (int i = 0; i < N; i++) {
                        double t = (double)i / N;
                        double hz = f0 * pow(f1 / f0, t);
                        phase += 2.0 * M_PI * hz / fs;
                        int16_t v = (int16_t)(29200.0 * sin(phase));
                        int16_t f[2] = { v, v };
                        dspProcess(f);
                        int a = std::max(abs((int)f[0]), abs((int)f[1]));
                        if (a > comboPeak) comboPeak = a;
                    }

                    // 3. Loud music clip (multi-tone + bass transients, -0.5 dBFS peak)
                    for (int i = 0; i < N; i++) {
                        double t = (double)i / fs;
                        double env = (i % (fs / 4) < (fs / 20)) ? 1.0 : 0.65;
                        double sig = 0.45 * sin(2 * M_PI * 55 * t) +
                                     0.30 * sin(2 * M_PI * 220 * t) +
                                     0.25 * sin(2 * M_PI * 1400 * t) +
                                     0.15 * sin(2 * M_PI * 6500 * t);
                        double clamped = std::max(-1.0, std::min(1.0, sig * env));
                        int16_t v = (int16_t)(30900.0 * clamped);
                        int16_t f[2] = { v, v };
                        dspProcess(f);
                        int a = std::max(abs((int)f[0]), abs((int)f[1]));
                        if (a > comboPeak) comboPeak = a;
                    }

                    uint32_t cl = dspClipCount();
                    uint32_t lm = dspLimiterHits();
                    if (comboPeak > ratePeak) ratePeak = comboPeak;
                    if (comboPeak > globalMaxPeak) globalMaxPeak = comboPeak;
                    rateClip += cl;
                    rateLim += lm;
                    totalClip += cl;
                    totalLim += lm;
                }
            }
        }
        printf("fs=%5u Hz | combos=%3d | maxPeak=%5d | clipped=%u | limiterHits=%u\n",
               fs, DSP_PRESET_COUNT * BASS_MODE_COUNT * LOFI_MODE_COUNT, ratePeak, rateClip, rateLim);
    }
    printf("TOTAL combos=%u globalMaxPeak=%d totalClipped=%u totalLimiterHits=%u maxNonLofiTHD=%.3f%%\n",
           totalCombos, globalMaxPeak, totalClip, totalLim, maxSineThdPct);
    CHECK(totalClip == 0, "zero_clipped_samples_across_432_combos");
    CHECK(globalMaxPeak <= 32700, "peak_within_int16_headroom");
    CHECK(maxSineThdPct < 1.0, "non_lofi_sine_thd_under_1_percent");

    dspSetBassMode(BASS_OFF, 44100);
    dspSetLofiMode(LOFI_OFF, 44100);
    dspSetSpeakerHpf(false, 44100);
    dspSetReplayGainDb(0.0f);
    dspPresetGains(DSP_FLAT, p);
    dspSetGains(p, 44100);
    {
        bool identical = true;
        for (int i = 0; i < 4096; i++) {
            int16_t orig0 = (int16_t)((i * 97) % 32767 - 16384);
            int16_t orig1 = (int16_t)(-((i * 53) % 32767 - 16384));
            int16_t f[2] = { orig0, orig1 };
            dspProcess(f);
            if (f[0] != orig0 || f[1] != orig1) { identical = false; break; }
        }
        CHECK(identical, "flat_bass_off_lofi_off_bit_identical");
    }

    // Frequency response of SONORA HD + Bass Off/Light/Medium/Heavy (44.1 kHz)
    printf("\n=== SONORA HD FREQUENCY RESPONSE (44.1 kHz, dB relative to headroom) ===\n");
    dspPresetGains(DSP_SONORA_HD, p);
    for (int bs = 0; bs < BASS_MODE_COUNT; bs++) {
        dspSetBassMode((BassMode)bs, 44100);
        dspSetGains(p, 44100);
        printf("Bass %-8s (headroom %+.2f dB):", dspBassModeName((BassMode)bs), dspHeadroomDb());
        for (int b = 0; b < DSP_BANDS; b++) {
            // Reset smoothPreGain to preGain via triggerFadeIn? Wait: run 1000 silence samples so smoothPreGain settles
            for (int k = 0; k < 1000; k++) { int16_t z[2] = {0, 0}; dspProcess(z); }
            double g = gainDb(p, 44100, DSP_BAND_HZ[b]);
            printf(" %5.1f", g);
        }
        printf("\n");
    }
    dspSetBassMode(BASS_OFF, 44100);
    printf(fails ? "%d FAILED\n" : "ALL PASS\n", fails);
    return fails ? 1 : 0;
}
