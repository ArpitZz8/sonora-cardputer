#include "dsp.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

const float DSP_BAND_HZ[DSP_BANDS] = {
    31.0f, 62.0f, 125.0f, 250.0f, 500.0f,
    1000.0f, 2000.0f, 4000.0f, 8000.0f, 16000.0f
};

namespace {
struct Biquad { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0; };
Biquad bq[2][DSP_BANDS];          // [channel][band]
bool   active[DSP_BANDS] = {};
uint8_t activeIdx[DSP_BANDS] = {};
int    activeCount = 0;
int8_t gains[DSP_BANDS] = {};
bool   anyActive = false;
float  preGain = 1.0f, smoothPreGain = 1.0f, headDb = 0.0f;
float  gainRampAlpha = 0.003f;
float  fadeGain = 1.0f, fadeTarget = 1.0f, fadeStep = 0.004f;
bool   gainsInitialized = false;

// Low-bitrate (LO-FI) pre-EQ effect state
LofiMode lofiMode = LOFI_OFF;
float    lofiRateRatio = 0.5f;   // targetFs / curFs
float    lofiPhaseAcc  = 0.0f;
float    lofiQuantStep = 16.0f;  // quantization step in 16-bit units
Biquad   lofiPreBq[2];           // 2nd-order Butterworth anti-aliasing LPF
Biquad   lofiPostBq[2];          // 2nd-order Butterworth high-cut / reconstruction LPF
float    lofiHeld[2]   = {};

// Gentle 150 Hz 2nd-order Butterworth HPF for built-in speaker only
bool     hpfEnabled = false;
Biquad   hpfBq[2];

// Low-shelf bass boost (separate headphone vs speaker tuning) + speaker harmonic warmth
BassMode bassMode = BASS_OFF;
Biquad   bassBq[2];
float    bassHarmLp[2] = {};
uint32_t curFs = 44100;

// ReplayGain / R128 linear multiplier (1.0f = 0 dB)
float    rgGain = 1.0f;
float    rgGainDb = 0.0f;

// Debug isolation & clipping/limiter diagnostics
bool     dspBypass = false;
uint8_t  dspStageMask = DSP_STAGE_ALL;
uint32_t clipCount = 0;
uint32_t limiterHits = 0;

// Fast xorshift32 PRNG for 1-LSB TPDF dither
uint32_t ditherRng = 0x12345678u;
inline float nextUniform() {
    uint32_t x = ditherRng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    ditherRng = x;
    return (float)(x & 0xFFFFu) * (1.0f / 65536.0f);
}

void setHighPassCoeffs(Biquad& q, float hz, float fs) {
    if (fs <= 0.0f || hz >= fs * 0.45f) {
        q.b0 = 1.0f; q.b1 = 0.0f; q.b2 = 0.0f; q.a1 = 0.0f; q.a2 = 0.0f;
        return;
    }
    const float w0 = 2.0f * (float)M_PI * hz / fs;
    const float cw = cosf(w0);
    const float alpha = sinf(w0) / sqrtf(2.0f);   // Q = 0.7071 (Butterworth)
    const float a0 = 1.0f + alpha;
    q.b0 = ((1.0f + cw) * 0.5f) / a0;
    q.b1 = (-(1.0f + cw)) / a0;
    q.b2 = ((1.0f + cw) * 0.5f) / a0;
    q.a1 = (-2.0f * cw) / a0;
    q.a2 = (1.0f - alpha) / a0;
}

// RBJ low-shelf EQ filter (slope S = 0.75) for smooth bass warmth without vocal mud.
void setLowShelfCoeffs(Biquad& q, float hz, float db, float fs) {
    if (db == 0.0f || fs <= 0.0f || hz >= fs * 0.45f) {
        q.b0 = 1.0f; q.b1 = 0.0f; q.b2 = 0.0f; q.a1 = 0.0f; q.a2 = 0.0f;
        return;
    }
    const float A = powf(10.0f, db / 40.0f);
    const float w0 = 2.0f * (float)M_PI * hz / fs;
    const float cw = cosf(w0), sw = sinf(w0);
    const float S = 0.75f;
    const float alpha = sw * 0.5f * sqrtf((A + 1.0f / A) * (1.0f / S - 1.0f) + 2.0f);
    const float twoSqrtAAlpha = 2.0f * sqrtf(A) * alpha;
    const float a0 = (A + 1.0f) + (A - 1.0f) * cw + twoSqrtAAlpha;
    q.b0 = (A * ((A + 1.0f) - (A - 1.0f) * cw + twoSqrtAAlpha)) / a0;
    q.b1 = (2.0f * A * ((A - 1.0f) - (A + 1.0f) * cw)) / a0;
    q.b2 = (A * ((A + 1.0f) - (A - 1.0f) * cw - twoSqrtAAlpha)) / a0;
    q.a1 = (-2.0f * ((A - 1.0f) + (A + 1.0f) * cw)) / a0;
    q.a2 = ((A + 1.0f) + (A - 1.0f) * cw - twoSqrtAAlpha) / a0;
}

void setLowPassCoeffs(Biquad& q, float hz, float fs) {
    if (fs <= 0.0f || hz >= fs * 0.45f) {
        q.b0 = 1.0f; q.b1 = 0.0f; q.b2 = 0.0f; q.a1 = 0.0f; q.a2 = 0.0f;
        return;
    }
    const float w0 = 2.0f * (float)M_PI * hz / fs;
    const float cw = cosf(w0);
    const float alpha = sinf(w0) / sqrtf(2.0f);   // Q = 0.7071 (Butterworth)
    const float a0 = 1.0f + alpha;
    q.b0 = ((1.0f - cw) * 0.5f) / a0;
    q.b1 = (1.0f - cw) / a0;
    q.b2 = ((1.0f - cw) * 0.5f) / a0;
    q.a1 = (-2.0f * cw) / a0;
    q.a2 = (1.0f - alpha) / a0;
}

void updateLofiCoeffs(float fs) {
    if (fs <= 0.0f) fs = 44100.0f;
    float targetFs = 22050.0f;
    float preHz = 9500.0f;
    float postHz = 9000.0f;
    float step = 16.0f; // 12-bit (2^4)
    if (lofiMode == LOFI_MEDIUM) {
        targetFs = 16000.0f;
        preHz = 6500.0f;
        postHz = 6000.0f;
        step = 64.0f; // 10-bit (2^6)
    } else if (lofiMode == LOFI_STRONG) {
        targetFs = 8000.0f;
        preHz = 3600.0f;
        postHz = 3500.0f;
        step = 256.0f; // 8-bit (2^8)
    }
    lofiRateRatio = targetFs / fs;
    if (lofiRateRatio > 1.0f) lofiRateRatio = 1.0f;
    if (lofiRateRatio < 0.05f) lofiRateRatio = 0.05f;
    lofiQuantStep = step;
    for (int ch = 0; ch < 2; ch++) {
        setLowPassCoeffs(lofiPreBq[ch], preHz, fs);
        setLowPassCoeffs(lofiPostBq[ch], postHz, fs);
    }
}

void updateBassCoeffsAndHeadroom(float fs) {
    if (fs <= 0.0f) fs = 44100.0f;
    // JBL wired headphones: deeper 88 Hz shelf with steeper 0.90 slope so 250 Hz vocals stay clean.
    // Built-in speaker: 165 Hz shelf above the 150 Hz speaker protection HPF.
    float shelfHz = hpfEnabled ? 165.0f : 88.0f;
    float shelfS  = hpfEnabled ? 0.85f  : 0.90f;
    float shelfDb = 0.0f;
    static const float hpDb[6]  = { 0.0f, 2.0f, 3.5f, 5.5f, 7.5f, 9.5f };
    static const float spkDb[6] = { 0.0f, 1.5f, 3.0f, 4.5f, 6.5f, 8.0f };
    int idx = (int)bassMode;
    if (idx < 0 || idx >= BASS_MODE_COUNT) idx = 0;
    shelfDb = hpfEnabled ? spkDb[idx] : hpDb[idx];
    for (int ch = 0; ch < 2; ch++) {
        if (shelfDb == 0.0f || fs <= 0.0f || shelfHz >= fs * 0.45f) {
            bassBq[ch].b0 = 1.0f; bassBq[ch].b1 = 0.0f; bassBq[ch].b2 = 0.0f;
            bassBq[ch].a1 = 0.0f; bassBq[ch].a2 = 0.0f;
        } else {
            const float A = powf(10.0f, shelfDb / 40.0f);
            const float w0 = 2.0f * (float)M_PI * shelfHz / fs;
            const float cw = cosf(w0), sw = sinf(w0);
            const float alpha = sw * 0.5f * sqrtf((A + 1.0f / A) * (1.0f / shelfS - 1.0f) + 2.0f);
            const float twoSqrtAAlpha = 2.0f * sqrtf(A) * alpha;
            const float a0 = (A + 1.0f) + (A - 1.0f) * cw + twoSqrtAAlpha;
            bassBq[ch].b0 = (A * ((A + 1.0f) - (A - 1.0f) * cw + twoSqrtAAlpha)) / a0;
            bassBq[ch].b1 = (2.0f * A * ((A - 1.0f) - (A + 1.0f) * cw)) / a0;
            bassBq[ch].b2 = (A * ((A + 1.0f) - (A - 1.0f) * cw - twoSqrtAAlpha)) / a0;
            bassBq[ch].a1 = (-2.0f * ((A - 1.0f) + (A + 1.0f) * cw)) / a0;
            bassBq[ch].a2 = ((A + 1.0f) + (A - 1.0f) * cw - twoSqrtAAlpha) / a0;
        }
    }
}

// RBJ peaking EQ with a 1.2 octave bandwidth for 10-band graphic EQ.
void setPeakingCoeffs(Biquad& q, float hz, float db, float fs) {
    if (db == 0.0f || hz >= fs * 0.45f) {
        q.b0 = 1.0f; q.b1 = 0.0f; q.b2 = 0.0f; q.a1 = 0.0f; q.a2 = 0.0f;
        return;
    }
    const float A = powf(10.0f, db / 40.0f);
    const float w0 = 2.0f * (float)M_PI * hz / fs;
    const float BW = 1.2f;
    const float sinw = sinf(w0);
    const float alpha = sinw * sinhf(logf(2.0f) / 2.0f * BW * w0 / sinw);
    const float cw = cosf(w0);
    const float a0 = 1.0f + alpha / A;
    q.b0 = (1.0f + alpha * A) / a0;
    q.b1 = (-2.0f * cw) / a0;
    q.b2 = (1.0f - alpha * A) / a0;
    q.a1 = (-2.0f * cw) / a0;
    q.a2 = (1.0f - alpha / A) / a0;
}

// Magnitude squared |H(e^{jw})|^2 of a biquad at angular frequency w.
float biquadMagSq(const Biquad& q, float w) {
    float cw = cosf(w), sw = sinf(w);
    float c2w = cosf(2.0f * w), s2w = sinf(2.0f * w);
    float numRe = q.b0 + q.b1 * cw + q.b2 * c2w;
    float numIm = -q.b1 * sw - q.b2 * s2w;
    float denRe = 1.0f + q.a1 * cw + q.a2 * c2w;
    float denIm = -q.a1 * sw - q.a2 * s2w;
    float numSq = numRe * numRe + numIm * numIm;
    float denSq = denRe * denRe + denIm * denIm;
    return denSq > 1e-12f ? (numSq / denSq) : 1.0f;
}

float combinedPeakBoostDb(float fs) {
    if (!anyActive && bassMode == BASS_OFF) return 0.0f;
    float maxDb = 0.0f;
    const float fMin = 20.0f;
    const float fMax = fs * 0.45f;
    if (fMax <= fMin) return 0.0f;

    const int GRID = 64;
    const float logMin = logf(fMin), logMax = logf(fMax);
    for (int k = 0; k <= GRID + DSP_BANDS; k++) {
        float hz = (k <= GRID)
            ? expf(logMin + (logMax - logMin) * ((float)k / (float)GRID))
            : DSP_BAND_HZ[k - GRID - 1];
        if (hz < fMin || hz > fMax) continue;
        float w = 2.0f * (float)M_PI * hz / fs;
        float magSq = 1.0f;
        if (bassMode != BASS_OFF) magSq *= biquadMagSq(bassBq[0], w);
        for (int i = 0; i < DSP_BANDS; i++) {
            if (active[i]) magSq *= biquadMagSq(bq[0][i], w);
        }
        float db = 10.0f * log10f(magSq > 1e-12f ? magSq : 1e-12f);
        if (db > maxDb) maxDb = db;
    }
    return maxDb;
}

inline float run(Biquad& q, float x) {   // transposed direct form II
    float y = q.b0 * x + q.z1;
    q.z1 = q.b1 * x - q.a1 * y + q.z2;
    q.z2 = q.b2 * x - q.a2 * y;
    return y;
}

// Safety-net soft limiter: transparent up to 31000 (-0.48 dBFS), gently compresses toward 31990.
inline float softLimit(float x) {
    const float knee = 31000.0f, ceil_ = 31990.0f;
    float a = fabsf(x);
    if (a <= knee) return x;
    limiterHits++;
    float y = knee + (ceil_ - knee) * tanhf((a - knee) / (ceil_ - knee));
    return x < 0 ? -y : y;
}

int8_t sonoraHdGains[DSP_BANDS] = { 2, 2, 1, 0, 0, 0, 0, 0, 1, 2 };
}  // namespace

