#include "d3d/motion.h"

#include <bit>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <utility>

#include "gpu/compiler.h"
#include "gpu/shader_object.h"

namespace gpu {

namespace {

constexpr uint32_t kBlock = 32;       // two constants, a bit of ShaderInfo::constants
// vertex constants every world shader shares: c12 to c15 the world to clip rows, c16 to c18 an object's place or its
// first bone's, translation in w
constexpr uint32_t kCameraRow = 12;
constexpr uint32_t kCameraBytes = 64;
constexpr uint32_t kPlaceRow = 16;
constexpr uint64_t kCameraBlocks[2] = {3ull << (kCameraRow / 2), 0};  // as ShaderInfo::constants marks them

float BeFloat(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return std::bit_cast<float>(__builtin_bswap32(v));
}
constexpr float kMatchRadius = 32.0f;  // world units, farther than an object moves in a frame

float Distance2(const float a[3], const float b[3]) {
    float x = a[0] - b[0];
    float y = a[1] - b[1];
    float z = a[2] - b[2];
    return x * x + y * y + z * z;
}

// row major, Gauss Jordan with partial pivoting; false when singular
bool InvertMatrix(const double m[4][4], double out[4][4]) {
    double a[4][8];
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            a[r][c] = m[r][c];
            a[r][c + 4] = r == c ? 1 : 0;
        }
    }
    for (int c = 0; c < 4; c++) {
        int pivot = c;
        for (int r = c + 1; r < 4; r++) {
            if (std::fabs(a[r][c]) > std::fabs(a[pivot][c])) pivot = r;
        }
        if (std::fabs(a[pivot][c]) < 1e-12) return false;
        std::swap(a[c], a[pivot]);
        double inv = 1 / a[c][c];
        for (double& v : a[c]) v *= inv;
        for (int r = 0; r < 4; r++) {
            if (r == c) continue;
            double f = a[r][c];
            for (int k = 0; k < 8; k++) a[r][k] -= f * a[c][k];
        }
    }
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) out[r][c] = a[r][c + 4];
    }
    return true;
}

bool InvertMatrix(const float m[16], double out[4][4]) {
    double in[4][4];
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) in[r][c] = m[r * 4 + c];
    }
    return InvertMatrix(in, out);
}

// row major: a clip position this frame to last frame's, for what stood still. In doubles: far from the world origin
// floats leave a still camera drifting pixels a frame
bool Reprojection(const float now[16], const float last[16], float out[16]) {
    double inv[4][4];
    if (!InvertMatrix(now, inv)) return false;
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            double v = 0;
            for (int k = 0; k < 4; k++) v += inv[r][k] * last[k * 4 + c];
            out[r * 4 + c] = float(v);
        }
    }
    return true;
}

float Dot3(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// from the world to clip rows x, y, z, w: z = a * w + c, 1 at the near plane and 0 at the far one
Lens LensOf(const float rows[16]) {
    const float* y = rows + 4;
    const float* z = rows + 8;
    const float* w = rows + 12;
    float ww = Dot3(w, w);
    float a = Dot3(z, w) / ww;
    float c = z[3] - a * w[3];
    Lens l;
    l.near_plane = c / (1 - a);
    l.far_plane = a < 0 ? -c / a : FLT_MAX;
    l.fov_y = 2 * std::atan(std::sqrt(ww / Dot3(y, y)));
    return l;
}

}  // namespace

size_t MotionHistory::SpotHash::operator()(const Spot& s) const {
    uint64_t h = s.signature;
    for (uint32_t p : s.pos) h = (h ^ p) * 0x9E3779B97F4A7C15ull;
    return size_t(h ^ h >> 32);
}

bool MotionHistory::SpotOf(uint64_t signature, const float (&pos)[3], Spot& out) {
    out.signature = signature;
    for (uint32_t i = 0; i < 3; i++) {
        if (!std::isfinite(pos[i])) return false;
        out.pos[i] = std::bit_cast<uint32_t>(pos[i] + 0.0f);  // -0 as +0, as Distance2 sees them
    }
    return true;
}

// the blocks a chain's draw differs from its first in
void MotionHistory::MarkVarying(Chain& c, const uint8_t* first, const uint8_t* draw, size_t blocks) {
    for (size_t k = 0; k < blocks; k++) {
        if (std::memcmp(first + k * kBlock, draw + k * kBlock, kBlock)) c.varying[k / 64] |= 1ull << (k % 64);
    }
}

