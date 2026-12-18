#include "common/console.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <deque>
#include <mutex>
#include <string_view>
#include <utility>

#include <imgui.h>

#include "app/app.h"
#include "common/keys.h"
#include "common/menu.h"
#include "common/panel_colors.h"
#include "common/settings.h"

namespace cod3::console {

namespace {

constexpr size_t kMaxLines = 1024;
constexpr size_t kMaxHistory = 32;
constexpr int kLineLength = 256;
constexpr float kHeight = 0.5f;  // of the screen

std::atomic<bool> g_open{false};
std::atomic<bool> g_want_names{false};

// shared with the guest thread
std::mutex g_lock;
std::deque<std::string> g_lines;
std::string g_partial;  // printed without its newline yet
bool g_scroll_down = false;
std::vector<std::string> g_commands;
std::vector<std::string> g_names;

// render thread
std::vector<std::string> g_history;
int g_recalled = -1;
char g_input[kLineLength];
bool g_key_was_held = false;

// ^ and the character after it pick a colour in the game's texts
std::string StripColours(std::string_view s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '^' && i + 1 < s.size() && s[i + 1] != '^') i++;
        else out += s[i];
    }
    return out;
}

void AddLine(std::string line) {
    g_lines.push_back(std::move(line));
    if (g_lines.size() > kMaxLines) g_lines.pop_front();
    g_scroll_down = true;
}

bool KeyHeld() {
    return keys::Pressed(keys::Key(keys::kConsole, 0)) || keys::Pressed(keys::Key(keys::kConsole, 1));
}

void SetOpen(bool open) {
    if (g_open == open) return;
    g_open = open;
    keys::SpendAll();
    if (open) g_want_names = true;
}

// a press toggles it while the window is in front and nothing waits for a key to bind
void UpdateToggle() {
    bool held = KeyHeld();
    bool pressed = held && !g_key_was_held;
    g_key_was_held = held;
    if (!Get().enable_console) return SetOpen(false);
    bool in_front = GetForegroundWindow() == static_cast<HWND>(app::Window());
    if (pressed && in_front && !MenuOpen() && !keys::Taken()) SetOpen(!g_open);
}

bool SameText(std::string_view a, std::string_view b) {
    auto same = [](char x, char y) { return std::tolower(uint8_t(x)) == std::tolower(uint8_t(y)); };
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), same);
}

// the first word completed from the game's names, the choices printed when there are several
void Complete(ImGuiInputTextCallbackData* data) {
    std::string_view typed(data->Buf, size_t(data->BufTextLen));
    size_t start = typed.find_first_not_of("/\\ ");
    if (start == std::string_view::npos || typed.find(' ', start) != std::string_view::npos) return;
    std::string_view word = typed.substr(start);
    std::lock_guard lock(g_lock);
    std::vector<std::string> found;
    for (const std::string& name : g_names)
        if (name.size() >= word.size() && SameText(std::string_view(name).substr(0, word.size()), word))
            found.push_back(name);
    if (found.empty()) return;
    std::sort(found.begin(), found.end());
    found.erase(std::unique(found.begin(), found.end()), found.end());
    std::string shared = found[0];
    for (const std::string& name : found) {
        size_t n = 0;
        while (n < shared.size() && n < name.size() && SameText(shared.substr(n, 1), name.substr(n, 1))) n++;
        shared.resize(n);
    }
    if (found.size() > 1) {
        AddLine("]" + std::string(typed));
        for (const std::string& name : found) AddLine("    " + name);
    } else {
        shared += ' ';
    }
    data->DeleteChars(int(start), data->BufTextLen - int(start));
    data->InsertChars(int(start), shared.c_str());
}

