#pragma once
#include <M5Cardputer.h>
#include <math.h>
#include <stdint.h>

// ============================================================================
// Shake-to-Skip (BMI270 IMU @ 125 Hz): bias removal, 5-twist calibration,
// single-axis isolation, walk/bump/pickup rejection, and Next / Previous skips.
// ============================================================================
static const uint32_t SHAKE_SAMPLE_MS        = 8;      // 125 Hz steady IMU sampling
static const uint32_t SHAKE_TWIST_WINDOW_MS  = 800;    // default 0.8s max between twists
static const uint32_t SHAKE_STEADY_REQ_MS    = 800;    // must be steady for 0.8s before arming
static const float    SHAKE_STEADY_GYRO_DPS  = 40.0f;  // max bias-corrected gyro mag considered steady
static const float    SHAKE_STEADY_ACCEL_G   = 0.22f;  // max |accel - 1g| considered steady
static const uint32_t SHAKE_WALK_WINDOW_MS   = 3000;   // window to detect rhythmic walking/running
static const float    SHAKE_WALK_ACCEL_G     = 0.26f;  // |accel - 1g| step peak threshold
static const uint32_t SHAKE_WALK_MIN_GAP_MS  = 220;    // min ms between step peaks
static const int      SHAKE_WALK_PEAK_LIMIT  = 3;      // >= 3 peaks in 3s => walking/running
static const uint32_t SHAKE_COOLDOWN_MS      = 1500;   // 1.5s cooldown after skip
static const float    SHAKE_AXIS_DOMINANCE   = 1.65f;  // twist axis must dominate other axes (reject bumps/pickup)

enum ShakeSensitivity : uint8_t {
    SHAKE_SENS_LOW  = 0,  // 1.25x threshold
    SHAKE_SENS_MED  = 1,  // 1.00x threshold
    SHAKE_SENS_HIGH = 2,  // 0.75x threshold
    SHAKE_SENS_COUNT
};

struct ShakeCalibration {
    uint8_t  valid      = 0;
    int8_t   axis       = -1;       // -1 = auto, 0=X, 1=Y, 2=Z
    float    baseDps    = 140.0f;   // calibrated twist threshold at Medium
    uint32_t windowMs   = 800;
    float    bias[3]    = { 0, 0, 0 };
};

inline float shakeThresholdDps(ShakeSensitivity s, const ShakeCalibration& cal) {
    float b = (cal.valid && cal.baseDps >= 65.0f && cal.baseDps <= 320.0f) ? cal.baseDps : 140.0f;
    if (s == SHAKE_SENS_LOW)  return b * 1.25f;
    if (s == SHAKE_SENS_HIGH) return b * 0.75f;
    return b;
}

inline const char* shakeSensName(ShakeSensitivity s) {
    if (s == SHAKE_SENS_LOW)  return "Low";
    if (s == SHAKE_SENS_HIGH) return "High";
    return "Medium";
}

inline char shakeAxisName(int ax) {
    if (ax == 0) return 'X';
    if (ax == 1) return 'Y';
    if (ax == 2) return 'Z';
    return '*';
}

struct ShakeSkipDetector {
    ShakeCalibration cal;

    uint32_t steadySinceMs  = 0;
    bool     wasSteady      = false;
    uint32_t cooldownUntil  = 0;

    int      twistAxis      = -1;
    int      twistDir       = 0;      // +1 = right->left (Next), -1 = left->right (Prev)
    uint32_t twistStartMs   = 0;
    float    twistPeakDps   = 0.0f;

    uint32_t walkPeakTimes[8] = {};
    int      walkPeakCount    = 0;
    uint32_t lastWalkPeakMs   = 0;
    uint32_t lastDebugMs      = 0;

    // 5-twist + hold-still calibration state
    enum CalStep : uint8_t { CAL_NONE = 0, CAL_TWISTS = 1, CAL_STILL = 2 };
    CalStep  calStep        = CAL_NONE;
    int      calCount       = 0;
    int      calAxisVotes[3] = { 0, 0, 0 };
    float    calPeakSum     = 0.0f;
    uint32_t calDurSumMs    = 0;
    bool     calInTwist     = false;
    int      calCurAxis     = 0;
    int      calCurDir      = 0;
    float    calCurPeak     = 0.0f;
    uint32_t calCurStartMs  = 0;
    uint32_t calStillStartMs = 0;
    double   calBiasSum[3]  = { 0, 0, 0 };
    int      calBiasN       = 0;
    bool     calJustFinished = false;

