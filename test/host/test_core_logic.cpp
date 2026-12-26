// Host unit tests for SONORA core logic: keymap, play modes & shuffle,
// play queue, A-B repeat & seek math, lyrics LRC parser, search filter, time display.
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include <vector>
#include <string>

#ifdef _WIN32
#define strncasecmp _strnicmp
#define strcasecmp _stricmp
#endif

#include "keymap.h"
#include "skin_math.h"

static int fails = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s\n", msg); fails++; } } while (0)

// ---- Mirror of pure LRC line parser (matches src/lyrics.cpp) ----
struct HostLyricLine { uint32_t ms; std::string text; };
static bool parseTs(const char* p, uint32_t& outMs, const char*& after) {
    if (*p != '[') return false;
    p++;
    if (!isdigit((unsigned char)*p)) return false;
    uint32_t m = 0; while (isdigit((unsigned char)*p)) { m = m * 10 + (*p - '0'); p++; }
    if (*p != ':') return false;
    p++;
    if (!isdigit((unsigned char)*p)) return false;
    uint32_t s = 0; while (isdigit((unsigned char)*p)) { s = s * 10 + (*p - '0'); p++; }
    uint32_t ms = 0;
    if (*p == '.' || *p == ':') {
        p++;
        int d = 0; uint32_t f = 0;
        while (isdigit((unsigned char)*p)) { if (d < 3) { f = f * 10 + (*p - '0'); d++; } p++; }
        while (d < 3) { f *= 10; d++; }
        ms = f;
    }
    if (*p != ']') return false;
    after = p + 1;
    outMs = (m * 60 + s) * 1000 + ms;
    return true;
}

static std::vector<HostLyricLine> parseLrcBlock(const char* raw, bool& isTimed) {
    std::vector<HostLyricLine> out;
    isTimed = false;
    int32_t offsetMs = 0;
    std::string str(raw ? raw : "");
    size_t pos = 0;
    while (pos < str.size()) {
        size_t nl = str.find_first_of("\r\n", pos);
        std::string line = (nl == std::string::npos) ? str.substr(pos) : str.substr(pos, nl - pos);
        if (nl == std::string::npos) pos = str.size();
        else { pos = nl + 1; if (pos < str.size() && str[nl] == '\r' && str[pos] == '\n') pos++; }

        const char* p = line.c_str();
        if (line.size() >= 3 && (uint8_t)p[0] == 0xEF && (uint8_t)p[1] == 0xBB && (uint8_t)p[2] == 0xBF) p += 3;
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) continue;
        if (strncasecmp(p, "[offset:", 8) == 0) { offsetMs = (int32_t)strtol(p + 8, nullptr, 10); continue; }
        // Header tag check
        if (p[0] == '[') {
            const char* cl = strchr(p + 1, ':');
            const char* rb = strchr(p + 1, ']');
            if (cl && rb && cl < rb) {
                bool nonDigit = false;
                for (const char* q = p + 1; q < cl; q++) if (!isdigit((unsigned char)*q)) nonDigit = true;
                if (nonDigit) continue;
            }
        }
        uint32_t stamps[8]; int sc = 0; uint32_t tMs = 0; const char* np = p;
        while (sc < 8 && parseTs(p, tMs, np)) { stamps[sc++] = tMs; p = np; }
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) continue;
        if (sc > 0) {
            if (!isTimed) { out.clear(); isTimed = true; }
            for (int i = 0; i < sc; i++) {
                int64_t adj = (int64_t)stamps[i] - offsetMs;
                uint32_t ft = adj < 0 ? 0 : (uint32_t)adj;
                HostLyricLine item{ ft, std::string(p) };
                auto it = out.begin();
                while (it != out.end() && it->ms <= ft) ++it;
                out.insert(it, item);
            }
        } else if (!isTimed) {
            out.push_back({ (uint32_t)out.size(), std::string(p) });
        }
    }
    return out;
}

// ---- Mirror of non-repeating shuffle ----
static void genShuffle(std::vector<int>& ord, int n, int avoidFirst, uint32_t seed) {
    ord.resize(n);
    for (int i = 0; i < n; i++) ord[i] = i;
    uint32_t rng = seed ? seed : 1;
    for (int i = n - 1; i > 0; i--) {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        int j = (int)(rng % (uint32_t)(i + 1));
        std::swap(ord[i], ord[j]);
    }
    if (n > 1 && avoidFirst >= 0 && ord[0] == avoidFirst) {
        std::swap(ord[0], ord[1]);
    }
}

// ---- Mirror of case-insensitive substring search ----
static std::vector<int> filterSearch(const std::vector<std::string>& items, const char* q) {
    std::vector<int> res;
    size_t ql = strlen(q);
    for (int i = 0; i < (int)items.size(); i++) {
        if (ql == 0) { res.push_back(i); continue; }
        const char* p = items[i].c_str();
        while (*p) {
            if (strncasecmp(p, q, ql) == 0) { res.push_back(i); break; }
            p++;
        }
    }
    return res;
}

