#include "lyrics.h"
#include "skins.h"
#include <SD.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdlib.h>

static const int MAX_LYRIC_LINES = 140;
static const int LYRIC_POOL_SIZE = 5120;
static const size_t MAX_LYRIC_STREAM_BYTES = 32768;

struct LyricLine {
    uint32_t timeMs;
    uint16_t offset;
    uint8_t  len;
};

static LyricLine lines[MAX_LYRIC_LINES];
static char      textPool[LYRIC_POOL_SIZE];
static int       lineCount = 0;
static int       poolUsed  = 0;
static int32_t   lrcOffsetMs = 0;
static bool      timedMode = false;
static int       untimedScroll = 0;

void lyricsClear() {
    lineCount = 0;
    poolUsed  = 0;
    lrcOffsetMs = 0;
    timedMode = false;
    untimedScroll = 0;
}

bool lyricsAvailable() { return lineCount > 0; }
bool lyricsIsTimed()   { return lineCount > 0 && timedMode; }

void lyricsScrollUntimed(int deltaLines) {
    if (lineCount <= 0 || timedMode) return;
    untimedScroll += deltaLines;
    if (untimedScroll < 0) untimedScroll = 0;
    if (untimedScroll >= lineCount) untimedScroll = lineCount - 1;
}

static bool parseTimestamp(const char* p, uint32_t& outMs, const char*& afterBracket) {
    if (*p != '[') return false;
    p++;
    if (!isdigit((unsigned char)*p)) return false;
    uint32_t mins = 0;
    while (isdigit((unsigned char)*p)) { mins = mins * 10 + (*p - '0'); p++; }
    if (*p != ':') return false;
    p++;
    if (!isdigit((unsigned char)*p)) return false;
    uint32_t secs = 0;
    while (isdigit((unsigned char)*p)) { secs = secs * 10 + (*p - '0'); p++; }
    uint32_t ms = 0;
    if (*p == '.' || *p == ':') {
        p++;
        int digits = 0;
        uint32_t frac = 0;
        while (isdigit((unsigned char)*p)) {
            if (digits < 3) { frac = frac * 10 + (*p - '0'); digits++; }
            p++;
        }
        while (digits < 3) { frac *= 10; digits++; }
        ms = frac;
    }
    if (*p != ']') return false;
    afterBracket = p + 1;
    outMs = (mins * 60 + secs) * 1000 + ms;
    return true;
}

static bool isHeaderTag(const char* p) {
    if (p[0] != '[') return false;
    const char* cl = strchr(p + 1, ':');
    const char* rb = strchr(p + 1, ']');
    if (!cl || !rb || cl > rb) return false;
    // Non-numeric before ':' indicates metadata header ([ar:], [ti:], [al:], [by:], [offset:], etc.)
    for (const char* q = p + 1; q < cl; q++) {
        if (!isdigit((unsigned char)*q)) return true;
    }
    return false;
}

static void insertLyricLine(uint32_t timeMs, const char* text, int len, bool sorted) {
    if (lineCount >= MAX_LYRIC_LINES) return;
    if (len <= 0) return;
    if (len > 255) len = 255;
    if (poolUsed + len + 1 > LYRIC_POOL_SIZE) return;

    uint16_t off = (uint16_t)poolUsed;
    memcpy(textPool + off, text, len);
    textPool[off + len] = '\0';
    poolUsed += len + 1;

    int pos = lineCount;
    if (sorted) {
        while (pos > 0 && lines[pos - 1].timeMs > timeMs) {
            lines[pos] = lines[pos - 1];
            pos--;
        }
    }
    lines[pos].timeMs = timeMs;
    lines[pos].offset = off;
    lines[pos].len    = (uint8_t)len;
    lineCount++;
}

