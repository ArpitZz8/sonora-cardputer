# Contributing to SONORA

1. **Target hardware:** M5Stack Cardputer ADV (ESP32-S3, **no PSRAM**). Keep internal heap overhead small (`>30 KB` free heap during playback) and avoid allocations in audio/draw loops.
2. **Build & Test before opening a PR:**
   - Firmware build: `pio run -e sonora`
   - Host DSP/logic tests: `bash tools/run_host_tests.sh`
3. **Code style:**
   - Keep `src/dsp.*` pure C++ (no Arduino headers) so host unit tests continue to run.
   - Keep theme renderers under `src/skin_*.cpp` using the shared 240x135 RGB332 canvas (`skinCanvas()`), calling `sonoraAudioPump()` during multi-step draws.
   - Never commit personal SD card files, music, logs, or `.pio/` build artifacts.
