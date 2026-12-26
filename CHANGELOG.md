# Changelog

## Unreleased
- Added **Strings** theme (theme 7; **Reel** moved to theme 8): 10 horizontal plucked strings driven by 10-band Goertzel energy and EQ boost markers.
- Expanded Bass control to 5 levels + Off (`0 Off` .. `5 Deep`), independent of EQ preset.
- Kept Lo-Fi (`0..3`) and Bass (`0..5`) independent when switching EQ presets (including `Custom 1–3`).
- Fixed screen-off CPU frequency drop (`240 MHz` maintained during FLAC/Opus/DSP playback).
- Fixed `trackEndedFlag` auto-advance in `loop()` for continuous play modes and added `Folder` mode (`mode 4`).
- Added sample-accurate FLAC seeking (`SonoraFlacGenerator::seekToMs`), ID3v2/cover-art offset skipping for MP3 seek, and `AudioOutputM5Speaker::discardBuffers()`.
- Smoothed `SONORA HD` and `Vocal` EQ presets to reduce 2–4 kHz vocal glare.
- Removed redundant top-right and per-theme play/pause corner icons.
- Added UTF-8 trim/scroll width caching and single-pass FLAC header/ReplayGain inspection.
- Pinned library versions in `platformio.ini` (`M5Cardputer 1.1.1`, `ESP8266Audio 1.9.7`, `M5Unified 0.2.29`, `M5GFX 0.2.36`).