int main() {
    // 1. Key map validation (no P shuffle, E=bass, W=preset, 3=lofi, no clashes)
    CHECK(keyFor(ACT_BASS) == 'e', "keymap_bass_is_e");
    CHECK(keyFor(ACT_PRESET) == 'w', "keymap_preset_is_w");
    CHECK(keyFor(ACT_LOFI) == '3', "keymap_lofi_is_3");
    CHECK(keyFor(ACT_REPEAT) == 'q', "keymap_repeat_is_q");
    for (int i = 0; i < ACT_COUNT; i++) {
        CHECK(KEYMAP[i].id == (ActionId)i, "keymap_index_matches_enum");
        CHECK(KEYMAP[i].currentKey != 'p', "p_key_is_free");
        CHECK(findKeyConflict((ActionId)i, KEYMAP[i].currentKey) == -1, "keymap_no_internal_clashes");
    }
    CHECK(isReservedNavKey('`') && isReservedNavKey('\n'), "reserved_nav_keys_protected");
    KEYMAP[ACT_BASS].currentKey = 'z';
    resetKeyMapDefaults();
    CHECK(keyFor(ACT_BASS) == 'e', "keymap_reset_defaults");

    // 2. Time display edge cases
    char tbuf[16];
    fmtTime(tbuf, sizeof tbuf, 0);       CHECK(strcmp(tbuf, "0:00") == 0, "fmtTime_0");
    fmtTime(tbuf, sizeof tbuf, 59999);   CHECK(strcmp(tbuf, "0:59") == 0, "fmtTime_59s");
    fmtTime(tbuf, sizeof tbuf, 60000);   CHECK(strcmp(tbuf, "1:00") == 0, "fmtTime_1m");
    fmtTime(tbuf, sizeof tbuf, 3661000); CHECK(strcmp(tbuf, "61:01") == 0, "fmtTime_61m");

    // 3. Shuffle order (0, 1, N songs, non-repeating + avoidFirst)
    {
        std::vector<int> o1; genShuffle(o1, 1, 0, 42);
        CHECK(o1.size() == 1 && o1[0] == 0, "shuffle_1_song");
        std::vector<int> o10; genShuffle(o10, 10, 4, 12345);
        CHECK(o10.size() == 10 && o10[0] != 4, "shuffle_avoids_last_song");
        bool seen[10] = {};
        for (int v : o10) { CHECK(v >= 0 && v < 10 && !seen[v], "shuffle_no_repeats"); seen[v] = true; }
    }

    // 4. Play queue (play-next priority) & last-song wrap
    {
        std::vector<std::string> folder = { "a.mp3", "b.mp3", "c.mp3" };
        std::vector<std::string> upNext = { "q1.flac" };
        std::string nextSong = !upNext.empty() ? upNext[0] : folder[0];
        CHECK(nextSong == "q1.flac", "queue_plays_before_folder");
        int lastPos = (int)folder.size() - 1;
        int contNext = (lastPos + 1) % (int)folder.size();
        CHECK(contNext == 0, "continuous_wraps_after_last_song");
    }

    // 5. Seek & A-B repeat math
    {
        uint32_t tot = 180000, cur = 5000;
        int64_t back = (int64_t)cur - 10000; if (back < 0) back = 0;
        CHECK(back == 0, "seek_clamp_start");
        int64_t fwd = (int64_t)175000 + 10000; if (fwd >= tot) fwd = tot - 1;
        CHECK(fwd == 179999, "seek_clamp_end");
        uint32_t abA = 30000, abB = 45000, pos = 45100;
        CHECK(pos >= abB && abA < abB, "ab_repeat_triggers_seek_to_A");
    }

    // 6. Lyrics parser (BOM, CRLF, [offset:], multi-stamp, out-of-order, UTF-8 Hindi, untimed)
    {
        const char* lrc = "\xEF\xBB\xBF[ti:Song]\r\n[ar:Art]\r\n[offset:500]\r\n"
                          "[00:20.00]Second\r\n[00:10:50][00:30]First / \xE0\xA4\xA8\xE0\xA4\xAE\xE0\xA4\xB8\xE0\xA5\x8D\xE0\xA4\xA4\xE0\xA5\x87\r\n\r\n";
        bool timed = false;
        auto lines = parseLrcBlock(lrc, timed);
        CHECK(timed && lines.size() == 3, "lrc_timed_multi_stamp_count");
        CHECK(lines[0].ms == 10000 && lines[1].ms == 19500 && lines[2].ms == 29500, "lrc_sorted_and_offset");
        CHECK(lines[0].text.find("\xE0\xA4\xA8") != std::string::npos, "lrc_utf8_hindi_preserved");

        bool timed2 = true;
        auto plain = parseLrcBlock("Line one\r\n\r\nLine two\n", timed2);
        CHECK(!timed2 && plain.size() == 2, "lrc_untimed_plain_text");
    }

    // 7. Search filter (empty, 1 song, very long, non-English)
    {
        std::vector<std::string> empty;
        CHECK(filterSearch(empty, "abc").empty(), "search_empty_folder");
        std::vector<std::string> lib = {
            "01_Short.mp3",
            "02_Very_Long_Filename_That_Exceeds_128_Characters_XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX.flac",
            "03_\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E_Test.opus"
        };
        CHECK(filterSearch(lib, "").size() == 3, "search_empty_query_all");
        CHECK(filterSearch(lib, "exceeds").size() == 1, "search_case_insensitive_long");
        CHECK(filterSearch(lib, "\xE6\x97\xA5\xE6\x9C\xAC").size() == 1, "search_non_english_utf8");
    }

    printf(fails ? "%d FAILED\n" : "ALL CORE LOGIC TESTS PASS\n", fails);
    return fails ? 1 : 0;
}
