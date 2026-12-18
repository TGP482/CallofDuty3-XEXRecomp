// A quad's texture is an nglTexture: width, height and at +0x14 the D3D texture SetTexture binds. Each picture gets
// one of its own, its texels linear 8888 in physical memory.
#include "common/achievement_icons.h"

#include <cstring>
#include <map>
#include <mutex>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include "kernel/memory.h"
#include "xam/xam.h"
#include "xdk/hle.h"

using kernel::W32;
using kernel::W8;
using Microsoft::WRL::ComPtr;

namespace {

// nglTexture
constexpr uint32_t kWidth = 0x0;
constexpr uint32_t kHeight = 0x4;
constexpr uint32_t kD3DTexture = 0x14;
constexpr uint32_t kNglTextureBytes = 0x40;
// D3D texture: the six fetch constant dwords at +0x1C
constexpr uint32_t kTextureFetch = 0x1C;
constexpr uint32_t kTextureBytes = 0x34;
// fetch constant: dword 0 type texture and pitch in 32 texel units, 1 format 8888 and the base, 2 size,
// 3 swizzle xyzw, 5 dimension 2D
constexpr uint32_t kFetchTexture = 2;
constexpr uint32_t kPitchShift = 22;
constexpr uint32_t kPitchUnit = 32;
constexpr uint32_t kFormat8888 = 6;
constexpr uint32_t kHeightShift = 13;
constexpr uint32_t kSwizzleXyzw = 0xD10;
constexpr uint32_t kDimension2D = 0x200;

std::mutex g_lock;
std::map<uint32_t, uint32_t> g_textures;  // SPA picture to nglTexture, 0 when it could not be made

bool Decode(const std::vector<uint8_t>& png, std::vector<uint8_t>& bgra, UINT& w, UINT& h) {
    static const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    (void)com;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    if (png.empty()) return false;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    if (SUCCEEDED(hr)) hr = wic->CreateStream(&stream);
    if (SUCCEEDED(hr)) hr = stream->InitializeFromMemory(const_cast<BYTE*>(png.data()), DWORD(png.size()));
    if (SUCCEEDED(hr)) hr = wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &decoder);
    if (SUCCEEDED(hr)) hr = decoder->GetFrame(0, &frame);
    if (SUCCEEDED(hr)) hr = wic->CreateFormatConverter(&converter);
    if (SUCCEEDED(hr)) {
        hr = converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                   WICBitmapPaletteTypeCustom);
    }
    if (SUCCEEDED(hr)) hr = converter->GetSize(&w, &h);
    if (FAILED(hr)) return false;
    bgra.resize(size_t(w) * h * 4);
    return SUCCEEDED(converter->CopyPixels(nullptr, w * 4, UINT(bgra.size()), bgra.data()));
}

// the texels as R, G, B, A bytes in rows of pitch texels
uint32_t MakeTexture(const std::vector<uint8_t>& bgra, uint32_t w, uint32_t h) {
    uint32_t pitch = (w + kPitchUnit - 1) / kPitchUnit * kPitchUnit;
    uint32_t texels = mem::AllocPhysical(pitch * h * 4, 0, 0, 0xFFFFFFFF, 4096);
    uint32_t block = mem::AllocSystem(kNglTextureBytes + kTextureBytes);
    if (!texels || !block) return 0;
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            const uint8_t* p = &bgra[(size_t(y) * w + x) * 4];
            uint32_t at = texels + (y * pitch + x) * 4;
            W8(at, p[2]);
            W8(at + 1, p[1]);
            W8(at + 2, p[0]);
            W8(at + 3, p[3]);
        }
    }
    std::memset(kernel::HostPtr(block), 0, kNglTextureBytes + kTextureBytes);
    uint32_t texture = block + kNglTextureBytes;
    W32(block + kWidth, w);
    W32(block + kHeight, h);
    W32(block + kD3DTexture, texture);
    uint32_t fetch = texture + kTextureFetch;
    W32(fetch, kFetchTexture | (pitch / kPitchUnit) << kPitchShift);
    W32(fetch + 4, mem::PhysicalFromVirtual(texels) | kFormat8888);
    W32(fetch + 8, (w - 1) | (h - 1) << kHeightShift);
    W32(fetch + 12, kSwizzleXyzw);
    W32(fetch + 20, kDimension2D);
    return block;
}

}  // namespace

uint32_t cod3::AchievementTexture(uint32_t image) {
    std::lock_guard lock(g_lock);
    auto it = g_textures.find(image);
    if (it != g_textures.end()) return it->second;
    std::vector<uint8_t> bgra;
    UINT w = 0;
    UINT h = 0;
    uint32_t texture = Decode(xam::AchievementImage(image), bgra, w, h) ? MakeTexture(bgra, w, h) : 0;
    g_textures[image] = texture;
    return texture;
}