    // Live telemetry for Test screen
    float    lastGx = 0, lastGy = 0, lastGz = 0, lastADev = 0;
    float    lastAxisRate = 0;
    bool     imuOk = false;
    bool     lastAccepted = false;
    int8_t   lastSkipDir = 0;          // +1 Next, -1 Prev
    const char* stateStr = "IDLE";
    const char* rejectReason = "none";

    void reset() {
        steadySinceMs = 0;
        wasSteady     = false;
        twistAxis     = -1;
        twistDir      = 0;
        twistPeakDps  = 0.0f;
    }

    void startCalibration() {
        calStep = CAL_TWISTS;
        calCount = 0;
        calAxisVotes[0] = calAxisVotes[1] = calAxisVotes[2] = 0;
        calPeakSum = 0.0f;
        calDurSumMs = 0;
        calInTwist = false;
        calJustFinished = false;
        calStillStartMs = 0;
        calBiasSum[0] = calBiasSum[1] = calBiasSum[2] = 0;
        calBiasN = 0;
        reset();
    }

    void cancelCalibration() {
        calStep = CAL_NONE;
        calJustFinished = false;
    }

    // Called at steady 125 Hz from imuTaskFn. Returns +1 (Next), -1 (Prev), or 0 (none).
    int sample125Hz(uint32_t nowMs, bool active, ShakeSensitivity sens, bool screenOn, bool enabled, bool sampleAlways) {
        imuOk = M5.Imu.isEnabled();
        if (!imuOk) {
            stateStr = "NO_IMU";
            rejectReason = "imu not detected";
            reset();
            return 0;
        }
        if (!active && !sampleAlways && calStep == CAL_NONE) {
            if (!screenOn)      { stateStr = "SCREEN_OFF"; rejectReason = "screen off"; }
            else if (!enabled)  { stateStr = "DISABLED";   rejectReason = "shake skip off"; }
            else                { stateStr = "PAUSED";     rejectReason = "not playing"; }
            reset();
            return 0;
        }

        M5.Imu.update();
        float ax = 0, ay = 0, az = 1.0f;
        float rgx = 0, rgy = 0, rgz = 0;
        M5.Imu.getAccel(&ax, &ay, &az);
        M5.Imu.getGyro(&rgx, &rgy, &rgz);
        return processImuSample(nowMs, ax, ay, az, rgx, rgy, rgz, active, sens, screenOn, enabled, sampleAlways);
    }

