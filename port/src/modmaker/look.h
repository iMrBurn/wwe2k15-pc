// The Mod Maker's look: the launcher's (launcher.cpp, "inspired by the WWE 2K15 menus": charcoal background with soft
// diagonal streaks, angled tiles, white highlight, red and gold), with the same fonts and colours. Included by
// modmaker.cpp.
#pragma once

#include <cmath>
#include <filesystem>
#include <initializer_list>

#include "imgui.h"

namespace look {

constexpr ImU32 kWhite = IM_COL32(244, 244, 246, 255);
constexpr ImU32 kInk = IM_COL32(14, 14, 16, 255);
constexpr ImU32 kRed = IM_COL32(200, 28, 46, 255);
constexpr ImU32 kGold = IM_COL32(214, 176, 74, 255);
constexpr ImU32 kMuted = IM_COL32(150, 152, 158, 255);
inline ImFont* body_font = nullptr;
inline ImFont* title_font = nullptr;

inline void Setup() {
  ImGui::StyleColorsDark();
  ImGuiStyle& s = ImGui::GetStyle();
  s.WindowRounding = s.ChildRounding = s.FrameRounding = s.PopupRounding = s.GrabRounding = 0;
  s.WindowPadding = ImVec2(12, 10);  // (lists and panels; the main window pushes 0)
  s.FramePadding = ImVec2(14, 8);
  s.ItemSpacing = ImVec2(10, 10);
  s.ScrollbarRounding = 0;
  s.ChildBorderSize = 1;
  ImVec4* c = s.Colors;
  const ImVec4 red(.784f, .110f, .180f, 1), gold(.839f, .690f, .290f, 1);
  c[ImGuiCol_WindowBg] = ImVec4(.03f, .03f, .035f, 1);
  c[ImGuiCol_ChildBg] = ImVec4(.094f, .098f, .110f, .92f);
  c[ImGuiCol_PopupBg] = ImVec4(.094f, .098f, .110f, .98f);
  c[ImGuiCol_Border] = ImVec4(1, 1, 1, .10f);
  c[ImGuiCol_Text] = ImVec4(.957f, .957f, .965f, 1);
  c[ImGuiCol_TextDisabled] = ImVec4(.588f, .596f, .620f, 1);
  c[ImGuiCol_FrameBg] = ImVec4(.165f, .170f, .192f, 1);
  c[ImGuiCol_FrameBgHovered] = ImVec4(.23f, .235f, .26f, 1);
  c[ImGuiCol_FrameBgActive] = ImVec4(.28f, .285f, .31f, 1);
  c[ImGuiCol_Button] = ImVec4(.204f, .208f, .235f, 1);
  c[ImGuiCol_ButtonHovered] = red;
  c[ImGuiCol_ButtonActive] = gold;
  c[ImGuiCol_CheckMark] = red;
  c[ImGuiCol_Header] = ImVec4(red.x, red.y, red.z, .75f);
  c[ImGuiCol_HeaderHovered] = ImVec4(red.x, red.y, red.z, .55f);
  c[ImGuiCol_HeaderActive] = gold;
  c[ImGuiCol_Separator] = ImVec4(gold.x, gold.y, gold.z, .40f);
  c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_NavCursor] = gold;

  ImGuiIO& io = ImGui::GetIO();
  wchar_t windir[MAX_PATH]{};
  GetWindowsDirectoryW(windir, MAX_PATH);
  const std::filesystem::path fonts = std::filesystem::path(windir[0] ? windir : L"C:\\Windows") / L"Fonts";
  auto first = [&](std::initializer_list<const wchar_t*> names, float size) -> ImFont* {
    std::error_code ec;
    for (const wchar_t* n : names)
      if (std::filesystem::exists(fonts / n, ec)) {
        const auto p = (fonts / n).u8string();  // (std::string: char8_t is off)
        return io.Fonts->AddFontFromFileTTF(reinterpret_cast<const char*>(p.c_str()), size);
      }
    return nullptr;
  };
  body_font = first({L"bahnschrift.ttf", L"segoeui.ttf", L"arial.ttf"}, 19.0f);
  if (!body_font) body_font = io.Fonts->AddFontDefault();
  title_font = first({L"impact.ttf", L"arialbd.ttf"}, 40.0f);
  if (!title_font) title_font = body_font;
  io.FontDefault = body_font;
}

