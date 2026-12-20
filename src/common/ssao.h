// what Ambient Occlusion needs of the game's view
#pragma once

namespace cod3 {

// render thread: the view's tan x, tan y, near and far; false outside a level
bool SsaoView(float view[4]);

// guest thread, once the frame's view is set: keeps its fov for the render thread
void LatchSsaoView();

}  // namespace cod3