static void processLyricTextLine(char* lineBuf, bool& sawAnyTimed) {
    int n = (int)strlen(lineBuf);
    while (n > 0 && (lineBuf[n - 1] == '\r' || lineBuf[n - 1] == ' ' || lineBuf[n - 1] == '\t')) {
        lineBuf[--n] = '\0';
    }
    const char* p = lineBuf;
    if ((uint8_t)p[0] == 0xEF && (uint8_t)p[1] == 0xBB && (uint8_t)p[2] == 0xBF) p += 3;
    while (*p == ' ' || *p == '\t') p++;
    if (!*p) return;

    if (strncasecmp(p, "[offset:", 8) == 0) {
        lrcOffsetMs = (int32_t)strtol(p + 8, nullptr, 10);
        return;
    }
    if (isHeaderTag(p)) return;

    uint32_t stamps[8];
    int stampCount = 0;
    uint32_t tMs = 0;
    const char* nextP = p;
    while (stampCount < 8 && parseTimestamp(p, tMs, nextP)) {
        stamps[stampCount++] = tMs;
        p = nextP;
    }
    while (*p == ' ' || *p == '\t') p++;
    int textLen = (int)strlen(p);
    if (textLen <= 0) return;

    if (stampCount > 0) {
        if (!sawAnyTimed) {
            // Switch from untimed fallback if real timestamps appear
            lyricsClear();
            sawAnyTimed = true;
            timedMode = true;
        }
        for (int i = 0; i < stampCount; i++) {
            int64_t adj = (int64_t)stamps[i] - (int64_t)lrcOffsetMs;
            uint32_t ft = (adj < 0) ? 0 : (uint32_t)adj;
            insertLyricLine(ft, p, textLen, true);
        }
    } else if (!sawAnyTimed) {
        insertLyricLine((uint32_t)lineCount, p, textLen, false);
    }
}

static void parseLyricUtf8Block(const char* data, size_t len) {
    bool sawTimed = false;
    char lineBuf[220];
    size_t lp = 0;
    for (size_t i = 0; i < len && lineCount < MAX_LYRIC_LINES && poolUsed < LYRIC_POOL_SIZE - 4; i++) {
        char ch = data[i];
        if (ch == '\r' || ch == '\n') {
            if (lp > 0) {
                lineBuf[lp] = '\0';
                processLyricTextLine(lineBuf, sawTimed);
                lp = 0;
            }
            if (ch == '\r' && i + 1 < len && data[i + 1] == '\n') i++;
        } else if (lp + 1 < sizeof(lineBuf)) {
            lineBuf[lp++] = ch;
        }
    }
    if (lp > 0) {
        lineBuf[lp] = '\0';
        processLyricTextLine(lineBuf, sawTimed);
    }
}

static void decodeEncodedToUtf8(uint8_t enc, const uint8_t* src, size_t srcLen, char* dst, size_t dstSz, size_t& outLen) {
    outLen = 0;
    if (!src || srcLen == 0 || dstSz < 4) return;
    if (enc == 0) {
        // ISO-8859-1 -> UTF-8
        for (size_t i = 0; i < srcLen && outLen + 3 < dstSz; i++) {
            uint8_t b = src[i];
            if (b < 0x80) dst[outLen++] = (char)b;
            else {
                dst[outLen++] = (char)(0xC0 | (b >> 6));
                dst[outLen++] = (char)(0x80 | (b & 0x3F));
            }
        }
    } else if (enc == 1 || enc == 2) {
        // UTF-16 (enc==1 with BOM, enc==2 UTF-16BE) -> UTF-8
        bool le = (enc == 1);
        size_t i = 0;
        if (enc == 1 && srcLen >= 2) {
            if (src[0] == 0xFF && src[1] == 0xFE) { le = true; i = 2; }
            else if (src[0] == 0xFE && src[1] == 0xFF) { le = false; i = 2; }
        }
        while (i + 1 < srcLen && outLen + 4 < dstSz) {
            uint16_t u = le ? (uint16_t)(src[i] | (src[i + 1] << 8)) : (uint16_t)((src[i] << 8) | src[i + 1]);
            i += 2;
            if (u == 0) break;
            if (u < 0x80) {
                dst[outLen++] = (char)u;
            } else if (u < 0x800) {
                dst[outLen++] = (char)(0xC0 | (u >> 6));
                dst[outLen++] = (char)(0x80 | (u & 0x3F));
            } else {
                dst[outLen++] = (char)(0xE0 | (u >> 12));
                dst[outLen++] = (char)(0x80 | ((u >> 6) & 0x3F));
                dst[outLen++] = (char)(0x80 | (u & 0x3F));
            }
        }
    } else {
        // UTF-8
        size_t cp = srcLen < dstSz - 1 ? srcLen : dstSz - 1;
        memcpy(dst, src, cp);
        outLen = cp;
    }
    dst[outLen] = '\0';
}

