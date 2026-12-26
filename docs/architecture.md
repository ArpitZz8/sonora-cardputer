# SONORA Code Architecture

## Core (`src/main.cpp`)
- **Audio Task (`audioTaskFn`):** Runs on a dedicated FreeRTOS task, feeding `AudioGenerator*` (`MP3`, `SonoraFlacGenerator`, `WAV`, `AAC`, `SonoraOpusGenerator`) through `BufferedAudioFileSourceSD` (read-ahead buffer with `sonoraSdLock()`) into `AudioOutputM5Speaker`.
- **UI & Input (`loop()`):** Handles Cardputer keyboard matrix (`src/keymap.h`), G0 (`BtnA`) multi-click/hold, optional BMI270 shake detection (`src/shake_skip.h`), screen timeout, deferred metadata/lyrics/art loading (`postTrackStage`), and rendering via `M5GFX`.
- **USB Serial Commands:** Accepts `play`, `next`, `prev`, `seek`, `mode`, `bass`, `lofi`, `preset`, `theme`, `screen`, and `status` over USB CDC serial.

## DSP (`src/dsp.h`, `src/dsp.cpp`)
- Pure C++ (no Arduino dependencies; tested on host via `test/host/test_dsp.cpp`).
- Signal chain: ReplayGain -> Lo-Fi (`0..3`) -> 10-Band Peaking EQ (`-12..+12 dB`) -> Bass Low-Shelf (`0..5`, separate headphone/speaker tuning) -> Speaker Protection HPF (`150 Hz`) -> Combined-peak Headroom -> Soft Limiter -> TPDF Dither.

## Themes (`src/skins.h`, `src/skins_common.cpp`, `src/skin_*.cpp`)
- All 8 themes share a single 240x135 8-bit RGB332 off-screen sprite (`skinCanvas()`, ~32 KB) to avoid heap fragmentation:
  - `skin_player.cpp` (Player)
  - `skin_terminal.cpp` (Terminal)
  - `skin_drive.cpp` (Drive)
  - `skin_train.cpp` (Train)
  - `skin_tape.cpp` (Tape deck)
  - `skin_scope.cpp` (Waveform)
  - `skin_strings.cpp` (Strings)
  - `skin_reel.cpp` (Reel)

## Supporting Modules
- `src/eq_screen.cpp` — 10-band live EQ UI with Goertzel levels & Custom 1–3 slots
- `src/lyrics.cpp` — Streaming `.lrc` & embedded ID3/Vorbis lyrics parser and renderer
- `src/opus_gen.h` — Fixed-point `libopus` / `opusfile` decoder with seeking & OpusTags
- `src/stats.h` — Atomic SD-backed listening statistics
- `src/self_test.cpp` — First-run hardware & audio self-test
- `src/test_harness.h` — Automated `env:sonora-test` harness
