# Third-Party Notices

SONORA incorporates or links against the following third-party software and libraries.

## 1. EMBER (Upstream Firmware Base)

Repository: https://github.com/HorseyofCoursey/EMBER

The following is EMBER's MIT License text:

MIT License

Copyright (c) 2026 HorseyofCoursey

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## 2. ESP8266Audio (v1.9.7)

- Repository: https://github.com/earlephilhower/ESP8266Audio
- License: GNU General Public License v3.0 (GPL-3.0)
- SONORA selects `AudioGeneratorMP3` for MP3 playback, which uses libmad, and `AudioGeneratorAAC` for AAC playback, which uses the Helix AAC decoder. SONORA does not select the Helix MP3 decoder.
- `libmad`: GPL-2.0-or-later.
- `libhelix-aac`: RealNetworks Public Source License (RPSL). It is not Apache-2.0 licensed. Commercial AAC distribution may require separate patent licensing.
- `libflac`: BSD-3-Clause / Xiph.Org.
- `libopus` / `opusfile`: BSD-3-Clause (Xiph.Org Foundation).

## 3. M5Stack Libraries

- M5Cardputer (v1.1.1): MIT License — Copyright (c) M5Stack.
- M5Unified (v0.2.29): MIT License — Copyright (c) 2021 M5Stack.
- M5GFX (v0.2.36): MIT License — Copyright (c) 2021 M5Stack.

## 4. ESP32 Arduino Core & Espressif IDF

- License: Apache-2.0 / LGPL-2.1 (Espressif Systems).