static bool tryEmbeddedMp3(File& f) {
    uint8_t hdr[10];
    f.seek(0);
    if (f.read(hdr, 10) != 10 || memcmp(hdr, "ID3", 3) != 0) return false;
    uint8_t ver = hdr[3];
    uint32_t tagSz = ((uint32_t)(hdr[6] & 0x7F) << 21) | ((uint32_t)(hdr[7] & 0x7F) << 14)
                   | ((uint32_t)(hdr[8] & 0x7F) << 7)  | (uint32_t)(hdr[9] & 0x7F);
    if (ver < 3 || ver > 4 || tagSz == 0) return false;
    uint32_t endPos = 10 + tagSz;
    if (hdr[5] & 0x40) {
        uint8_t ext[4];
        if (f.read(ext, 4) != 4) return false;
        uint32_t extSz = (ver == 4)
            ? (((uint32_t)(ext[0] & 0x7F) << 21) | ((uint32_t)(ext[1] & 0x7F) << 14) | ((uint32_t)(ext[2] & 0x7F) << 7) | (ext[3] & 0x7F))
            : (((uint32_t)ext[0] << 24) | ((uint32_t)ext[1] << 16) | ((uint32_t)ext[2] << 8) | ext[3]);
        f.seek(f.position() + extSz);
    }

    char* utf8 = nullptr;
    uint8_t* raw = nullptr;
    bool found = false;
    while (f.position() + 10 <= endPos) {
        uint8_t fh[10];
        if (f.read(fh, 10) != 10) break;
        if (fh[0] == 0) break;
        uint32_t fsz = (ver == 4)
            ? (((uint32_t)(fh[4] & 0x7F) << 21) | ((uint32_t)(fh[5] & 0x7F) << 14) | ((uint32_t)(fh[6] & 0x7F) << 7) | (fh[7] & 0x7F))
            : (((uint32_t)fh[4] << 24) | ((uint32_t)fh[5] << 16) | ((uint32_t)fh[6] << 8) | fh[7]);
        if (fsz == 0) break;
        uint32_t nextFrame = f.position() + fsz;
        bool isSylt = (memcmp(fh, "SYLT", 4) == 0);
        bool isUslt = (memcmp(fh, "USLT", 4) == 0);
        if ((isSylt || isUslt) && fsz > 6 && fsz <= MAX_LYRIC_STREAM_BYTES) {
            raw = (uint8_t*)malloc(fsz);
            if (raw && f.read(raw, fsz) == fsz) {
                uint8_t enc = raw[0];
                if (isUslt) {
                    // Skip 3-byte language + descriptor
                    size_t pos = 4;
                    if (enc == 1 || enc == 2) {
                        while (pos + 1 < fsz && !(raw[pos] == 0 && raw[pos + 1] == 0)) pos += 2;
                        if (pos + 1 < fsz) pos += 2;
                    } else {
                        while (pos < fsz && raw[pos] != 0) pos++;
                        if (pos < fsz) pos++;
                    }
                    if (pos < fsz) {
                        size_t cap = (fsz - pos) * 2 + 16;
                        if (cap > MAX_LYRIC_STREAM_BYTES) cap = MAX_LYRIC_STREAM_BYTES;
                        utf8 = (char*)malloc(cap);
                        if (utf8) {
                            size_t outLen = 0;
                            decodeEncodedToUtf8(enc, raw + pos, fsz - pos, utf8, cap, outLen);
                            parseLyricUtf8Block(utf8, outLen);
                            free(utf8); utf8 = nullptr;
                            found = lyricsAvailable();
                        }
                    }
                } else {
                    // SYLT: enc(1) + lang(3) + tsFmt(1) + contentType(1) + descriptor + [text + 4-byte ts]
                    uint8_t tsFmt = raw[4];
                    size_t pos = 6;
                    if (enc == 1 || enc == 2) {
                        while (pos + 1 < fsz && !(raw[pos] == 0 && raw[pos + 1] == 0)) pos += 2;
                        if (pos + 1 < fsz) pos += 2;
                    } else {
                        while (pos < fsz && raw[pos] != 0) pos++;
                        if (pos < fsz) pos++;
                    }
                    if (tsFmt == 2) {
                        lyricsClear();
                        timedMode = true;
                        char lineTmp[192];
                        while (pos + 5 < fsz && lineCount < MAX_LYRIC_LINES) {
                            size_t tStart = pos;
                            if (enc == 1 || enc == 2) {
                                while (pos + 1 < fsz && !(raw[pos] == 0 && raw[pos + 1] == 0)) pos += 2;
                                size_t tBytes = pos - tStart;
                                if (pos + 1 < fsz) pos += 2;
                                if (pos + 4 > fsz) break;
                                uint32_t ms = ((uint32_t)raw[pos] << 24) | ((uint32_t)raw[pos + 1] << 16) | ((uint32_t)raw[pos + 2] << 8) | raw[pos + 3];
                                pos += 4;
                                size_t outLen = 0;
                                decodeEncodedToUtf8(enc, raw + tStart, tBytes, lineTmp, sizeof(lineTmp), outLen);
                                if (outLen > 0) insertLyricLine(ms, lineTmp, (int)outLen, true);
                            } else {
                                while (pos < fsz && raw[pos] != 0) pos++;
                                size_t tBytes = pos - tStart;
                                if (pos < fsz) pos++;
                                if (pos + 4 > fsz) break;
                                uint32_t ms = ((uint32_t)raw[pos] << 24) | ((uint32_t)raw[pos + 1] << 16) | ((uint32_t)raw[pos + 2] << 8) | raw[pos + 3];
                                pos += 4;
                                size_t outLen = 0;
                                decodeEncodedToUtf8(enc, raw + tStart, tBytes, lineTmp, sizeof(lineTmp), outLen);
                                if (outLen > 0) insertLyricLine(ms, lineTmp, (int)outLen, true);
                            }
                        }
                        found = lyricsAvailable();
                    }
                }
            }
            if (raw) { free(raw); raw = nullptr; }
            if (found) return true;
        }
        f.seek(nextFrame);
        sonoraAudioPump();
    }
    return false;
}

