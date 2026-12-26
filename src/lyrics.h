#pragma once
#include <M5Cardputer.h>
#include <stdint.h>

// Load lyrics for audioPath (embedded tags first, then .lrc/.txt in same folder or Lyrics/).
// Safe to call once per song; streams with bounded memory and yields to audio.
void lyricsLoadForTrack(const char* audioPath);
void lyricsClear();
bool lyricsAvailable();
bool lyricsIsTimed();
void lyricsScrollUntimed(int deltaLines);

// Draw the lyrics screen into the shared skinCanvas and push it.
bool lyricsDraw(LovyanGFX* display, const char* title, uint32_t elapsedMs, uint8_t lofi, uint8_t bass, const char* popupMsg);
