// The game's materials write their render state, shader constants and textures into the GPU's command ring themselves,
// past Direct3D. Here they go to the host's Direct3D, whose draws use them as the GPU would.
#include <cstring>
#include <iterator>

#include "common/image.h"
#include "common/objective_glow.h"
#include "xdk/d3d9.h"
#include "xdk/hle.h"

using kernel::HostPtr;
using kernel::R32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_MaterialTextures));

namespace {

using cod3::ByImage;

constexpr uint32_t kDevice = ByImage(0x8290F24C, 0x82A8C0FC);  // the device drawing
constexpr uint32_t kView = ByImage(0x8290E9AC, 0x82A8C134);    // the view it draws

// a material's prepared render state, and the bits of it the view lets through
constexpr uint32_t kMaterialState = 0xDC;
constexpr uint32_t kViewMask = 0x14;

// what a shader stage reads: constants, four at a time, then textures. An entry names one of the sources handed in
// and an offset in it
constexpr uint32_t kConstantCount = 0x8;
constexpr uint32_t kFirstConstant = 0x1C;  // in floats, the pixel stage's after the vertex stage's 256
constexpr uint32_t kConstants = 0x20;
constexpr uint32_t kTextureCount = 0x34;
constexpr uint32_t kTextures = 0x38;
constexpr uint32_t kConstantEntry = 0x8;
constexpr uint32_t kTextureEntry = 0x30;
constexpr uint32_t kTextureRegister = 0x10;  // then the sampler's bits of the fetch constant

// the device's 64 bit words of changed state
constexpr uint32_t kChangedConstants = 0x0;  // vertex then pixel
constexpr uint32_t kChangedFetches = 0x10;
constexpr uint32_t kChanged2100 = 0x18;
constexpr uint32_t kChanged2200 = 0x10;

// a render state register and its value in a material's prepared state
struct StateRegister {
    uint32_t number;
    uint32_t value;
};
constexpr StateRegister kMasked[] = {{0x2200, 0x34}, {0x2201, 0x38}, {0x2202, 0x3C}};  // depth, blend, colour control
constexpr StateRegister kPlain[] = {{0x2205, 0x44}, {0x2108, 0x54}, {0x210D, 0x5C}, {0x210E, 0x60}};

const uint32_t* Words(uint32_t at) { return static_cast<const uint32_t*>(HostPtr(at)); }

// value in guest order
void SendRegister(uint32_t number, uint32_t value) {
    d3d::StatePart part;
    part.bytes = 4;
    if (number >= 0x2200) {
        uint32_t index = number - 0x2200;
        part.at = XDK_Device_Reg2200 + index * 4;
        part.dirty_at = kChanged2200;
        part.dirty = 1ull << (11 - index);
    } else {
        uint32_t index = number - 0x2100;
        part.at = XDK_Device_Reg2100 + index * 4;
        part.dirty_at = kChanged2100;
        part.dirty = 1ull << (22 - index);
    }
    d3d::SendState(R32(kDevice), part, &value);
}

void SendRenderState(uint32_t state) {
    const uint32_t* mask = Words(R32(kView) + kViewMask);
    for (size_t i = 0; i < std::size(kMasked); i++) {
        SendRegister(kMasked[i].number, *Words(state + kMasked[i].value) & mask[i]);
    }
    for (const StateRegister& r : kPlain) SendRegister(r.number, *Words(state + r.value));
}

}  // namespace

// (pass, material): the first draw's state, constants and textures
PPC_FUNC(GUEST(Game_MaterialTextures)) {
    uint32_t material = uint32_t(ctx.r[4]);
    cod3::NoteMaterial(uint32_t(ctx.r[3]), material);
    GUEST_ORIG(Game_MaterialTextures)(ctx, base);
    SendRenderState(R32(material + kMaterialState));
}

// (ring position, stage table, sources): a stage's float constants
PPC_FUNC(GUEST(Game_MaterialConstants)) {
    (void)base;
    constexpr uint32_t kGroup = 4;
    constexpr uint32_t kBytes = 16;
    uint32_t table = uint32_t(ctx.r[4]);
    uint32_t sources = uint32_t(ctx.r[5]);
    uint32_t first = R32(table + kFirstConstant) / 4;
    uint32_t count = R32(table + kConstantCount);
    uint32_t entry = R32(table + kConstants);
    uint32_t hidden = cod3::HiddenTint(table);
    for (uint32_t i = 0; i < count; i += kGroup) {
        uint8_t values[kGroup * kBytes];
        for (uint32_t k = 0; k < kGroup; k++, entry += kConstantEntry) {
            uint32_t from = R32(sources + R32(entry)) + R32(entry + 4);
            if (first + i + k == hidden) std::memset(values + k * kBytes, 0, kBytes);
            else std::memcpy(values + k * kBytes, HostPtr(from), kBytes);
        }
        uint32_t constant = first + i;
        d3d::StatePart part;
        part.at = XDK_Device_VsConstants + constant * kBytes;
        part.bytes = sizeof(values);
        part.dirty_at = kChangedConstants + constant / 256 * 8;
        part.dirty = 1ull << (63 - constant % 256 / kGroup);
        d3d::SendState(R32(kDevice), part, values);
    }
}

// (ring position, samplers, stage table, sources): a stage's textures
PPC_FUNC(GUEST(Game_MaterialState)) {
    (void)base;
    constexpr uint32_t kFetchWords = 6;
    constexpr uint32_t kFirstFetchRegister = 0x4800;
    uint32_t table = uint32_t(ctx.r[5]);
    uint32_t sources = uint32_t(ctx.r[6]);
    uint32_t count = R32(table + kTextureCount);
    uint32_t entry = R32(table + kTextures);
    for (uint32_t i = 0; i < count; i++, entry += kTextureEntry) {
        // a word, then the texture's bits of the fetch constant
        const uint32_t* texture = Words(R32(sources + R32(entry) * 4) + R32(entry + 4));
        const uint32_t* sampler = Words(entry + kTextureRegister);
        uint32_t fetch[kFetchWords];
        for (uint32_t k = 0; k < kFetchWords; k++) fetch[k] = texture[k + 1] | sampler[k + 1];
        uint32_t slot = ((R32(entry + kTextureRegister) & 0xFFFF) - kFirstFetchRegister) / kFetchWords;
        d3d::StatePart part;
        part.at = XDK_Device_FetchConstants + slot * sizeof(fetch);
        part.bytes = sizeof(fetch);
        part.dirty_at = kChangedFetches;
        part.dirty = 1ull << (43 - slot);
        d3d::SendState(R32(kDevice), part, fetch);
    }
}