static bool parseVorbisCommentStream(File& f, uint32_t blockSize) {
    uint32_t endPos = f.position() + blockSize;
    uint8_t lenBuf[4];
    if (f.read(lenBuf, 4) != 4) return false;
    uint32_t vlen = (uint32_t)lenBuf[0] | ((uint32_t)lenBuf[1] << 8) | ((uint32_t)lenBuf[2] << 16) | ((uint32_t)lenBuf[3] << 24);
    if (f.position() + vlen + 4 > endPos) return false;
    f.seek(f.position() + vlen);
    if (f.read(lenBuf, 4) != 4) return false;
    uint32_t count = (uint32_t)lenBuf[0] | ((uint32_t)lenBuf[1] << 8) | ((uint32_t)lenBuf[2] << 16) | ((uint32_t)lenBuf[3] << 24);
    if (count > 512) count = 512;
    for (uint32_t i = 0; i < count && f.position() + 4 <= endPos; i++) {
        if (f.read(lenBuf, 4) != 4) break;
        uint32_t clen = (uint32_t)lenBuf[0] | ((uint32_t)lenBuf[1] << 8) | ((uint32_t)lenBuf[2] << 16) | ((uint32_t)lenBuf[3] << 24);
        if (clen == 0 || f.position() + clen > endPos) break;
        if (clen <= MAX_LYRIC_STREAM_BYTES) {
            char key[20] = {};
            size_t kn = clen < 18 ? clen : 18;
            f.read((uint8_t*)key, kn);
            key[kn] = '\0';
            int eqOff = -1;
            if (strncasecmp(key, "SYNCEDLYRICS=", 13) == 0) eqOff = 13;
            else if (strncasecmp(key, "LYRICS=", 7) == 0) eqOff = 7;
            else if (strncasecmp(key, "UNSYNCEDLYRICS=", 15) == 0) eqOff = 15;
            if (eqOff > 0) {
                uint32_t vbytes = clen - (uint32_t)eqOff;
                f.seek(f.position() - kn + eqOff);
                char* buf = (char*)malloc(vbytes + 1);
                if (buf && f.read((uint8_t*)buf, vbytes) == vbytes) {
                    buf[vbytes] = '\0';
                    parseLyricUtf8Block(buf, vbytes);
                    free(buf);
                    if (lyricsAvailable()) return true;
                } else if (buf) {
                    free(buf);
                }
            } else {
                f.seek(f.position() + (clen - kn));
            }
        } else {
            f.seek(f.position() + clen);
        }
        sonoraAudioPump();
    }
    return false;
}