    int processImuSample(uint32_t nowMs, float ax, float ay, float az, float rgx, float rgy, float rgz,
                         bool active, ShakeSensitivity sens, bool screenOn, bool enabled, bool sampleAlways) {
        imuOk = true;
        if (!active && !sampleAlways && calStep == CAL_NONE) {
            if (!screenOn)      { stateStr = "SCREEN_OFF"; rejectReason = "screen off"; }
            else if (!enabled)  { stateStr = "DISABLED";   rejectReason = "shake skip off"; }
            else                { stateStr = "PAUSED";     rejectReason = "not playing"; }
            reset();
            return 0;
        }

        float aMag = sqrtf(ax * ax + ay * ay + az * az);
        float aDev = fabsf(aMag - 1.0f);
        lastADev = aDev;

        // Slowly adapt resting gyro offset when completely still
        float rawMag = sqrtf(rgx * rgx + rgy * rgy + rgz * rgz);
        if (rawMag < 15.0f && aDev < 0.10f && calStep != CAL_STILL) {
            cal.bias[0] += 0.01f * (rgx - cal.bias[0]);
            cal.bias[1] += 0.01f * (rgy - cal.bias[1]);
            cal.bias[2] += 0.01f * (rgz - cal.bias[2]);
        }

        float gx = rgx - cal.bias[0];
        float gy = rgy - cal.bias[1];
        float gz = rgz - cal.bias[2];
        lastGx = gx; lastGy = gy; lastGz = gz;
        float g[3] = { gx, gy, gz };
        float gMag = sqrtf(gx * gx + gy * gy + gz * gz);

        int showAx = (cal.valid && cal.axis >= 0 && cal.axis <= 2) ? cal.axis : 0;
        if (!cal.valid || cal.axis < 0) {
            if (fabsf(gy) > fabsf(g[showAx])) showAx = 1;
            if (fabsf(gz) > fabsf(g[showAx])) showAx = 2;
        }
        lastAxisRate = fabsf(g[showAx]);

        // Handle 5-twist + hold-still calibration
        if (calStep == CAL_TWISTS) {
            stateStr = "CAL_TWIST";
            if (!calInTwist) {
                int ax = 0;
                if (fabsf(g[1]) > fabsf(g[ax])) ax = 1;
                if (fabsf(g[2]) > fabsf(g[ax])) ax = 2;
                if (fabsf(g[ax]) > 85.0f) {
                    calInTwist = true;
                    calCurAxis = ax;
                    calCurDir = (g[ax] > 0.0f) ? 1 : -1;
                    calCurPeak = fabsf(g[ax]);
                    calCurStartMs = nowMs;
                }
            } else {
                float av = fabsf(g[calCurAxis]);
                if (av > calCurPeak) calCurPeak = av;
                if (nowMs - calCurStartMs > 1000) {
                    calInTwist = false;
                } else if ((calCurDir > 0 && g[calCurAxis] < -65.0f) || (calCurDir < 0 && g[calCurAxis] > 65.0f)) {
                    calAxisVotes[calCurAxis]++;
                    calPeakSum += calCurPeak;
                    calDurSumMs += (nowMs - calCurStartMs);
                    calCount++;
                    calInTwist = false;
                    if (calCount >= 5) {
                        calStep = CAL_STILL;
                        calStillStartMs = nowMs;
                        calBiasSum[0] = calBiasSum[1] = calBiasSum[2] = 0;
                        calBiasN = 0;
                    }
                }
            }
            return 0;
        } else if (calStep == CAL_STILL) {
            stateStr = "CAL_STILL";
            if (rawMag > 25.0f || aDev > 0.18f) {
                calStillStartMs = nowMs;
                calBiasSum[0] = calBiasSum[1] = calBiasSum[2] = 0;
                calBiasN = 0;
            } else {
                calBiasSum[0] += rgx; calBiasSum[1] += rgy; calBiasSum[2] += rgz;
                calBiasN++;
                if (nowMs - calStillStartMs >= 1500 && calBiasN > 20) {
                    int bestAx = 0;
                    if (calAxisVotes[1] > calAxisVotes[bestAx]) bestAx = 1;
                    if (calAxisVotes[2] > calAxisVotes[bestAx]) bestAx = 2;
                    cal.axis = (int8_t)bestAx;
                    float avgPeak = calPeakSum / 5.0f;
                    cal.baseDps = avgPeak * 0.62f;
                    if (cal.baseDps < 75.0f) cal.baseDps = 75.0f;
                    if (cal.baseDps > 260.0f) cal.baseDps = 260.0f;
                    uint32_t avgDur = calDurSumMs / 5;
                    cal.windowMs = avgDur + 260;
                    if (cal.windowMs < 500) cal.windowMs = 500;
                    if (cal.windowMs > 800) cal.windowMs = 800;
                    cal.bias[0] = (float)(calBiasSum[0] / calBiasN);
                    cal.bias[1] = (float)(calBiasSum[1] / calBiasN);
                    cal.bias[2] = (float)(calBiasSum[2] / calBiasN);
                    cal.valid = 1;
                    calStep = CAL_NONE;
                    calJustFinished = true;
                    stateStr = "CAL_DONE";
                    rejectReason = "calibrated";
                    Serial.printf("[IMU-CAL] axis=%c base=%.1f dps win=%lums bias=(%.2f,%.2f,%.2f)\n",
                                  shakeAxisName(cal.axis), cal.baseDps, (unsigned long)cal.windowMs,
                                  cal.bias[0], cal.bias[1], cal.bias[2]);
                }
            }
            return 0;
        }

        // Walking / running detection via rhythmic acceleration peaks
        if (aDev > SHAKE_WALK_ACCEL_G && (nowMs - lastWalkPeakMs) >= SHAKE_WALK_MIN_GAP_MS) {
            lastWalkPeakMs = nowMs;
            if (walkPeakCount < 8) walkPeakTimes[walkPeakCount++] = nowMs;
            else {
                for (int i = 0; i < 7; i++) walkPeakTimes[i] = walkPeakTimes[i + 1];
                walkPeakTimes[7] = nowMs;
            }
        }
        int recentWalkPeaks = 0;
        for (int i = 0; i < walkPeakCount; i++) {
            if (nowMs - walkPeakTimes[i] <= SHAKE_WALK_WINDOW_MS) recentWalkPeaks++;
        }
        bool walking = (recentWalkPeaks >= SHAKE_WALK_PEAK_LIMIT);

        if (!screenOn) {
            stateStr = "SCREEN_OFF"; rejectReason = "screen off"; lastAccepted = false;
            reset(); return 0;
        }
        if (nowMs < cooldownUntil) {
            stateStr = "COOLDOWN"; rejectReason = "cooldown (1.5s)";
            reset(); return 0;
        }
        if (walking) {
            stateStr = "WALKING"; rejectReason = "walking detected"; lastAccepted = false;
            reset(); return 0;
        }

        if (gMag < SHAKE_STEADY_GYRO_DPS && aDev < SHAKE_STEADY_ACCEL_G) {
            if (steadySinceMs == 0) steadySinceMs = nowMs;
            if (nowMs - steadySinceMs >= SHAKE_STEADY_REQ_MS) wasSteady = true;
        } else if (twistDir == 0) {
            steadySinceMs = 0;
        }

        const float thresh = shakeThresholdDps(sens, cal);
        const uint32_t winMs = (cal.valid && cal.windowMs >= 450 && cal.windowMs <= 800) ? cal.windowMs : SHAKE_TWIST_WINDOW_MS;

        if (!wasSteady) {
            stateStr = "WAIT_STEADY";
            if (gMag >= SHAKE_STEADY_GYRO_DPS || aDev >= SHAKE_STEADY_ACCEL_G) {
                lastAccepted = false;
                rejectReason = (aDev >= SHAKE_STEADY_ACCEL_G) ? "pickup / bump" : "not steady";
            }
            return 0;
        }

        if (twistDir == 0) {
            stateStr = "ARMED";
            int ax = (cal.valid && cal.axis >= 0 && cal.axis <= 2) ? cal.axis : -1;
            if (ax < 0) {
                ax = 0;
                if (fabsf(g[1]) > fabsf(g[ax])) ax = 1;
                if (fabsf(g[2]) > fabsf(g[ax])) ax = 2;
            }
            float val = fabsf(g[ax]);
            float other = sqrtf(g[(ax + 1) % 3] * g[(ax + 1) % 3] + g[(ax + 2) % 3] * g[(ax + 2) % 3]);
            if (val > thresh) {
                if (other > 20.0f && val < other * SHAKE_AXIS_DOMINANCE) {
                    lastAccepted = false;
                    rejectReason = "multi-axis bump";
                } else {
                    twistAxis = ax;
                    twistDir = (g[ax] > 0.0f) ? 1 : -1;
                    twistStartMs = nowMs;
                    twistPeakDps = val;
                    stateStr = "TWIST_1";
                }
            } else if (gMag > 55.0f) {
                lastAccepted = false;
                rejectReason = "too weak";
            }
        } else {
            stateStr = "TWIST_1";
            if (nowMs - twistStartMs > winMs) {
                lastAccepted = false;
                rejectReason = "too slow (>0.8s)";
                reset();
                return 0;
            }
            float val = g[twistAxis];
            if ((twistDir > 0 && val < -thresh) || (twistDir < 0 && val > thresh)) {
                int dir = twistDir;
                cooldownUntil = nowMs + SHAKE_COOLDOWN_MS;
                lastAccepted = true;
                lastSkipDir = (int8_t)dir;
                stateStr = (dir > 0) ? "NEXT!" : "PREV!";
                rejectReason = (dir > 0) ? "accepted -> Next" : "accepted -> Prev";
                reset();
                return dir;
            }
        }
        return 0;
    }
};