inline void Parallelogram(ImDrawList* d, ImVec2 a, ImVec2 b, float skew, ImU32 col) {
  const ImVec2 pts[] = {{a.x + skew, a.y}, {b.x, a.y}, {b.x - skew, b.y}, {a.x, b.y}};
  d->AddConvexPolyFilled(pts, 4, col);
}

inline void Backdrop(ImDrawList* d, ImVec2 size, float t) {
  d->AddRectFilledMultiColor({0, 0}, size, IM_COL32(30, 31, 36, 255), IM_COL32(24, 25, 29, 255),
                             IM_COL32(6, 6, 8, 255), IM_COL32(8, 8, 10, 255));
  const float drift = std::sin(t * 0.25f) * 24.0f;
  for (int i = 0; i < 4; ++i) {
    const float x = size.x * (0.30f + 0.17f * i) + drift * (i % 2 ? -1 : 1), w = 70.0f + 38.0f * i;
    const ImVec2 pts[] = {{x, 0}, {x + w, 0}, {x + w - size.y * 0.55f, size.y}, {x - size.y * 0.55f, size.y}};
    d->AddConvexPolyFilled(pts, 4, IM_COL32(255, 255, 255, 5 + 2 * i));
  }
  Parallelogram(d, {-20, size.y - 20}, {420, size.y - 12}, 8, kRed);
  Parallelogram(d, {-20, size.y - 10}, {330, size.y - 6}, 6, kGold);
}

inline void Header(ImDrawList* d, ImVec2 o, const char* sub) {
  d->AddText(title_font, 34, {o.x, o.y}, kWhite, "WWE");
  d->AddText(title_font, 34, {o.x + 68, o.y}, kRed, "2K15");
  d->AddText(title_font, 34, {o.x + 146, o.y}, kWhite, "MOD MAKER");
  d->AddText(body_font, 14, {o.x + 2, o.y + 42}, kMuted, sub);
}

// An angled tile. With a second line (`sub`), a big card: title and what it does, left-aligned.
inline bool Tile(const char* id, const char* label, ImVec2 size, bool selected, const char* sub = nullptr) {
  const ImVec2 p = ImGui::GetCursorScreenPos();
  const bool pressed = ImGui::InvisibleButton(id, size, ImGuiButtonFlags_EnableNav);
  const bool focused = ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
  const bool hovered = ImGui::IsItemHovered() || focused;
  ImDrawList* d = ImGui::GetWindowDrawList();
  const float skew = sub ? 18.0f : size.y * 0.28f;
  ImU32 fill = IM_COL32(34, 35, 40, 255), text = kWhite, second = kMuted;
  if (selected || hovered) fill = kWhite, text = kInk, second = IM_COL32(70, 72, 78, 255);
  if (ImGui::IsItemActive()) fill = kGold;
  Parallelogram(d, {p.x + 3, p.y + 4}, {p.x + size.x + 3, p.y + size.y + 4}, skew, IM_COL32(0, 0, 0, 120));
  Parallelogram(d, p, {p.x + size.x, p.y + size.y}, skew, fill);
  if (sub) {
    Parallelogram(d, p, {p.x + skew + 8, p.y + size.y}, skew, kRed);
    d->AddText(title_font, 28, {p.x + 36, p.y + 14}, text, label);
    d->AddText(body_font, 16, {p.x + 34, p.y + 52}, second, sub, nullptr, size.x - 56);
  } else {
    const ImVec2 t = body_font->CalcTextSizeA(18, FLT_MAX, 0, label);
    d->AddText(body_font, 18, {p.x + (size.x - t.x) * 0.5f, p.y + (size.y - t.y) * 0.5f}, text, label);
  }
  return pressed;
}

// A page's title, with the launcher's red bar.
inline void Title(const char* title) {
  const ImVec2 p = ImGui::GetCursorScreenPos();
  ImDrawList* d = ImGui::GetWindowDrawList();
  d->AddRectFilled({p.x, p.y + 3}, {p.x + 6, p.y + 33}, kRed);
  d->AddText(title_font, 32, {p.x + 18, p.y - 2}, kWhite, title);
  ImGui::Dummy(ImVec2(0, 40));
}

}  // namespace look