static bool tryEmbeddedFlac(File& f) {
    uint8_t sig[4];
    f.seek(0);
    if (f.read(sig, 4) != 4 || memcmp(sig, "fLaC", 4) != 0) return false;
    bool last = false;
    while (!last && f.available()) {
        uint8_t bh[4];
        if (f.read(bh, 4) != 4) break;
        last = (bh[0] & 0x80) != 0;
        uint8_t type = bh[0] & 0x7F;
        uint32_t sz = ((uint32_t)bh[1] << 16) | ((uint32_t)bh[2] << 8) | bh[3];
        uint32_t nextPos = f.position() + sz;
        if (type == 4) {
            if (parseVorbisCommentStream(f, sz)) return true;
        }
        f.seek(nextPos);
        sonoraAudioPump();
    }
    return false;
}

static bool tryEmbeddedOpus(File& f) {
    f.seek(0);
    for (int page = 0; page < 4 && f.available(); page++) {
        uint8_t oh[27];
        if (f.read(oh, 27) != 27 || memcmp(oh, "OggS", 4) != 0) return false;
        uint8_t nseg = oh[26];
        uint32_t bodySz = 0;
        for (int i = 0; i < nseg; i++) {
            int seg = f.read();
            if (seg < 0) return false;
            bodySz += (uint32_t)seg;
        }
        uint32_t bodyStart = f.position();
        if (bodySz >= 16 && bodySz <= MAX_LYRIC_STREAM_BYTES) {
            uint8_t head[8];
            f.read(head, 8);
            if (memcmp(head, "OpusTags", 8) == 0) {
                if (parseVorbisCommentStream(f, bodySz - 8)) return true;
            }
        }
        f.seek(bodyStart + bodySz);
        sonoraAudioPump();
    }
    return false;
}

static bool tryEmbeddedM4a(File& f) {
    uint8_t h[8];
    f.seek(0);
    if (f.read(h, 8) != 8 || memcmp(h + 4, "ftyp", 4) != 0) return false;
    uint32_t fileSz = f.size();
    uint32_t scanLim = fileSz < 131072 ? fileSz : 131072;
    uint8_t buf[512];
    f.seek(0);
    while (f.position() + 16 < scanLim) {
        uint32_t pos = f.position();
        size_t n = f.read(buf, sizeof(buf));
        if (n < 16) break;
        for (size_t i = 0; i + 16 <= n; i++) {
            if (buf[i] == 0xA9 && buf[i + 1] == 'l' && buf[i + 2] == 'y' && buf[i + 3] == 'r') {
                // Seek to data atom inside ©lyr
                uint32_t at = pos + i + 4;
                f.seek(at);
                uint8_t dh[16];
                if (f.read(dh, 16) == 16 && memcmp(dh + 4, "data", 4) == 0) {
                    uint32_t dsz = ((uint32_t)dh[0] << 24) | ((uint32_t)dh[1] << 16) | ((uint32_t)dh[2] << 8) | dh[3];
                    if (dsz > 16 && dsz - 16 <= MAX_LYRIC_STREAM_BYTES) {
                        uint32_t txtLen = dsz - 16;
                        char* tb = (char*)malloc(txtLen + 1);
                        if (tb && f.read((uint8_t*)tb, txtLen) == txtLen) {
                            tb[txtLen] = '\0';
                            parseLyricUtf8Block(tb, txtLen);
                            free(tb);
                            if (lyricsAvailable()) return true;
                        } else if (tb) {
                            free(tb);
                        }
                    }
                }
            }
        }
        if (pos + n >= scanLim) break;
        f.seek(pos + n - 16);
        sonoraAudioPump();
    }
    return false;
}

