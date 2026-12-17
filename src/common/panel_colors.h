// the F10 panel's colours, the main menu's cream text, gold button labels and gold lines
#pragma once
#include <utility>

#include <imgui.h>

namespace cod3 {

inline constexpr ImVec4 kPanelBg{0.047f, 0.039f, 0.031f, 0.94f};
inline constexpr ImVec4 kBorder{0.682f, 0.557f, 0.365f, 0.80f};
inline constexpr ImVec4 kText{0.667f, 0.616f, 0.529f, 1.0f};
inline constexpr ImVec4 kLitText{0.047f, 0.039f, 0.031f, 1.0f};
inline constexpr ImVec4 kHighlight{0.682f, 0.557f, 0.365f, 1.0f};
inline constexpr ImVec4 kHeading{0.682f, 0.557f, 0.365f, 1.0f};
inline constexpr ImVec4 kDim{0.502f, 0.455f, 0.388f, 1.0f};  // the menu's unselected rows
inline constexpr ImVec4 kTab{0.282f, 0.227f, 0.082f, 1.0f};
inline constexpr ImVec4 kTabHovered{0.482f, 0.392f, 0.224f, 1.0f};  // halfway between tab and highlight
inline constexpr ImVec4 kButton{0.282f, 0.227f, 0.082f, 1.0f};
inline constexpr ImVec4 kButtonHovered{0.482f, 0.392f, 0.224f, 1.0f};
inline constexpr ImVec4 kLine{0.682f, 0.557f, 0.365f, 0.35f};

inline constexpr std::pair<ImGuiCol, ImVec4> kPanelColors[] = {
    {ImGuiCol_WindowBg, kPanelBg}, {ImGuiCol_Border, kBorder}, {ImGuiCol_Text, kText},
    {ImGuiCol_Header, kHighlight}, {ImGuiCol_HeaderHovered, kHighlight}, {ImGuiCol_HeaderActive, kHighlight},
    {ImGuiCol_Button, kButton}, {ImGuiCol_ButtonHovered, kButtonHovered}, {ImGuiCol_ButtonActive, kButtonHovered},
    {ImGuiCol_FrameBg, kTab}, {ImGuiCol_FrameBgHovered, kTabHovered}, {ImGuiCol_FrameBgActive, kHighlight},
    {ImGuiCol_ScrollbarGrab, kHighlight}, {ImGuiCol_ScrollbarGrabHovered, kButtonHovered},
    {ImGuiCol_ScrollbarGrabActive, kHeading}, {ImGuiCol_Separator, kLine}, {ImGuiCol_NavHighlight, kText},
    {ImGuiCol_TextSelectedBg, kButtonHovered}, {ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0)},
};

}  // namespace cod3
