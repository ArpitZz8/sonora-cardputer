#pragma once
#include <stdint.h>
#include <stdio.h>

enum KeyGroup : uint8_t {
    GRP_PLAYBACK = 0,
    GRP_SOUND    = 1,
    GRP_SCREENS  = 2,
    GRP_LIBRARY  = 3,
    GRP_COUNT    = 4
};

// Screen scope bitmask for conflict detection
static const uint16_t SC_PLAYER   = 1 << 0;
static const uint16_t SC_SKIN     = 1 << 1;
static const uint16_t SC_LYRICS   = 1 << 2;
static const uint16_t SC_BROWSER  = 1 << 3;
static const uint16_t SC_EQ       = 1 << 4;
static const uint16_t SC_SETTINGS = 1 << 5;
static const uint16_t SC_FAVS     = 1 << 6;
static const uint16_t SC_PLAYBACK = SC_SKIN | SC_LYRICS;
static const uint16_t SC_ANY_NON_EDIT = SC_PLAYBACK | SC_BROWSER | SC_EQ | SC_FAVS;
static const uint16_t SC_ALL      = 0x7FFF;

enum ActionId : uint8_t {
    ACT_PLAY_PAUSE = 0,
    ACT_PREV_TRACK,
    ACT_NEXT_TRACK,
    ACT_VOL_DN,
    ACT_VOL_UP,
    ACT_REPEAT,
    ACT_AB_REPEAT,
    ACT_SLEEP,
    ACT_EQ,
    ACT_PRESET,
    ACT_LOFI,
    ACT_BASS,
    ACT_ANIM,
    ACT_LYRICS,
    ACT_BROWSER_PLAYER,
    ACT_SETTINGS,
    ACT_SCREEN_TOGGLE,
    ACT_SEARCH,
    ACT_FAV_TOGGLE,
    ACT_FAV_LIST,
    ACT_QUEUE_ADD,
    ACT_QUEUE_VIEW,
    ACT_SET_MUSIC_FOLDER,
    ACT_COUNT
};

struct KeyBinding {
    ActionId    id;
    const char* name;
    KeyGroup    group;
    char        defaultKey;
    char        currentKey;
    uint16_t    scopeMask;
};

static KeyBinding KEYMAP[ACT_COUNT] = {
    { ACT_PLAY_PAUSE,       "Play / Pause",     GRP_PLAYBACK, ' ',  ' ',  SC_PLAYBACK },
    { ACT_PREV_TRACK,       "Previous song",    GRP_PLAYBACK, '1',  '1',  SC_ANY_NON_EDIT },
    { ACT_NEXT_TRACK,       "Next song",        GRP_PLAYBACK, '0',  '0',  SC_ANY_NON_EDIT },
    { ACT_VOL_DN,           "Volume down",      GRP_PLAYBACK, '-',  '-',  SC_ALL },
    { ACT_VOL_UP,           "Volume up",        GRP_PLAYBACK, '=',  '=',  SC_ALL },
    { ACT_REPEAT,           "Play mode",        GRP_PLAYBACK, 'q',  'q',  SC_ANY_NON_EDIT },
    { ACT_AB_REPEAT,        "A-B repeat",       GRP_PLAYBACK, 'r',  'r',  SC_PLAYBACK },
    { ACT_SLEEP,            "Sleep timer",      GRP_PLAYBACK, 'i',  'i',  SC_ANY_NON_EDIT },
    { ACT_EQ,               "Equalizer",        GRP_SOUND,    '2',  '2',  SC_ANY_NON_EDIT },
    { ACT_PRESET,           "Next EQ preset",   GRP_SOUND,    'w',  'w',  SC_PLAYBACK | SC_EQ },
    { ACT_LOFI,             "Lo-Fi: Off/1/2/3", GRP_SOUND,    'e',  'e',  SC_ANY_NON_EDIT },
    { ACT_BASS,             "Bass: Off/1/2/3",  GRP_SOUND,    '3',  '3',  SC_ANY_NON_EDIT },
    { ACT_ANIM,             "Cycle anims",      GRP_SCREENS,  'a',  'a',  SC_PLAYBACK },
    { ACT_LYRICS,           "Lyrics on/off",    GRP_SCREENS,  '4',  '4',  SC_PLAYBACK },
    { ACT_BROWSER_PLAYER,   "File list",        GRP_SCREENS,  '6',  '6',  SC_ANY_NON_EDIT },
    { ACT_SETTINGS,         "Settings",         GRP_SCREENS,  '9',  '9',  SC_ALL },
    { ACT_SCREEN_TOGGLE,    "Screen On / 10s",  GRP_SCREENS,  '8',  '8',  SC_ANY_NON_EDIT },
    { ACT_SEARCH,           "Search songs",     GRP_LIBRARY,  'y',  'y',  SC_ANY_NON_EDIT },
    { ACT_FAV_TOGGLE,       "Fav add/remove",   GRP_LIBRARY,  'u',  'u',  SC_ANY_NON_EDIT },
    { ACT_FAV_LIST,         "Favourites list",  GRP_SCREENS,  '7',  '7',  SC_ANY_NON_EDIT },
    { ACT_QUEUE_ADD,        "Play next (add)",  GRP_LIBRARY,  't',  't',  SC_ANY_NON_EDIT },
    { ACT_QUEUE_VIEW,       "Queue screen",     GRP_SCREENS,  '5',  '5',  SC_ANY_NON_EDIT },
    { ACT_SET_MUSIC_FOLDER, "Set music folder", GRP_LIBRARY,  'o',  'o',  SC_BROWSER },
};

inline char keyFor(ActionId id) {
    return KEYMAP[id].currentKey;
}

inline const char* groupTitle(KeyGroup g) {
    switch (g) {
        case GRP_PLAYBACK: return "Playback";
        case GRP_SOUND:    return "Sound";
        case GRP_SCREENS:  return "Screens";
        default:           return "Library";
    }
}

inline void formatKeyName(char k, char* out, size_t n) {
    if (k == ' ')       snprintf(out, n, "SPC");
    else if (k == '\t') snprintf(out, n, "TAB");
    else if (k >= 'a' && k <= 'z') snprintf(out, n, "%c", (char)(k - 32));
    else                snprintf(out, n, "%c", k);
}

inline bool isReservedNavKey(char k) {
    return k == '`' || k == '\r' || k == '\n' || k == ';' || k == '.' || k == ',' || k == '/' || k == '\0';
}

inline void resetKeyMapDefaults() {
    for (int i = 0; i < ACT_COUNT; i++) KEYMAP[i].currentKey = KEYMAP[i].defaultKey;
}

inline int findKeyConflict(ActionId target, char candidate) {
    uint16_t mask = KEYMAP[target].scopeMask;
    for (int i = 0; i < ACT_COUNT; i++) {
        if (i == (int)target) continue;
        if (KEYMAP[i].currentKey == candidate && (KEYMAP[i].scopeMask & mask) != 0) return i;
    }
    return -1;
}
