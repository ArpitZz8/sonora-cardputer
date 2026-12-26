// Pure helpers shared by the skins. No Arduino headers (host-testable).
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>

inline float clamp01(float v) { return (v != v) ? 0.0f : (v < 0 ? 0.0f : (v > 1 ? 1.0f : v)); }
inline float gridY(float z, float horizon) { return horizon + powf(z, 2.2f) * 56.0f; }
inline float reelRadiusLeft(float p)  { return 18.0f - 9.0f * clamp01(p); }
inline float reelRadiusRight(float p) { return 9.6f + 9.0f * clamp01(p); }
inline float safeProgress(uint32_t pos, uint32_t size) { return size ? clamp01((float)pos / (float)size) : 0.0f; }
inline int   scopeIndex(int i, int frames) { return i < 0 ? 0 : (i >= frames ? frames - 1 : i); }
inline void  fmtTime(char* out, size_t n, uint32_t ms) {
    uint32_t s = ms / 1000;
    snprintf(out, n, "%u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
}