static bool loadLrcFileStream(const char* path) {
    File f = SD.open(path, FILE_READ);
    if (!f || f.isDirectory()) { if (f) f.close(); return false; }
    bool sawTimed = false;
    char lineBuf[220];
    size_t bytesRead = 0;
    int lineIdx = 0;
    while (f.available() && bytesRead < MAX_LYRIC_STREAM_BYTES && lineCount < MAX_LYRIC_LINES && poolUsed < LYRIC_POOL_SIZE - 4) {
        int n = f.readBytesUntil('\n', lineBuf, sizeof(lineBuf) - 1);
        if (n < 0) break;
        bytesRead += (size_t)n + 1;
        lineBuf[n] = '\0';
        processLyricTextLine(lineBuf, sawTimed);
        if ((++lineIdx & 7) == 0) sonoraAudioPump();
    }
    f.close();
    sonoraAudioPump();
    return lyricsAvailable();
}

static bool findCaseInsensitiveMatch(const char* dirPath, const char* targetName, char* outPath, size_t outSz) {
    File dir = SD.open(dirPath && dirPath[0] ? dirPath : "/");
    if (!dir || !dir.isDirectory()) { if (dir) dir.close(); return false; }
    File e = dir.openNextFile();
    while (e) {
        if (!e.isDirectory()) {
            const char* en = e.name();
            const char* bn = strrchr(en, '/');
            bn = bn ? (bn + 1) : en;
            if (strcasecmp(bn, targetName) == 0) {
                if (strcmp(dirPath, "/") == 0) snprintf(outPath, outSz, "/%s", bn);
                else snprintf(outPath, outSz, "%s/%s", dirPath, bn);
                e.close();
                dir.close();
                return true;
            }
        }
        e.close();
        e = dir.openNextFile();
    }
    dir.close();
    return false;
}

