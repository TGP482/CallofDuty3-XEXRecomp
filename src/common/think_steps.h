// thinks run in steps of a 60th of a second whatever the frame rate, drawn between their last two poses
#pragma once
#include <bit>
#include <cmath>
#include <cstdint>

#include "xdk/hle.h"

namespace cod3 {

inline constexpr uint32_t kLevelTime = 0x82A4E82C;

// gentity
inline constexpr uint32_t kNextThink = 0x2F8;
inline constexpr uint32_t kThink = 0x2FC;  // index into the think table

struct Pose {
    float origin[3];
    float angles[3];
};

struct Steps {
    int waiting_ms = 0;  // since the last step
    int phase = 0;
    Pose before{};  // where the last step started
    Pose after{};   // where it left it
    Pose shown{};   // where it is drawn
};

// 17, 17, 16: a 60th of a second on average in whole ms
inline int NextStep(const Steps& s) { return (s.phase + 1) % 3 ? 17 : 16; }

inline int TakeStep(Steps& s) {
    int step = NextStep(s);
    s.phase = (s.phase + 1) % 3;
    s.waiting_ms -= step;
    return step;
}

// how far the frame is drawn from the last step to the next
inline float Between(const Steps& s) { return float(s.waiting_ms) / float(NextStep(s)); }

inline void StoreFloat(uint32_t at, float v) { kernel::W32(at, std::bit_cast<uint32_t>(v)); }

inline Pose ReadPose(uint32_t origin, uint32_t angles) {
    Pose p;
    for (uint32_t i = 0; i < 3; i++) {
        p.origin[i] = GF(origin + i * 4);
        p.angles[i] = GF(angles + i * 4);
    }
    return p;
}

inline void WritePose(uint32_t origin, uint32_t angles, const Pose& p) {
    for (uint32_t i = 0; i < 3; i++) {
        StoreFloat(origin + i * 4, p.origin[i]);
        StoreFloat(angles + i * 4, p.angles[i]);
    }
}

inline bool SamePose(const Pose& a, const Pose& b) {
    for (uint32_t i = 0; i < 3; i++)
        if (a.origin[i] != b.origin[i] || a.angles[i] != b.angles[i]) return false;
    return true;
}

// degrees, the short way round
inline float LerpAngle(float from, float to, float t) {
    float delta = to - from;
    delta -= 360.0f * std::floor((delta + 180.0f) / 360.0f);
    return from + delta * t;
}

inline Pose Lerp(const Pose& a, const Pose& b, float t) {
    Pose p;
    for (uint32_t i = 0; i < 3; i++) {
        p.origin[i] = a.origin[i] + (b.origin[i] - a.origin[i]) * t;
        p.angles[i] = LerpAngle(a.angles[i], b.angles[i], t);
    }
    return p;
}

// the frame's timing, set by Com_Frame and read by think code too, as one step's while this lives
class StepTiming {
public:
    explicit StepTiming(int step) {
        for (uint32_t i = 0; i < kWords; i++) saved_[i] = kernel::R32(kFrameMsec + i * 4);
        kernel::W32(kFrameMsec, uint32_t(step));
        kernel::W32(kFrameRealMsec, uint32_t(step));
        StoreFloat(kFrameSeconds, float(step) * 0.001f);
        StoreFloat(kFrameRate, 1000.0f / float(step));
    }
    ~StepTiming() {
        for (uint32_t i = 0; i < kWords; i++) kernel::W32(kFrameMsec + i * 4, saved_[i]);
    }

private:
    static constexpr uint32_t kFrameMsec = 0x825F4E0C;  // at least 1
    static constexpr uint32_t kFrameRealMsec = 0x825F4E10;
    static constexpr uint32_t kFrameSeconds = 0x825F4E14;
    static constexpr uint32_t kFrameRate = 0x825F4E18;
    static constexpr uint32_t kWords = 4;
    uint32_t saved_[kWords];
};

// vehicle_steps.cpp: back where they really are before the game frame, drawn between steps after it
void RestoreVehicles(PPCContext& ctx);
void ShowVehicles(PPCContext& ctx);

}  // namespace cod3
