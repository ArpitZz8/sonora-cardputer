// SONORA animated Now Playing skins.
#pragma once
#include <M5Cardputer.h>
#include <stdint.h>

// Build-time switches for all 7 themes (set any to 0 to exclude from build)
#ifndef SONORA_THEME_PLAYER
#define SONORA_THEME_PLAYER   1
#endif
#ifndef SONORA_THEME_TERMINAL
#define SONORA_THEME_TERMINAL 1
#endif
#ifndef SONORA_THEME_DRIVE
#define SONORA_THEME_DRIVE    1
#endif
#ifndef SONORA_THEME_TRAIN
#define SONORA_THEME_TRAIN    1
#endif
#ifndef SONORA_THEME_TAPE
#define SONORA_THEME_TAPE     1
#endif
#ifndef SONORA_THEME_SCOPE
#define SONORA_THEME_SCOPE    1
#endif
#ifndef SONORA_THEME_STRINGS
#define SONORA_THEME_STRINGS  1
#endif
#ifndef SONORA_THEME_REEL
#define SONORA_THEME_REEL     1
#endif

struct SkinState {
    const char* title;      // never null
    const char* artist;     // never null (may be empty)
    const char* album;      // never null (may be empty)
    const char* folder;     // fallback folder name when artist tag is empty (never null)
    const char* statusMsg;  // non-empty when SD/music is missing (never null)
    float    progress;      // 0..1
    float    abA, abB;      // 0..1 A-B repeat markers (< 0 if unset)
    uint32_t elapsedMs;     // approximate, from byte position / played time
    uint32_t totalMs;       // estimated total track duration in ms (0 if unknown)
    int      trackNum;      // 1-based track index in queue (0 if none)
    int      trackTotal;    // total tracks in queue (0 if none)
    int      volumePct;     // 0..100
    int      batteryPct;    // 0..100, or -1 if unknown
    bool     pluggedIn;     // true if USB power is connected
    bool     playing;       // true when playing, false when paused/stopped
    bool     stopped;       // true when fully stopped
    bool     hasLyrics;     // true when lyrics are loaded for current track
    bool     abActive;      // true when A-B repeat loop is active
    bool     shuffle;       // true when shuffle is enabled
    bool     repeat;        // true when loop-one is enabled
    uint8_t  playMode;      // 0=Loop, 1=Shuffle, 2=Continuous, 3=Cont. Shuffle
    uint8_t  lofi;          // 0 = off, 1 = soft, 2 = medium, 3 = strong
    uint8_t  bassLevel;     // 0 = off, 1 = light, 2 = medium, 3 = heavy
    uint16_t bitrateKbps;   // estimated track bitrate in kbps
    const char* eqPreset;   // active EQ preset name
    const int8_t* eqGains;  // 10-band active EQ gains (-12..+12)
    const float*  eqLevels; // 10-band Goertzel levels (0..1)
    const char* nextTitle;  // next track name in real play order
    uint8_t  trainScene;    // 0 = clear, 1 = rain, 2 = snow
    bool     dayNight;      // true when Day/Night is enabled and clock is set
    uint8_t  hour24;        // 0..23 local hour
    uint8_t  minute;        // 0..59 local minute
    M5Canvas* coverThumb;   // optional 86x86 8-bit cover art sprite (null if none)
    uint32_t sleepRemSec;   // > 0 while sleep timer is active
    bool     volPopup;      // true while volume popup overlay is active
    const char* popupMsg;   // non-empty for 1s preset/effect popup (may be null)
    float    levelL, levelR;// 0..1
    float    bass;          // 0..1
    bool     beat;          // true on a bass hit
    int8_t   seekDir;       // 0=none, +1/+2=seek forward, -1/-2=seek backward
    uint32_t nowMs;
    uint32_t outputDelayMs; // real audio output delay (queued chunks + DMA) in ms
    uint32_t sampleRate;    // current audio sample rate (Hz)
    const int16_t* raw;     // circular mono history buffer (2:1 decimated)
    int      rawFrames;     // ring buffer size in samples
    int      rawWriteIdx;   // current write head in raw ring buffer
};

struct Skin {
    const char* name;
    bool (*init)(LovyanGFX* display);                       // allocate; false if out of memory
    void (*draw)(LovyanGFX* display, const SkinState& s);   // render one frame and push it
    void (*release)();                                      // free everything
};

extern const Skin SKIN_PLAYER, SKIN_TERMINAL, SKIN_DRIVE, SKIN_TRAIN, SKIN_TAPE, SKIN_SCOPE, SKIN_STRINGS, SKIN_REEL;
static const int SKIN_COUNT = SONORA_THEME_PLAYER + SONORA_THEME_TERMINAL + SONORA_THEME_DRIVE
                            + SONORA_THEME_TRAIN  + SONORA_THEME_TAPE     + SONORA_THEME_SCOPE
                            + SONORA_THEME_STRINGS + SONORA_THEME_REEL;
extern const Skin* const SKINS[SKIN_COUNT];
bool      skinIsDrive(int idx);
bool      skinIsReel(int idx);
bool      skinIsTerminal(int idx);
bool      skinIsStrings(int idx);

// Shared 240x135 RGB332 canvas (32 KB, internal RAM). Owned by skins_common.cpp.
M5Canvas* skinCanvas(LovyanGFX* display);   // creates on first use, null on failure
void      skinCanvasFree();
uint16_t  skinRgb(uint8_t r, uint8_t g, uint8_t b);
void      skinSetReveal(int width);     // 0..240; 240 = fully shown (wipe transition)
void      skinPush(LovyanGFX* display); // push the canvas honoring the reveal width
bool      driveIsAnimating();           // true while Drive road/wheels are still moving
bool      reelIsAnimating();            // true while Reel wheels are still spinning
void      sonoraAudioPump();            // pump audio decoder without starving during animations
void      skinDrawSleepOverlay(M5Canvas* c, uint32_t sleepRemSec);
void      skinDrawPlayPauseOverlay(M5Canvas* c, bool playing, uint16_t fgCol, bool drawCenterPause = true);
void      skinTrimUtf8(M5Canvas* c, char* buf, int maxW, bool ellipsis = true);
void      skinDrawScrollTitle(M5Canvas* c, const char* title, int x, int y, int maxW, int h,
                              uint32_t nowMs, uint16_t fg, bool centered = false);
