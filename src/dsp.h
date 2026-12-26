// SONORA audio stage: 10-band graphic EQ + combined-curve headroom + soft limiter.
// Pure C++ (no Arduino headers) so it can be unit-tested on a PC.
#pragma once
#include <stdint.h>

static const int DSP_BANDS = 10;
extern const float DSP_BAND_HZ[DSP_BANDS];          // 31, 62, 125, 250, 500, 1k, 2k, 4k, 8k, 16k
static const int DSP_GAIN_MIN = -12, DSP_GAIN_MAX = 12;   // dB per band

enum DspPreset {
    DSP_FLAT,
    DSP_SONORA_HD,
    DSP_WARM,
    DSP_FRESH_BASS,
    DSP_CLEAN,
    DSP_BASS_BOOST,
    DSP_VOCAL,
    DSP_TREBLE,
    DSP_ROCK,
    DSP_LOUDNESS,
    DSP_NIGHT,
    DSP_PRESET_COUNT
};

enum BassMode {
    BASS_OFF = 0,
    BASS_1 = 1,
    BASS_2 = 2,
    BASS_3 = 3,
    BASS_4 = 4,
    BASS_5 = 5,
    BASS_MODE_COUNT = 6,
    BASS_LIGHT = BASS_2,
    BASS_MEDIUM = BASS_3,
    BASS_HEAVY = BASS_4
};

enum LofiMode {
    LOFI_OFF = 0,
    LOFI_SOFT = 1,
    LOFI_MEDIUM = 2,
    LOFI_STRONG = 3,
    LOFI_MODE_COUNT
};

const char* dspPresetName(DspPreset p);
void dspPresetGains(DspPreset p, int8_t out[DSP_BANDS]);
void dspSetSonoraHdGains(const int8_t in[DSP_BANDS]);

void dspSetBassMode(BassMode mode, uint32_t sampleRate = 44100);
BassMode dspGetBassMode();
const char* dspBassModeName(BassMode mode);

// Set the band gains (dB, clamped to +-12) for this sample rate. Boosts reduce the
// overall level by the peak of the combined boost curve so nothing clips. All zeros
// makes dspProcess() a no-op (bit-identical audio). Preserves filter history.
void dspSetGains(const int8_t gains[DSP_BANDS], uint32_t sampleRate);
void dspGetGains(int8_t out[DSP_BANDS]);            // the clamped gains currently in effect
float dspHeadroomDb();                              // level reduction applied now (<= 0)
void dspSetLofiMode(LofiMode mode, uint32_t sampleRate = 44100);
LofiMode dspGetLofiMode();
const char* dspLofiModeName(LofiMode mode);
void dspSetSpeakerHpf(bool enabled, uint32_t sampleRate = 44100);
bool dspGetSpeakerHpf();
void dspSetReplayGainDb(float db);
float dspGetReplayGainDb();
float dspTpdfDither();

enum DspStageMask : uint8_t {
    DSP_STAGE_LOFI    = 1 << 0,
    DSP_STAGE_EQ      = 1 << 1,
    DSP_STAGE_BASS    = 1 << 2,
    DSP_STAGE_HPF     = 1 << 3,
    DSP_STAGE_LIMITER = 1 << 4,
    DSP_STAGE_RG      = 1 << 5,
    DSP_STAGE_ALL     = 0x3F
};

void dspSetBypass(bool bypass);
bool dspGetBypass();
void dspSetStageMask(uint8_t mask);
uint8_t dspGetStageMask();
uint32_t dspClipCount();
uint32_t dspLimiterHits();
void dspResetStats();

// Trigger a short (~6 ms) clickless fade-in on start/resume/seek/track-change.
void dspTriggerFadeIn(uint32_t sampleRate = 44100);

// Process one stereo frame in place.
void dspProcess(int16_t* stereoFrame);