void lyricsLoadForTrack(const char* audioPath) {
    lyricsClear();
    if (!audioPath || !audioPath[0]) {
        Serial.println("[LYRICS] empty track path");
        return;
    }

    // 1. Try embedded lyrics
    File af = SD.open(audioPath, FILE_READ);
    if (!af || af.isDirectory()) {
        if (af) af.close();
        Serial.printf("[LYRICS] reason=file_not_found path=%s\n", audioPath);
        return;
    }
    const char* ext = strrchr(audioPath, '.');
    bool embeddedOk = false;
    const char* srcTag = "none";
    if (ext && strcasecmp(ext, ".mp3") == 0)       { embeddedOk = tryEmbeddedMp3(af);  srcTag = "embedded_mp3"; }
    else if (ext && strcasecmp(ext, ".flac") == 0) { embeddedOk = tryEmbeddedFlac(af); srcTag = "embedded_flac"; }
    else if (ext && strcasecmp(ext, ".opus") == 0) { embeddedOk = tryEmbeddedOpus(af); srcTag = "embedded_opus"; }
    else if (ext && (strcasecmp(ext, ".aac") == 0 || strcasecmp(ext, ".m4a") == 0)) { embeddedOk = tryEmbeddedM4a(af); srcTag = "embedded_m4a"; }
    af.close();

    if (embeddedOk) {
        Serial.printf("[LYRICS] found=%s timed=%d lines=%d\n", srcTag, timedMode ? 1 : 0, lineCount);
        return;
    }

    // 2. External .lrc / .txt (exact, song.ext.lrc, case-insensitive, Lyrics/ folders)
    char dir[192] = "/";
    const char* slash = strrchr(audioPath, '/');
    const char* base = slash ? (slash + 1) : audioPath;
    if (slash && slash > audioPath) {
        size_t dl = (size_t)(slash - audioPath);
        if (dl >= sizeof(dir)) dl = sizeof(dir) - 1;
        memcpy(dir, audioPath, dl);
        dir[dl] = '\0';
    }
    char stem[128];
    strncpy(stem, base, sizeof(stem) - 1);
    stem[sizeof(stem) - 1] = '\0';
    char* dot = strrchr(stem, '.');
    if (dot) *dot = '\0';

    char candNames[3][140];
    snprintf(candNames[0], sizeof(candNames[0]), "%s.lrc", stem);
    snprintf(candNames[1], sizeof(candNames[1]), "%s.lrc", base);
    snprintf(candNames[2], sizeof(candNames[2]), "%s.txt", stem);

    char searchDirs[3][210];
    snprintf(searchDirs[0], sizeof(searchDirs[0]), "%s", dir);
    if (strcmp(dir, "/") == 0) snprintf(searchDirs[1], sizeof(searchDirs[1]), "/Lyrics");
    else snprintf(searchDirs[1], sizeof(searchDirs[1]), "%s/Lyrics", dir);
    snprintf(searchDirs[2], sizeof(searchDirs[2]), "/Lyrics");

    char matchPath[256];
    for (int dIdx = 0; dIdx < 3; dIdx++) {
        // FatFs on ESP32 SD is case-insensitive; avoid walking the whole music directory on every track!
        if (dIdx > 0 && !SD.exists(searchDirs[dIdx])) continue;
        for (int cIdx = 0; cIdx < 3; cIdx++) {
            if (strcmp(searchDirs[dIdx], "/") == 0) snprintf(matchPath, sizeof(matchPath), "/%s", candNames[cIdx]);
            else snprintf(matchPath, sizeof(matchPath), "%s/%s", searchDirs[dIdx], candNames[cIdx]);
            if (SD.exists(matchPath) && loadLrcFileStream(matchPath)) {
                Serial.printf("[LYRICS] found=%s timed=%d lines=%d\n", matchPath, timedMode ? 1 : 0, lineCount);
                return;
            }
        }
    }

    Serial.printf("[LYRICS] reason=file_not_found track=%s\n", audioPath);
}

static int wrapAndDraw(M5Canvas* c, const char* txt, int x, int y, int maxW, int lineH, int maxLines, uint16_t col) {
    if (!txt || !txt[0]) return 0;
    c->setTextColor(col);
    c->setTextDatum(top_left);
    int drawn = 0;
    const char* p = txt;
    char seg[128];
    while (*p && drawn < maxLines) {
        int len = (int)strlen(p);
        int take = len < (int)sizeof(seg) - 1 ? len : (int)sizeof(seg) - 1;
        while (take > 0 && (((uint8_t)p[take] & 0xC0) == 0x80)) take--;
        memcpy(seg, p, take);
        seg[take] = '\0';
        while (take > 1 && c->textWidth(seg) > maxW) {
            take--;
            while (take > 0 && (((uint8_t)seg[take] & 0xC0) == 0x80)) take--;
            seg[take] = '\0';
        }
        if (p[take] != '\0' && take > 1) {
            int sp = take;
            while (sp > 1 && seg[sp - 1] != ' ') sp--;
            if (sp > 1) { take = sp; seg[take] = '\0'; }
        }
        c->drawString(seg, x, y + drawn * lineH);
        drawn++;
        p += take;
        while (*p == ' ') p++;
    }
    return drawn;
}

