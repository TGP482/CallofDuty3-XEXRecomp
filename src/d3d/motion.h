// Motion vectors of the level's view, for TAA and FSR 3. The title marks where the view starts, where the world's own
// camera takes over from the view weapon's and where the view ends with clears no D3DCLEAR value uses; the render
// thread matches each draw to last frame's and runs its vertex constants again where the draw moved
#pragma once
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

#include "gpu/state.h"

namespace gpu {

constexpr uint32_t kClearMotionBegin = 0x400;
constexpr uint32_t kClearMotionCamera = 0x800;
constexpr uint32_t kClearMotionEnd = 0x1000;
constexpr float kNoMotion = 32768;  // the drawn motion's clear and a still draw's: the depth is reprojected there

// a draw that writes its colour unblended and tests depth, or a depth tested one blended by its alpha (foliage):
// RB_DEPTHCONTROL and RB_BLENDCONTROL0
bool WritesMotion(bool colour, uint32_t depth_control, uint32_t blend);
bool WritesMotion(const State& s);
// a shader such a draw of the view may use
bool MayMove(ShaderStage stage, const ShaderInfo& info);

// a perspective camera, distances in title units
struct Lens {
    float near_plane = 0;
    float far_plane = 0;
    float fov_y = 0;  // radians
};

// b6 of a motion draw
struct MotionConstants {
    float reproject[16];
    uint32_t prev;  // 0 left to the depth's reprojection, 1 run over the previous constants
    uint32_t unused[3];
};

// last frame's world draws by signature and object position, with the vertex constant blocks their shaders read
class MotionHistory {
public:
    struct Draw {
        uint64_t signature = 0;
        float pos[3] = {};
        bool placed = false;
        bool taken = false;
        bool matched = false;
        bool moving = false;  // seen at another position, so a match may lie near it rather than on it
        uint32_t at = 0;  // first block in blocks
        uint64_t read[2] = {};
        uint32_t next = UINT32_MAX;  // the next draw of its signature
        uint32_t next_here = UINT32_MAX;  // the next of its signature at its position
    };

    void Begin();
    // the blocks read marks, from the title's big endian bank; pos null for a draw without an object position
    Draw& Record(uint64_t signature, const float* pos, const uint64_t (&read)[2], const uint8_t* be);
    // last frame's draw for a placed one, null when none: of its signature, at its position or, for one that moves,
    // near it, the one whose constants are nearest, since instances of one mesh share both and differ only in their
    // constants. A copy that only came into view must not take a still neighbour's place
    const Draw* Match(Draw& now);
    // a draw's blocks at their places in a 4 KB bank
    void Copy(const Draw& d, uint8_t* bank) const;
    // true when now's blocks are last's, bar the ones skip marks
    bool Same(const Draw& now, const Draw& last, const uint64_t (&skip)[2]) const;
    // a block of one of last frame's draws as kept, null when its shader reads none there
    const uint8_t* LastBlock(const Draw& last, uint32_t block) const;

private:
    // a signature's draws in draw order; kept across frames, so only a frame's own count
    struct Chain {
        uint32_t first = 0;
        uint32_t last = 0;
        uint32_t frame = 0;
        uint64_t varying[2] = {};  // a bit per block of the draws' own, set where they differ
        // kept across frames: two draws at one position (terrain sectors), so it names no object; ever two in a frame
        bool shared = false;
        bool multi = false;
    };
    // a signature at one position, so draws there are found without walking its chain
    struct Spot {
        uint64_t signature = 0;
        uint32_t pos[3] = {};
        bool operator==(const Spot&) const = default;
    };
    struct SpotHash {
        size_t operator()(const Spot& s) const;
    };
    struct SpotDraws {
        uint32_t first = 0;
        uint32_t last = 0;
    };
    // false for a position that is not finite, which equals no other
    static bool SpotOf(uint64_t signature, const float (&pos)[3], Spot& out);
    static void MarkVarying(Chain& c, const uint8_t* first, const uint8_t* draw, size_t blocks);
    Draw* Nearest(const Draw& now, const Chain& c, bool here);
    void MarkStarted();
    struct Frame {
        std::vector<Draw> draws;
        std::vector<uint8_t> blocks;
        std::unordered_map<uint64_t, Chain> by_signature;
        std::unordered_map<Spot, SpotDraws, SpotHash> at_spot;
        uint32_t frame = 0;
    };
    Frame frames_[2];
    int now_ = 0;
};

// the level's view between its marks, as each renderer follows it: which draws write motion, the world's camera by
// its draws' vote, and each draw matched to last frame's
class MotionView {
public:
    // the view's targets as s binds them
    void Begin(const State& s);
    void EnterWorld(const State& s);  // the world's own camera from here
    // the state to end the view with: the world's own when s has moved on to other targets
    const State& Ending(const State& s) const { return in_world_ && !Holds(s) ? world_ : s; }
    bool open() const { return open_; }
    // drawn into the view's targets while it is open
    bool Holds(const State& s) const;
    // a draw of the view that writes motion
    bool Draws(const State& s, const DrawArgs& a) const;
    // last frame's draw for one that moved since; null for one that stood still or is new, which the depth's
    // reprojection takes. In draw order
    const MotionHistory::Draw* Match(const State& s, const DrawArgs& a);
    // last's vertex constant blocks at their places in a 4 KB bank
    void Copy(const MotionHistory::Draw& last, uint8_t* bank) const { history_.Copy(last, bank); }
    // closes the view. Row major: a title clip position to last frame's, for what stood still; false, and identity,
    // without the camera of both frames
    bool End(float reproject[16]);
    void Drop() { open_ = false; }  // a view whose end never came

    uint32_t draws = 0;
    uint32_t moved = 0;  // of those, run over last frame's constants
    uint32_t votes = 0;
    Lens lens;  // the world's camera, as of End

private:
    void Vote(const uint8_t* rows);
    bool StoodStill(const ShaderInfo& vs, const MotionHistory::Draw& now, const MotionHistory::Draw& last) const;

    bool open_ = false;
    bool in_world_ = false;
    State world_;  // as the world began, for its registers
    bool has_last_ = false;  // last frame's camera is known
    uint32_t surface_info_ = 0;  // RB_SURFACE_INFO and RB_DEPTH_INFO, which the view's draws share
    uint32_t depth_info_ = 0;
    uint8_t camera_[64] = {};  // the camera rows most of the world's draws hold, as the title keeps them
    float last_rows_[16] = {};  // last frame's camera rows
    float last_clip_[16] = {};  // and its clip matrix
    MotionHistory history_;
};

}  // namespace gpu

namespace d3d {
// on the title's thread, in order with its draws
void MotionBegin(uint32_t dev);
void MotionCamera(uint32_t dev);
void MotionEnd(uint32_t dev);
}  // namespace d3d