void MotionHistory::Begin() {
    constexpr size_t kStaleSignatures = 8;  // signatures kept per draw before the table starts over
    MarkStarted();
    now_ ^= 1;
    Frame& f = frames_[now_];
    if (f.by_signature.size() > kStaleSignatures * (f.draws.size() + 64)) f.by_signature.clear();
    f.draws.clear();
    f.blocks.clear();
    f.at_spot.clear();
    f.frame++;
}

// summed distance of two draws' constants over the blocks marked, given up once past limit
float Gap(const uint8_t* a, const uint8_t* b, const uint64_t (&blocks)[2], float limit) {
    float sum = 0;
    for (uint32_t w = 0; w < 2; w++) {
        for (uint64_t m = blocks[w]; m && sum < limit; m &= m - 1) {
            size_t at = (w * 64 + size_t(std::countr_zero(m))) * kBlock;
            for (size_t i = 0; i < kBlock && sum < limit; i += 4) {
                float x;
                float y;
                std::memcpy(&x, a + at + i, 4);
                std::memcpy(&y, b + at + i, 4);
                sum += std::fabs(x - y);
            }
        }
    }
    return sum;
}

// of last frame's draws in c, the one whose constants are nearest now's: at its position, else moving near it
MotionHistory::Draw* MotionHistory::Nearest(const Draw& now, const Chain& c, bool here) {
    Frame& last = frames_[now_ ^ 1];
    const uint8_t* mine = frames_[now_].blocks.data() + size_t(now.at) * kBlock;
    // a block every candidate shares adds the same to each gap, so only the ones they differ in are compared
    const uint64_t(&varying)[2] = c.varying;
    // a signature never drawn twice in a frame can't take a sibling's place
    bool lone = !c.multi && !frames_[now_].by_signature[now.signature].multi;
    Draw* best = nullptr;
    float best_gap = INFINITY;
    uint32_t i = c.first;
    if (here) {
        Spot spot;
        auto at = SpotOf(now.signature, now.pos, spot) ? last.at_spot.find(spot) : last.at_spot.end();
        if (at == last.at_spot.end()) return nullptr;
        i = at->second.first;
    }
    for (; i != UINT32_MAX; i = here ? last.draws[i].next_here : last.draws[i].next) {
        Draw& d = last.draws[i];
        if (d.taken || !d.placed || d.read[0] != now.read[0] || d.read[1] != now.read[1]) continue;
        float distance = Distance2(d.pos, now.pos);
        bool fits = here ? distance == 0 : (d.moving || lone) && distance <= kMatchRadius * kMatchRadius;
        if (!fits) continue;
        float gap = Gap(mine, last.blocks.data() + size_t(d.at) * kBlock, varying, best_gap);
        if (gap >= best_gap) continue;
        best_gap = gap;
        best = &d;
    }
    return best;
}

const MotionHistory::Draw* MotionHistory::Match(Draw& now) {
    // without a position a draw can't be told from one that reused its buffers: the depth's reprojection takes it
    if (!now.placed) return nullptr;
    Frame& last = frames_[now_ ^ 1];
    auto it = last.by_signature.find(now.signature);
    if (it == last.by_signature.end() || it->second.frame != last.frame) return nullptr;
    bool shared = it->second.shared || frames_[now_].by_signature[now.signature].shared;
    // a shared position matches only a moving draw near it, the rest are left to the depth's reprojection
    Draw* best = shared ? nullptr : Nearest(now, it->second, true);
    if (!best) best = Nearest(now, it->second, false);
    if (!best) return nullptr;
    best->taken = true;
    now.matched = true;
    now.moving = best->moving || Distance2(best->pos, now.pos) > 0;
    return best;
}

// a placed draw left unmatched where one of last frame's went untaken nearby: the same object, started moving
void MotionHistory::MarkStarted() {
    Frame& f = frames_[now_];
    const Frame& last = frames_[now_ ^ 1];
    for (Draw& d : f.draws) {
        if (d.matched || !d.placed) continue;
        auto it = last.by_signature.find(d.signature);
        if (it == last.by_signature.end() || it->second.frame != last.frame) continue;
        for (uint32_t i = it->second.first; i != UINT32_MAX && !d.moving; i = last.draws[i].next) {
            const Draw& old = last.draws[i];
            float distance = Distance2(old.pos, d.pos);
            d.moving = !old.taken && old.placed && distance > 0 && distance <= kMatchRadius * kMatchRadius;
        }
    }
}