const char* dspPresetName(DspPreset p) {
    switch (p) {
        case DSP_SONORA_HD:  return "SONORA HD";
        case DSP_WARM:       return "Warm";
        case DSP_FRESH_BASS: return "Fresh Bass";
        case DSP_CLEAN:      return "Clean";
        case DSP_BASS_BOOST: return "Bass Boost";
        case DSP_VOCAL:      return "Vocal";
        case DSP_TREBLE:     return "Treble";
        case DSP_ROCK:       return "Rock";
        case DSP_LOUDNESS:   return "Loudness";
        case DSP_NIGHT:      return "Night";
        default:             return "Flat";
    }
}

void dspSetSonoraHdGains(const int8_t in[DSP_BANDS]) {
    for (int i = 0; i < DSP_BANDS; i++) {
        int g = in[i];
        if (g < DSP_GAIN_MIN) g = DSP_GAIN_MIN;
        if (g > DSP_GAIN_MAX) g = DSP_GAIN_MAX;
        sonoraHdGains[i] = (int8_t)g;
    }
}

void dspPresetGains(DspPreset p, int8_t out[DSP_BANDS]) {
    static const int8_t WARM[DSP_BANDS]       = {  3,  2,  2,  1,  0,  0, -1, -1, -2, -2 };
    static const int8_t FRESH[DSP_BANDS]      = {  6,  8,  5,  2, -2, -4,  0,  3,  4,  4 };
    static const int8_t CLEAN[DSP_BANDS]      = {  2,  2,  1,  0,  0,  0,  1,  2,  2,  2 };
    static const int8_t BASS_BOOST[DSP_BANDS] = {  8,  7,  5,  3,  1,  0,  0,  0,  0,  0 };
    static const int8_t VOCAL[DSP_BANDS]      = { -2, -1,  0,  0,  1,  2,  1,  0,  0, -1 };
    static const int8_t TREBLE[DSP_BANDS]     = {  0,  0,  0,  0,  0,  1,  3,  5,  7,  7 };
    static const int8_t ROCK[DSP_BANDS]       = {  5,  4,  2, -1, -2, -1,  2,  4,  5,  5 };
    static const int8_t LOUDNESS[DSP_BANDS]   = {  6,  5,  3,  0, -2, -2,  0,  2,  5,  6 };
    static const int8_t NIGHT[DSP_BANDS]      = { -2,  0,  1,  1,  0,  0, -1, -3, -4, -5 };
    switch (p) {
        case DSP_SONORA_HD:  memcpy(out, sonoraHdGains, DSP_BANDS); break;
        case DSP_WARM:       memcpy(out, WARM, DSP_BANDS); break;
        case DSP_FRESH_BASS: memcpy(out, FRESH, DSP_BANDS); break;
        case DSP_CLEAN:      memcpy(out, CLEAN, DSP_BANDS); break;
        case DSP_BASS_BOOST: memcpy(out, BASS_BOOST, DSP_BANDS); break;
        case DSP_VOCAL:      memcpy(out, VOCAL, DSP_BANDS); break;
        case DSP_TREBLE:     memcpy(out, TREBLE, DSP_BANDS); break;
        case DSP_ROCK:       memcpy(out, ROCK, DSP_BANDS); break;
        case DSP_LOUDNESS:   memcpy(out, LOUDNESS, DSP_BANDS); break;
        case DSP_NIGHT:      memcpy(out, NIGHT, DSP_BANDS); break;
        default:             memset(out, 0, DSP_BANDS); break;
    }
}

