#include "launcher_dialog.h"
#include "art.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <imgui_internal.h>
namespace tmx::ui {
static constexpr ImVec4 kText{ 0.91f, 0.88f, 0.84f, 1 }, kDim{ 0.64f, 0.59f, 0.55f, 1 }, kLight{ 0.99f, 0.97f, 0.94f, 1 }, kAccent{ 0.80f, 0.19f, 0.12f, 1 }, kGood{ 0.58f, 0.76f, 0.36f, 1 }, kBad{ 1, 0.45f, 0.34f, 1 }, kWarn{ 0.93f, 0.68f, 0.24f, 1 }, kInk{ 0.03f, 0.02f, 0.02f, 0.92f }, kField{ 0.02f, 0.015f, 0.015f, 0.62f }, kFieldHover{ 0.20f, 0.07f, 0.05f, 0.80f }, kNone{ 0, 0, 0, 0 };
static constexpr double kOpenSeconds = 0.20, kCloseSeconds = 0.14;
static const char* const kPages[] = { "Display", "Graphics", "Effects", "Performance", "Audio", "Controls", "About" };
static std::string upper(std::string t) { for (char& c : t) if (c >= 'a' && c <= 'z') c -= 32; return t; }
static void hint(const char* t) { float k = ImGui::GetStyle().FramePadding.y / 9; ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 14 * k, 10 * k }); if (ImGui::BeginTooltip()) { ImGui::PushTextWrapPos(520 * k); ImGui::TextUnformatted(t); ImGui::PopTextWrapPos(); ImGui::EndTooltip(); } ImGui::PopStyleVar(); }
static ImU32 col(ImVec4 c, float a = 1) { c.w *= a; return ImGui::GetColorU32(c); }
static void picture(ImDrawList* d, const Texture& t, ImVec2 at, ImVec4 tint = { 1, 1, 1, 1 }) { at = { std::round(at.x), std::round(at.y) }; d->AddImage(t.id(), at, { at.x + (float)t.width, at.y + (float)t.height }, { 0, 0 }, { 1, 1 }, col(tint)); }
static void outlined(ImDrawList* d, ImFont* f, float size, ImVec2 at, const char* text, float thick) { for (int i = 0; i < 16; i++) { float a = i * 6.2831853f / 16; d->AddText(f, size, { at.x + std::cos(a) * thick, at.y + std::sin(a) * thick }, col({ 0.02f, 0.01f, 0.01f, 0.9f }), text); } d->AddText(f, size, at, col(kLight), text); }
const char* confirm_letter(const PadState& p) { return p.family == Family::xbox ? "A" : p.family == Family::nintendo ? p.swap ? "A" : "B" : ""; }
const char* back_letter(const PadState& p) { return p.family == Family::xbox ? "B" : p.family == Family::nintendo ? p.swap ? "B" : "A" : ""; }
bool Launcher::by_label() const { for (auto& o : options()) if (o.key == "nintendo") return settings.value(o) == "on"; return false; }
std::vector<std::string> Launcher::tabs() const {                     // a page without a row that players may see is left out
    std::vector<std::string> t; auto r = settings.rows(); for (const char* p : kPages) if (std::string(p) == "About" || (std::string(p) == "Performance" && host.build && host.build().can) || std::any_of(r.begin(), r.end(), [&](auto& x) { return x.option->page == p; })) t.push_back(p); return t;
}
std::string Launcher::beside(int step) const { auto t = tabs(); int n = (int)t.size(), i = (int)(std::find(t.begin(), t.end(), page) - t.begin()); return t[(size_t)((i + step + n) % n)]; }
void Launcher::act(int what) { if (pending) return; pending = what; closing = ImGui::GetTime(); }
bool Launcher::animating() const { double t = ImGui::GetTime(); return opened < 0 || t - opened < kOpenSeconds + 0.05 || pending || first || t < armed_until + 0.1; }
void Launcher::key(int vk) {
    if (capture < 0 || ImGui::GetTime() - capture_since < 0.15) return; auto& o = options(); std::vector<Option*> keys; for (auto& x : o) if (x.is_key) keys.push_back(&x); if (capture >= (int)keys.size()) { capture = -1; return; }
    if (vk == 0x1B) { capture = -1; return; } if (vk == 0x2E) { settings.choose_value(keys[capture]->key, ""); capture = -1; return; } std::string n = key_from_vk(vk); if (n.empty()) return; settings.choose_value(keys[capture]->key, n); capture = -1;
}
bool Launcher::combo(const char* id, int& index, const std::vector<Value>& v, float width) {
    bool changed = false; index = std::clamp(index, 0, std::max(0, (int)v.size() - 1)); ImGui::SetNextItemWidth(width); ImGui::BeginDisabled(v.size() < 2); float s = ImGui::GetStyle().FramePadding.y / 9; ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 6 * s, 10 * s });
    bool open = ImGui::BeginCombo(id, v.empty() ? "" : v[index].label.c_str(), ImGuiComboFlags_HeightLarge); ImGui::PopStyleVar(); auto& io = ImGui::GetIO();
    // One highlight at a time: the focused row while keyboard or controller are in use, the row under the mouse while the mouse is
    if (io.NavVisible ? ImGui::IsItemFocused() : ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) { hot_next = current; }
    if (!open && v.size() > 1 && ImGui::IsItemFocused() && io.NavVisible) {      // left and right change the value at once, as in the game's own menus; the confirm button opens the list
        auto down = [](std::initializer_list<ImGuiKey> k) { for (ImGuiKey x : k) if (ImGui::IsKeyPressed(x, true)) return true; return false; }; int step = down({ ImGuiKey_RightArrow, ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadLStickRight }) ? 1 : down({ ImGuiKey_LeftArrow, ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadLStickLeft }) ? -1 : 0, next = index + step;
        while (next >= 0 && next < (int)v.size() && !v[next].unavailable.empty() && step) next += step; if (step && next >= 0 && next < (int)v.size()) { index = next; changed = true; }
    }
    if (open) {
        for (int i = 0; i < (int)v.size(); i++) { bool usable = v[i].unavailable.empty(); ImGui::PushID(i); if (ImGui::Selectable(v[i].label.c_str(), i == index, usable ? 0 : ImGuiSelectableFlags_Disabled)) { changed = i != index; index = i; } if (i == index) ImGui::SetItemDefaultFocus(); const std::string& tip = usable ? v[i].tip : v[i].unavailable; if (!tip.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) hint(tip.c_str()); ImGui::PopID(); }
        ImGui::EndCombo();
    } else if (!v.empty() && !v[index].tip.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled)) hint(v[index].tip.c_str());
    ImGui::EndDisabled(); return changed;
}
void Launcher::draw(const Fonts& f, const PadState& pad) {
    auto& io = ImGui::GetIO(); io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad; ImGui::GetStyle().FontScaleDpi = 1;      // everything here is sized from the window's height, text too
    double now = ImGui::GetTime(); if (opened < 0) opened = now; if (pending && now - closing >= kCloseSeconds) { int what = pending; pending = 0; closing = -1; opened = now; settings.save(); if (what == 1 && host.play) host.play(); if (what == 2 && host.quit) host.quit(); }
    if (pad.there && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) && capture < 0) { if (pad.l1 && !l1) tab_request = beside(-1); if (pad.r1 && !r1) tab_request = beside(1); } l1 = pad.l1; r1 = pad.r1;
    float anim = (float)std::clamp((now - opened) / kOpenSeconds, 0.0, 1.0); anim = 1 - (1 - anim) * (1 - anim) * (1 - anim); float slide = 1 - anim; if (closing >= 0) { float c = (float)std::clamp((now - closing) / kCloseSeconds, 0.0, 1.0); anim = std::min(anim, 1 - c * c); slide = -c; }
    rows = 0; current = -1; ImVec2 size = io.DisplaySize; const float s = std::clamp(size.y / 1080, size.y < 760 ? 0.45f : 0.75f, 3.0f); ImFont *big = f.display; ImDrawList* bg = ImGui::GetBackgroundDrawList();
    picture(bg, art(Art::backdrop, (int)size.x, (int)size.y, s), { 0, 0 }); bg->AddRectFilled({ 0, 0 }, { size.x, 4 * s }, col(kAccent)); ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(anim, 0.0f));
    const float panel = std::min(size.x - 32 * s, 860 * s); ImGui::SetNextWindowPos({ size.x * 0.5f - slide * 70 * s, size.y * 0.5f + 14 * s }, ImGuiCond_Always, { 0.5f, 0.5f }); ImGui::SetNextWindowSize({ panel, 0 }, ImGuiCond_Always);
    struct Var { ImGuiStyleVar v; ImVec2 a; bool two; }; const Var vars[] = { { ImGuiStyleVar_WindowPadding, { 40 * s, 34 * s }, true }, { ImGuiStyleVar_FramePadding, { 14 * s, 9 * s }, true }, { ImGuiStyleVar_ItemSpacing, { 12 * s, 12 * s }, true }, { ImGuiStyleVar_WindowRounding, { 0, 0 }, false }, { ImGuiStyleVar_FrameRounding, { 2 * s, 0 }, false }, { ImGuiStyleVar_PopupRounding, { 2 * s, 0 }, false }, { ImGuiStyleVar_WindowBorderSize, { 0, 0 }, false }, { ImGuiStyleVar_PopupBorderSize, { 1, 0 }, false }, { ImGuiStyleVar_FrameBorderSize, { 1, 0 }, false }, { ImGuiStyleVar_ScrollbarSize, { 9 * s, 0 }, false } };
    for (auto& v : vars) if (v.two) ImGui::PushStyleVar(v.v, v.a); else ImGui::PushStyleVar(v.v, v.a.x);
    const std::pair<ImGuiCol, ImVec4> colours[] = { { ImGuiCol_WindowBg, kNone }, { ImGuiCol_PopupBg, { 0.075f, 0.062f, 0.058f, 0.99f } }, { ImGuiCol_Border, { 0.62f, 0.55f, 0.48f, 0.20f } }, { ImGuiCol_Text, kText }, { ImGuiCol_TextDisabled, kDim }, { ImGuiCol_FrameBg, kField }, { ImGuiCol_FrameBgHovered, kFieldHover }, { ImGuiCol_FrameBgActive, kFieldHover }, { ImGuiCol_Button, { 0.24f, 0.20f, 0.18f, 0.75f } }, { ImGuiCol_ButtonHovered, { 0.50f, 0.13f, 0.09f, 0.9f } }, { ImGuiCol_ButtonActive, { 0.62f, 0.16f, 0.11f, 1 } }, { ImGuiCol_Header, { 0.80f, 0.19f, 0.12f, 0.45f } }, { ImGuiCol_HeaderHovered, { 0.80f, 0.19f, 0.12f, 0.60f } }, { ImGuiCol_HeaderActive, { 0.80f, 0.19f, 0.12f, 0.8f } }, { ImGuiCol_NavCursor, { 0.95f, 0.45f, 0.30f, 1 } }, { ImGuiCol_Separator, { 0.62f, 0.55f, 0.48f, 0.28f } }, { ImGuiCol_ScrollbarBg, { 0, 0, 0, 0.3f } }, { ImGuiCol_ScrollbarGrab, { 0.45f, 0.36f, 0.31f, 0.8f } }, { ImGuiCol_ScrollbarGrabHovered, kAccent }, { ImGuiCol_ScrollbarGrabActive, kAccent }, { ImGuiCol_ChildBg, kNone } };
    for (auto& [c, v] : colours) ImGui::PushStyleColor(c, v); ImGui::PushFont(f.ui, 19 * s);
    ImGui::Begin("##launcher", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize); ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImVec2 p = ImGui::GetWindowPos(), z = ImGui::GetWindowSize(); z.y > 60 * s) { d->PushClipRectFullScreen(); float o = 18 * s; picture(d, art(Art::panel, (int)std::round(z.x + 2 * o), (int)std::round(z.y + 2 * o), s, 3), { p.x - o, p.y - o }); d->PopClipRect(); }
    {   // heading: big, outlined, upper case, on a strip of red paint over the panel's top left edge
        std::string t = upper(host.title); float h = 92 * s; ImVec2 at = ImGui::GetCursorScreenPos(), e = big->CalcTextSizeA(h, FLT_MAX, 0, t.c_str()); d->PushClipRectFullScreen(); const Texture& strip = art(Art::head, (int)(e.x + 96 * s), (int)(116 * s), s, 4); float top = at.y - 86 * s; picture(d, strip, { at.x - 58 * s, top }); outlined(d, big, h, { at.x - 14 * s, top + strip.height * 0.5f - e.y * 0.5f + 1 * s }, t.c_str(), 3.6f * s); d->PopClipRect(); ImGui::Dummy({ e.x, 36 * s });
    }
    ImGui::TextColored(kDim, "%s", host.subtitle.c_str()); ImGui::Dummy({ 0, 4 * s });
    const float width = ImGui::GetContentRegionAvail().x, label_w = 290 * s, field_x = ImGui::GetCursorStartPos().x + label_w, field_w = width - label_w;
    auto section = [&](const char* n) { ImGui::Dummy({ 0, 2 * s }); ImGui::PushFont(big, 20 * s); ImGui::TextColored({ 0.90f, 0.32f, 0.20f, 1 }, "%s", n); ImGui::PopFont(); ImGui::Separator(); };
    const float row_box = ImGui::GetFrameHeight(); auto label = [&](const std::string& text, float right = 0) {
        float y = ImGui::GetCursorPosY(), left = ImGui::GetCursorPosX(); current = rows++; bool is_hot = current == hot; if (is_hot) {   // the game's own mark: a torn red strip, with the button that confirms
            ImVec2 p = ImGui::GetCursorScreenPos(); float h = ImGui::GetFrameHeight(); picture(ImGui::GetWindowDrawList(), art(Art::bar_red, (int)(280 * s), (int)(h + 6 * s), s, 2), { p.x - 6 * s, p.y - 3 * s }); ImVec2 c{ p.x + h * 0.5f + 2 * s, p.y + h * 0.5f }; ImDrawList* dl = ImGui::GetWindowDrawList(); float r = 9 * s; dl->AddCircleFilled(c, r + 1.5f * s, col(kInk)); dl->AddCircleFilled(c, r, col(kLight)); float q = 4.2f * s; ImU32 k = col({ 0.62f, 0.12f, 0.07f, 1 });
            if (!pad.there || pad.family == Family::keys) { dl->AddTriangleFilled({ c.x - 3 * s, c.y - q }, { c.x + 5 * s, c.y }, { c.x - 3 * s, c.y + q }, k); } else if (pad.family == Family::playstation) { dl->AddLine({ c.x - q, c.y - q }, { c.x + q, c.y + q }, k, 2.2f * s); dl->AddLine({ c.x - q, c.y + q }, { c.x + q, c.y - q }, k, 2.2f * s); }
            else { const char* g = confirm_letter(pad); ImVec2 e = f.strong->CalcTextSizeA(13 * s, FLT_MAX, 0, g); dl->AddText(f.strong, 13 * s, { c.x - e.x * 0.5f, c.y - e.y * 0.5f }, k, g); } ImGui::SetCursorPosX(left + h * 0.5f + 18 * s);
        }
        { std::string t = upper(text); ImVec2 p = ImGui::GetCursorScreenPos(); ImGui::GetWindowDrawList()->AddText(big, 26 * s, { p.x, p.y + (row_box - 26 * s) * 0.5f - 1.5f * s }, col(is_hot ? kLight : kText), t.c_str()); } ImGui::SetCursorPos({ ImGui::GetCursorStartPos().x + label_w + right, y });
    };
    auto note = [&](const char* t) { ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width - 12 * s); ImGui::PushFont(nullptr, 16 * s); ImGui::TextColored(kDim, "%s", t); ImGui::PopFont(); ImGui::PopTextWrapPos(); };
    auto mark = [&] { if (io.NavVisible ? ImGui::IsItemFocused() : ImGui::IsItemHovered()) hot_next = current; }; auto row_button = [&](const char* t, float w) { bool p = ImGui::Button(t, { w, 0 }); mark(); return p; };
    // a button of paint: `kind` is its colour, the one in use is brighter
    auto paint_button = [&](const char* id, const char* text, Art kind, ImVec2 z, float letters, ImVec4 ink) { ImVec2 p = ImGui::GetCursorScreenPos(); bool lit = hot_button == id; picture(ImGui::GetWindowDrawList(), art(kind, (int)z.x, (int)z.y, s, (u32)z.x), p, ImGui::GetStyle().Alpha < 0 ? ImVec4(1, 1, 1, 1) : lit ? ImVec4(1, 1, 1, 1) : ImVec4(0.80f, 0.80f, 0.80f, 1)); for (ImGuiCol c : { ImGuiCol_Button, ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive, ImGuiCol_Border }) ImGui::PushStyleColor(c, kNone); ImGui::PushStyleColor(ImGuiCol_Text, lit ? kLight : ink); ImGui::PushFont(big, letters); bool r = ImGui::Button((std::string(text) + "###" + id).c_str(), z); if (io.NavVisible ? ImGui::IsItemFocused() : ImGui::IsItemHovered()) hot_button_next = id; ImGui::PopFont(); ImGui::PopStyleColor(5); return r; };
    section("GAME"); label("Game"); {
        float iso = 170 * s, folder = 120 * s; std::string shown = host.game_path.empty() ? "Not selected" : host.game_name; ImGui::PushStyleColor(ImGuiCol_Text, host.game_path.empty() ? kDim : kText); ImGui::SetNextItemWidth(field_w - iso - folder - 2 * ImGui::GetStyle().ItemSpacing.x); ImGui::BeginDisabled(); ImGui::InputText("##game", shown.data(), shown.size() + 1, ImGuiInputTextFlags_ReadOnly); ImGui::EndDisabled(); ImGui::PopStyleColor(); if (!host.game_path.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) hint(host.game_path.c_str());
        ImGui::SameLine(); if (row_button("Select ISO...", iso) && host.choose) host.choose(false); ImGui::SameLine(); if (row_button("Folder...", folder) && host.choose) host.choose(true); if (ImGui::IsItemHovered()) hint("A copy of the disc as a folder (the one with PS3_GAME)");
    }
    ImGui::SetCursorPosX(field_x); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + field_w); ImGui::PushFont(nullptr, 16 * s); ImGui::TextColored(host.check.ok ? (host.check.warning ? kWarn : kGood) : host.game_path.empty() ? kDim : kBad, "%s", host.check.message.c_str()); ImGui::PopFont(); ImGui::PopTextWrapPos();
    if (capture < 0) { if (ImGui::IsKeyPressed(ImGuiKey_PageUp, false)) tab_request = beside(-1); else if (ImGui::IsKeyPressed(ImGuiKey_PageDown, false)) tab_request = beside(1); }
    ImGui::Dummy({ 0, 2 * s }); auto all = tabs(); if (std::find(all.begin(), all.end(), page) == all.end()) page = all[0]; std::string want = first && tab_request.empty() ? page : tab_request, picked; {
        for (ImGuiCol c : { ImGuiCol_Tab, ImGuiCol_TabHovered, ImGuiCol_TabSelected, ImGuiCol_TabSelectedOverline, ImGuiCol_TabDimmed, ImGuiCol_TabDimmedSelected, ImGuiCol_Border }) ImGui::PushStyleColor(c, kNone); ImGui::PushStyleColor(ImGuiCol_Text, kText); ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, { 21 * s, 9 * s }); ImGui::PushStyleVar(ImGuiStyleVar_TabBarBorderSize, 0.0f); ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, { 2 * s, 4 * s }); ImGui::PushFont(big, 25 * s); d->ChannelsSplit(2); d->ChannelsSetCurrent(1);
        if (ImGui::BeginTabBar("##tabs", ImGuiTabBarFlags_FittingPolicyShrink)) { for (auto& t : all) { if (ImGui::BeginTabItem((upper(t) + "###tab" + t).c_str(), nullptr, want == t ? ImGuiTabItemFlags_SetSelected : 0)) { picked = t; ImGui::EndTabItem(); } ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(); bool on = (want.empty() ? picked : want) == t, over = ImGui::IsItemHovered(); d->ChannelsSetCurrent(0); picture(d, art(on ? Art::bar_red : Art::bar_dark, (int)(b.x - a.x), (int)(b.y - a.y), s, (u32)t[0] + (u32)t.size()), a, on || over ? ImVec4(1, 1, 1, 1) : ImVec4(0.8f, 0.8f, 0.8f, 1)); d->ChannelsSetCurrent(1); } ImGui::EndTabBar(); }
        d->ChannelsMerge(); ImGui::PopFont(); ImGui::PopStyleVar(3); ImGui::PopStyleColor(8);
    } if (!want.empty()) { page = want; tab_request = picked == want ? "" : want; } else if (!picked.empty()) page = picked;
    const float row_h = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y; ImGui::PushID(page.c_str()); ImGui::BeginChild("##tabbody", { width, row_h * 9 + 8 * s }, ImGuiChildFlags_NavFlattened, page == "Controls" ? 0 : ImGuiWindowFlags_NoScrollbar); ImGui::Dummy({ 0, 4 * s }); float fw = std::min(field_w, ImGui::GetContentRegionAvail().x - label_w);
    if (ImGui::GetScrollMaxY() > 0) ImGui::SetScrollFromPosY(0), ImGui::SetScrollY(ImGui::GetScrollY());
    auto setting_rows = [&] { for (auto& r : settings.rows()) if (r.option->page == page) { label(r.option->label); int i = r.index; if (combo(("##" + r.option->key).c_str(), i, r.values, fw)) settings.choose(r.option->key, i); } }; setting_rows();
    if (page == "Display" && !show_unready) note("The picture keeps its 16:9 shape: on wider or taller displays the rest stays black."); if (page == "Audio") note("Music, effects and speech have their own levels in the game: OPTIONS in the main menu.");
    if (page == "Graphics") note("Changes here work the next time the game starts."); if (page == "Performance") {
        Build b = host.build ? host.build() : Build{}; if (b.can) {
            label("Build shaders"); float w = 170 * s; ImGui::BeginDisabled(b.running || !host.prepared); if (row_button(b.running ? "Building...###build" : "Build now###build", w) && host.build_start) host.build_start(); ImGui::EndDisabled(); ImGui::SameLine();
            if (b.running) { ImGui::PushStyleColor(ImGuiCol_PlotHistogram, kAccent); std::string t = b.total ? std::to_string(b.done) + " of " + std::to_string(b.total) : "Reading the game's files"; ImGui::ProgressBar(b.total ? (float)b.done / b.total : 0, { fw - w - ImGui::GetStyle().ItemSpacing.x, ImGui::GetFrameHeight() }, t.c_str()); ImGui::PopStyleColor(); }
            else { ImGui::AlignTextToFramePadding(); ImGui::TextColored(b.message.empty() ? kDim : b.ok ? kGood : kBad, "%s", b.message.empty() ? "Before you play, for this PC" : b.message.c_str()); } note("Every shader the game uses is made ahead for this graphics card, so nothing has to be built while you play. A new graphics driver needs it again; the launcher notices that by itself.");
        }
    }
    if (page == "Controls") {
        label("Controllers"); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(pad.names.empty() ? "None connected" : pad.names.c_str()); note("Keyboard and mouse: click a key, then press the new key or mouse button. Esc keeps the old one, Delete clears it."); int i = 0; auto r = settings.rows();
        for (auto& x : r) if (x.option->is_key) {
            label(x.option->label); std::string v = x.values[0].value, text; bool waits = capture == i; if (waits) text = "Press a key..."; else if (v.empty()) text = "(none)"; else { size_t c = v.find(','); text = v.substr(0, c); if (c != v.npos) text += "  (+ " + v.substr(v.find_first_not_of(" ,", c)) + ")"; }
            if (!waits && !v.empty()) for (auto& y : r) if (y.option->is_key && y.option != x.option) { std::string a = "," + v + ",", b = y.values[0].value + ","; std::erase(a, ' '); std::erase(b, ' '); for (size_t p = 0; p < b.size();) { size_t q = b.find(',', p); std::string k = b.substr(p, q - p); p = q + 1; if (!k.empty() && a.find("," + k + ",") != a.npos) { text += "  also: " + y.option->label; break; } } }
            if (row_button((text + "##bind" + std::to_string(i)).c_str(), fw) && !waits) { capture = i; capture_since = now; } if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) hint(x.option->help.c_str()); i++;
        }
    }
    if (page == "About") {
        label("Version"); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(host.version.c_str()); label("Open"); float w = (fw - 2 * ImGui::GetStyle().ItemSpacing.x) / 3; if (row_button("Saves, settings", w) && host.open) host.open(0); ImGui::SameLine(); if (row_button("Program folder", w) && host.open) host.open(1); ImGui::SameLine(); if (row_button("Licences", w) && host.open) host.open(2);
        label("Game code"); if (row_button("Prepare again", 170 * s) && host.prepare_again) host.prepare_again(); ImGui::SameLine(); ImGui::AlignTextToFramePadding(); ImGui::TextColored(host.prepared ? kGood : kWarn, "%s", host.prepared ? "Made for this version of the port" : "Not made yet");
        label("Start with"); int i = host.show_at_start ? 0 : 1; if (combo("##start", i, { { "This launcher", "1", "" }, { "The game (hold Shift for the launcher)", "0", "The program goes straight into the game. Hold Shift while it starts to see the launcher." } }, fw)) { host.show_at_start = !i; if (host.set_show_at_start) host.set_show_at_start(!i); } ImGui::Dummy({ 0, 2 * s }); note(host.about.c_str());
    }
    ImGui::EndChild(); ImGui::PopID(); ImGui::Dummy({ 0, 8 * s });
    const float play_w = 220 * s, quit_w = 140 * s, button_h = 56 * s; bool armed = now < armed_until; if (paint_button("defaults", armed ? "PRESS AGAIN TO RESTORE" : "RESTORE DEFAULTS", Art::bar_dark, { 240 * s, button_h }, 23 * s, armed ? kWarn : kText)) { if (armed) { armed_until = -1; settings.restore_defaults(); } else armed_until = now + 4; }
    if (ImGui::IsItemHovered() && !armed) hint("Every setting back to how the port ships (the display and the game location stay). Press twice.");
    ImGui::SameLine(); ImGui::SetCursorPosX(ImGui::GetStyle().WindowPadding.x + width - play_w - quit_w - ImGui::GetStyle().ItemSpacing.x); if (paint_button("quit", "QUIT", Art::bar_dark, { quit_w, button_h }, 27 * s, kText)) act(2); ImGui::SameLine();
    bool can = host.check.ok && !(host.build && host.build().running); ImGui::BeginDisabled(!can); if (paint_button("play", host.check.ok && !host.prepared ? "PREPARE" : "PLAY", Art::bar_red, { play_w, button_h }, 34 * s, kLight)) act(1); if (first && can) { ImGui::SetItemDefaultFocus(); ImGui::SetKeyboardFocusHere(-1); } ImGui::EndDisabled();
    ImGui::PushFont(nullptr, 15 * s); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width); std::string face = pad.family == Family::xbox || pad.family == Family::nintendo ? std::string(confirm_letter(pad)) + " chooses, " + back_letter(pad) + (pad.family == Family::xbox ? " goes back, LB / RB for tabs" : " goes back, L / R for tabs") : "cross chooses, circle goes back, L1 / R1 for tabs"; ImGui::TextColored(kDim, "Mouse, keyboard (arrows, Enter, Esc, PgUp / PgDn for tabs) or controller (D-pad, %s). Settings are saved for next time.", face.c_str()); ImGui::PopTextWrapPos(); ImGui::PopFont();
    tall = ImGui::GetWindowSize().y; ImGui::End(); ImGui::PopFont(); ImGui::PopStyleColor((int)std::size(colours)); ImGui::PopStyleVar((int)std::size(vars) + 1); first = false; hot = hot_next; hot_next = -1; hot_button = hot_button_next; hot_button_next.clear(); current = -1;
}
}
