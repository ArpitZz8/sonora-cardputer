#include "../../src/skin_math.h"
#include <cstdio>
#include <cmath>
static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); fails++; } } while (0)
int main() {
    CHECK(fabsf(gridY(0, 78) - 78) < 0.01f, "gridY_at_horizon");
    CHECK(fabsf(gridY(1, 78) - 134) < 0.01f, "gridY_at_bottom");
    CHECK(fabsf(reelRadiusLeft(0) - 18) < 0.01f && fabsf(reelRadiusLeft(1) - 9) < 0.01f, "left_reel");
    CHECK(fabsf(reelRadiusRight(0) - 9.6f) < 0.01f && fabsf(reelRadiusRight(1) - 18.6f) < 0.01f, "right_reel");
    CHECK(safeProgress(5, 0) == 0.0f, "progress_zero_size");
    CHECK(safeProgress(50, 10) == 1.0f, "progress_clamped");
    CHECK(clamp01(NAN) == 0.0f, "clamp_nan");
    CHECK(clamp01(-3) == 0.0f && clamp01(2) == 1.0f, "clamp_range");
    CHECK(scopeIndex(0, 320) == 0 && scopeIndex(5000, 320) == 319, "scope_index_bounds");
    char b[8]; fmtTime(b, sizeof b, 125000);
    CHECK(b[0]=='2' && b[1]==':' && b[2]=='0' && b[3]=='5', "fmt_time_2:05");
    printf(fails ? "%d FAILED\n" : "ALL PASS\n", fails);
    return fails ? 1 : 0;
}