void dspSetGains(const int8_t in[DSP_BANDS], uint32_t sampleRate) {
    if (sampleRate == 0) sampleRate = 44100;
    curFs = sampleRate;
    anyActive = false;
    for (int i = 0; i < DSP_BANDS; i++) {
        int g = in[i];
        if (g < DSP_GAIN_MIN) g = DSP_GAIN_MIN;
        if (g > DSP_GAIN_MAX) g = DSP_GAIN_MAX;
        gains[i] = (int8_t)g;
        if (g != 0) anyActive = true;
    }
    activeCount = 0;
    for (int i = 0; i < DSP_BANDS; i++) {
        active[i] = (gains[i] != 0) && (DSP_BAND_HZ[i] < (float)sampleRate * 0.45f);
        if (active[i]) activeIdx[activeCount++] = (uint8_t)i;
        for (int ch = 0; ch < 2; ch++) {
            setPeakingCoeffs(bq[ch][i], DSP_BAND_HZ[i], (float)gains[i], (float)sampleRate);
        }
    }
    updateBassCoeffsAndHeadroom((float)sampleRate);
    float peakDb = combinedPeakBoostDb((float)sampleRate);
    headDb = -peakDb;
    preGain = powf(10.0f, headDb / 20.0f);
    gainRampAlpha = 1.0f / (0.008f * (float)sampleRate);
    if (gainRampAlpha > 0.05f) gainRampAlpha = 0.05f;
    if (!gainsInitialized) { smoothPreGain = preGain; gainsInitialized = true; }
}