void Recall(ImGuiInputTextCallbackData* data) {
    int count = int(g_history.size());
    if (!count) return;
    if (data->EventKey == ImGuiKey_UpArrow) g_recalled = g_recalled < 0 ? count - 1 : std::max(g_recalled - 1, 0);
    else if (g_recalled >= 0) g_recalled = g_recalled + 1 < count ? g_recalled + 1 : -1;
    data->DeleteChars(0, data->BufTextLen);
    if (g_recalled >= 0) data->InsertChars(0, g_history[size_t(g_recalled)].c_str());
}

int OnInput(ImGuiInputTextCallbackData* data) {
    switch (data->EventFlag) {
        case ImGuiInputTextFlags_CallbackCharFilter:
            return KeyHeld();  // the console key types nothing
        case ImGuiInputTextFlags_CallbackCompletion:
            Complete(data);
            break;
        case ImGuiInputTextFlags_CallbackHistory:
            Recall(data);
            break;
    }
    return 0;
}

// echoed, kept for Up and Down and run with or without a leading slash
void Submit() {
    std::string line = g_input;
    g_input[0] = 0;
    g_recalled = -1;
    std::lock_guard lock(g_lock);
    AddLine("]" + line);
    size_t start = line.find_first_not_of("/\\ ");
    if (start == std::string::npos) return;
    line.erase(0, start);
    if (g_history.empty() || g_history.back() != line) g_history.push_back(line);
    if (g_history.size() > kMaxHistory) g_history.erase(g_history.begin());
    g_commands.push_back(line);
}

void DrawLines() {
    float page = ImGui::GetWindowHeight() * 0.5f;
    if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) ImGui::SetScrollY(ImGui::GetScrollY() - page);
    if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) ImGui::SetScrollY(ImGui::GetScrollY() + page);
    std::lock_guard lock(g_lock);
    ImGuiListClipper clipper;
    clipper.Begin(int(g_lines.size()));
    while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
            ImGui::TextUnformatted(g_lines[size_t(i)].c_str());
        }
    }
    if (!g_partial.empty()) ImGui::TextUnformatted(g_partial.c_str());
    if (g_scroll_down) ImGui::SetScrollHereY(1.0f);
    g_scroll_down = false;
}

void DrawWindow() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(vp->Size.x, vp->Size.y * kHeight), ImGuiCond_Always);
    for (const auto& [col, color] : kPanelColors) ImGui::PushStyleColor(col, color);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                        ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("##console", nullptr, kFlags)) {
        ImGui::BeginChild("##lines", ImVec2(0, -ImGui::GetFrameHeightWithSpacing()));
        DrawLines();
        ImGui::EndChild();
        ImGui::TextUnformatted("]");
        ImGui::SameLine(0, 0);
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        constexpr ImGuiInputTextFlags kInput = ImGuiInputTextFlags_EnterReturnsTrue |
                                               ImGuiInputTextFlags_CallbackCharFilter |
                                               ImGuiInputTextFlags_CallbackCompletion |
                                               ImGuiInputTextFlags_CallbackHistory;
        if (ImGui::InputText("##input", g_input, sizeof(g_input), kInput, OnInput)) {
            Submit();
            ImGui::SetKeyboardFocusHere(-1);
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(int(std::size(kPanelColors)));
}

}  // namespace

bool Open() { return g_open.load(std::memory_order_relaxed); }

void Draw() {
    UpdateToggle();
    if (!Open()) return;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) return SetOpen(false);
    DrawWindow();
}

void Print(const std::string& text) {
    std::lock_guard lock(g_lock);
    g_partial += StripColours(text);
    for (size_t end; (end = g_partial.find('\n')) != std::string::npos; g_partial.erase(0, end + 1))
        AddLine(g_partial.substr(0, end));
}

std::vector<std::string> TakeCommands() {
    std::lock_guard lock(g_lock);
    return std::exchange(g_commands, {});
}

bool WantsNames() { return g_want_names.exchange(false); }

void SetNames(std::vector<std::string> names) {
    std::lock_guard lock(g_lock);
    g_names = std::move(names);
}

}  // namespace cod3::console
