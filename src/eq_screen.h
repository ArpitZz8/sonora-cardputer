#pragma once
#include "skins.h"
#include "dsp.h"
// Draw the live 10-band equalizer screen (uses the shared skin canvas). false = no memory.
bool eqDraw(LovyanGFX* display, const int8_t gains[DSP_BANDS], const float bandLevels[DSP_BANDS],
            int selected, const char* presetName, float headroomDb,
            const char* bassName = nullptr, int saveSlot = 0, const char* notice = nullptr);