void dspSetBassMode(BassMode mode, uint32_t sampleRate) {
    if (mode < 0 || mode >= BASS_MODE_COUNT) mode = BASS_OFF;
    bassMode = mode;
    if (sampleRate == 0) sampleRate = curFs ? curFs : 44100;
    curFs = sampleRate;
    updateBassCoeffsAndHeadroom((float)sampleRate);
    float peakDb = combinedPeakBoostDb((float)sampleRate);
    headDb = -peakDb;
    preGain = powf(10.0f, headDb / 20.0f);
    gainRampAlpha = 1.0f / (0.008f * (float)sampleRate);
    if (gainRampAlpha > 0.05f) gainRampAlpha = 0.05f;
    if (!gainsInitialized) { smoothPreGain = preGain; gainsInitialized = true; }
}

BassMode dspGetBassMode() { return bassMode; }

const char* dspBassModeName(BassMode mode) {
    switch (mode) {
        case BASS_1: return "1 Warm";
        case BASS_2: return "2 Light";
        case BASS_3: return "3 Medium";
        case BASS_4: return "4 Heavy";
        case BASS_5: return "5 Deep";
        default:     return "Off";
    }
}

void dspGetGains(int8_t out[DSP_BANDS]) { memcpy(out, gains, DSP_BANDS); }
float dspHeadroomDb() { return headDb; }

