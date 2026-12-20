// Call of Duty 2's screenshot key: the picture presented saved as screenshots\shotNNNN.jpg beside the exe
#pragma once
#include <cstdint>
#include <vector>

namespace cod3 {

void UpdateScreenshotKey(bool playing);  // guest thread, binds only act in play as in Call of Duty 2

// render thread
bool TakeScreenshot();  // the key was pressed since the last call
void SaveScreenshot(uint32_t w, uint32_t h, std::vector<uint8_t> bgra, const uint8_t swizzle[4]);  // the fetch's

}  // namespace cod3
