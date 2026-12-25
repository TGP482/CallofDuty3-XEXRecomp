// thinks run in steps of a 60th of a second whatever the frame rate, drawn between their last two poses
#pragma once
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "common/guest_float.h"
#include "common/image.h"
#include "xdk/hle.h"

namespace cod3 {

inline constexpr uint32_t kLevelTime = ByImage(0x82A4E82C, 0x82C2826C);
inline constexpr uint32_t kFrameCount = ByImage(0x825F4E08, 0x825FEBD8);
inline constexpr uint32_t kTimescale = ByImage(0x829BAB0C, 0x82B36B7C);  // its dvar
inline constexpr int kLongestFrameMs = 100;  // the game's own physics clamp, so a hitch never runs a burst of steps

// gentity
inline constexpr uint32_t kNextThink = 0x2F8;
inline constexpr uint32_t kThink = 0x2FC;  // index into the think table
inline constexpr uint32_t kDObj = ByImage(0x1FC, 0x1EC);
inline constexpr uint32_t kHandle = ByImage(0x1F4, 0x1E4);  // zeroed when freed, new on every spawn
inline constexpr uint32_t kTrajectories = 0x14;  // position then angle, which the snapshot and the think read
inline constexpr uint32_t kTrajectoryWords = 19;
inline constexpr uint32_t kOldOrigin = 0x20;  // where the frame started, drawn from
inline constexpr uint32_t kOldAngles = 0x48;
inline constexpr uint32_t kOrigin = 0x150;
inline constexpr uint32_t kAngles = 0x160;

// 1 but in slow motion
inline float Timescale() { return GF(kernel::R32(kTimescale) + 0x1C); }

struct FrameMs {
    int longer;
    int shorter;
};

// the console's 17, 17 and 16 ms frames in game time; slow motion drops the part of a ms left over in each
inline FrameMs ConsoleFrameMs() {
    float scale = Timescale();
    auto scaled = [&](float ms) { return std::max(int(ms * scale), 1); };
    return {scaled(17.0f), scaled(16.0f)};
}

// how fast game time runs on the console, 1 but in slow motion
inline double GameSpeed() {
    auto [longer, shorter] = ConsoleFrameMs();
    return (2 * longer + shorter) / 50.0;
}

// what the console adds a ms to something counted in whole numbers, dropping the part left over each frame
inline double CountedRate(double rate) {
    auto [longer, shorter] = ConsoleFrameMs();
    return double(2 * int(rate * longer) + int(rate * shorter)) / (2 * longer + shorter);
}

// counts the console's frames in ours, for what happens once in each
struct ConsoleFrames {
    static constexpr double kMs = 1000.0 / 60.0;
    double waiting = 0.0;