MotionHistory::Draw& MotionHistory::Record(uint64_t signature, const float* pos, const uint64_t (&read)[2],
                                           const uint8_t* be) {
    Frame& f = frames_[now_];
    Draw d;
    d.signature = signature;
    d.placed = pos != nullptr;
    if (pos) std::memcpy(d.pos, pos, sizeof(d.pos));
    d.at = uint32_t(f.blocks.size() / kBlock);
    d.read[0] = read[0];
    d.read[1] = read[1];
    size_t blocks = size_t(std::popcount(read[0]) + std::popcount(read[1]));
    f.blocks.resize(f.blocks.size() + blocks * kBlock);
    uint8_t* dst = f.blocks.data() + size_t(d.at) * kBlock;
    for (uint32_t w = 0; w < 2; w++) {
        for (uint64_t m = read[w]; m; m &= m - 1) {
            const uint8_t* src = be + (w * 64 + uint32_t(std::countr_zero(m))) * kBlock;
            for (uint32_t i = 0; i < kBlock; i += 4) {
                uint32_t v;
                std::memcpy(&v, src + i, 4);
                v = __builtin_bswap32(v);
                std::memcpy(dst + i, &v, 4);
            }
            dst += kBlock;
        }
    }
    uint32_t index = uint32_t(f.draws.size());
    Chain& c = f.by_signature[signature];
    if (c.frame == f.frame) {
        f.draws[c.last].next = index;
        c.multi = true;
        MarkVarying(c, f.blocks.data() + size_t(f.draws[c.first].at) * kBlock, f.blocks.data() + size_t(d.at) * kBlock,
                    blocks);
    } else {
        bool shared = c.shared;
        bool multi = c.multi;
        c = {index, index, f.frame};
        c.shared = shared;
        c.multi = multi;
    }
    c.last = index;
    // an unplaced draw keeps a zero position, so one placed at the origin beside it is shared
    Spot spot;
    if (SpotOf(signature, d.pos, spot)) {
        auto [at, added] = f.at_spot.try_emplace(spot, SpotDraws{index, index});
        if (!added) {
            f.draws[at->second.last].next_here = index;
            at->second.last = index;
            c.shared = c.shared || d.placed;
        }
    }
    f.draws.push_back(d);
    return f.draws.back();
}

void MotionHistory::Copy(const Draw& d, uint8_t* bank) const {
    const Frame& last = frames_[now_ ^ 1];
    const uint8_t* src = last.blocks.data() + size_t(d.at) * kBlock;
    for (uint32_t w = 0; w < 2; w++) {
        for (uint64_t m = d.read[w]; m; m &= m - 1) {
            std::memcpy(bank + (w * 64 + uint32_t(std::countr_zero(m))) * kBlock, src, kBlock);
            src += kBlock;
        }
    }
}

bool MotionHistory::Same(const Draw& now, const Draw& last, const uint64_t (&skip)[2]) const {
    const uint8_t* mine = frames_[now_].blocks.data() + size_t(now.at) * kBlock;
    const uint8_t* old = frames_[now_ ^ 1].blocks.data() + size_t(last.at) * kBlock;
    for (uint32_t w = 0; w < 2; w++) {
        for (uint64_t m = now.read[w]; m; m &= m - 1) {
            uint64_t lowest = m & (~m + 1);
            bool compared = !(skip[w] & lowest);
            if (compared && std::memcmp(mine, old, kBlock)) return false;
            mine += kBlock;
            old += kBlock;
        }
    }
    return true;
}

const uint8_t* MotionHistory::LastBlock(const Draw& last, uint32_t block) const {
    uint32_t word = block / 64;
    uint64_t bit = 1ull << (block % 64);
    if (!(last.read[word] & bit)) return nullptr;
    size_t before = size_t(std::popcount(last.read[word] & (bit - 1)));
    if (word) before += size_t(std::popcount(last.read[0]));
    return frames_[now_ ^ 1].blocks.data() + (size_t(last.at) + before) * kBlock;
}

bool WritesMotion(bool colour, uint32_t depth_control, uint32_t blend) {
    constexpr uint32_t kOpaque = 0x00010001;
    constexpr uint32_t kAlphaBlend = 0x07060706;  // src alpha, one minus src alpha
    bool tested = depth_control >> 1 & 1;
    blend &= 0x1FFF1FFF;
    return colour && tested && (blend == kOpaque || blend == kAlphaBlend);
}

bool WritesMotion(const State& s) {
    bool colour = s.ps && (s.ps->info.exports & 1) && (s.Reg(kRbColorMask) & 0xF);
    return WritesMotion(colour, s.Reg(kRbDepthControl), s.Reg(kRbBlendControl0));
}

bool MayMove(ShaderStage stage, const ShaderInfo& info) {
    return stage == ShaderStage::Pixel ? info.exports & 1 : info.constants[0] >> (kCameraRow / 2) & 1;
}

