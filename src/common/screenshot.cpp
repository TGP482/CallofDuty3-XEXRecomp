// Call of Duty 2's screenshot command: a JPEG at quality 90 named by the first free number, "Wrote" in the console.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <array>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>

#include "app/app.h"
#include "common/console.h"
#include "common/keys.h"
#include "common/screenshot.h"
#include "core/log.h"

using Microsoft::WRL::ComPtr;

namespace cod3 {

namespace {

constexpr int kMaxShots = 10000;
constexpr float kQuality = 0.9f;

std::atomic<bool> g_wanted{false};

std::string ShotName(int n) {
    char name[32];
    std::snprintf(name, sizeof(name), "shot%04d.jpg", n);
    return name;
}

// the first free number from the last one taken, the last name once all are
std::string FreeShot(const std::filesystem::path& dir) {
    static int next = 0;
    std::error_code ec;
    while (next < kMaxShots - 1 && std::filesystem::exists(dir / ShotName(next), ec)) next++;
    return ShotName(next < kMaxShots - 1 ? next++ : next);
}

// the front fetch's component order, as the blit to the window applies it
void Swizzle(std::vector<uint8_t>& bgra, const std::array<uint8_t, 4>& swizzle) {
    for (size_t i = 0; i < bgra.size(); i += 4) {
        uint8_t* p = &bgra[i];
        const uint8_t rgba[6] = {p[2], p[1], p[0], p[3], 0, 255};
        p[0] = rgba[swizzle[2]];
        p[1] = rgba[swizzle[1]];
        p[2] = rgba[swizzle[0]];
    }
}

bool WriteJpeg(const std::filesystem::path& path, uint32_t w, uint32_t h, std::vector<uint8_t>& bgra) {
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmap> bitmap;
    ComPtr<IWICBitmapSource> bgr;
    ComPtr<IWICStream> file;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> options;
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    if (SUCCEEDED(hr)) {
        hr = wic->CreateBitmapFromMemory(w, h, GUID_WICPixelFormat32bppBGRA, w * 4, UINT(bgra.size()), bgra.data(),
                                         &bitmap);
    }
    if (SUCCEEDED(hr)) hr = WICConvertBitmapSource(GUID_WICPixelFormat24bppBGR, bitmap.Get(), &bgr);
    if (SUCCEEDED(hr)) hr = wic->CreateStream(&file);
    if (SUCCEEDED(hr)) hr = file->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
    if (SUCCEEDED(hr)) hr = wic->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &encoder);
    if (SUCCEEDED(hr)) hr = encoder->Initialize(file.Get(), WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr)) hr = encoder->CreateNewFrame(&frame, &options);
    if (SUCCEEDED(hr)) {
        PROPBAG2 quality{};
        quality.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
        VARIANT value;
        VariantInit(&value);
        value.vt = VT_R4;
        value.fltVal = kQuality;
        hr = options->Write(1, &quality, &value);
    }
    if (SUCCEEDED(hr)) hr = frame->Initialize(options.Get());
    if (SUCCEEDED(hr)) hr = frame->SetSize(w, h);
    if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&format);
    if (SUCCEEDED(hr)) hr = frame->WriteSource(bgr.Get(), nullptr);
    if (SUCCEEDED(hr)) hr = frame->Commit();
    if (SUCCEEDED(hr)) hr = encoder->Commit();
    return SUCCEEDED(hr);
}

}  // namespace

void UpdateScreenshotKey(bool playing) {
    static bool held = false;
    bool down = playing && keys::Held(keys::kScreenshot);
    if (down && !held) g_wanted = true;
    held = down;
}

bool TakeScreenshot() { return g_wanted.exchange(false); }

void SaveScreenshot(uint32_t w, uint32_t h, std::vector<uint8_t> bgra, const uint8_t swizzle[4]) {
    if (bgra.size() != size_t(w) * h * 4) return;
    std::filesystem::path dir = app::ExeDir() / "screenshots";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    std::string name = FreeShot(dir);
    std::array<uint8_t, 4> order{swizzle[0], swizzle[1], swizzle[2], swizzle[3]};
    std::thread([dir, name, w, h, order, px = std::move(bgra)]() mutable {
        Swizzle(px, order);
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (WriteJpeg(dir / name, w, h, px)) {
            console::Print("Wrote screenshots/" + name + "\n");
        } else {
            console::Print("ScreenShot: Couldn't create a file\n");
            LOGE("screenshot: %s not written", name.c_str());
        }
        CoUninitialize();
    }).detach();
}

}  // namespace cod3