    // how many pass in a frame of real ms
    int Pass(uint32_t ms) {
        waiting += ms;
        int frames = int((waiting + 2.0) / kMs);  // frames are whole ms, so one may last 16
        waiting -= frames * kMs;
        return frames;
    }
};

struct Pose {
    float origin[3];
    float angles[3];
};

// a stepped thing at its last two steps and as drawn
struct Steps {
    Pose before{};  // where the last step started
    Pose after{};   // where it left it
    Pose shown{};   // where it is drawn
    uint32_t handle = 0;
};

// the steps every stepped system takes in a game frame, the same for all so they keep the console's order
struct Clock {
    int waiting_ms = 0;  // since the last step
    int phase = 0;
    std::vector<int> due;  // this frame's steps in ms
    double uncounted_ms = 0.0;  // time the game's whole ms frames have not counted yet
    std::chrono::steady_clock::time_point last{};
};

inline Clock g_clock;  // game thread only

// the console's frame, a 60th of a second on average in whole ms
inline int NextStep(const Clock& clock = g_clock) {
    auto [longer, shorter] = ConsoleFrameMs();
    return (clock.phase + 1) % 3 ? longer : shorter;
}

// once a game frame, before anything steps; multiplayer's vehicles keep a clock each, as players' thinks come with
// their own commands
inline void AdvanceClock(int msec, Clock& clock = g_clock) {
    auto now = std::chrono::steady_clock::now();
    double real_ms = std::chrono::duration<double, std::milli>(now - clock.last).count();
    clock.last = now;
    // held within a ms, so a hitch or a pause only saturates it
    clock.uncounted_ms = std::clamp(clock.uncounted_ms + real_ms * GameSpeed() - msec, 0.0, 1.0);
    clock.due.clear();
    clock.waiting_ms += std::min(msec, kLongestFrameMs);
    while (clock.waiting_ms >= NextStep(clock)) {
        int step = NextStep(clock);
        clock.phase = (clock.phase + 1) % 3;
        clock.waiting_ms -= step;
        clock.due.push_back(step);
    }
}

// how far the frame is drawn from the last step to the next, by real time as frames are whole ms
inline float Between(const Clock& clock = g_clock) {
    return std::min(1.0f, float((clock.waiting_ms + clock.uncounted_ms) / NextStep(clock)));
}

inline uint32_t HandleOf(uint32_t entity) { return kernel::R32(entity + kHandle); }

// entities freed since, whose memory may hold something else by now
template <typename Map>
void DropFreed(Map& map) {
    std::erase_if(map, [](const auto& e) { return HandleOf(e.first) != e.second.handle; });
}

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

inline Pose EntityPose(uint32_t entity) { return ReadPose(entity + kOrigin, entity + kAngles); }

// an entity as the game frame left it
struct RealState {
    uint32_t trajectories[kTrajectoryWords];
    Pose pose;
};

inline void SaveReal(uint32_t entity, RealState& real) {
    for (uint32_t i = 0; i < kTrajectoryWords; i++) real.trajectories[i] = kernel::R32(entity + kTrajectories + i * 4);
    real.pose = EntityPose(entity);
}

inline void LoadReal(uint32_t entity, const RealState& real) {
    for (uint32_t i = 0; i < kTrajectoryWords; i++) {
        kernel::W32(entity + kTrajectories + i * 4, real.trajectories[i]);
    }
    WritePose(entity + kOrigin, entity + kAngles, real.pose);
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

// a bone's 4x4 matrix of big endian floats: rotation and scale in the top left 3x3, position in row or column 3
inline constexpr uint32_t kMatrixBytes = 64;

inline float MatrixFloat(const uint8_t* m, int i) {
    uint32_t v;
    std::memcpy(&v, m + i * 4, 4);
    return std::bit_cast<float>(__builtin_bswap32(v));
}

inline void SetMatrixFloat(uint8_t* m, int i, float f) {
    uint32_t v = __builtin_bswap32(std::bit_cast<uint32_t>(f));
    std::memcpy(m + i * 4, &v, 4);
}

struct Quat {
    float x, y, z, w;
};

// r has unit rows
inline Quat QuatFromRows(const float r[3][3]) {
    float trace = r[0][0] + r[1][1] + r[2][2];
    if (trace > 0.0f) {
        float s = std::sqrt(trace + 1.0f) * 2.0f;
        return {(r[2][1] - r[1][2]) / s, (r[0][2] - r[2][0]) / s, (r[1][0] - r[0][1]) / s, 0.25f * s};
    }
    if (r[0][0] > r[1][1] && r[0][0] > r[2][2]) {
        float s = std::sqrt(1.0f + r[0][0] - r[1][1] - r[2][2]) * 2.0f;
        return {0.25f * s, (r[0][1] + r[1][0]) / s, (r[0][2] + r[2][0]) / s, (r[2][1] - r[1][2]) / s};
    }
    if (r[1][1] > r[2][2]) {
        float s = std::sqrt(1.0f + r[1][1] - r[0][0] - r[2][2]) * 2.0f;
        return {(r[0][1] + r[1][0]) / s, 0.25f * s, (r[1][2] + r[2][1]) / s, (r[0][2] - r[2][0]) / s};
    }
    float s = std::sqrt(1.0f + r[2][2] - r[0][0] - r[1][1]) * 2.0f;
    return {(r[0][2] + r[2][0]) / s, (r[1][2] + r[2][1]) / s, 0.25f * s, (r[1][0] - r[0][1]) / s};
}

inline void RowsFromQuat(const Quat& q, float r[3][3]) {
    r[0][0] = 1.0f - 2.0f * (q.y * q.y + q.z * q.z);
    r[0][1] = 2.0f * (q.x * q.y - q.z * q.w);
    r[0][2] = 2.0f * (q.x * q.z + q.y * q.w);
    r[1][0] = 2.0f * (q.x * q.y + q.z * q.w);
    r[1][1] = 1.0f - 2.0f * (q.x * q.x + q.z * q.z);
    r[1][2] = 2.0f * (q.y * q.z - q.x * q.w);
    r[2][0] = 2.0f * (q.x * q.z - q.y * q.w);
    r[2][1] = 2.0f * (q.y * q.z + q.x * q.w);
    r[2][2] = 1.0f - 2.0f * (q.x * q.x + q.y * q.y);
}

// a to b by t: turned the short way, scaled and moved in a straight line
inline void BlendMatrix(const uint8_t* a, const uint8_t* b, float t, uint8_t* out) {
    float ra[3][3];
    float rb[3][3];
    float scale[3];
    for (int i = 0; i < 3; i++) {
        float la = 0.0f;
        float lb = 0.0f;
        for (int j = 0; j < 3; j++) {
            ra[i][j] = MatrixFloat(a, i * 4 + j);
            rb[i][j] = MatrixFloat(b, i * 4 + j);
            la += ra[i][j] * ra[i][j];
            lb += rb[i][j] * rb[i][j];
        }
        la = std::sqrt(la);
        lb = std::sqrt(lb);
        // a bone scaled away has no rotation to turn
        if (la < 1e-6f || lb < 1e-6f) {
            std::memcpy(out, b, kMatrixBytes);
            return;
        }
        for (int j = 0; j < 3; j++) {
            ra[i][j] /= la;
            rb[i][j] /= lb;
        }
        scale[i] = la + (lb - la) * t;
    }
    Quat qa = QuatFromRows(ra);
    Quat qb = QuatFromRows(rb);
    float dot = qa.x * qb.x + qa.y * qb.y + qa.z * qb.z + qa.w * qb.w;
    float side = dot < 0.0f ? -1.0f : 1.0f;
    Quat q{qa.x + (qb.x * side - qa.x) * t, qa.y + (qb.y * side - qa.y) * t, qa.z + (qb.z * side - qa.z) * t,
           qa.w + (qb.w * side - qa.w) * t};
    float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    q = {q.x / length, q.y / length, q.z / length, q.w / length};
    float r[3][3];
    RowsFromQuat(q, r);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) SetMatrixFloat(out, i * 4 + j, r[i][j] * scale[i]);
    // row 3 and column 3
    constexpr int kStraight[] = {3, 7, 11, 12, 13, 14, 15};
    for (int i : kStraight) {
        float from = MatrixFloat(a, i);
        SetMatrixFloat(out, i, from + (MatrixFloat(b, i) - from) * t);
    }
}

// dobj
inline constexpr uint32_t kBones = 0x70;  // a header then a matrix per bone, what models are drawn and tagged from
inline constexpr uint32_t kBonesHeader = 0x30;
inline constexpr uint32_t kBoneCount = 0xAB;  // byte, all its models' bones together

// an entity's bones as guest bytes, at its last two steps and as drawn
struct BoneSteps {
    uint32_t at = 0;
    std::vector<uint8_t> before;
    std::vector<uint8_t> after;
    std::vector<uint8_t> shown;
};

struct BoneSpan {
    uint32_t at = 0;
    uint32_t bytes = 0;
};

inline uint8_t* Host(uint32_t va) { return static_cast<uint8_t*>(kernel::HostPtr(va)); }

inline BoneSpan BonesOf(uint32_t entity) {
    uint32_t dobj = kernel::R32(entity + kDObj);
    uint32_t bones = dobj ? kernel::R32(dobj + kBones) : 0;
    if (!bones) return {};
    return {bones + kBonesHeader, uint32_t(kernel::R8(dobj + kBoneCount)) * kMatrixBytes};
}

// the bones as they are now become the last step's
inline void KeepBones(uint32_t entity, BoneSteps& b) {
    BoneSpan span = BonesOf(entity);
    // a new model shares nothing with the old one
    if (span.at != b.at) b.after.clear();
    b.at = span.at;
    b.before.swap(b.after);
    b.after.assign(Host(span.at), Host(span.at) + span.bytes);
}

inline void ShowBones(uint32_t entity, BoneSteps& b, float t) {
    b.shown.clear();
    BoneSpan span = BonesOf(entity);
    bool kept = span.at == b.at && b.before.size() == span.bytes && b.after.size() == span.bytes;
    if (!span.bytes || !kept) return;
    uint8_t* out = Host(span.at);
    for (uint32_t i = 0; i < span.bytes; i += kMatrixBytes) BlendMatrix(&b.before[i], &b.after[i], t, out + i);
    b.shown.assign(out, out + span.bytes);
}

// the last step's bones again, unless something built them since they were drawn
inline void RestoreBones(uint32_t entity, const BoneSteps& b) {
    BoneSpan span = BonesOf(entity);
    if (b.shown.empty() || span.at != b.at || span.bytes != b.shown.size()) return;
    uint8_t* bones = Host(span.at);
    if (std::memcmp(bones, b.shown.data(), span.bytes) == 0) std::memcpy(bones, b.after.data(), span.bytes);
}

// the frame's timing, set by Com_Frame and read by think code too, as one step's while this lives
class StepTiming {
public:
    explicit StepTiming(int step) {
        for (uint32_t i = 0; i < kWords; i++) saved_[i] = kernel::R32(kFrameMsec + i * 4);
        kernel::W32(kFrameMsec, uint32_t(step));
        if (!kMultiplayer) kernel::W32(kFrameRealMsec, uint32_t(step));
        StoreFloat(kFrameSeconds, float(step) * 0.001f);
        StoreFloat(kFrameRate, 1000.0f / float(step));
    }
    ~StepTiming() {
        for (uint32_t i = 0; i < kWords; i++) kernel::W32(kFrameMsec + i * 4, saved_[i]);
    }

private:
    // multiplayer keeps no real ms
    static constexpr uint32_t kFrameMsec = kFrameCount + 4;  // at least 1
    static constexpr uint32_t kFrameRealMsec = kFrameMsec + 4;
    static constexpr uint32_t kFrameSeconds = kFrameMsec + ByImage(8, 4);
    static constexpr uint32_t kFrameRate = kFrameSeconds + 4;
    static constexpr uint32_t kWords = ByImage(4, 3);
    uint32_t saved_[4];
};

// fps_fixes.cpp: vehicles back where they really are before the game frame, drawn between steps after it
void RestoreVehicles(PPCContext& ctx);
void KeepVehicleBones();  // before their wheels are drawn with the physics
void ShowVehicles(PPCContext& ctx);
void ShowRiders(PPCContext& ctx);  // once physics vehicles are drawn too

// ragdoll bones and physics objects the same way
void RestorePhysics(PPCContext& ctx);
void ShowPhysics(PPCContext& ctx);

}  // namespace cod3
