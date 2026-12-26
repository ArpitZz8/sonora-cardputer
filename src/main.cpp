#include <M5Cardputer.h>
#include <SD.h>
#include <SPI.h>
#include <Preferences.h>
#include <driver/i2s.h>
#include <string.h>
#include <new>
#include <stdlib.h>
#include <math.h>
#include "AudioFileSourceSD.h"
#include "AudioFileSourceID3.h"
#include "AudioGeneratorMP3.h"
#include "AudioGeneratorFLAC.h"

class SonoraFlacGenerator : public AudioGeneratorFLAC {
public:
    bool seekToMs(uint32_t targetMs) {
        if (!flac || !running || sampleRate == 0) return false;
        FLAC__uint64 targetSample = ((FLAC__uint64)targetMs * (FLAC__uint64)sampleRate) / 1000ULL;
        buffPtr = 0;
        buffLen = 0;
        bool ok = FLAC__stream_decoder_seek_absolute(flac, targetSample);
        if (!ok) {
            FLAC__stream_decoder_flush(flac);
        }
        return ok;
    }
};
#include "AudioGeneratorWAV.h"
#include "AudioGeneratorAAC.h"
#include "AudioOutput.h"
#include "dsp.h"
#include "skins.h"
#include "eq_screen.h"
#include "lyrics.h"
#include "self_test.h"
#ifndef SONORA_ENABLE_OPUS
#define SONORA_ENABLE_OPUS 1
#endif
#ifndef SONORA_ENABLE_GAPLESS
#define SONORA_ENABLE_GAPLESS 1
#endif
#ifndef SONORA_ENABLE_STATS
#define SONORA_ENABLE_STATS 1
#endif
#ifndef SONORA_ENABLE_WEATHER
#define SONORA_ENABLE_WEATHER 1
#endif
#ifndef SONORA_ENABLE_TERMINAL_BANDS
#define SONORA_ENABLE_TERMINAL_BANDS 1
#endif
#ifndef SONORA_ENABLE_THEME_TRANSITIONS
#define SONORA_ENABLE_THEME_TRANSITIONS 1
#endif
#ifndef SONORA_ENABLE_LYRICS
#define SONORA_ENABLE_LYRICS 1
#endif
#ifndef SONORA_ENABLE_PLAY_QUEUE
#define SONORA_ENABLE_PLAY_QUEUE 1
#endif
#ifndef SONORA_ENABLE_SEARCH_INDEX
#define SONORA_ENABLE_SEARCH_INDEX 1
#endif
#ifndef SONORA_ENABLE_RESUME_SAVE
#define SONORA_ENABLE_RESUME_SAVE 1
#endif
#ifndef SONORA_ENABLE_REPLAYGAIN
#define SONORA_ENABLE_REPLAYGAIN 1
#endif
#ifndef SONORA_ENABLE_SHAKE
#define SONORA_ENABLE_SHAKE 1
#endif
#ifndef SONORA_ENABLE_G0
#define SONORA_ENABLE_G0 1
#endif
#ifndef SONORA_ENABLE_BATT_SAVER
#define SONORA_ENABLE_BATT_SAVER 1
#endif
#ifndef SONORA_ENABLE_CRASH_LOG
#define SONORA_ENABLE_CRASH_LOG 1
#endif
#ifndef SONORA_ENABLE_AUDIO_TASK
#define SONORA_ENABLE_AUDIO_TASK 1
#endif

struct SonoraDbgFeats {
    bool termBands  = (SONORA_ENABLE_TERMINAL_BANDS != 0);
    bool lyrics     = (SONORA_ENABLE_LYRICS != 0);
    bool playQueue  = (SONORA_ENABLE_PLAY_QUEUE != 0);
    bool searchIdx  = (SONORA_ENABLE_SEARCH_INDEX != 0);
    bool stats      = (SONORA_ENABLE_STATS != 0);
    bool resumeSave = (SONORA_ENABLE_RESUME_SAVE != 0);
    bool gapless    = (SONORA_ENABLE_GAPLESS != 0);
    bool replayGain = (SONORA_ENABLE_REPLAYGAIN != 0);
    bool shake      = (SONORA_ENABLE_SHAKE != 0);
    bool battSaver  = (SONORA_ENABLE_BATT_SAVER != 0);
    bool crashLog   = (SONORA_ENABLE_CRASH_LOG != 0);
};
static SonoraDbgFeats dbgFeat;

#ifdef SONORA_DEBUG
static void sonoraDebugSerialTick() {
    if (!Serial.available()) return;
    static char cmd[64];
    static size_t pos = 0;
    while (Serial.available()) {
        char ch = (char)Serial.read();
        if (ch == '\r' || ch == '\n') {
            cmd[pos] = '\0';
            pos = 0;
            if (strncmp(cmd, "feat ", 5) == 0) {
                char* arg = cmd + 5;
                if (strcmp(arg, "list") == 0) {
                    Serial.printf("[FEAT] bands=%d lyrics=%d queue=%d idx=%d stats=%d resume=%d gap=%d rg=%d shake=%d batt=%d crash=%d\n",
                                  dbgFeat.termBands, dbgFeat.lyrics, dbgFeat.playQueue, dbgFeat.searchIdx,
                                  dbgFeat.stats, dbgFeat.resumeSave, dbgFeat.gapless, dbgFeat.replayGain,
                                  dbgFeat.shake, dbgFeat.battSaver, dbgFeat.crashLog);
                } else if (strcmp(arg, "min") == 0 || strcmp(arg, "all") == 0) {
                    bool v = (strcmp(arg, "all") == 0);
                    dbgFeat.termBands = dbgFeat.lyrics = dbgFeat.playQueue = dbgFeat.searchIdx = v;
                    dbgFeat.stats = dbgFeat.resumeSave = dbgFeat.gapless = dbgFeat.replayGain = v;
                    dbgFeat.shake = dbgFeat.battSaver = dbgFeat.crashLog = v;
                    Serial.printf("[FEAT] all=%d\n", v ? 1 : 0);
                } else {
                    char* sp = strchr(arg, ' ');
                    if (sp) {
                        *sp = '\0';
                        bool v = (atoi(sp + 1) != 0);
                        if      (strcmp(arg, "bands") == 0)  dbgFeat.termBands = v;
                        else if (strcmp(arg, "lyrics") == 0) dbgFeat.lyrics = v;
                        else if (strcmp(arg, "queue") == 0)  dbgFeat.playQueue = v;
                        else if (strcmp(arg, "idx") == 0)    dbgFeat.searchIdx = v;
                        else if (strcmp(arg, "stats") == 0)  dbgFeat.stats = v;
                        else if (strcmp(arg, "resume") == 0) dbgFeat.resumeSave = v;
                        else if (strcmp(arg, "gap") == 0)    dbgFeat.gapless = v;
                        else if (strcmp(arg, "rg") == 0)     dbgFeat.replayGain = v;
                        else if (strcmp(arg, "shake") == 0)  dbgFeat.shake = v;
                        else if (strcmp(arg, "batt") == 0)   dbgFeat.battSaver = v;
                        else if (strcmp(arg, "crash") == 0)  dbgFeat.crashLog = v;
                        Serial.printf("[FEAT] %s=%d\n", arg, v ? 1 : 0);
                    }
                }
            }
        } else if (pos + 1 < sizeof(cmd)) {
            cmd[pos++] = ch;
        }
    }
}
#endif

#if SONORA_ENABLE_OPUS
#include "opus_gen.h"
#endif
#include "shake_skip.h"
#include "keymap.h"
#if SONORA_ENABLE_STATS
#include "stats.h"
#endif
#include "skin_math.h"

static void trimCanvasText(M5Canvas* c, char* buf, int maxW) {
    size_t len = strlen(buf);
    while (len > 1 && c->textWidth(buf) > maxW) {
        len--;
        while (len > 0 && (((uint8_t)buf[len] & 0xC0) == 0x80)) len--;
        buf[len] = '\0';
    }
}

// ---------- SD pins (Cardputer ADV) ----------
static const int SD_SCK = 40, SD_MISO = 39, SD_MOSI = 14, SD_CS = 12;

// ---------- Fixed navigation keys (always active in menus) ----------
static const char KEY_UP = ';', KEY_DOWN = '.', KEY_BACK = ',', KEY_OPEN = '/';
// All other actions live in KEYMAP[] (src/keymap.h). ENTER and ` are fixed select/back.

// ---------- Directory model: one page at a time (all static, no heap) ----------
// A folder is browsed one bounded PAGE_SIZE-entry page at a time instead of being
// read into memory all at once -- a folder with thousands of files used to be
// silently truncated to the first MAX_ENTRIES (256) entries encountered in raw
// filesystem order (not even alphabetized), with no indication anything was
// missing. Paging keeps memory and per-load work bounded to PAGE_SIZE regardless
// of folder size, while still visiting (and correctly sorting) every entry across
// pages. See loadPageFromThreshold()/loadNextPage()/loadPrevPage() below.
static const int PAGE_SIZE = 64, NAME_POOL_SIZE = 8192, MAX_DEPTH = 8, MY_PATH_MAX = 256;
static const int MAX_NAME_LEN = 128;    // cap on a single filename kept as a page threshold
static const int MAX_PAGE_DEPTH = 64;   // remembered page thresholds per folder (64*PAGE_SIZE = 4096 entries deep)
static char     namePool[NAME_POOL_SIZE];
static uint16_t nameOffset[PAGE_SIZE];  // entries are stored already in sorted (folders-first, then name) order
static bool     entryIsDir[PAGE_SIZE];
static int      entryCount = 0, poolUsed = 0;   // entries on the CURRENT page only

static int      pageIndex = 0;          // 0-based page within currentPath
static bool     pageHasMore = false;    // true if another page exists after this one
static char     pageThreshName[MAX_PAGE_DEPTH][MAX_NAME_LEN];  // last entry's name on page[i]
static bool     pageThreshIsDir[MAX_PAGE_DEPTH];                // ...and whether it was a folder

static char currentPath[MY_PATH_MAX] = "/";
static int  cursor = 0, scroll = 0, depth = 0;
static int  cursorStack[MAX_DEPTH], scrollStack[MAX_DEPTH];
static int  pageStack[MAX_DEPTH];       // page index to restore per folder-stack depth

// ---------- Play queue (the album that's currently playing) ----------
static const int QUEUE_MAX = 256, QNAME_POOL = 8192;
static char     queuePool[QNAME_POOL];        // track filenames for the playing album
static uint16_t queueOffset[QUEUE_MAX];
static int      queueCount = 0, queuePoolUsed = 0;
static char     queueFolder[MY_PATH_MAX] = ""; // folder the queue came from
static int      queuePos = 0;                  // index into queue currently playing

// ---------- Layout / colours ----------
// Browser rows are drawn in a different, larger font (see FONT_BROWSER below)
// than Now Playing/Settings, which stay at the original size -- these two
// constants are sized for FreeSans9pt7b's 22px line height (+ padding).
static const int HEADER_H = 28, ROW_H = 26;
static int visibleRows = 0;

// Battery/volume icons only ever occupy y=5..15 regardless of screen -- their
// own clear-rects use this fixed height rather than HEADER_H so they can't
// bleed into whatever sits below the header on a given screen. This used to
// just reuse HEADER_H, which was fine while HEADER_H was small, but bumping
// it to 28 for the browser's bigger font meant the icon clear-rect (also 28px
// tall) started reaching down into the Now Playing artist line at y=22,
// blacking out its top few pixels a few seconds after any icon redraw fired.
static const int ICON_STRIP_H = 20;

// The browser (list + its header) is drawn a size up from everything else, to
// make the list more readable -- Now Playing and Settings stay as-is since
// their layout is already tuned and considered done. Each top-level draw
// function sets its own font explicitly at the start rather than relying on
// whatever a previous screen left active, so there's no ordering dependency.
//
// FONT_BROWSER (FreeSans9pt7b) is Latin-only -- GFXfont tables here simply
// have no CJK glyphs -- so any name containing non-ASCII bytes falls back to
// FONT_UI (Gothic, which does) via textFontFor() below rather than printing
// tofu boxes.
static const lgfx::IFont* FONT_UI      = &fonts::lgfxJapanGothic_16;
static const lgfx::IFont* FONT_BROWSER = &fonts::FreeSans9pt7b;
static bool needsRedraw = true;

// ---------- Theme ----------
// Colors used to be plain TFT_* compile-time constants; they're now fields on
// a runtime-swappable Theme struct instead, so a future "pick your own colors"
// tool can swap the whole palette without touching any drawing code -- every
// COL_* usage site below is unchanged, the macros just resolve through
// `theme` now. The battery meter doesn't get its own field -- it draws in
// COL_VOLUME (see drawBatteryMeter()) so it reads as one calm icon alongside
// the volume meter instead of a separate color that clashes with the palette.
struct Theme {
    uint16_t bg, header, headerText, folder, file, selBg, selFg, dim, play;
    uint16_t npText, volumeIcon, progressDot;
    uint16_t visMid, visHigh;
    uint16_t npBg, visIdle;
};

static constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// Warm amber/ember palette on near-black, matching the "Ember" name.
// Generated via tools/theme-editor.html, preset "Ember".
static const Theme THEME_EMBER = {
    rgb565(12, 8, 6),          // bg
    rgb565(42, 24, 14),        // header
    rgb565(245, 230, 215),     // headerText
    rgb565(255, 158, 56),      // folder
    rgb565(233, 219, 205),     // file
    rgb565(196, 88, 22),       // selBg
    rgb565(255, 244, 230),     // selFg
    rgb565(122, 98, 82),       // dim
    rgb565(130, 210, 100),     // play
    rgb565(255, 255, 255),     // npText
    rgb565(255, 255, 255),     // volumeIcon
    rgb565(255, 244, 230),     // progressDot
    rgb565(255, 255, 0),       // visMid
    rgb565(255, 0, 0),         // visHigh
    rgb565(12, 8, 6),          // npBg
    rgb565(135, 120, 110),     // visIdle
};
// Generated via tools/theme-editor.html, preset "90's Sweater".
static const Theme THEME_90S_SWEATER = {
    rgb565(160, 41, 43),       // bg
    rgb565(52, 92, 102),       // header
    rgb565(255, 242, 174),     // headerText
    rgb565(83, 11, 14),        // folder
    rgb565(255, 241, 177),     // file
    rgb565(154, 167, 140),     // selBg
    rgb565(255, 244, 230),     // selFg
    rgb565(83, 11, 14),        // dim
    rgb565(83, 11, 14),        // play
    rgb565(255, 255, 255),     // npText
    rgb565(52, 92, 102),       // volumeIcon
    rgb565(52, 92, 102),       // progressDot
    rgb565(154, 167, 140),     // visMid
    rgb565(255, 241, 178),     // visHigh
    rgb565(154, 39, 39),       // npBg
    rgb565(52, 92, 102),       // visIdle
};

// Generated via tools/theme-editor.html, preset "Aqua".
static const Theme THEME_AQUA = {
    rgb565(33, 192, 192),      // bg
    rgb565(65, 82, 214),       // header
    rgb565(1, 209, 209),       // headerText
    rgb565(0, 91, 92),         // folder
    rgb565(0, 91, 92),         // file
    rgb565(65, 82, 214),       // selBg
    rgb565(255, 244, 230),     // selFg
    rgb565(0, 173, 174),       // dim
    rgb565(65, 82, 214),       // play
    rgb565(65, 82, 214),       // npText
    rgb565(65, 82, 214),       // volumeIcon
    rgb565(65, 82, 214),       // progressDot
    rgb565(125, 134, 202),     // visMid
    rgb565(176, 212, 212),     // visHigh
    rgb565(2, 9, 44),          // npBg
    rgb565(47, 61, 117),       // visIdle
};
// Generated via tools/theme-editor.html, preset "Honey".
static const Theme THEME_HONEY = {
    rgb565(249, 223, 118),     // bg
    rgb565(255, 199, 33),      // header
    rgb565(137, 81, 42),       // headerText
    rgb565(137, 81, 42),       // folder
    rgb565(137, 81, 42),       // file
    rgb565(137, 81, 42),       // selBg
    rgb565(255, 244, 230),     // selFg
    rgb565(137, 81, 42),       // dim
    rgb565(137, 81, 42),       // play
    rgb565(137, 81, 42),       // npText
    rgb565(137, 81, 42),       // volumeIcon
    rgb565(137, 81, 42),       // progressDot
    rgb565(255, 199, 33),      // visMid
    rgb565(255, 252, 207),     // visHigh
    rgb565(249, 223, 118),     // npBg
    rgb565(249, 223, 118),     // visIdle
};
// Generated via tools/theme-editor.html, preset "Moody".
static const Theme THEME_MOODY = {
    rgb565(12, 8, 6),          // bg
    rgb565(93, 79, 79),        // header
    rgb565(210, 208, 209),     // headerText
    rgb565(152, 134, 134),     // folder
    rgb565(233, 219, 205),     // file
    rgb565(152, 134, 134),     // selBg
    rgb565(255, 244, 230),     // selFg
    rgb565(152, 134, 134),     // dim
    rgb565(93, 79, 79),        // play
    rgb565(255, 255, 255),     // npText
    rgb565(255, 255, 255),     // volumeIcon
    rgb565(255, 244, 230),     // progressDot
    rgb565(152, 134, 134),     // visMid
    rgb565(210, 208, 209),     // visHigh
    rgb565(12, 8, 6),          // npBg
    rgb565(8, 8, 0),           // visIdle
};
// Generated via tools/theme-editor.html, preset "Terminal Green".
static const Theme THEME_TERMINAL_GREEN = {
    rgb565(12, 8, 6),          // bg
    rgb565(0, 0, 0),           // header
    rgb565(0, 235, 16),        // headerText
    rgb565(0, 235, 16),        // folder
    rgb565(0, 235, 16),        // file
    rgb565(0, 235, 16),        // selBg
    rgb565(0, 0, 0),           // selFg
    rgb565(10, 189, 22),       // dim
    rgb565(0, 235, 16),        // play
    rgb565(0, 235, 16),        // npText
    rgb565(0, 235, 16),        // volumeIcon
    rgb565(0, 235, 16),        // progressDot
    rgb565(0, 148, 10),        // visMid
    rgb565(0, 82, 5),          // visHigh
    rgb565(12, 8, 6),          // npBg
    rgb565(0, 0, 0),           // visIdle
};

// Inspired by the celebrated "Tokyo Night" theme (enkia).
static const Theme THEME_TOKYO_NIGHT = {
    rgb565(26, 27, 38),        // bg           #1a1b26
    rgb565(22, 22, 30),        // header       #16161e (statusline)
    rgb565(192, 202, 245),     // headerText   #c0caf5
    rgb565(125, 207, 255),     // folder       #7dcfff (cyan)
    rgb565(192, 202, 245),     // file         #c0caf5
    rgb565(51, 70, 124),       // selBg        #33467c (selection)
    rgb565(192, 202, 245),     // selFg        #c0caf5
    rgb565(86, 95, 137),       // dim          #565f89 (comment)
    rgb565(158, 206, 106),     // play         #9ece6a (green)
    rgb565(192, 202, 245),     // npText       #c0caf5
    rgb565(122, 162, 247),     // volumeIcon   #7aa2f7 (blue)
    rgb565(187, 154, 247),     // progressDot  #bb9af7 (magenta)
    rgb565(224, 175, 104),     // visMid       #e0af68 (yellow)
    rgb565(247, 118, 142),     // visHigh      #f7768e (red)
    rgb565(22, 22, 30),        // npBg         #16161e
    rgb565(41, 46, 66),        // visIdle      #292e42 (line highlight)
};

// Inspired by the classic "Amber on Black" CRT phosphor look.
static const Theme THEME_AMBER = {
    rgb565(0, 0, 0),           // bg           #000000
    rgb565(16, 10, 0),         // header       #100a00 (faint amber tint)
    rgb565(255, 176, 0),       // headerText   #ffb000 (amber phosphor)
    rgb565(255, 176, 0),       // folder       #ffb000
    rgb565(255, 176, 0),       // file         #ffb000
    rgb565(64, 44, 0),         // selBg        #402c00
    rgb565(0, 0, 0),           // selFg        black on amber
    rgb565(128, 88, 0),        // dim          #805800
    rgb565(255, 176, 0),       // play         #ffb000
    rgb565(255, 176, 0),       // npText       #ffb000
    rgb565(255, 176, 0),       // volumeIcon   #ffb000
    rgb565(255, 200, 80),      // progressDot  lighter amber
    rgb565(255, 176, 0),       // visMid       #ffb000
    rgb565(255, 220, 128),     // visHigh      brightest amber
    rgb565(0, 0, 0),           // npBg         #000000
    rgb565(40, 28, 0),         // visIdle      #281c00
};

// "iPuter" -- classic click-wheel-era iPod look: white body, black text, a
// blue banner/selection accent. Exact palette from the user's own
// browser-based theme editor (tools/theme-editor.html), not hand-guessed.
static const Theme THEME_IPUTER = {
    rgb565(237, 237, 237),// bg          -- browser screen background
    rgb565(197, 199, 201),// header      -- top bar fill + settings box fill
    rgb565(0, 0, 0),      // headerText  -- title text on the header bar
    rgb565(0, 0, 0),      // folder      -- folder rows in the browser list
    rgb565(0, 0, 0),      // file        -- track rows in the browser list
    rgb565(47, 148, 232), // selBg       -- highlighted row pill background
    rgb565(255, 244, 230),// selFg       -- text on the highlighted row
    rgb565(89, 89, 89),   // dim         -- empty-folder note, title/album lines, progress line
    rgb565(40, 148, 232), // play        -- amplitude bars, bottom ~60% of each column
    rgb565(0, 0, 0),      // npText      -- the bright top line (artist name)
    rgb565(0, 0, 0),      // volumeIcon  -- speaker glyph + lit bars
    rgb565(47, 148, 232), // progressDot -- scrub-position marker on the progress line
    rgb565(95, 175, 236), // visMid      -- amplitude bars, ~60-85% of each column
    rgb565(157, 199, 231),// visHigh     -- amplitude bars, top ~15% of each column
    rgb565(237, 237, 237),// npBg        -- Now Playing's own background (independent of Browser)
    rgb565(197, 199, 201),// visIdle     -- unlit segments when there's no sound
};

// All available themes, cycled from Settings -> Theme; Ember is always the
// default at boot (index 0), regardless of what's added after it.
static const Theme* const THEME_LIST[] = { &THEME_EMBER, &THEME_90S_SWEATER, &THEME_AQUA, &THEME_HONEY, &THEME_MOODY, &THEME_TERMINAL_GREEN,
    &THEME_TOKYO_NIGHT, &THEME_AMBER, &THEME_IPUTER };
static const char* THEME_LABELS[] = { "Ember", "90's Sweater", "Aqua", "Honey", "Moody", "Terminal Green",
    "Tokyo Night", "Amber on Black", "iPuter" };
static const int THEME_COUNT = sizeof(THEME_LIST) / sizeof(THEME_LIST[0]);

// User themes loaded from /themes/*.json on SD at boot (see loadCustomThemes()
// near setup(), below -- it needs SD/File which aren't declared yet up here).
// Appended after the built-in list rather than replacing anything in it.
static const int MAX_CUSTOM_THEMES = 12;
static Theme customThemes[MAX_CUSTOM_THEMES];
static char customThemeNames[MAX_CUSTOM_THEMES][24];
static int customThemeCount = 0;

static int totalThemeCount() { return THEME_COUNT + customThemeCount; }
static const char* themeLabelAt(int idx) {
    return (idx < THEME_COUNT) ? THEME_LABELS[idx] : customThemeNames[idx - THEME_COUNT];
}
static const Theme& themeAt(int idx) {
    return (idx < THEME_COUNT) ? *THEME_LIST[idx] : customThemes[idx - THEME_COUNT];
}

static Theme theme = THEME_EMBER;

#define COL_BG          theme.bg
#define COL_HEADER      theme.header
#define COL_FOLDER      theme.folder
#define COL_FILE        theme.file
#define COL_SEL_BG      theme.selBg
#define COL_SEL_FG      theme.selFg
#define COL_DIM         theme.dim
#define COL_PLAY        theme.play
#define COL_NP_TEXT     theme.npText
#define COL_VOLUME      theme.volumeIcon
#define COL_PROGRESS    theme.progressDot
#define COL_VIS_MID     theme.visMid
#define COL_VIS_HIGH    theme.visHigh
#define COL_NP_BG       theme.npBg
#define COL_VIS_IDLE    theme.visIdle

// ---------- Playback state ----------
static uint32_t skinElapsedMs = 0;   // SONORA: played time for the skins; reset on every track start, not seek-aware
static uint32_t curTotalMs = 0;      // SONORA: estimated total duration of current track in ms
// A-B repeat state (0=off, 1=A set, 2=A-B looping)
static int      abState = 0;
static float    abFracA = -1.0f, abFracB = -1.0f;
static uint32_t abMsA = 0, abMsB = 0;
static uint32_t abByteA = 0, abByteB = 0;
enum PlayState { STOPPED, PLAYING, PAUSED };
static PlayState playState = STOPPED;
static char nowPlaying[64] = "";
static int  volume = 50;                       // 0..255 (~20%)
enum PlayMode : uint8_t {
    PM_LOOP = 0,
    PM_SHUFFLE = 1,
    PM_CONTINUOUS = 2,
    PM_CONT_SHUFFLE = 3,
    PM_FOLDER = 4,
    PM_COUNT
};
static const char* playModeLabels[PM_COUNT] = { "Loop", "Shuffle", "Continuous", "Cont. Shuffle", "Folder" };
static const char* playModeShort[PM_COUNT]  = { "LP", "SH", "CT", "CS", "FD" };
static PlayMode playMode = PM_CONTINUOUS;
static inline bool isShufflePlayMode() { return playMode == PM_SHUFFLE || playMode == PM_CONT_SHUFFLE; }
static LofiMode lofiMode = LOFI_OFF;
static bool replayGainEnabled = false;
static uint8_t trainSceneMode = 0;   // 0 = clear, 1 = rain, 2 = snow
static bool shakeSkipEnabled = false;
static ShakeSensitivity shakeSens = SHAKE_SENS_MED;
static ShakeSkipDetector shakeSkip;
static float curTrackRgDb = 0.0f;
static bool sdMissing = false;
static bool noMusicFound = false;
static uint32_t volPopupUntil = 0;
static uint32_t volSaveAt = 0;
static uint32_t skinPopupUntil = 0;
static char skinPopupMsg[32] = "";
static char savedLastFolder[MY_PATH_MAX] = "";
static char savedLastTrack[64] = "";
static uint32_t trackListenMs = 0;
static bool     trackPlayCounted = false;
static bool     statsConfirmReset = false;
static inline void freeArtSprites() {}
static void showToast(const char* msg, uint32_t durMs = 1400);
static TaskHandle_t audioTaskHandle = nullptr;
static TaskHandle_t imuTaskHandle = nullptr;
static volatile uint32_t underrunCount = 0;

static void drawStatsScreen() {
    auto &d = M5Cardputer.Display;
    M5Canvas* c = skinCanvas(&d);
    if (!c) { freeArtSprites(); c = skinCanvas(&d); }
    if (!c) { showToast("Low memory!", 2000); return; }
    const int W = 240, H = 135;
    c->fillScreen(skinRgb(12, 8, 24));
    c->fillRect(0, 0, W, 16, skinRgb(24, 14, 48));
    c->drawFastHLine(0, 16, W, skinRgb(0, 229, 255));
    c->setFont(&fonts::Font0);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(255, 43, 214));
    c->drawString("LISTENING STATS", 4, 4);
#if !SONORA_ENABLE_STATS
    c->setTextDatum(middle_center);
    c->setTextColor(skinRgb(150, 150, 180));
    c->drawString("Stats disabled at build time", W / 2, 70);
    skinSetReveal(240);
    skinPush(&d);
    return;
#else
    c->setTextDatum(top_right);
    c->setTextColor(skinRgb(0, 229, 255));
    c->drawString("ENT reset   ` back", W - 4, 4);

    uint32_t sec = gStats.totalListenSec;
    uint32_t hrs = sec / 3600;
    uint32_t mins = (sec % 3600) / 60;
    uint32_t s = sec % 60;
    char totBuf[32];
    snprintf(totBuf, sizeof totBuf, "Total: %luh %02lum %02lus", (unsigned long)hrs, (unsigned long)mins, (unsigned long)s);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(255, 220, 80));
    c->drawString(totBuf, 4, 21);

    c->setTextColor(skinRgb(0, 229, 255));
    c->drawString("Most played:", 4, 34);
    for (int i = 0; i < 3 && i < (int)gStats.trackCount; i++) {
        char line[60];
        snprintf(line, sizeof line, "%dx %s", (int)gStats.tracks[i].plays, gStats.tracks[i].name);
        trimCanvasText(c, line, W - 12);
        c->setTextColor(skinRgb(220, 220, 240));
        c->drawString(line, 6, 44 + i * 11);
    }

    c->setTextColor(skinRgb(255, 43, 214));
    c->drawString("Recent:", 4, 80);
    for (int i = 0; i < 3 && i < (int)gStats.recentCount; i++) {
        char st[48];
        strncpy(st, gStats.recent[i], sizeof(st) - 1);
        st[sizeof(st) - 1] = '\0';
        trimCanvasText(c, st, W - 12);
        c->setTextColor(skinRgb(190, 195, 220));
        c->drawString(st, 6, 90 + i * 11);
    }

    if (statsConfirmReset) {
        c->fillRoundRect(20, 46, W - 40, 42, 5, skinRgb(10, 4, 22));
        c->drawRoundRect(20, 46, W - 40, 42, 5, skinRgb(255, 43, 214));
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(255, 255, 255));
        c->drawString("Reset all listening stats?", W / 2, 60);
        c->setTextColor(skinRgb(0, 229, 255));
        c->drawString("ENT: Yes   `: Cancel", W / 2, 74);
    }
    skinSetReveal(240);
    skinPush(&d);
#endif
}

static uint32_t savedLastPos = 0;
static const int sleepOptions[] = { 0, 15, 30, 60 };
static int sleepOptIdx = 0;
static uint32_t sleepUntilMs = 0;
static bool sleepFading = false;
static uint32_t sleepFadeStartMs = 0;

enum UiMode { MODE_BROWSER, MODE_SETTINGS, MODE_SKIN, MODE_EQ, MODE_LYRICS, MODE_HELP, MODE_SEARCH, MODE_FAVS, MODE_GUIDE, MODE_CONTROLS, MODE_PROBLEMS, MODE_QUEUE, MODE_STATS, MODE_SHAKE_TEST, MODE_SET_TIME, MODE_PICKER };
static UiMode uiMode = MODE_SKIN;

// Central screen history stack (Home = MODE_SKIN)
static const int NAV_STACK_MAX = 12;
static UiMode navModeStack[NAV_STACK_MAX];
static int    navSkinStack[NAV_STACK_MAX];
static int    navDepth = 0;
static void   navClear() { navDepth = 0; }
static UiMode navPreviousMode() { return navDepth > 0 ? navModeStack[navDepth - 1] : MODE_SKIN; }
static void   navPush(UiMode target);
static void   navBack();
static void   navJumpHome();
static bool   dismissTopPopup();

// ---------- Settings ----------
// Persisted to NVS (ESP32's flash-backed key/value store, via the Preferences
// library) so they survive a reboot -- see loadSettings()/saveSettings() near
// setup(), below. More settings are expected to be added here over time.
// Replaced old separate repeat & album-end settings with unified PlayMode (Q)

static const uint8_t  backlightValues[] = { 64, 128, 192, 255 };
static const char*    backlightLabels[] = { "25%", "50%", "75%", "100%" };
static const int BACKLIGHT_COUNT = sizeof(backlightValues) / sizeof(backlightValues[0]);
static int settingBacklightIdx = BACKLIGHT_COUNT - 1;   // default 100%

static const uint32_t screenOffTimeoutMs[] = { 0, 10000, 30000, 60000 };
static const char*    screenOffLabels[]    = { "Never", "10 sec", "30 sec", "60 sec" };
static const int SCREEN_OFF_COUNT = sizeof(screenOffTimeoutMs) / sizeof(screenOffTimeoutMs[0]);
static int settingScreenOffIdx = 2;   // default 30 sec

static int settingThemeIdx = 0;   // default Ember (THEME_LIST[0])

// Off by default -- screenshot capture reads the framebuffer back over SPI
// (see saveScreenshot()), which most people flashing this will never use,
// so it shouldn't be live by default just because the 'c' key happens to be
// otherwise unbound.
static const char* onOffLabels[] = { "Off", "On" };
static bool settingScreenshotsEnabled = false;

// External I2S DAC (e.g. a UDA1334A breakout) on the second, otherwise-free
// I2S peripheral -- see AudioOutputM5Speaker::flush() and initExtI2S()
// further down. Defaults to the onboard speaker; nothing about the external
// path is auto-detected (the DAC has no way to signal it's connected), so
// this is purely a user choice.
enum AudioOutputMode { AUDIO_OUT_SPEAKER, AUDIO_OUT_HEADPHONES, AUDIO_OUT_EXTERNAL, AUDIO_OUT_MODE_COUNT };
static const char* audioOutputLabels[AUDIO_OUT_MODE_COUNT] = { "Speaker", "Headphones", "External DAC" };
static AudioOutputMode settingAudioOutput = AUDIO_OUT_SPEAKER;

enum BattSaverMode { BATT_SAVER_AUTO, BATT_SAVER_ON, BATT_SAVER_OFF, BATT_SAVER_MODE_COUNT };
static const char* battSaverLabels[BATT_SAVER_MODE_COUNT] = { "Auto", "On", "Off" };
static BattSaverMode settingBattSaver = BATT_SAVER_AUTO;
static bool battSaverActive = false;
static bool battSaverNotified = false;

static const int SETTINGS_COUNT = 25;
static bool dayNightEnabled = true;
static uint8_t setTimeHour = 12, setTimeMin = 0, setTimeField = 0;
static char musicFolder[MY_PATH_MAX] = "";
static bool musicFolderMissing = false;
static bool musicFolderEmpty = false;
static bool askFolderAtStart = false;
static bool includeSubfolders = true;
static bool pickerAtStartup = false;
static volatile bool indexBuilding = false;
static volatile uint8_t indexProgressPct = 0;
static volatile bool indexOverLimit = false;
static const int INDEX_MAX_SONGS = 5000;
static bool opusEnabled = true;

static void ensureSonoraDir() {
    if (!SD.exists("/.sonora")) SD.mkdir("/.sonora");
}

static bool isHiddenOrSystemDir(const char* nm) {
    if (!nm || !nm[0] || nm[0] == '.') return true;
    if (strcasecmp(nm, "System Volume Information") == 0) return true;
    if (strcasecmp(nm, "$RECYCLE.BIN") == 0) return true;
    if (strcasecmp(nm, "FOUND.000") == 0) return true;
    if (strcasecmp(nm, "LOST.DIR") == 0) return true;
    if (strcasecmp(nm, "RECYCLER") == 0) return true;
    return false;
}

static File sonoraOpenDir(const char* path) {
    Serial.printf("[DIR_OPEN] %s\n", path ? path : "");
    return SD.open(path);
}
static bool gaplessEnabled = true;
static bool bootPendingLoad = false;
static bool bootWasCrash = false;

static volatile uint32_t lastFrameRenderMs = 0;
static volatile uint32_t loopMaxUs = 0;
static uint32_t settingsSaveAt = 0;
static bool settingsSavePending = false;
static uint32_t shuffleSaveAt = 0;
static bool shuffleSavePending = false;
static uint32_t skipKeyPressMs = 0;
static uint32_t navSwitchStartMs = 0;
static bool     navSwitchTimingPending = false;
static void saveSettings();
static void saveShuffleState();
static void markSettingsDirty() { settingsSavePending = true; settingsSaveAt = millis() + 3000; }
static void markShuffleDirty()  { shuffleSavePending  = true; shuffleSaveAt  = millis() + 4000; }
static void flushPendingSettings() {
    if (settingsSavePending || volSaveAt) {
        settingsSavePending = false;
        volSaveAt = 0;
        saveSettings();
    }
    if (shuffleSavePending) {
        shuffleSavePending = false;
        saveShuffleState();
    }
}

static void sonoraSdLogOp(const char* op, const char* file, uint32_t ms) {
    if (ms >= 50) {
        Serial.printf("[SD_SLOW] op=%s file=%s ms=%lu heap=%u maxblk=%u\n",
                      op ? op : "?", file ? file : "-", (unsigned long)ms,
                      (unsigned)ESP.getFreeHeap(),
                      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    }
}

static void sonoraLogAllocFail(const char* what) {
    Serial.printf("[ALLOC_FAIL] what=%s free=%u maxblk=%u\n",
                  what ? what : "?", (unsigned)ESP.getFreeHeap(),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
}

struct LoopStallTracker {
    struct Sec { const char* name; uint32_t ms; };
    Sec secs[16];
    int count = 0;
    uint32_t loopStart = 0;
    uint32_t curStart = 0;
    const char* curName = "start";
    const char* worstName = "start";
    uint32_t worstMs = 0;
    void begin() {
        count = 0;
        loopStart = millis();
        curStart = loopStart;
        curName = "start";
        worstName = "start";
        worstMs = 0;
    }
    void mark(const char* next) {
        uint32_t now = millis();
        uint32_t dt = now - curStart;
        if (dt > worstMs) { worstMs = dt; worstName = curName; }
        if (count < 16 && dt >= 10) {
            secs[count].name = curName;
            secs[count].ms = dt;
            count++;
        }
        curName = next;
        curStart = now;
    }
    void finish(const char* scr, const char* key) {
        mark("end");
        uint32_t total = millis() - loopStart;
#ifdef SONORA_DEBUG
        const uint32_t thresh = 50;
#else
        const uint32_t thresh = 100;
#endif
        if (total >= thresh) {
            Serial.printf("[STALL] loop=%lums worst=%s(%lums) scr=%s key=%s heap=%u maxblk=%u",
                          (unsigned long)total, worstName, (unsigned long)worstMs,
                          scr ? scr : "?", key ? key : "?",
                          (unsigned)ESP.getFreeHeap(),
                          (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
            for (int i = 0; i < count; i++) {
                Serial.printf(" %s=%lums", secs[i].name, (unsigned long)secs[i].ms);
            }
            Serial.println();
        }
    }
};
static LoopStallTracker loopStall;
static const char* volatile testLastStep = "boot";
#ifdef SONORA_TEST
#define STALL_MARK(x) do { testLastStep = (x); loopStall.mark(x); } while (0)
#else
#define STALL_MARK(x) loopStall.mark(x)
#endif

static void sonoraSdLock();
static void sonoraSdUnlock();
struct SdLockGuard {
    SdLockGuard()  { sonoraSdLock(); }
    ~SdLockGuard() { sonoraSdUnlock(); }
};

static char lastScreenTag[24] = "BOOT";
static char lastActionTag[24] = "init";
static char lastKeyTag[16]    = "-";
static uint32_t lastCrashTrackSaveMs = 0;
static bool crashTrackSavedForCur = true;

struct SonoraRtcLog {
    uint32_t magic;
    uint32_t resetReason;
    uint32_t freeHeap;
    uint32_t minFreeHeap;
    uint32_t maxBlock;
    uint32_t astk;
    uint32_t istk;
    uint32_t mstk;
    uint32_t underruns;
    uint32_t uptimeMs;
    char     lastScreen[24];
    char     lastKey[16];
    char     lastTrack[64];
};
#include "esp_private/panic_internal.h"
#include "esp_debug_helpers.h"
#include "xtensa/xtruntime.h"

SET_LOOP_TASK_STACK_SIZE(12288);

struct SonoraPanicRtc {
    uint32_t magic;
    int32_t  core;
    uint32_t pc;
    uint32_t bt[10];
    uint8_t  btCount;
};
static const uint32_t PANIC_RTC_MAGIC = 0x50414E43u;
RTC_NOINIT_ATTR static SonoraPanicRtc rtcPanic;
static const uint32_t CRASH_MARKER_MAGIC = 0x43524D4Bu;
RTC_NOINIT_ATTR static uint32_t rtcCrashMarkerMagic;
RTC_NOINIT_ATTR static char     rtcCrashMarkerTrack[MY_PATH_MAX];

extern "C" void __real_esp_panic_handler(panic_info_t* info);
extern "C" void __wrap_esp_panic_handler(panic_info_t* info) {
    rtcPanic.magic = PANIC_RTC_MAGIC;
    rtcPanic.core = info ? info->core : -1;
    rtcPanic.pc = (info && info->addr) ? (uint32_t)(uintptr_t)info->addr : 0;
    rtcPanic.btCount = 0;
    if (info && info->frame) {
        const XtExcFrame* xf = (const XtExcFrame*)info->frame;
        esp_backtrace_frame_t stk = { .pc = (uint32_t)xf->pc, .sp = (uint32_t)xf->a1, .next_pc = (uint32_t)xf->a0, .exc_frame = (void*)xf };
        if (stk.pc && rtcPanic.btCount < 10) rtcPanic.bt[rtcPanic.btCount++] = esp_cpu_process_stack_pc(stk.pc);
        bool corrupted = false;
        while (rtcPanic.btCount < 10 && stk.next_pc != 0 && !corrupted) {
            if (!esp_backtrace_get_next_frame(&stk)) { corrupted = true; break; }
            if (stk.pc) rtcPanic.bt[rtcPanic.btCount++] = esp_cpu_process_stack_pc(stk.pc);
        }
    }
    __real_esp_panic_handler(info);
}

static const uint32_t RTC_LOG_MAGIC = 0x534F4E52u;
RTC_NOINIT_ATTR static SonoraRtcLog rtcLog;
static bool rtcCrashPendingSdSave = false;
static SonoraRtcLog prevCrashRtcLog = {};

static const char* resetReasonName(esp_reset_reason_t r) {
    switch (r) {
        case ESP_RST_POWERON:  return "POWERON";
        case ESP_RST_SW:       return "SW";
        case ESP_RST_PANIC:    return "PANIC";
        case ESP_RST_INT_WDT:  return "INT_WDT";
        case ESP_RST_TASK_WDT: return "TASK_WDT";
        case ESP_RST_WDT:      return "WDT";
        case ESP_RST_BROWNOUT: return "BROWNOUT";
        case ESP_RST_SDIO:     return "SDIO";
        default:               return "OTHER";
    }
}

static void sonoraSaveBreadcrumb(const char* screen, const char* action, bool writeSd = false) {
    if (screen) { strncpy(lastScreenTag, screen, sizeof(lastScreenTag) - 1); lastScreenTag[sizeof(lastScreenTag) - 1] = '\0'; }
    if (action) { strncpy(lastActionTag, action, sizeof(lastActionTag) - 1); lastActionTag[sizeof(lastActionTag) - 1] = '\0'; }
    uint32_t fh  = ESP.getFreeHeap();
    uint32_t mfh = ESP.getMinFreeHeap();
    uint32_t mb  = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t astk = audioTaskHandle ? (uint32_t)(uxTaskGetStackHighWaterMark(audioTaskHandle) * sizeof(StackType_t)) : 0;
    uint32_t istk = imuTaskHandle   ? (uint32_t)(uxTaskGetStackHighWaterMark(imuTaskHandle)   * sizeof(StackType_t)) : 0;
    uint32_t mstk = (uint32_t)(uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t));

    rtcLog.magic       = RTC_LOG_MAGIC;
    rtcLog.freeHeap    = fh;
    rtcLog.minFreeHeap = mfh;
    rtcLog.maxBlock    = mb;
    rtcLog.astk        = astk;
    rtcLog.istk        = istk;
    rtcLog.mstk        = mstk;
    rtcLog.underruns   = underrunCount;
    rtcLog.uptimeMs    = millis();
    strncpy(rtcLog.lastScreen, lastScreenTag, sizeof(rtcLog.lastScreen) - 1);
    rtcLog.lastScreen[sizeof(rtcLog.lastScreen) - 1] = '\0';
    strncpy(rtcLog.lastKey, lastKeyTag, sizeof(rtcLog.lastKey) - 1);
    rtcLog.lastKey[sizeof(rtcLog.lastKey) - 1] = '\0';
    strncpy(rtcLog.lastTrack, nowPlaying, sizeof(rtcLog.lastTrack) - 1);
    rtcLog.lastTrack[sizeof(rtcLog.lastTrack) - 1] = '\0';

    if (writeSd && !sdMissing) {
        SdLockGuard lk;
        ensureSonoraDir();
        File chk = SD.open("/.sonora/sonora_log.txt", FILE_READ);
        bool tooBig = (chk && chk.size() > 8192);
        if (chk) chk.close();
        if (tooBig) SD.remove("/.sonora/sonora_log.txt");
        File f = SD.open("/.sonora/sonora_log.txt", FILE_APPEND);
        if (f) {
            f.printf("+%lums scr=%s key=%s act=%s heap=%u min=%u maxblk=%u astk=%u istk=%u mstk=%u trk=%s\n",
                     (unsigned long)millis(), lastScreenTag, lastKeyTag, lastActionTag,
                     (unsigned)fh, (unsigned)mfh, (unsigned)mb,
                     (unsigned)astk, (unsigned)istk, (unsigned)mstk, nowPlaying);
            f.flush();
            f.close();
        }
    }
}

static void sonoraLogMem(const char* tag) {
    sonoraSaveBreadcrumb(tag, lastActionTag, false);
#ifdef SONORA_DEBUG
    bool heapOk = heap_caps_check_integrity_all(true);
    if (!heapOk) Serial.println("[HEAP_ERR] integrity check failed!");
#endif
    Serial.printf("[+%lums] %s | heap=%u min=%u maxblk=%u astk=%u istk=%u mstk=%u key=%s\n",
                  (unsigned long)millis(), tag,
                  (unsigned)rtcLog.freeHeap, (unsigned)rtcLog.minFreeHeap, (unsigned)rtcLog.maxBlock,
                  (unsigned)rtcLog.astk, (unsigned)rtcLog.istk, (unsigned)rtcLog.mstk, lastKeyTag);
}
static int settingsCursor = 0;

// Rows visible at once in the settings box -- SETTINGS_COUNT no longer fits
// the whole list on screen at once (5 rows * ROW_H would be taller than the
// 135px display), so it scrolls like the browser list does, just over a
// much shorter list.
static const int SETTINGS_VISIBLE = 3;
static int settingsScroll = 0;

static Preferences settingsPrefs;
static const int EQ_GOERTZEL_N = 1536;   // ~35ms @ 44.1kHz (long enough for 31 Hz)
static int16_t       eqMonoBuf[EQ_GOERTZEL_N];
static volatile int  eqMonoIdx = 0;
static volatile bool eqMonoReady = false;
static volatile bool eqAnalyzeActive = false;
static uint32_t      eqAnalyzeRate = 44100;
static float         eqBandLevels[DSP_BANDS] = {};

static void updateEqGoertzel() {
    if (!eqMonoReady) return;
    static uint32_t cachedFs = 0;
    static float    cachedCoeff[DSP_BANDS] = {};
    static bool     cachedValid[DSP_BANDS] = {};
    uint32_t curRate = eqAnalyzeRate ? eqAnalyzeRate : 44100;
    float fs = (float)curRate;
    if (curRate != cachedFs) {
        cachedFs = curRate;
        for (int b = 0; b < DSP_BANDS; b++) {
            float f = DSP_BAND_HZ[b];
            cachedValid[b] = (f < fs * 0.45f);
            if (cachedValid[b]) {
                cachedCoeff[b] = 2.0f * cosf(2.0f * (float)M_PI * f / fs);
            }
        }
    }
    const float invNorm = 1.0f / ((float)EQ_GOERTZEL_N * 0.5f * 32768.0f);
    for (int b = 0; b < DSP_BANDS; b++) {
        if (!cachedValid[b]) { eqBandLevels[b] = 0.0f; continue; }
        const float coeff = cachedCoeff[b];
        float q0 = 0.0f, q1 = 0.0f, q2 = 0.0f;
        for (int i = 0; i < EQ_GOERTZEL_N; i++) {
            q0 = coeff * q1 - q2 + (float)eqMonoBuf[i];
            q2 = q1;
            q1 = q0;
        }
        float magSq = q1 * q1 + q2 * q2 - q1 * q2 * coeff;
        float mag = sqrtf(magSq > 0.0f ? magSq : 0.0f) * invNorm;
        float lvl = sqrtf(mag * 4.5f);
        if (lvl > 1.0f) lvl = 1.0f;
        eqBandLevels[b] = lvl;
    }
    eqMonoIdx = 0;
    eqMonoReady = false;
}

static const int CUSTOM_EQ_SLOTS = 3;
static const int EQ_MANUAL = DSP_PRESET_COUNT + CUSTOM_EQ_SLOTS;
static int8_t  eqGains[DSP_BANDS] = {};                // SONORA 10-band EQ, dB per band
static int8_t  customEqSlots[CUSTOM_EQ_SLOTS][DSP_BANDS] = {};
static uint8_t customBassSlots[CUSTOM_EQ_SLOTS] = { BASS_OFF, BASS_OFF, BASS_OFF };
static int     eqPreset = DSP_SONORA_HD;               // DspPreset, Custom 1..3, or EQ_MANUAL
static BassMode bassMode = BASS_LIGHT;
static int     eqSaveSlot = 0;                         // 0..2 target slot for hold-Enter save
static char    eqNotice[32] = "";
static uint32_t eqNoticeUntil = 0;
static int     eqSel = 0;                              // selected band on the EQ screen
static int     activeSkin = 0;                         // SONORA: last-used skin, remembered

// Called once at boot, before the theme index is validated against
// totalThemeCount() (custom themes from SD haven't loaded yet at that
// point -- see setup()). Backlight/screen-off/album-end are clamped here
// since their bounds are fixed at compile time either way.
static bool safeMode = false;
static uint8_t crashCount = 0;
static bool crashClearedAfter1Min = false;
static char lastCrashTrack[MY_PATH_MAX] = "";
static const int MAX_PROBLEM_FILES = 16;
static char problemFiles[MAX_PROBLEM_FILES][96];
static int  problemFileCount = 0;
static int  problemCursor = 0;

static void sonoraSdLock();
static void sonoraSdUnlock();
static void freeArtSprites();
static const char* baseName(const char* p);

static bool isCrashResetReason(esp_reset_reason_t r) {
    return r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT ||
           r == ESP_RST_WDT   || r == ESP_RST_BROWNOUT;
}

static void loadProblemFiles() {
    problemFileCount = 0;
    sonoraSdLock();
    File f = SD.open("/.sonora/problem_files.txt", FILE_READ);
    if (!f) f = SD.open("/problem_files.txt", FILE_READ);
    if (f) {
        char line[MY_PATH_MAX];
        while (f.available() && problemFileCount < MAX_PROBLEM_FILES) {
            int n = f.readBytesUntil('\n', line, sizeof(line) - 1);
            line[n] = '\0';
            while (n > 0 && (line[n - 1] == '\r' || line[n - 1] == ' ')) line[--n] = '\0';
            if (n > 1) {
                strncpy(problemFiles[problemFileCount], line, 95);
                problemFiles[problemFileCount][95] = '\0';
                problemFileCount++;
            }
        }
        f.close();
    }
    sonoraSdUnlock();
}

static void addProblemFile(const char* path) {
    if (!path || !path[0]) return;
    loadProblemFiles();
    for (int i = 0; i < problemFileCount; i++) {
        if (strncmp(problemFiles[i], path, sizeof(problemFiles[i]) - 1) == 0) return;
    }
    sonoraSdLock();
    ensureSonoraDir();
    File f = SD.open("/.sonora/problem_files.txt", FILE_APPEND);
    if (f) { f.println(path); f.close(); }
    sonoraSdUnlock();
    if (problemFileCount < MAX_PROBLEM_FILES) {
        strncpy(problemFiles[problemFileCount], path, 95);
        problemFiles[problemFileCount][95] = '\0';
        problemFileCount++;
    }
}

static bool isProblemFile(const char* path) {
    for (int i = 0; i < problemFileCount; i++) {
        if (strncmp(problemFiles[i], path, sizeof(problemFiles[i]) - 1) == 0) return true;
    }
    return false;
}

static void clearProblemFiles() {
    problemFileCount = 0;
    problemCursor = 0;
    sonoraSdLock();
    SD.remove("/.sonora/problem_files.txt");
    SD.remove("/problem_files.txt");
    sonoraSdUnlock();
}

static void drawProblemsScreen() {
    auto &d = M5Cardputer.Display;
    M5Canvas* c = skinCanvas(&d);
    if (!c) { freeArtSprites(); c = skinCanvas(&d); }
    if (!c) return;
    const int W = 240, H = 135;
    c->fillScreen(skinRgb(12, 8, 24));
    c->fillRect(0, 0, W, 16, skinRgb(24, 14, 48));
    c->drawFastHLine(0, 16, W, skinRgb(255, 43, 214));
    c->setFont(&fonts::Font0);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(255, 80, 120));
    c->drawString("PROBLEM FILES", 4, 4);
    c->setTextDatum(top_right);
    c->setTextColor(skinRgb(0, 229, 255));
    c->drawString("ENT clear   ` back", W - 4, 4);

    c->setTextDatum(top_left);
    if (problemFileCount == 0) {
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(140, 140, 170));
        c->drawString("No problem files recorded", W / 2, 74);
    } else {
        int start = (problemCursor >= 7) ? (problemCursor - 6) : 0;
        for (int r = 0; r < 7 && (start + r) < problemFileCount; r++) {
            int idx = start + r;
            int y = 20 + r * 15;
            bool sel = (idx == problemCursor);
            if (sel) c->fillRect(2, y - 1, W - 4, 13, skinRgb(48, 24, 84));
            c->setTextColor(sel ? skinRgb(255, 255, 255) : skinRgb(220, 180, 190));
            char nm[48];
            strncpy(nm, baseName(problemFiles[idx]), sizeof(nm) - 1);
            nm[sizeof(nm) - 1] = '\0';
            trimCanvasText(c, nm, W - 12);
            c->drawString(nm, 6, y + 2);
        }
    }
    skinSetReveal(240);
    skinPush(&d);
}


static bool guideSeen = false;
static const uint8_t KEYMAP_MAGIC = 0x53;
static const uint8_t KEYMAP_VER   = 10;

static void loadKeyMap() {
    resetKeyMapDefaults();
    uint8_t blob[2 + ACT_COUNT];
    if (settingsPrefs.getBytesLength("keymap") == sizeof(blob)) {
        settingsPrefs.getBytes("keymap", blob, sizeof(blob));
        if (blob[0] == KEYMAP_MAGIC && blob[1] == KEYMAP_VER) {
            for (int i = 0; i < ACT_COUNT; i++) {
                char k = (char)blob[2 + i];
                if (!isReservedNavKey(k) && findKeyConflict((ActionId)i, k) < 0) {
                    KEYMAP[i].currentKey = k;
                }
            }
        }
    }
}

static void saveKeyMap() {
    uint8_t blob[2 + ACT_COUNT];
    blob[0] = KEYMAP_MAGIC;
    blob[1] = KEYMAP_VER;
    for (int i = 0; i < ACT_COUNT; i++) blob[2 + i] = (uint8_t)KEYMAP[i].currentKey;
    settingsPrefs.putBytes("keymap", blob, sizeof(blob));
}

static void loadSettings() {
    settingsPrefs.begin("ember", true);
    settingBacklightIdx = settingsPrefs.getInt("backlight", BACKLIGHT_COUNT - 1);
    settingScreenOffIdx = settingsPrefs.getInt("screenOff", 2);
    if (settingsPrefs.isKey("playMode")) {
        playMode = (PlayMode)settingsPrefs.getUChar("playMode", PM_CONTINUOUS);
    } else {
        bool oldShf = settingsPrefs.getBool("shuffle", false);
        int oldEnd = settingsPrefs.getInt("albumEnd", 0);
        if (oldEnd == 1) playMode = PM_LOOP;
        else if (oldShf) playMode = (oldEnd == 2) ? PM_CONT_SHUFFLE : PM_SHUFFLE;
        else playMode = PM_CONTINUOUS;
    }
    settingThemeIdx = settingsPrefs.getInt("themeIdx", 0);
    settingScreenshotsEnabled = settingsPrefs.getBool("screenshots", false);
    settingAudioOutput = (AudioOutputMode)settingsPrefs.getInt("audioOut", AUDIO_OUT_SPEAKER);
    if (settingsPrefs.isKey("eq10C0")) {
        for (int s = 0; s < CUSTOM_EQ_SLOTS; s++) {
            char kEq[8], kBs[8];
            snprintf(kEq, sizeof kEq, "eq10C%d", s);
            snprintf(kBs, sizeof kBs, "eq10B%d", s);
            if (settingsPrefs.getBytesLength(kEq) == DSP_BANDS) settingsPrefs.getBytes(kEq, customEqSlots[s], DSP_BANDS);
            customBassSlots[s] = settingsPrefs.getUChar(kBs, BASS_OFF);
            if (customBassSlots[s] >= BASS_MODE_COUNT) customBassSlots[s] = BASS_OFF;
        }
        dspSetSonoraHdGains(customEqSlots[0]);
        Serial.printf("[SONORA HD] Custom1 gains=[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d] bass=%s\n",
                      customEqSlots[0][0], customEqSlots[0][1], customEqSlots[0][2], customEqSlots[0][3], customEqSlots[0][4],
                      customEqSlots[0][5], customEqSlots[0][6], customEqSlots[0][7], customEqSlots[0][8], customEqSlots[0][9],
                      dspBassModeName((BassMode)customBassSlots[0]));
    } else if (settingsPrefs.getBytesLength("eq10Custom") == DSP_BANDS) {
        settingsPrefs.getBytes("eq10Custom", customEqSlots[0], DSP_BANDS);
        dspSetSonoraHdGains(customEqSlots[0]);
    }
    bool hasEq = settingsPrefs.isKey("eq10Preset");
    eqPreset = hasEq ? settingsPrefs.getInt("eq10Preset", DSP_SONORA_HD) : DSP_SONORA_HD;
    if (settingsPrefs.getBytesLength("eq10") == DSP_BANDS) {
        settingsPrefs.getBytes("eq10", eqGains, DSP_BANDS);
    } else if (!hasEq) {
        dspPresetGains(DSP_SONORA_HD, eqGains);
    }
    bassMode = settingsPrefs.isKey("bassMode")
        ? (BassMode)settingsPrefs.getUChar("bassMode", (uint8_t)customBassSlots[0])
        : (settingsPrefs.isKey("eq10C0") ? (BassMode)customBassSlots[0] : BASS_LIGHT);
    if (bassMode < 0 || bassMode >= BASS_MODE_COUNT) bassMode = BASS_LIGHT;
    activeSkin = settingsPrefs.getInt("skin", 0);
    volume = settingsPrefs.getInt("volume", 50);
    // playMode already loaded/migrated above
    lofiMode = settingsPrefs.isKey("lofiLvl")
        ? (LofiMode)settingsPrefs.getUChar("lofiLvl", LOFI_OFF)
        : (settingsPrefs.getBool("lofi", false) ? LOFI_MEDIUM : LOFI_OFF);
    if (lofiMode < 0 || lofiMode >= LOFI_MODE_COUNT) lofiMode = LOFI_OFF;
    replayGainEnabled = settingsPrefs.getBool("rg", false);
    trainSceneMode = (uint8_t)settingsPrefs.getUChar("trainScene", 0);
    if (trainSceneMode > 2) trainSceneMode = 0;
    shakeSkipEnabled = settingsPrefs.getBool("shakeSkip", false);
    shakeSens = (ShakeSensitivity)settingsPrefs.getUChar("shakeSens", SHAKE_SENS_MED);
    if (shakeSens >= SHAKE_SENS_COUNT) shakeSens = SHAKE_SENS_MED;
    if (settingsPrefs.getBytesLength("shakeCal") == sizeof(ShakeCalibration)) {
        settingsPrefs.getBytes("shakeCal", &shakeSkip.cal, sizeof(ShakeCalibration));
    }
    guideSeen = settingsPrefs.getBool("guideSeen", false);
    settingBattSaver = (BattSaverMode)settingsPrefs.getInt("battSaver", BATT_SAVER_AUTO);
    if (settingBattSaver < 0 || settingBattSaver >= BATT_SAVER_MODE_COUNT) settingBattSaver = BATT_SAVER_AUTO;
    loadKeyMap();
    settingsPrefs.getString("lastFolder", savedLastFolder, sizeof(savedLastFolder));
    settingsPrefs.getString("lastTrack", savedLastTrack, sizeof(savedLastTrack));
    savedLastPos = settingsPrefs.getUInt("lastPos", 0);
    settingsPrefs.getString("musicFolder", musicFolder, sizeof(musicFolder));
    askFolderAtStart = settingsPrefs.getBool("askFolder", false);
    includeSubfolders = settingsPrefs.getBool("incSub", true);
    opusEnabled = settingsPrefs.getBool("opusEn", true);
    gaplessEnabled = settingsPrefs.getBool("gaplessEn", true);
    dayNightEnabled = settingsPrefs.getBool("dayNight", true);
    settingsPrefs.end();
    if (volume < 0) volume = 0;
    if (volume > 255) volume = 255;
    if (eqPreset < 0 || eqPreset > EQ_MANUAL) eqPreset = DSP_SONORA_HD;
    for (int i = 0; i < DSP_BANDS; i++) { if (eqGains[i] < DSP_GAIN_MIN) eqGains[i] = DSP_GAIN_MIN; if (eqGains[i] > DSP_GAIN_MAX) eqGains[i] = DSP_GAIN_MAX; }
    if (activeSkin < 0 || activeSkin >= SKIN_COUNT) activeSkin = 0;

    if (settingBacklightIdx < 0 || settingBacklightIdx >= BACKLIGHT_COUNT) settingBacklightIdx = BACKLIGHT_COUNT - 1;
    if (settingScreenOffIdx < 0 || settingScreenOffIdx >= SCREEN_OFF_COUNT) settingScreenOffIdx = 2;
    if (playMode < 0 || playMode >= PM_COUNT) playMode = PM_CONTINUOUS;
    if (settingThemeIdx < 0) settingThemeIdx = 0;   // re-clamped against totalThemeCount() once custom themes load
    if (settingAudioOutput < 0 || settingAudioOutput >= AUDIO_OUT_MODE_COUNT) settingAudioOutput = AUDIO_OUT_SPEAKER;
}

// Called after every settings change (see cycleSetting()) -- infrequent,
// user-driven writes, so no need to batch/debounce these.
static uint32_t currentTrackPosForSave();

static void saveSettings() {
    uint32_t t0 = millis();
    settingsPrefs.begin("ember", false);
    settingsPrefs.putInt("backlight", settingBacklightIdx);
    settingsPrefs.putInt("screenOff", settingScreenOffIdx);
    settingsPrefs.putUChar("playMode", (uint8_t)playMode);
    settingsPrefs.putInt("themeIdx", settingThemeIdx);
    settingsPrefs.putBool("screenshots", settingScreenshotsEnabled);
    settingsPrefs.putInt("audioOut", (int)settingAudioOutput);
    settingsPrefs.putInt("eq10Preset", eqPreset);
    settingsPrefs.putBytes("eq10", eqGains, DSP_BANDS);
    for (int s = 0; s < CUSTOM_EQ_SLOTS; s++) {
        char kEq[8], kBs[8];
        snprintf(kEq, sizeof kEq, "eq10C%d", s);
        snprintf(kBs, sizeof kBs, "eq10B%d", s);
        settingsPrefs.putBytes(kEq, customEqSlots[s], DSP_BANDS);
        settingsPrefs.putUChar(kBs, customBassSlots[s]);
    }
    settingsPrefs.putUChar("bassMode", (uint8_t)bassMode);
    settingsPrefs.putInt("skin", activeSkin);
    settingsPrefs.putInt("volume", volume);
    // playMode saved above
    settingsPrefs.putUChar("lofiLvl", (uint8_t)lofiMode);
    settingsPrefs.putBool("lofi", lofiMode != LOFI_OFF);
    settingsPrefs.putBool("rg", replayGainEnabled);
    settingsPrefs.putUChar("trainScene", trainSceneMode);
    settingsPrefs.putBool("shakeSkip", shakeSkipEnabled);
    settingsPrefs.putUChar("shakeSens", (uint8_t)shakeSens);
    settingsPrefs.putBytes("shakeCal", &shakeSkip.cal, sizeof(ShakeCalibration));
    settingsPrefs.putBool("guideSeen", guideSeen);
    settingsPrefs.putBool("opusEn", opusEnabled);
    settingsPrefs.putBool("gaplessEn", gaplessEnabled);
    settingsPrefs.putBool("dayNight", dayNightEnabled);
    saveKeyMap();
    settingsPrefs.putString("lastFolder", queueFolder);
    settingsPrefs.putString("lastTrack", nowPlaying);
    uint32_t curPosVal = currentTrackPosForSave();
    settingsPrefs.putUInt("lastPos", curPosVal);
    settingsPrefs.putString("musicFolder", musicFolder);
    settingsPrefs.putBool("askFolder", askFolderAtStart);
    settingsPrefs.putBool("incSub", includeSubfolders);
    settingsPrefs.end();
    Serial.printf("[SAVE] kind=settings ms=%lu\n", (unsigned long)(millis() - t0));
}

static bool screenIsOff = false;
static unsigned long lastInputTime = 0;

// ID3 metadata for the currently playing track (populated via RegisterMetadataCB)
static char curArtist[96] = "";
static char curTitle[96]  = "";
static char curAlbum[96]  = "";

// Which decoder is currently loaded -- decoder is a base AudioGenerator*
// since begin()/loop()/isRunning()/stop() are all virtual and identical
// across formats; curFormat exists only for the handful of format-specific
// spots (which concrete class to `new`, and MP3's desync()-based seeking,
// which the other decoders have no equivalent for).
enum AudioFormat { FMT_MP3, FMT_FLAC, FMT_WAV, FMT_AAC, FMT_OPUS };
static AudioFormat        curFormat = FMT_MP3;
static SemaphoreHandle_t sdMutex = nullptr;
static SemaphoreHandle_t audioMutex = nullptr;
static SemaphoreHandle_t i2cMutex = nullptr;
static uint32_t          curSpkRate = 44100;
static uint32_t          lastUnderrunLogMs = 0;
static volatile uint32_t totalAudioFrames = 0;
static volatile uint32_t lateAudioFrames = 0;

static void sonoraSdLock()     { if (sdMutex) xSemaphoreTake(sdMutex, portMAX_DELAY); }
static bool sonoraSdTryLock(uint32_t ms = 5) { return !sdMutex || xSemaphoreTake(sdMutex, pdMS_TO_TICKS(ms)) == pdTRUE; }
static void sonoraSdUnlock()   { if (sdMutex) xSemaphoreGive(sdMutex); }
static void sonoraAudioLock()  { if (audioMutex) xSemaphoreTake(audioMutex, portMAX_DELAY); }
static bool sonoraAudioTryLock(uint32_t ms = 5) { return !audioMutex || xSemaphoreTake(audioMutex, pdMS_TO_TICKS(ms)) == pdTRUE; }
static void sonoraAudioUnlock(){ if (audioMutex) xSemaphoreGive(audioMutex); }
static void sonoraI2cLock()    { if (i2cMutex) xSemaphoreTake(i2cMutex, portMAX_DELAY); }
static void sonoraI2cUnlock()  { if (i2cMutex) xSemaphoreGive(i2cMutex); }

// ES8311 hardware DAC volume (reg 0x32: 0x00 = mute, 0xBF = 0 dB, 0.5 dB/step).
static void applyHardwareVolume(int vol0to255) {
    if (settingAudioOutput == AUDIO_OUT_EXTERNAL) return;
    uint8_t reg = 0x00;
    if (vol0to255 > 0) {
        // Map 1..255 -> 0x5F..0xBF (-48 dB to 0 dB) so hardware DAC keeps full 16-bit range
        reg = (uint8_t)(0x5F + ((int)vol0to255 * (0xBF - 0x5F)) / 255);
    }
    sonoraI2cLock();
    M5.In_I2C.writeRegister8(0x18, 0x32, reg, 100000);
    sonoraI2cUnlock();
    // Keep Speaker_Class software volume at unity (255) when unmuted so it doesn't truncate
    M5Cardputer.Speaker.setVolume(vol0to255 > 0 ? 255 : 0);
}

static volatile uint32_t maxSdReadUs = 0;
static volatile uint32_t lastSdReadUs = 0;
static volatile bool     audioFlushedFlag = false;
static const char* eqPresetName();
static uint16_t estimatedKbps();
static void logUnderrunDetail(const char* kind) {
    underrunCount++;
    uint32_t now = millis();
    if (now - lastUnderrunLogMs >= 500) {
        lastUnderrunLogMs = now;
        static const char* fmtNames[] = { "MP3", "FLAC", "WAV", "AAC", "OPUS" };
        const char* fn = (curFormat >= 0 && curFormat <= FMT_OPUS) ? fmtNames[curFormat] : "?";
        Serial.printf("[UNDERRUN #%lu] t=%lums %s scr=%s eq=%s bass=%s fmt=%s kbps=%u sdMax=%luus frame=%lums loopMax=%luus heap=%u maxblk=%u\n",
                      (unsigned long)underrunCount, (unsigned long)now, kind, lastScreenTag,
                      eqPresetName(), dspBassModeName(bassMode), fn, (unsigned)estimatedKbps(),
                      (unsigned long)maxSdReadUs, (unsigned long)lastFrameRenderMs, (unsigned long)loopMaxUs,
                      (unsigned)ESP.getFreeHeap(),
                      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
        maxSdReadUs = 0;
    }
}

static void reconfigureSpeakerRate(uint32_t rate) {
    if (rate == 0 || rate == curSpkRate) return;
    M5Cardputer.Speaker.end();
    auto spk_cfg = M5Cardputer.Speaker.config();
    spk_cfg.sample_rate      = rate;
    spk_cfg.stereo           = true;
    spk_cfg.task_pinned_core = PRO_CPU_NUM;
    spk_cfg.dma_buf_count    = 16;
    spk_cfg.dma_buf_len      = 512;
    spk_cfg.task_priority    = 5;
    spk_cfg.magnification    = 8;   // unity gain in stereo (default 16 doubles samples to 1.97x and hard-clips!)
    M5Cardputer.Speaker.config(spk_cfg);
    M5Cardputer.Speaker.begin();
    curSpkRate = rate;
    applyHardwareVolume(volume);
}

// 16 KB read-ahead SD AudioFileSource to prevent SPI/SD stalls from starving decoders.
static uint8_t sdReadAheadBuf[16384];
class BufferedAudioFileSourceSD : public AudioFileSource {
public:
    BufferedAudioFileSourceSD(const char* filename) { open(filename); }
    ~BufferedAudioFileSourceSD() override { close(); }
    bool open(const char* filename) override {
        sonoraSdLock();
        _f = SD.open(filename, FILE_READ);
        _size = _f ? _f.size() : 0;
        sonoraSdUnlock();
        _pos = 0; _bufPos = 0; _bufLen = 0;
        return (bool)_f;
    }
    uint32_t read(void* data, uint32_t len) override {
        if (!_f || len == 0) return 0;
        uint8_t* dst = (uint8_t*)data;
        uint32_t total = 0;
        while (total < len) {
            if (_bufPos < _bufLen) {
                uint32_t avail = _bufLen - _bufPos;
                uint32_t take = (len - total < avail) ? (len - total) : avail;
                memcpy(dst + total, sdReadAheadBuf + _bufPos, take);
                _bufPos += take;
                _pos += take;
                total += take;
            } else {
                uint32_t r0 = micros();
                sonoraSdLock();
                _bufLen = _f.read(sdReadAheadBuf, sizeof(sdReadAheadBuf));
                sonoraSdUnlock();
                uint32_t rUs = micros() - r0;
                lastSdReadUs = rUs;
                if (rUs > maxSdReadUs) maxSdReadUs = rUs;
                _bufPos = 0;
                if (_bufLen == 0) break;
            }
        }
        return total;
    }
    bool seek(int32_t pos, int dir) override {
        if (!_f) return false;
        uint32_t target = 0;
        if (dir == SEEK_SET) target = (uint32_t)pos;
        else if (dir == SEEK_CUR) target = (uint32_t)((int32_t)_pos + pos);
        else if (dir == SEEK_END) target = (uint32_t)((int32_t)_size + pos);
        else return false;
        if (target > _size) target = _size;
        uint32_t bufStart = _pos - _bufPos;
        if (target >= bufStart && target < bufStart + _bufLen) {
            _bufPos = target - bufStart;
            _pos = target;
            return true;
        }
        sonoraSdLock();
        bool ok = _f.seek(target);
        sonoraSdUnlock();
        if (ok) { _pos = target; _bufPos = 0; _bufLen = 0; }
        return ok;
    }
    bool close() override {
        if (_f) { sonoraSdLock(); _f.close(); sonoraSdUnlock(); }
        _bufPos = _bufLen = 0;
        return true;
    }
    bool isOpen() override { return (bool)_f; }
    uint32_t getSize() override { return _size; }
    uint32_t getPos() override { return _pos; }
private:
    File _f;
    uint32_t _size = 0, _pos = 0, _bufPos = 0, _bufLen = 0;
};

static AudioGenerator            *decoder = nullptr;
static BufferedAudioFileSourceSD *file = nullptr;

static uint32_t currentTrackPosForSave() {
    if (playState == STOPPED || !decoder) return 0;
    if (curFormat == FMT_OPUS) return static_cast<SonoraOpusGenerator*>(decoder)->elapsedMs();
    return file ? file->getPos() : 0;
}
static AudioFileSourceID3 *id3  = nullptr;

// ---------- Bass envelope for animated skins ----------
static float lastBassEnvelope = 0.0f;
static volatile float lastLevelL = 0.0f;
static volatile float lastLevelR = 0.0f;

// Raw stereo PCM snapshot for Waveform scope (see scopeRing)
// Circular mono 2:1 decimated history buffer (~371 ms @ 44.1 kHz) so Scope renders audio being heard now.
static const int      SCOPE_RING_LEN = 8192;
static int16_t        scopeRing[SCOPE_RING_LEN];
static volatile int   scopeWriteIdx = 0;
static volatile uint32_t scopeSampleRate = 44100;
static volatile uint32_t scopeDelayMs = 90;

// Raw per-chunk bass envelope for skin beat-reactive motion.

// ---------- External I2S DAC (Settings -> Audio output) ----------
// A second, independent I2S peripheral (I2S_NUM_0) driving an off-board DAC
// (e.g. a UDA1334A breakout) via the rear header. The built-in speaker/mic
// are hardwired to I2S_NUM_1 on GPIO41/42/43/46 (the onboard ES8311) and
// never touch these pins, so the two paths can't collide. Initialized once
// at boot regardless of the setting, so flipping the setting doesn't need a
// reboot; only actually fed samples while External is selected -- see
// AudioOutputM5Speaker::flush() below.
static const int EXT_I2S_BCK = 5, EXT_I2S_WS = 6, EXT_I2S_DOUT = 3;
static bool extI2sReady = false;
static uint32_t extI2sRate = 44100;   // reconfigured on the fly to match hertz -- see flush() below

static void initExtI2S() {
    i2s_config_t cfg = {
        .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
        .sample_rate = 44100,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
        .communication_format = I2S_COMM_FORMAT_STAND_I2S,
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = 8,
        .dma_buf_len = 256,
        .use_apll = true,   // the default PLL/divider isn't precise for 44.1kHz-family rates -- audible as a slight speed/pitch offset
        .tx_desc_auto_clear = true,
    };
    extI2sReady = (i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr) == ESP_OK);
    if (extI2sReady) {
        i2s_pin_config_t pins = {
            .bck_io_num = EXT_I2S_BCK,
            .ws_io_num = EXT_I2S_WS,
            .data_out_num = EXT_I2S_DOUT,
            .data_in_num = I2S_PIN_NO_CHANGE,
        };
        extI2sReady = (i2s_set_pin(I2S_NUM_0, &pins) == ESP_OK);
    }
    if (!extI2sReady) Serial.println("external I2S DAC init failed");
}

// ---------- Custom AudioOutput: triple-buffered feed to ES8311 via M5 Speaker ----------
class AudioOutputM5Speaker : public AudioOutput {
public:
    AudioOutputM5Speaker(m5::Speaker_Class* m5sound, uint8_t ch = 0) { _m5sound = m5sound; _virtual_ch = ch; }
    bool begin() override { return true; }
    void dspDirty() { _dspRate = 0; }
    bool ConsumeSample(int16_t in[2]) override {
        // Check buffer space BEFORE running EQ so a rejected sample isn't filtered twice on retry.
        if (_tri_buffer_index >= tri_buf_size) {
            flush();
            return false;
        }
        // SONORA audio stage: ReplayGain + LO-FI (pre-EQ) + 10-band EQ + speaker HPF + TPDF dither.
        if (hertz != _dspRate && hertz > 0) {
            _dspRate = hertz;
            dspSetReplayGainDb(replayGainEnabled ? curTrackRgDb : 0.0f);
            dspSetLofiMode(lofiMode, hertz);
            dspSetBassMode(bassMode, hertz);
            dspSetSpeakerHpf(settingAudioOutput == AUDIO_OUT_SPEAKER, hertz);
            dspSetGains(eqGains, hertz);
        }
        int16_t sample[2] = { in[0], in[1] };
        dspProcess(sample);
        if (eqAnalyzeActive && !eqMonoReady) {
            eqMonoBuf[eqMonoIdx++] = (int16_t)(((int32_t)sample[0] + (int32_t)sample[1]) >> 1);
            if (eqMonoIdx >= EQ_GOERTZEL_N) {
                eqAnalyzeRate = (hertz > 0) ? hertz : 44100;
                eqMonoReady = true;
            }
        }
        _tri_buffer[_tri_index][_tri_buffer_index]   = sample[0];
        _tri_buffer[_tri_index][_tri_buffer_index+1] = sample[1];
        _tri_buffer_index += 2;
        if (uiMode == MODE_SKIN) {
            _visSum += abs((int)sample[0]) + abs((int)sample[1]);
            _visSumL += abs((int)sample[0]);
            _visSumR += abs((int)sample[1]);
            _visCount += 2;

            float mono = 0.5f * (sample[0] + sample[1]);
            _bassLP += BASS_ALPHA * (mono - _bassLP);
            float treble = mono - _bassLP;
            _visBassSum += fabsf(_bassLP);
            _visTrebleSum += fabsf(treble);
        }
        return true;
    }
    void flush() override {
        if (_tri_buffer_index) {
            // Snapshot the tail of this chunk for the full-screen visualizer
            // before the buffer is consumed below -- last VISRAW_FRAMES
            // stereo frames (or fewer, zero-padded, if the chunk was short,
            // e.g. right before a track ends). Unaffected by the volume
            // scaling below (that happens after this, only on the external
            // path), matching the mono meter's own existing behavior of not
            // accounting for volume either.
            // Append 2:1 decimated mono samples to scopeRing and compute real output delay
            {
                const int16_t* src = _tri_buffer[_tri_index];
                int wi = scopeWriteIdx;
                for (size_t i = 0; i + 3 < _tri_buffer_index; i += 4) {
                    int32_t m = ((int32_t)src[i] + (int32_t)src[i + 1]) >> 1;
                    scopeRing[wi] = (int16_t)m;
                    wi = (wi + 1 < SCOPE_RING_LEN) ? (wi + 1) : 0;
                }
                scopeWriteIdx = wi;
                uint32_t sr = (hertz > 0) ? hertz : 44100;
                scopeSampleRate = sr;
                uint32_t chunkMs = (uint32_t)(((_tri_buffer_index / 2) * 1000ULL) / sr);
                int queued = (settingAudioOutput == AUDIO_OUT_EXTERNAL && extI2sReady) ? 1 : (int)_m5sound->isPlaying(_virtual_ch);
                scopeDelayMs = (uint32_t)(queued * chunkMs + 35);
            }

            if (settingAudioOutput == AUDIO_OUT_EXTERNAL && extI2sReady) {
                // Match the decoder's actual detected rate for this file --
                // it's not always 44100 (that was only ever this path's
                // boot-time default), and the internal path already gets
                // this right by passing hertz into playRaw() below on every
                // call. Only reconfigure when it actually changes; this can
                // run every flush() call otherwise.
                if (hertz != extI2sRate && hertz > 0) {
                    i2s_set_sample_rates(I2S_NUM_0, hertz);
                    extI2sRate = hertz;
                }
                int16_t *buf = _tri_buffer[_tri_index];
                size_t count = _tri_buffer_index;
                float g = volume / 255.0f;
                for (size_t i = 0; i < count; i++) {
                    float v = buf[i] * g;
                    if (v != 0.0f) v += dspTpdfDither();
                    long iv = lrintf(v);
                    if (iv > 32767) iv = 32767;
                    if (iv < -32768) iv = -32768;
                    buf[i] = (int16_t)iv;
                }
                size_t totalBytes = count * sizeof(int16_t);
                size_t offset = 0;
                uint32_t deadline = millis() + 100;
                while (offset < totalBytes && millis() < deadline) {
                    size_t written = 0;
                    i2s_write(I2S_NUM_0, (uint8_t*)buf + offset, totalBytes - offset, &written, pdMS_TO_TICKS(20));
                    if (written == 0) break;
                    offset += written;
                }
                if (offset < totalBytes) {
                    logUnderrunDetail("ext");
                }
            } else {
                if (hertz != curSpkRate && hertz > 0) reconfigureSpeakerRate(hertz);
                if (settingAudioOutput == AUDIO_OUT_SPEAKER) {
                    // Built-in speaker is mono: clean (L+R)*0.5 downmix with TPDF dither
                    int16_t *buf = _tri_buffer[_tri_index];
                    for (size_t i = 0; i + 1 < _tri_buffer_index; i += 2) {
                        float m = 0.5f * ((float)buf[i] + (float)buf[i + 1]);
                        if (m != 0.0f) m += dspTpdfDither();
                        long im = lrintf(m);
                        if (im > 32767) im = 32767;
                        if (im < -32768) im = -32768;
                        buf[i] = buf[i + 1] = (int16_t)im;
                    }
                }
                totalAudioFrames++;
                if (_hadChunk && _m5sound->isPlaying(_virtual_ch) == 0 && playState == PLAYING) {
                    lateAudioFrames++;
                    logUnderrunDetail("spk");
                }
                _hadChunk = true;
                audioFlushedFlag = true;
                _m5sound->playRaw(_tri_buffer[_tri_index], _tri_buffer_index, hertz, true, 1, _virtual_ch);
            }
            _tri_index = _tri_index < 2 ? _tri_index + 1 : 0;
            _tri_buffer_index = 0;
        }
        if (_visCount) {
            lastBassEnvelope = (_visBassSum / (_visCount / 2)) / 32768.0f;
            float halfC = (float)(_visCount / 2);
            lastLevelL = clamp01(((float)_visSumL / halfC) / 16384.0f);
            lastLevelR = clamp01(((float)_visSumR / halfC) / 16384.0f);
            _visSum = 0; _visCount = 0;
            _visSumL = 0; _visSumR = 0;
            _visBassSum = 0.0f; _visTrebleSum = 0.0f;
        }
    }
    bool stopGapless() { flush(); return true; }
    void discardBuffers() { _tri_buffer_index = 0; _hadChunk = false; if (_m5sound) _m5sound->stop(_virtual_ch); }
    bool stop() override { flush(); _hadChunk = false; _m5sound->stop(_virtual_ch); return true; }
protected:
    m5::Speaker_Class* _m5sound; uint8_t _virtual_ch;
    bool _hadChunk = false;
    static constexpr size_t tri_buf_size = 4096;
    static constexpr float BASS_ALPHA = 0.04f;   // one-pole LP, roughly a ~280Hz crossover at 44.1kHz
    int16_t _tri_buffer[3][tri_buf_size];
    size_t _tri_buffer_index = 0, _tri_index = 0;
    uint32_t _dspRate = 0;
    uint32_t _visSum = 0, _visCount = 0;
    uint32_t _visSumL = 0, _visSumR = 0;
    float _bassLP = 0.0f;
    float _visBassSum = 0.0f, _visTrebleSum = 0.0f;
};
static AudioOutputM5Speaker *out = nullptr;

// ---------- FFT (full-screen visualizer only) ----------
// Ported near-verbatim from AdvanceOS-for-Cardputer's MusicPlayerV2 (MIT
// license, https://github.com/bomberman30/AdvanceOS-for-cardputer), which in
// turn traces back to M5Stack's own FFT audio-visualizer example sketches --
// a 256-point, Hann-windowed, radix-2 FFT with a precomputed bit-reversal
// table. Self-contained (just math.h), so it drops in unchanged. The small
// corner visualizer elsewhere in this file intentionally stays on its cheap
// per-chunk amplitude-average approach -- this one exists only for the
// full-screen mode, which wants a real per-frequency-bin spectrum.
// ---------- Cover thumbnail for Player theme (86x86 8-bit, ~7.4 KB) ----------
static const int THUMB_SZ = 86;
static M5Canvas* coverThumb = nullptr;
static bool      coverThumbOk = false;
static bool      coverThumbHasArt = false;
static uint32_t  curFlacPicBytes = 0;

static void loadCoverThumb(const char* path) {
    coverThumbHasArt = false;
    if (!coverThumbOk || !coverThumb || !path || !path[0]) return;
    if (curFormat == FMT_FLAC && curFlacPicBytes > 262144UL) {
        Serial.printf("[ART] skipped huge FLAC picture (%lu bytes)\n", (unsigned long)curFlacPicBytes);
        return;
    }
    // Guard against OOM in M5GFX JPEG/PNG decoders on no-PSRAM ESP32-S3
    if (ESP.getFreeHeap() < 52000 ||
        heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < 40000) {
        sonoraLogAllocFail("coverThumb_low_heap");
        return;
    }
    if (curFormat == FMT_OPUS && decoder) {
#if SONORA_ENABLE_OPUS
        coverThumb->fillSprite(skinRgb(18, 14, 38));
        sonoraAudioLock();
        bool ok = decoder ? static_cast<SonoraOpusGenerator*>(decoder)->drawCoverArt(coverThumb, THUMB_SZ) : false;
        sonoraAudioUnlock();
        if (ok) {
            coverThumbHasArt = true;
            return;
        }
#endif
    }
    SdLockGuard lk;
    File f = SD.open(path);
    if (!f) return;

    static uint8_t scan[512];
    size_t off = 0;
    int fmt = 0; // 1=JPG, 2=PNG, 3=BMP, 4=QOI
    for (size_t base = 0; base < 16384 && fmt == 0; base += sizeof(scan) - 8) {
        f.seek(base);
        size_t n = f.read(scan, sizeof(scan));
        if (n < 8) break;
        for (size_t i = 0; i + 7 < n; i++) {
            if (scan[i] == 0xFF && scan[i + 1] == 0xD8) { off = base + i; fmt = 1; break; }
            if (scan[i] == 0x89 && scan[i + 1] == 'P' && scan[i + 2] == 'N' && scan[i + 3] == 'G' &&
                scan[i + 4] == 0x0D && scan[i + 5] == 0x0A && scan[i + 6] == 0x1A && scan[i + 7] == 0x0A) {
                off = base + i; fmt = 2; break;
            }
            if (scan[i] == 'B' && scan[i + 1] == 'M') { off = base + i; fmt = 3; break; }
            if (scan[i] == 'q' && scan[i + 1] == 'o' && scan[i + 2] == 'i' && scan[i + 3] == 'f') {
                off = base + i; fmt = 4; break;
            }
        }
        if (n < sizeof(scan)) break;
    }
    if (fmt == 0) { f.close(); return; }

    f.seek(off);
    coverThumb->fillSprite(skinRgb(18, 14, 38));
    bool ok = false;
    if (fmt == 1)      ok = coverThumb->drawJpg(&f, 0, 0, THUMB_SZ, THUMB_SZ, 0, 0, 0.0f, 0.0f);
    else if (fmt == 2) ok = coverThumb->drawPng(&f, 0, 0, THUMB_SZ, THUMB_SZ, 0, 0, 0.0f, 0.0f);
    else if (fmt == 3) ok = coverThumb->drawBmp(&f, 0, 0, THUMB_SZ, THUMB_SZ, 0, 0, 0.0f, 0.0f);
    else if (fmt == 4) ok = coverThumb->drawQoi(&f, 0, 0, THUMB_SZ, THUMB_SZ, 0, 0, 0.0f, 0.0f);
    f.close();
    coverThumbHasArt = ok;
}

// ---------- Album art / cover code removed (plain player removed) ----------

// ---------- Name helpers + case-insensitive sort ----------
static bool hasExt(const char* s, const char* ext) {
    int n = (int)strlen(s), el = (int)strlen(ext);
    if (n < el) return false;
    const char* e = s + n - el;
    for (int i = 0; i < el; i++) {
        char a = e[i], b = ext[i];
        if (a >= 'A' && a <= 'Z') a += 32;
        if (b >= 'A' && b <= 'Z') b += 32;
        if (a != b) return false;
    }
    return true;
}
// Format is decided purely by extension -- no content sniffing. FMT_MP3 is
// the fallback for openSelected()/playQueuePos() callers that already know a
// name passed isAudioFile(), so it's never actually reached for a non-mp3
// name in practice, but keeps formatForName() total (always returns a value).
static AudioFormat formatForName(const char* nm) {
    if (hasExt(nm, ".flac")) return FMT_FLAC;
    if (hasExt(nm, ".wav") || hasExt(nm, ".wave")) return FMT_WAV;
    if (hasExt(nm, ".aac"))  return FMT_AAC;
    if (hasExt(nm, ".opus")) return FMT_OPUS;
    return FMT_MP3;
}
static bool isAudioFile(const char* nm) {
    return hasExt(nm, ".mp3") || hasExt(nm, ".flac") || hasExt(nm, ".wav") || hasExt(nm, ".wave") || hasExt(nm, ".aac") || hasExt(nm, ".opus");
}
static const char* baseName(const char* p) {
    const char* s = strrchr(p, '/');
    return s ? s + 1 : p;
}
// Case-insensitive compare; non-A-Z (accented/CJK) sort after A-Z since their
// byte values are >= 0x80, which compares greater than ASCII letters.
static int nameCmp(const char* a, const char* b) {
    while (*a && *b) {
        unsigned char ca = *a, cb = *b;
        // if both point at a digit, compare the full numeric runs
        if (ca >= '0' && ca <= '9' && cb >= '0' && cb <= '9') {
            // skip leading zeros
            while (*a == '0') a++;
            while (*b == '0') b++;
            // measure run lengths
            const char *ea = a, *eb = b;
            while (*ea >= '0' && *ea <= '9') ea++;
            while (*eb >= '0' && *eb <= '9') eb++;
            int la = ea - a, lb = eb - b;
            if (la != lb) return la - lb;          // longer number = larger
            while (a < ea && b < eb) {             // same length: compare digits
                if (*a != *b) return (int)*a - (int)*b;
                a++; b++;
            }
            continue;                              // numeric run equal, keep going
        }
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return (int)ca - (int)cb;
        a++; b++;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

static const char* entryName(int i) { return &namePool[nameOffset[i]]; }   // already sorted -- see below
static bool isDirAt(int i)          { return entryIsDir[i]; }

// True if (nameA,isDirA) sorts strictly after (nameB,isDirB): folders before
// files, then natural-sorted name. Same ordering sortEntries() used to apply
// after the fact; now applied as entries are inserted, one page at a time.
static bool entryAfter(const char* nameA, bool isDirA, const char* nameB, bool isDirB) {
    if (isDirA != isDirB) return isDirB;   // A after B iff B is the one that's a folder
    return nameCmp(nameA, nameB) > 0;
}

// Inserts (nm,isDir) into the current page's sorted array if it belongs there,
// evicting the current last entry when the page is already full and this entry
// ranks before it. Sets pageHasMore whenever an entry doesn't make the cut --
// that's how "is there a next page" is known without a separate counting pass.
static void insertPageEntry(const char* nm, int len, bool isDir) {
    int insertAt = entryCount;
    while (insertAt > 0 && entryAfter(&namePool[nameOffset[insertAt - 1]], entryIsDir[insertAt - 1], nm, isDir))
        insertAt--;
    if (insertAt >= PAGE_SIZE) { pageHasMore = true; return; }   // ranks after everything we're keeping
    if (entryCount >= PAGE_SIZE) pageHasMore = true;             // full: this insert evicts the old last entry
    if (poolUsed + len + 1 >= NAME_POOL_SIZE) return;            // pool exhausted (pathological names) -- drop
    uint16_t off = poolUsed;
    memcpy(&namePool[poolUsed], nm, len + 1);
    poolUsed += len + 1;
    int last = (entryCount < PAGE_SIZE) ? entryCount : PAGE_SIZE - 1;
    for (int k = last; k > insertAt; k--) {
        nameOffset[k] = nameOffset[k - 1];
        entryIsDir[k] = entryIsDir[k - 1];
    }
    nameOffset[insertAt] = off;
    entryIsDir[insertAt] = isDir;
    if (entryCount < PAGE_SIZE) entryCount++;
}

// ---------- Directory load: one page, starting strictly after a threshold ----------
// thresholdValid=false means "start from the beginning" (page 0). A single
// directory walk; per-entry cost is a small bounded insertion (PAGE_SIZE deep at
// most), so total work stays cheap regardless of how many files are in the
// folder -- unlike the old single-pass-into-one-fixed-array approach, an
// oversized folder no longer risks a long, unbounded, unyielding SD scan.
static bool loadPageFromThreshold(bool thresholdValid, const char* threshName, bool threshIsDir) {
    uint32_t t0 = millis();
    SdLockGuard lk;
    entryCount = 0; poolUsed = 0; pageHasMore = false;
    File dir = sonoraOpenDir(currentPath);
    if (!dir || !dir.isDirectory()) {
        if (dir) dir.close();
        return false;
    }
    File e = dir.openNextFile();
    while (e) {
        const char* nm = baseName(e.name());
        bool isDir = e.isDirectory();
        if (!(isDir ? isHiddenOrSystemDir(nm) : (nm[0] == '.')) && (isDir || isAudioFile(nm))) {
            if (!thresholdValid || entryAfter(nm, isDir, threshName, threshIsDir))
                insertPageEntry(nm, strlen(nm), isDir);
        }
        e.close();
        e = dir.openNextFile();
    }
    if (e) e.close();
    dir.close();
    cursor = 0; scroll = 0;
    sonoraSdLogOp("loadPage", currentPath, millis() - t0);
    return true;
}

// Remembers the current page's last entry as page[pageIndex]'s threshold (the
// boundary the next page must start strictly after).
static void recordPageThreshold() {
    if (entryCount == 0 || pageIndex >= MAX_PAGE_DEPTH) return;
    strncpy(pageThreshName[pageIndex], &namePool[nameOffset[entryCount - 1]], MAX_NAME_LEN - 1);
    pageThreshName[pageIndex][MAX_NAME_LEN - 1] = '\0';
    pageThreshIsDir[pageIndex] = entryIsDir[entryCount - 1];
}

// Loads page 0 of currentPath fresh (entering a folder, or refreshing it).
static bool loadDir() {
    pageIndex = 0;
    if (strcmp(currentPath, queueFolder) == 0 && queueCount > 0) {
        entryCount = 0; poolUsed = 0; pageHasMore = false;
        for (int i = 0; i < queueCount; i++) {
            const char* rel = &queuePool[queueOffset[i]];
            if (!rel || !rel[0]) continue;
            const char* sl = strchr(rel, '/');
            if (sl) {
                char dirNm[MAX_NAME_LEN];
                size_t dl = (size_t)(sl - rel);
                if (dl >= MAX_NAME_LEN) dl = MAX_NAME_LEN - 1;
                memcpy(dirNm, rel, dl);
                dirNm[dl] = '\0';
                bool dup = false;
                for (int j = 0; j < entryCount; j++) {
                    if (entryIsDir[j] && strcmp(&namePool[nameOffset[j]], dirNm) == 0) { dup = true; break; }
                }
                if (!dup) insertPageEntry(dirNm, (int)dl, true);
            } else {
                insertPageEntry(rel, (int)strlen(rel), false);
            }
        }
        cursor = 0; scroll = 0;
        recordPageThreshold();
        return true;
    }
    bool ok = loadPageFromThreshold(false, "", false);
    if (ok) recordPageThreshold();
    return ok;
}

// Advances to the next page, if one exists. No-op (returns false) if this is
// already the last page, or we've hit the remembered-threshold depth limit.
static bool loadNextPage() {
    if (!pageHasMore || pageIndex + 1 >= MAX_PAGE_DEPTH) return false;
    if (!loadPageFromThreshold(true, pageThreshName[pageIndex], pageThreshIsDir[pageIndex])) return false;
    pageIndex++;
    recordPageThreshold();
    return true;
}

// Goes back to the previous page. No-op on page 0. Re-scans from that page's
// own threshold rather than caching page content -- still one bounded scan.
static bool loadPrevPage() {
    if (pageIndex == 0) return false;
    pageIndex--;
    bool thresholdValid = pageIndex > 0;
    return loadPageFromThreshold(thresholdValid, thresholdValid ? pageThreshName[pageIndex - 1] : "",
                                  thresholdValid ? pageThreshIsDir[pageIndex - 1] : false);
}

// ---------- Play queue: snapshot a folder's tracks (alphabetized) ----------
// Reads the given folder fresh so it's independent of the browse view.
static void buildQueueWalk(const char* rootFolder, const char* relPrefix, int walkDepth) {
    if (queueCount >= QUEUE_MAX || walkDepth > 4) return;
    char dirPath[MY_PATH_MAX];
    if (!relPrefix[0]) {
        strncpy(dirPath, rootFolder, MY_PATH_MAX - 1);
        dirPath[MY_PATH_MAX - 1] = '\0';
    } else if (strcmp(rootFolder, "/") == 0) {
        snprintf(dirPath, sizeof(dirPath), "/%s", relPrefix);
    } else {
        snprintf(dirPath, sizeof(dirPath), "%s/%s", rootFolder, relPrefix);
    }
    File dir = sonoraOpenDir(dirPath);
    if (!dir || !dir.isDirectory()) { if (dir) dir.close(); return; }
    File e = dir.openNextFile();
    while (e && queueCount < QUEUE_MAX) {
        const char* nm = baseName(e.name());
        bool isDir = e.isDirectory();
        char nameBuf[MAX_NAME_LEN];
        strncpy(nameBuf, nm, sizeof(nameBuf) - 1);
        nameBuf[sizeof(nameBuf) - 1] = '\0';
        e.close();
        if (!(isDir ? isHiddenOrSystemDir(nameBuf) : (nameBuf[0] == '.'))) {
            char rel[160];
            if (relPrefix[0]) snprintf(rel, sizeof(rel), "%s/%s", relPrefix, nameBuf);
            else snprintf(rel, sizeof(rel), "%s", nameBuf);
            if (isDir) {
                buildQueueWalk(rootFolder, rel, walkDepth + 1);
            } else if (isAudioFile(nameBuf)) {
                int len = strlen(rel);
                if (queuePoolUsed + len + 1 < QNAME_POOL) {
                    queueOffset[queueCount] = queuePoolUsed;
                    memcpy(&queuePool[queuePoolUsed], rel, len + 1);
                    queuePoolUsed += len + 1;
                    queueCount++;
                }
            }
        }
        e = dir.openNextFile();
    }
    if (e) e.close();
    dir.close();
}

static void buildQueue(const char* folder, bool recursive = false) {
    SdLockGuard lk;
    queueCount = 0; queuePoolUsed = 0;
    strncpy(queueFolder, folder, MY_PATH_MAX - 1);
    queueFolder[MY_PATH_MAX - 1] = '\0';

    if (recursive) {
        buildQueueWalk(folder, "", 0);
    } else {
        File dir = sonoraOpenDir(folder);
        if (!dir || !dir.isDirectory()) { if (dir) dir.close(); return; }
        File e = dir.openNextFile();
        while (e && queueCount < QUEUE_MAX) {
            const char* nm = baseName(e.name());
            int len = strlen(nm);
            if (nm[0] != '.' && !e.isDirectory() && isAudioFile(nm) &&
                (queuePoolUsed + len + 1) < QNAME_POOL) {
                queueOffset[queueCount] = queuePoolUsed;
                memcpy(&queuePool[queuePoolUsed], nm, len + 1);
                queuePoolUsed += len + 1;
                queueCount++;
            }
            e.close();
            e = dir.openNextFile();
        }
        if (e) e.close();
        dir.close();
    }

    // insertion sort queueOffset by name
    for (int i = 1; i < queueCount; i++) {
        uint16_t key = queueOffset[i]; int j = i - 1;
        while (j >= 0 && nameCmp(&queuePool[queueOffset[j]], &queuePool[key]) > 0) {
            queueOffset[j + 1] = queueOffset[j]; j--;
        }
        queueOffset[j + 1] = key;
    }
}

static const char* queueName(int i) { return &queuePool[queueOffset[i]]; }

// ---------- Album-end "next album" lookup ----------
// Independent of both the browser's view state (namePool/entryCount/etc.) and
// the play queue -- reads the parent folder fresh into its own small buffers
// so it never disturbs whatever the user is currently browsing.
static const int ALBUMLIST_MAX = 128, ALBUMLIST_POOL = 4096;
static char     albumListPool[ALBUMLIST_POOL];
static uint16_t albumListOffset[ALBUMLIST_MAX];

// Finds the folder alphabetically after `currentFolder` among its sibling
// folders in the parent directory, wrapping to the first if `currentFolder`
// was last. Returns false if there's no sibling to advance to.
static int consecutiveDamagedFiles = 0;

static void nextTrack(bool coalesce = false, bool allowGapless = false);
static void stopPlayback(bool gapless = false);
static void playQueuePos(int pos, bool startPaused = false, bool gapless = false);
static bool advanceToNextFolder(bool startPlayback);

static bool findNextAlbumFolder(const char* currentFolder, char* outPath, size_t outSize, int skipOffset = 1) {
    if (musicFolder[0] && strcmp(currentFolder, musicFolder) == 0) return false;
    SdLockGuard lk;
    char parent[MY_PATH_MAX];
    strncpy(parent, currentFolder, MY_PATH_MAX - 1);
    parent[MY_PATH_MAX - 1] = '\0';
    const char* curName = baseName(currentFolder);
    char* s = strrchr(parent, '/');
    if (s == parent) parent[1] = '\0';
    else if (s) *s = '\0';
    else return false;
    if (musicFolder[0] && strcmp(musicFolder, "/") != 0) {
        size_t mfLen = strlen(musicFolder);
        if (strncmp(parent, musicFolder, mfLen) != 0 || (parent[mfLen] != '/' && parent[mfLen] != '\0')) return false;
    }

    int count = 0, poolUsed = 0;
    File dir = sonoraOpenDir(parent);
    if (!dir || !dir.isDirectory()) { if (dir) dir.close(); return false; }
    File e = dir.openNextFile();
    while (e && count < ALBUMLIST_MAX) {
        if (e.isDirectory()) {
            const char* nm = baseName(e.name());
            int len = strlen(nm);
            if (nm[0] != '.' && (poolUsed + len + 1) < ALBUMLIST_POOL) {
                albumListOffset[count] = poolUsed;
                memcpy(&albumListPool[poolUsed], nm, len + 1);
                poolUsed += len + 1;
                count++;
            }
        }
        e.close();
        e = dir.openNextFile();
    }
    if (e) e.close();
    dir.close();
    if (count <= 1) return false;

    for (int i = 1; i < count; i++) {
        uint16_t key = albumListOffset[i]; int j = i - 1;
        while (j >= 0 && nameCmp(&albumListPool[albumListOffset[j]], &albumListPool[key]) > 0) {
            albumListOffset[j + 1] = albumListOffset[j]; j--;
        }
        albumListOffset[j + 1] = key;
    }

    int curIdx = -1;
    for (int i = 0; i < count; i++) {
        if (strcmp(&albumListPool[albumListOffset[i]], curName) == 0) { curIdx = i; break; }
    }
    if (curIdx < 0) return false;
    int nextIdx = (curIdx + skipOffset) % count;
    if (nextIdx == curIdx) return false;

    const char* nextName = &albumListPool[albumListOffset[nextIdx]];
    if (strcmp(parent, "/") == 0) snprintf(outPath, outSize, "/%s", nextName);
    else snprintf(outPath, outSize, "%s/%s", parent, nextName);
    return true;
}

static bool advanceToNextFolder(bool startPlayback) {
    char origFolder[MY_PATH_MAX];
    strncpy(origFolder, queueFolder, MY_PATH_MAX - 1);
    origFolder[MY_PATH_MAX - 1] = '\0';

    char nextFolder[MY_PATH_MAX];
    for (int off = 1; off <= ALBUMLIST_MAX; off++) {
        if (!findNextAlbumFolder(origFolder, nextFolder, sizeof(nextFolder), off)) break;
        buildQueue(nextFolder);
        if (queueCount > 0) {
            if (startPlayback) playQueuePos(0, false, gaplessEnabled);
            return true;
        }
    }
    buildQueue(origFolder);
    if (queueCount > 0) {
        if (startPlayback) playQueuePos(0, false, gaplessEnabled);
        return true;
    }
    stopPlayback();
    playState = STOPPED;
    nowPlaying[0] = '\0';
    needsRedraw = true;
    return false;
}

// ---------- ID3 metadata (artist/title/album for the Now Playing screen) ----------
// Copies the raw ID3 frame value into dst. Non-unicode frames (ISO-8859-1, or per
// ID3v2.4, UTF-8) pass straight through since our display font already expects UTF-8.
// Unicode (UTF-16) frames get a best-effort conversion; the callback API gives no
// explicit length, so a 0x00 code unit (e.g. Latin range in UTF-16LE) truncates the
// string early -- CJK text, whose code units are rarely zero, comes through fine.
static void copyMeta(char* dst, size_t dstSize, bool isUnicode, const char* str) {
    if (!isUnicode) {
        strncpy(dst, str, dstSize - 1);
        dst[dstSize - 1] = '\0';
        return;
    }
    const uint8_t* b = (const uint8_t*)str;
    bool bigEndian = false;
    size_t i = 0;
    if (b[0] == 0xFE && b[1] == 0xFF) { bigEndian = true; i = 2; }
    else if (b[0] == 0xFF && b[1] == 0xFE) { bigEndian = false; i = 2; }
    size_t o = 0;
    for (; o + 4 < dstSize && i + 1 < 63; i += 2) {   // 63: bounds to the ID3 parser's value[64]
        uint16_t cu = bigEndian ? ((b[i] << 8) | b[i+1]) : (b[i] | (b[i+1] << 8));
        if (cu == 0) break;
        if (cu < 0x80) { dst[o++] = (char)cu; }
        else if (cu < 0x800) { dst[o++] = (char)(0xC0 | (cu >> 6)); dst[o++] = (char)(0x80 | (cu & 0x3F)); }
        else { dst[o++] = (char)(0xE0 | (cu >> 12)); dst[o++] = (char)(0x80 | ((cu >> 6) & 0x3F)); dst[o++] = (char)(0x80 | (cu & 0x3F)); }
    }
    dst[o] = '\0';
}

static void mp3MetadataCB(void* cbData, const char* type, bool isUnicode, const char* str) {
    (void)cbData;
    if      (!strcmp(type, "Title"))     copyMeta(curTitle,  sizeof(curTitle),  isUnicode, str);
    else if (!strcmp(type, "Performer")) copyMeta(curArtist, sizeof(curArtist), isUnicode, str);
    else if (!strcmp(type, "Album"))     copyMeta(curAlbum,  sizeof(curAlbum),  isUnicode, str);
}

// ---------- Playback control ----------
static bool trackEndedFlag = false;

void sonoraAudioPump() {
    if (audioTaskHandle) {
        taskYIELD();
        return;
    }
    if (playState == PLAYING && decoder && decoder->isRunning() && !trackEndedFlag) {
        if (!decoder->loop()) trackEndedFlag = true;
    }
}

static uint16_t estimatedKbps() {
    uint32_t sz = file ? file->getSize() : 0;
    if (sz == 0 || curTotalMs == 0) return 0;
    return (uint16_t)(((uint64_t)sz * 8ULL) / curTotalMs);
}

static bool audioBufferLow() {
    if (playState != PLAYING) return false;
    return (M5Cardputer.Speaker.isPlaying(0) <= 1);
}

static int         pendingTrackPos = -1;
static bool        pendingTrackGapless = false;
static uint32_t    pendingTrackAt = 0;
static uint8_t     postTrackStage = 0;   // 0=idle, 1=rg+dur, 2=lyrics, 3=coverArt
static uint32_t    curAudioStartOffset = 0;
static bool        postTrackRgDone = false;
static bool        coverArtLoadedForCur = false;
static bool        lyricsLoadedForCur = false;
static char        postTrackPath[MY_PATH_MAX] = "";
static AudioFormat postTrackFormat = FMT_MP3;

static float readTrackReplayGainDb(const char* path, AudioFormat fmt);
static uint32_t estimateTrackDurationMs(const char* path, AudioFormat fmt);
static void updateSearchFilter();

static void audioTaskFn(void* arg) {
    (void)arg;
    uint8_t noFlushCount = 0;
    for (;;) {
        audioFlushedFlag = false;
        bool didWork = false;
        if (playState == PLAYING && decoder && !trackEndedFlag) {
            sonoraAudioLock();
            if (playState == PLAYING && decoder && decoder->isRunning() && !trackEndedFlag) {
                if (!decoder->loop()) trackEndedFlag = true;
                didWork = true;
            }
            sonoraAudioUnlock();
        }
        // Keep feeding until a chunk flushes, but always yield >=1 tick periodically so IDLE0/TWDT never starves.
        if (!didWork) {
            noFlushCount = 0;
            vTaskDelay(pdMS_TO_TICKS(playState == PLAYING ? 2 : 15));
        } else if (audioFlushedFlag || ++noFlushCount >= 4) {
            noFlushCount = 0;
            vTaskDelay(1);
        } else {
            taskYIELD();
        }
    }
}

static void runFolderIndexCheck(const char* folder);

static void resetSeekHoldState();

static void stopPlayback(bool gapless) {
    resetSeekHoldState();
    postTrackStage = 0;
    sonoraAudioLock();
    trackEndedFlag = false;
    if (decoder) {
        if (gapless) {
            if (out) out->stopGapless();
        } else {
            if (out) out->discardBuffers();
        }
        if (decoder->isRunning()) {
            decoder->stop();
        }
        delete decoder; decoder = nullptr;
    }
    if (id3)  { delete id3;  id3  = nullptr; }
    if (file) { delete file; file = nullptr; }
    if (!gapless) {
        if (out) out->discardBuffers();
        M5Cardputer.Speaker.stop();
    }
    sonoraAudioUnlock();
}

// Parse ReplayGain / R128 track gain (dB) from FLAC VorbisComment or MP3 ID3v2 TXXX.
static float readTrackReplayGainDb(const char* path, AudioFormat fmt) {
    if (fmt != FMT_FLAC && fmt != FMT_MP3) return 0.0f;
    sonoraSdLock();
    File f = SD.open(path, FILE_READ);
    if (!f) { sonoraSdUnlock(); return 0.0f; }
    uint8_t buf[2048];
    size_t n = f.read(buf, sizeof(buf));
    f.close();
    sonoraSdUnlock();
    if (n < 32) return 0.0f;

    auto findGain = [&](const char* key, bool isR128) -> float {
        size_t kl = strlen(key);
        for (size_t i = 0; i + kl + 4 < n; i++) {
            if (strncasecmp((const char*)(buf + i), key, kl) == 0) {
                float val = strtof((const char*)(buf + i + kl), nullptr);
                return isR128 ? (val / 256.0f + 5.0f) : val;
            }
        }
        return 999.0f;
    };
    float g = findGain("REPLAYGAIN_TRACK_GAIN=", false);
    if (g < 100.0f) return g;
    g = findGain("R128_TRACK_GAIN=", true);
    if (g < 100.0f) return g;
    // ID3v2 TXXX frame: "REPLAYGAIN_TRACK_GAIN\0+x.xx dB"
    const char* mp3Key = "REPLAYGAIN_TRACK_GAIN";
    size_t mkl = strlen(mp3Key);
    for (size_t i = 0; i + mkl + 2 < n; i++) {
        if (strncasecmp((const char*)(buf + i), mp3Key, mkl) == 0 && buf[i + mkl] == '\0') {
            return strtof((const char*)(buf + i + mkl + 1), nullptr);
        }
    }
    return 0.0f;
}

// Estimate track duration in ms from file headers (0 if unknown).
static uint32_t estimateTrackDurationMs(const char* path, AudioFormat fmt) {
    SdLockGuard lk;
    File f = SD.open(path);
    if (!f) return 0;
    uint32_t size = f.size();
    uint8_t buf[64];
    size_t n = f.read(buf, sizeof(buf));
    uint32_t totalMs = 0;

    if (fmt == FMT_WAV && n >= 36 && memcmp(buf, "RIFF", 4) == 0 && memcmp(buf + 8, "WAVE", 4) == 0) {
        uint32_t byteRate = (uint32_t)buf[28] | ((uint32_t)buf[29] << 8) | ((uint32_t)buf[30] << 16) | ((uint32_t)buf[31] << 24);
        if (byteRate > 0 && size > 44) totalMs = (uint32_t)(((uint64_t)(size - 44) * 1000ULL) / byteRate);
    } else if (fmt == FMT_FLAC && n >= 26 && memcmp(buf, "fLaC", 4) == 0) {
        uint32_t sr = ((uint32_t)buf[18] << 12) | ((uint32_t)buf[19] << 4) | ((uint32_t)buf[20] >> 4);
        uint64_t samples = ((uint64_t)(buf[21] & 0x0F) << 32) | ((uint64_t)buf[22] << 24) |
                           ((uint64_t)buf[23] << 16) | ((uint64_t)buf[24] << 8) | (uint64_t)buf[25];
        if (sr > 0 && samples > 0) totalMs = (uint32_t)((samples * 1000ULL) / sr);
    } else if (fmt == FMT_MP3 && n >= 10) {
        uint32_t audioOff = 0;
        if (memcmp(buf, "ID3", 3) == 0) {
            audioOff = 10 + (((uint32_t)(buf[6] & 0x7F) << 21) | ((uint32_t)(buf[7] & 0x7F) << 14) |
                             ((uint32_t)(buf[8] & 0x7F) << 7) | (uint32_t)(buf[9] & 0x7F));
        }
        if (audioOff < size) {
            f.seek(audioOff);
            uint8_t scan[512];
            size_t sn = f.read(scan, sizeof(scan));
            static const uint16_t brV1L3[16] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
            static const uint16_t brV2L3[16] = {0,  8, 16, 24, 32, 40, 48, 56,  64,  80,  96, 112, 128, 144, 160, 0};
            for (size_t i = 0; i + 3 < sn; i++) {
                if (scan[i] == 0xFF && (scan[i + 1] & 0xE0) == 0xE0) {
                    uint8_t ver = (scan[i + 1] >> 3) & 0x03;
                    uint8_t lay = (scan[i + 1] >> 1) & 0x03;
                    uint8_t bri = (scan[i + 2] >> 4) & 0x0F;
                    if (ver != 1 && lay == 1 && bri > 0 && bri < 15) {
                        static const uint16_t srTbl[4][4] = {
                            {11025, 12000, 8000, 0}, {0, 0, 0, 0},
                            {22050, 24000, 16000, 0}, {44100, 48000, 32000, 0}
                        };
                        uint8_t sri = (scan[i + 2] >> 2) & 0x03;
                        uint16_t sr = srTbl[ver][sri];
                        uint16_t spf = (ver == 3) ? 1152 : 576;
                        uint8_t chMode = (scan[i + 3] >> 6) & 0x03;
                        size_t xOff = i + ((ver == 3) ? (chMode == 3 ? 21 : 36) : (chMode == 3 ? 13 : 21));
                        if (sr > 0 && xOff + 12 <= sn &&
                            (memcmp(scan + xOff, "Xing", 4) == 0 || memcmp(scan + xOff, "Info", 4) == 0)) {
                            uint32_t flags = ((uint32_t)scan[xOff + 4] << 24) | ((uint32_t)scan[xOff + 5] << 16) |
                                             ((uint32_t)scan[xOff + 6] << 8)  | (uint32_t)scan[xOff + 7];
                            if ((flags & 0x01) != 0) {
                                uint32_t frames = ((uint32_t)scan[xOff + 8] << 24) | ((uint32_t)scan[xOff + 9] << 16) |
                                                  ((uint32_t)scan[xOff + 10] << 8) | (uint32_t)scan[xOff + 11];
                                if (frames > 0) {
                                    totalMs = (uint32_t)(((uint64_t)frames * spf * 1000ULL) / sr);
                                    break;
                                }
                            }
                        }
                        if (sr > 0 && i + 36 + 18 <= sn && memcmp(scan + i + 36, "VBRI", 4) == 0) {
                            const uint8_t* vb = scan + i + 36;
                            uint32_t frames = ((uint32_t)vb[14] << 24) | ((uint32_t)vb[15] << 16) |
                                              ((uint32_t)vb[16] << 8)  | (uint32_t)vb[17];
                            if (frames > 0) {
                                totalMs = (uint32_t)(((uint64_t)frames * spf * 1000ULL) / sr);
                                break;
                            }
                        }
                        uint16_t kbps = (ver == 3) ? brV1L3[bri] : brV2L3[bri];
                        if (kbps > 0) {
                            totalMs = (uint32_t)(((uint64_t)(size - audioOff) * 8ULL) / kbps);
                            break;
                        }
                    }
                }
            }
        }
    }
    f.close();
    return totalMs;
}

struct SonoraIndexHeader {
    uint32_t magic;
    char     folder[MY_PATH_MAX];
    uint8_t  incSub;
    uint8_t  overLimit;
    uint32_t dirMtime;
    uint32_t songCount;
};
static const uint32_t SONORA_IDX_MAGIC = 0x534E4932u;

static void indexWalkFolder(const char* rootFolder, const char* relPrefix, int walkDepth, int maxDepth,
                            File& tmpOut, uint32_t& totalSongs, bool& hitCap) {
    if (hitCap || walkDepth > maxDepth) return;
    char dirPath[MY_PATH_MAX];
    if (!relPrefix[0]) {
        strncpy(dirPath, rootFolder, MY_PATH_MAX - 1);
        dirPath[MY_PATH_MAX - 1] = '\0';
    } else if (strcmp(rootFolder, "/") == 0) {
        snprintf(dirPath, sizeof(dirPath), "/%s", relPrefix);
    } else {
        snprintf(dirPath, sizeof(dirPath), "%s/%s", rootFolder, relPrefix);
    }
    File dir = sonoraOpenDir(dirPath);
    if (!dir || !dir.isDirectory()) { if (dir) dir.close(); return; }
    int nSeen = 0;
    File e = dir.openNextFile();
    while (e && !hitCap) {
        const char* nm = baseName(e.name());
        bool isDir = e.isDirectory();
        char nameBuf[MAX_NAME_LEN];
        strncpy(nameBuf, nm, sizeof(nameBuf) - 1);
        nameBuf[sizeof(nameBuf) - 1] = '\0';
        e.close();
        if (!(isDir ? isHiddenOrSystemDir(nameBuf) : (nameBuf[0] == '.'))) {
            char rel[160];
            if (relPrefix[0]) snprintf(rel, sizeof(rel), "%s/%s", relPrefix, nameBuf);
            else snprintf(rel, sizeof(rel), "%s", nameBuf);
            if (isDir) {
                indexWalkFolder(rootFolder, rel, walkDepth + 1, maxDepth, tmpOut, totalSongs, hitCap);
            } else if (isAudioFile(nameBuf)) {
                totalSongs++;
                if (totalSongs > (uint32_t)INDEX_MAX_SONGS) {
                    hitCap = true;
                    break;
                }
                int len = strlen(rel);
                if (queueCount < QUEUE_MAX && (queuePoolUsed + len + 1) < QNAME_POOL) {
                    queueOffset[queueCount] = queuePoolUsed;
                    memcpy(&queuePool[queuePoolUsed], rel, len + 1);
                    queuePoolUsed += len + 1;
                    queueCount++;
                }
                if (tmpOut) tmpOut.println(rel);
                uint8_t pct = (uint8_t)((totalSongs * 99UL) / (uint32_t)INDEX_MAX_SONGS);
                if (pct > 99) pct = 99;
                indexProgressPct = pct;
                if ((totalSongs & 31u) == 0 && uiMode == MODE_SEARCH) {
                    updateSearchFilter();
                    needsRedraw = true;
                }
            }
        }
        if ((++nSeen & 15) == 0) {
            sonoraSdUnlock();
            vTaskDelay(1);
            sonoraSdLock();
        }
        e = dir.openNextFile();
    }
    if (e) e.close();
    dir.close();
}

static uint16_t shuffleOrder[QUEUE_MAX];
static int      shufflePos = 0;
static bool restoreShuffleState();
static void generateShuffleRound(int avoidFirst, bool keepCurrentAtZero = false);

static void runFolderIndexCheck(const char* folder) {
    if (!folder || !folder[0] || sdMissing) return;
    uint32_t t0 = millis();
    indexOverLimit = false;
    musicFolderEmpty = false;

    sonoraSdLock();
    File rd = sonoraOpenDir(folder);
    if (!rd || !rd.isDirectory()) {
        if (rd) rd.close();
        sonoraSdUnlock();
        musicFolderMissing = true;
        needsRedraw = true;
        return;
    }
    uint32_t dirMt = (uint32_t)rd.getLastWrite();
    rd.close();

    // Check cached /.sonora/index.idx
    bool cacheHit = false;
    File idxF = SD.open("/.sonora/index.idx", FILE_READ);
    if (idxF && idxF.size() >= sizeof(SonoraIndexHeader)) {
        SonoraIndexHeader hdr;
        if (idxF.read((uint8_t*)&hdr, sizeof(hdr)) == sizeof(hdr) &&
            hdr.magic == SONORA_IDX_MAGIC &&
            hdr.incSub == (includeSubfolders ? 1 : 0) &&
            hdr.dirMtime == dirMt &&
            strcmp(hdr.folder, folder) == 0) {
            cacheHit = true;
            queueCount = 0; queuePoolUsed = 0;
            strncpy(queueFolder, folder, MY_PATH_MAX - 1);
            queueFolder[MY_PATH_MAX - 1] = '\0';
            char line[160];
            int nLines = 0;
            while (idxF.available() && queueCount < QUEUE_MAX) {
                int n = idxF.readBytesUntil('\n', line, sizeof(line) - 1);
                line[n] = '\0';
                while (n > 0 && (line[n - 1] == '\r' || line[n - 1] == ' ')) line[--n] = '\0';
                if (n > 0 && (queuePoolUsed + n + 1) < QNAME_POOL) {
                    queueOffset[queueCount] = queuePoolUsed;
                    memcpy(&queuePool[queuePoolUsed], line, n + 1);
                    queuePoolUsed += n + 1;
                    queueCount++;
                }
                if ((++nLines & 31) == 0) { sonoraSdUnlock(); vTaskDelay(1); sonoraSdLock(); }
            }
            indexOverLimit = (hdr.overLimit != 0);
            musicFolderEmpty = (hdr.songCount == 0);
            Serial.printf("[INDEX] cache hit songs=%lu ms=%lu\n", (unsigned long)hdr.songCount, (unsigned long)(millis() - t0));
        }
    }
    if (idxF) idxF.close();

    if (!cacheHit) {
        indexBuilding = true;
        indexProgressPct = 1;
        queueCount = 0; queuePoolUsed = 0;
        strncpy(queueFolder, folder, MY_PATH_MAX - 1);
        queueFolder[MY_PATH_MAX - 1] = '\0';
        ensureSonoraDir();
        File tmpOut = SD.open("/.sonora/index.tmp", FILE_WRITE);
        SonoraIndexHeader hdr = {};
        hdr.magic = SONORA_IDX_MAGIC;
        strncpy(hdr.folder, folder, MY_PATH_MAX - 1);
        hdr.incSub = includeSubfolders ? 1 : 0;
        hdr.dirMtime = dirMt;
        if (tmpOut) tmpOut.write((const uint8_t*)&hdr, sizeof(hdr));

        uint32_t totalSongs = 0;
        bool hitCap = false;
        indexWalkFolder(folder, "", 0, includeSubfolders ? 4 : 0, tmpOut, totalSongs, hitCap);
        if (tmpOut) {
            tmpOut.flush();
            tmpOut.seek(0);
            hdr.songCount = totalSongs;
            hdr.overLimit = hitCap ? 1 : 0;
            tmpOut.write((const uint8_t*)&hdr, sizeof(hdr));
            tmpOut.flush();
            tmpOut.close();
            SD.remove("/.sonora/index.idx");
            SD.rename("/.sonora/index.tmp", "/.sonora/index.idx");
        }
        indexOverLimit = hitCap;
        musicFolderEmpty = (totalSongs == 0);
        indexProgressPct = 100;
        indexBuilding = false;
        Serial.printf("[INDEX] rebuilt songs=%lu over=%d ms=%lu\n",
                      (unsigned long)totalSongs, hitCap ? 1 : 0, (unsigned long)(millis() - t0));
    }
    sonoraSdUnlock();

    if (indexOverLimit) {
        showToast("Folder >5000 songs! Pick smaller", 3000);
    } else if (musicFolderEmpty) {
        showToast("Folder empty! Settings > Music folder", 2500);
    }

    // Sort queueOffset alphabetically without holding sdMutex
    for (int i = 1; i < queueCount; i++) {
        uint16_t key = queueOffset[i]; int j = i - 1;
        while (j >= 0 && nameCmp(&queuePool[queueOffset[j]], &queuePool[key]) > 0) {
            queueOffset[j + 1] = queueOffset[j]; j--;
        }
        queueOffset[j + 1] = key;
    }

    if (!safeMode && queueCount > 0 && !decoder && playState == STOPPED) {
        int startPos = 0;
        if (isShufflePlayMode() && restoreShuffleState()) {
            startPos = shuffleOrder[shufflePos];
        } else {
            if (savedLastTrack[0]) {
                for (int i = 0; i < queueCount; i++) {
                    if (strcmp(queueName(i), savedLastTrack) == 0 || strcmp(baseName(queueName(i)), savedLastTrack) == 0) { startPos = i; break; }
                }
            }
            if (isShufflePlayMode()) generateShuffleRound(startPos, true);
        }
        playQueuePos(startPos, true);
        if (savedLastPos > 0 && playState == PAUSED && decoder) {
            sonoraAudioLock();
            if (curFormat == FMT_OPUS) {
                SonoraOpusGenerator* og = static_cast<SonoraOpusGenerator*>(decoder);
                if (og->seekToMs(savedLastPos)) skinElapsedMs = og->elapsedMs();
            } else if (curFormat == FMT_MP3 && file && file->getSize() > 0 && savedLastPos < file->getSize()) {
                file->seek((int32_t)savedLastPos, SEEK_SET);
                static_cast<AudioGeneratorMP3*>(decoder)->desync();
                if (curTotalMs > 0) skinElapsedMs = (uint32_t)(((uint64_t)curTotalMs * savedLastPos) / file->getSize());
            } else if (curFormat == FMT_WAV && file && savedLastPos > 44 && savedLastPos < file->getSize()) {
                uint32_t aligned = savedLastPos & ~3u;
                file->seek((int32_t)aligned, SEEK_SET);
                if (curTotalMs > 0) skinElapsedMs = (uint32_t)(((uint64_t)curTotalMs * aligned) / file->getSize());
            }
            sonoraAudioUnlock();
        }
    }
    if (uiMode == MODE_SEARCH) updateSearchFilter();
    needsRedraw = true;
}

static volatile int8_t pendingShakeDir = 0;

#ifdef SONORA_TEST
static bool testNextGyroSample(float& ax, float& ay, float& az, float& gx, float& gy, float& gz);
#endif

static void imuTaskFn(void* arg) {
    (void)arg;
    TickType_t lastWake = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(SHAKE_SAMPLE_MS);   // 8ms => 125 Hz
    bool wasActive = false;
    for (;;) {
        bool act = (shakeSkipEnabled && !screenIsOff && playState == PLAYING);
        bool sampleAlways = (uiMode == MODE_SHAKE_TEST) || (shakeSkip.calStep != ShakeSkipDetector::CAL_NONE);
        if (!act && !sampleAlways) {
            wasActive = false;
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        if (!wasActive) {
            wasActive = true;
            lastWake = xTaskGetTickCount();
        }
        int dir = 0;
#ifdef SONORA_TEST
        float ax, ay, az, gx, gy, gz;
        if (testNextGyroSample(ax, ay, az, gx, gy, gz)) {
            dir = shakeSkip.processImuSample(millis(), ax, ay, az, gx, gy, gz, act, shakeSens, !screenIsOff, shakeSkipEnabled, sampleAlways);
        } else {
            sonoraI2cLock();
            dir = shakeSkip.sample125Hz(millis(), act, shakeSens, !screenIsOff, shakeSkipEnabled, sampleAlways);
            sonoraI2cUnlock();
        }
#else
        sonoraI2cLock();
        dir = shakeSkip.sample125Hz(millis(), act, shakeSens, !screenIsOff, shakeSkipEnabled, sampleAlways);
        sonoraI2cUnlock();
#endif
        if (dir != 0 && pendingShakeDir == 0) pendingShakeDir = (int8_t)dir;
        vTaskDelayUntil(&lastWake, period > 0 ? period : 1);
    }
}

static void drawShakeTestScreen() {
    auto &d = M5Cardputer.Display;
    M5Canvas* c = skinCanvas(&d);
    if (!c) { freeArtSprites(); c = skinCanvas(&d); }
    if (!c) { showToast("Low memory!", 2000); return; }
    const int W = 240, H = 135;
    c->fillScreen(skinRgb(10, 8, 22));
    c->fillRect(0, 0, W, 16, skinRgb(24, 14, 48));
    c->drawFastHLine(0, 16, W, skinRgb(0, 229, 255));
    c->setFont(&fonts::Font0);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(255, 43, 214));
    c->drawString("SHAKE TEST / CALIBRATE", 4, 4);
    c->setTextDatum(top_right);
    c->setTextColor(skinRgb(0, 229, 255));
    c->drawString("` back", W - 4, 4);

    c->setTextDatum(top_left);
    if (shakeSkip.calStep == ShakeSkipDetector::CAL_TWISTS) {
        c->setTextColor(skinRgb(255, 220, 90));
        c->drawString("CALIBRATING TWIST (STEP 1/2)", 10, 32);
        char msg[40];
        snprintf(msg, sizeof msg, "Twist right & back 5 times: %d/5", shakeSkip.calCount);
        c->setTextColor(skinRgb(0, 229, 255));
        c->drawString(msg, 10, 54);
        c->setTextColor(skinRgb(170, 170, 200));
        c->drawString("` to cancel", 10, 82);
    } else if (shakeSkip.calStep == ShakeSkipDetector::CAL_STILL) {
        c->setTextColor(skinRgb(255, 220, 90));
        c->drawString("CALIBRATING OFFSET (STEP 2/2)", 10, 32);
        c->setTextColor(skinRgb(120, 255, 160));
        c->drawString("Hold device completely still (1.5s)...", 10, 54);
        c->setTextColor(skinRgb(170, 170, 200));
        c->drawString("` to cancel", 10, 82);
    } else {
        float thresh = shakeThresholdDps(shakeSens, shakeSkip.cal);
        char l1[48], l2[48], l3[48], l4[48];
        snprintf(l1, sizeof l1, "IMU:%s  Shake:%s(H)  Axis:%c%s",
                 shakeSkip.imuOk ? "OK" : "NONE", shakeSkipEnabled ? "ON" : "OFF",
                 shakeAxisName(shakeSkip.cal.axis), shakeSkip.cal.valid ? " cal" : "");
        snprintf(l2, sizeof l2, "Sens:%s (%.0f dps)[ENT]  C:Calibrate", shakeSensName(shakeSens), thresh);
        snprintf(l3, sizeof l3, "G:%+.0f,%+.0f,%+.0f  |a-1|:%.2f",
                 shakeSkip.lastGx, shakeSkip.lastGy, shakeSkip.lastGz, shakeSkip.lastADev);
        snprintf(l4, sizeof l4, "%s: %s", shakeSkip.lastAccepted ? "ACCEPTED" : shakeSkip.stateStr, shakeSkip.rejectReason);

        c->setTextColor(shakeSkip.imuOk ? skinRgb(120, 255, 160) : skinRgb(255, 90, 90));
        c->drawString(l1, 6, 22);
        c->setTextColor(skinRgb(220, 220, 245));
        c->drawString(l2, 6, 35);
        c->setTextColor(skinRgb(0, 229, 255));
        c->drawString(l3, 6, 48);

        // Live rate bar with threshold line
        const int bx = 6, by = 64, bw = W - 12, bh = 12;
        const float maxDps = 320.0f;
        c->fillRect(bx, by, bw, bh, skinRgb(24, 18, 42));
        c->drawRect(bx, by, bw, bh, skinRgb(70, 60, 110));
        int fillW = (int)((shakeSkip.lastAxisRate / maxDps) * (bw - 2));
        if (fillW > bw - 2) fillW = bw - 2;
        if (fillW > 0) c->fillRect(bx + 1, by + 1, fillW, bh - 2,
                                   shakeSkip.lastAxisRate >= thresh ? skinRgb(255, 43, 214) : skinRgb(0, 229, 255));
        int thX = bx + 1 + (int)((thresh / maxDps) * (bw - 2));
        if (thX > bx + bw - 2) thX = bx + bw - 2;
        c->drawFastVLine(thX, by - 2, bh + 4, skinRgb(255, 220, 90));

        c->setTextColor(shakeSkip.lastAccepted ? skinRgb(120, 255, 160) : skinRgb(255, 140, 140));
        c->drawString(l4, 6, 84);
        c->setTextColor(skinRgb(130, 130, 170));
        c->drawString("R->L = Next   L->R = Prev (125 Hz)", 6, H - 14);
    }
    skinSetReveal(240);
    skinPush(&d);
}


static void writeNowPlayingMarker(const char* full) {
    if (!full || !full[0]) return;
    strncpy(rtcCrashMarkerTrack, full, MY_PATH_MAX - 1);
    rtcCrashMarkerTrack[MY_PATH_MAX - 1] = '\0';
    rtcCrashMarkerMagic = CRASH_MARKER_MAGIC;
}

static void clearNowPlayingMarker() {
    rtcCrashMarkerMagic = 0;
}

struct FlacHeaderInfo {
    bool     valid = false;
    uint16_t minBlk = 0;
    uint16_t maxBlk = 0;
    uint32_t sampleRate = 0;
    uint8_t  channels = 0;
    uint8_t  bitsPerSample = 0;
    uint32_t totalMs = 0;
    uint32_t maxPicBytes = 0;
    bool     hasRg = false;
    float    rgDb = 0.0f;
};

static FlacHeaderInfo inspectFlacHeader(const char* path) {
    FlacHeaderInfo info;
    sonoraSdLock();
    File f = SD.open(path, FILE_READ);
    if (!f) { sonoraSdUnlock(); return info; }
    uint8_t hdr[42];
    if (f.read(hdr, 42) == 42 && memcmp(hdr, "fLaC", 4) == 0 && (hdr[4] & 0x7F) == 0) {
        info.minBlk = (uint16_t)((hdr[8] << 8) | hdr[9]);
        info.maxBlk = (uint16_t)((hdr[10] << 8) | hdr[11]);
        info.sampleRate = ((uint32_t)hdr[18] << 12) | ((uint32_t)hdr[19] << 4) | ((uint32_t)hdr[20] >> 4);
        info.channels = (uint8_t)(((hdr[20] >> 1) & 0x07) + 1);
        info.bitsPerSample = (uint8_t)((((hdr[20] & 0x01) << 4) | (hdr[21] >> 4)) + 1);
        uint64_t samples = ((uint64_t)(hdr[21] & 0x0F) << 32) | ((uint64_t)hdr[22] << 24) |
                           ((uint64_t)hdr[23] << 16) | ((uint64_t)hdr[24] << 8) | (uint64_t)hdr[25];
        if (info.sampleRate > 0 && samples > 0) info.totalMs = (uint32_t)((samples * 1000ULL) / info.sampleRate);
        info.valid = true;

        bool last = (hdr[4] & 0x80) != 0;
        uint32_t blkLen = ((uint32_t)hdr[5] << 16) | ((uint32_t)hdr[6] << 8) | hdr[7];
        uint32_t pos = 8 + blkLen;
        int guard = 0;
        while (!last && guard++ < 32 && pos + 4 <= f.size()) {
            f.seek(pos);
            uint8_t mh[4];
            if (f.read(mh, 4) != 4) break;
            last = (mh[0] & 0x80) != 0;
            uint8_t mtype = mh[0] & 0x7F;
            uint32_t mlen = ((uint32_t)mh[1] << 16) | ((uint32_t)mh[2] << 8) | mh[3];
            if (mtype == 6 && mlen > info.maxPicBytes) info.maxPicBytes = mlen;
            if (mtype == 4 && !info.hasRg && mlen > 0 && mlen <= 2048) {
                char vc[1024];
                uint32_t toRead = (mlen < sizeof(vc) - 1) ? mlen : (sizeof(vc) - 1);
                size_t got = f.read((uint8_t*)vc, toRead);
                vc[got] = '\0';
                auto findVcGain = [&](const char* key, bool isR128) -> bool {
                    size_t kl = strlen(key);
                    for (size_t i = 0; i + kl + 4 < got; i++) {
                        if (strncasecmp(vc + i, key, kl) == 0) {
                            float val = strtof(vc + i + kl, nullptr);
                            info.rgDb = isR128 ? (val / 256.0f + 5.0f) : val;
                            info.hasRg = true;
                            return true;
                        }
                    }
                    return false;
                };
                if (!findVcGain("REPLAYGAIN_TRACK_GAIN=", false)) {
                    findVcGain("R128_TRACK_GAIN=", true);
                }
            }
            pos += 4 + mlen;
        }
    }
    f.close();
    sonoraSdUnlock();
    return info;
}

static void scheduleTrackSwitch(int pos, bool gapless = false);

// Play queue[pos] from the current queueFolder (audio-first, deferred metadata/art/NVS).
static void playQueuePos(int pos, bool startPaused, bool gapless) {
    uint32_t t0 = millis();
    if (queueCount == 0) return;
    if (pos < 0) pos = queueCount - 1;
    if (pos >= queueCount) pos = 0;             // loop album
    queuePos = pos;

    char full[MY_PATH_MAX];
    if (strcmp(queueFolder, "/") == 0) snprintf(full, MY_PATH_MAX, "/%s", queueName(pos));
    else snprintf(full, MY_PATH_MAX, "%s/%s", queueFolder, queueName(pos));

    if (isProblemFile(full)) {
        Serial.printf("[SAFE] skipping problem file: %s\n", full);
        char skipMsg[48];
        snprintf(skipMsg, sizeof(skipMsg), "Skipped %s (crashed)", baseName(full));
        bool foundClean = false;
        for (int tries = 1; tries < queueCount; tries++) {
            int nextP = (pos + tries) % queueCount;
            if (strcmp(queueFolder, "/") == 0) snprintf(full, MY_PATH_MAX, "/%s", queueName(nextP));
            else snprintf(full, MY_PATH_MAX, "%s/%s", queueFolder, queueName(nextP));
            if (!isProblemFile(full)) { pos = nextP; queuePos = pos; foundClean = true; break; }
        }
        if (!foundClean) {
            stopPlayback(false);
            playState = STOPPED;
            nowPlaying[0] = '\0';
            showToast("All tracks in problem list", 2500);
            needsRedraw = true;
            return;
        }
        showToast(skipMsg, 1800);
    }

    // Show new title immediately before opening audio
    curArtist[0] = curTitle[0] = curAlbum[0] = '\0';
    strncpy(nowPlaying, baseName(queueName(pos)), sizeof(nowPlaying) - 1);
    nowPlaying[sizeof(nowPlaying) - 1] = '\0';
    needsRedraw = true;

    if (!gapless && playState == PLAYING) {
        applyHardwareVolume(0);   // brief mute/fade-out before clearing old audio
        delay(4);
    }
    stopPlayback(gapless);
    uint32_t tStop = millis();

    skinElapsedMs = 0;
    trackListenMs = 0;
    trackPlayCounted = false;
    abState = 0; abFracA = -1.0f; abFracB = -1.0f; abMsA = 0; abMsB = 0; abByteA = 0; abByteB = 0;
    curTotalMs = 0;
    curTrackRgDb = 0.0f;
    curFlacPicBytes = 0;
    curFormat = formatForName(queueName(pos));
    if (curFormat == FMT_OPUS && !opusEnabled) {
        stopPlayback(false);
        playState = STOPPED;
        snprintf(skinPopupMsg, sizeof(skinPopupMsg), "Opus disabled in Settings");
        skinPopupUntil = millis() + 1800;
        showToast("Opus disabled", 1800);
        needsRedraw = true;
        return;
    }

    // Check FLAC header & memory budget before allocating libflac decoder
    float flacRgDb = 0.0f;
    bool  flacHasRg = false;
    if (curFormat == FMT_FLAC) {
        FlacHeaderInfo fi = inspectFlacHeader(full);
        curFlacPicBytes = fi.maxPicBytes;
        if (fi.totalMs > 0) curTotalMs = fi.totalMs;
        flacHasRg = true; // already scanned VorbisComment (or none present)
        flacRgDb  = fi.hasRg ? fi.rgDb : 0.0f;
        uint32_t freeH = ESP.getFreeHeap();
        uint32_t maxB = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        uint32_t astk = audioTaskHandle ? (uint32_t)uxTaskGetStackHighWaterMark(audioTaskHandle) : 0;
        uint32_t istk = imuTaskHandle ? (uint32_t)uxTaskGetStackHighWaterMark(imuTaskHandle) : 0;
        uint32_t mstk = (uint32_t)uxTaskGetStackHighWaterMark(nullptr);
        Serial.printf("[FLAC] sr=%lu bps=%u ch=%u blk=%u..%u pic=%lu heap=%lu maxblk=%lu astk=%lu istk=%lu mstk=%lu file=%s\n",
                      (unsigned long)fi.sampleRate, (unsigned)fi.bitsPerSample, (unsigned)fi.channels,
                      (unsigned)fi.minBlk, (unsigned)fi.maxBlk, (unsigned long)fi.maxPicBytes,
                      (unsigned long)freeH, (unsigned long)maxB,
                      (unsigned long)astk, (unsigned long)istk, (unsigned long)mstk, full);
        const char* rejectReason = nullptr;
        uint32_t needMem = (uint32_t)(fi.channels ? fi.channels : 2) * (uint32_t)(fi.maxBlk ? fi.maxBlk : 4096) * 8UL + 12288UL;
        if (!fi.valid) rejectReason = "bad header";
        else if (fi.channels == 0 || fi.channels > 2) rejectReason = "channels>2";
        else if (fi.sampleRate == 0 || fi.sampleRate > 96000) rejectReason = "sr>96k";
        else if (fi.maxBlk == 0 || fi.maxBlk > 6144) rejectReason = "blk>6144";
        else if (needMem + 12288UL > freeH || (uint32_t)(fi.maxBlk * 4UL + 8192UL) > maxB) {
            freeArtSprites();
            freeH = ESP.getFreeHeap();
            maxB = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
            if (needMem + 12288UL > freeH || (uint32_t)(fi.maxBlk * 4UL + 8192UL) > maxB) {
                rejectReason = "low heap";
            }
        }
        if (rejectReason) {
            char msg[64];
            snprintf(msg, sizeof(msg), "FLAC too large: %s", rejectReason);
            Serial.printf("[FLAC_SKIP] %s (%s)\n", full, rejectReason);
            // Low heap is temporary, so only blacklist files that are unplayable by format.
            if (strcmp(rejectReason, "low heap") != 0) addProblemFile(full);
            showToast(msg, 2000);
            if (queueCount > 1 && consecutiveDamagedFiles < queueCount) {
                consecutiveDamagedFiles++;
                scheduleTrackSwitch((pos + 1) % queueCount, false);
            } else {
                playState = STOPPED;
                nowPlaying[0] = '\0';
            }
            return;
        }
    }

    // Write crash-safety marker BEFORE opening the file so early panics are recorded
    strncpy(lastCrashTrack, full, MY_PATH_MAX - 1);
    lastCrashTrack[MY_PATH_MAX - 1] = '\0';
    writeNowPlayingMarker(full);

    BufferedAudioFileSourceSD* newFile = new (std::nothrow) BufferedAudioFileSourceSD(full);
    uint32_t tOpen = millis();
    AudioFileSourceID3* newId3 = (newFile && newFile->isOpen()) ? new (std::nothrow) AudioFileSourceID3(newFile) : nullptr;
    if (newId3) newId3->RegisterMetadataCB(mp3MetadataCB, nullptr);
    AudioGenerator* newDec = nullptr;
    if (newId3) {
        switch (curFormat) {
            case FMT_FLAC: newDec = new (std::nothrow) SonoraFlacGenerator(); break;
            case FMT_WAV:  newDec = new (std::nothrow) AudioGeneratorWAV();  break;
            case FMT_AAC:  newDec = new (std::nothrow) AudioGeneratorAAC();  break;
            case FMT_OPUS: newDec = new (std::nothrow) SonoraOpusGenerator(); break;
            default:       newDec = new (std::nothrow) AudioGeneratorMP3();  break;
        }
    }
    if (!newFile || !newFile->isOpen() || !newId3 || !newDec) {
        sonoraLogAllocFail("playQueuePos_alloc");
        const bool openFailed = newFile && !newFile->isOpen();   // otherwise it was out of memory
        if (newDec) delete newDec;
        if (newId3) delete newId3;
        if (newFile) delete newFile;
        clearNowPlayingMarker();
        stopPlayback(false); playState = STOPPED; nowPlaying[0] = '\0'; curTotalMs = 0;
        if (openFailed) addProblemFile(full);
        showToast("Out of memory / bad file", 1800);
        if (queueCount > 1 && consecutiveDamagedFiles < queueCount) {
            consecutiveDamagedFiles++;
            scheduleTrackSwitch((pos + 1) % queueCount, false);
        }
        return;
    }
    if (startPaused) applyHardwareVolume(0);
    curAudioStartOffset = (curFormat == FMT_WAV) ? 44U : 0U;
    if (curFormat == FMT_MP3 && newFile && newFile->isOpen()) {
        uint8_t id3h[10];
        if (newFile->read(id3h, 10) == 10 && id3h[0] == 'I' && id3h[1] == 'D' && id3h[2] == '3') {
            uint32_t tagSz = ((uint32_t)(id3h[6] & 0x7F) << 21) | ((uint32_t)(id3h[7] & 0x7F) << 14) |
                             ((uint32_t)(id3h[8] & 0x7F) << 7)  |  (uint32_t)(id3h[9] & 0x7F);
            uint32_t ext = (id3h[5] & 0x10) ? 10U : 0U;
            curAudioStartOffset = 10U + tagSz + ext;
            if (curAudioStartOffset >= newFile->getSize()) curAudioStartOffset = 0U;
        }
        newFile->seek(0, SEEK_SET);
    }
    sonoraAudioLock();
    file = newFile;
    id3  = newId3;
    decoder = newDec;
    if (decoder->begin(id3, out)) {
        uint32_t tDec = millis();
        playState = startPaused ? PAUSED : PLAYING;
        dspSetReplayGainDb(0.0f);
        if (out) out->dspDirty();
        uint32_t pre0 = millis();
        if (!startPaused && !gapless) {
            // Pre-buffer up to 2 speaker chunks before unmuting so manual skips start without underrun stutter
            for (int pf = 0; pf < 16 && (millis() - pre0) < 35; pf++) {
                if (M5Cardputer.Speaker.isPlaying(0) >= 2) break;
                if (!decoder->loop()) { trackEndedFlag = true; break; }
            }
        }
        uint32_t preMs = millis() - pre0;
        dspTriggerFadeIn(curSpkRate);
        if (startPaused) {
            M5Cardputer.Speaker.stop();
        } else {
            markSettingsDirty();
        }
        sonoraAudioUnlock();
        applyHardwareVolume(volume);
        Serial.printf("[SKIP_AUDIO] gapless=%d prefill=%lums spkQ=%u underrun=%u\n",
                      gapless ? 1 : 0, (unsigned long)preMs,
                      (unsigned)M5Cardputer.Speaker.isPlaying(0), (unsigned)underrunCount);
        consecutiveDamagedFiles = 0;

        strncpy(postTrackPath, full, MY_PATH_MAX - 1);
        postTrackPath[MY_PATH_MAX - 1] = '\0';
        postTrackFormat = curFormat;
        postTrackRgDone = flacHasRg;
        curTrackRgDb    = flacRgDb;
        postTrackStage = 1;
        coverArtLoadedForCur = false;
        lyricsLoadedForCur = false;
        crashTrackSavedForCur = false;
        lastCrashTrackSaveMs = millis();

        Serial.printf("[CHG] stop=%lums open=%lums dec=%lums total=%lums\n",
                      (unsigned long)(tStop - t0), (unsigned long)(tOpen - tStop),
                      (unsigned long)(tDec - tOpen), (unsigned long)(tDec - t0));
        if (skipKeyPressMs != 0) {
            Serial.printf("[SKIP_TIME] key_to_audio=%lums\n", (unsigned long)(tDec - skipKeyPressMs));
            skipKeyPressMs = 0;
        }
    } else {
        sonoraAudioUnlock();
        if (startPaused) applyHardwareVolume(volume);
        sonoraSdLock();
        bool cardGone = (SD.cardType() == CARD_NONE);
        sonoraSdUnlock();
        stopPlayback(); playState = STOPPED; nowPlaying[0] = '\0'; curTotalMs = 0;
        if (cardGone) {
            sdMissing = true;
            snprintf(skinPopupMsg, sizeof(skinPopupMsg), "SD card removed");
            skinPopupUntil = millis() + 2500;
            showToast("SD card removed", 2500);
        } else {
            addProblemFile(full);
            snprintf(skinPopupMsg, sizeof(skinPopupMsg), "Skipped damaged file");
            skinPopupUntil = millis() + 1500;
            if (!startPaused && queueCount > 1 && consecutiveDamagedFiles + 1 < queueCount) {
                consecutiveDamagedFiles++;
                nextTrack(false);
                return;
            }
            consecutiveDamagedFiles = 0;
            if (!screenIsOff) showToast("Damaged audio file", 2000);
        }
        needsRedraw = true;
    }
    needsRedraw = true;
}

// ---------- Non-repeating shuffle & playback history ----------
static uint16_t playHist[64];
static int      playHistCount = 0;

static void pushPlayHistory(int pos) {
    if (pos < 0) return;
    if (playHistCount < 64) {
        playHist[playHistCount++] = (uint16_t)pos;
    } else {
        memmove(playHist, playHist + 1, 63 * sizeof(uint16_t));
        playHist[63] = (uint16_t)pos;
    }
}

static void saveShuffleState() {
    if (queueCount <= 0) return;
    settingsPrefs.begin("ember", false);
    settingsPrefs.putString("shfFolder", queueFolder);
    settingsPrefs.putInt("shfCount", queueCount);
    settingsPrefs.putInt("shfPos", shufflePos);
    settingsPrefs.putBytes("shfOrder", shuffleOrder, (size_t)queueCount * sizeof(uint16_t));
    settingsPrefs.end();
}

static bool restoreShuffleState() {
    if (queueCount <= 0) return false;
    char shfFolder[MY_PATH_MAX] = "";
    settingsPrefs.begin("ember", true);
    settingsPrefs.getString("shfFolder", shfFolder, sizeof(shfFolder));
    int cnt = settingsPrefs.getInt("shfCount", 0);
    int pos = settingsPrefs.getInt("shfPos", 0);
    size_t blen = settingsPrefs.getBytesLength("shfOrder");
    bool ok = (strcmp(shfFolder, queueFolder) == 0 && cnt == queueCount && blen == (size_t)queueCount * sizeof(uint16_t));
    if (ok) settingsPrefs.getBytes("shfOrder", shuffleOrder, blen);
    settingsPrefs.end();
    if (!ok) return false;
    if (pos < 0 || pos >= queueCount) pos = 0;
    shufflePos = pos;
    return true;
}

static void generateShuffleRound(int avoidFirst, bool keepCurrentAtZero) {
    if (queueCount <= 0) return;
    static uint16_t prevOrder[QUEUE_MAX];
    bool hadPrev = (queueCount > 2);
    if (hadPrev) memcpy(prevOrder, shuffleOrder, (size_t)queueCount * sizeof(uint16_t));

    for (int i = 0; i < queueCount; i++) shuffleOrder[i] = (uint16_t)i;
    if (keepCurrentAtZero && avoidFirst >= 0 && avoidFirst < queueCount) {
        shuffleOrder[0] = (uint16_t)avoidFirst;
        shuffleOrder[avoidFirst] = 0;
        for (int i = queueCount - 1; i > 1; i--) {
            int j = 1 + (int)(esp_random() % (uint32_t)i);
            uint16_t tmp = shuffleOrder[i];
            shuffleOrder[i] = shuffleOrder[j];
            shuffleOrder[j] = tmp;
        }
    } else {
        for (int i = queueCount - 1; i > 0; i--) {
            int j = (int)(esp_random() % (uint32_t)(i + 1));
            uint16_t tmp = shuffleOrder[i];
            shuffleOrder[i] = shuffleOrder[j];
            shuffleOrder[j] = tmp;
        }
        if (queueCount > 1 && avoidFirst >= 0 && shuffleOrder[0] == (uint16_t)avoidFirst) {
            int swapIdx = 1 + (int)(esp_random() % (uint32_t)(queueCount - 1));
            uint16_t tmp = shuffleOrder[0];
            shuffleOrder[0] = shuffleOrder[swapIdx];
            shuffleOrder[swapIdx] = tmp;
        }
        if (hadPrev && memcmp(prevOrder, shuffleOrder, (size_t)queueCount * sizeof(uint16_t)) == 0) {
            uint16_t tmp = shuffleOrder[1];
            shuffleOrder[1] = shuffleOrder[queueCount - 1];
            shuffleOrder[queueCount - 1] = tmp;
        }
    }
    shufflePos = 0;
    markShuffleDirty();
}

static const int UP_NEXT_MAX = 24;
static char upNextPaths[UP_NEXT_MAX][MY_PATH_MAX];
static int  upNextCount = 0;
static int  upNextCursor = 0;

static void addToPlayNext(const char* fullPath) {
    if (!fullPath || !fullPath[0]) return;
    if (upNextCount >= UP_NEXT_MAX) {
        showToast("Queue full", 1000);
        return;
    }
    strncpy(upNextPaths[upNextCount], fullPath, MY_PATH_MAX - 1);
    upNextPaths[upNextCount][MY_PATH_MAX - 1] = '\0';
    upNextCount++;
    snprintf(skinPopupMsg, sizeof(skinPopupMsg), "Queued (%d)", upNextCount);
    skinPopupUntil = millis() + 1000;
    if (uiMode == MODE_SKIN || uiMode == MODE_LYRICS) needsRedraw = true;
    else showToast(skinPopupMsg, 1000);
}

static int queueListCount() {
    return upNextCount + queueCount;
}

// Maps display row `idx` in MODE_QUEUE to a real queuePos (>=0) or negative index into upNextPaths (-1 - upIdx).
static int queueListItemAt(int idx, char* labelOut, size_t labelLen, bool* isPlayingOut) {
    if (isPlayingOut) *isPlayingOut = false;
    if (idx < upNextCount) {
        if (labelOut) snprintf(labelOut, labelLen, "+ %s", baseName(upNextPaths[idx]));
        return -1 - idx;
    }
    int qIdx = idx - upNextCount;
    int realPos = qIdx;
    if (isShufflePlayMode() && queueCount > 0) {
        int sIdx = (shufflePos + qIdx) % queueCount;
        realPos = (int)shuffleOrder[sIdx];
    } else if (queueCount > 0 && queuePos >= 0) {
        realPos = (queuePos + qIdx) % queueCount;
    }
    if (isPlayingOut) *isPlayingOut = (playState != STOPPED && realPos == queuePos && qIdx == 0);
    if (labelOut) snprintf(labelOut, labelLen, "%s", baseName(queueName(realPos)));
    return realPos;
}

static void drawQueueScreen() {
    auto &d = M5Cardputer.Display;
    M5Canvas* c = skinCanvas(&d);
    if (!c) { freeArtSprites(); c = skinCanvas(&d); }
    if (!c) { showToast("Low memory!", 2000); return; }
    const int W = 240, H = 135;
    c->fillScreen(skinRgb(12, 8, 24));
    c->fillRect(0, 0, W, 16, skinRgb(24, 14, 48));
    c->drawFastHLine(0, 16, W, skinRgb(0, 229, 255));
    c->setFont(&fonts::Font0);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(0, 229, 255));
    int total = queueListCount();
    char hdr[28];
    snprintf(hdr, sizeof hdr, isShufflePlayMode() ? "QUEUE SHF (%d)" : "QUEUE (%d)", total);
    c->drawString(hdr, 4, 4);
    c->setTextDatum(top_right);
    c->setTextColor(skinRgb(255, 43, 214));
    c->drawString("T next  ENT play  5/`", W - 4, 4);

    c->setTextDatum(top_left);
    if (total == 0) {
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(140, 140, 170));
        c->drawString("Queue empty", W / 2, 74);
    } else {
        if (upNextCursor >= total) upNextCursor = total - 1;
        if (upNextCursor < 0) upNextCursor = 0;
        int start = (upNextCursor >= 7) ? (upNextCursor - 6) : 0;
        for (int r = 0; r < 7 && (start + r) < total; r++) {
            int idx = start + r;
            int y = 20 + r * 15;
            bool sel = (idx == upNextCursor);
            bool isPlaying = false;
            char nm[48];
            queueListItemAt(idx, nm, sizeof(nm), &isPlaying);
            if (sel) c->fillRect(2, y - 1, W - 4, 13, skinRgb(48, 24, 84));
            c->setTextColor(sel ? skinRgb(0, 229, 255) : (isPlaying ? skinRgb(255, 220, 90) : skinRgb(210, 210, 235)));
            char row[56];
            snprintf(row, sizeof row, "%s%s", isPlaying ? "> " : "  ", nm);
            trimCanvasText(c, row, W - 12);
            c->drawString(row, 4, y + 2);
        }
    }
    skinSetReveal(240);
    skinPush(&d);
}


static bool enterSkin(int idx, bool withWipe);
static void leaveSkin();

static void toggleQueueScreen() {
    if (uiMode == MODE_QUEUE) {
        navBack();
        return;
    }
    int total = queueListCount();
    // Scroll & highlight directly on the currently playing track (right after Up Next items)
    upNextCursor = (queueCount > 0 && upNextCount < total) ? upNextCount : 0;
    navPush(MODE_QUEUE);
    sonoraLogMem("MODE_QUEUE");
    drawQueueScreen();
}

static bool playNextFromUpNext(bool allowGapless = false);

static void scheduleTrackSwitch(int pos, bool gapless) {
    if (queueCount == 0) return;
    if (pos < 0) pos = queueCount - 1;
    if (pos >= queueCount) pos = 0;
    queuePos = pos;
    curArtist[0] = curTitle[0] = curAlbum[0] = '\0';
    strncpy(nowPlaying, baseName(queueName(pos)), sizeof(nowPlaying) - 1);
    nowPlaying[sizeof(nowPlaying) - 1] = '\0';
    pendingTrackPos = pos;
    pendingTrackGapless = gapless;
    pendingTrackAt = millis() + 10;   // short coalesce window for rapid Next/Prev taps
    needsRedraw = true;
}

static void nextTrack(bool coalesce, bool allowGapless) {
    skipKeyPressMs = millis();
    if (playNextFromUpNext(allowGapless)) return;
    if (queueCount == 0) return;
    if (playState != STOPPED) pushPlayHistory(queuePos);
    int target = queuePos + 1;
    if (isShufflePlayMode() && queueCount > 1) {
        shufflePos++;
        if (shufflePos >= queueCount) generateShuffleRound(queuePos, false);
        else markShuffleDirty();
        target = shuffleOrder[shufflePos];
    } else if (playMode == PM_CONTINUOUS && target >= queueCount) {
        advanceToNextFolder(true);
        return;
    } else if (target >= queueCount) {
        target = 0;
    }
    bool useGap = allowGapless && gaplessEnabled;
    if (coalesce) scheduleTrackSwitch(target, useGap);
    else playQueuePos(target, false, useGap);
}

static bool playNextFromUpNext(bool allowGapless) {
    if (upNextCount <= 0) return false;
    char full[MY_PATH_MAX];
    strncpy(full, upNextPaths[0], MY_PATH_MAX - 1);
    full[MY_PATH_MAX - 1] = '\0';
    for (int i = 0; i < upNextCount - 1; i++) {
        memcpy(upNextPaths[i], upNextPaths[i + 1], MY_PATH_MAX);
    }
    upNextCount--;
    if (upNextCursor >= upNextCount) upNextCursor = upNextCount ? upNextCount - 1 : 0;

    // Resolve folder + filename into the queue without disturbing shuffleOrder/shufflePos
    char dir[MY_PATH_MAX];
    strncpy(dir, full, MY_PATH_MAX - 1);
    dir[MY_PATH_MAX - 1] = '\0';
    char* sl = strrchr(dir, '/');
    const char* fname = baseName(full);
    if (sl == dir) dir[1] = '\0';
    else if (sl) *sl = '\0';
    else strcpy(dir, "/");

    int savedShfPos = shufflePos;
    buildQueue(dir);
    int pos = 0;
    for (int i = 0; i < queueCount; i++) {
        if (strcmp(queueName(i), fname) == 0) { pos = i; break; }
    }
    if (savedShfPos < queueCount) shufflePos = savedShfPos;
    playQueuePos(pos, false, allowGapless && gaplessEnabled);
    return true;
}

static void prevTrack(bool coalesce = false) {
    skipKeyPressMs = millis();
    if (queueCount == 0) return;
    int target = queuePos - 1;
    if (playHistCount > 0) {
        target = (int)playHist[--playHistCount];
        if (isShufflePlayMode() && shufflePos > 0 && shuffleOrder[shufflePos - 1] == (uint16_t)target) {
            shufflePos--;
            markShuffleDirty();
        }
    } else if (isShufflePlayMode() && queueCount > 1) {
        shufflePos = (shufflePos - 1 + queueCount) % queueCount;
        markShuffleDirty();
        target = (int)shuffleOrder[shufflePos];
    } else if (target < 0) {
        target = queueCount - 1;
    }
    if (coalesce) scheduleTrackSwitch(target, false);
    else playQueuePos(target);
}

// ---------- Remote playback (Subsonic/Gonic, key 'w') ----------
// The album-art sprites (~44 KB) are the biggest runtime allocations; WiFi +
// HTTP need that heap on a no-PSRAM board, so they are freed while network
// mode is active and recreated lazily on SD playback (every user of the
// sprites is flag-guarded, so a freed sprite is safe).
static void logNavSwitch(const char* label, uint32_t t0Us, uint32_t u0) {
    navSwitchStartMs = millis();
    navSwitchTimingPending = true;
    Serial.printf("[NAV] -> %s dt=%luus underrun_delta=%u underrun_total=%u heap=%u maxblk=%u\n",
                  label, (unsigned long)(micros() - t0Us),
                  (unsigned)(underrunCount - u0), (unsigned)underrunCount,
                  (unsigned)ESP.getFreeHeap(),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
}

static AudioFileSource* activeAudioSource() {
    return (AudioFileSource*)file;
}

static void drawProgressBar() {}

// ---------- Seeking (Now Playing screen: left/right "arrow" keys) ----------
// The keyboard has no dedicated arrow keys -- this project already treats the
// punctuation cluster as one (KEY_BACK=',' sits in the "left" position,
// KEY_OPEN='/' in "right"), and that's what these bind to while on the Now
// Playing screen specifically; their browser meanings (back/open) are
// unaffected everywhere else -- see the keyboard handling in loop().
//
// There's no bitrate/duration parsing (see the progress bar's own comment), so
// seeking works the same way progress is displayed: as a fraction of the
// file's total byte size, not an exact time offset.
//
// Mechanically: AudioGeneratorMP3 has no seek API of its own, so this seeks
// the underlying AudioFileSourceSD directly (bypassing the decoder) and then
// calls the decoder's public desync(), which discards its buffered/stream-sync
// state. The next loop() call re-reads from the new file position and libmad
// resyncs to the next valid frame header on its own -- the same "lost sync"
// recovery path it already relies on at normal playback start.
//
// FLAC, WAV, and AAC have no equivalent recovery path (FLAC needs frame-aligned
// sync points it doesn't expose; WAV's internal read buffer/byte-counter would
// just desync permanently with no way to resync from outside the class; the
// Helix AAC decoder has no public desync either), so seeking is MP3-only for
// now -- seekBy() below no-ops for the other formats rather than corrupting
// playback.
static const float    SEEK_STEP_PCT = 0.02f;
static const uint32_t SEEK_HOLD_DELAY_MS = 350;
static const uint32_t SEEK_HOLD_REPEAT_MS = 180;
static const uint32_t SEEK_HOLD_FAST_MS   = 80;
static const uint32_t DOUBLE_TAP_MS = 400;
static unsigned long lastLeftTapTime = 0, lastRightTapTime = 0;
static unsigned long rightHoldNext = 0, leftHoldNext = 0;
static unsigned long rightHoldStart = 0, leftHoldStart = 0;
static int8_t seekIndicatorState = 0; // 0=none, +1=Seek>>, +2=Seek>>2x, -1=Seek<<, -2=Seek<<2x

static const char* seekIndicatorText(int8_t st) {
    switch (st) {
        case  1: return "Seek >>";
        case  2: return "Seek >> 2x";
        case -1: return "Seek <<";
        case -2: return "Seek << 2x";
        default: return "";
    }
}

static void setSeekIndicator(int8_t st) {
    if (seekIndicatorState == st) return;
    seekIndicatorState = st;
    if (!screenIsOff) needsRedraw = true;
}

static void resetSeekHoldState() {
    rightHoldStart = 0;
    leftHoldStart = 0;
    setSeekIndicator(0);
}

static void seekBySeconds(int32_t deltaSec) {
    AudioFileSource* src = activeAudioSource();
    if (!src || !decoder || playState == STOPPED) return;

    if (curFormat == FMT_AAC) {
        Serial.printf("[SEEK] fmt=AAC unsupported\n");
        snprintf(skinPopupMsg, sizeof(skinPopupMsg), "Seek not supported");
        skinPopupUntil = millis() + 1200;
        if (uiMode == MODE_SKIN || uiMode == MODE_LYRICS) needsRedraw = true;
        else showToast("Seek not supported", 1200);
        return;
    }

    bool wasPlaying = (playState == PLAYING);
    if (wasPlaying) applyHardwareVolume(0);   // mute briefly to prevent click/pop

    uint32_t size = src->getSize();
    uint32_t preElapMs = (curFormat == FMT_OPUS && decoder)
                       ? static_cast<SonoraOpusGenerator*>(decoder)->elapsedMs()
                       : skinElapsedMs;
    uint32_t tot = curTotalMs;
    int64_t reqMs = (int64_t)preElapMs + (int64_t)deltaSec * 1000;
    if (reqMs < 0) reqMs = 0;
    if (tot > 0 && (uint64_t)reqMs > tot) reqMs = (int64_t)tot;

    uint32_t byteOff = src->getPos();
    bool ok = false;

    if (curFormat == FMT_OPUS) {
#if SONORA_ENABLE_OPUS
        sonoraAudioLock();
        SonoraOpusGenerator* og = static_cast<SonoraOpusGenerator*>(decoder);
        ok = og->seekDeltaMs(deltaSec * 1000);
        if (ok) skinElapsedMs = og->elapsedMs();
        byteOff = src->getPos();
        sonoraAudioUnlock();
        consecutiveDamagedFiles = 0;
#endif
    } else if (curFormat == FMT_FLAC) {
        sonoraAudioLock();
        SonoraFlacGenerator* fg = static_cast<SonoraFlacGenerator*>(decoder);
        ok = fg->seekToMs((uint32_t)reqMs);
        if (ok) skinElapsedMs = (uint32_t)reqMs;
        byteOff = src->getPos();
        sonoraAudioUnlock();
        consecutiveDamagedFiles = 0;
    } else if (curFormat == FMT_WAV) {
        uint32_t effTot = tot ? tot : 1;
        uint32_t dataBytes = (size > 44) ? (size - 44) : size;
        uint32_t target = 44 + (uint32_t)((((uint64_t)dataBytes * (uint64_t)reqMs) / effTot) & ~3ULL);
        if (target >= size && size > 4) target = (size - 4) & ~3u;
        byteOff = target;
        sonoraAudioLock();
        ok = src->seek((int32_t)target, SEEK_SET);
        if (ok) skinElapsedMs = (uint32_t)reqMs;
        sonoraAudioUnlock();
        consecutiveDamagedFiles = 0;
    } else {
        if (size > 0) {
            uint32_t startOff = (curAudioStartOffset < size) ? curAudioStartOffset : 0U;
            uint32_t audioBytes = (size > startOff) ? (size - startOff) : size;
            int64_t target = 0;
            if (tot > 0) {
                target = (int64_t)startOff + (int64_t)(((uint64_t)audioBytes * (uint64_t)reqMs) / (uint64_t)tot);
            } else {
                target = (int64_t)src->getPos() + (int64_t)deltaSec * 24000;
            }
            if (target < (int64_t)startOff) target = (int64_t)startOff;
            uint32_t maxOff = (size > 512) ? (size - 512) : size;
            if (target > (int64_t)maxOff) target = (int64_t)maxOff;
            byteOff = (uint32_t)target;
            sonoraAudioLock();
            ok = src->seek((int32_t)target, SEEK_SET);
            static_cast<AudioGeneratorMP3*>(decoder)->desync();
            if (ok && tot > 0) skinElapsedMs = (uint32_t)reqMs;
            sonoraAudioUnlock();
            consecutiveDamagedFiles = 0;
        }
    }

    if (out) {
        sonoraAudioLock();
        out->discardBuffers();
        if (wasPlaying) dspTriggerFadeIn(curSpkRate);
        sonoraAudioUnlock();
    }
    if (wasPlaying) {
        applyHardwareVolume(volume);
    } else {
        M5Cardputer.Speaker.stop();
        applyHardwareVolume(volume);
        playState = PAUSED;
    }
    uint32_t postElapMs = (curFormat == FMT_OPUS && decoder)
                        ? static_cast<SonoraOpusGenerator*>(decoder)->elapsedMs()
                        : skinElapsedMs;
    Serial.printf("[SEEK] fmt=%d elap=%lu/%lums delta=%lds reqMs=%ld off=%lu ok=%d postPos=%lu/%lu postElap=%lums\n",
                  (int)curFormat, (unsigned long)preElapMs, (unsigned long)tot, (long)deltaSec,
                  (long)reqMs, (unsigned long)byteOff, ok ? 1 : 0,
                  (unsigned long)src->getPos(), (unsigned long)size, (unsigned long)postElapMs);
    needsRedraw = true;
}

static void seekByPercent(float pct) {
    if (curTotalMs > 0) {
        int32_t sec = (int32_t)lrintf(pct * (float)curTotalMs * 0.001f);
        if (sec == 0) sec = (pct >= 0.0f) ? 5 : -5;
        seekBySeconds(sec);
    } else {
        seekBySeconds(pct >= 0.0f ? 10 : -10);
    }
}

// Double-tapping left restarts the track instead of seeking backward. Reuses
// playQueuePos() (rather than seeking straight to byte 0) since byte 0 is the
// ID3 header, not the start of audio -- replaying the track properly skips it
// again instead of making the decoder resync through a wall of tag/art bytes.
static void restartTrack() {
    if (queueCount == 0) return;
    playQueuePos(queuePos);
}

// Used when the ALBUM_NEXT end-of-album setting is active: advance to the next
// sibling album folder and start playing its first track. Falls back to
// stopping if there's no sibling to advance to (e.g. a lone album folder).
static void playNextAlbum() {
    advanceToNextFolder(true);
}

static void togglePause() {
    sonoraAudioLock();
    if (playState == PLAYING) playState = PAUSED;
    else if (playState == PAUSED) { dspTriggerFadeIn(curSpkRate); playState = PLAYING; }
    sonoraAudioUnlock();
    if (playState == PAUSED) markSettingsDirty();
}

// ---------- Browser navigation ----------
static void enterFolder(int viewIdx) {
    if (depth >= MAX_DEPTH - 1) return;
    cursorStack[depth] = cursor; scrollStack[depth] = scroll; pageStack[depth] = pageIndex;
    const char* nm = entryName(viewIdx);
    if (strcmp(currentPath, "/") == 0) snprintf(currentPath, MY_PATH_MAX, "/%s", nm);
    else { int L = strlen(currentPath); snprintf(currentPath + L, MY_PATH_MAX - L, "/%s", nm); }
    depth++;
    loadDir();
    needsRedraw = true;
}
static void goBack() {
    if (depth == 0 || (musicFolder[0] && strcmp(currentPath, musicFolder) == 0)) {
        navJumpHome();
        return;
    }
    char* s = strrchr(currentPath, '/');
    if (s == currentPath) currentPath[1] = '\0';
    else if (s) *s = '\0';
    depth--;
    loadDir();
    // Page content isn't cached across folder changes (only thresholds are, and
    // those get overwritten by whatever folder was entered in between) -- walk
    // forward again to the page we were on. Bounded, cheap: at most a handful
    // of extra scans, same per-page cost as any other page load.
    for (int i = 0; i < pageStack[depth] && loadNextPage(); i++) {}
    cursor = cursorStack[depth]; scroll = scrollStack[depth];
    if (cursor >= entryCount) cursor = entryCount ? entryCount - 1 : 0;
    needsRedraw = true;
}

// Start playing the selected track: build the queue from THIS folder,
// find the selected track's position in the sorted queue, play from there.
static bool enterSkin(int idx, bool withWipe = true);   // forward declaration for openSelected

static void openSelected() {
    if (entryCount == 0) return;
    if (isDirAt(cursor)) { enterFolder(cursor); return; }

    buildQueue(currentPath);
    const char* sel = entryName(cursor);
    int startPos = 0;
    for (int i = 0; i < queueCount; i++) {
        if (strcmp(queueName(i), sel) == 0) { startPos = i; break; }
    }
    playHistCount = 0;
    if (isShufflePlayMode()) generateShuffleRound(startPos, true);
    playQueuePos(startPos);
    if (playState == PLAYING) {
        if (!enterSkin(activeSkin, false)) uiMode = MODE_SKIN;
    }
}

static void drawBrowserRow(int idx);   // defined below, in the drawing section

// Cursor moves are by far the most frequent redraw trigger while browsing, and
// a full drawBrowser() repaint (header + battery/volume icons + every visible
// row) on every single keypress was visibly flashing and stealing enough loop()
// time to cause an audible audio hiccup. If the cursor moved without scrolling
// the viewport, only the two rows that actually changed need to be touched.
// Moving past either end of the current page turns the page automatically
// (previous page's last entry / next page's first entry) rather than wrapping
// within the page -- existing keys, no new controls, one continuous list.
static void moveCursor(int delta) {
    if (entryCount == 0) return;
    int oldCursor = cursor;
    int oldScroll = scroll;
    bool turnedPage = false;
    cursor += delta;
    if (cursor < 0) {
        if (pageIndex > 0 && loadPrevPage()) turnedPage = true;
        cursor = entryCount ? entryCount - 1 : 0;   // wrap to last entry (page 0, or loadPrevPage failed)
    } else if (cursor >= entryCount) {
        if (pageHasMore && loadNextPage()) { cursor = 0; turnedPage = true; }
        else cursor = 0;                      // last page: wrap to first entry, as before
    }
    if (cursor < scroll) scroll = cursor;
    if (cursor >= scroll + visibleRows) scroll = cursor - visibleRows + 1;

    if (turnedPage || scroll != oldScroll) {
        needsRedraw = true;             // page or viewport changed -- every row's content changed
    } else if (cursor != oldCursor) {
        drawBrowserRow(oldCursor);
        drawBrowserRow(cursor);
    }
}
static void drawVolumeMeter();   // defined below, in the drawing section

static void changeVolume(int d) {
    volume += d;
    if (volume < 0) volume = 0;
    if (volume > 255) volume = 255;
    applyHardwareVolume(volume);
    volPopupUntil = millis() + 1000;
    markSettingsDirty();
    if (uiMode == MODE_SKIN) {
        needsRedraw = true;
    } else {
        drawVolumeMeter();   // instant feedback -- Now Playing has no other volume readout
    }
}

// ---------- Drawing ----------
// Trim text by pixel width, appending "~" if anything was cut.
// const-ref rather than by-value: this runs on every visible row on every
// cursor move, and the common case (text already fits) needs no mutation at
// all, so there's no reason to pay for a copy of the input just to hand it
// back unchanged.
static void trimToWidthBuf(LovyanGFX &d, char* buf, size_t bufSz, int maxW) {
    if (!buf || !buf[0] || d.textWidth(buf) <= maxW) return;
    int ellW = d.textWidth("~");
    size_t len = strlen(buf);
    while (len > 1 && d.textWidth(buf) > (maxW - ellW)) {
        len--;
        while (len > 0 && (((uint8_t)buf[len] & 0xC0) == 0x80)) len--;
        buf[len] = '\0';
    }
    if (len + 1 < bufSz) { buf[len] = '~'; buf[len + 1] = '\0'; }
}

// Now Playing text column layout, needed by the volume meter below (it starts
// directly above the artist text) as well as drawNowPlaying() itself. Fixed
// independently of COVER_Y/COVER_H so repositioning the art box doesn't move it.
static const int NP_TEXT_X = 120;
static const int NP_TEXT_Y = 22;
static const int NP_LINE_H = 18;

// ---------- Battery + volume meters (top-right, both screens) ----------
static const int BATT_W = 21, BATT_H = 10, BATT_NUB_W = 2, BATT_NUB_H = 6, BATT_MARGIN = 4;
static const int BATT_BARS = 5, BATT_BAR_GAP = 1;

static int battIconX() { return M5Cardputer.Display.width() - BATT_MARGIN - BATT_NUB_W - BATT_W; }

// The actual backdrop behind the top strip -- MODE_SETTINGS is an overlay, not
// its own backdrop, so its color depends on whichever mode it's on top of.
static uint16_t topStripBg() {
    UiMode effective = (uiMode == MODE_SETTINGS) ? navPreviousMode() : uiMode;
    return (effective == MODE_BROWSER) ? COL_HEADER : COL_NP_BG;
}

// Redraws itself against whichever background the active screen already painted
// (header bar in the browser, plain background on Now Playing), so it must be
// called after that background is drawn, not before. Icon only -- no percent
// text, so it doesn't distract from the track info below it. Drawn as an
// outline + up to BATT_BARS filled segments (COL_VOLUME) for the current
// level -- unfilled segments are just left blank rather than dimmed, so the
// icon stays a single tone instead of a two-tone gauge.
//
// isCharging() reflects the charge-controller's own state machine, which on
// this board doesn't reliably flip to "charging" even when a cable is in --
// getVBUSVoltage() (USB power actually present) is used instead, since
// "plugged in" is the simpler and more honest signal to show.
static void drawBatteryMeter() {
    auto &d = M5Cardputer.Display;
    uint16_t bg = topStripBg();

    const int iconX = battIconX();
    const int iconY = 5;

    d.fillRect(iconX - 1, 0, d.width() - (iconX - 1), ICON_STRIP_H, bg);   // clear stale meter

    sonoraI2cLock();
    int lvl = M5Cardputer.Power.getBatteryLevel();   // 0..100, -1 if unknown
    bool pluggedIn = M5Cardputer.Power.getVBUSVoltage() > 1000;   // mV; -1 if unsupported
    sonoraI2cUnlock();

    d.drawRect(iconX, iconY, BATT_W, BATT_H, COL_VOLUME);
    d.fillRect(iconX + BATT_W, iconY + (BATT_H - BATT_NUB_H) / 2, BATT_NUB_W, BATT_NUB_H, COL_VOLUME);

    int innerX = iconX + 1, innerY = iconY + 1, innerH = BATT_H - 2;
    int innerW = BATT_W - 2;

    if (pluggedIn) {
        // Charging: a plus in place of the level bars -- with isCharging()
        // unreliable, an exact "how full" read would be misleading anyway,
        // so this just signals "topping up" instead.
        int cx = innerX + innerW / 2, cy = innerY + innerH / 2;
        d.fillRect(cx - 2, cy, 5, 1, COL_VOLUME);
        d.fillRect(cx, cy - 2, 1, 5, COL_VOLUME);
    } else {
        int filled = (lvl >= 0) ? (lvl * BATT_BARS + 50) / 100 : 0;
        if (filled > BATT_BARS) filled = BATT_BARS; else if (filled < 0) filled = 0;
        int barW = (innerW - (BATT_BARS - 1) * BATT_BAR_GAP) / BATT_BARS;
        int pitch = barW + BATT_BAR_GAP;
        for (int i = 0; i < filled; i++) {
            d.fillRect(innerX + i * pitch, innerY, barW, innerH, COL_VOLUME);
        }
    }
}

// TV-OSD-style volume meter: a small speaker glyph (box + cone + two sound-wave
// arcs) followed by a row of segments spanning from a letter's width past the
// artist text to just short of the battery icon. At rest each unfilled segment
// is a small dim dot (reading as a dotted line); segments up to the current
// volume light up as solid bars.
static const int VOL_ICON_Y = 5;                          // same band as the battery icon
static const int VOL_BOX_W = 3, VOL_BOX_H = 6;             // speaker "coil"
static const int VOL_CONE_W = 5, VOL_CONE_HALF_H = 5;      // speaker cone
static const int VOL_WAVE_GAP = 2;                         // cone tip -> wave arcs' center
static const int VOL_WAVE_R1 = 3, VOL_WAVE_R2 = 6;         // inner/outer wave radii
static const int VOL_WAVE_ANGLE = 50;                      // arcs span +-this many degrees
static const int VOL_SEG_W = 4, VOL_SEG_GAP = 2, VOL_SEG_H = 10, VOL_DOT_SIZE = 2;
static const int VOL_GAP_BEFORE_BATT = 6;

static void drawVolumeMeter() {
    auto &d = M5Cardputer.Display;
    uint16_t bg = topStripBg();

    int apexX = NP_TEXT_X + VOL_BOX_W, apexY = VOL_ICON_Y + VOL_SEG_H / 2;
    int waveCx = apexX + VOL_CONE_W + VOL_WAVE_GAP;
    int iconRightEdge = waveCx + VOL_WAVE_R2;
    int letterGap = d.textWidth("A");   // "a letter's worth" of breathing room
    int segStartX = iconRightEdge + letterGap;
    int segEndX = battIconX() - VOL_GAP_BEFORE_BATT;
    int pitch = VOL_SEG_W + VOL_SEG_GAP;
    int segCount = (segEndX > segStartX) ? (segEndX - segStartX) / pitch : 0;

    d.fillRect(NP_TEXT_X, 0, segEndX - NP_TEXT_X, ICON_STRIP_H, bg);   // clear stale meter

    // speaker glyph: small box + a cone widening away from it + two sound-wave arcs
    d.fillRect(NP_TEXT_X, VOL_ICON_Y + (VOL_SEG_H - VOL_BOX_H) / 2, VOL_BOX_W, VOL_BOX_H, COL_VOLUME);
    d.fillTriangle(apexX, apexY, apexX + VOL_CONE_W, apexY - VOL_CONE_HALF_H,
                                  apexX + VOL_CONE_W, apexY + VOL_CONE_HALF_H, COL_VOLUME);
    d.drawArc(waveCx, apexY, VOL_WAVE_R1, VOL_WAVE_R1 + 1, -VOL_WAVE_ANGLE, VOL_WAVE_ANGLE, COL_VOLUME);
    d.drawArc(waveCx, apexY, VOL_WAVE_R2, VOL_WAVE_R2 + 1, -VOL_WAVE_ANGLE, VOL_WAVE_ANGLE, COL_VOLUME);

    // segment row: solid bars up to current volume, dim resting dots beyond
    int pct = (volume * 100) / 255;
    int lit = (segCount * pct) / 100;
    for (int i = 0; i < segCount; i++) {
        int sx = segStartX + i * pitch;
        if (i < lit) {
            d.fillRect(sx, VOL_ICON_Y, VOL_SEG_W, VOL_SEG_H, COL_VOLUME);
        } else {
            d.fillRect(sx + (VOL_SEG_W - VOL_DOT_SIZE) / 2, VOL_ICON_Y + (VOL_SEG_H - VOL_DOT_SIZE) / 2,
                       VOL_DOT_SIZE, VOL_DOT_SIZE, COL_DIM);
        }
    }
}

static void drawStatusIcons() {
    drawBatteryMeter();
    if (uiMode != MODE_BROWSER) drawVolumeMeter();
}

// Small hand-drawn folder icon (rect body + a little top tab), replacing the
// old "> " text prefix -- folders are already color-coded, so the icon is
// purely a visual affordance now rather than the only way to tell them apart.
static const int FOLDER_ICON_W = 12, FOLDER_ICON_H = 9;
static void drawFolderIcon(LovyanGFX &d, int x, int y, uint16_t color) {
    d.fillRect(x, y, 6, 2, color);
    d.fillRect(x, y + 2, FOLDER_ICON_W, FOLDER_ICON_H - 2, color);
}

// FONT_BROWSER (FreeSans) is a GFXfont with only the ASCII range -- no CJK or
// Cyrillic glyphs at all -- so anything containing a non-ASCII byte falls back
// to FONT_UI (Gothic, which has them) instead of rendering as tofu boxes.
static bool isAsciiOnly(const char* s) {
    for (const unsigned char* p = (const unsigned char*)s; *p; p++)
        if (*p >= 0x80) return false;
    return true;
}

// Common "smart"/typographic punctuation -- curly quotes, en/em dashes, the
// ellipsis character -- collapsed to its plain-ASCII equivalent. Most tag
// editors and streaming-service metadata use these instead of straight quotes
// even for ordinary English titles (e.g. "Don't Stop"), and FreeSans has none
// of them either, so without this an awful lot of everyday titles would fall
// back to Gothic over a single punctuation mark. Anything not in this list
// (real CJK/Cyrillic/accented-Latin text) passes through untouched, so it
// still correctly triggers the Gothic fallback in isAsciiOnly() afterward.
static void sanitizePunctuationBuf(const char* s, char* out, size_t outSz) {
    if (!out || outSz == 0) return;
    if (!s) { out[0] = '\0'; return; }
    size_t len = strlen(s);
    size_t i = 0, o = 0;
    while (i < len && o + 4 < outSz) {
        unsigned char c0 = (unsigned char)s[i];
        if (c0 < 0x80) { out[o++] = (char)c0; i += 1; continue; }

        uint32_t cp = c0;
        size_t clen = 1;
        if ((c0 & 0xE0) == 0xC0 && i + 1 < len) {
            cp = ((c0 & 0x1Fu) << 6) | ((unsigned char)s[i + 1] & 0x3Fu);
            clen = 2;
        } else if ((c0 & 0xF0) == 0xE0 && i + 2 < len) {
            cp = ((c0 & 0x0Fu) << 12) | (((unsigned char)s[i + 1] & 0x3Fu) << 6) | ((unsigned char)s[i + 2] & 0x3Fu);
            clen = 3;
        } else if ((c0 & 0xF8) == 0xF0 && i + 3 < len) {
            cp = ((c0 & 0x07u) << 18) | (((unsigned char)s[i + 1] & 0x3Fu) << 12)
               | (((unsigned char)s[i + 2] & 0x3Fu) << 6) | ((unsigned char)s[i + 3] & 0x3Fu);
            clen = 4;
        }

        switch (cp) {
            case 0x2018: case 0x2019: case 0x201A: case 0x2032: out[o++] = '\''; break;
            case 0x201C: case 0x201D: case 0x201E: case 0x2033: out[o++] = '"';  break;
            case 0x2013: case 0x2014: out[o++] = '-'; break;
            case 0x2026: out[o++] = '.'; out[o++] = '.'; out[o++] = '.'; break;
            default:
                for (size_t k = 0; k < clen && o + 1 < outSz; k++) out[o++] = s[i + k];
                break;
        }
        i += clen;
    }
    out[o] = '\0';
}

static void selectBrowserFontBuf(LovyanGFX &d, const char* raw, char* out, size_t outSz) {
    if (isAsciiOnly(raw)) {
        d.setFont(FONT_BROWSER);
        strncpy(out, raw ? raw : "", outSz - 1);
        out[outSz - 1] = '\0';
        return;
    }
    sanitizePunctuationBuf(raw, out, outSz);
    if (isAsciiOnly(out)) {
        d.setFont(FONT_BROWSER);
        return;
    }
    d.setFont(FONT_UI);
    strncpy(out, raw ? raw : "", outSz - 1);
    out[outSz - 1] = '\0';
}

static void drawBrowserRow(int idx) {
    if (idx < scroll || idx >= scroll + visibleRows || idx >= entryCount) return;
    auto &d = M5Cardputer.Display;
    int y = HEADER_H + (idx - scroll) * ROW_H;
    bool sel = (idx == cursor);
    uint16_t bg = sel ? COL_SEL_BG : COL_BG;
    uint16_t fg = sel ? COL_SEL_FG : (isDirAt(idx) ? COL_FOLDER : COL_FILE);

    if (sel) d.fillRoundRect(2, y + 1, d.width() - 4, ROW_H - 2, 4, bg);
    else     d.fillRect(0, y, d.width(), ROW_H, bg);
    d.setTextColor(fg, bg);

    int textX = 4;
    if (isDirAt(idx)) {
        drawFolderIcon(d, 6, y + (ROW_H - FOLDER_ICON_H) / 2, fg);
        textX = 6 + FOLDER_ICON_W + 5;
    }
    char text[128];
    selectBrowserFontBuf(d, entryName(idx), text, sizeof(text));
    int availW = d.width() - textX - 4;
    trimToWidthBuf(d, text, sizeof(text), availW);
    d.setCursor(textX, y + (ROW_H - d.fontHeight()) / 2);
    d.print(text);
}

static void breadcrumbBuf(char* out, size_t outSz) {
    if (depth == 0) {
        strncpy(out, "Library", outSz - 1);
        out[outSz - 1] = '\0';
    } else {
        const char* p = (currentPath[0] == '/') ? (currentPath + 1) : currentPath;
        size_t o = 0;
        while (*p && o + 6 < outSz) {
            if (*p == '/') {
                out[o++] = ' '; out[o++] = ' '; out[o++] = '/'; out[o++] = ' '; out[o++] = ' ';
            } else {
                out[o++] = *p;
            }
            p++;
        }
        out[o] = '\0';
    }
    if (pageIndex > 0 || pageHasMore) {
        size_t l = strlen(out);
        snprintf(out + l, outSz - l, "  (pg %d)", pageIndex + 1);
    }
}

static void drawBrowser() {
    auto &d = M5Cardputer.Display;
    d.fillRect(0, 0, d.width(), d.height(), COL_BG);
    d.fillRect(0, 0, d.width(), HEADER_H, COL_HEADER);
    char rawCrumb[128], crumb[128];
    breadcrumbBuf(rawCrumb, sizeof(rawCrumb));
    selectBrowserFontBuf(d, rawCrumb, crumb, sizeof(crumb));
    trimToWidthBuf(d, crumb, sizeof(crumb), d.width() - 90);
    d.setTextColor(theme.headerText, COL_HEADER);
    d.setCursor(4, (HEADER_H - d.fontHeight()) / 2);
    d.print(crumb);   // 90 ~= reserved for battery+volume icons
    drawStatusIcons();

    if (entryCount == 0) {
        d.setFont(FONT_BROWSER);
        d.setTextColor(COL_DIM, COL_BG);
        d.setCursor(4, HEADER_H + 6); d.print("(empty)");
        return;
    }
    for (int row = 0; row < visibleRows; row++) {
        int idx = scroll + row;
        if (idx >= entryCount) break;
        drawBrowserRow(idx);
    }
}

// ---------- Paged Folder Picker (20 folders/page, "[ Use this folder ]" first row) ----------
static const int PICKER_PAGE_SIZE = 20;
static char pickerPath[MY_PATH_MAX] = "/";
static char pickerFolders[PICKER_PAGE_SIZE][MAX_NAME_LEN];
static int  pickerCount = 0;
static int  pickerCursor = 0;   // 0 = "[ Use this folder ]", 1..pickerCount = folders
static int  pickerScroll = 0;
static int  pickerPage = 0;
static bool pickerHasMore = false;
static char pickerThresh[MAX_PAGE_DEPTH][MAX_NAME_LEN];

static void loadPickerPage(bool afterThresh, const char* thresh) {
    sonoraSdLock();
    pickerCount = 0;
    pickerHasMore = false;
    File dir = sonoraOpenDir(pickerPath);
    if (!dir || !dir.isDirectory()) {
        if (dir) dir.close();
        sonoraSdUnlock();
        pickerCursor = 0; pickerScroll = 0;
        return;
    }
    int nSeen = 0;
    File e = dir.openNextFile();
    while (e) {
        if (e.isDirectory()) {
            const char* nm = baseName(e.name());
            if (!isHiddenOrSystemDir(nm)) {
                if (!afterThresh || nameCmp(nm, thresh) > 0) {
                    int ins = pickerCount;
                    while (ins > 0 && nameCmp(pickerFolders[ins - 1], nm) > 0) ins--;
                    if (ins >= PICKER_PAGE_SIZE) {
                        pickerHasMore = true;
                    } else {
                        if (pickerCount >= PICKER_PAGE_SIZE) pickerHasMore = true;
                        int last = (pickerCount < PICKER_PAGE_SIZE) ? pickerCount : (PICKER_PAGE_SIZE - 1);
                        for (int k = last; k > ins; k--) {
                            memcpy(pickerFolders[k], pickerFolders[k - 1], MAX_NAME_LEN);
                        }
                        strncpy(pickerFolders[ins], nm, MAX_NAME_LEN - 1);
                        pickerFolders[ins][MAX_NAME_LEN - 1] = '\0';
                        if (pickerCount < PICKER_PAGE_SIZE) pickerCount++;
                    }
                }
            }
        }
        e.close();
        if ((++nSeen & 15) == 0) {
            sonoraSdUnlock();
            vTaskDelay(1);
            sonoraSdLock();
        }
        e = dir.openNextFile();
    }
    if (e) e.close();
    dir.close();
    sonoraSdUnlock();
    if (pickerCount > 0 && pickerPage < MAX_PAGE_DEPTH) {
        strncpy(pickerThresh[pickerPage], pickerFolders[pickerCount - 1], MAX_NAME_LEN - 1);
        pickerThresh[pickerPage][MAX_NAME_LEN - 1] = '\0';
    }
    pickerCursor = 0;
    pickerScroll = 0;
}

static void drawPickerScreen() {
    auto &d = M5Cardputer.Display;
    M5Canvas* c = skinCanvas(&d);
    if (!c) { freeArtSprites(); c = skinCanvas(&d); }
    if (!c) return;
    const int W = 240, H = 135;
    c->fillScreen(skinRgb(10, 8, 22));
    c->fillRect(0, 0, W, 18, skinRgb(24, 14, 48));
    c->drawFastHLine(0, 18, W, skinRgb(0, 229, 255));
    c->setFont(&fonts::Font0);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(0, 229, 255));
    char hdr[48];
    if (pickerHasMore || pickerPage > 0) snprintf(hdr, sizeof hdr, "PICK P%d: %s", pickerPage + 1, pickerPath);
    else                                 snprintf(hdr, sizeof hdr, "PICK: %s", pickerPath);
    trimCanvasText(c, hdr, W - 44);
    c->drawString(hdr, 4, 5);
    c->setTextDatum(top_right);
    c->setTextColor(skinRgb(255, 43, 214));
    c->drawString("` Up", W - 4, 5);
    c->setTextDatum(top_left);

    const int vis = 7;
    if (pickerCursor < pickerScroll) pickerScroll = pickerCursor;
    if (pickerCursor >= pickerScroll + vis) pickerScroll = pickerCursor - vis + 1;
    int totalRows = 1 + pickerCount;
    for (int r = 0; r < vis && (pickerScroll + r) < totalRows; r++) {
        int idx = pickerScroll + r;
        int y = 21 + r * 15;
        bool sel = (idx == pickerCursor);
        if (sel) c->fillRect(2, y - 1, W - 4, 14, skinRgb(48, 24, 84));
        if (idx == 0) {
            c->setTextColor(sel ? skinRgb(60, 255, 110) : skinRgb(0, 229, 255));
            c->drawString("[ Use this folder ]", 6, y + 2);
        } else {
            const char* fn = pickerFolders[idx - 1];
            uint16_t fg = sel ? skinRgb(255, 255, 255) : skinRgb(210, 215, 240);
            if (sel) {
                skinDrawScrollTitle(c, fn, 16, y + 2, W - 22, 11, millis(), fg, false);
            } else {
                char disp[64];
                strncpy(disp, fn, sizeof(disp) - 1);
                disp[sizeof(disp) - 1] = '\0';
                trimCanvasText(c, disp, W - 22);
                c->setTextColor(fg);
                c->drawString(disp, 16, y + 2);
            }
            c->setTextColor(skinRgb(255, 210, 60));
            c->drawString(">", 6, y + 2);
        }
    }
    c->setFont(&fonts::Font0);
    c->setTextColor(skinRgb(140, 150, 185));
    c->drawString("ENT Open/Use  ,/. Page  ` Up/Back", 4, H - 9);
    skinPush(&d);
}

static void openFolderPicker(bool atStartup) {
    pickerAtStartup = atStartup;
    strcpy(pickerPath, "/");
    pickerPage = 0;
    loadPickerPage(false, "");
    if (atStartup) {
        navClear();
        uiMode = MODE_PICKER;
    } else {
        navPush(MODE_PICKER);
    }
    needsRedraw = true;
}

static void confirmPickerFolder() {
    strncpy(musicFolder, pickerPath, MY_PATH_MAX - 1);
    musicFolder[MY_PATH_MAX - 1] = '\0';
    musicFolderMissing = false;
    musicFolderEmpty = false;
    indexOverLimit = false;
    strncpy(currentPath, musicFolder, MY_PATH_MAX - 1);
    currentPath[MY_PATH_MAX - 1] = '\0';
    depth = 0;
    if (strcmp(currentPath, "/") != 0) {
        for (const char* p = currentPath; *p; p++) {
            if (*p == '/' && depth < MAX_DEPTH - 1) depth++;
        }
    }
    for (int i = 0; i < MAX_DEPTH; i++) { cursorStack[i] = 0; scrollStack[i] = 0; pageStack[i] = 0; }
    queueCount = 0; queuePoolUsed = 0; queuePos = 0;
    stopPlayback();
    playState = STOPPED;
    nowPlaying[0] = '\0';
    saveSettings();
    loadDir();
    sonoraSdLock();
    SD.remove("/.sonora/index.idx");   // FAT folder dates do not reliably change when songs are added
    sonoraSdUnlock();
    runFolderIndexCheck(musicFolder);
    navClear();
    enterSkin(activeSkin, false);
    showToast("Music folder set", 1500);
    needsRedraw = true;
}

// ---------- Settings screen ----------
static void drawNowPlaying();   // defined below, in the Now Playing section

// Just the box itself, no backdrop -- used for in-place cursor-move/value-cycle
// updates so they don't have to pay for a full browser/Now-Playing repaint
// (that full repaint, including an album-art sprite blit, was previously
// happening on every single settings keystroke and was audible as a hiccup).
static void drawSettingsBox() {
    auto &d = M5Cardputer.Display;
    // FreeSans (FONT_BROWSER) instead of the Gothic fallback font -- every
    // label/value on this screen is plain ASCII (English words, digits, a
    // plain apostrophe in theme names like "90's Sweater"), so there's never
    // a need to fall back, unlike the browser's file/folder names.
    d.setFont(FONT_BROWSER);

    const int titleH = 24;   // fits FreeSans's ~22px line height with a little breathing room
    const int boxW = d.width() - 40;
    const int boxH = titleH + SETTINGS_VISIBLE * ROW_H + 8;
    const int boxX = (d.width() - boxW) / 2;
    const int boxY = (d.height() - boxH) / 2;

    d.fillRect(boxX, boxY, boxW, boxH, COL_BG);
    d.drawRect(boxX, boxY, boxW, boxH, TFT_WHITE);
    d.setTextColor(COL_FOLDER, COL_BG);
    d.setCursor(boxX + 6, boxY + (titleH - d.fontHeight()) / 2);
    d.print("Settings");
    if (selfTestHasFailWarning()) {
        d.setTextColor(skinRgb(255, 175, 40), COL_BG);
        d.setCursor(boxX + 76, boxY + (titleH - d.fontHeight()) / 2);
        d.print("!Self-test");
    }

    const char* names[SETTINGS_COUNT]  = { "Backlight", "Screen off", "Play mode", "Screenshots", "Audio output", "Theme", "ReplayGain", "Train weather", "Shake skip", "Shake test", "Battery saver", "Opus codec", "Gapless", "Controls", "Shortcuts guide", "Problem files", "Listening stats", "Music folder", "Bass", "Lo-Fi", "Day/Night", "Set time", "Run self-test", "Ask at start", "Subfolders" };
    static const char* weatherLabels[] = { "Clear", "Rain", "Snow" };
    char mfVal[16] = "SD Root";
    if (musicFolder[0] && strcmp(musicFolder, "/") != 0) {
        const char* bn = baseName(musicFolder);
        if (strlen(bn) > 12) {
            snprintf(mfVal, sizeof mfVal, "%.11s.", bn);
        } else {
            strncpy(mfVal, bn, sizeof(mfVal) - 1);
            mfVal[sizeof(mfVal) - 1] = '\0';
        }
    }
    char probStr[12];
    snprintf(probStr, sizeof probStr, "%d", problemFileCount);
    time_t clkNow = time(nullptr);
    char clkStr[12] = "Not set";
    if (clkNow >= 1700000000L) {
        struct tm ti; localtime_r(&clkNow, &ti);
        snprintf(clkStr, sizeof clkStr, "%02d:%02d", ti.tm_hour, ti.tm_min);
    }
    const char* values[SETTINGS_COUNT] = {
        backlightLabels[settingBacklightIdx],
        screenOffLabels[settingScreenOffIdx],
        playModeLabels[playMode],
        onOffLabels[settingScreenshotsEnabled ? 1 : 0],
        audioOutputLabels[settingAudioOutput],
        themeLabelAt(settingThemeIdx),
        onOffLabels[replayGainEnabled ? 1 : 0],
        weatherLabels[trainSceneMode % 3],
        onOffLabels[shakeSkipEnabled ? 1 : 0],
        ">",
        battSaverLabels[settingBattSaver],
        onOffLabels[opusEnabled ? 1 : 0],
        onOffLabels[gaplessEnabled ? 1 : 0],
        ">",
        ">",
        probStr,
        ">",
        mfVal,
        dspBassModeName(bassMode),
        dspLofiModeName(lofiMode),
        onOffLabels[dayNightEnabled ? 1 : 0],
        clkStr,
        selfTestHasFailWarning() ? "!Warn" : ">",
        onOffLabels[askFolderAtStart ? 1 : 0],
        onOffLabels[includeSubfolders ? 1 : 0],
    };
    for (int row = 0; row < SETTINGS_VISIBLE; row++) {
        int i = settingsScroll + row;
        if (i >= SETTINGS_COUNT) break;
        int y = boxY + titleH + row * ROW_H;
        bool sel = (i == settingsCursor);
        uint16_t bg = sel ? COL_SEL_BG : COL_BG;
        uint16_t fg = sel ? COL_SEL_FG : COL_FOLDER;
        d.fillRect(boxX + 2, y, boxW - 4, ROW_H, bg);
        d.setTextColor(fg, bg);
        int textY = y + (ROW_H - d.fontHeight()) / 2;
        d.setCursor(boxX + 6, textY);
        d.print(names[i]);
        int vw = d.textWidth(values[i]);
        d.setCursor(boxX + boxW - 6 - vw, textY);
        d.print(values[i]);
    }

    // Small hand-drawn triangles in the title bar corner -- same spirit as
    // drawFolderIcon() elsewhere, rather than relying on an arrow glyph
    // FreeSans doesn't have -- indicating there's more to scroll to.
    int indX = boxX + boxW - 14;
    if (settingsScroll > 0) {
        d.fillTriangle(indX, boxY + 15, indX - 4, boxY + 20, indX + 4, boxY + 20, COL_FOLDER);
    }
    if (settingsScroll + SETTINGS_VISIBLE < SETTINGS_COUNT) {
        int by = boxY + boxH - 2;
        d.fillTriangle(indX, by, indX - 4, by - 5, indX + 4, by - 5, COL_FOLDER);
    }
}

static void drawSkinFrame();

static void drawSettings() {
    UiMode prev = navPreviousMode();
    if (prev == MODE_SKIN) drawSkinFrame();
    else                   drawBrowser();
    drawSettingsBox();
}

// Applies and advances the currently-selected setting to its next option.
// Redraws just the box in place -- see drawSettingsBox() note above -- except
// for Theme, which repaints the full backdrop too (drawSettings()) so you can
// actually see what the new palette looks like on the rest of the screen
// without backing out of Settings first. That's a heavier redraw than the
// other rows get, same cost as entering/exiting Settings, but it only happens
// on a deliberate, infrequent action, not a rapid held-key repeat.
static void drawSetTimeScreen() {
    auto &d = M5Cardputer.Display;
    M5Canvas* c = skinCanvas(&d);
    if (!c) return;
    const int W = 240, H = 135;
    c->fillScreen(skinRgb(12, 8, 24));
    c->fillRect(0, 0, W, 16, skinRgb(24, 14, 48));
    c->drawFastHLine(0, 16, W, skinRgb(0, 229, 255));
    c->setFont(&fonts::Font0);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(0, 229, 255));
    c->drawString("SET TIME (24H)", 4, 4);
    c->setTextDatum(top_right);
    c->setTextColor(skinRgb(255, 43, 214));
    c->drawString("` Back", W - 4, 4);

    char hb[4], mb[4];
    snprintf(hb, sizeof hb, "%02d", setTimeHour);
    snprintf(mb, sizeof mb, "%02d", setTimeMin);

    c->setFont(&fonts::FreeSansBold18pt7b);
    c->setTextDatum(middle_center);
    c->fillRoundRect(54, 44, 52, 42, 6, setTimeField == 0 ? skinRgb(48, 24, 84) : skinRgb(20, 14, 42));
    c->drawRoundRect(54, 44, 52, 42, 6, setTimeField == 0 ? skinRgb(0, 229, 255) : skinRgb(60, 40, 95));
    c->setTextColor(skinRgb(255, 255, 255));
    c->drawString(hb, 80, 65);

    c->drawString(":", 120, 63);

    c->fillRoundRect(134, 44, 52, 42, 6, setTimeField == 1 ? skinRgb(48, 24, 84) : skinRgb(20, 14, 42));
    c->drawRoundRect(134, 44, 52, 42, 6, setTimeField == 1 ? skinRgb(0, 229, 255) : skinRgb(60, 40, 95));
    c->drawString(mb, 160, 65);

    c->setFont(&fonts::Font0);
    c->setTextColor(skinRgb(180, 200, 235));
    c->drawString(", / : Field   ; . : +/-   ENT: Save", W / 2, 114);
    skinPush(&d);
}
static void openControls();
static void leaveSkin();
static void eqApply();

static void openGuide(bool fromSettings);
static SelfTestContext buildSelfTestCtx();

static void cycleSetting(int idx) {
    switch (idx) {
        case 0:
            settingBacklightIdx = (settingBacklightIdx + 1) % BACKLIGHT_COUNT;
            M5Cardputer.Display.setBrightness(backlightValues[settingBacklightIdx]);
            break;
        case 1:
            settingScreenOffIdx = (settingScreenOffIdx + 1) % SCREEN_OFF_COUNT;
            break;
        case 2:
            playMode = (PlayMode)((playMode + 1) % PM_COUNT);
            if (isShufflePlayMode() && queueCount > 0) generateShuffleRound(queuePos, true);
            break;
        case 3:
            settingScreenshotsEnabled = !settingScreenshotsEnabled;
            break;
        case 4:
            settingAudioOutput = (AudioOutputMode)((settingAudioOutput + 1) % AUDIO_OUT_MODE_COUNT);
            if (out) out->dspDirty();
            break;
        case 5:
            settingThemeIdx = (settingThemeIdx + 1) % totalThemeCount();
            theme = themeAt(settingThemeIdx);
            markSettingsDirty();
            drawSettings();
            return;
        case 6:
            replayGainEnabled = !replayGainEnabled;
            dspSetReplayGainDb(replayGainEnabled ? curTrackRgDb : 0.0f);
            if (out) out->dspDirty();
            break;
        case 7:
            trainSceneMode = (trainSceneMode + 1) % 3;
            break;
        case 8:
            shakeSkipEnabled = !shakeSkipEnabled;
            shakeSkip.reset();
            break;
        case 9:
            freeArtSprites();
            navPush(MODE_SHAKE_TEST);
            sonoraLogMem("MODE_SHAKE_TEST");
            drawShakeTestScreen();
            return;
        case 10:
            settingBattSaver = (BattSaverMode)((settingBattSaver + 1) % BATT_SAVER_MODE_COUNT);
            if (settingBattSaver == BATT_SAVER_OFF) {
                battSaverActive = false;
                if (!screenIsOff) M5Cardputer.Display.setBrightness(backlightValues[settingBacklightIdx]);
            } else if (settingBattSaver == BATT_SAVER_ON) {
                battSaverActive = true;
                if (!screenIsOff) M5Cardputer.Display.setBrightness(64);
            }
            break;
        case 11:
            opusEnabled = !opusEnabled;
            break;
        case 12:
            gaplessEnabled = !gaplessEnabled;
            break;
        case 13:
            openControls();
            return;
        case 14:
            openGuide(true);
            return;
        case 15:
            problemCursor = 0;
            navPush(MODE_PROBLEMS);
            sonoraLogMem("MODE_PROBLEMS");
            drawProblemsScreen();
            return;
        case 16:
            statsConfirmReset = false;
            navPush(MODE_STATS);
            sonoraLogMem("MODE_STATS");
            drawStatsScreen();
            return;
        case 17:
            openFolderPicker(false);
            return;
        case 18:
            bassMode = (BassMode)((bassMode + 1) % BASS_MODE_COUNT);
            eqApply();
            break;
        case 19:
            lofiMode = (LofiMode)((lofiMode + 1) % LOFI_MODE_COUNT);
            dspSetLofiMode(lofiMode, 44100);
            if (out) out->dspDirty();
            break;
        case 20:
            dayNightEnabled = !dayNightEnabled;
            break;
        case 21: {
            time_t now = time(nullptr);
            if (now >= 1700000000L) {
                struct tm ti; localtime_r(&now, &ti);
                setTimeHour = (uint8_t)ti.tm_hour;
                setTimeMin  = (uint8_t)ti.tm_min;
            } else {
                setTimeHour = 12; setTimeMin = 0;
            }
            setTimeField = 0;
            navPush(MODE_SET_TIME);
            drawSetTimeScreen();
            return;
        }
        case 22:
            selfTestRun(buildSelfTestCtx(), true);
            needsRedraw = true;
            drawSettings();
            return;
        case 23:
            askFolderAtStart = !askFolderAtStart;
            break;
        case 24:
            includeSubfolders = !includeSubfolders;
            if (musicFolder[0]) runFolderIndexCheck(musicFolder);
            break;
    }
    saveSettings();
    drawSettingsBox();
}

// ---------- Now Playing screen ----------
// Title-line marquee. The decision to scroll at all is a plain character-count
// threshold -- not a pixel-width comparison -- so it doesn't depend on
// font-metric measurements lining up between contexts. Short titles are just
// printed once, like the artist/album lines, and never touched again.
//
// Reverted to the original direct-draw, two-copy, fast implementation at the
// user's request -- later attempts (sprite compositing, slower speed,
// monotonic-tick tiling) were meant to fix flicker/overlap/staleness but the
// title still wasn't scrolling right, so this goes back to the first known
// state to re-evaluate from there rather than layering on another fix blind.
// Plain Now Playing screen removed; Home is MODE_SKIN (Drive/Train/Waveform).

// Amplitude-history visualizer, bottom-right. Composited into a small sprite
// (same flicker-avoidance reasoning as the title marquee) sized/positioned
// once in setup() since it needs d.width()/height(), then just blitted here.
// ---------- SONORA skins (Now Playing -> KEY_FULLVIS cycles through them) ----------
static bool     skinOpen = false;         // canvas allocated and MODE_SKIN active
static float    skinBassAvg = 0.0f;       // moving average used for beat detection
static uint32_t toastUntil = 0;

static void showToast(const char* msg, uint32_t durMs) {
    auto &d = M5Cardputer.Display;
    d.setFont(&fonts::FreeSansBold9pt7b);
    int w = d.textWidth(msg) + 16, h = 26;
    int x = (d.width() - w) / 2, y = d.height() - h - 8;
    d.fillRoundRect(x, y, w, h, 6, TFT_BLACK);
    d.drawRoundRect(x, y, w, h, 6, rgb565(0, 229, 255));
    d.setTextColor(TFT_WHITE, TFT_BLACK);
    d.setTextDatum(middle_center);
    d.drawString(msg, d.width() / 2, y + h / 2);
    d.setTextDatum(top_left);
    toastUntil = millis() + durMs;
}

static void leaveSkin() {
    if (!skinOpen) return;
    SKINS[activeSkin]->release();
    skinOpen = false;
}

static const char* folderFallbackName() {
    if (!queueFolder[0]) return "";
    if (strcmp(queueFolder, "/") == 0) return "SD Root";
    const char* s = strrchr(queueFolder, '/');
    return (s && s[1]) ? (s + 1) : queueFolder;
}

static const char* nextTrackPreviewTitle() {
    if (upNextCount > 0) return baseName(upNextPaths[0]);
    if (queueCount <= 1) return "";
    if (isShufflePlayMode() && queueCount > 1) {
        int np = (shufflePos + 1) % queueCount;
        return baseName(queueName(shuffleOrder[np]));
    }
    int np = (queuePos + 1) % queueCount;
    return baseName(queueName(np));
}

static SkinState buildSkinState() {
    SkinState st;
    st.title     = curTitle[0] ? curTitle : (nowPlaying[0] ? nowPlaying : "SONORA");
    st.artist    = curArtist;
    st.album     = curAlbum;
    st.folder    = folderFallbackName();
    st.statusMsg = sdMissing ? "SD card missing"
                 : (noMusicFound ? "No music found on SD"
                 : (playState == STOPPED ? "Press 6 to choose music" : ""));
    AudioFileSource* src = activeAudioSource();
    st.progress  = src ? safeProgress(src->getPos(), src->getSize()) : 0.0f;
    st.abA       = abFracA;
    st.abB       = abFracB;
    st.elapsedMs = (curFormat == FMT_OPUS && decoder)
                 ? static_cast<SonoraOpusGenerator*>(decoder)->elapsedMs()
                 : skinElapsedMs;
    st.totalMs   = curTotalMs;
    st.trackNum  = (queueCount > 0 && playState != STOPPED) ? (queuePos + 1) : 0;
    st.trackTotal = queueCount;
    st.volumePct = (volume * 100) / 255;
    {
        static uint32_t lastBattPollMs = 0;
        static int cachedBattPct = -1;
        static bool cachedPlugged = false;
        if (lastBattPollMs == 0 || millis() - lastBattPollMs >= 5000) {
            lastBattPollMs = millis();
            sonoraI2cLock();
            cachedBattPct = M5Cardputer.Power.getBatteryLevel();
            cachedPlugged = M5Cardputer.Power.getVBUSVoltage() > 1000;
            sonoraI2cUnlock();
        }
        st.batteryPct = cachedBattPct;
        st.pluggedIn = cachedPlugged;
    }
    st.playing   = (playState == PLAYING);
    st.stopped   = (playState == STOPPED);
    st.hasLyrics = lyricsAvailable();
    st.abActive  = (abState == 2);
    st.shuffle   = isShufflePlayMode();
    st.repeat    = (playMode == PM_LOOP);
    st.playMode  = (uint8_t)playMode;
    st.lofi      = (uint8_t)lofiMode;
    st.bassLevel = (uint8_t)bassMode;
    st.bitrateKbps = estimatedKbps();
    st.eqPreset  = eqPresetName();
    st.eqGains   = eqGains;
    st.eqLevels  = eqBandLevels;
    st.nextTitle = nextTrackPreviewTitle();
    st.trainScene = trainSceneMode;
    {
        time_t clk = time(nullptr);
        if (dayNightEnabled && clk >= 1700000000L) {
            struct tm ti; localtime_r(&clk, &ti);
            st.dayNight = true;
            st.hour24 = (uint8_t)ti.tm_hour;
            st.minute = (uint8_t)ti.tm_min;
        } else {
            st.dayNight = false;
            st.hour24 = 22;
            st.minute = 0;
        }
    }
    st.coverThumb = coverThumbHasArt ? coverThumb : nullptr;
    st.sleepRemSec = (sleepUntilMs != 0 && (int32_t)(sleepUntilMs - millis()) > 0)
                   ? (uint32_t)((sleepUntilMs - millis() + 999) / 1000) : 0;
    st.volPopup  = (volPopupUntil != 0 && (int32_t)(millis() - volPopupUntil) < 0);
    st.popupMsg  = (seekIndicatorState != 0)
                 ? seekIndicatorText(seekIndicatorState)
                 : ((skinPopupUntil != 0 && (int32_t)(millis() - skinPopupUntil) < 0) ? skinPopupMsg : "");
    st.levelL = lastLevelL;
    st.levelR = lastLevelR;
    float bass = clamp01(lastBassEnvelope * 4.0f);
    st.bass = bass;
    st.beat = bass > skinBassAvg * 1.4f + 0.05f;
    skinBassAvg += 0.08f * (bass - skinBassAvg);
    st.seekDir = seekIndicatorState;
    st.nowMs = millis();
    st.outputDelayMs = scopeDelayMs;
    st.sampleRate = scopeSampleRate;
    st.raw = scopeRing;
    st.rawFrames = SCOPE_RING_LEN;
    st.rawWriteIdx = scopeWriteIdx;
    return st;
}

// Single quick redraw on skin entry (no blocking 8-frame wipe).
static void drawSkinFrame();

static void drawSkinWithWipe() {
    skinSetReveal(240);
    drawSkinFrame();
}

static bool enterSkin(int idx, bool withWipe) {
    (void)withWipe;
    uint32_t t0 = micros();
    uint32_t u0 = underrunCount;
    auto &d = M5Cardputer.Display;
    if (idx < 0 || idx >= SKIN_COUNT) idx = 0;
    activeSkin = idx;
    if (!SKINS[idx]->init(&d)) {
        Serial.println("skin canvas alloc failed");
        showToast("Low memory!", 2000);
        return false;
    }
    skinOpen = true;
    uiMode = MODE_SKIN;
    markSettingsDirty();
    needsRedraw = true;
    logNavSwitch(SKINS[idx]->name, t0, u0);
    return true;
}

static void drawSkinFrame() {
    if (!skinOpen) return;
    SkinState st = buildSkinState();
    SKINS[activeSkin]->draw(&M5Cardputer.Display, st);
}

// ---------- SONORA 10-band equalizer screen (key 'e') ----------
static const char* eqPresetName() {
    if (eqPreset < DSP_PRESET_COUNT) return dspPresetName((DspPreset)eqPreset);
    if (eqPreset == DSP_PRESET_COUNT)     return "Custom 1";
    if (eqPreset == DSP_PRESET_COUNT + 1) return "Custom 2";
    if (eqPreset == DSP_PRESET_COUNT + 2) return "Custom 3";
    return "Edited";
}

static void eqApply() {            // push the gains + bass to the audio path and remember them (debounced NVS write)
    sonoraAudioLock();
    if (out) out->dspDirty();      // reconfigured with the real sample rate on the next sample
    if (playState != PLAYING) {
        dspSetBassMode(bassMode, curSpkRate);
        dspSetGains(eqGains, curSpkRate);
    }
    sonoraAudioUnlock();
    markSettingsDirty();
}

static void selectEqPreset(int p) {
    eqPreset = p;
    if (eqPreset >= DSP_PRESET_COUNT && eqPreset < EQ_MANUAL) {
        int slot = eqPreset - DSP_PRESET_COUNT;
        eqSaveSlot = slot;
        memcpy(eqGains, customEqSlots[slot], DSP_BANDS);
    } else if (eqPreset < DSP_PRESET_COUNT) {
        dspPresetGains((DspPreset)eqPreset, eqGains);
    }
    eqApply();
}

static void cycleEqPresetPopup() {
    int next = (eqPreset >= DSP_PRESET_COUNT + CUSTOM_EQ_SLOTS - 1) ? 0 : eqPreset + 1;
    selectEqPreset(next);
    snprintf(skinPopupMsg, sizeof(skinPopupMsg), "EQ: %s", eqPresetName());
    skinPopupUntil = millis() + 1000;
    if (uiMode == MODE_SKIN || uiMode == MODE_LYRICS) {
        needsRedraw = true;
    } else {
        showToast(skinPopupMsg, 1000);
    }
}

static void cycleBassMode() {
    bassMode = (BassMode)((bassMode + 1) % BASS_MODE_COUNT);
    eqApply();
    snprintf(skinPopupMsg, sizeof(skinPopupMsg), "Bass: %s", dspBassModeName(bassMode));
    skinPopupUntil = millis() + 1000;
    if (uiMode == MODE_EQ) {
        snprintf(eqNotice, sizeof(eqNotice), "Bass: %s", dspBassModeName(bassMode));
        eqNoticeUntil = millis() + 1000;
    } else if (uiMode == MODE_SKIN || uiMode == MODE_LYRICS) {
        needsRedraw = true;
    } else {
        showToast(skinPopupMsg, 1000);
    }
}

static void toggleLofi() {
    lofiMode = (LofiMode)((lofiMode + 1) % LOFI_MODE_COUNT);
    sonoraAudioLock();
    if (out) out->dspDirty();
    if (playState != PLAYING) dspSetLofiMode(lofiMode, curSpkRate);
    sonoraAudioUnlock();
    markSettingsDirty();
    snprintf(skinPopupMsg, sizeof(skinPopupMsg), "Lo-Fi: %s", dspLofiModeName(lofiMode));
    skinPopupUntil = millis() + 1000;
    if (uiMode == MODE_SKIN || uiMode == MODE_LYRICS) {
        needsRedraw = true;
    } else {
        showToast(skinPopupMsg, 1000);
    }
}

// ---------- Lyrics & Help screens ----------

static void drawLyricsScreen() {
    auto &d = M5Cardputer.Display;
    const char* title = curTitle[0] ? curTitle : (nowPlaying[0] ? nowPlaying : "SONORA");
    const char* pop = (seekIndicatorState != 0)
                    ? seekIndicatorText(seekIndicatorState)
                    : ((skinPopupUntil != 0 && (int32_t)(millis() - skinPopupUntil) < 0) ? skinPopupMsg : "");
    if (!lyricsDraw(&d, title, skinElapsedMs, (uint8_t)lofiMode, (uint8_t)bassMode, pop)) {
        freeArtSprites();
        lyricsDraw(&d, title, skinElapsedMs, (uint8_t)lofiMode, (uint8_t)bassMode, pop);
    }
}

static void toggleLyrics() {
    if (uiMode == MODE_LYRICS) {
        navBack();
        return;
    }
    navPush(MODE_LYRICS);
}

// ---------- First-Run Shortcuts Guide & Settings > Controls ----------
struct GuidePage { KeyGroup group; int startIdx; int count; };
static GuidePage guidePages[12];
static int guidePageCount = 0;
static int guidePageIdx = 0;

static void buildGuidePages() {
    guidePageCount = 0;
    const int PER_PAGE = 5;
    for (int g = 0; g < GRP_COUNT; g++) {
        int idxs[ACT_COUNT], cnt = 0;
        for (int i = 0; i < ACT_COUNT; i++) {
            if (KEYMAP[i].group == (KeyGroup)g) idxs[cnt++] = i;
        }
        for (int s = 0; s < cnt && guidePageCount < 12; s += PER_PAGE) {
            guidePages[guidePageCount].group = (KeyGroup)g;
            guidePages[guidePageCount].startIdx = s;
            guidePages[guidePageCount].count = (cnt - s < PER_PAGE) ? (cnt - s) : PER_PAGE;
            guidePageCount++;
        }
    }
}

static void drawGuideScreen() {
    auto &d = M5Cardputer.Display;
    M5Canvas* c = skinCanvas(&d);
    if (!c) { freeArtSprites(); c = skinCanvas(&d); }
    if (!c) return;
    if (guidePageCount == 0) buildGuidePages();
    const GuidePage& pg = guidePages[guidePageIdx];

    const int W = 240, H = 135;
    c->fillScreen(skinRgb(12, 8, 24));
    c->fillRect(0, 0, W, 17, skinRgb(24, 14, 48));
    c->drawFastHLine(0, 17, W, skinRgb(0, 229, 255));

    c->setFont(&fonts::Font0);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(255, 43, 214));
    char hdr[32];
    snprintf(hdr, sizeof hdr, "SHORTCUTS: %s", groupTitle(pg.group));
    c->drawString(hdr, 4, 5);

    c->setTextDatum(top_right);
    c->setTextColor(skinRgb(0, 229, 255));
    char pgn[16];
    snprintf(pgn, sizeof pgn, "%d/%d", guidePageIdx + 1, guidePageCount);
    c->drawString(pgn, W - 4, 5);

    // Collect items in this group and draw the current slice
    int idxs[ACT_COUNT], cnt = 0;
    for (int i = 0; i < ACT_COUNT; i++) {
        if (KEYMAP[i].group == pg.group) idxs[cnt++] = i;
    }
    for (int r = 0; r < pg.count; r++) {
        const KeyBinding& kb = KEYMAP[idxs[pg.startIdx + r]];
        int y = 24 + r * 18;
        char kbuf[8];
        formatKeyName(kb.currentKey, kbuf, sizeof(kbuf));
        c->fillRoundRect(6, y - 1, 30, 13, 3, skinRgb(36, 20, 68));
        c->drawRoundRect(6, y - 1, 30, 13, 3, skinRgb(0, 229, 255));
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(255, 255, 255));
        c->drawString(kbuf, 21, y + 5);
        c->setTextDatum(top_left);
        c->setTextColor(skinRgb(225, 225, 245));
        c->drawString(kb.name, 44, y + 2);
    }

    c->fillRect(0, H - 14, W, 14, skinRgb(18, 12, 36));
    c->setTextDatum(middle_center);
    c->setTextColor(skinRgb(150, 210, 255));
    c->drawString(", / ; < Page > . /   ENT: Done", W / 2, H - 7);
    skinSetReveal(240);
    skinPush(&d);
}


static void openGuide(bool fromSettings) {
    (void)fromSettings;
    guidePageIdx = 0;
    buildGuidePages();
    navPush(MODE_GUIDE);
    drawGuideScreen();
}

static bool selfTestProbeDecode(const char* path) {
    if (!path || !path[0]) return false;
    AudioFormat fmt = formatForName(path);
    if (fmt == FMT_OPUS && !opusEnabled) return false;
    BufferedAudioFileSourceSD* sf = new BufferedAudioFileSourceSD(path);
    if (!sf || !sf->isOpen()) { delete sf; return false; }
    AudioFileSourceID3* sId3 = new AudioFileSourceID3(sf);
    AudioGenerator* dec = nullptr;
    switch (fmt) {
        case FMT_FLAC: dec = new AudioGeneratorFLAC(); break;
        case FMT_WAV:  dec = new AudioGeneratorWAV();  break;
        case FMT_AAC:  dec = new AudioGeneratorAAC();  break;
        case FMT_OPUS: dec = new SonoraOpusGenerator(); break;
        default:       dec = new AudioGeneratorMP3();  break;
    }
    class NullOut : public AudioOutput {
    public:
        int frames = 0;
        bool begin() override { return true; }
        bool ConsumeSample(int16_t[2]) override { frames++; return frames < 64; }
    } nout;
    bool ok = (dec && sId3 && dec->begin(sId3, &nout));
    if (ok) {
        for (int i = 0; i < 4 && nout.frames == 0; i++) {
            if (!dec->loop()) break;
        }
        ok = (nout.frames > 0);
    }
    if (dec) { dec->stop(); delete dec; }
    if (sId3) delete sId3;
    delete sf;
    return ok;
}

static void selfTestPlayTone() {
    applyHardwareVolume(volume > 0 ? (volume < 110 ? volume : 110) : 95);
    M5Cardputer.Speaker.tone(440, 140, 0, true);
    delay(160);
    M5Cardputer.Speaker.stop(0);
    applyHardwareVolume(volume);
}

static SelfTestContext buildSelfTestCtx() {
    SelfTestContext c;
    c.musicDir = musicFolder[0] ? musicFolder : "/";
    c.audioOutLabel = audioOutputLabels[settingAudioOutput];
    c.sdMissing = sdMissing;
    c.sdLock = sonoraSdLock;
    c.sdUnlock = sonoraSdUnlock;
    c.i2cLock = sonoraI2cLock;
    c.i2cUnlock = sonoraI2cUnlock;
    c.stopPlaybackFn = []() { stopPlayback(false); playState = STOPPED; };
    c.probeDecodeFn = selfTestProbeDecode;
    c.playQuietToneFn = selfTestPlayTone;
    return c;
}

static void closeGuide() {
    if (!guideSeen) { guideSeen = true; saveSettings(); }
    navBack();
        if (!selfTestIsDone()) {
            selfTestRun(buildSelfTestCtx(), false);
            lastInputTime = millis();
            needsRedraw = true;
        }
}

static int  ctrlCursor = 0;
static bool ctrlWaitingKey = false;
static int  ctrlSwapConflict = -1;
static char ctrlPendingKey = 0;
static bool ctrlConfirmReset = false;
static char ctrlNotice[32] = "";

static void drawControlsScreen() {
    auto &d = M5Cardputer.Display;
    M5Canvas* c = skinCanvas(&d);
    if (!c) { freeArtSprites(); c = skinCanvas(&d); }
    if (!c) return;
    const int W = 240, H = 135;
    const int totalItems = ACT_COUNT + 1;   // +1 for Reset to defaults
    c->fillScreen(skinRgb(12, 8, 24));
    c->fillRect(0, 0, W, 16, skinRgb(24, 14, 48));
    c->drawFastHLine(0, 16, W, skinRgb(0, 229, 255));
    c->setFont(&fonts::Font0);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(255, 43, 214));
    c->drawString("CONTROLS", 4, 4);
    c->setTextDatum(top_right);
    c->setTextColor(skinRgb(0, 229, 255));
    c->drawString("ENT edit   ` back", W - 4, 4);

    int start = (ctrlCursor >= 7) ? (ctrlCursor - 6) : 0;
    for (int r = 0; r < 7 && (start + r) < totalItems; r++) {
        int idx = start + r;
        int y = 20 + r * 15;
        bool sel = (idx == ctrlCursor);
        if (sel) c->fillRect(2, y - 1, W - 4, 13, skinRgb(48, 24, 84));
        if (idx < ACT_COUNT) {
            c->setTextDatum(top_left);
            c->setTextColor(sel ? skinRgb(0, 229, 255) : skinRgb(220, 220, 240));
            c->drawString(KEYMAP[idx].name, 6, y + 2);
            char kbuf[8];
            formatKeyName(KEYMAP[idx].currentKey, kbuf, sizeof(kbuf));
            c->setTextDatum(top_right);
            c->setTextColor(sel ? skinRgb(255, 255, 255) : skinRgb(255, 190, 80));
            c->drawString(kbuf, W - 8, y + 2);
        } else {
            c->setTextDatum(top_left);
            c->setTextColor(sel ? skinRgb(255, 80, 120) : skinRgb(220, 140, 160));
            c->drawString("Reset to defaults", 6, y + 2);
        }
    }

    if (ctrlWaitingKey || ctrlSwapConflict >= 0 || ctrlConfirmReset || ctrlNotice[0]) {
        c->fillRoundRect(14, 44, W - 28, 44, 5, skinRgb(10, 4, 22));
        c->drawRoundRect(14, 44, W - 28, 44, 5, skinRgb(255, 43, 214));
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(255, 255, 255));
        if (ctrlConfirmReset) {
            c->drawString("Reset all keys to defaults?", W / 2, 58);
            c->setTextColor(skinRgb(0, 229, 255));
            c->drawString("ENT: Yes   `: Cancel", W / 2, 74);
        } else if (ctrlSwapConflict >= 0) {
            char msg[40];
            snprintf(msg, sizeof msg, "Used by %s", KEYMAP[ctrlSwapConflict].name);
            c->drawString(msg, W / 2, 58);
            c->setTextColor(skinRgb(0, 229, 255));
            c->drawString("ENT: Swap   `: Cancel", W / 2, 74);
        } else if (ctrlWaitingKey) {
            c->drawString("Press a key", W / 2, 58);
            c->setTextColor(skinRgb(0, 229, 255));
            c->drawString("`: Cancel", W / 2, 74);
        } else {
            c->drawString(ctrlNotice, W / 2, 66);
        }
    }
    skinSetReveal(240);
    skinPush(&d);
}


static void openControls() {
    ctrlCursor = 0;
    ctrlWaitingKey = false;
    ctrlSwapConflict = -1;
    ctrlConfirmReset = false;
    ctrlNotice[0] = '\0';
    navPush(MODE_CONTROLS);
    drawControlsScreen();
}

static void drawHelpScreen() {
    openGuide(true);
}

// ---------- Search (Tab) & Favourites (F / V) ----------
static char   searchQuery[32] = "";
static int    searchMatches[64];
static int    searchMatchCount = 0;
static int    searchCursor = 0;

static void updateSearchFilter() {
    searchMatchCount = 0;
    if (musicFolder[0] && strcmp(queueFolder, musicFolder) != 0) {
        sonoraSdLock();
        bool mfOk = SD.exists(musicFolder);
        sonoraSdUnlock();
        if (mfOk) buildQueue(musicFolder, includeSubfolders);
    }
    if (queueCount == 0 && currentPath[0]) buildQueue(currentPath);
    for (int i = 0; i < queueCount && searchMatchCount < 64; i++) {
        const char* nm = queueName(i);
        if (!searchQuery[0]) {
            searchMatches[searchMatchCount++] = i;
        } else {
            // Case-insensitive substring match
            const char* p = nm;
            size_t ql = strlen(searchQuery);
            bool hit = false;
            while (*p) {
                if (strncasecmp(p, searchQuery, ql) == 0) { hit = true; break; }
                p++;
            }
            if (hit) searchMatches[searchMatchCount++] = i;
        }
    }
    if (searchCursor >= searchMatchCount) searchCursor = searchMatchCount ? searchMatchCount - 1 : 0;
}

static void drawSearchScreen() {
    auto &d = M5Cardputer.Display;
    M5Canvas* c = skinCanvas(&d);
    if (!c) { freeArtSprites(); c = skinCanvas(&d); }
    if (!c) return;
    const int W = 240, H = 135;
    c->fillScreen(skinRgb(12, 8, 24));
    c->fillRect(0, 0, W, 18, skinRgb(24, 14, 48));
    c->drawFastHLine(0, 18, W, skinRgb(0, 229, 255));
    c->setFont(&fonts::Font0);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(0, 229, 255));
    c->drawString("FIND:", 4, 5);
    c->setTextColor(skinRgb(255, 255, 255));
    c->drawString(searchQuery[0] ? searchQuery : "_", 36, 5);
    c->setTextDatum(top_right);
    c->setTextColor(indexBuilding ? skinRgb(255, 220, 60) : skinRgb(150, 150, 180));
    char cnt[24];
    if (indexBuilding) snprintf(cnt, sizeof cnt, "Indexing %u%%", (unsigned)indexProgressPct);
    else if (indexOverLimit) snprintf(cnt, sizeof cnt, ">5000 cap (%d)", searchMatchCount);
    else snprintf(cnt, sizeof cnt, "%d matches", searchMatchCount);
    c->drawString(cnt, W - 4, 5);

    c->setTextDatum(top_left);
    int start = (searchCursor >= 7) ? (searchCursor - 6) : 0;
    for (int r = 0; r < 7 && (start + r) < searchMatchCount; r++) {
        int idx = start + r;
        int y = 22 + r * 15;
        bool sel = (idx == searchCursor);
        if (sel) c->fillRect(2, y - 1, W - 4, 13, skinRgb(48, 24, 84));
        c->setTextColor(sel ? skinRgb(0, 229, 255) : skinRgb(210, 210, 235));
        char nm[48];
        strncpy(nm, baseName(queueName(searchMatches[idx])), sizeof(nm) - 1);
        nm[sizeof(nm) - 1] = '\0';
        trimCanvasText(c, nm, W - 12);
        c->drawString(nm, 6, y + 2);
    }
    if (searchMatchCount == 0) {
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(140, 130, 160));
        c->drawString("No matches", W / 2, 74);
    }
    skinSetReveal(240);
    skinPush(&d);
}


static void toggleSearch() {
    if (uiMode == MODE_SEARCH) {
        navBack();
        return;
    }
    searchQuery[0] = '\0';
    searchCursor = 0;
    updateSearchFilter();
    navPush(MODE_SEARCH);
    drawSearchScreen();
}

static const int MAX_FAVS = 64;
static const int FAVS_POOL = 4096;
static char     favPool[FAVS_POOL];
static uint16_t favOff[MAX_FAVS];
static int      favCount = 0;
static int      favCursor = 0;

static void loadFavList(bool filterMusicFolder = false) {
    favCount = 0;
    int used = 0;
    size_t mfLen = (filterMusicFolder && musicFolder[0] && strcmp(musicFolder, "/") != 0) ? strlen(musicFolder) : 0;
    sonoraSdLock();
    File f = SD.open("/.sonora/favourites.m3u", FILE_READ);
    if (!f) f = SD.open("/favourites.m3u", FILE_READ);
    if (f) {
        char line[MY_PATH_MAX];
        while (f.available() && favCount < MAX_FAVS) {
            int n = f.readBytesUntil('\n', line, sizeof(line) - 1);
            line[n] = '\0';
            while (n > 0 && (line[n - 1] == '\r' || line[n - 1] == ' ')) line[--n] = '\0';
            if (n > 1 && line[0] == '/' && used + n + 1 < FAVS_POOL) {
                if (mfLen > 0) {
                    if (strncmp(line, musicFolder, mfLen) != 0 || (line[mfLen] != '/' && line[mfLen] != '\0')) continue;
                }
                favOff[favCount++] = (uint16_t)used;
                memcpy(favPool + used, line, n + 1);
                used += n + 1;
            }
        }
        f.close();
    }
    sonoraSdUnlock();
    if (favCursor >= favCount) favCursor = favCount ? favCount - 1 : 0;
}

static void saveFavList() {
    sonoraSdLock();
    ensureSonoraDir();
    File f = SD.open("/.sonora/favourites.m3u", FILE_WRITE);
    if (f) {
        for (int i = 0; i < favCount; i++) {
            f.println(&favPool[favOff[i]]);
        }
        f.close();
    }
    sonoraSdUnlock();
}

static void currentFullPath(char* out, size_t len) {
    if (!nowPlaying[0] || !queueFolder[0]) { out[0] = '\0'; return; }
    const char* rel = nowPlaying;
    if (queueCount > 0 && queuePos >= 0 && queuePos < queueCount && strcmp(baseName(queueName(queuePos)), nowPlaying) == 0) {
        rel = queueName(queuePos);
    }
    if (strcmp(queueFolder, "/") == 0) snprintf(out, len, "/%s", rel);
    else snprintf(out, len, "%s/%s", queueFolder, rel);
}

static void toggleFavourite() {
    char cur[MY_PATH_MAX];
    currentFullPath(cur, sizeof(cur));
    if (!cur[0]) return;
    loadFavList();
    int found = -1;
    for (int i = 0; i < favCount; i++) {
        if (strcmp(&favPool[favOff[i]], cur) == 0) { found = i; break; }
    }
    if (found >= 0) {
        for (int i = found; i < favCount - 1; i++) favOff[i] = favOff[i + 1];
        favCount--;
        saveFavList();
        snprintf(skinPopupMsg, sizeof(skinPopupMsg), "Removed from Favs");
    } else if (favCount < MAX_FAVS) {
        sonoraSdLock();
        File f = SD.open("/favourites.m3u", FILE_APPEND);
        if (f) { f.println(cur); f.close(); }
        sonoraSdUnlock();
        snprintf(skinPopupMsg, sizeof(skinPopupMsg), "Added to Favs");
    }
    skinPopupUntil = millis() + 1000;
    if (uiMode == MODE_SKIN || uiMode == MODE_LYRICS) needsRedraw = true;
    else showToast(skinPopupMsg, 1000);
}

static void drawFavsScreen() {
    auto &d = M5Cardputer.Display;
    M5Canvas* c = skinCanvas(&d);
    if (!c) { freeArtSprites(); c = skinCanvas(&d); }
    if (!c) return;
    const int W = 240, H = 135;
    c->fillScreen(skinRgb(12, 8, 24));
    c->fillRect(0, 0, W, 16, skinRgb(24, 14, 48));
    c->drawFastHLine(0, 16, W, skinRgb(255, 43, 214));
    c->setFont(&fonts::Font0);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(255, 43, 214));
    c->drawString("FAVOURITES", 4, 4);
    c->setTextDatum(top_right);
    c->setTextColor(skinRgb(0, 229, 255));
    c->drawString("7 close  ENT play", W - 4, 4);

    c->setTextDatum(top_left);
    int start = (favCursor >= 7) ? (favCursor - 6) : 0;
    for (int r = 0; r < 7 && (start + r) < favCount; r++) {
        int idx = start + r;
        int y = 20 + r * 15;
        bool sel = (idx == favCursor);
        if (sel) c->fillRect(2, y - 1, W - 4, 13, skinRgb(48, 24, 84));
        c->setTextColor(sel ? skinRgb(0, 229, 255) : skinRgb(210, 210, 235));
        char nm[48];
        strncpy(nm, baseName(&favPool[favOff[idx]]), sizeof(nm) - 1);
        nm[sizeof(nm) - 1] = '\0';
        trimCanvasText(c, nm, W - 12);
        c->drawString(nm, 6, y + 2);
    }
    if (favCount == 0) {
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(140, 130, 160));
        c->drawString("No favourites yet (press U)", W / 2, 74);
    }
    skinSetReveal(240);
    skinPush(&d);
}


static void toggleFavsList() {
    if (uiMode == MODE_FAVS) {
        navBack();
        return;
    }
    loadFavList(true);
    navPush(MODE_FAVS);
    drawFavsScreen();
}

static void playFavouriteAt(int idx) {
    if (idx < 0 || idx >= favCount) return;
    char full[MY_PATH_MAX];
    strncpy(full, &favPool[favOff[idx]], MY_PATH_MAX - 1);
    full[MY_PATH_MAX - 1] = '\0';
    char dir[MY_PATH_MAX];
    strncpy(dir, full, MY_PATH_MAX - 1);
    dir[MY_PATH_MAX - 1] = '\0';
    char* sl = strrchr(dir, '/');
    const char* fname = baseName(full);
    if (sl == dir) dir[1] = '\0';
    else if (sl) *sl = '\0';
    else strcpy(dir, "/");
    buildQueue(dir);
    int pos = 0;
    for (int i = 0; i < queueCount; i++) {
        if (strcmp(queueName(i), fname) == 0) { pos = i; break; }
    }
    playHistCount = 0;
    if (isShufflePlayMode()) generateShuffleRound(pos, true);
    skinCanvasFree();
    playQueuePos(pos);
    if (playState == PLAYING) {
        if (!enterSkin(activeSkin, false)) uiMode = MODE_SKIN;
    }
}

static void toggleHelp() {
    if (uiMode == MODE_HELP || uiMode == MODE_GUIDE) {
        navBack();
        return;
    }
    openGuide(false);
}

static void drawEqScreen() {
    auto &d = M5Cardputer.Display;
    const char* ntc = (eqNoticeUntil && (int32_t)(millis() - eqNoticeUntil) < 0) ? eqNotice : nullptr;
    if (!ntc) eqNoticeUntil = 0;
    if (!eqDraw(&d, eqGains, eqBandLevels, eqSel, eqPresetName(), dspHeadroomDb(),
                dspBassModeName(bassMode), eqSaveSlot, ntc)) {
        freeArtSprites();          // same fallback as the skins: give the big sprites back and retry
        if (!eqDraw(&d, eqGains, eqBandLevels, eqSel, eqPresetName(), dspHeadroomDb(),
                    dspBassModeName(bassMode), eqSaveSlot, ntc)) {
            showToast("Low memory!", 2000);
        }
    }
}

static void openEq() {
    freeArtSprites();
    navPush(MODE_EQ);
    sonoraSaveBreadcrumb("MODE_EQ", "openEq", false);
    eqMonoIdx = 0;
    eqMonoReady = false;
    memset(eqBandLevels, 0, sizeof(eqBandLevels));
    eqAnalyzeActive = true;
    dspSetGains(eqGains, 44100);
    drawEqScreen();
}

static void closeEq() {
    navBack();
}

static void navLeaveCurrent() {
    resetSeekHoldState();
    eqAnalyzeActive = false;
    if (uiMode == MODE_SKIN) leaveSkin();
}

static void navPush(UiMode target) {
    if (uiMode == target) return;
    uint32_t t0 = micros();
    uint32_t u0 = underrunCount;
    if (navDepth >= NAV_STACK_MAX) {
        for (int i = 1; i < NAV_STACK_MAX; i++) {
            navModeStack[i - 1] = navModeStack[i];
            navSkinStack[i - 1] = navSkinStack[i];
        }
        navDepth = NAV_STACK_MAX - 1;
    }
    navModeStack[navDepth] = uiMode;
    navSkinStack[navDepth] = (uiMode == MODE_SKIN) ? activeSkin : 0;
    navDepth++;
    navLeaveCurrent();
    uiMode = target;
    needsRedraw = true;
    logNavSwitch("push", t0, u0);
}

static void navBack() {
    uint32_t t0 = micros();
    uint32_t u0 = underrunCount;
    UiMode target = MODE_SKIN;
    int skinIdx = activeSkin;
    if (navDepth > 0) {
        navDepth--;
        target = navModeStack[navDepth];
        skinIdx = navSkinStack[navDepth];
    }
    navLeaveCurrent();
    if (target == MODE_SKIN) {
        if (!enterSkin(skinIdx, false)) uiMode = MODE_SKIN;
    } else {
        uiMode = target;
    }
    needsRedraw = true;
    logNavSwitch("back", t0, u0);
}

static void navJumpHome() {
    uint32_t t0 = micros();
    uint32_t u0 = underrunCount;
    toastUntil = 0;
    skinPopupUntil = 0;
    volPopupUntil = 0;
    eqNoticeUntil = 0;
    ctrlWaitingKey = false;
    ctrlConfirmReset = false;
    ctrlSwapConflict = -1;
    statsConfirmReset = false;
    if (shakeSkip.calStep != ShakeSkipDetector::CAL_NONE) shakeSkip.cancelCalibration();
    navClear();
    if (uiMode == MODE_SKIN) {
        needsRedraw = true;
        return;
    }
    navLeaveCurrent();
    activeSkin = 0;   // Player is Home
    enterSkin(0, false);
    logNavSwitch("home", t0, u0);
}

static bool dismissTopPopup() {
    uint32_t now = millis();
    if (toastUntil != 0 && (int32_t)(now - toastUntil) < 0) {
        toastUntil = 0;
        needsRedraw = true;
        return true;
    }
    if ((skinPopupUntil != 0 && (int32_t)(now - skinPopupUntil) < 0) ||
        (volPopupUntil != 0 && (int32_t)(now - volPopupUntil) < 0)) {
        skinPopupUntil = 0;
        volPopupUntil = 0;
        needsRedraw = true;
        return true;
    }
    if (uiMode == MODE_EQ && eqNoticeUntil != 0 && (int32_t)(now - eqNoticeUntil) < 0) {
        eqNoticeUntil = 0;
        drawEqScreen();
        return true;
    }
    return false;
}

// Returns after handling one key while the EQ screen is open.
static void eqKey(char c) {
    if (c == KEY_BACK) eqSel = (eqSel + DSP_BANDS - 1) % DSP_BANDS;                       // ,  left
    else if (c == KEY_OPEN) eqSel = (eqSel + 1) % DSP_BANDS;                              // /  right
    else if (c == KEY_UP || c == KEY_DOWN) {                                              // ; up  . down
        int g = eqGains[eqSel] + (c == KEY_UP ? 1 : -1);
        if (g < DSP_GAIN_MIN) g = DSP_GAIN_MIN;
        if (g > DSP_GAIN_MAX) g = DSP_GAIN_MAX;
        eqGains[eqSel] = (int8_t)g;
        eqPreset = EQ_MANUAL;                                                             // never overwrite Custom 1..3 until Enter held
        eqApply();
    } else if (c == keyFor(ACT_PRESET)) {                                                 // next preset (incl. Custom 1..3)
        int next = (eqPreset >= DSP_PRESET_COUNT + CUSTOM_EQ_SLOTS - 1) ? 0 : eqPreset + 1;
        selectEqPreset(next);
    } else if (c == keyFor(ACT_BASS)) {
        cycleBassMode();
    } else if (c == keyFor(ACT_EQ) || c == '`') { closeEq(); return; }
    else if (c == keyFor(ACT_VOL_UP) || c == keyFor(ACT_VOL_DN)) { changeVolume(c == keyFor(ACT_VOL_UP) ? 8 : -8); }
    else return;
    drawEqScreen();
}

// ---------- Startup splash ----------
// Animated startup screen (dark navy, cyan waveform -> "SONORA" cyan-to-magenta rise,
// "animated music player" fade-in, bouncing EQ bars) while interleaving SD/library load.
static void drawStartupFrame(LovyanGFX& d, uint32_t elMs) {
    M5Canvas* c = skinCanvas(&d);
    if (!c) return;
    const int W = 240, H = 135;
    c->fillScreen(skinRgb(8, 12, 28));

    // 1. Thin cyan waveform sweeps in from left (0..450ms) and settles to flat line at y=60
    const int lineY = 60;
    float settle = (elMs < 450) ? (1.0f - (float)elMs / 450.0f) : 0.0f;
    int sweepX = (elMs < 400) ? (int)((elMs * (uint32_t)W) / 400) : W;
    uint16_t waveCol = skinRgb(0, 229, 255);
    int prevY = lineY;
    for (int x = 0; x < sweepX; x += 2) {
        float env = settle * sinf((float)x * 0.08f - (float)elMs * 0.025f) * 14.0f;
        int y = lineY + (int)lrintf(env);
        if (x > 0) c->drawLine(x - 2, prevY, x, y, waveCol);
        prevY = y;
    }

    // 2. "SONORA" rises from the line (350..900ms) in large spaced letters, cyan->magenta fade
    if (elMs >= 350) {
        float p = (elMs >= 900) ? 1.0f : (float)(elMs - 350) / 550.0f;
        float ease = 1.0f - (1.0f - p) * (1.0f - p);
        int textY = (int)lrintf(60.0f - ease * 26.0f);
        static const char* letters[6] = { "S", "O", "N", "O", "R", "A" };
        c->setFont(&fonts::FreeSansBold12pt7b);
        c->setTextDatum(top_center);
        c->setClipRect(0, 14, W, lineY - 14);
        for (int i = 0; i < 6; i++) {
            float t = (float)i / 5.0f;
            uint8_t r = (uint8_t)(255.0f * t * ease);
            uint8_t g = (uint8_t)((229.0f * (1.0f - t) + 43.0f * t) * ease);
            uint8_t b = (uint8_t)((255.0f * (1.0f - t) + 214.0f * t) * ease);
            c->setTextColor(skinRgb(r, g, b));
            c->drawString(letters[i], 45 + i * 30, textY);
        }
        c->clearClipRect();
    }

    // 3. "animated music player" fades in below (750..1150ms)
    if (elMs >= 750) {
        float fp = (elMs >= 1150) ? 1.0f : (float)(elMs - 750) / 400.0f;
        uint8_t v = (uint8_t)(190.0f * fp);
        c->setFont(&fonts::Font0);
        c->setTextDatum(top_center);
        c->setTextColor(skinRgb((uint8_t)(v * 0.7f), (uint8_t)(v * 0.85f), v));
        c->drawString("animated music player", W / 2, 70);
    }

    // 4. Small EQ bars bouncing at bottom as loading indicator
    for (int i = 0; i < 7; i++) {
        float ph = sinf((float)elMs * 0.011f + (float)i * 0.9f);
        int bh = 3 + (int)(fabsf(ph) * 10.0f);
        uint16_t bc = (i & 1) ? skinRgb(0, 229, 255) : skinRgb(255, 43, 214);
        c->fillRect(92 + i * 8, 126 - bh, 5, bh, bc);
    }

    skinSetReveal(240);
    skinPush(&d);
}

static void runStartupSplash(LovyanGFX& d) {
    M5Canvas* c = skinCanvas(&d);
    Serial.printf("[SPLASH] step 1: canvas=%s bright=%u\n", c ? "ok" : "null", (unsigned)backlightValues[settingBacklightIdx]);
    if (!c) return;
    Serial.println("[SPLASH] step 2: waveform sweep");
    bool loggedTitle = false, loggedSub = false, skipped = false;
    uint32_t t0 = millis();
    while (millis() - t0 < 1500) {
        uint32_t el = millis() - t0;
        if (!loggedTitle && el >= 350) { Serial.println("[SPLASH] step 3: SONORA title"); loggedTitle = true; }
        if (!loggedSub   && el >= 750) { Serial.println("[SPLASH] step 4: subtitle");     loggedSub   = true; }
        drawStartupFrame(d, el);
        M5Cardputer.update();
        if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
            skipped = true;
            break;
        }
        delay(25);
    }
    Serial.printf("[SPLASH] step 5: %s (%lums)\n", skipped ? "skipped_by_key" : "done", (unsigned long)(millis() - t0));
}

// ---------- Screenshots (KEY_SCREENSHOT, any screen) ----------
// Off by default -- see settingScreenshotsEnabled (Settings -> Screenshots).
// For pulling real on-device screenshots for documentation/README use
// without photographing the screen. Reads the framebuffer back over SPI via
// LovyanGFX's readRect() and writes a plain 24-bit uncompressed BMP to SD --
// untested on this specific panel, since screen readback support/speed
// varies a lot by panel controller. If this comes out blank, garbled, or
// visibly wrong-side-out colorwise, that's readback quirks to work around,
// not an obviously-wrong approach.
//
// readRect(..., uint16_t*) hands back swap565 (byte-swapped RGB565), same
// as M5Canvas's raw sprite buffer elsewhere in this file -- see
// boostArtVibrance()'s comment for why that byte-swap matters.
//
// Holding the key repeats the capture (same hold-repeat pattern as seeking)
// so a short animation -- the visualizer, the turntable, the dancers -- can
// be captured as a numbered sequence of BMPs and stitched into a GIF
// afterward (e.g. `ffmpeg -i shot_%03d.bmp -vf palettegen palette.png` then
// `ffmpeg -i shot_%03d.bmp -i palette.png -lavfi paletteuse out.gif`).
static int screenshotIndex = -1;   // -1 = not yet scanned this boot

static void initScreenshotIndex() {
    if (screenshotIndex >= 0) return;
    screenshotIndex = 0;
    if (!SD.exists("/screenshots")) SD.mkdir("/screenshots");
    File dir = SD.open("/screenshots");
    if (dir) {
        File e = dir.openNextFile();
        while (e) {
            int n = 0;
            if (sscanf(baseName(e.name()), "shot_%d.bmp", &n) == 1 && n >= screenshotIndex) {
                screenshotIndex = n + 1;
            }
            e.close();
            e = dir.openNextFile();
        }
        dir.close();
    }
}

static void saveScreenshot() {
    if (!settingScreenshotsEnabled) return;   // off by default -- Settings -> Screenshots
    initScreenshotIndex();
    auto &d = M5Cardputer.Display;
    int w = d.width(), h = d.height();
    int rowSize = ((w * 3 + 3) / 4) * 4;   // BMP rows padded to a 4-byte boundary
    uint32_t dataSize = (uint32_t)rowSize * h;

    char path[48];
    snprintf(path, sizeof(path), "/screenshots/shot_%03d.bmp", screenshotIndex);
    File f = SD.open(path, FILE_WRITE);
    if (!f) { Serial.printf("screenshot: failed to open %s\n", path); return; }
    screenshotIndex++;

    uint8_t hdr[54] = {0};
    hdr[0] = 'B'; hdr[1] = 'M';
    uint32_t fileSize = 54 + dataSize;
    memcpy(hdr + 2,  &fileSize, 4);
    uint32_t dataOffset = 54;
    memcpy(hdr + 10, &dataOffset, 4);
    uint32_t dibSize = 40;
    memcpy(hdr + 14, &dibSize, 4);
    int32_t bw = w, bh = h;                // positive height => bottom-up row order (BMP's native order)
    memcpy(hdr + 18, &bw, 4);
    memcpy(hdr + 22, &bh, 4);
    uint16_t planes = 1, bpp = 24;
    memcpy(hdr + 26, &planes, 2);
    memcpy(hdr + 28, &bpp, 2);
    memcpy(hdr + 34, &dataSize, 4);
    f.write(hdr, sizeof(hdr));

    uint16_t rowPixels[320];   // wide enough for this display; bump if it ever changes
    uint8_t rowOut[960];
    for (int y = h - 1; y >= 0; y--) {     // write bottom row first
        d.readRect(0, y, w, 1, rowPixels);
        int o = 0;
        for (int x = 0; x < w; x++) {
            uint16_t raw = rowPixels[x];
            uint16_t px = (raw >> 8) | (raw << 8);   // undo swap565
            rowOut[o++] = (uint8_t)(((px & 0x1F) * 255) / 31);          // B
            rowOut[o++] = (uint8_t)((((px >> 5) & 0x3F) * 255) / 63);   // G
            rowOut[o++] = (uint8_t)((((px >> 11) & 0x1F) * 255) / 31);  // R
        }
        while (o < rowSize) rowOut[o++] = 0;
        f.write(rowOut, rowSize);
    }
    f.close();
    Serial.printf("screenshot saved: %s\n", path);
}

// ---------- Custom themes (SD: /themes/*.json) ----------
// One JSON file per theme, same shape tools/theme-editor.html exports (a
// flat "colors" object of "#rrggbb" strings). Hand-rolled substring-search
// parsing rather than pulling in a JSON library -- matches this file's
// existing pragmatic parsing style (see the ID3/image-header parsing
// elsewhere) and the format is fixed/simple enough not to need a real
// parser. A field that's missing or fails to parse (e.g. an older export
// made before npBg/visIdle existed) falls back to Ember's value for that
// field rather than failing the whole theme.
static bool findJsonHex(const char* json, const char* key, char* out, size_t outSize) {
    char pat[24];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char* p = strstr(json, pat);
    if (!p) return false;
    const char* colon = strchr(p + strlen(pat), ':');
    if (!colon) return false;
    const char* q1 = strchr(colon, '"');
    if (!q1) return false;
    q1++;
    const char* q2 = strchr(q1, '"');
    if (!q2) return false;
    size_t len = q2 - q1;
    if (len >= outSize) len = outSize - 1;
    memcpy(out, q1, len);
    out[len] = '\0';
    return true;
}

static uint16_t parseHexColor(const char* hex, uint16_t fallback) {
    if (hex[0] == '#') hex++;
    if (strlen(hex) < 6) return fallback;
    auto hv = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return 0;
    };
    int r = (hv(hex[0]) << 4) | hv(hex[1]);
    int g = (hv(hex[2]) << 4) | hv(hex[3]);
    int b = (hv(hex[4]) << 4) | hv(hex[5]);
    return rgb565((uint8_t)r, (uint8_t)g, (uint8_t)b);
}

static bool parseThemeJson(const char* json, Theme& outTheme, char* outName, size_t nameSize) {
    if (!findJsonHex(json, "name", outName, nameSize)) {
        strncpy(outName, "Custom", nameSize - 1);
        outName[nameSize - 1] = '\0';
    }
    struct FieldRef { const char* key; uint16_t Theme::*field; };
    static const FieldRef fields[] = {
        {"bg", &Theme::bg}, {"header", &Theme::header}, {"headerText", &Theme::headerText},
        {"folder", &Theme::folder}, {"file", &Theme::file}, {"selBg", &Theme::selBg},
        {"selFg", &Theme::selFg}, {"dim", &Theme::dim}, {"play", &Theme::play},
        {"npText", &Theme::npText}, {"volumeIcon", &Theme::volumeIcon}, {"progressDot", &Theme::progressDot},
        {"visMid", &Theme::visMid}, {"visHigh", &Theme::visHigh}, {"npBg", &Theme::npBg}, {"visIdle", &Theme::visIdle},
    };
    outTheme = THEME_EMBER;
    char hexBuf[16];
    bool foundAny = false;
    for (const auto& f : fields) {
        if (findJsonHex(json, f.key, hexBuf, sizeof(hexBuf))) {
            outTheme.*(f.field) = parseHexColor(hexBuf, outTheme.*(f.field));
            foundAny = true;
        }
    }
    return foundAny;
}

// Scans /themes/*.json on SD -- called once from setup(), after SD.begin()
// succeeds. Silently skips anything that doesn't parse as a theme (e.g. a
// non-JSON file dropped in there by mistake) rather than failing the whole
// scan over one bad file.
static void loadCustomThemes() {
    customThemeCount = 0;
    if (!SD.exists("/themes")) return;
    File dir = SD.open("/themes");
    if (!dir || !dir.isDirectory()) { if (dir) dir.close(); return; }

    static char jsonBuf[2048];
    File e = dir.openNextFile();
    while (e && customThemeCount < MAX_CUSTOM_THEMES) {
        if (!e.isDirectory()) {
            const char* nm = baseName(e.name());
            int len = strlen(nm);
            if (len > 5 && strcasecmp(nm + len - 5, ".json") == 0) {
                int n = e.read((uint8_t*)jsonBuf, sizeof(jsonBuf) - 1);
                if (n > 0) {
                    jsonBuf[n] = '\0';
                    if (parseThemeJson(jsonBuf, customThemes[customThemeCount],
                                        customThemeNames[customThemeCount], sizeof(customThemeNames[0]))) {
                        customThemeCount++;
                    }
                }
            }
        }
        e.close();
        e = dir.openNextFile();
    }
    dir.close();
    if (customThemeCount > 0) Serial.printf("loaded %d custom theme(s) from /themes\n", customThemeCount);
}

static void deferredStartupLoad() {
    sonoraLogMem("deferred_start");
    sonoraSdLock();
    SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
    bool ok = SD.begin(SD_CS, SPI, 25000000);
    if (!ok) {
        SD.end();
        ok = SD.begin(SD_CS, SPI, 4000000);
    }
    if (!ok) SD.end();
    sonoraSdUnlock();
    if (!ok) {
        sdMissing = true;
        Serial.println("SD init failed");
        sonoraLogMem("sd_missing");
        needsRedraw = true;
    } else {
        sonoraLogMem("sd_ok");
        sonoraSdLock();
        loadCustomThemes();
        sonoraSdUnlock();
        if (settingThemeIdx >= totalThemeCount()) settingThemeIdx = 0;
        theme = themeAt(settingThemeIdx);

        bool needPicker = false;
        if (musicFolder[0]) {
            sonoraSdLock();
            File mf = SD.open(musicFolder);
            bool mfOk = (mf && mf.isDirectory());
            if (mf) mf.close();
            sonoraSdUnlock();
            if (mfOk) {
                strncpy(currentPath, musicFolder, MY_PATH_MAX - 1);
                currentPath[MY_PATH_MAX - 1] = '\0';
                depth = 0;
                if (strcmp(currentPath, "/") != 0) {
                    for (const char* p = currentPath; *p; p++) {
                        if (*p == '/' && depth < MAX_DEPTH - 1) depth++;
                    }
                }
                for (int i = 0; i < MAX_DEPTH; i++) { cursorStack[i] = 0; scrollStack[i] = 0; pageStack[i] = 0; }
                if (askFolderAtStart) needPicker = true;
            } else {
                strcpy(currentPath, "/");
                depth = 0;
                musicFolderMissing = true;
                needPicker = true;
            }
        } else {
            strcpy(currentPath, "/");
            depth = 0;
            needPicker = true;
        }
        loadProblemFiles();
#if SONORA_ENABLE_STATS
        sonoraSdLock();
        statsLoad();
        sonoraSdUnlock();
#endif
        sonoraLogMem("stats_loaded");
        if (rtcCrashMarkerMagic == CRASH_MARKER_MAGIC && rtcCrashMarkerTrack[0] && isCrashResetReason(esp_reset_reason())) {
            strncpy(lastCrashTrack, rtcCrashMarkerTrack, MY_PATH_MAX - 1);
            lastCrashTrack[MY_PATH_MAX - 1] = '\0';
            bootWasCrash = true;
        }
        rtcCrashMarkerMagic = 0;
        if (rtcCrashPendingSdSave || rtcPanic.magic == PANIC_RTC_MAGIC) {
            rtcCrashPendingSdSave = false;
            SdLockGuard lk;
            ensureSonoraDir();
            File chk = SD.open("/.sonora/sonora_log.txt", FILE_READ);
            bool tooBig = (chk && chk.size() > 8192);
            if (chk) chk.close();
            if (tooBig) SD.remove("/.sonora/sonora_log.txt");
            File lf = SD.open("/.sonora/sonora_log.txt", FILE_APPEND);
            if (lf) {
                lf.printf("CRASH rst=%s up=%lums scr=%s key=%s heap=%u min=%u maxblk=%u astk=%u istk=%u mstk=%u trk=%s\n",
                          resetReasonName((esp_reset_reason_t)prevCrashRtcLog.resetReason),
                          (unsigned long)prevCrashRtcLog.uptimeMs, prevCrashRtcLog.lastScreen, prevCrashRtcLog.lastKey,
                          (unsigned)prevCrashRtcLog.freeHeap, (unsigned)prevCrashRtcLog.minFreeHeap,
                          (unsigned)prevCrashRtcLog.maxBlock, (unsigned)prevCrashRtcLog.astk,
                          (unsigned)prevCrashRtcLog.istk, (unsigned)prevCrashRtcLog.mstk,
                          lastCrashTrack[0] ? lastCrashTrack : prevCrashRtcLog.lastTrack);
                if (rtcPanic.magic == PANIC_RTC_MAGIC) {
                    lf.printf("PANIC core=%ld pc=0x%08lx bt=", (long)rtcPanic.core, (unsigned long)rtcPanic.pc);
                    for (uint8_t bi = 0; bi < rtcPanic.btCount; bi++) {
                        lf.printf("0x%08lx ", (unsigned long)rtcPanic.bt[bi]);
                    }
                    lf.println();
                    Serial.printf("[PANIC_SAVED] core=%ld pc=0x%08lx\n", (long)rtcPanic.core, (unsigned long)rtcPanic.pc);
                    rtcPanic.magic = 0;
                }
                lf.flush();
                lf.close();
            }
        }
        if (bootWasCrash) {
            SdLockGuard lk;
            File lf = SD.open("/.sonora/sonora_log.txt", FILE_READ);
            if (lf) {
                char prevLog[160];
                int ln = lf.readBytesUntil('\n', prevLog, sizeof(prevLog) - 1);
                prevLog[ln] = '\0';
                lf.close();
                Serial.printf("[PREV_CRASH_LOG] %s\n", prevLog);
            }
        }
        if (bootWasCrash && lastCrashTrack[0]) {
            addProblemFile(lastCrashTrack);
        }
        if (bootWasCrash) {
            auto &d = M5Cardputer.Display;
            d.fillScreen(skinRgb(18, 6, 12));
            d.setFont(&fonts::Font0);
            d.setTextDatum(middle_center);
            d.setTextColor(skinRgb(255, 220, 60));
            d.drawString("Recovered from a crash", d.width() / 2, 50);
            if (lastCrashTrack[0]) {
                d.setTextColor(skinRgb(255, 255, 255));
                d.drawString(baseName(lastCrashTrack), d.width() / 2, 72);
            }
            delay(2000);
            needsRedraw = true;
        }

        // First-boot one-time self-test (runs only once; never slows normal boots)
        if (guideSeen && !selfTestIsDone()) {
            selfTestRun(buildSelfTestCtx(), false);
            needsRedraw = true;
        }
        lastInputTime = millis();
        if (needPicker) {
            openFolderPicker(true);
            if (musicFolderMissing) showToast("Music folder missing! Pick one", 2500);
        } else {
            runFolderIndexCheck(musicFolder);
        }
    }
    needsRedraw = true;
    sonoraLogMem("deferred_done");
}

#ifdef SONORA_TEST
#include "test_harness.h"
static bool testNextGyroSample(float& ax, float& ay, float& az, float& gx, float& gy, float& gz) {
    if (!testGyroInjectActive || testGyroCount <= 0) return false;
    int idx = testGyroIdx;
    if (idx >= testGyroCount) {
        if (testGyroCount == 1) idx = 0;
        else { testGyroInjectActive = false; return false; }
    } else {
        testGyroIdx = idx + 1;
    }
    ax = testGyroBuf[idx].ax; ay = testGyroBuf[idx].ay; az = testGyroBuf[idx].az;
    gx = testGyroBuf[idx].gx; gy = testGyroBuf[idx].gy; gz = testGyroBuf[idx].gz;
    return true;
}
#endif

void setup() {
    Serial.begin(115200);
    esp_reset_reason_t rst = esp_reset_reason();
    Serial.printf("[BOOT] rst=%s (%d)\n", resetReasonName(rst), (int)rst);
    if (rtcLog.magic == RTC_LOG_MAGIC && isCrashResetReason(rst)) {
        prevCrashRtcLog = rtcLog;
        prevCrashRtcLog.resetReason = (uint32_t)rst;
        rtcCrashPendingSdSave = true;
        Serial.printf("[PREV_CRASH_RTC] up=%lums scr=%s key=%s heap=%u min=%u maxblk=%u astk=%u trk=%s\n",
                      (unsigned long)prevCrashRtcLog.uptimeMs, prevCrashRtcLog.lastScreen, prevCrashRtcLog.lastKey,
                      (unsigned)prevCrashRtcLog.freeHeap, (unsigned)prevCrashRtcLog.minFreeHeap,
                      (unsigned)prevCrashRtcLog.maxBlock, (unsigned)prevCrashRtcLog.astk, prevCrashRtcLog.lastTrack);
    }
    rtcLog.magic = RTC_LOG_MAGIC;
    rtcLog.resetReason = (uint32_t)rst;
    sonoraLogMem("boot_start");

    loadSettings();

    // Crash safety check before starting audio/skins
    bootWasCrash = isCrashResetReason(rst);
    settingsPrefs.begin("ember", false);
    crashCount = (uint8_t)settingsPrefs.getUChar("crashCnt", 0);
    settingsPrefs.getString("crashTrk", lastCrashTrack, sizeof(lastCrashTrack));
    if (bootWasCrash) {
        crashCount++;
        settingsPrefs.putUChar("crashCnt", crashCount);
        Serial.printf("[SAFE] crash detected (rst=%d, count=%u)\n", (int)rst, crashCount);
        if (crashCount >= 2) safeMode = true;
    } else {
        crashCount = 0;
        settingsPrefs.putUChar("crashCnt", 0);
    }
    settingsPrefs.end();

    if (safeMode) {
        eqPreset = DSP_FLAT;
        bassMode = BASS_OFF;
        dspPresetGains(DSP_FLAT, eqGains);
    }
    auto cfg = M5.config();
    cfg.external_speaker.hat_spk = true;
    M5Cardputer.begin(cfg, true);
    if (!M5.Imu.isEnabled()) M5.Imu.begin();
    Serial.printf("[IMU] enabled=%d\n", M5.Imu.isEnabled() ? 1 : 0);
    M5Cardputer.update();
#ifdef SONORA_TEST
    sonoraTestTick();
#else
    {
        static char serCmdBuf[192];
        static int serCmdLen = 0;
        while (Serial.available() > 0) {
            char ch = (char)Serial.read();
            if (ch == '\r') continue;
            if (ch == '\n') {
                serCmdBuf[serCmdLen] = '\0';
                char* cmd = serCmdBuf;
                while (*cmd == ' ') cmd++;
                char* arg = cmd;
                while (*arg && *arg != ' ') arg++;
                if (*arg == ' ') { *arg++ = '\0'; while (*arg == ' ') arg++; }
                if (strcasecmp(cmd, "status") == 0) {
                    uint32_t fh = ESP.getFreeHeap();
                    uint32_t mb = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
                    uint32_t astk = audioTaskHandle ? (uint32_t)(uxTaskGetStackHighWaterMark(audioTaskHandle) * sizeof(StackType_t)) : 0;
                    uint32_t istk = imuTaskHandle ? (uint32_t)(uxTaskGetStackHighWaterMark(imuTaskHandle) * sizeof(StackType_t)) : 0;
                    uint32_t mstk = (uint32_t)(uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t));
                    uint32_t sr = (settingAudioOutput == AUDIO_OUT_EXTERNAL && extI2sReady) ? extI2sRate : curSpkRate;
                    Serial.printf("STATUS trk=\"%s\" pos=%lu/%lu state=%d mode=%d(%s) bass=%d lofi=%d preset=%d(%s) theme=%d(%s) heap=%u maxblk=%u astk=%u istk=%u mstk=%u underrun=%u sr=%lu bits=16\n",
                                  nowPlaying, (unsigned long)(skinElapsedMs / 1000), (unsigned long)(curTotalMs / 1000),
                                  (int)playState, (int)playMode, playModeLabels[playMode],
                                  (int)bassMode, (int)lofiMode, eqPreset, eqPresetName(),
                                  activeSkin, SKINS[activeSkin]->name,
                                  (unsigned)fh, (unsigned)mb, (unsigned)astk, (unsigned)istk, (unsigned)mstk,
                                  (unsigned)underrunCount, (unsigned long)sr);
                } else if (strcasecmp(cmd, "next") == 0) {
                    nextTrack(false);
                    Serial.println("OK next");
                } else if (strcasecmp(cmd, "prev") == 0) {
                    prevTrack(false);
                    Serial.println("OK prev");
                } else if (strcasecmp(cmd, "play") == 0) {
                    if (arg[0]) {
                        char dir[MY_PATH_MAX];
                        strncpy(dir, arg, MY_PATH_MAX - 1); dir[MY_PATH_MAX - 1] = '\0';
                        char* sl = strrchr(dir, '/');
                        const char* fn = baseName(arg);
                        if (sl == dir) dir[1] = '\0';
                        else if (sl) *sl = '\0';
                        else strcpy(dir, "/");
                        buildQueue(dir);
                        int pos = -1;
                        for (int i = 0; i < queueCount; i++) {
                            if (strcmp(queueName(i), fn) == 0) { pos = i; break; }
                        }
                        if (pos >= 0) { playQueuePos(pos, false, false); Serial.printf("OK play %s\n", arg); }
                        else Serial.printf("ERR not found %s\n", arg);
                    } else if (playState == PAUSED || playState == PLAYING) {
                        togglePause();
                        Serial.println("OK toggle");
                    }
                } else if (strcasecmp(cmd, "mode") == 0) {
                    int m = atoi(arg);
                    if (m >= 0 && m < PM_COUNT) {
                        playMode = (PlayMode)m;
                        markSettingsDirty();
                        needsRedraw = true;
                        Serial.printf("OK mode %d %s\n", m, playModeLabels[m]);
                    } else Serial.printf("ERR mode %s\n", arg);
                } else if (strcasecmp(cmd, "bass") == 0) {
                    int b = atoi(arg);
                    if (b >= 0 && b < BASS_MODE_COUNT) {
                        bassMode = (BassMode)b;
                        eqApply();
                        needsRedraw = true;
                        Serial.printf("OK bass %d %s\n", b, dspBassModeName(bassMode));
                    } else Serial.printf("ERR bass %s\n", arg);
                } else if (strcasecmp(cmd, "lofi") == 0) {
                    int l = atoi(arg);
                    if (l >= 0 && l < LOFI_MODE_COUNT) {
                        lofiMode = (LofiMode)l;
                        sonoraAudioLock();
                        if (out) out->dspDirty();
                        if (playState != PLAYING) dspSetLofiMode(lofiMode, curSpkRate);
                        sonoraAudioUnlock();
                        markSettingsDirty();
                        needsRedraw = true;
                        Serial.printf("OK lofi %d %s\n", l, dspLofiModeName(lofiMode));
                    } else Serial.printf("ERR lofi %s\n", arg);
                } else if (strcasecmp(cmd, "preset") == 0) {
                    int p = atoi(arg);
                    if (p >= 0 && p < DSP_PRESET_COUNT + CUSTOM_EQ_SLOTS) {
                        selectEqPreset(p);
                        needsRedraw = true;
                        Serial.printf("OK preset %d %s\n", p, eqPresetName());
                    } else Serial.printf("ERR preset %s\n", arg);
                } else if (strcasecmp(cmd, "theme") == 0) {
                    int t = atoi(arg);
                    if (t >= 0 && t < SKIN_COUNT) {
                        enterSkin(t, false);
                        Serial.printf("OK theme %d %s\n", t, SKINS[t]->name);
                    } else Serial.printf("ERR theme %s\n", arg);
                } else if (strcasecmp(cmd, "seek") == 0) {
                    int32_t ds = (int32_t)atoi(arg);
                    seekBySeconds(ds);
                    Serial.printf("OK seek %ld\n", (long)ds);
                } else if (strcasecmp(cmd, "screen") == 0) {
                    if (strcasecmp(arg, "off") == 0) {
                        if (!screenIsOff) {
                            screenIsOff = true;
                            M5Cardputer.Display.setBrightness(0);
                            M5Cardputer.Display.sleep();
                        }
                        Serial.println("OK screen off");
                    } else if (strcasecmp(arg, "on") == 0) {
                        if (screenIsOff) {
                            screenIsOff = false;
                            M5Cardputer.Display.wakeup();
                            M5Cardputer.Display.setBrightness(battSaverActive ? 64 : backlightValues[settingBacklightIdx]);
                            needsRedraw = true;
                        }
                        lastInputTime = millis();
                        Serial.println("OK screen on");
                    }
                }
                serCmdLen = 0;
            } else if (serCmdLen + 1 < (int)sizeof(serCmdBuf)) {
                serCmdBuf[serCmdLen++] = ch;
            }
        }
    }
#endif
    if (M5Cardputer.Keyboard.isKeyPressed('`')) {
        resetKeyMapDefaults();
        saveSettings();
        Serial.println("[KEYS] backtick held at boot: restored default keys");
    }
    sonoraLogMem("hw_init");

    sdMutex = xSemaphoreCreateMutex();
    audioMutex = xSemaphoreCreateMutex();
    i2cMutex = xSemaphoreCreateMutex();

    auto spk_cfg = M5Cardputer.Speaker.config();
    spk_cfg.sample_rate      = 44100;
    spk_cfg.stereo           = true;
    spk_cfg.task_pinned_core = PRO_CPU_NUM;
    spk_cfg.dma_buf_count    = 16;   // SONORA: 16x512 (~185ms) hardware DMA cushion against SD/UI spikes
    spk_cfg.dma_buf_len      = 512;
    spk_cfg.task_priority    = 5;
    spk_cfg.magnification    = 8;    // unity gain in stereo (default 16 applies 1.97x / +5.9 dB and clips)
    M5Cardputer.Speaker.config(spk_cfg);
    M5Cardputer.Speaker.begin();
    curSpkRate = 44100;
    dspSetLofiMode(lofiMode, 44100);
    dspSetBassMode(bassMode, 44100);
    dspSetSpeakerHpf(settingAudioOutput == AUDIO_OUT_SPEAKER, 44100);
    dspSetGains(eqGains, 44100);
    applyHardwareVolume(volume);
    initExtI2S();

    auto &d = M5Cardputer.Display;
    d.setRotation(1);
    d.setFont(&fonts::lgfxJapanGothic_16);
    d.setTextWrap(false);
    d.fillScreen(COL_BG);
    d.setBrightness(backlightValues[settingBacklightIdx]);
    visibleRows = (d.height() - HEADER_H) / ROW_H;
    skinCanvas(&d);   // allocate ONE shared 240x135 off-screen canvas at startup for all screens
    coverThumb = new M5Canvas(&d);
    coverThumb->setPsram(false);
    coverThumb->setColorDepth(8);
    coverThumbOk = (coverThumb->createSprite(THUMB_SZ, THUMB_SZ) != nullptr);
    runStartupSplash(d);

    out = new AudioOutputM5Speaker(&M5Cardputer.Speaker, 0);
    out->begin();
    sonoraLogMem("audio_init");

    lastInputTime = millis();
    // Show Player (Home) immediately; load library/stats/art afterwards
    if (safeMode) {
        uiMode = MODE_BROWSER;
        drawBrowser();
        showToast("Safe Mode: 2 crashes (flat EQ)", 4000);
    } else if (!guideSeen) {
        openGuide(false);
    } else {
        if (activeSkin < 0 || activeSkin >= SKIN_COUNT) activeSkin = 0;
        enterSkin(activeSkin, false);
        drawSkinFrame();
    }
    bootPendingLoad = true;
    sonoraLogMem("ui_ready");
    lastInputTime = millis();
    needsRedraw = false;
#ifdef SONORA_TEST
    testStartHeartbeat();
    Serial.printf("SONORA_TEST_READY rst=%s\n", resetReasonName(esp_reset_reason()));
#endif
}

void loop() {
    loopStall.begin();
    STALL_MARK("boot_load");
    if (bootPendingLoad) {
        bootPendingLoad = false;
        deferredStartupLoad();
#if SONORA_ENABLE_AUDIO_TASK
        xTaskCreatePinnedToCore(audioTaskFn, "sonora_audio", 12288, nullptr, 3, &audioTaskHandle, PRO_CPU_NUM);
#endif
#if SONORA_ENABLE_SHAKE
        xTaskCreatePinnedToCore(imuTaskFn,   "sonora_imu",   3072, nullptr, 2, &imuTaskHandle,   APP_CPU_NUM);
#endif
    }
    STALL_MARK("track_switch");
    if (pendingTrackPos >= 0 && (int32_t)(millis() - pendingTrackAt) >= 0) {
        int tp = pendingTrackPos;
        bool tg = pendingTrackGapless;
        pendingTrackPos = -1;
        playQueuePos(tp, false, tg);
    }
    STALL_MARK("post_track");
    if (postTrackStage == 1 && (!audioBufferLow() || (postTrackFormat != FMT_OPUS && curTotalMs > 0 && !(SONORA_ENABLE_REPLAYGAIN && dbgFeat.replayGain && replayGainEnabled)))) {
        uint32_t p0 = millis();
        if (postTrackFormat == FMT_OPUS && decoder) {
#if SONORA_ENABLE_OPUS
            sonoraAudioLock();
            if (decoder) {
                SonoraOpusGenerator* og = static_cast<SonoraOpusGenerator*>(decoder);
                uint32_t opTot = og->totalMs();
                if (opTot > 0) curTotalMs = opTot;
                og->readTags(curTitle, sizeof(curTitle), curArtist, sizeof(curArtist), curAlbum, sizeof(curAlbum), &curTrackRgDb);
            }
            sonoraAudioUnlock();
#endif
        } else {
            if (!postTrackRgDone && SONORA_ENABLE_REPLAYGAIN && dbgFeat.replayGain && replayGainEnabled) {
                curTrackRgDb = readTrackReplayGainDb(postTrackPath, postTrackFormat);
            } else if (!postTrackRgDone) {
                curTrackRgDb = 0.0f;
            }
            postTrackRgDone = true;
            if (curTotalMs == 0) curTotalMs = estimateTrackDurationMs(postTrackPath, postTrackFormat);
        }
        sonoraAudioLock();
        dspSetReplayGainDb((SONORA_ENABLE_REPLAYGAIN && dbgFeat.replayGain && replayGainEnabled) ? curTrackRgDb : 0.0f);
        if (out) out->dspDirty();
        sonoraAudioUnlock();
        bool needLyrics = false;
#if SONORA_ENABLE_LYRICS
        needLyrics = dbgFeat.lyrics && (uiMode == MODE_LYRICS);
#endif
        auto artCanLoad = [&]() -> bool {
            if (!(uiMode == MODE_SKIN && activeSkin == 0)) return false;
            if (curFormat == FMT_FLAC && (curFlacPicBytes == 0 || curFlacPicBytes > 262144UL)) {
                coverThumbHasArt = false; coverArtLoadedForCur = true;
                return false;
            }
            if (ESP.getFreeHeap() < 52000 ||
                heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < 40000) {
                coverThumbHasArt = false; coverArtLoadedForCur = true;
                return false;
            }
            return true;
        };
        bool needArt = artCanLoad();
        postTrackStage = needLyrics ? 2 : (needArt ? 3 : 0);
        needsRedraw = true;
        Serial.printf("[POST_S1] rg_dur=%lums\n", (unsigned long)(millis() - p0));
    } else if (postTrackStage == 2 && (!audioBufferLow() || uiMode != MODE_LYRICS)) {
        bool needArt = (uiMode == MODE_SKIN && activeSkin == 0) && !coverArtLoadedForCur;
        postTrackStage = needArt ? 3 : 0;
#if SONORA_ENABLE_LYRICS
        if (dbgFeat.lyrics && uiMode == MODE_LYRICS) {
            uint32_t p0 = millis();
            sonoraSdLock();
            lyricsLoadForTrack(postTrackPath);
            sonoraSdUnlock();
            lyricsLoadedForCur = true;
            Serial.printf("[POST_S2] lyr=%lums\n", (unsigned long)(millis() - p0));
        }
#endif
    } else if (!lyricsLoadedForCur && postTrackStage == 0 && postTrackPath[0] &&
               uiMode == MODE_LYRICS && !audioBufferLow()) {
        lyricsLoadedForCur = true;
#if SONORA_ENABLE_LYRICS
        if (dbgFeat.lyrics) {
            uint32_t p0 = millis();
            sonoraSdLock();
            lyricsLoadForTrack(postTrackPath);
            sonoraSdUnlock();
            needsRedraw = true;
            Serial.printf("[POST_S2_LAZY] lyr=%lums\n", (unsigned long)(millis() - p0));
        }
#endif
    } else if ((postTrackStage == 3 && !(uiMode == MODE_SKIN && activeSkin == 0)) ||
               ((postTrackStage == 3 || (!coverArtLoadedForCur && postTrackStage == 0 && uiMode == MODE_SKIN && activeSkin == 0 && postTrackPath[0])) && !audioBufferLow())) {
        postTrackStage = 0;
        if (uiMode == MODE_SKIN && activeSkin == 0) {
            uint32_t p0 = millis();
            loadCoverThumb(postTrackPath);
            coverArtLoadedForCur = true;
            needsRedraw = true;
            Serial.printf("[POST_S3] art=%lums\n", (unsigned long)(millis() - p0));
        }
    }
    STALL_MARK("crash_save");
#if SONORA_ENABLE_CRASH_LOG
    if (dbgFeat.crashLog && !crashTrackSavedForCur && playState == PLAYING && (millis() - lastCrashTrackSaveMs >= 1500)) {
        crashTrackSavedForCur = true;
        clearNowPlayingMarker();
    }
#endif
    STALL_MARK("m5_update");
    M5Cardputer.update();
#ifdef SONORA_DEBUG
    sonoraDebugSerialTick();
#endif
#ifdef SONORA_TEST
    sonoraTestTick();
#else
    {
        static char serCmdBuf[192];
        static int serCmdLen = 0;
        while (Serial.available() > 0) {
            char ch = (char)Serial.read();
            if (ch == '\r') continue;
            if (ch == '\n') {
                serCmdBuf[serCmdLen] = '\0';
                char* cmd = serCmdBuf;
                while (*cmd == ' ') cmd++;
                char* arg = cmd;
                while (*arg && *arg != ' ') arg++;
                if (*arg == ' ') { *arg++ = '\0'; while (*arg == ' ') arg++; }
                if (strcasecmp(cmd, "status") == 0) {
                    uint32_t fh = ESP.getFreeHeap();
                    uint32_t mb = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
                    uint32_t astk = audioTaskHandle ? (uint32_t)(uxTaskGetStackHighWaterMark(audioTaskHandle) * sizeof(StackType_t)) : 0;
                    uint32_t istk = imuTaskHandle ? (uint32_t)(uxTaskGetStackHighWaterMark(imuTaskHandle) * sizeof(StackType_t)) : 0;
                    uint32_t mstk = (uint32_t)(uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t));
                    uint32_t sr = (settingAudioOutput == AUDIO_OUT_EXTERNAL && extI2sReady) ? extI2sRate : curSpkRate;
                    Serial.printf("STATUS trk=\"%s\" pos=%lu/%lu state=%d mode=%d(%s) bass=%d lofi=%d preset=%d(%s) theme=%d(%s) heap=%u maxblk=%u astk=%u istk=%u mstk=%u underrun=%u sr=%lu bits=16\n",
                                  nowPlaying, (unsigned long)(skinElapsedMs / 1000), (unsigned long)(curTotalMs / 1000),
                                  (int)playState, (int)playMode, playModeLabels[playMode],
                                  (int)bassMode, (int)lofiMode, eqPreset, eqPresetName(),
                                  activeSkin, SKINS[activeSkin]->name,
                                  (unsigned)fh, (unsigned)mb, (unsigned)astk, (unsigned)istk, (unsigned)mstk,
                                  (unsigned)underrunCount, (unsigned long)sr);
                } else if (strcasecmp(cmd, "next") == 0) {
                    nextTrack(false);
                    Serial.println("OK next");
                } else if (strcasecmp(cmd, "prev") == 0) {
                    prevTrack(false);
                    Serial.println("OK prev");
                } else if (strcasecmp(cmd, "play") == 0) {
                    if (arg[0]) {
                        char dir[MY_PATH_MAX];
                        strncpy(dir, arg, MY_PATH_MAX - 1); dir[MY_PATH_MAX - 1] = '\0';
                        char* sl = strrchr(dir, '/');
                        const char* fn = baseName(arg);
                        if (sl == dir) dir[1] = '\0';
                        else if (sl) *sl = '\0';
                        else strcpy(dir, "/");
                        buildQueue(dir);
                        int pos = -1;
                        for (int i = 0; i < queueCount; i++) {
                            if (strcmp(queueName(i), fn) == 0) { pos = i; break; }
                        }
                        if (pos >= 0) { playQueuePos(pos, false, false); Serial.printf("OK play %s\n", arg); }
                        else Serial.printf("ERR not found %s\n", arg);
                    } else if (playState == PAUSED || playState == PLAYING) {
                        togglePause();
                        Serial.println("OK toggle");
                    }
                } else if (strcasecmp(cmd, "mode") == 0) {
                    int m = atoi(arg);
                    if (m >= 0 && m < PM_COUNT) {
                        playMode = (PlayMode)m;
                        markSettingsDirty();
                        needsRedraw = true;
                        Serial.printf("OK mode %d %s\n", m, playModeLabels[m]);
                    } else Serial.printf("ERR mode %s\n", arg);
                } else if (strcasecmp(cmd, "bass") == 0) {
                    int b = atoi(arg);
                    if (b >= 0 && b < BASS_MODE_COUNT) {
                        bassMode = (BassMode)b;
                        eqApply();
                        needsRedraw = true;
                        Serial.printf("OK bass %d %s\n", b, dspBassModeName(bassMode));
                    } else Serial.printf("ERR bass %s\n", arg);
                } else if (strcasecmp(cmd, "lofi") == 0) {
                    int l = atoi(arg);
                    if (l >= 0 && l < LOFI_MODE_COUNT) {
                        lofiMode = (LofiMode)l;
                        sonoraAudioLock();
                        if (out) out->dspDirty();
                        if (playState != PLAYING) dspSetLofiMode(lofiMode, curSpkRate);
                        sonoraAudioUnlock();
                        markSettingsDirty();
                        needsRedraw = true;
                        Serial.printf("OK lofi %d %s\n", l, dspLofiModeName(lofiMode));
                    } else Serial.printf("ERR lofi %s\n", arg);
                } else if (strcasecmp(cmd, "preset") == 0) {
                    int p = atoi(arg);
                    if (p >= 0 && p < DSP_PRESET_COUNT + CUSTOM_EQ_SLOTS) {
                        selectEqPreset(p);
                        needsRedraw = true;
                        Serial.printf("OK preset %d %s\n", p, eqPresetName());
                    } else Serial.printf("ERR preset %s\n", arg);
                } else if (strcasecmp(cmd, "theme") == 0) {
                    int t = atoi(arg);
                    if (t >= 0 && t < SKIN_COUNT) {
                        enterSkin(t, false);
                        Serial.printf("OK theme %d %s\n", t, SKINS[t]->name);
                    } else Serial.printf("ERR theme %s\n", arg);
                } else if (strcasecmp(cmd, "seek") == 0) {
                    int32_t ds = (int32_t)atoi(arg);
                    seekBySeconds(ds);
                    Serial.printf("OK seek %ld\n", (long)ds);
                } else if (strcasecmp(cmd, "screen") == 0) {
                    if (strcasecmp(arg, "off") == 0) {
                        if (!screenIsOff) {
                            screenIsOff = true;
                            M5Cardputer.Display.setBrightness(0);
                            M5Cardputer.Display.sleep();
                        }
                        Serial.println("OK screen off");
                    } else if (strcasecmp(arg, "on") == 0) {
                        if (screenIsOff) {
                            screenIsOff = false;
                            M5Cardputer.Display.wakeup();
                            M5Cardputer.Display.setBrightness(battSaverActive ? 64 : backlightValues[settingBacklightIdx]);
                            needsRedraw = true;
                        }
                        lastInputTime = millis();
                        Serial.println("OK screen on");
                    }
                }
                serCmdLen = 0;
            } else if (serCmdLen + 1 < (int)sizeof(serCmdBuf)) {
                serCmdBuf[serCmdLen++] = ch;
            }
        }
    }
#endif

    STALL_MARK("stats_tick");
    {
        static unsigned long lastTick = 0;
        static uint32_t listenAccumMs = 0;
        unsigned long now = millis();
        uint32_t dt = (uint32_t)(now - lastTick);
        if (playState == PLAYING && dt > 0 && dt < 1000) {
            skinElapsedMs += dt;
#if SONORA_ENABLE_STATS
            trackListenMs += dt;
            listenAccumMs += dt;
            if (listenAccumMs >= 1000) {
                gStats.totalListenSec += listenAccumMs / 1000;
                listenAccumMs %= 1000;
                statsDirty = true;
            }
            uint32_t halfMs = (curTotalMs > 0) ? (curTotalMs / 2) : 30000UL;
            uint32_t reqMs = (halfMs < 30000UL) ? halfMs : 30000UL;
            if (!trackPlayCounted && nowPlaying[0] && trackListenMs >= reqMs) {
                trackPlayCounted = true;
                statsRecordPlay(curTitle[0] ? curTitle : nowPlaying);
            }
#endif
        }
        lastTick = now;

#if SONORA_ENABLE_STATS
        // Batch-save stats when paused (after 5s) or every 5 min while playing so SD renames don't stall skips
        if (statsDirty && ((playState != PLAYING && now - statsLastSaveMs >= 5000UL) || (now - statsLastSaveMs >= 300000UL))) {
            statsLastSaveMs = now;
            sonoraSdLock();
            statsSaveAtomic();
            sonoraSdUnlock();
        }
#endif
    }

    STALL_MARK("popups_save");
    // toast, preset & volume popup overlay expiry: repaint once timed out
    if (toastUntil && (int32_t)(millis() - toastUntil) >= 0) { toastUntil = 0; if (uiMode != MODE_SKIN && uiMode != MODE_LYRICS) needsRedraw = true; }
    if (volPopupUntil && (int32_t)(millis() - volPopupUntil) >= 0) { volPopupUntil = 0; if (uiMode == MODE_SKIN) needsRedraw = true; }
    if (skinPopupUntil && (int32_t)(millis() - skinPopupUntil) >= 0) {
        skinPopupUntil = 0; skinPopupMsg[0] = '\0';
        if (uiMode == MODE_SKIN || uiMode == MODE_LYRICS) needsRedraw = true;
    }
    if (!M5Cardputer.Keyboard.isPressed()) {
        if (volSaveAt && (int32_t)(millis() - volSaveAt) >= 0) { volSaveAt = 0; saveSettings(); }
        if (settingsSavePending && (int32_t)(millis() - settingsSaveAt) >= 0) { settingsSavePending = false; saveSettings(); }
        if (shuffleSavePending && (int32_t)(millis() - shuffleSaveAt) >= 0) { shuffleSavePending = false; saveShuffleState(); }
    }

    // Clear crash count after 1 minute of normal running
    if (!crashClearedAfter1Min && !safeMode && millis() >= 60000UL) {
        crashClearedAfter1Min = true;
        if (crashCount > 0) {
            crashCount = 0;
            settingsPrefs.begin("ember", false);
            settingsPrefs.putUChar("crashCnt", 0);
            settingsPrefs.putString("crashTrk", "");
            settingsPrefs.end();
        }
    }

    // A-B repeat loop check (exact PCM ms for Opus, exact recorded byte pos for VBR MP3)
    if (abState == 2 && playState == PLAYING && decoder) {
        bool hitB = false;
        if (curFormat == FMT_OPUS) {
            if (static_cast<SonoraOpusGenerator*>(decoder)->elapsedMs() >= abMsB) hitB = true;
        } else if (file && abByteB > abByteA) {
            if (file->getPos() >= abByteB) hitB = true;
        } else if (abMsB > abMsA && skinElapsedMs >= abMsB) {
            hitB = true;
        }
        if (hitB) {
            sonoraAudioLock();
            if (curFormat == FMT_OPUS) {
                static_cast<SonoraOpusGenerator*>(decoder)->seekToMs(abMsA);
            } else if (curFormat == FMT_MP3 && file) {
                file->seek((int32_t)abByteA, SEEK_SET);
                static_cast<AudioGeneratorMP3*>(decoder)->desync();
            } else if (curFormat == FMT_WAV && file) {
                file->seek((int32_t)(abByteA & ~3u), SEEK_SET);
            }
            skinElapsedMs = abMsA;
            sonoraAudioUnlock();
        consecutiveDamagedFiles = 0;
            needsRedraw = true;
        }
    }
    STALL_MARK("pos_save");
#if SONORA_ENABLE_RESUME_SAVE
    if (dbgFeat.resumeSave) {
        static uint32_t lastPosSaveMs = 0;
        if (playState == PLAYING && millis() - lastPosSaveMs >= 30000) {
            lastPosSaveMs = millis();
            saveSettings();
        }
    }
#endif

    // Sleep timer fade-out & pause
    if (sleepUntilMs != 0 && !sleepFading && (int32_t)(millis() - sleepUntilMs) >= 0) {
        if (playState == PLAYING) {
            sleepFading = true;
            sleepFadeStartMs = millis();
        } else {
            sleepUntilMs = 0;
            sleepOptIdx = 0;
        }
    }
    if (sleepFading) {
        uint32_t dt = millis() - sleepFadeStartMs;
        if (dt >= 2000) {
            sleepFading = false;
            sleepUntilMs = 0;
            sleepOptIdx = 0;
            if (playState == PLAYING) togglePause();
            applyHardwareVolume(volume);
            needsRedraw = true;
        } else {
            int faded = (int)((uint32_t)volume * (2000 - dt) / 2000);
            applyHardwareVolume(faded);
        }
    }

    // ---- pump decoder; auto-advance on track end ----
    if (playState == PLAYING) {
        if (decoder && decoder->isRunning()) {
            sonoraAudioPump();
        }
        if (trackEndedFlag) {
            trackEndedFlag = false;
            if (upNextCount > 0) {
                playNextFromUpNext(gaplessEnabled);
            } else if (playMode == PM_LOOP) {
                playQueuePos(queuePos, false, gaplessEnabled);
            } else if (playMode == PM_SHUFFLE) {
                if (queueCount > 1 && shufflePos + 1 < queueCount) {
                    nextTrack(false, gaplessEnabled);
                } else {
                    stopPlayback();
                    playState = STOPPED;
                    nowPlaying[0] = '\0';
                    needsRedraw = true;
                }
            } else if (playMode == PM_FOLDER) {
                if (queuePos + 1 < queueCount) {
                    nextTrack(false, gaplessEnabled);
                } else {
                    stopPlayback();
                    playState = STOPPED;
                    nowPlaying[0] = '\0';
                    needsRedraw = true;
                }
            } else if (playMode == PM_CONTINUOUS) {
                if (queuePos + 1 < queueCount) nextTrack(false, gaplessEnabled);
                else advanceToNextFolder(true);
            } else {
                nextTrack(false, gaplessEnabled);          // PM_CONT_SHUFFLE
            }
        }
    }

    // Keep idle timer alive while any key is held down (not just on edge changes)
    if (!screenIsOff && M5Cardputer.Keyboard.isPressed()) {
        lastInputTime = millis();
    }
    STALL_MARK("keys");
    // ---- keyboard ----
#ifdef SONORA_TEST
    if ((M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) || testHasKey) {
#else
    if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
#endif
        lastInputTime = millis();
        if (screenIsOff) {
            // First press after screen-off just wakes it -- don't also act on it.
            // Force a full repaint since state (track, cursor, etc.) may have
            // changed while nothing was being drawn.
            screenIsOff = false;
            M5Cardputer.Display.wakeup();
            M5Cardputer.Display.setBrightness(battSaverActive ? 64 : backlightValues[settingBacklightIdx]);
            needsRedraw = true;
#ifdef SONORA_TEST
            testHasKey = false;
#endif
        } else {
#ifdef SONORA_TEST
            auto ks = testHasKey ? (testHasKey = false, testKs) : M5Cardputer.Keyboard.keysState();
#else
            auto ks = M5Cardputer.Keyboard.keysState();
#endif
            if (ks.enter) snprintf(lastKeyTag, sizeof(lastKeyTag), "ENT");
            else if (ks.del) snprintf(lastKeyTag, sizeof(lastKeyTag), "DEL");
            else if (ks.tab) snprintf(lastKeyTag, sizeof(lastKeyTag), "TAB");
            else if (ks.space) snprintf(lastKeyTag, sizeof(lastKeyTag), "SPC");
            else if (!ks.word.empty()) formatKeyName(ks.word[0], lastKeyTag, sizeof(lastKeyTag));
            if (uiMode == MODE_PICKER) {
                if (ks.enter) {
                    if (pickerCursor == 0) {
                        confirmPickerFolder();
                    } else if (pickerCursor <= pickerCount) {
                        const char* sub = pickerFolders[pickerCursor - 1];
                        if (strcmp(pickerPath, "/") == 0) snprintf(pickerPath, MY_PATH_MAX, "/%s", sub);
                        else {
                            size_t pl = strlen(pickerPath);
                            snprintf(pickerPath + pl, MY_PATH_MAX - pl, "/%s", sub);
                        }
                        pickerPage = 0;
                        loadPickerPage(false, "");
                        drawPickerScreen();
                    }
                } else {
                    for (char c : ks.word) {
                        if (c == '`') {
                            if (!dismissTopPopup()) {
                                if (strcmp(pickerPath, "/") != 0) {
                                    char* s = strrchr(pickerPath, '/');
                                    if (s == pickerPath) pickerPath[1] = '\0';
                                    else if (s) *s = '\0';
                                    pickerPage = 0;
                                    loadPickerPage(false, "");
                                    drawPickerScreen();
                                } else if (!pickerAtStartup) {
                                    navBack();
                                }
                            }
                            break;
                        } else if (c == KEY_UP) {
                            int tot = 1 + pickerCount;
                            pickerCursor = (pickerCursor - 1 + tot) % tot;
                            drawPickerScreen();
                        } else if (c == KEY_DOWN) {
                            int tot = 1 + pickerCount;
                            pickerCursor = (pickerCursor + 1) % tot;
                            drawPickerScreen();
                        } else if (c == KEY_OPEN && pickerHasMore && pickerPage + 1 < MAX_PAGE_DEPTH) {
                            loadPickerPage(true, pickerThresh[pickerPage]);
                            pickerPage++;
                            drawPickerScreen();
                        } else if (c == KEY_BACK && pickerPage > 0) {
                            pickerPage--;
                            loadPickerPage(pickerPage > 0, pickerPage > 0 ? pickerThresh[pickerPage - 1] : "");
                            drawPickerScreen();
                        }
                    }
                }
            } else if (uiMode == MODE_GUIDE) {
                if (ks.enter) { closeGuide(); }
                else {
                    for (char c : ks.word) {
                        if (c == '`') { if (!dismissTopPopup()) closeGuide(); break; }
                        else if (c == KEY_BACK || c == KEY_UP) {
                            guidePageIdx = (guidePageIdx - 1 + guidePageCount) % guidePageCount;
                            drawGuideScreen();
                        } else if (c == KEY_OPEN || c == KEY_DOWN) {
                            guidePageIdx = (guidePageIdx + 1) % guidePageCount;
                            drawGuideScreen();
                        }
                    }
                }
            } else if (uiMode == MODE_QUEUE) {
                int total = queueListCount();
                if (ks.enter && total > 0) {
                    int item = queueListItemAt(upNextCursor, nullptr, 0, nullptr);
                    skinCanvasFree();
                    if (item < 0) {
                        int upIdx = -1 - item;
                        char fp[MY_PATH_MAX];
                        strncpy(fp, upNextPaths[upIdx], MY_PATH_MAX - 1);
                        fp[MY_PATH_MAX - 1] = '\0';
                        for (int i = upIdx; i < upNextCount - 1; i++) memcpy(upNextPaths[i], upNextPaths[i + 1], MY_PATH_MAX);
                        upNextCount--;
                        const char* fn = baseName(fp);
                        int pos = 0;
                        for (int i = 0; i < queueCount; i++) {
                            if (strcmp(baseName(queueName(i)), fn) == 0) { pos = i; break; }
                        }
                        playQueuePos(pos, false, false);
                    } else {
                        if (isShufflePlayMode() && queueCount > 0) {
                            for (int i = 0; i < queueCount; i++) {
                                if (shuffleOrder[i] == (uint16_t)item) { shufflePos = i; break; }
                            }
                            saveShuffleState();
                        }
                        playQueuePos(item, false, false);
                    }
                    if (!enterSkin(activeSkin, false)) uiMode = MODE_SKIN;
                    navClear();
                    needsRedraw = true;
                } else if (ks.del && upNextCount > 0 && upNextCursor < upNextCount) {
                    for (int i = upNextCursor; i < upNextCount - 1; i++) memcpy(upNextPaths[i], upNextPaths[i + 1], MY_PATH_MAX);
                    upNextCount--;
                    if (upNextCursor >= queueListCount()) upNextCursor = queueListCount() ? queueListCount() - 1 : 0;
                    drawQueueScreen();
                } else {
                    for (char c : ks.word) {
                        if (c == '`') { if (!dismissTopPopup()) toggleQueueScreen(); break; }
                        else if (c == keyFor(ACT_QUEUE_VIEW)) { toggleQueueScreen(); break; }
                        else if (c == KEY_UP && total > 0)   { upNextCursor = (upNextCursor - 1 + total) % total; drawQueueScreen(); }
                        else if (c == KEY_DOWN && total > 0) { upNextCursor = (upNextCursor + 1) % total; drawQueueScreen(); }
                        else if (c == KEY_BACK && total > 0) {
                            upNextCursor -= 7;
                            if (upNextCursor < 0) upNextCursor = 0;
                            drawQueueScreen();
                        } else if (c == KEY_OPEN && total > 0) {
                            upNextCursor += 7;
                            if (upNextCursor >= total) upNextCursor = total - 1;
                            drawQueueScreen();
                        } else if ((c == 'a' || c == 'A' || c == keyFor(ACT_QUEUE_ADD)) && total > 0) {
                            int item = queueListItemAt(upNextCursor, nullptr, 0, nullptr);
                            if (item >= 0) {
                                char fp[MY_PATH_MAX];
                                if (strcmp(queueFolder, "/") == 0) snprintf(fp, sizeof(fp), "/%s", queueName(item));
                                else snprintf(fp, sizeof(fp), "%s/%s", queueFolder, queueName(item));
                                addToPlayNext(fp);
                                drawQueueScreen();
                            }
                        }
                    }
                }
            } else if (uiMode == MODE_SHAKE_TEST) {
                if (ks.enter && shakeSkip.calStep == ShakeSkipDetector::CAL_NONE) {
                    shakeSens = (ShakeSensitivity)((shakeSens + 1) % SHAKE_SENS_COUNT);
                    markSettingsDirty();
                    drawShakeTestScreen();
                } else {
                    for (char c : ks.word) {
                        if (c == '`') {
                            if (shakeSkip.calStep != ShakeSkipDetector::CAL_NONE) {
                                shakeSkip.cancelCalibration();
                                drawShakeTestScreen();
                            } else if (!dismissTopPopup()) {
                                navBack();
                            }
                            break;
                        } else if ((c == 'c' || c == 'C') && shakeSkip.calStep == ShakeSkipDetector::CAL_NONE) {
                            shakeSkip.startCalibration();
                            drawShakeTestScreen();
                        } else if ((c == 'h' || c == 'H') && shakeSkip.calStep == ShakeSkipDetector::CAL_NONE) {
                            shakeSkipEnabled = !shakeSkipEnabled;
                            shakeSkip.reset();
                            markSettingsDirty();
                            drawShakeTestScreen();
                        }
                    }
                }
            } else if (uiMode == MODE_SET_TIME) {
                if (ks.enter) {
                    struct tm ti = {};
                    ti.tm_year = 2026 - 1900;
                    ti.tm_mon  = 0;
                    ti.tm_mday = 1;
                    ti.tm_hour = setTimeHour;
                    ti.tm_min  = setTimeMin;
                    ti.tm_sec  = 0;
                    time_t t = mktime(&ti);
                    struct timeval tv = { .tv_sec = t, .tv_usec = 0 };
                    settimeofday(&tv, nullptr);
                    navBack();
                } else {
                    for (char c : ks.word) {
                        if (c == '`') { navBack(); break; }
                        else if (c == KEY_BACK || c == KEY_OPEN) { setTimeField ^= 1; drawSetTimeScreen(); }
                        else if (c == KEY_UP) {
                            if (setTimeField == 0) setTimeHour = (setTimeHour + 1) % 24;
                            else setTimeMin = (setTimeMin + 1) % 60;
                            drawSetTimeScreen();
                        } else if (c == KEY_DOWN) {
                            if (setTimeField == 0) setTimeHour = (setTimeHour + 23) % 24;
                            else setTimeMin = (setTimeMin + 59) % 60;
                            drawSetTimeScreen();
                        }
                    }
                }
            } else if (uiMode == MODE_STATS) {
#if SONORA_ENABLE_STATS
                if (statsConfirmReset) {
                    if (ks.enter) {
                        statsConfirmReset = false;
                        statsResetData();
                        sonoraSdLock();
                        SD.remove("/.sonora/stats.dat");
                        SD.remove("/.sonora/stats.bak");
                        SD.remove("/stats.dat");
                        SD.remove("/stats.bak");
                        sonoraSdUnlock();
                        drawStatsScreen();
                    } else {
                        for (char c : ks.word) if (c == '`') { statsConfirmReset = false; drawStatsScreen(); break; }
                    }
                } else if (ks.enter) {
                    statsConfirmReset = true;
                    drawStatsScreen();
                } else {
                    for (char c : ks.word) if (c == '`') { if (!dismissTopPopup()) navBack(); break; }
                }
#else
                if (ks.enter) { navBack(); }
                else { for (char c : ks.word) if (c == '`') { if (!dismissTopPopup()) navBack(); break; } }
#endif
            } else if (uiMode == MODE_PROBLEMS) {
                if (ks.enter && problemFileCount > 0) {
                    clearProblemFiles();
                    drawProblemsScreen();
                } else {
                    for (char c : ks.word) {
                        if (c == '`') { if (!dismissTopPopup()) navBack(); break; }
                        else if (c == KEY_UP && problemFileCount > 0)   { problemCursor = (problemCursor - 1 + problemFileCount) % problemFileCount; drawProblemsScreen(); }
                        else if (c == KEY_DOWN && problemFileCount > 0) { problemCursor = (problemCursor + 1) % problemFileCount; drawProblemsScreen(); }
                    }
                }
            } else if (uiMode == MODE_CONTROLS) {
                const int totalItems = ACT_COUNT + 1;
                if (ctrlConfirmReset) {
                    if (ks.enter) {
                        resetKeyMapDefaults();
                        markSettingsDirty();
                        ctrlConfirmReset = false;
                        snprintf(ctrlNotice, sizeof ctrlNotice, "Defaults restored");
                        drawControlsScreen();
                    } else {
                        for (char c : ks.word) if (c == '`') { ctrlConfirmReset = false; drawControlsScreen(); break; }
                    }
                } else if (ctrlSwapConflict >= 0) {
                    if (ks.enter) {
                        char oldKey = KEYMAP[ctrlCursor].currentKey;
                        KEYMAP[ctrlCursor].currentKey = ctrlPendingKey;
                        KEYMAP[ctrlSwapConflict].currentKey = oldKey;
                        markSettingsDirty();
                        ctrlSwapConflict = -1;
                        drawControlsScreen();
                    } else {
                        for (char c : ks.word) if (c == '`') { ctrlSwapConflict = -1; drawControlsScreen(); break; }
                    }
                } else if (ctrlWaitingKey) {
                    char captured = 0;
                    if (ks.tab) captured = '\t';
                    else if (ks.space) captured = ' ';
                    else if (!ks.word.empty()) captured = ks.word[0];
                    if (ks.enter) captured = '\r';
                    if (captured) {
                        ctrlWaitingKey = false;
                        if (captured == '`') {
                            drawControlsScreen();
                        } else if (isReservedNavKey(captured)) {
                            snprintf(ctrlNotice, sizeof ctrlNotice, "Reserved key");
                            drawControlsScreen();
                        } else {
                            int conf = findKeyConflict((ActionId)ctrlCursor, captured);
                            if (conf >= 0) {
                                ctrlSwapConflict = conf;
                                ctrlPendingKey = captured;
                            } else {
                                KEYMAP[ctrlCursor].currentKey = captured;
                                markSettingsDirty();
                            }
                            drawControlsScreen();
                        }
                    }
                } else {
                    ctrlNotice[0] = '\0';
                    if (ks.enter) {
                        if (ctrlCursor == ACT_COUNT) ctrlConfirmReset = true;
                        else ctrlWaitingKey = true;
                        drawControlsScreen();
                    } else {
                        for (char c : ks.word) {
                            if (c == '`') { if (!dismissTopPopup()) navBack(); break; }
                            else if (c == KEY_UP)   { ctrlCursor = (ctrlCursor - 1 + totalItems) % totalItems; drawControlsScreen(); }
                            else if (c == KEY_DOWN) { ctrlCursor = (ctrlCursor + 1) % totalItems; drawControlsScreen(); }
                        }
                    }
                }
            } else if (uiMode == MODE_SEARCH) {
                if (ks.enter && searchMatchCount > 0) {
                    int qIdx = searchMatches[searchCursor];
                    playHistCount = 0;
                    if (isShufflePlayMode()) generateShuffleRound(qIdx, true);
                    skinCanvasFree();
                    playQueuePos(qIdx);
                    if (playState == PLAYING) {
                        navClear();
                        if (!enterSkin(activeSkin, false)) uiMode = MODE_SKIN;
                    }
                } else if (ks.del) {
                    size_t sl = strlen(searchQuery);
                    if (sl > 0) { searchQuery[sl - 1] = '\0'; updateSearchFilter(); drawSearchScreen(); }
                } else {
                    for (char c : ks.word) {
                        if (c == '`') {
                            if (dismissTopPopup()) {
                            } else if (searchQuery[0]) {
                                searchQuery[0] = '\0';
                                searchCursor = 0;
                                updateSearchFilter();
                                drawSearchScreen();
                            } else {
                                toggleSearch();
                            }
                            break;
                        } else if (c == KEY_UP) {
                            if (searchMatchCount > 0) { searchCursor = (searchCursor - 1 + searchMatchCount) % searchMatchCount; drawSearchScreen(); }
                        } else if (c == KEY_DOWN) {
                            if (searchMatchCount > 0) { searchCursor = (searchCursor + 1) % searchMatchCount; drawSearchScreen(); }
                        } else if (c == KEY_BACK) {
                            if (searchMatchCount > 0) { searchCursor = (searchCursor - 7 >= 0) ? (searchCursor - 7) : 0; drawSearchScreen(); }
                        } else if (c == KEY_OPEN) {
                            if (searchMatchCount > 0) { searchCursor = (searchCursor + 7 < searchMatchCount) ? (searchCursor + 7) : (searchMatchCount - 1); drawSearchScreen(); }
                        } else if (c >= 32 && c < 127) {
                            size_t sl = strlen(searchQuery);
                            if (sl + 1 < sizeof(searchQuery)) {
                                searchQuery[sl] = c;
                                searchQuery[sl + 1] = '\0';
                                updateSearchFilter();
                                drawSearchScreen();
                            }
                        }
                    }
                }
            } else {
            if (ks.enter) {
                if (uiMode == MODE_BROWSER) openSelected();
                else if (uiMode == MODE_FAVS) playFavouriteAt(favCursor);
                else if (uiMode == MODE_SETTINGS) cycleSetting(settingsCursor);
                else if (uiMode == MODE_HELP) toggleHelp();
                else if (uiMode == MODE_EQ) {
                    eqSaveSlot = (eqSaveSlot + 1) % CUSTOM_EQ_SLOTS;
                    snprintf(eqNotice, sizeof(eqNotice), "Slot: Custom %d (hold ENT save)", eqSaveSlot + 1);
                    eqNoticeUntil = millis() + 1400;
                    drawEqScreen();
                } else if (uiMode == MODE_SKIN || uiMode == MODE_LYRICS) {
                    if (uiMode == MODE_SKIN && playState == STOPPED) {
                        navPush(MODE_BROWSER);
                        sonoraLogMem("MODE_BROWSER");
                    } else {
                        togglePause();
                        needsRedraw = true;
                    }
                }
            }
            if (ks.space && keyFor(ACT_PLAY_PAUSE) == ' ') { togglePause(); needsRedraw = true; }
            for (char c : ks.word) {
                if (uiMode == MODE_FAVS) {
                    if (c == '`') { if (!dismissTopPopup()) toggleFavsList(); }
                    else if (c == keyFor(ACT_FAV_LIST)) toggleFavsList();
                    else if (c == keyFor(ACT_QUEUE_ADD) && favCount > 0) addToPlayNext(&favPool[favOff[favCursor]]);
                    else if (c == KEY_UP && favCount > 0) { favCursor = (favCursor - 1 + favCount) % favCount; drawFavsScreen(); }
                    else if (c == KEY_DOWN && favCount > 0) { favCursor = (favCursor + 1) % favCount; drawFavsScreen(); }
                    continue;
                }
                if (uiMode == MODE_HELP) {
                    if (c == '`') { if (!dismissTopPopup()) toggleHelp(); }
                    else if (c == '?' || c == KEY_BACK) toggleHelp();
                    continue;
                }
                if (uiMode == MODE_EQ && !needsRedraw) {
                    if (ks.del) {
                        eqPreset = DSP_FLAT;
                        bassMode = BASS_OFF;
                        dspPresetGains(DSP_FLAT, eqGains);
                        eqApply();
                        drawEqScreen();
                    } else if (c == '`') {
                        if (!dismissTopPopup()) closeEq();
                    } else {
                        eqKey(c);
                    }
                    continue;
                }
                if (uiMode == MODE_BROWSER) {
                    if (c == '`') {
                        if (!dismissTopPopup()) goBack();
                    } else if (c == KEY_UP) {
                        moveCursor(-1);
                    } else if (c == KEY_DOWN) {
                        moveCursor(+1);
                    } else if (c == KEY_BACK) {
                        moveCursor(-(visibleRows > 1 ? visibleRows : 4));
                    } else if (c == KEY_OPEN) {
                        moveCursor(+(visibleRows > 1 ? visibleRows : 4));
                    } else if (c == keyFor(ACT_VOL_UP)) {
                        changeVolume(+15);
                    } else if (c == keyFor(ACT_VOL_DN)) {
                        changeVolume(-15);
                    } else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ') {
                        // Typing in file list starts live search immediately; letter/digit shortcuts are disabled here
                        toggleSearch();
                        searchQuery[0] = c;
                        searchQuery[1] = '\0';
                        updateSearchFilter();
                        drawSearchScreen();
                    }
                    continue;
                }
                if (c == keyFor(ACT_PLAY_PAUSE) && (uiMode == MODE_SKIN || uiMode == MODE_LYRICS)) {
                    togglePause(); needsRedraw = true; continue;
                }
                if (c == '?') { toggleHelp(); continue; }
                if (c == keyFor(ACT_SETTINGS)) {
                    if (uiMode == MODE_SETTINGS) {
                        navBack();
                    } else {
                        freeArtSprites();
                        settingsCursor = 0; settingsScroll = 0;
                        navPush(MODE_SETTINGS);
                    }
                    sonoraLogMem("MODE_SETTINGS");
                    needsRedraw = true;
                } else if (c == keyFor(ACT_BROWSER_PLAYER) && uiMode != MODE_SETTINGS) {
                    if (uiMode == MODE_BROWSER) {
                        navBack();
                    } else {
                        freeArtSprites();
                        if (sdMissing) {
                            sonoraSdLock();
                            SD.end();
                            bool ok = SD.begin(SD_CS, SPI, 25000000);
                            if (!ok) SD.end();
                            if (ok && SD.cardType() != CARD_NONE) {
                                sdMissing = false;
                                sonoraSdUnlock();
                                loadDir();
                            } else {
                                sonoraSdUnlock();
                            }
                        } else if (entryCount == 0) {
                            loadDir();
                        }
                        navPush(MODE_BROWSER);
                        sonoraLogMem("MODE_BROWSER");
                    }
                } else if (c == keyFor(ACT_EQ) && uiMode != MODE_SETTINGS) {
                    openEq();
                } else if (c == keyFor(ACT_SEARCH) && uiMode != MODE_SETTINGS && uiMode != MODE_EQ && uiMode != MODE_HELP) {
                    toggleSearch();
                } else if (c == keyFor(ACT_LYRICS) && uiMode != MODE_SETTINGS && uiMode != MODE_BROWSER) {
                    toggleLyrics();
                } else if (c == keyFor(ACT_PRESET) && (uiMode == MODE_SKIN || uiMode == MODE_LYRICS)) {
                    cycleEqPresetPopup();
                } else if (c == keyFor(ACT_BASS) && uiMode != MODE_SETTINGS) {
                    cycleBassMode();
                } else if (c == keyFor(ACT_LOFI) && uiMode != MODE_SETTINGS) {
                    toggleLofi();
                } else if (c == keyFor(ACT_ANIM) && (uiMode == MODE_SKIN || uiMode == MODE_LYRICS)) {
                    uint32_t t0 = micros();
                    uint32_t u0 = underrunCount;
                    if (uiMode == MODE_LYRICS) {
                        uiMode = MODE_SKIN;
                        skinOpen = true;
                    } else {
                        activeSkin = (activeSkin + 1) % SKIN_COUNT;
                    }
                    markSettingsDirty();
                    needsRedraw = true;
                    logNavSwitch(SKINS[activeSkin]->name, t0, u0);
                } else if (c == '`') {
                    if (dismissTopPopup()) {
                        // popup dismissed
                    } else if (uiMode == MODE_SKIN) {
                        // Home: Back does nothing
                    } else if (uiMode == MODE_BROWSER) {
                        goBack();
                    } else if (uiMode == MODE_LYRICS) {
                        toggleLyrics();
                    } else {
                        navBack();
                    }
                } else if (uiMode == MODE_SETTINGS && c == KEY_UP) {
                    settingsCursor = (settingsCursor - 1 + SETTINGS_COUNT) % SETTINGS_COUNT;
                    if (settingsCursor < settingsScroll) settingsScroll = settingsCursor;
                    if (settingsCursor >= settingsScroll + SETTINGS_VISIBLE) settingsScroll = settingsCursor - SETTINGS_VISIBLE + 1;
                    drawSettingsBox();
                } else if (uiMode == MODE_SETTINGS && c == KEY_DOWN) {
                    settingsCursor = (settingsCursor + 1) % SETTINGS_COUNT;
                    if (settingsCursor < settingsScroll) settingsScroll = settingsCursor;
                    if (settingsCursor >= settingsScroll + SETTINGS_VISIBLE) settingsScroll = settingsCursor - SETTINGS_VISIBLE + 1;
                    drawSettingsBox();
                } else if (uiMode == MODE_SETTINGS && c == KEY_OPEN) {
                    cycleSetting(settingsCursor);
                } else if (uiMode == MODE_SETTINGS && c == KEY_BACK) {
                    navBack();
                } else if (uiMode == MODE_LYRICS && c == KEY_UP && lyricsAvailable() && !lyricsIsTimed()) {
                    lyricsScrollUntimed(-1);
                    drawLyricsScreen();
                } else if (uiMode == MODE_LYRICS && c == KEY_DOWN && lyricsAvailable() && !lyricsIsTimed()) {
                    lyricsScrollUntimed(+1);
                    drawLyricsScreen();
                } else if ((uiMode == MODE_SKIN || uiMode == MODE_LYRICS) && c == KEY_UP) {
                    prevTrack(true);
                } else if ((uiMode == MODE_SKIN || uiMode == MODE_LYRICS) && c == KEY_DOWN) {
                    nextTrack(true);
                } else if ((uiMode == MODE_SKIN || uiMode == MODE_LYRICS) && c == KEY_OPEN) {
                    seekBySeconds(+10);
                } else if ((uiMode == MODE_SKIN || uiMode == MODE_LYRICS) && c == KEY_BACK) {
                    seekBySeconds(-10);
                } else if (uiMode == MODE_BROWSER && c == KEY_BACK) {
                    goBack();
                } else if (uiMode == MODE_BROWSER && c == KEY_UP)   moveCursor(-1);
                else if (uiMode == MODE_BROWSER && c == KEY_DOWN) moveCursor(+1);
                else if (uiMode == MODE_BROWSER && c == KEY_OPEN) openSelected();
                else if (c == keyFor(ACT_NEXT_TRACK)) {
                    nextTrack(true);
                }
                else if (c == keyFor(ACT_PREV_TRACK)) {
                    prevTrack(true);
                }
                else if (c == keyFor(ACT_VOL_UP)) changeVolume(+15);
                else if (c == keyFor(ACT_VOL_DN)) changeVolume(-15);
                else if (c == keyFor(ACT_SCREEN_TOGGLE)) {
                    settingScreenOffIdx = (settingScreenOffIdx == 0) ? 1 : 0;
                    markSettingsDirty();
                    snprintf(skinPopupMsg, sizeof(skinPopupMsg), settingScreenOffIdx == 0 ? "Screen: Always On" : "Screen: Off 10s");
                    skinPopupUntil = millis() + 1000;
                    if (uiMode == MODE_SKIN || uiMode == MODE_LYRICS) needsRedraw = true;
                    else showToast(skinPopupMsg, 1000);
                }
                else if (c == keyFor(ACT_REPEAT)) {
                    bool wasShuf = isShufflePlayMode();
                    playMode = (PlayMode)((playMode + 1) % PM_COUNT);
                    if (isShufflePlayMode() && !wasShuf && queueCount > 0) {
                        generateShuffleRound(queuePos, true);
                    }
                    markSettingsDirty();
                    snprintf(skinPopupMsg, sizeof(skinPopupMsg), "Mode: %s", playModeLabels[playMode]);
                    skinPopupUntil = millis() + 1000;
                    if (uiMode == MODE_SKIN || uiMode == MODE_LYRICS) needsRedraw = true;
                    else showToast(skinPopupMsg, 1000);
                }
                else if (c == keyFor(ACT_AB_REPEAT) && (uiMode == MODE_SKIN || uiMode == MODE_LYRICS) && playState != STOPPED) {
                    AudioFileSource* src = activeAudioSource();
                    float frac = src ? safeProgress(src->getPos(), src->getSize()) : 0.0f;
                    uint32_t curMs = (curFormat == FMT_OPUS && decoder) ? static_cast<SonoraOpusGenerator*>(decoder)->elapsedMs() : skinElapsedMs;
                    uint32_t curByte = file ? file->getPos() : 0;
                    if (abState == 0) {
                        abState = 1;
                        abFracA = frac; abMsA = curMs; abByteA = curByte;
                        abFracB = -1.0f;
                        snprintf(skinPopupMsg, sizeof(skinPopupMsg), "A-B: A set");
                    } else if (abState == 1) {
                        if (curMs > abMsA + 250 || curByte > abByteA + 512) {
                            abState = 2;
                            abFracB = frac; abMsB = curMs; abByteB = curByte;
                            snprintf(skinPopupMsg, sizeof(skinPopupMsg), "A-B: Looping");
                        } else {
                            abState = 0; abFracA = -1.0f; abFracB = -1.0f;
                            snprintf(skinPopupMsg, sizeof(skinPopupMsg), "A-B: Cleared");
                        }
                    } else {
                        abState = 0; abFracA = -1.0f; abFracB = -1.0f;
                        snprintf(skinPopupMsg, sizeof(skinPopupMsg), "A-B: Cleared");
                    }
                    skinPopupUntil = millis() + 1000;
                    if (uiMode == MODE_SKIN || uiMode == MODE_LYRICS) needsRedraw = true;
                    else showToast(skinPopupMsg, 1000);
                }
                else if (c == keyFor(ACT_FAV_TOGGLE)) { toggleFavourite(); }
                else if (c == keyFor(ACT_FAV_LIST) && uiMode != MODE_SETTINGS) { toggleFavsList(); }
                else if (c == keyFor(ACT_SLEEP) && uiMode != MODE_SETTINGS) {
                    sleepOptIdx = (sleepOptIdx + 1) % 4;
                    int mins = sleepOptions[sleepOptIdx];
                    sleepFading = false;
                    sleepUntilMs = (mins > 0) ? (millis() + (uint32_t)mins * 60000UL) : 0;
                    if (mins > 0) snprintf(skinPopupMsg, sizeof(skinPopupMsg), "Sleep: %dm", mins);
                    else snprintf(skinPopupMsg, sizeof(skinPopupMsg), "Sleep: Off");
                    skinPopupUntil = millis() + 1000;
                    if (uiMode == MODE_SKIN || uiMode == MODE_LYRICS) needsRedraw = true;
                    else showToast(skinPopupMsg, 1000);
                }
                else if (c == keyFor(ACT_QUEUE_ADD)) {
                    if (uiMode == MODE_BROWSER && entryCount > 0 && !isDirAt(cursor)) {
                        char fp[MY_PATH_MAX];
                        if (strcmp(currentPath, "/") == 0) snprintf(fp, sizeof(fp), "/%s", entryName(cursor));
                        else snprintf(fp, sizeof(fp), "%s/%s", currentPath, entryName(cursor));
                        addToPlayNext(fp);
                    } else {
                        char fp[MY_PATH_MAX];
                        currentFullPath(fp, sizeof(fp));
                        addToPlayNext(fp);
                    }
                }
                else if (c == keyFor(ACT_QUEUE_VIEW) && uiMode != MODE_SETTINGS) { toggleQueueScreen(); }
                else if (c == keyFor(ACT_SET_MUSIC_FOLDER) && uiMode == MODE_BROWSER) {
                    if (entryCount > 0 && isDirAt(cursor)) {
                        if (strcmp(currentPath, "/") == 0) snprintf(musicFolder, sizeof(musicFolder), "/%s", entryName(cursor));
                        else snprintf(musicFolder, sizeof(musicFolder), "%s/%s", currentPath, entryName(cursor));
                        saveSettings();
                        showToast((String("Music: ") + entryName(cursor)).c_str(), 1200);
                    } else {
                        showToast("Select a folder", 1000);
                    }
                }
            }
            }
        }
    }

    // ---- seek key hold-repeat ----
    // isChange()-gated taps above handle a single press; this handles "and
    // more so with hold" by polling isKeyPressed() (level, not edge) once the
    // key's been down past an initial delay, then repeating on its own timer.
    if (!screenIsOff && uiMode == MODE_EQ) {
        static uint32_t eqEnterHoldStart = 0;
        static bool eqEnterHoldSaved = false;
        if (M5Cardputer.Keyboard.keysState().enter
#ifdef SONORA_TEST
            || (testHeldChar == '\n' && (int32_t)(millis() - testHoldUntilMs) < 0)
#endif
        ) {
            if (eqEnterHoldStart == 0) { eqEnterHoldStart = millis(); eqEnterHoldSaved = false; }
            else if (!eqEnterHoldSaved && millis() - eqEnterHoldStart >= 450) {
                eqEnterHoldSaved = true;
                memcpy(customEqSlots[eqSaveSlot], eqGains, DSP_BANDS);
                customBassSlots[eqSaveSlot] = (uint8_t)bassMode;
                eqPreset = DSP_PRESET_COUNT + eqSaveSlot;
                saveSettings();
                snprintf(eqNotice, sizeof(eqNotice), "Saved to Custom %d", eqSaveSlot + 1);
                eqNoticeUntil = millis() + 1500;
                drawEqScreen();
            }
        } else {
            eqEnterHoldStart = 0;
            eqEnterHoldSaved = false;
        }
    }

    // ---- hold Back (`) for 1 second to jump straight to Player from anywhere ----
    {
        static uint32_t backHoldStart = 0;
        static bool backHoldFired = false;
        if (!screenIsOff && M5Cardputer.Keyboard.isKeyPressed('`')) {
            if (backHoldStart == 0) { backHoldStart = millis(); backHoldFired = false; }
            else if (!backHoldFired && millis() - backHoldStart >= 1000) {
                backHoldFired = true;
                navJumpHome();
            }
        } else {
            backHoldStart = 0;
            backHoldFired = false;
        }
    }

    // ---- volume hold-repeat (smooth repeat on any non-edit screen) ----
    {
        static unsigned long volHoldNext = 0;
        const uint32_t VOL_HOLD_DELAY_MS = 350, VOL_HOLD_REPEAT_MS = 120;
        bool inEdit = (uiMode == MODE_SEARCH || (uiMode == MODE_CONTROLS && ctrlWaitingKey) || uiMode == MODE_SETTINGS);
        bool vu = !screenIsOff && !inEdit && M5Cardputer.Keyboard.isKeyPressed(keyFor(ACT_VOL_UP));
        bool vd = !screenIsOff && !inEdit && M5Cardputer.Keyboard.isKeyPressed(keyFor(ACT_VOL_DN));
        if (vu || vd) {
            unsigned long now = millis();
            if (volHoldNext == 0) volHoldNext = now + VOL_HOLD_DELAY_MS;
            else if (now >= volHoldNext) { changeVolume(vu ? +8 : -8); volHoldNext = now + VOL_HOLD_REPEAT_MS; }
        } else {
            volHoldNext = 0;
        }
    }

    // ---- Queue Up/Down key hold-repeat ----
    {
        static unsigned long qHoldNext = 0;
        if (!screenIsOff && uiMode == MODE_QUEUE && queueListCount() > 0) {
            bool qu = M5Cardputer.Keyboard.isKeyPressed(KEY_UP);
            bool qd = M5Cardputer.Keyboard.isKeyPressed(KEY_DOWN);
            if (qu || qd) {
                unsigned long now = millis();
                if (qHoldNext == 0) qHoldNext = now + 350;
                else if (now >= qHoldNext) {
                    int total = queueListCount();
                    upNextCursor = (upNextCursor + (qu ? -1 : 1) + total) % total;
                    drawQueueScreen();
                    qHoldNext = now + 100;
                }
            } else qHoldNext = 0;
        } else qHoldNext = 0;
    }

    // ---- seek key hold-repeat (skins & lyrics; speeds up after 2s) ----
    if (!screenIsOff && (uiMode == MODE_SKIN || uiMode == MODE_LYRICS)) {
        unsigned long now = millis();
        bool rDown = M5Cardputer.Keyboard.isKeyPressed(KEY_OPEN)
#ifdef SONORA_TEST
                  || (testHeldChar == KEY_OPEN && (int32_t)(millis() - testHoldUntilMs) < 0)
#endif
                  ;
        bool lDown = M5Cardputer.Keyboard.isKeyPressed(KEY_BACK)
#ifdef SONORA_TEST
                  || (testHeldChar == KEY_BACK && (int32_t)(millis() - testHoldUntilMs) < 0)
#endif
                  ;
        if (rDown) {
            lastInputTime = now;
            if (rightHoldNext == 0) { rightHoldStart = now; rightHoldNext = now + SEEK_HOLD_DELAY_MS; }
            else if (now >= rightHoldNext) {
                bool fast = (now - rightHoldStart >= 2000);
                setSeekIndicator(fast ? 2 : 1);
                seekBySeconds(fast ? +20 : +10);
                rightHoldNext = now + (fast ? SEEK_HOLD_FAST_MS : SEEK_HOLD_REPEAT_MS);
            }
        } else { rightHoldNext = 0; rightHoldStart = 0; }

        if (lDown) {
            lastInputTime = now;
            if (leftHoldNext == 0) { leftHoldStart = now; leftHoldNext = now + SEEK_HOLD_DELAY_MS; }
            else if (now >= leftHoldNext) {
                bool fast = (now - leftHoldStart >= 2000);
                setSeekIndicator(fast ? -2 : -1);
                seekBySeconds(fast ? -20 : -10);
                leftHoldNext = now + (fast ? SEEK_HOLD_FAST_MS : SEEK_HOLD_REPEAT_MS);
            }
        } else { leftHoldNext = 0; leftHoldStart = 0; }

        if (!rDown && !lDown && seekIndicatorState != 0) {
            setSeekIndicator(0);
        }
    } else {
        rightHoldNext = 0; leftHoldNext = 0;
        resetSeekHoldState();
    }

    // ---- file list & search up/down hold-repeat ----
    if (!screenIsOff && (uiMode == MODE_BROWSER || uiMode == MODE_SEARCH)) {
        static uint32_t listHoldNext = 0;
        bool uDown = M5Cardputer.Keyboard.isKeyPressed(KEY_UP);
        bool dDown = M5Cardputer.Keyboard.isKeyPressed(KEY_DOWN);
        uint32_t now = millis();
        if (uDown || dDown) {
            lastInputTime = now;
            if (listHoldNext == 0) listHoldNext = now + 350;
            else if (now >= listHoldNext) {
                if (uiMode == MODE_BROWSER) moveCursor(uDown ? -1 : +1);
                else if (searchMatchCount > 0) {
                    searchCursor = (searchCursor + (uDown ? -1 : +1) + searchMatchCount) % searchMatchCount;
                    drawSearchScreen();
                }
                listHoldNext = now + 90;
            }
        } else {
            listHoldNext = 0;
        }
    }

    // ---- screenshot burst capture removed from key map ----

    // ---- Battery Saver monitor (ADC-smoothed with 20% / 25% hysteresis) ----
    {
        static uint32_t lastBattCheckMs = 0;
        static int lowHits = 0, highHits = 0;
        if (millis() - lastBattCheckMs >= 3000) {
            lastBattCheckMs = millis();
            bool desired = battSaverActive;
#if SONORA_ENABLE_BATT_SAVER
            if (!dbgFeat.battSaver) { desired = false; }
            else if (settingBattSaver == BATT_SAVER_ON) {
#else
            if (false) {
#endif
                desired = true;
            } else if (settingBattSaver == BATT_SAVER_OFF) {
                desired = false;
            } else {
                sonoraI2cLock();
                int lvl = M5Cardputer.Power.getBatteryLevel();
                bool plugged = M5Cardputer.Power.getVBUSVoltage() > 1000;
                sonoraI2cUnlock();
                if (lvl >= 0 && !plugged && lvl < 20) {
                    lowHits++; highHits = 0;
                    if (lowHits >= 3) desired = true;
                } else if ((lvl > 25) || (plugged && lvl > 25)) {
                    highHits++; lowHits = 0;
                    if (highHits >= 2) desired = false;
                } else {
                    lowHits = 0; highHits = 0;
                }
            }
            if (desired != battSaverActive) {
                battSaverActive = desired;
                if (!screenIsOff) {
                    M5Cardputer.Display.setBrightness(battSaverActive ? 64 : backlightValues[settingBacklightIdx]);
                }
                if (battSaverActive && !battSaverNotified) {
                    battSaverNotified = true;
                    snprintf(skinPopupMsg, sizeof(skinPopupMsg), "Battery Saver ON");
                    skinPopupUntil = millis() + 1400;
                    if (uiMode == MODE_SKIN || uiMode == MODE_LYRICS) needsRedraw = true;
                    else showToast("Battery Saver ON", 1400);
                } else if (!battSaverActive) {
                    battSaverNotified = false;
                }
            }
        }
    }

    STALL_MARK("battery_sd");
    // ---- SD hot-remove check (never poll SD.begin() in loop() while missing; user retries via 6) ----
    {
        static uint32_t lastSdCheckMs = 0;
        if (!sdMissing && millis() - lastSdCheckMs >= 3000) {
            lastSdCheckMs = millis();
            sonoraSdLock();
            if (SD.cardType() == CARD_NONE) {
                sdMissing = true;
                SD.end();
                sonoraSdUnlock();
                stopPlayback();
                playState = STOPPED;
                nowPlaying[0] = '\0';
                curTotalMs = 0;
                snprintf(skinPopupMsg, sizeof(skinPopupMsg), "SD card removed");
                skinPopupUntil = millis() + 2500;
                if (uiMode == MODE_SKIN || uiMode == MODE_LYRICS) needsRedraw = true;
                else showToast("SD card removed", 2500);
            } else {
                sonoraSdUnlock();
            }
        }
    }

    STALL_MARK("screen_off");
    // ---- screen-off timeout ----
    uint32_t offTimeout = battSaverActive ? 10000UL : screenOffTimeoutMs[settingScreenOffIdx];
    if (!screenIsOff && offTimeout != 0 && millis() - lastInputTime >= offTimeout) {
        const char* reason = battSaverActive ? "battery_saver_10s" : screenOffLabels[settingScreenOffIdx];
        Serial.printf("[SCR_OFF] reason=%s since_key=%.2fs timeout=%lums\n",
                      reason, (float)(millis() - lastInputTime) * 0.001f, (unsigned long)offTimeout);
        flushPendingSettings();
        screenIsOff = true;
        M5Cardputer.Display.sleep();
    }

    STALL_MARK("shake");
    // ---- shake-to-skip (sampled at steady 125 Hz in imuTaskFn; Next=+1, Prev=-1) ----
    if (shakeSkip.calJustFinished) {
        shakeSkip.calJustFinished = false;
        markSettingsDirty();
        showToast("Shake calibrated!", 1500);
        if (uiMode == MODE_SHAKE_TEST) drawShakeTestScreen();
    }
    if (pendingShakeDir != 0) {
        int8_t dir = pendingShakeDir;
        pendingShakeDir = 0;
        if (uiMode != MODE_SHAKE_TEST) {
            if (dir > 0) nextTrack(false);
            else         prevTrack(false);
        }
        snprintf(skinPopupMsg, sizeof(skinPopupMsg), "%s", (dir > 0) ? "Next" : "Previous");
        skinPopupUntil = millis() + 1000;
        if (uiMode == MODE_SKIN || uiMode == MODE_LYRICS) needsRedraw = true;
        else if (uiMode != MODE_SHAKE_TEST) showToast(skinPopupMsg, 1000);
    }
    if (!screenIsOff && uiMode == MODE_SHAKE_TEST) {
        static uint32_t lastShakeDrawMs = 0;
        if (millis() - lastShakeDrawMs >= 80) {
            lastShakeDrawMs = millis();
            drawShakeTestScreen();
        }
    }

    STALL_MARK("periodic_draw");
    // ---- lightweight periodic redraws (partial, so they don't disturb decode) ----
    // Skipped entirely while the screen is off -- nothing is visible, so there's
    // no point spending loop() time on SPI writes nobody can see.
    if (!screenIsOff) {
        static unsigned long lastBatteryDraw = 0;
        if (uiMode != MODE_SKIN && uiMode != MODE_EQ && uiMode != MODE_LYRICS && uiMode != MODE_HELP && uiMode != MODE_GUIDE && uiMode != MODE_CONTROLS && millis() - lastBatteryDraw >= 20000) {
            lastBatteryDraw = millis();
            drawStatusIcons();
        }
        static unsigned long lastSkinDraw = 0;
        static uint32_t skinFrameIntervalMs = 50;   // 20 fps max to keep audio & loop headroom
        static uint32_t prevUnderruns = 0;
        if (uiMode == MODE_SKIN && (skinIsTerminal(activeSkin) || skinIsStrings(activeSkin))) {
#if SONORA_ENABLE_TERMINAL_BANDS
            if (dbgFeat.termBands) {
                if (!eqAnalyzeActive) {
                    memset(eqBandLevels, 0, sizeof(eqBandLevels));
                    eqAnalyzeActive = true;
                }
                updateEqGoertzel();
            } else if (eqAnalyzeActive) {
                eqAnalyzeActive = false;
            }
#else
            eqAnalyzeActive = false;
#endif
        } else if (uiMode != MODE_EQ && eqAnalyzeActive) {
            eqAnalyzeActive = false;
        }
        bool skinNeedsFrame = (playState == PLAYING) || (skinIsDrive(activeSkin) && driveIsAnimating()) || (skinIsReel(activeSkin) && reelIsAnimating()) || (volPopupUntil != 0) || (skinPopupUntil != 0) || (seekIndicatorState != 0);
        uint32_t effectiveSkinInt = battSaverActive ? 120 : skinFrameIntervalMs;
        if (uiMode == MODE_SKIN && !needsRedraw && skinNeedsFrame && !audioBufferLow() && millis() - lastSkinDraw >= effectiveSkinInt) {
            lastSkinDraw = millis();
            uint32_t t0 = millis();
            drawSkinFrame();
            uint32_t renderMs = millis() - t0;
            uint32_t curUnderruns = underrunCount;
            if (curUnderruns != prevUnderruns) {
                prevUnderruns = curUnderruns;
                if (skinFrameIntervalMs < 75) skinFrameIntervalMs = 75;
            } else if (renderMs > 28 && skinFrameIntervalMs < 66) {
                skinFrameIntervalMs = 66;
            } else if (renderMs < 18 && skinFrameIntervalMs > 50) {
                skinFrameIntervalMs = 50;
            }
            sonoraAudioPump();
        }
        static unsigned long lastLyricsDraw = 0;
        if (uiMode == MODE_LYRICS && !needsRedraw && playState == PLAYING && millis() - lastLyricsDraw >= 100) {
            lastLyricsDraw = millis();
            drawLyricsScreen();
        }
        static unsigned long lastEqDraw = 0;
        if (uiMode == MODE_EQ && !needsRedraw) {
            updateEqGoertzel();
            if (millis() - lastEqDraw >= 50) {
                lastEqDraw = millis();
                drawEqScreen();
            }
        }
    }

    STALL_MARK("needs_redraw");
    // Deferred while the screen is off -- the flags stay pending (not cleared)
    // so the moment it wakes, the redraw above forces a full, up-to-date repaint.
    if (needsRedraw && !screenIsOff) {
        uint32_t ft0 = millis();
        if      (uiMode == MODE_BROWSER)    drawBrowser();
        else if (uiMode == MODE_SKIN)       drawSkinFrame();
        else if (uiMode == MODE_EQ)         drawEqScreen();
        else if (uiMode == MODE_LYRICS)     drawLyricsScreen();
        else if (uiMode == MODE_HELP)       drawHelpScreen();
        else if (uiMode == MODE_SEARCH)     drawSearchScreen();
        else if (uiMode == MODE_FAVS)       drawFavsScreen();
        else if (uiMode == MODE_GUIDE)      drawGuideScreen();
        else if (uiMode == MODE_CONTROLS)   drawControlsScreen();
        else if (uiMode == MODE_PROBLEMS)   drawProblemsScreen();
        else if (uiMode == MODE_QUEUE)      drawQueueScreen();
        else if (uiMode == MODE_STATS)      drawStatsScreen();
        else if (uiMode == MODE_SHAKE_TEST) drawShakeTestScreen();
        else if (uiMode == MODE_SET_TIME)   drawSetTimeScreen();
        else if (uiMode == MODE_PICKER)     drawPickerScreen();
        else                                drawSettings();
        lastFrameRenderMs = millis() - ft0;
        needsRedraw = false;
        if (navSwitchTimingPending) {
            navSwitchTimingPending = false;
            Serial.printf("[SCREEN_TIME] scr=%s ms=%lu\n", lastScreenTag, (unsigned long)(millis() - navSwitchStartMs));
        }
    }
    uint32_t loopEndUs = micros();
    static uint32_t loopPrevUs = 0;
    if (loopPrevUs != 0) {
        uint32_t dtUs = loopEndUs - loopPrevUs;
        if (dtUs > loopMaxUs) loopMaxUs = dtUs;
    }
    loopPrevUs = loopEndUs;
    static uint32_t lastPerfLogMs = 0;
    if (millis() - lastPerfLogMs >= 5000) {
        lastPerfLogMs = millis();
        sonoraSaveBreadcrumb(lastScreenTag, "perf", false);
#ifdef SONORA_DEBUG
        if (!heap_caps_check_integrity_all(true)) Serial.println("[HEAP_ERR] integrity check failed in perf!");
#endif
        float latePct = totalAudioFrames ? (100.0f * (float)lateAudioFrames / (float)totalAudioFrames) : 0.0f;
        float opusCpuPct = 0.0f;
#if SONORA_ENABLE_OPUS
        if (curFormat == FMT_OPUS && decoder && playState == PLAYING) {
            SonoraOpusGenerator* og = static_cast<SonoraOpusGenerator*>(decoder);
            uint32_t b = og->lastFrameBudgetUs();
            if (b > 0) opusCpuPct = 100.0f * (float)og->lastFrameDecodeUs() / (float)b;
        }
#endif
        Serial.printf("[PERF] scr=%s key=%s cpu=%luMHz loopMax=%luus frame=%lums underrun=%u late=%u/%u(%.1f%%) opusCpu=%.1f%% clip=%lu lim=%lu heap=%u min=%u maxblk=%u astk=%u istk=%u mstk=%u\n",
                      lastScreenTag, lastKeyTag, (unsigned long)getCpuFrequencyMhz(),
                      (unsigned long)loopMaxUs, (unsigned long)lastFrameRenderMs,
                      (unsigned)underrunCount, (unsigned)lateAudioFrames, (unsigned)totalAudioFrames, latePct, opusCpuPct,
                      (unsigned long)dspClipCount(), (unsigned long)dspLimiterHits(),
                      (unsigned)rtcLog.freeHeap, (unsigned)rtcLog.minFreeHeap,
                      (unsigned)rtcLog.maxBlock, (unsigned)rtcLog.astk, (unsigned)rtcLog.istk, (unsigned)rtcLog.mstk);
        loopMaxUs = 0;
    }

    STALL_MARK("power_idle");
    // Dynamic CPU frequency & idle sleep: save battery when paused/screen-off/lightweight
    // while keeping 80 MHz APB clock intact and ramping to 240 MHz for heavy codecs/UI.
    {
        static uint32_t curCpuMhz = 240;
        bool needDrawOrAnim = needsRedraw || (!screenIsOff && (uiMode == MODE_EQ || uiMode == MODE_SHAKE_TEST ||
                              (uiMode == MODE_SKIN && (playState == PLAYING || skinIsDrive(activeSkin) || skinIsReel(activeSkin) || volPopupUntil || skinPopupUntil || seekIndicatorState))));
        // Keep the clock steady while playing: never drop to 160 MHz mid-FLAC/Opus/DSP when screen turns off.
        uint32_t targetMhz = 160;
        if (playState == PLAYING) {
            if (curFormat == FMT_OPUS || curFormat == FMT_FLAC || bassMode != BASS_OFF || lofiMode != LOFI_OFF ||
                (!screenIsOff && (uiMode == MODE_EQ || (uiMode == MODE_SKIN && (skinIsTerminal(activeSkin) || skinIsStrings(activeSkin)))))) {
                targetMhz = 240;
            }
        } else if (needsRedraw) {
            targetMhz = 240;
        } else if (!needDrawOrAnim) {
            targetMhz = 80;
        }
        if (targetMhz != curCpuMhz) {
            if (setCpuFrequencyMhz(targetMhz)) curCpuMhz = targetMhz;
        }
        loopStall.finish(lastScreenTag, lastKeyTag);
#ifdef SONORA_TEST
        sonoraTestLoopEnd();
#endif
        if (!needsRedraw) {
            if (screenIsOff && playState != PLAYING)      vTaskDelay(pdMS_TO_TICKS(20));
            else if (screenIsOff || !needDrawOrAnim)      vTaskDelay(pdMS_TO_TICKS(8));
            else                                          vTaskDelay(pdMS_TO_TICKS(2));
        }
    }
}