void dspSetLofiMode(LofiMode mode, uint32_t sampleRate) {
    if (mode < 0 || mode >= LOFI_MODE_COUNT) mode = LOFI_OFF;
    lofiMode = mode;
    if (sampleRate == 0) sampleRate = curFs ? curFs : 44100;
    curFs = sampleRate;
    if (lofiMode != LOFI_OFF) {
        updateLofiCoeffs((float)sampleRate);
    }
}

LofiMode dspGetLofiMode() { return lofiMode; }

const char* dspLofiModeName(LofiMode mode) {
    switch (mode) {
        case LOFI_SOFT:   return "1 Soft";
        case LOFI_MEDIUM: return "2 Medium";
        case LOFI_STRONG: return "3 Strong";
        default:          return "Off";
    }
}

void dspSetSpeakerHpf(bool enabled, uint32_t sampleRate) {
    hpfEnabled = enabled;
    if (sampleRate == 0) sampleRate = 44100;
    curFs = sampleRate;
    for (int ch = 0; ch < 2; ch++) {
        setHighPassCoeffs(hpfBq[ch], 150.0f, (float)sampleRate);
    }
    updateBassCoeffsAndHeadroom((float)sampleRate);
    float peakDb = combinedPeakBoostDb((float)sampleRate);
    headDb = -peakDb;
    preGain = powf(10.0f, headDb / 20.0f);
}

bool dspGetSpeakerHpf() { return hpfEnabled; }

void dspSetReplayGainDb(float db) {
    if (db < -18.0f) db = -18.0f;
    if (db > 12.0f)  db = 12.0f;
    rgGainDb = db;
    rgGain = (db == 0.0f) ? 1.0f : powf(10.0f, db / 20.0f);
}

float dspGetReplayGainDb() { return rgGainDb; }

float dspTpdfDither() {
    return nextUniform() - nextUniform();   // [-1, +1] triangular PDF
}

void dspSetBypass(bool bypass) { dspBypass = bypass; }
bool dspGetBypass() { return dspBypass; }
void dspSetStageMask(uint8_t mask) { dspStageMask = mask; }
uint8_t dspGetStageMask() { return dspStageMask; }
uint32_t dspClipCount() { return clipCount; }
uint32_t dspLimiterHits() { return limiterHits; }
void dspResetStats() { clipCount = 0; limiterHits = 0; }