bool lyricsDraw(LovyanGFX* d, const char* title, uint32_t elapsedMs, uint8_t lofi, uint8_t bass, const char* popupMsg) {
    M5Canvas* c = skinCanvas(d);
    if (!c) return false;

    const int W = 240, H = 135;
    const int HDR_H = 20;
    sonoraAudioPump();

    c->fillScreen(skinRgb(12, 8, 24));
    c->fillRect(0, 0, W, HDR_H, skinRgb(20, 12, 42));
    c->drawFastHLine(0, HDR_H, W, skinRgb(0, 229, 255));

    // Song title at top
    c->setFont(&fonts::lgfxJapanGothic_16);
    c->setTextDatum(top_left);
    c->setTextColor(skinRgb(255, 255, 255));
    int badgeW = (lofi > 0 ? 20 : 0) + (bass > 0 ? 20 : 0);
    int titleMaxW = W - 8 - badgeW;
    char ti[128];
    strncpy(ti, (title && title[0]) ? title : "SONORA", sizeof(ti) - 1);
    ti[sizeof(ti) - 1] = '\0';
    skinTrimUtf8(c, ti, titleMaxW, false);
    c->drawString(ti, 4, 2);

    int bx = W - 4;
    if (lofi > 0) {
        char lb[4]; snprintf(lb, sizeof lb, "L%d", (int)lofi);
        bx -= 18;
        c->fillRoundRect(bx, 4, 18, 11, 2, skinRgb(255, 43, 214));
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(255, 255, 255));
        c->drawString(lb, bx + 9, 9);
        bx -= 2;
    }
    if (bass > 0) {
        char bb[4]; snprintf(bb, sizeof bb, "B%d", (int)bass);
        bx -= 18;
        c->fillRoundRect(bx, 4, 18, 11, 2, skinRgb(0, 229, 255));
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(10, 14, 30));
        c->drawString(bb, bx + 9, 9);
    }

    if (lineCount == 0) {
        c->setFont(&fonts::Font2);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(150, 140, 180));
        c->drawString("No lyrics", W / 2, HDR_H + (H - HDR_H) / 2 - 4);
    } else if (!timedMode) {
        // Untimed plain-text lyrics: scrollable page with Up/Down
        const int padX = 6, maxW = W - padX * 2;
        int y = HDR_H + 5;
        c->setFont(&fonts::lgfxJapanGothic_16);
        for (int i = untimedScroll; i < lineCount && y < H - 14; i++) {
            int n = wrapAndDraw(c, textPool + lines[i].offset, padX, y, maxW, 16, 2, skinRgb(220, 225, 255));
            y += n * 16 + 2;
        }
    } else {
        int cur = 0;
        for (int i = 0; i < lineCount; i++) {
            if (lines[i].timeMs <= elapsedMs) cur = i;
            else break;
        }
        const int padX = 6, maxW = W - padX * 2;
        int y = HDR_H + 4;
        c->setFont(&fonts::lgfxJapanGothic_16);
        if (cur > 0) {
            int n = wrapAndDraw(c, textPool + lines[cur - 1].offset, padX, y, maxW, 16, 2, skinRgb(105, 100, 135));
            y += n * 16 + 3;
        } else {
            y += 18;
        }
        int cn = wrapAndDraw(c, textPool + lines[cur].offset, padX, y, maxW, 16, 3, skinRgb(0, 229, 255));
        y += cn * 16 + 3;
        if (cur + 1 < lineCount && y < H - 14) {
            wrapAndDraw(c, textPool + lines[cur + 1].offset, padX, y, maxW, 16, 2, skinRgb(105, 100, 135));
        }
    }

    if (popupMsg && popupMsg[0]) {
        c->fillRoundRect(40, 52, 160, 24, 5, skinRgb(10, 4, 22));
        c->drawRoundRect(40, 52, 160, 24, 5, skinRgb(255, 43, 214));
        c->setFont(&fonts::Font0);
        c->setTextDatum(middle_center);
        c->setTextColor(skinRgb(255, 255, 255));
        c->drawString(popupMsg, W / 2, 64);
    }

    skinSetReveal(240);
    skinPush(d);
    return true;
}
