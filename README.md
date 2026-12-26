# SONORA

SONORA is an offline music player for the M5Stack Cardputer ADV. It plays music from a microSD card and has animated screens, sound controls, and a 10-band equalizer.

## Why I Made Sonora

I tried several music players on the Cardputer. None of them gave me full control over my music or the sound quality I wanted, so I built this one with those features in it.

## What you need

- M5Stack Cardputer ADV
- microSD card formatted as FAT32
- USB-C data cable

## Download Sonora

Open [`sonora-launcher.bin`](sonora-launcher.bin) in this repository and choose **Download raw file**.

The green **Code > Download ZIP** button downloads the whole project. If you use it, unzip it and take `sonora-launcher.bin` from inside.

## Install Launcher first

If Launcher is not already installed on your Cardputer, follow the instructions in the [Launcher project](https://github.com/bmorcelli/Launcher).

## Install Sonora

1. Put the microSD card in your computer.
2. Copy `sonora-launcher.bin` into the card's `/apps/` folder. Create `apps` if it is not there.
3. Eject the card safely and put it in the Cardputer.
4. Open Launcher, choose **SD**, select `sonora-launcher.bin`, then choose **Install**.

## Add music

1. Turn off the Cardputer and put the microSD card back in your computer.
2. Copy your music files to the card. Sonora supports MP3, FLAC, WAV, AAC, and Opus files.
3. Eject the card safely and start Sonora.
4. On first start, choose the folder that contains your music, then choose **Use this folder**.

Sonora saves its library data on the card in `/.sonora/`. You can change the music folder later from the file browser with `O`.

## Main controls

| Key | Action |
| --- | --- |
| `Enter` or `Space` | Play or pause; select in menus |
| `;` / `.` | Previous / next track |
| `,` / `/` | Seek back / forward |
| `-` / `=` | Lower / raise volume |
| `2` | Open or close the equalizer |
| `3` | Cycle bass level |
| `4` | Show or hide lyrics |
| `6` | Open the file browser |
| `A` | Change animated screen |
| `W` | Change sound preset |
| `E` | Change Lo-Fi level |
| `Q` | Change play mode |

You can change key assignments in **Settings > Controls**.

## Return to Launcher

Press the Cardputer's reset button. When the Launcher splash screen appears, tap a key to open Launcher.

## Update Sonora

Download the new `sonora-launcher.bin` from this repository. Copy it to `/apps/` on the microSD card, then use Launcher to select the file and install it. If the card already has a file with that name, replace it with the new one first.

## Common problems

- **Launcher cannot find the app:** Check that the card is FAT32 and the file is in `/apps/`. Make sure the file is named `sonora-launcher.bin` and that you downloaded the file itself, not the web page or the ZIP.
- **No songs appear:** Open the file browser and check that you selected the folder containing the music. Supported file extensions are `.mp3`, `.flac`, `.wav`, `.wave`, `.aac`, and `.opus`.
- **AAC seeking:** Seeking is not supported for AAC files.
- **Large FLAC cover art:** On this device, FLAC pictures larger than 256 KB are skipped to protect memory.

## Build from source

Install [PlatformIO Core](https://platformio.org/), then run:

```sh
pio run -e sonora
```

The firmware file is `.pio/build/sonora/firmware.bin`. Rename it to `sonora-launcher.bin` before installing it with Launcher. Host DSP tests can be run with `bash tools/run_host_tests.sh` on Linux, macOS, WSL, or Git Bash.

## Credits and license

SONORA is based on [EMBER](https://github.com/HorseyofCoursey/EMBER) by HorseyofCoursey. EMBER's full MIT license text is in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

SONORA uses ESP8266Audio. Its MP3 playback uses libmad, and AAC playback uses the Helix AAC decoder. The Helix MP3 decoder is not selected by SONORA. The Helix AAC code is distributed under the RealNetworks Public Source License; it is not Apache-2.0 licensed. Commercial AAC distribution may also require patent licensing. ESP8266Audio and libmad have GPL terms, so SONORA is distributed under GPL-3.0; see [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

M5Cardputer, M5Unified, and M5GFX are also used. Their notices are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Device testing notes

FLAC playback was verified on a device. MP3, WAV, and Opus seeking were not individually tested on a device after the latest edits. AAC seeking is not supported. The Warm and Night presets and the `POST_S2` lyrics-deferral skip fix compiled, but have not had a live device listening test.