void dspTriggerFadeIn(uint32_t sampleRate) {
    if (sampleRate == 0) sampleRate = curFs ? curFs : 44100;
    fadeGain = 0.0f;
    fadeTarget = 1.0f;
    fadeStep = 1.0f / (0.006f * (float)sampleRate);
    if (fadeStep > 0.05f) fadeStep = 0.05f;
    smoothPreGain = preGain;
    gainsInitialized = true;
}

void dspProcess(int16_t* f) {
    if (dspBypass || dspStageMask == 0) return;
    const bool useLofi = (dspStageMask & DSP_STAGE_LOFI) && (lofiMode != LOFI_OFF);
    const bool useEq   = (dspStageMask & DSP_STAGE_EQ) && anyActive;
    const bool useBass = (dspStageMask & DSP_STAGE_BASS) && (bassMode != BASS_OFF);
    const bool useHpf  = (dspStageMask & DSP_STAGE_HPF) && hpfEnabled;
    const bool useRg   = (dspStageMask & DSP_STAGE_RG) && (rgGainDb != 0.0f);
    const bool useLim  = (dspStageMask & DSP_STAGE_LIMITER) != 0;
    const bool fading  = (fadeGain < 0.9999f || fadeTarget < 0.9999f);

    if (!useLofi && !useEq && !useBass && !useHpf && !useRg && !fading) return;

    if (fabsf(smoothPreGain - preGain) > 1e-5f) {
        smoothPreGain += gainRampAlpha * (preGain - smoothPreGain);
    } else {
        smoothPreGain = preGain;
    }

    float curFade = fadeGain;
    if (fadeGain < fadeTarget) {
        fadeGain += fadeStep;
        if (fadeGain > fadeTarget) fadeGain = fadeTarget;
    } else if (fadeGain > fadeTarget) {
        fadeGain -= fadeStep;
        if (fadeGain < fadeTarget) fadeGain = fadeTarget;
    }

    float s[2] = { (float)f[0], (float)f[1] };

    // Apply low-bitrate effect BEFORE the EQ and bass
    if (useLofi) {
        lofiPhaseAcc += lofiRateRatio;
        bool sampleTick = (lofiPhaseAcc >= 1.0f);
        if (sampleTick) lofiPhaseAcc -= 1.0f;
        const float step = lofiQuantStep;
        for (int ch = 0; ch < 2; ch++) {
            float pre = run(lofiPreBq[ch], s[ch]);
            if (sampleTick) {
                float dithered = pre + dspTpdfDither() * (step * 0.5f);
                float q = floorf(dithered / step + 0.5f) * step;
                if (q > 32767.0f) q = 32767.0f;
                if (q < -32768.0f) q = -32768.0f;
                lofiHeld[ch] = q;
            }
            s[ch] = run(lofiPostBq[ch], lofiHeld[ch]);
        }
    }

    const float harmAmt = (useHpf && useBass)
        ? (bassMode == BASS_HEAVY ? 0.13f : (bassMode == BASS_MEDIUM ? 0.09f : 0.05f))
        : 0.0f;

    for (int ch = 0; ch < 2; ch++) {
        float x = useRg ? (s[ch] * rgGain) : s[ch];
        if (useEq || useBass) {
            x *= smoothPreGain;
            if (useBass) x = run(bassBq[ch], x);
            if (useEq) {
                for (int k = 0; k < activeCount; k++) x = run(bq[ch][activeIdx[k]], x);
            }
        }
        if (harmAmt > 0.0f) {
            // Gentle psychoacoustic bass harmonics from <180 Hz energy for the small built-in speaker
            bassHarmLp[ch] += 0.025f * (x - bassHarmLp[ch]);
            float n = bassHarmLp[ch] * (1.0f / 32768.0f);
            float harm = (n * n * (n >= 0.0f ? 1.0f : -1.0f) * 0.7f + n * fabsf(n) * 0.3f) * 32768.0f;
            x += harm * harmAmt;
        }
        if (useHpf) {
            x = run(hpfBq[ch], x);
        }
        if (fading) x *= curFade;
        if (useLim) x = softLimit(x);
        if (fabsf(x) >= 0.5f) x += dspTpdfDither();
        if (x > 32767.0f) { clipCount++; x = 32767.0f; }
        else if (x < -32768.0f) { clipCount++; x = -32768.0f; }
        f[ch] = (int16_t)lrintf(x);
    }
}
