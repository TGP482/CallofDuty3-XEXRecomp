// the recomp's settings pages on a menu of the game's own, each image says where that menu's parts are; guest thread
#pragma once
#include <cstdint>
#include <span>

#include "common/menu.h"
#include "common/menu_slider.h"

struct PPCContext;

namespace cod3 {

// the bars of the main menu's controls page
inline constexpr const char* kFrontBars[] = {"slot_03_gauge_back", "slot_03_gauge_fill", "slot_03_gauge_edge",
                                             "slot_04_gauge_back", "slot_04_gauge_fill", "slot_04_gauge_edge"};
inline constexpr SliderParts kFrontSlider = {"slot_03_gauge_edge", "slot_03_gauge_back", "slot_03_gauge_fill"};

struct PageLayout {
    uint32_t panel;  // in the menu, as the numbers below; 0 for what it lacks
    int shown;  // lines a list fills
    uint32_t values = 0;  // a menu of value texts beside the page's own
    uint32_t value_text = 0;  // the one the recomp's are copied from
    const char* value_name = nullptr;  // or its name on the panel
    uint32_t arrows = 0;  // a left and a right picture a value
    const char* arrow_names = nullptr;  // or their names, (line from 1, side)
    int arrow_pairs;
    int arrow_line = 0;  // the pair every line's arrows are copied from
    uint32_t help = 0;
    uint32_t selected_text = 0;
    uint32_t instructions = 0;
    const char* title;
    uint32_t title_name;
    uint32_t label_names = 0;  // the rows' own, put back as it closes
    std::span<const char* const> bars;  // hidden while it shows the recomp's
    float frame_bottom = 0;  // the panel's lines from here down frame it, those above split its rows
    int reset_line = -1;  // the game's own Reset, centred below the list; below 0 for none
    SliderParts slider = {};
    void (*leave)(PPCContext& ctx, uint32_t menu);  // closes it, then back to the menu it was opened from
};

void OpenPage(PPCContext& ctx, uint32_t menu, const PageLayout& layout, options::Page page);
void ClosePage(PPCContext& ctx, uint32_t menu);  // the menu as the game made it, its values come back as it opens

void UpdatePage(PPCContext& ctx, uint32_t menu);  // each frame
void MovePage(PPCContext& ctx, uint32_t menu, int step);  // to the row beside it, round from the last to the first
void StepPage(PPCContext& ctx, uint32_t menu, int step);
void PickOnPage(PPCContext& ctx, uint32_t menu);
void BackOnPage(PPCContext& ctx, uint32_t menu);

}  // namespace cod3