void MotionView::Begin(const State& s) {
    history_.Begin();
    surface_info_ = s.Reg(kRbSurfaceInfo);
    depth_info_ = s.Reg(kRbDepthInfo);
    in_world_ = false;
    draws = 0;
    moved = 0;
    votes = 0;
    open_ = true;
}

void MotionView::EnterWorld(const State& s) {
    world_ = s;
    in_world_ = true;
    votes = 0;
}

bool MotionView::Holds(const State& s) const {
    return open_ && s.Reg(kRbSurfaceInfo) == surface_info_ && s.Reg(kRbDepthInfo) == depth_info_;
}

bool MotionView::Draws(const State& s, const DrawArgs& a) const {
    if (!s.vs || !s.consts || !s.fetch || !a.count) return false;
    return Holds(s) && WritesMotion(s);
}

// a majority vote: the rows more than half of the world's draws hold are left standing
void MotionView::Vote(const uint8_t* rows) {
    if (votes && std::memcmp(rows, camera_, kCameraBytes) == 0) {
        votes++;
    } else if (votes) {
        votes--;
    } else {
        std::memcpy(camera_, rows, kCameraBytes);
        votes = 1;
    }
}

// a draw placed by the world's camera whose other position constants are last frame's: the depth's reprojection puts
// it where a run over last frame's constants would
bool MotionView::StoodStill(const ShaderInfo& vs, const MotionHistory::Draw& now,
                            const MotionHistory::Draw& last) const {
    bool by_camera = (vs.position[0] & kCameraBlocks[0]) == kCameraBlocks[0];
    if (!by_camera || !has_last_) return false;
    const uint8_t* rows = history_.LastBlock(last, kCameraRow / 2);
    if (std::memcmp(rows, last_rows_, kCameraBytes) != 0) return false;
    const uint64_t skip[2] = {~vs.position[0] | kCameraBlocks[0], ~vs.position[1] | kCameraBlocks[1]};
    return history_.Same(now, last, skip);
}

const MotionHistory::Draw* MotionView::Match(const State& s, const DrawArgs& a) {
    const ShaderInfo& vs = s.vs->info;
    uint64_t stream = 0;
    uint64_t first = 0;
    if (!vs.fetches.empty() && a.streams) {
        stream = uint64_t(uintptr_t(a.streams[0].data));
        first = a.streams[0].first;
    }
    const uint64_t parts[6] = {uint64_t(uintptr_t(s.vs)), uint64_t(uintptr_t(a.indices)),
                               uint64_t(a.count) << 32 | a.start, uint64_t(uint32_t(a.base_vertex)), stream, first};
    uint64_t signature = Hash64(parts, sizeof(parts));
    auto reads = [&](uint32_t constant) { return vs.constants[constant / 128] >> (constant / 2 % 64) & 1; };
    bool has_camera = reads(kCameraRow) && reads(kCameraRow + 2);
    if (in_world_ && has_camera) Vote(s.consts + kCameraRow * 16);
    bool placed = reads(kPlaceRow) && reads(kPlaceRow + 2);
    float pos[3] = {};
    for (uint32_t i = 0; i < 3 && placed; i++) pos[i] = BeFloat(s.consts + (kPlaceRow + i) * 16 + 12);
    MotionHistory::Draw& now = history_.Record(signature, placed ? pos : nullptr, vs.constants, s.consts);
    const MotionHistory::Draw* last = history_.Match(now);
    draws++;
    if (!last || StoodStill(vs, now, *last)) return nullptr;
    moved++;
    return last;
}

bool MotionView::End(float reproject[16]) {
    open_ = false;
    float rows[16];
    float clip[16];
    for (uint32_t i = 0; i < 16; i++) rows[i] = BeFloat(camera_ + i * 4);
    // the title's rows multiply a column, so they are the row vector matrix's columns
    for (uint32_t r = 0; r < 4; r++) {
        for (uint32_t col = 0; col < 4; col++) clip[r * 4 + col] = rows[col * 4 + r];
    }
    bool placed = votes != 0;
    if (placed) lens = LensOf(rows);
    bool known = placed && has_last_ && Reprojection(clip, last_clip_, reproject);
    if (!known) {
        for (uint32_t i = 0; i < 16; i++) reproject[i] = i % 5 == 0 ? 1.0f : 0.0f;
    }
    std::memcpy(last_rows_, rows, sizeof(rows));
    std::memcpy(last_clip_, clip, sizeof(clip));
    has_last_ = placed;
    return known;
}

}  // namespace gpu
