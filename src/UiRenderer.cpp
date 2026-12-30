#include "UiRenderer.h"
#include "ArabicText.h"
#include "imgui.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace fs = std::filesystem;

namespace bd {

static inline ImU32 U32(const Color4& c, float alphaMult = 1.0f) {
    return IM_COL32(
        static_cast<int>(std::clamp(c.r, 0.f, 1.f) * 255.f),
        static_cast<int>(std::clamp(c.g, 0.f, 1.f) * 255.f),
        static_cast<int>(std::clamp(c.b, 0.f, 1.f) * 255.f),
        static_cast<int>(std::clamp(c.a * alphaMult, 0.f, 1.f) * 255.f));
}

static inline ImVec4 V4(const Color4& c, float alphaMult = 1.0f) {
    return ImVec4(c.r, c.g, c.b, std::clamp(c.a * alphaMult, 0.f, 1.f));
}

static inline ImVec2 Snap(float x, float y) {
    return ImVec2(std::floor(x + 0.5f), std::floor(y + 0.5f));
}

void UiRenderer::setupStyleAndFonts() {
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;

    ImFontConfig cfg;
    cfg.OversampleH = 2;
    cfg.OversampleV = 1;
    cfg.PixelSnapH = true;
    cfg.RasterizerDensity = 1.0f;
    cfg.RasterizerMultiply = 1.04f; // subtly crisper bright glyphs on dark glass

    // Arabic + Presentation Forms A & B glyph ranges for connected Arabic shaping!
    static const ImWchar kArabicRanges[] = {
        0x0600, 0x06FF,
        0x0750, 0x077F,
        0xFB50, 0xFDFF,
        0xFE70, 0xFEFF,
        0
    };

    // Add exact integer sizes + merge Arabic glyphs so fonts NEVER get resampled or pixelated!
    auto loadIfExists = [&](const char* path, float sizePx, bool mergeArabic = true) -> ImFont* {
        if (!fs::exists(path)) return nullptr;
        ImFont* f = io.Fonts->AddFontFromFileTTF(path, std::floor(sizePx), &cfg);
        if (f && mergeArabic) {
            ImFontConfig mergeCfg = cfg;
            mergeCfg.MergeMode = true;
            const char* arabicPath = fs::exists("C:\\Windows\\Fonts\\segoeui.ttf") ? "C:\\Windows\\Fonts\\segoeui.ttf" : path;
            io.Fonts->AddFontFromFileTTF(arabicPath, std::floor(sizePx), &mergeCfg, kArabicRanges);
        }
        return f;
    };

    m_fontMain  = loadIfExists("C:\\Windows\\Fonts\\segoeui.ttf",  16.0f, true);
    m_fontBold  = loadIfExists("C:\\Windows\\Fonts\\segoeuib.ttf", 16.0f, true);
    m_fontTitle = loadIfExists("C:\\Windows\\Fonts\\segoeuib.ttf", 22.0f, true);
    m_fontBig   = loadIfExists("C:\\Windows\\Fonts\\segoeuib.ttf", 28.0f, false);
    m_fontSmall = loadIfExists("C:\\Windows\\Fonts\\segoeui.ttf",  13.0f, true);
    m_fontMono  = loadIfExists("C:\\Windows\\Fonts\\consolab.ttf", 13.0f, false);

    if (!m_fontMain)  m_fontMain  = io.Fonts->AddFontDefault();
    if (!m_fontBold)  m_fontBold  = m_fontMain;
    if (!m_fontTitle) m_fontTitle = m_fontBold;
    if (!m_fontBig)   m_fontBig   = m_fontTitle;
    if (!m_fontSmall) m_fontSmall = m_fontMain;
    if (!m_fontMono)  m_fontMono  = m_fontMain;
    io.FontDefault = m_fontMain;

    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowPadding = ImVec2(14, 14);
    st.FramePadding = ImVec2(10, 6);
    st.ItemSpacing = ImVec2(10, 8);
    st.ItemInnerSpacing = ImVec2(6, 4);
    st.WindowRounding = 14.0f;
    st.ChildRounding = 14.0f;
    st.FrameRounding = 9.0f;
    st.PopupRounding = 12.0f;
    st.ScrollbarRounding = 8.0f;
    st.GrabRounding = 8.0f;
    st.ChildBorderSize = 0.0f; // minimal borderless glass!
    st.FrameBorderSize = 0.0f;
    st.ScrollbarSize = 6.0f;
    st.GrabMinSize = 10.0f;
}

void UiRenderer::applyImGuiColors(const ThemePalette& p) {
    ImVec4* c = ImGui::GetStyle().Colors;
    c[ImGuiCol_Text]                 = V4(p.textMain);
    c[ImGuiCol_TextDisabled]         = V4(p.textDim, 0.80f);
    c[ImGuiCol_WindowBg]             = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ChildBg]              = ImVec4(p.bgDeep.r * 0.9f, p.bgDeep.g * 0.9f, p.bgDeep.b * 0.9f, 0.46f);
    c[ImGuiCol_PopupBg]              = ImVec4(p.bgDeep.r * 1.15f, p.bgDeep.g * 1.15f, p.bgDeep.b * 1.15f, 0.96f);
    c[ImGuiCol_Border]               = ImVec4(1.f, 1.f, 1.f, 0.06f);
    c[ImGuiCol_BorderShadow]         = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg]              = ImVec4(1.f, 1.f, 1.f, 0.06f);
    c[ImGuiCol_FrameBgHovered]       = ImVec4(1.f, 1.f, 1.f, 0.11f);
    c[ImGuiCol_FrameBgActive]        = V4(p.primary, 0.22f);
    c[ImGuiCol_TitleBg]              = V4(p.bgDeep, 0.96f);
    c[ImGuiCol_TitleBgActive]        = V4(p.bgMid, 0.96f);
    c[ImGuiCol_CheckMark]            = V4(p.primary);
    c[ImGuiCol_SliderGrab]           = V4(p.primary);
    c[ImGuiCol_SliderGrabActive]     = V4(p.accent);
    c[ImGuiCol_Button]               = ImVec4(1.f, 1.f, 1.f, 0.07f);
    c[ImGuiCol_ButtonHovered]        = ImVec4(1.f, 1.f, 1.f, 0.14f);
    c[ImGuiCol_ButtonActive]         = V4(p.primary, 0.30f);
    c[ImGuiCol_Header]               = ImVec4(1.f, 1.f, 1.f, 0.09f);
    c[ImGuiCol_HeaderHovered]        = ImVec4(1.f, 1.f, 1.f, 0.14f);
    c[ImGuiCol_HeaderActive]         = V4(p.primary, 0.26f);
    c[ImGuiCol_Separator]            = ImVec4(1.f, 1.f, 1.f, 0.07f);
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0, 0, 0, 0.0f);
    c[ImGuiCol_ScrollbarGrab]        = ImVec4(1.f, 1.f, 1.f, 0.16f);
    c[ImGuiCol_ScrollbarGrabHovered] = V4(p.primary, 0.45f);
    c[ImGuiCol_ScrollbarGrabActive]  = V4(p.accent, 0.65f);
}

bool UiRenderer::drawNavItem(const char* id, const char* label, const Color4& accent, bool active, bool dot) {
    ImGui::PushID(id);
    float w = ImGui::GetContentRegionAvail().x;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImVec2 sz(w, 36.f);
    bool clicked = ImGui::InvisibleButton("##nav", sz);
    bool hov = ImGui::IsItemHovered();
    ImVec2 p1(p0.x + sz.x, p0.y + sz.y);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    if (active) {
        // Active glow/bar is drawn smoothly via gliding m_navPillY indicator in renderLeftRail!
        dl->AddRectFilled(p0, p1, U32(accent, 0.08f), 10.f);
    } else if (hov) {
        dl->AddRectFilled(p0, p1, IM_COL32(255, 255, 255, 14), 10.f);
    }

    ImFont* font = active ? m_fontBold : m_fontMain;
    float fsz = font->LegacySize;
    ImVec2 tsz = font->CalcTextSizeA(fsz, FLT_MAX, 0.f, label);
    dl->AddText(font, fsz,
                Snap(p0.x + 16.f, p0.y + (sz.y - tsz.y) * 0.5f),
                active ? IM_COL32(255, 255, 255, 255) : (hov ? IM_COL32(238, 242, 255, 235) : IM_COL32(182, 192, 218, 225)),
                label);

    if (dot) {
        dl->AddCircleFilled(ImVec2(p1.x - 14.f, (p0.y + p1.y) * 0.5f), 4.f, IM_COL32(255, 185, 45, 255), 12);
    }
    ImGui::PopID();
    return clicked;
}

bool UiRenderer::drawPillButton(const char* id, const char* label, const ImVec2& size,
                                const Color4& accent, bool active, float pulse, bool subtle) {
    ImGui::PushID(id);
    ImVec2 actual = size;
    if (actual.x <= 0.f) actual.x = ImGui::GetContentRegionAvail().x;
    if (actual.y <= 0.f) actual.y = 32.f;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton("##pill", actual);
    bool hov = ImGui::IsItemHovered();
    bool held = ImGui::IsItemActive();
    ImVec2 p1(p0.x + actual.x, p0.y + actual.y);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    float round = std::min(11.f, actual.y * 0.45f);
    if (active && !subtle) {
        float glow = 0.24f + pulse * 0.22f + (hov ? 0.14f : 0.f);
        dl->AddRectFilled(ImVec2(p0.x - 3, p0.y - 3), ImVec2(p1.x + 3, p1.y + 3),
                          U32(accent, glow * 0.40f), round + 3.f);
    }

    ImU32 bgCol = active ? U32(accent, held ? 0.44f : (hov ? 0.36f : 0.28f))
                         : IM_COL32(255, 255, 255, held ? 32 : (hov ? 22 : (subtle ? 7 : 12)));
    dl->AddRectFilled(p0, p1, bgCol, round);
    if (active) {
        dl->AddRect(p0, p1, U32(accent, 0.78f), round, 0, 1.3f);
    } else if (hov) {
        dl->AddRect(p0, p1, IM_COL32(255, 255, 255, 42), round, 0, 1.0f);
    }

    ImFont* font = active ? m_fontBold : m_fontSmall;
    float fsz = font->LegacySize;
    ImVec2 tsz = font->CalcTextSizeA(fsz, FLT_MAX, 0.f, label);
    ImVec4 clip(p0.x + 6.f, p0.y, p1.x - 6.f, p1.y);
    dl->AddText(font, fsz, Snap(p0.x + (actual.x - tsz.x) * 0.5f, p0.y + (actual.y - tsz.y) * 0.5f),
                (active || hov) ? IM_COL32(255, 255, 255, 255) : IM_COL32(215, 222, 240, 230),
                label, nullptr, 0.f, &clip);

    ImGui::PopID();
    return clicked;
}

void UiRenderer::drawThinSlider(const char* id, float* val, float vmin, float vmax,
                                const Color4& accent, float width, float height) {
    ImGui::PushID(id);
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##ts", ImVec2(width, height));
    bool hov = ImGui::IsItemHovered();
    bool act = ImGui::IsItemActive();

    if (act && vmax > vmin) {
        float t = std::clamp((ImGui::GetMousePos().x - p0.x) / std::max(1.f, width), 0.f, 1.f);
        *val = vmin + t * (vmax - vmin);
    }

    float t = (vmax > vmin) ? std::clamp((*val - vmin) / (vmax - vmin), 0.f, 1.f) : 0.f;
    float cy = p0.y + height * 0.5f;
    float trackH = (hov || act) ? 6.f : 4.5f;
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(ImVec2(p0.x, cy - trackH * 0.5f), ImVec2(p0.x + width, cy + trackH * 0.5f),
                      IM_COL32(255, 255, 255, 26), trackH * 0.5f);
    if (t > 0.005f) {
        dl->AddRectFilled(ImVec2(p0.x, cy - trackH * 0.5f), ImVec2(p0.x + width * t, cy + trackH * 0.5f),
                          U32(accent, 0.95f), trackH * 0.5f);
    }
    float kx = p0.x + width * t;
    float kr = act ? 8.f : (hov ? 7.f : 5.5f);
    if (hov || act) dl->AddCircleFilled(ImVec2(kx, cy), kr + 4.f, U32(accent, 0.25f), 16);
    dl->AddCircleFilled(ImVec2(kx, cy), kr, IM_COL32(255, 255, 255, 255), 16);

    ImGui::PopID();
}

void UiRenderer::drawThinMeter(float level, const Color4& colA, const Color4& colB, float width, float height) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    level = std::clamp(level, 0.f, 1.f);
    dl->AddRectFilled(p0, ImVec2(p0.x + width, p0.y + height), IM_COL32(255, 255, 255, 16), height * 0.5f);
    if (level > 0.01f) {
        Color4 c = Color4::Lerp(colA, colB, level);
        dl->AddRectFilled(p0, ImVec2(p0.x + width * level, p0.y + height), U32(c, 0.92f), height * 0.5f);
    }
    ImGui::Dummy(ImVec2(width, height));
}

void UiRenderer::render(AppState& s, HWND hwnd, float width, float height) {
    s.lastWindowW = width;
    s.lastWindowH = height;

    const ThemePalette& pal = s.vfx.getCurrentPalette();
    applyImGuiColors(pal);

    // Subtle click ripple VFX everywhere
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        ImVec2 mp = ImGui::GetMousePos();
        s.vfx.spawnClickRipple(mp.x, mp.y, pal.primary);
    }

    // Reactive ambient particles behind translucent UI
    s.vfx.renderBackParticles(ImGui::GetBackgroundDrawList());

    ImGui::SetNextWindowPos(ImVec2(0.f, 0.f));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGuiWindowFlags rootFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                                 ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoBackground;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGui::Begin("##BoomDeckRoot", nullptr, rootFlags);

    const float railW = 224.f;
    const float barH = 74.f;
    const float mainAreaW = std::max(400.f, width - railW);
    const float upperH = std::max(280.f, height - barH);

    // Left full-height navigation & playlists rail
    ImGui::BeginGroup();
    renderLeftRail(s, hwnd, railW, upperH);
    ImGui::EndGroup();

    ImGui::SameLine(0.f, 0.f);

    // Smooth tab transition timer (triggers whenever active tab changes!)
    float dt = ImGui::GetIO().DeltaTime;
    if (m_activeTab != m_prevTab) {
        m_prevTab = m_activeTab;
        m_tabTrans = 0.0f;
    }
    m_tabTrans = std::min(1.0f, m_tabTrans + dt * 5.2f);
    float ease = 1.0f - std::pow(1.0f - m_tabTrans, 3.0f); // snappy cubic ease-out

    // Right main content area (header + smoothly transitioning active tab)
    ImGui::BeginGroup();
    renderHeader(s, mainAreaW);
    float contentH = std::max(200.f, upperH - 54.f);
    float slideOffset = (1.0f - ease) * 16.0f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20, 12));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::clamp(ease, 0.05f, 1.0f));
    ImGui::BeginChild("##MainContent", ImVec2(mainAreaW, contentH), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground);
    if (slideOffset > 0.25f) ImGui::SetCursorPosY(ImGui::GetCursorPosY() + slideOffset);
    float innerW = ImGui::GetContentRegionAvail().x;
    float innerH = ImGui::GetContentRegionAvail().y;
    switch (m_activeTab) {
        case AppTab::Soundboard: renderSoundboardView(s, hwnd, innerW, innerH); break;
        case AppTab::Fx:         renderFxView(s, innerW, innerH); break;
        case AppTab::Stats:      renderStatsView(s, innerW, innerH); break;
        case AppTab::Settings:   renderSettingsView(s, innerW, innerH); break;
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::EndGroup();

    // Full-width sleek bottom audio dock
    renderBottomBar(s, width);

    ImGui::End();
    ImGui::PopStyleVar(2);

    renderVirtualCableModal(s);
    renderUpdateModal(s);
    renderSoundEditModal(s, hwnd);
    renderPlaylistPopups(s);
    renderDragOverlay(s, width, height);
    renderToasts(s, width, height);

    s.vfx.renderFrontVfx(ImGui::GetForegroundDrawList());
}

void UiRenderer::renderLeftRail(AppState& s, HWND hwnd, float width, float height) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(pal.bgDeep.r * 0.72f, pal.bgDeep.g * 0.72f, pal.bgDeep.b * 0.72f, 0.76f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 16));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6, 4));
    ImGui::BeginChild("##LeftRail", ImVec2(width, height), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Hairline right divider
    ImVec2 wp = ImGui::GetWindowPos();
    dl->AddLine(ImVec2(wp.x + width - 1, wp.y), ImVec2(wp.x + width - 1, wp.y + height), IM_COL32(255, 255, 255, 16), 1.f);

    // Brand Orb + Logo
    ImVec2 lp = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton("##brand", ImVec2(width - 28.f, 38.f))) {
        m_activeTab = AppTab::Soundboard;
    }
    float bassR = 11.f + s.meters.bassEnergy * 4.f + s.meters.beatPunch * 2.5f;
    ImVec2 orb(lp.x + 15.f, lp.y + 19.f);
    dl->AddCircleFilled(orb, bassR * 1.45f, U32(pal.primary, 0.16f + s.meters.bassEnergy * 0.22f), 24);
    dl->AddCircleFilled(orb, bassR * 0.85f, U32(pal.primary, 0.96f), 24);
    dl->AddCircle(orb, bassR * 1.08f, U32(pal.accent, 0.72f), 24, 1.6f);
    dl->AddText(m_fontTitle, m_fontTitle->LegacySize, Snap(lp.x + 40.f, lp.y + 7.f), U32(pal.textMain), "BOOM");
    float bw = m_fontTitle->CalcTextSizeA(m_fontTitle->LegacySize, FLT_MAX, 0.f, "BOOM").x;
    dl->AddText(m_fontTitle, m_fontTitle->LegacySize, Snap(lp.x + 40.f + bw, lp.y + 7.f), U32(pal.primary), "DECK");

    ImGui::Dummy(ImVec2(0, 12));

    // Clean vertical navigation with gliding active pill indicator!
    bool micReady = s.audio.isMicOutputActive();
    float navStartY = ImGui::GetCursorScreenPos().y;
    float navLeftX = ImGui::GetCursorScreenPos().x;
    float navItemW = ImGui::GetContentRegionAvail().x;
    float navStep = 40.f; // 36px item + 4px spacing
    float targetPillY = navStartY + static_cast<int>(m_activeTab) * navStep;
    if (!m_navPillInit) { m_navPillY = targetPillY; m_navPillInit = true; }
    m_navPillY += (targetPillY - m_navPillY) * std::min(1.f, ImGui::GetIO().DeltaTime * 16.f);

    Color4 navCol = (m_activeTab == AppTab::Fx) ? pal.accent
                  : (m_activeTab == AppTab::Stats) ? pal.secondary : pal.primary;
    dl->AddRectFilled(ImVec2(navLeftX, m_navPillY), ImVec2(navLeftX + navItemW, m_navPillY + 36.f),
                      U32(navCol, 0.16f), 10.f);
    dl->AddRectFilled(ImVec2(navLeftX + 2, m_navPillY + 8), ImVec2(navLeftX + 5, m_navPillY + 28),
                      U32(navCol, 0.96f), 2.f);

    if (drawNavItem("nSb",  "Soundboard",   pal.primary,   m_activeTab == AppTab::Soundboard)) m_activeTab = AppTab::Soundboard;
    if (drawNavItem("nFx",  "FX & Presets", pal.accent,    m_activeTab == AppTab::Fx))         m_activeTab = AppTab::Fx;
    if (drawNavItem("nSt",  "Stats",        pal.secondary, m_activeTab == AppTab::Stats))      m_activeTab = AppTab::Stats;
    if (drawNavItem("nSet", "Settings",     pal.primary,   m_activeTab == AppTab::Settings, !micReady)) m_activeTab = AppTab::Settings;

    ImGui::Dummy(ImVec2(0, 10));
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0, 8));

    // Playlists header + subtle '+'
    ImGui::PushFont(m_fontSmall);
    ImGui::TextDisabled("PLAYLISTS");
    ImGui::PopFont();
    ImGui::SameLine(width - 54.f);
    if (drawPillButton("addPl", "+", ImVec2(24, 22), pal.primary, false, 0.f, true)) {
        s.showNewPlaylistPopup = true;
        m_playlistNameBuf[0] = '\0';
    }
    ImGui::Dummy(ImVec2(0, 2));

    // Playlist rows
    float plH = std::max(80.f, ImGui::GetContentRegionAvail().y - 84.f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::BeginChild("##PlScroll", ImVec2(0, plH), false);
    auto& playlists = s.getPlaylists();
    for (int i = 0; i < static_cast<int>(playlists.size()); ++i) {
        const auto& pl = playlists[i];
        bool sel = (i == s.getActivePlaylistIndex()) && (m_activeTab == AppTab::Soundboard);
        ImVec2 rp = ImGui::GetCursorScreenPos();
        ImVec2 rsz(ImGui::GetContentRegionAvail().x, 30.f);
        ImGui::PushID(i + 200);
        bool clk = ImGui::InvisibleButton("##pl", rsz);
        bool hov = ImGui::IsItemHovered();
        if (ImGui::BeginPopupContextItem("##plCtx")) {
            if (ImGui::MenuItem("Rename")) {
                s.setActivePlaylistIndex(i);
                strncpy(m_playlistNameBuf, pl.name.c_str(), sizeof(m_playlistNameBuf) - 1);
                s.showRenamePlaylistPopup = true;
            }
            if (playlists.size() > 1 && ImGui::MenuItem("Delete")) {
                s.setActivePlaylistIndex(i);
                s.deleteActivePlaylist();
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();

        if (sel) dl->AddRectFilled(rp, ImVec2(rp.x + rsz.x, rp.y + rsz.y), IM_COL32(255, 255, 255, 18), 8.f);
        else if (hov) dl->AddRectFilled(rp, ImVec2(rp.x + rsz.x, rp.y + rsz.y), IM_COL32(255, 255, 255, 10), 8.f);

        char cnt[16];
        snprintf(cnt, sizeof(cnt), "%zu", pl.sounds.size());
        ImFont* plFont = sel ? m_fontBold : m_fontMain;
        std::string shapedPl = ShapeArabicForImGui(pl.name);
        ImVec2 csz = m_fontSmall->CalcTextSizeA(m_fontSmall->LegacySize, FLT_MAX, 0.f, cnt);
        ImVec4 clip(rp.x + 10.f, rp.y, rp.x + rsz.x - csz.x - 16.f, rp.y + rsz.y);
        dl->AddText(plFont, plFont->LegacySize, Snap(rp.x + 12.f, rp.y + 7.f),
                    sel ? IM_COL32(255, 255, 255, 255) : IM_COL32(202, 210, 232, 230),
                    shapedPl.c_str(), nullptr, 0.f, &clip);
        dl->AddText(m_fontSmall, m_fontSmall->LegacySize, Snap(rp.x + rsz.x - csz.x - 10.f, rp.y + 8.f),
                    sel ? U32(pal.primary) : IM_COL32(150, 160, 188, 195), cnt);
        if (clk) {
            s.setActivePlaylistIndex(i);
            m_activeTab = AppTab::Soundboard;
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();

    // Clean bottom import actions
    ImGui::Dummy(ImVec2(0, 6));
    if (drawPillButton("addSnd", "+ Add Sounds", ImVec2(-1, 32), pal.primary, true)) {
        s.openAddFilesDialog(hwnd);
    }
    ImGui::Dummy(ImVec2(0, 2));
    if (drawPillButton("addFld", "Add Folder", ImVec2(-1, 28), pal.secondary, false, 0.f, true)) {
        s.openAddFolderDialog(hwnd);
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
}

void UiRenderer::renderHeader(AppState& s, float width) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22, 12));
    ImGui::BeginChild("##Header", ImVec2(width, 54.f), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);

    if (ImGui::BeginTable("##HdrTbl", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoBordersInBody)) {
        ImGui::TableSetupColumn("Title", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Right", ImGuiTableColumnFlags_WidthFixed, 304.f);
        ImGui::TableNextRow(0, 32.f);

        ImGui::TableNextColumn();
        std::string heading;
        std::string sub;
        switch (m_activeTab) {
            case AppTab::Soundboard:
                if (auto* pl = s.getActivePlaylist()) {
                    heading = ShapeArabicForImGui(pl->name);
                    sub = std::to_string(pl->sounds.size()) + " sounds  ·  " +
                          FormatDuration(s.getPlaylistTotalDuration()) + "  ·  " +
                          std::to_string(s.getPlaylistTotalPlays()) + " plays";
                } else heading = "Soundboard";
                break;
            case AppTab::Fx:
                heading = "FX & Presets";
                sub = "Active: " + s.getActivePresetDisplayName();
                break;
            case AppTab::Stats:
                heading = "Stats";
                sub = std::to_string((int)std::round(s.fpsSmoothed)) + " FPS";
                break;
            case AppTab::Settings:
                heading = "Settings";
                sub = s.audio.isMicOutputActive() ? "Virtual mic connected" : "Mic setup needed";
                break;
        }
        ImGui::PushFont(m_fontTitle);
        ImGui::TextColored(V4(pal.textMain), "%s", heading.c_str());
        ImGui::PopFont();
        if (!sub.empty()) {
            ImGui::SameLine(0, 12);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 6.f);
            ImGui::PushFont(m_fontSmall);
            ImGui::TextDisabled("%s", sub.c_str());
            ImGui::PopFont();
        }
        if (s.updateAvailable && !s.updateDismissed) {
            std::string tag = s.updater.latestTag();
            std::string uLbl = "Update " + tag;
            float uW = std::max(88.f, m_fontSmall->CalcTextSizeA(m_fontSmall->LegacySize, FLT_MAX, 0.f, uLbl.c_str()).x + 22.f);
            float pulse = 0.45f + 0.35f * std::sin(s.vfx.getTime() * 4.5f);
            ImGui::SameLine(0, 12);
            ImGui::SetCursorPosY(std::max(0.f, ImGui::GetCursorPosY() - 3.f));
            if (drawPillButton("updHdr", uLbl.c_str(), ImVec2(uW, 24.f), pal.primary, true, pulse)) {
                s.showUpdateModal = true;
            }
            ImGui::SameLine(0, 3);
            if (drawPillButton("updDis", "x", ImVec2(22.f, 24.f), pal.textDim, false, 0.f, true)) {
                s.updateDismissed = true;
            }
        }

        ImGui::TableNextColumn();
        RouteMode rm = s.audio.getRouteMode();
        if (drawPillButton("rSpk", "Speaker", ImVec2(74, 30), pal.primary, rm == RouteMode::SpeakerOnly, 0.f, true)) {
            s.audio.setRouteMode(RouteMode::SpeakerOnly);
            s.dirtySave = true; s.saveCooldown = 0.2f;
        }
        ImGui::SameLine(0, 4);
        if (drawPillButton("rMic", "Mic", ImVec2(50, 30), pal.accent, rm == RouteMode::MicOnly, 0.f, true)) {
            s.audio.setRouteMode(RouteMode::MicOnly);
            if (!s.audio.isMicOutputActive()) {
                m_activeTab = AppTab::Settings;
                s.addToast("Connect a virtual mic in Settings!", Color4{1.f, 0.72f, 0.18f, 1.f}, 3.0f);
            }
            s.dirtySave = true; s.saveCooldown = 0.2f;
        }
        ImGui::SameLine(0, 4);
        if (drawPillButton("rBoth", "Both", ImVec2(58, 30), pal.secondary, rm == RouteMode::Both, 0.f, true)) {
            s.audio.setRouteMode(RouteMode::Both);
            s.dirtySave = true; s.saveCooldown = 0.2f;
        }
        ImGui::SameLine(0, 12);
        if (drawPillButton("stopTop", "Stop", ImVec2(74, 30), pal.danger, s.playback.isPlaying,
                           s.playback.isPlaying ? (0.35f + 0.3f * std::sin(s.vfx.getTime() * 6.f)) : 0.f, false)) {
            s.stopAll();
        }
        ImGui::EndTable();
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void UiRenderer::renderSoundboardView(AppState& s, HWND hwnd, float width, float height) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();

    renderHeroVisualizer(s, width);
    ImGui::Dummy(ImVec2(0, 8));
    renderWaveformBar(s, width);
    ImGui::Dummy(ImVec2(0, 8));

    // Whisper-clean transport + search row
    if (ImGui::BeginTable("##TrTbl", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoBordersInBody)) {
        ImGui::TableSetupColumn("Tr", ImGuiTableColumnFlags_WidthFixed, 344.f);
        ImGui::TableSetupColumn("Sr", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableNextRow(0, 32.f);

        ImGui::TableNextColumn();
        if (drawPillButton("prev", "<<", ImVec2(38, 30), pal.primary, false, 0.f, true)) s.playPrev();
        ImGui::SameLine(0, 5);
        bool playing = s.playback.isPlaying && !s.playback.isPaused;
        if (drawPillButton("play", playing ? "Pause" : "Play", ImVec2(72, 30), pal.primary, playing, s.meters.beatPunch * 0.45f)) {
            if (s.playback.isPlaying) s.audio.pauseToggle();
            else if (auto* pl = s.getActivePlaylist(); pl && !pl->sounds.empty()) s.playSoundItem(pl->sounds[0]);
        }
        ImGui::SameLine(0, 5);
        if (drawPillButton("next", ">>", ImVec2(38, 30), pal.primary, false, 0.f, true)) s.playNext(false);
        ImGui::SameLine(0, 5);
        const char* repLbl = (s.repeatMode == RepeatMode::Off) ? "Loop: Off"
                           : (s.repeatMode == RepeatMode::RepeatOne) ? "Loop: 1" : "Loop: All";
        if (drawPillButton("rep", repLbl, ImVec2(82, 30), pal.accent, s.repeatMode != RepeatMode::Off, 0.f, true)) {
            s.repeatMode = static_cast<RepeatMode>((static_cast<int>(s.repeatMode) + 1) % 3);
            s.audio.setLoopActiveVoice(s.repeatMode == RepeatMode::RepeatOne);
            s.dirtySave = true; s.saveCooldown = 0.3f;
        }
        ImGui::SameLine(0, 5);
        if (drawPillButton("ovlp", s.overlapMode ? "Overlap" : "Single", ImVec2(74, 30),
                           pal.primary, !s.overlapMode, 0.f, true)) {
            s.overlapMode = !s.overlapMode;
            s.addToast(s.overlapMode ? "Overlap ON — sounds stack" : "Single ON — new sound stops previous", pal.primary, 2.0f);
            s.dirtySave = true; s.saveCooldown = 0.25f;
        }

        ImGui::TableNextColumn();
        float remW = ImGui::GetContentRegionAvail().x;
        if (remW > 110.f) {
            ImGui::SetNextItemWidth(std::max(72.f, remW - 44.f));
            ImGui::InputTextWithHint("##srch", "Search sounds...", s.searchQuery, sizeof(s.searchQuery));
            ImGui::SameLine(0, 6);
            if (drawPillButton("moreTr", "...", ImVec2(36, 30), pal.primary, s.shuffle || s.viewMode == ViewMode::List, 0.f, true)) {
                ImGui::OpenPopup("##MoreTrPop");
            }
            if (ImGui::BeginPopup("##MoreTrPop")) {
                if (ImGui::MenuItem("Shuffle", nullptr, s.shuffle)) {
                    s.shuffle = !s.shuffle;
                    s.dirtySave = true; s.saveCooldown = 0.3f;
                }
                if (ImGui::MenuItem("Grid View", nullptr, s.viewMode == ViewMode::Grid)) {
                    s.viewMode = ViewMode::Grid;
                    s.dirtySave = true; s.saveCooldown = 0.3f;
                }
                if (ImGui::MenuItem("List View", nullptr, s.viewMode == ViewMode::List)) {
                    s.viewMode = ViewMode::List;
                    s.dirtySave = true; s.saveCooldown = 0.3f;
                }
                ImGui::EndPopup();
            }
        }
        ImGui::EndTable();
    }

    ImGui::Dummy(ImVec2(0, 10));
    float availH = ImGui::GetContentRegionAvail().y;
    if (s.viewMode == ViewMode::Grid) renderSoundGrid(s, hwnd, availH);
    else renderSoundList(s, hwnd, availH);
}

void UiRenderer::renderHeroVisualizer(AppState& s, float width) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    const float heroH = 104.f;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImVec2 p1(p0.x + width, p0.y + heroH);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(p0, p1, U32(Color4{pal.bgDeep.r, pal.bgDeep.g, pal.bgDeep.b, 0.56f}), 16.f);

    // Reactive radial bass orb
    ImVec2 orbC(p0.x + 56.f, p0.y + heroH * 0.5f);
    float baseR = 22.f + s.meters.bassEnergy * 8.f + s.meters.beatPunch * 5.f;
    dl->AddCircleFilled(orbC, baseR * 1.6f, U32(pal.accent, 0.08f + s.meters.bassEnergy * 0.18f), 32);
    const int radBars = 24;
    float spin = s.vfx.getTime() * (0.40f + s.getMemeIntensity() * 0.85f);
    for (int i = 0; i < radBars; ++i) {
        float ang = spin + (i * 6.28318f / radBars);
        float mag = s.meters.spectrum[(i * kSpectrumBars) / radBars];
        float r0 = baseR + 2.f;
        float r1 = r0 + 3.f + mag * 18.f;
        Color4 col = Color4::Lerp(pal.primary, pal.accent, static_cast<float>(i) / radBars);
        dl->AddLine(ImVec2(orbC.x + std::cos(ang) * r0, orbC.y + std::sin(ang) * r0),
                    ImVec2(orbC.x + std::cos(ang) * r1, orbC.y + std::sin(ang) * r1),
                    U32(col, 0.88f), 2.3f);
    }
    dl->AddCircleFilled(orbC, baseR * 0.72f, U32(pal.bgDeep, 0.94f), 28);
    dl->AddCircle(orbC, baseR * 0.72f, U32(pal.primary, 0.90f), 28, 1.8f);

    // Track title + optional active preset chip
    float tx = p0.x + 114.f;
    std::string rawTitle = s.playback.activeTitle.empty() ? "Ready — click a sound or press a hotkey" : s.playback.activeTitle;
    std::string title = ShapeArabicForImGui(rawTitle);
    dl->AddText(m_fontBold, m_fontBold->LegacySize, Snap(tx, p0.y + 12.f), U32(pal.textMain), title.c_str());

    FxSettings fx = s.audio.getFxSettings();
    if (fx.preset != FxPresetId::Clean || !s.activeCustomPresetId.empty()) {
        std::string pName = s.getActivePresetDisplayName();
        ImVec2 psz = m_fontSmall->CalcTextSizeA(m_fontSmall->LegacySize, FLT_MAX, 0.f, pName.c_str());
        Color4 pc = (s.getMemeIntensity() > 0.5f) ? Color4{1.f, 0.36f, 0.08f, 1.f} : pal.accent;
        ImVec2 b0 = Snap(p1.x - psz.x - 28.f, p0.y + 12.f);
        ImVec2 b1 = Snap(p1.x - 14.f, p0.y + 34.f);
        dl->AddRectFilled(b0, b1, U32(pc, 0.24f), 10.f);
        dl->AddText(m_fontSmall, m_fontSmall->LegacySize, Snap(b0.x + 7.f, b0.y + 4.f), IM_COL32(255, 255, 255, 245), pName.c_str());
    }

    // Fluid 56-bar spectrum
    constexpr int bars = 56;
    float sx0 = tx, sx1 = p1.x - 18.f;
    float syBot = p1.y - 12.f;
    float maxH = 52.f;
    float specW = std::max(80.f, sx1 - sx0);
    float gap = 3.0f;
    float bw = std::max(2.f, (specW - gap * (bars - 1)) / bars);
    for (int b = 0; b < bars; ++b) {
        float mag = std::clamp(s.meters.spectrum[(b * kSpectrumBars) / bars], 0.04f, 1.0f);
        float bh = mag * maxH;
        float bx = sx0 + b * (bw + gap);
        float t = static_cast<float>(b) / (bars - 1);
        Color4 top = (s.getMemeIntensity() > 0.5f)
                     ? Color4::Lerp(Color4{1.f, 0.82f, 0.14f, 1.f}, Color4{1.f, 0.12f, 0.24f, 1.f}, t)
                     : Color4::Lerp(pal.primary, pal.accent, t);
        dl->AddRectFilled(ImVec2(bx, syBot - bh), ImVec2(bx + bw, syBot), U32(top, 0.86f), 2.5f);
    }

    ImGui::Dummy(ImVec2(width, heroH));
}

void UiRenderer::renderWaveformBar(AppState& s, float width) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    const float barH = 28.f;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImVec2 p1(p0.x + width, p0.y + barH);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    double dur = s.playback.durationSec;
    double pos = s.playback.positionSec;
    float prog = (dur > 0.01) ? static_cast<float>(std::clamp(pos / dur, 0.0, 1.0)) : 0.f;
    if (m_isDraggingSeek) prog = m_dragSeekFrac;

    const SoundItem* activeItem = s.findSoundById(s.playback.activeSoundId);
    ImGui::InvisibleButton("##WfSeek", ImVec2(width, barH));
    bool hov = ImGui::IsItemHovered();
    bool act = ImGui::IsItemActive();

    const float padX = 52.f;
    const float waveW = std::max(40.f, width - padX * 2.f);
    if (act && dur > 0.01) {
        m_isDraggingSeek = true;
        m_dragSeekFrac = std::clamp((ImGui::GetMousePos().x - (p0.x + padX)) / waveW, 0.f, 1.f);
        prog = m_dragSeekFrac;
    } else if (m_isDraggingSeek) {
        s.audio.seek(m_dragSeekFrac * dur);
        m_isDraggingSeek = false;
    }

    const float midY = (p0.y + p1.y) * 0.5f;
    const int drawBars = 96;
    const float gap = 2.5f;
    const float bw = std::max(1.5f, (waveW - gap * (drawBars - 1)) / drawBars);
    for (int i = 0; i < drawBars; ++i) {
        float f = static_cast<float>(i) / (drawBars - 1);
        float amp = 0.20f;
        if (activeItem && !activeItem->waveform.empty()) {
            size_t wi = std::min(activeItem->waveform.size() - 1, static_cast<size_t>(f * activeItem->waveform.size()));
            amp = std::clamp(activeItem->waveform[wi], 0.14f, 1.0f);
        } else {
            amp = 0.15f + 0.07f * std::sin(i * 0.35f + s.vfx.getTime() * 1.8f);
        }
        float bh = amp * (barH - 8.f);
        float bx = p0.x + padX + i * (bw + gap);
        bool played = (f <= prog);
        Color4 col = played ? Color4::Lerp(pal.primary, pal.accent, f) : Color4{1.f, 1.f, 1.f, 0.20f};
        dl->AddRectFilled(ImVec2(bx, midY - bh * 0.5f), ImVec2(bx + bw, midY + bh * 0.5f),
                          U32(col, played ? 0.95f : (hov ? 0.50f : 0.32f)), 2.f);
    }

    float px = p0.x + padX + prog * waveW;
    dl->AddLine(ImVec2(px, p0.y + 3), ImVec2(px, p1.y - 3), IM_COL32(255, 255, 255, 235), 2.f);

    std::string curT = FormatDurationPrecise(m_isDraggingSeek ? m_dragSeekFrac * dur : pos);
    std::string totT = FormatDuration(dur);
    dl->AddText(m_fontMono, m_fontMono->LegacySize, Snap(p0.x + 2, midY - 6.f), IM_COL32(240, 245, 255, 225), curT.c_str());
    ImVec2 tsz = m_fontMono->CalcTextSizeA(m_fontMono->LegacySize, FLT_MAX, 0.f, totT.c_str());
    dl->AddText(m_fontMono, m_fontMono->LegacySize, Snap(p1.x - tsz.x - 2, midY - 6.f), U32(pal.textDim, 0.95f), totT.c_str());
}

static std::vector<int> FilterSounds(const Playlist& pl, const char* query) {
    std::string q = query ? query : "";
    std::transform(q.begin(), q.end(), q.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    std::vector<int> out;
    for (int i = 0; i < static_cast<int>(pl.sounds.size()); ++i) {
        if (!q.empty()) {
            std::string t = pl.sounds[i].title;
            std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            if (t.find(q) == std::string::npos) continue;
        }
        out.push_back(i);
    }
    return out;
}

void UiRenderer::renderSoundGrid(AppState& s, HWND hwnd, float availH) {
    auto* pl = s.getActivePlaylist();
    if (!pl) return;
    const ThemePalette& pal = s.vfx.getCurrentPalette();

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 8));
    ImGui::BeginChild("##GridScroll", ImVec2(0, availH), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_None);
    auto indices = FilterSounds(*pl, s.searchQuery);

    if (indices.empty()) {
        ImGui::Dummy(ImVec2(0, 50));
        ImGui::TextDisabled("Drop audio files here or click '+ Add Sounds' on the left.");
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        return;
    }

    const float availW = ImGui::GetContentRegionAvail().x;
    const int cols = std::clamp(static_cast<int>(availW / 215.f), 2, 5);
    const float gap = 14.f;
    const float cardW = (availW - gap * (cols - 1)) / cols;
    const float cardH = 114.f;
    float dt = ImGui::GetIO().DeltaTime;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 winPos = ImGui::GetWindowPos();
    ImVec2 winSize = ImGui::GetWindowSize();
    dl->PushClipRect(winPos, ImVec2(winPos.x + winSize.x, winPos.y + winSize.y), true);

    for (size_t k = 0; k < indices.size(); ++k) {
        SoundItem& item = pl->sounds[indices[k]];
        if (k % cols != 0) ImGui::SameLine(0.f, gap);

        ImGui::PushID(item.id.c_str());
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        bool clicked = ImGui::InvisibleButton("##pad", ImVec2(cardW, cardH));
        bool hov = ImGui::IsItemHovered();

        if (ImGui::BeginPopupContextItem("##ctx")) {
            if (ImGui::MenuItem("Play")) s.playSoundItem(item, p0.x + cardW * 0.5f, p0.y + cardH * 0.5f);
            if (ImGui::MenuItem("Set Cover Image...")) {
                std::string imgPath;
                if (s.openPickImageDialog(hwnd, imgPath)) s.setSoundImage(item.id, imgPath);
            }
            if (!item.imagePath.empty() && ImGui::MenuItem("Clear Cover Image")) s.setSoundImage(item.id, "");
            if (ImGui::MenuItem(item.favorite ? "Unfavorite" : "Favorite")) {
                item.favorite = !item.favorite;
                s.dirtySave = true; s.saveCooldown = 0.4f;
            }
            if (ImGui::MenuItem("Edit / Image / Hotkey...")) {
                s.editingSoundId = item.id;
                strncpy(m_soundTitleBuf, item.title.c_str(), sizeof(m_soundTitleBuf) - 1);
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Remove")) {
                std::string rm = item.id;
                ImGui::EndPopup();
                ImGui::PopID();
                s.removeSound(rm);
                break;
            }
            ImGui::EndPopup();
        }

        item.hoverAnim += ((hov ? 1.f : 0.f) - item.hoverAnim) * std::min(1.f, dt * 14.f);
        bool isActive = (s.playback.isPlaying && s.playback.activeSoundId == item.id);
        Color4 tagCol = GetSoundTagColor(item.colorTag);
        float expand = item.hoverAnim * 2.5f + item.pressFlash * 3.5f;
        ImVec2 c0(p0.x - expand, p0.y - expand);
        ImVec2 c1(p0.x + cardW + expand, p0.y + cardH + expand);

        // Soft bloom on hover/play
        if (item.hoverAnim > 0.05f || isActive || item.pressFlash > 0.05f) {
            float ga = 0.12f * item.hoverAnim + (isActive ? 0.22f + s.meters.bassEnergy * 0.14f : 0.f) + item.pressFlash * 0.40f;
            dl->AddRectFilled(ImVec2(c0.x - 4, c0.y - 4), ImVec2(c1.x + 4, c1.y + 4), U32(tagCol, ga), 16.f);
        }

        // Clean borderless translucent card
        dl->AddRectFilled(c0, c1, IM_COL32(18, 20, 34, hov ? 220 : 182), 14.f);

        // Smooth cover image fade-in + subtle hover zoom (object-fit: cover + gradient scrim!)
        const CachedImage* img = s.images.get(item.imagePath);
        if (img && img->srv) {
            item.coverFade = std::min(1.0f, item.coverFade + dt * 3.8f);
            float u0, v0, u1, v1;
            ImageCache::computeCoverUV(img->width, img->height, c1.x - c0.x, c1.y - c0.y, u0, v0, u1, v1);
            // Subtle smooth zoom on hover / active bass punch
            float zoom = 1.0f + item.hoverAnim * 0.08f + (isActive ? s.meters.bassEnergy * 0.04f : 0.f);
            float um = 0.5f * (u0 + u1), vm = 0.5f * (v0 + v1);
            float hu = 0.5f * (u1 - u0) / zoom, hv = 0.5f * (v1 - v0) / zoom;
            int imgA = static_cast<int>(item.coverFade * (hov ? 255.f : 230.f));
            dl->AddImageRounded((ImTextureID)(intptr_t)img->srv, c0, c1,
                                ImVec2(um - hu, vm - hv), ImVec2(um + hu, vm + hv),
                                IM_COL32(255, 255, 255, imgA), 14.f);
            int scrimTop = static_cast<int>(item.coverFade * (hov ? 82.f : 115.f));
            int scrimBot = static_cast<int>(item.coverFade * 222.f);
            dl->AddRectFilledMultiColor(c0, c1,
                IM_COL32(6, 8, 18, scrimTop), IM_COL32(6, 8, 18, scrimTop),
                IM_COL32(6, 8, 18, scrimBot), IM_COL32(6, 8, 18, scrimBot));
        } else {
            item.coverFade = 0.0f;
        }

        if (isActive && s.playback.durationSec > 0.01) {
            float pf = static_cast<float>(std::clamp(s.playback.positionSec / s.playback.durationSec, 0.0, 1.0));
            dl->AddRectFilled(c0, ImVec2(c0.x + (c1.x - c0.x) * pf, c1.y), U32(tagCol, 0.22f), 14.f);
        }

        // Subtle left color dot/bar only (no heavy outline!)
        dl->AddRectFilled(ImVec2(c0.x + 12, c0.y + 14), ImVec2(c0.x + 16, c0.y + 34), U32(tagCol, 0.95f), 2.f);
        if (isActive || hov) {
            dl->AddRect(c0, c1, U32(tagCol, isActive ? 0.85f : 0.42f), 14.f, 0, isActive ? 1.8f : 1.0f);
        }

        std::string dispTitle = ShapeArabicForImGui(item.title);
        ImVec4 clip(c0.x + 24, c0.y + 10, c1.x - 14, c1.y - 32);
        dl->AddText(m_fontBold, m_fontBold->LegacySize, Snap(c0.x + 26, c0.y + 15), IM_COL32(0, 0, 0, 185),
                    dispTitle.c_str(), nullptr, cardW - 40.f, &clip);
        dl->AddText(m_fontBold, m_fontBold->LegacySize, Snap(c0.x + 25, c0.y + 14), IM_COL32(252, 253, 255, 255),
                    dispTitle.c_str(), nullptr, cardW - 40.f, &clip);

        // Minimal footer: hotkey + duration + play count
        float metaY = c1.y - 25.f;
        float mx = c0.x + 14.f;
        if (item.hotkeyVk > 0) {
            const char* hk = VkToShortName(item.hotkeyVk);
            ImVec2 hsz = m_fontSmall->CalcTextSizeA(m_fontSmall->LegacySize, FLT_MAX, 0.f, hk);
            dl->AddRectFilled(Snap(mx, metaY - 2), Snap(mx + hsz.x + 10, metaY + 16), U32(tagCol, 0.34f), 6.f);
            dl->AddText(m_fontSmall, m_fontSmall->LegacySize, Snap(mx + 5, metaY - 1), IM_COL32(255, 255, 255, 245), hk);
            mx += hsz.x + 16.f;
        }
        dl->AddText(m_fontMono, m_fontMono->LegacySize, Snap(mx, metaY), IM_COL32(222, 230, 248, 215), FormatDuration(item.durationSec).c_str());

        if (item.playCount > 0) {
            char pc[24];
            snprintf(pc, sizeof(pc), "%u", item.playCount);
            ImVec2 pcsz = m_fontSmall->CalcTextSizeA(m_fontSmall->LegacySize, FLT_MAX, 0.f, pc);
            dl->AddText(m_fontSmall, m_fontSmall->LegacySize, Snap(c1.x - pcsz.x - 14, metaY), U32(tagCol, 0.95f), pc);
        }

        if (clicked) s.playSoundItem(item, p0.x + cardW * 0.5f, p0.y + cardH * 0.5f);
        ImGui::PopID();
    }
    dl->PopClipRect();
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void UiRenderer::renderSoundList(AppState& s, HWND hwnd, float availH) {
    auto* pl = s.getActivePlaylist();
    if (!pl) return;
    const ThemePalette& pal = s.vfx.getCurrentPalette();

    ImGui::BeginChild("##ListScroll", ImVec2(0, availH), false);
    auto indices = FilterSounds(*pl, s.searchQuery);

    if (ImGui::BeginTable("##PlTbl", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Title", ImGuiTableColumnFlags_WidthStretch, 3.0f);
        ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthFixed, 56.f);
        ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthFixed, 64.f);
        ImGui::TableSetupColumn("Plays", ImGuiTableColumnFlags_WidthFixed, 64.f);
        ImGui::TableHeadersRow();

        for (int i : indices) {
            SoundItem& item = pl->sounds[i];
            bool isActive = (s.playback.isPlaying && s.playback.activeSoundId == item.id);
            ImGui::TableNextRow();
            ImGui::PushID(item.id.c_str());

            ImGui::TableNextColumn();
            if (isActive) ImGui::PushStyleColor(ImGuiCol_Text, V4(pal.primary));
            std::string rowLbl = ShapeArabicForImGui(item.title) + "##row";
            if (ImGui::Selectable(rowLbl.c_str(), isActive, ImGuiSelectableFlags_SpanAllColumns, ImVec2(0, 30))) {
                s.playSoundItem(item);
            }
            if (isActive) ImGui::PopStyleColor();
            if (ImGui::BeginPopupContextItem()) {
                if (ImGui::MenuItem("Set Cover Image...")) {
                    std::string imgPath;
                    if (s.openPickImageDialog(hwnd, imgPath)) s.setSoundImage(item.id, imgPath);
                }
                if (ImGui::MenuItem("Edit / Image / Hotkey...")) {
                    s.editingSoundId = item.id;
                    strncpy(m_soundTitleBuf, item.title.c_str(), sizeof(m_soundTitleBuf) - 1);
                }
                if (ImGui::MenuItem("Remove")) {
                    std::string rm = item.id;
                    ImGui::EndPopup();
                    ImGui::PopID();
                    s.removeSound(rm);
                    break;
                }
                ImGui::EndPopup();
            }

            ImGui::TableNextColumn(); ImGui::TextDisabled("%s", item.hotkeyVk ? VkToShortName(item.hotkeyVk) : "-");
            ImGui::TableNextColumn(); ImGui::TextDisabled("%s", FormatDuration(item.durationSec).c_str());
            ImGui::TableNextColumn(); ImGui::Text("%u", item.playCount);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
}

void UiRenderer::renderFxView(AppState& s, float width, float height) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    FxSettings fx = s.audio.getFxSettings();

    if (ImGui::BeginTable("##FxGrid", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoBordersInBody)) {
        ImGui::TableNextRow();

        // LEFT: Built-in presets + My Custom Presets (always visible, zero scroll!)
        ImGui::TableNextColumn();
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 16));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 8));
        ImGui::BeginChild("##FxLeft", ImVec2(0, height), ImGuiChildFlags_AlwaysUseWindowPadding);

        ImGui::PushFont(m_fontBold);
        ImGui::TextColored(V4(pal.textMain), "Presets");
        ImGui::PopFont();
        float pw = (ImGui::GetContentRegionAvail().x - 8.f) * 0.5f;
        auto pb = [&](const char* id, const char* lbl, FxPresetId pid, Color4 col, float h = 38.f) {
            if (drawPillButton(id, lbl, ImVec2(pw, h), col, fx.preset == pid)) s.applyPreset(pid, true);
        };
        pb("fpMeme",  "Bass Boosted Meme", FxPresetId::BassBoostedMeme, Color4{1.f, 0.34f, 0.06f, 1.f}, 42.f);
        ImGui::SameLine(0, 8);
        pb("fpFried", "Deep Fried",        FxPresetId::DeepFried,       Color4{1.f, 0.14f, 0.22f, 1.f}, 42.f);
        pb("fpBad",   s.badMicEarrape ? "Bad Mic (EARRAPE)" : "Bad Mic",
           FxPresetId::BadMic, s.badMicEarrape ? Color4{1.f, 0.05f, 0.10f, 1.f} : Color4{0.96f, 0.62f, 0.18f, 1.f});
        ImGui::SameLine(0, 8);
        pb("fpBass",  "Bass Boost",        FxPresetId::BassBoost,       pal.primary);
        pb("fpMega",  "Megaphone",         FxPresetId::Megaphone,       Color4{1.f, 0.78f, 0.16f, 1.f});
        ImGui::SameLine(0, 8);
        pb("fpNc",    "Nightcore",         FxPresetId::Nightcore,       pal.secondary);
        pb("fpSlow",  "Slowed + Reverb",   FxPresetId::SlowedReverb,    Color4{0.35f, 0.85f, 1.f, 1.f});
        ImGui::SameLine(0, 8);
        pb("fpClean", "Clean",             FxPresetId::Clean,           pal.textDim);

        if (ImGui::Checkbox("Make Bad Mic Earrape (+44 dB)", &s.badMicEarrape)) {
            if (fx.preset == FxPresetId::BadMic) {
                s.applyPreset(FxPresetId::BadMic, s.badMicEarrape);
            }
            s.dirtySave = true; s.saveCooldown = 0.2f;
        }

        ImGui::Dummy(ImVec2(0, 8));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0, 6));

        ImGui::PushFont(m_fontBold);
        ImGui::TextColored(V4(pal.primary), "My Custom Presets");
        ImGui::PopFont();
        float availL = ImGui::GetContentRegionAvail().x;
        ImGui::SetNextItemWidth(std::max(100.f, availL - 100.f));
        bool enterSave = ImGui::InputTextWithHint("##cpIn", "Preset name...", m_customPresetNameBuf, sizeof(m_customPresetNameBuf),
                                                  ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine(0, 6);
        if (drawPillButton("cpSave", "Save", ImVec2(92, 30), pal.primary, true) || enterSave) {
            s.saveCustomPreset(m_customPresetNameBuf);
            m_customPresetNameBuf[0] = '\0';
        }
        if (s.customPresets.empty()) {
            ImGui::PushFont(m_fontSmall);
            ImGui::TextDisabled("Adjust sliders on the right, type a name, and hit Save.");
            ImGui::PopFont();
        } else {
            std::string delId;
            ImGui::BeginChild("##CpScroll", ImVec2(0, std::max(60.f, ImGui::GetContentRegionAvail().y - 54.f)), false);
            for (const auto& cp : s.customPresets) {
                ImGui::PushID(cp.id.c_str());
                bool act = (s.activeCustomPresetId == cp.id);
                char lbl[128];
                snprintf(lbl, sizeof(lbl), "%s   +%.0f dB", cp.name.c_str(), cp.micBoostDb);
                float rw = ImGui::GetContentRegionAvail().x;
                if (drawPillButton("ld", lbl, ImVec2(std::max(90.f, rw - 36.f), 32.f), act ? pal.accent : pal.secondary, act)) {
                    s.applyCustomPreset(cp.id, true);
                }
                ImGui::SameLine(0, 6);
                if (drawPillButton("rm", "x", ImVec2(28.f, 32.f), pal.danger, false, 0.f, true)) delId = cp.id;
                ImGui::PopID();
            }
            ImGui::EndChild();
            if (!delId.empty()) s.deleteCustomPreset(delId);
        }

        // Bottom live mic FX toggle right inside left card
        ImGui::SetCursorPosY(height - 46.f);
        bool vfxMic = s.audio.isRealMicFxEnabled();
        if (ImGui::Checkbox("Apply active preset to my real mic voice", &vfxMic)) {
            s.audio.setRealMicFxEnabled(vfxMic);
            if (vfxMic && !s.audio.isRealMicPassEnabled()) {
                s.audio.setRealMicPassEnabled(true);
                if (!s.audio.isRealMicActive() && s.audio.getRealMicInputDeviceIndex() >= 0) {
                    s.audio.setRealMicInputDevice(s.audio.getRealMicInputDeviceIndex());
                }
            }
            s.dirtySave = true; s.saveCooldown = 0.15f;
        }
        ImGui::EndChild();
        ImGui::PopStyleVar(2);

        // RIGHT: Mic Boost + Fine-Tune EQ & DSP (clean accurate % readouts)
        ImGui::TableNextColumn();
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 16));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 7));
        ImGui::BeginChild("##FxRight", ImVec2(0, height), ImGuiChildFlags_AlwaysUseWindowPadding);

        float boostDb = s.audio.getMicBoostDb();
        Color4 bCol = (boostDb >= 40.f) ? Color4{1.f, 0.14f, 0.20f, 1.f}
                    : (boostDb >= 28.f) ? Color4{1.f, 0.42f, 0.08f, 1.f}
                    : (boostDb >= 14.f) ? Color4{1.f, 0.80f, 0.12f, 1.f} : pal.primary;
        ImGui::PushFont(m_fontBold);
        ImGui::TextColored(V4(bCol), "Mic Boost  +%.0f dB", boostDb);
        ImGui::PopFont();
        float rw = ImGui::GetContentRegionAvail().x;
        float prevB = boostDb;
        drawThinSlider("fxBst", &boostDb, 0.f, 48.f, bCol, rw, 22.f);
        if (std::fabs(boostDb - prevB) > 0.01f) {
            s.audio.setMicBoostDb(boostDb);
            s.dirtySave = true; s.saveCooldown = 0.35f;
        }
        float cmw = (rw - 12.f) / 3.f;
        auto cb = [&](const char* id, const char* lbl, BoostClipMode m, Color4 col) {
            if (drawPillButton(id, lbl, ImVec2(cmw, 28), col, fx.clipMode == m, 0.f, true)) {
                fx.clipMode = m;
                s.audio.setFxSettings(fx);
                s.dirtySave = true; s.saveCooldown = 0.35f;
            }
        };
        cb("cLim", "Limiter", BoostClipMode::Limiter, pal.primary);
        ImGui::SameLine(0, 6);
        cb("cSat", "Saturate", BoostClipMode::Saturate, Color4{1.f, 0.68f, 0.12f, 1.f});
        ImGui::SameLine(0, 6);
        cb("cHrd", "HardClip", BoostClipMode::HardClip, Color4{1.f, 0.16f, 0.24f, 1.f});

        ImGui::Dummy(ImVec2(0, 6));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0, 4));

        ImGui::PushFont(m_fontBold);
        ImGui::TextColored(V4(pal.textMain), "EQ & Effects");
        ImGui::PopFont();

        bool ch = false;
        auto sRow = [&](const char* id, const char* lbl, float* v, float mn, float mx, const char* fmt, const Color4& col) {
            char valBuf[48];
            snprintf(valBuf, sizeof(valBuf), fmt, *v);
            ImGui::PushFont(m_fontSmall);
            ImGui::TextDisabled("%s", lbl);
            ImGui::SameLine(rw - ImGui::CalcTextSize(valBuf).x);
            ImGui::TextColored(V4(pal.textMain), "%s", valBuf);
            ImGui::PopFont();
            float old = *v;
            drawThinSlider(id, v, mn, mx, col, rw, 18.f);
            if (std::fabs(*v - old) > 0.001f) ch = true;
        };

        sRow("sSub",  "Sub Bass (60 Hz)", &fx.subBassDb, -12.f, 28.f, "%+.1f dB", pal.primary);
        sRow("sBas",  "Bass (145 Hz)",    &fx.bassDb,    -12.f, 24.f, "%+.1f dB", pal.primary);
        sRow("sMid",  "Mid (900 Hz)",     &fx.midDb,     -12.f, 18.f, "%+.1f dB", pal.secondary);
        sRow("sTrb",  "Treble (6 kHz)",   &fx.trebleDb,  -12.f, 18.f, "%+.1f dB", pal.secondary);

        float subhP = fx.subHarmonic * 100.f;
        float drvP  = fx.drive * 100.f;
        float bcP   = fx.bitcrush * 100.f;
        float revP  = fx.reverb * 100.f;
        sRow("sRmb",  "Sub Rumble",       &subhP, 0.f, 180.f, "%.0f%%", pal.accent);
        sRow("sDrv",  "Drive / Crunch",   &drvP,  0.f, 100.f, "%.0f%%", pal.accent);
        sRow("sBc",   "Bitcrush",         &bcP,   0.f, 100.f, "%.0f%%", Color4{1.f, 0.42f, 0.10f, 1.f});
        sRow("sRev",  "Reverb",           &revP,  0.f, 100.f, "%.0f%%", pal.primary);
        sRow("sSpd",  "Speed / Pitch",    &fx.speed, 0.5f, 2.0f, "%.2fx", pal.secondary);
        fx.subHarmonic = subhP / 100.f;
        fx.drive       = drvP  / 100.f;
        fx.bitcrush    = bcP   / 100.f;
        fx.reverb      = revP  / 100.f;

        ch |= ImGui::Checkbox("Megaphone Bandpass", &fx.bandpass);
        if (ch) {
            fx.preset = FxPresetId::Custom;
            s.activeCustomPresetId.clear();
            s.audio.setFxSettings(fx);
            s.dirtySave = true; s.saveCooldown = 0.4f;
        }

        ImGui::SameLine(rw - 92.f);
        if (drawPillButton("rstFx", "Reset", ImVec2(92, 26), pal.textDim, false, 0.f, true)) {
            s.applyPreset(FxPresetId::Clean, false);
        }

        ImGui::EndChild();
        ImGui::PopStyleVar(2);

        ImGui::EndTable();
    }
}

void UiRenderer::renderStatsView(AppState& s, float width, float height) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::BeginChild("##StatsView", ImVec2(width, height), false);

    auto tile = [&](const char* id, const char* lbl, const std::string& val, const Color4& col) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 16));
        ImGui::BeginChild(id, ImVec2(0, 92.f), ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::PushFont(m_fontSmall);
        ImGui::TextDisabled("%s", lbl);
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(0, 4));
        ImGui::PushFont(m_fontBig);
        ImGui::TextColored(V4(col), "%s", val.c_str());
        ImGui::PopFont();
        ImGui::EndChild();
        ImGui::PopStyleVar();
    };

    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(7, 7));
    if (ImGui::BeginTable("##StatGrid", 3, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoBordersInBody)) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn(); tile("st1", "SOUNDS",       std::to_string(s.getTotalSoundCount()), pal.primary);
        ImGui::TableNextColumn(); tile("st2", "TOTAL PLAYS",  std::to_string(s.stats.totalPlaysAllTime), pal.accent);
        ImGui::TableNextColumn(); tile("st3", "BASS BOOSTED", std::to_string(s.stats.totalBassBoostPlays), Color4{1.f, 0.44f, 0.10f, 1.f});
        ImGui::TableNextRow();
        char pk[32]; snprintf(pk, sizeof(pk), "%+.1f dB", s.stats.peakDbEver);
        ImGui::TableNextColumn(); tile("st4", "TIME PLAYED",  FormatDuration(s.stats.totalPlaySeconds), pal.secondary);
        ImGui::TableNextColumn(); tile("st5", "PEAK dB HIT",  pk, Color4{1.f, 0.22f, 0.26f, 1.f});
        ImGui::TableNextColumn(); tile("st6", "BEST COMBO",   "x" + std::to_string(s.stats.highestCombo), Color4{1.f, 0.84f, 0.16f, 1.f});
        ImGui::EndTable();
    }
    ImGui::PopStyleVar();

    ImGui::Dummy(ImVec2(0, 14));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 16));
    ImGui::BeginChild("##TopList", ImVec2(0, std::max(120.f, ImGui::GetContentRegionAvail().y)), ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PushFont(m_fontBold);
    ImGui::TextColored(V4(pal.textMain), "Top Played");
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 8));

    if (auto* pl = s.getActivePlaylist()) {
        std::vector<const SoundItem*> sorted;
        for (const auto& it : pl->sounds) sorted.push_back(&it);
        std::sort(sorted.begin(), sorted.end(), [](const SoundItem* a, const SoundItem* b) { return a->playCount > b->playCount; });
        int shown = std::min(6, (int)sorted.size());
        uint32_t maxP = (shown > 0 && sorted[0]->playCount > 0) ? sorted[0]->playCount : 1;
        float barW = ImGui::GetContentRegionAvail().x;
        for (int i = 0; i < shown; ++i) {
            ImGui::Text("%d.  %s", i + 1, ShapeArabicForImGui(sorted[i]->title).c_str());
            char cnt[24]; snprintf(cnt, sizeof(cnt), "%u plays", sorted[i]->playCount);
            ImGui::SameLine(barW - ImGui::CalcTextSize(cnt).x);
            ImGui::TextDisabled("%s", cnt);
            Color4 tc = GetSoundTagColor(sorted[i]->colorTag);
            drawThinMeter(static_cast<float>(sorted[i]->playCount) / maxP, tc, pal.accent, barW, 6.f);
            ImGui::Dummy(ImVec2(0, 8));
        }
        if (shown == 0) ImGui::TextDisabled("Play some sounds to populate your leaderboard.");
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();

    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void UiRenderer::renderSettingsView(AppState& s, float width, float height) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::BeginChild("##SetView", ImVec2(width, height), false);

    const auto& playDevs = s.audio.getPlaybackDevices();
    const auto& capDevs  = s.audio.getCaptureDevices();
    const float cardGap  = 10.f;
    const float colWidth = std::max(280.f, width - 14.f);

    auto beginCard = [&](const char* id, const char* title, const Color4& titleCol, float cardH) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 14));
        ImGui::BeginChild(id, ImVec2(colWidth, cardH), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
        ImGui::PushFont(m_fontBold);
        ImGui::TextColored(V4(titleCol), "%s", title);
        ImGui::PopFont();
    };
    auto endCard = [&]() {
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::Dummy(ImVec2(0, cardGap));
    };

    // 1. Audio
    float audioH = s.audio.hasVirtualCableDetected() ? 156.f : 192.f;
    beginCard("##SAudio", "Audio", pal.primary, audioH);
    ImGui::SameLine(std::max(100.f, colWidth - 90.f));
    if (drawPillButton("refD", "Refresh", ImVec2(72, 24), pal.primary, false, 0.f, true)) {
        s.audio.refreshDevices();
        s.addToast(s.audio.hasVirtualCableDetected() ? "VB-CABLE detected!" : "Devices refreshed", pal.primary, 2.0f);
    }
    ImGui::Dummy(ImVec2(0, 4));

    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(10, 2));
    if (ImGui::BeginTable("##AudTbl", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoBordersInBody)) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::PushFont(m_fontSmall); ImGui::TextDisabled("Speaker Output"); ImGui::PopFont();
        ImGui::SetNextItemWidth(-1);
        std::string spkCur = s.audio.getSpeakerDeviceName().empty() ? "(None)" : s.audio.getSpeakerDeviceName();
        if (ImGui::BeginCombo("##Spk", spkCur.c_str())) {
            for (const auto& d : playDevs) {
                if (ImGui::Selectable(d.name.c_str(), d.deviceIndex == s.audio.getSpeakerDeviceIndex())) {
                    if (s.audio.setSpeakerDevice(d.deviceIndex)) { s.dirtySave = true; s.saveCooldown = 0.15f; }
                }
            }
            ImGui::EndCombo();
        }

        ImGui::TableNextColumn();
        ImGui::PushFont(m_fontSmall);
        ImGui::TextDisabled("Mic Output (VB-CABLE)");
        ImGui::SameLine();
        if (s.audio.isMicOutputActive()) ImGui::TextColored(ImVec4(0.18f, 1.f, 0.56f, 1.f), "● Live");
        else ImGui::TextColored(ImVec4(1.f, 0.72f, 0.2f, 1.f), "● Not Set");
        ImGui::PopFont();
        ImGui::SetNextItemWidth(-1);
        std::string mcCur = s.audio.getMicOutputDeviceName().empty() ? "(Disabled)" : s.audio.getMicOutputDeviceName();
        if (ImGui::BeginCombo("##MOut", mcCur.c_str())) {
            if (ImGui::Selectable("(Disabled)", s.audio.getMicOutputDeviceIndex() < 0)) {
                s.audio.setMicOutputDevice(-1);
                s.dirtySave = true; s.saveCooldown = 0.15f;
            }
            for (const auto& d : playDevs) {
                std::string lbl = d.name + (d.isVirtualCable ? "  [VB-CABLE]" : "");
                if (ImGui::Selectable(lbl.c_str(), d.deviceIndex == s.audio.getMicOutputDeviceIndex())) {
                    if (s.audio.setMicOutputDevice(d.deviceIndex)) { s.dirtySave = true; s.saveCooldown = 0.15f; }
                }
            }
            ImGui::EndCombo();
        }
        ImGui::EndTable();
    }
    ImGui::PopStyleVar();
    ImGui::Dummy(ImVec2(0, 4));
    bool hearFx = s.audio.getSpeakerHearFx();
    if (ImGui::Checkbox("Hear FX in my headphones", &hearFx)) {
        s.audio.setSpeakerHearFx(hearFx);
        s.dirtySave = true; s.saveCooldown = 0.15f;
    }
    if (!s.audio.hasVirtualCableDetected()) {
        ImGui::Dummy(ImVec2(0, 4));
        bool hasLocal = !s.findLocalVbCableInstaller().empty();
        if (drawPillButton("vbGo", hasLocal ? "Install VB-CABLE (Downloaded)" : "VB-CABLE Setup Guide",
                           ImVec2(240, 28), Color4{1.f, 0.72f, 0.16f, 1.f}, true)) {
            if (hasLocal) s.launchVbCableInstaller();
            else s.showVirtualCableModal = true;
        }
    }
    endCard();

    // 2. Microphone
    beginCard("##SMic", "Microphone", pal.accent, 188.f);
    ImGui::Dummy(ImVec2(0, 2));
    bool passOn = s.audio.isRealMicPassEnabled();
    if (ImGui::Checkbox("Mix my real mic into output", &passOn)) {
        s.audio.setRealMicPassEnabled(passOn);
        if (passOn && !s.audio.isRealMicActive() && s.audio.getRealMicInputDeviceIndex() >= 0) {
            s.audio.setRealMicInputDevice(s.audio.getRealMicInputDeviceIndex());
        }
        s.dirtySave = true; s.saveCooldown = 0.15f;
    }
    ImGui::SetNextItemWidth(-1);
    std::string rCur = s.audio.getRealMicInputDeviceName().empty() ? "(Pick Microphone)" : s.audio.getRealMicInputDeviceName();
    if (ImGui::BeginCombo("##RMic", rCur.c_str())) {
        for (const auto& d : capDevs) {
            if (ImGui::Selectable(d.name.c_str(), d.deviceIndex == s.audio.getRealMicInputDeviceIndex())) {
                if (s.audio.setRealMicInputDevice(d.deviceIndex)) { s.dirtySave = true; s.saveCooldown = 0.15f; }
            }
        }
        ImGui::EndCombo();
    }
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(10, 2));
    if (ImGui::BeginTable("##MicSl", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoBordersInBody)) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        float mw = ImGui::GetContentRegionAvail().x;
        float rvol = s.audio.getRealMicPassVolume() * 100.f;
        float oldRv = rvol;
        ImGui::PushFont(m_fontSmall);
        ImGui::TextDisabled("Voice Level");
        ImGui::SameLine(std::max(80.f, mw - 42.f));
        ImGui::Text("%.0f%%", rvol);
        ImGui::PopFont();
        drawThinSlider("rvS", &rvol, 0.f, 250.f, pal.accent, mw, 18.f);
        if (std::fabs(rvol - oldRv) > 0.1f) { s.audio.setRealMicPassVolume(rvol / 100.f); s.dirtySave = true; s.saveCooldown = 0.25f; }

        ImGui::TableNextColumn();
        float gw = ImGui::GetContentRegionAvail().x;
        float gdb = s.audio.getRealMicGateDb();
        float oldG = gdb;
        ImGui::PushFont(m_fontSmall);
        ImGui::TextDisabled("Noise Gate");
        ImGui::SameLine(std::max(80.f, gw - 46.f));
        ImGui::Text("%.0f dB", gdb);
        ImGui::PopFont();
        drawThinSlider("gtS", &gdb, -65.f, -18.f, pal.primary, gw, 18.f);
        if (std::fabs(gdb - oldG) > 0.1f) { s.audio.setRealMicGateDb(gdb); s.dirtySave = true; s.saveCooldown = 0.25f; }
        ImGui::EndTable();
    }
    ImGui::PopStyleVar();
    ImGui::Dummy(ImVec2(0, 2));
    bool vfx = s.audio.isRealMicFxEnabled();
    if (ImGui::Checkbox("Voice FX", &vfx)) { s.audio.setRealMicFxEnabled(vfx); s.dirtySave = true; s.saveCooldown = 0.15f; }
    ImGui::SameLine(140);
    bool mon = s.audio.isMonitorRealMic();
    if (ImGui::Checkbox("Hear Myself", &mon)) {
        s.audio.setMonitorRealMic(mon);
        if (mon && !s.audio.isRealMicActive() && s.audio.getRealMicInputDeviceIndex() >= 0) {
            s.audio.setRealMicInputDevice(s.audio.getRealMicInputDeviceIndex());
        }
        s.dirtySave = true; s.saveCooldown = 0.15f;
    }
    endCard();

    // 3. Playback
    beginCard("##SPlay", "Playback", pal.secondary, 136.f);
    ImGui::Dummy(ImVec2(0, 2));
    bool stopPrev = !s.overlapMode;
    if (ImGui::Checkbox("Stop previous sound when playing a new one", &stopPrev)) {
        s.overlapMode = !stopPrev;
        s.dirtySave = true; s.saveCooldown = 0.2f;
    }
    if (ImGui::Checkbox("Auto-boost mic on meme presets", &s.autoBoostOnMemePreset)) {
        s.dirtySave = true; s.saveCooldown = 0.2f;
    }
    if (ImGui::Checkbox("Global hotkeys", &s.globalHotkeysEnabled)) {
        s.dirtySave = true; s.saveCooldown = 0.2f;
    }
    ImGui::SameLine(200);
    if (ImGui::Checkbox("Check for updates at startup", &s.checkUpdatesOnStartup)) {
        s.dirtySave = true; s.saveCooldown = 0.2f;
    }
    endCard();

    // 4. Keybindings (existing 2-column table)
    beginCard("##SKeys", "Keybindings", pal.primary, 198.f);
    ImGui::Dummy(ImVec2(0, 4));
    struct ActionBindRow { const char* id; const char* label; int* vk; };
    ActionBindRow rows[] = {
        {"pauseResume",    "Pause / Resume",   &s.hkPauseResume},
        {"stopAll",        "Stop All",         &s.hkStopAll},
        {"nextSound",      "Next Sound",       &s.hkNextSound},
        {"prevSound",      "Previous Sound",   &s.hkPrevSound},
        {"muteMic",        "Mute Mic Send",    &s.hkMuteMic},
        {"toggleVoiceFx",  "Toggle Voice FX",  &s.hkToggleVoiceFx},
        {"toggleMemeBass", "Toggle Meme Bass", &s.hkToggleMemeBass}
    };
    if (!s.awaitingActionHotkeyId.empty()) {
        int captured = AppState::CapturePressedVk();
        if (captured < 0) {
            s.awaitingActionHotkeyId.clear();
        } else if (captured > 0) {
            for (auto& r : rows) {
                if (s.awaitingActionHotkeyId == r.id) {
                    *r.vk = captured;
                    s.markKeyHeld(captured);
                    s.dirtySave = true; s.saveCooldown = 0.2f;
                    s.addToast(std::string(r.label) + " bound to " + VkToShortName(captured), pal.primary, 2.0f);
                    break;
                }
            }
            s.awaitingActionHotkeyId.clear();
        }
    }

    if (ImGui::BeginTable("##KeyTbl", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoBordersInBody)) {
        for (int i = 0; i < 7; ++i) {
            if (i % 2 == 0) ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::PushID(rows[i].id);
            float colW = ImGui::GetContentRegionAvail().x;
            bool capturing = (s.awaitingActionHotkeyId == rows[i].id);
            ImGui::AlignTextToFramePadding();
            ImGui::Text("%s", rows[i].label);

            float btnAreaW = 148.f;
            ImGui::SameLine(std::max(120.f, colW - btnAreaW));
            const char* kLbl = capturing ? "Press key..." : (*rows[i].vk ? VkToShortName(*rows[i].vk) : "Unbound");
            Color4 kCol = capturing ? Color4{1.f, 0.80f, 0.14f, 1.f} : (*rows[i].vk ? pal.primary : pal.textDim);
            if (drawPillButton("bk", kLbl, ImVec2(110.f, 26.f), kCol, capturing || *rows[i].vk != 0, 0.f, !capturing && *rows[i].vk == 0)) {
                s.awaitingActionHotkeyId = capturing ? "" : rows[i].id;
            }
            ImGui::SameLine(0, 4);
            if (drawPillButton("ck", "x", ImVec2(26.f, 26.f), pal.danger, false, 0.f, true)) {
                *rows[i].vk = 0;
                if (capturing) s.awaitingActionHotkeyId.clear();
                s.dirtySave = true; s.saveCooldown = 0.2f;
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    endCard();

    // 5. Appearance
    beginCard("##SVis", "Appearance", pal.primary, 166.f);
    ImGui::Dummy(ImVec2(0, 4));
    float vw = ImGui::GetContentRegionAvail().x;
    float vfxP = s.vfxIntensity * 100.f;
    float oldV = vfxP;
    ImGui::PushFont(m_fontSmall);
    ImGui::TextDisabled("VFX Intensity");
    ImGui::SameLine(std::max(100.f, vw - 42.f));
    ImGui::Text("%.0f%%", vfxP);
    ImGui::PopFont();
    drawThinSlider("vfxS", &vfxP, 0.f, 140.f, pal.primary, vw, 18.f);
    if (std::fabs(vfxP - oldV) > 0.1f) { s.vfxIntensity = vfxP / 100.f; s.dirtySave = true; s.saveCooldown = 0.35f; }

    ImGui::Dummy(ImVec2(0, 2));
    if (ImGui::Checkbox("Shake on drops", &s.screenShakeEnabled)) { s.dirtySave = true; s.saveCooldown = 0.2f; }
    ImGui::SameLine(170);
    if (ImGui::Checkbox("Reduced motion", &s.reducedMotion)) { s.dirtySave = true; s.saveCooldown = 0.2f; }
    ImGui::Dummy(ImVec2(0, 6));
    float tw = (vw - 24.f) / 5.f;
    const char* tnames[5] = {"Neon", "Inferno", "Vapor", "Matrix", "Aurora"};
    for (int t = 0; t < 5; ++t) {
        if (t > 0) ImGui::SameLine(0, 6);
        const ThemePalette& tp = GetThemePalette(static_cast<ThemeId>(t));
        if (drawPillButton(tp.name, tnames[t], ImVec2(tw, 30), tp.primary, s.savedUserTheme == static_cast<ThemeId>(t), 0.f, true)) {
            s.savedUserTheme = static_cast<ThemeId>(t);
            s.theme = s.savedUserTheme;
            s.dirtySave = true; s.saveCooldown = 0.2f;
        }
    }
    endCard();

    // 6. About & Creator Credit
    beginCard("##SAbout", "About", pal.textMain, 158.f);
    ImGui::Dummy(ImVec2(0, 2));
    ImGui::PushFont(m_fontBold);
    ImGui::TextColored(V4(pal.textMain), "BOOMDECK v%s", kAppVersion);
    ImGui::PopFont();
    ImGui::PushFont(m_fontMain);
    ImGui::TextColored(V4(pal.accent), "Created by BuilderH7X");
    ImGui::PopFont();

    ImGui::Dummy(ImVec2(0, 4));
    std::string updText;
    Color4 updCol = pal.textDim;
    if (s.updater.isChecking()) {
        updText = "Checking for updates...";
    } else if (s.updateAvailable) {
        updText = "Update available: " + s.updater.latestTag();
        updCol = pal.primary;
    } else if (s.updater.failed()) {
        updText = "Could not reach GitHub";
    } else if (s.updater.done()) {
        updText = "Up to date";
        updCol = Color4{0.18f, 1.f, 0.56f, 1.f};
    } else {
        updText = "Updates not checked yet";
    }

    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(V4(updCol), "%s", updText.c_str());

    ImGui::SameLine(0, 14);
    if (drawPillButton("chkUpd", s.updater.isChecking() ? "Checking..." : "Check now",
                       ImVec2(92, 26), pal.primary, false, 0.f, true)) {
        if (!s.updater.isChecking()) s.checkForUpdatesNow();
    }
    if (s.updateAvailable) {
        ImGui::SameLine(0, 6);
        if (drawPillButton("dlUpd", "Update", ImVec2(80, 26), pal.primary, true)) {
            s.showUpdateModal = true;
        }
    } else if (s.updater.done() && !s.updater.releaseNotes().empty()) {
        ImGui::SameLine(0, 6);
        if (drawPillButton("wnBtn", "What's New", ImVec2(92, 26), pal.primary, false, 0.f, true)) {
            s.showUpdateModal = true;
        }
    }
    ImGui::SameLine(0, 6);
    if (drawPillButton("ghBtn", "GitHub", ImVec2(72, 26), pal.accent, false, 0.f, true)) {
        s.openUrl("https://github.com/BuilderH7X/BoomDeck");
    }
    ImGui::SameLine(0, 6);
    if (drawPillButton("opS", "Sounds Dir", ImVec2(86, 26), pal.secondary, false, 0.f, true)) {
        s.openSoundsFolder();
    }
    ImGui::SameLine(0, 6);
    if (!m_confirmResetStats) {
        if (drawPillButton("rs1", "Reset Stats", ImVec2(88, 26), pal.danger, false, 0.f, true)) m_confirmResetStats = true;
    } else {
        if (drawPillButton("rs2", "Confirm?", ImVec2(88, 26), pal.danger, true)) {
            s.stats = GlobalStats{};
            for (auto& pl : s.getPlaylists()) for (auto& it : pl.sounds) { it.playCount = 0; it.bassBoostPlays = 0; }
            m_confirmResetStats = false;
            s.save();
            s.addToast("Stats reset", pal.danger, 2.0f);
        }
    }

    ImGui::PushFont(m_fontSmall);
    ImGui::TextDisabled("Right-click any pad to set cover image, color, volume, or hotkey.");
    ImGui::PopFont();
    endCard();

    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void UiRenderer::renderBottomBar(AppState& s, float width) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(pal.bgDeep.r * 0.78f, pal.bgDeep.g * 0.78f, pal.bgDeep.b * 0.78f, 0.86f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22, 13));
    ImGui::BeginChild("##BottomBar", ImVec2(width, 74.f), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 wp = ImGui::GetWindowPos();
    dl->AddLine(wp, ImVec2(wp.x + width, wp.y), IM_COL32(255, 255, 255, 18), 1.f);

    if (ImGui::BeginTable("##BarTbl", 5, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoBordersInBody)) {
        ImGui::TableSetupColumn("You",   ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Mic",   ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Boost", ImGuiTableColumnFlags_WidthStretch, 1.15f);
        ImGui::TableSetupColumn("Vfx",   ImGuiTableColumnFlags_WidthFixed, 96.f);
        ImGui::TableSetupColumn("Meme",  ImGuiTableColumnFlags_WidthFixed, 178.f);
        ImGui::TableNextRow(0, 48.f);

        // 1. You (Speaker)
        ImGui::TableNextColumn();
        float cw1 = std::max(70.f, ImGui::GetContentRegionAvail().x - 16.f);
        float spkPct = s.audio.getSpeakerVolume() * 100.f;
        float oldSpk = spkPct;
        ImGui::PushFont(m_fontSmall);
        ImGui::TextDisabled("YOU");
        { char vb[16]; snprintf(vb, sizeof(vb), "%.0f%%", spkPct); ImGui::SameLine(cw1 - ImGui::CalcTextSize(vb).x); ImGui::TextColored(s.audio.isSpeakerMuted() ? V4(pal.textDim) : V4(pal.primary), "%s", vb); }
        ImGui::PopFont();
        drawThinSlider("bSpk", &spkPct, 0.f, 200.f, pal.primary, cw1, 18.f);
        if (std::fabs(spkPct - oldSpk) > 0.1f) { s.audio.setSpeakerVolume(spkPct / 100.f); s.dirtySave = true; s.saveCooldown = 0.4f; }
        drawThinMeter(std::max(s.meters.speakerPeakL, s.meters.speakerPeakR), pal.primary, pal.secondary, cw1, 3.f);

        // 2. Mic Send
        ImGui::TableNextColumn();
        float cw2 = std::max(70.f, ImGui::GetContentRegionAvail().x - 16.f);
        float micPct = s.audio.getMicSendVolume() * 100.f;
        float oldMic = micPct;
        ImGui::PushFont(m_fontSmall);
        ImGui::TextDisabled("MIC");
        { char vb[16]; snprintf(vb, sizeof(vb), "%.0f%%", micPct); ImGui::SameLine(cw2 - ImGui::CalcTextSize(vb).x); ImGui::TextColored(s.audio.isMicSendMuted() ? V4(pal.textDim) : V4(pal.accent), "%s", vb); }
        ImGui::PopFont();
        drawThinSlider("bMic", &micPct, 0.f, 200.f, pal.accent, cw2, 18.f);
        if (std::fabs(micPct - oldMic) > 0.1f) { s.audio.setMicSendVolume(micPct / 100.f); s.dirtySave = true; s.saveCooldown = 0.4f; }
        drawThinMeter(std::max(s.meters.micPeakL, s.meters.micPeakR), pal.accent, Color4{1.f, 0.42f, 0.08f, 1.f}, cw2, 3.f);

        // 3. Boost (0 -> +48 dB)
        ImGui::TableNextColumn();
        float cw3 = std::max(70.f, ImGui::GetContentRegionAvail().x - 16.f);
        float boostDb = s.audio.getMicBoostDb();
        float oldB = boostDb;
        Color4 bCol = (boostDb >= 40.f) ? Color4{1.f, 0.16f, 0.22f, 1.f}
                    : (boostDb >= 28.f) ? Color4{1.f, 0.44f, 0.08f, 1.f}
                    : (boostDb >= 14.f) ? Color4{1.f, 0.80f, 0.12f, 1.f} : pal.primary;
        ImGui::PushFont(m_fontSmall);
        ImGui::TextDisabled("BOOST");
        { char vb[24]; snprintf(vb, sizeof(vb), "+%.0f dB", boostDb); ImGui::SameLine(cw3 - ImGui::CalcTextSize(vb).x); ImGui::TextColored(V4(bCol), "%s", vb); }
        ImGui::PopFont();
        drawThinSlider("bBst", &boostDb, 0.f, 48.f, bCol, cw3, 18.f);
        if (std::fabs(boostDb - oldB) > 0.05f) { s.audio.setMicBoostDb(boostDb); s.dirtySave = true; s.saveCooldown = 0.35f; }
        drawThinMeter(boostDb / 48.f, pal.primary, Color4{1.f, 0.16f, 0.22f, 1.f}, cw3, 3.f);

        // 4. Voice FX pill
        ImGui::TableNextColumn();
        ImGui::Dummy(ImVec2(0, 5.f));
        bool vfxOn = s.audio.isRealMicFxEnabled();
        if (drawPillButton("vfxB", vfxOn ? "Voice: FX" : "Voice FX", ImVec2(88, 36),
                           vfxOn ? Color4{1.f, 0.42f, 0.08f, 1.f} : pal.primary, vfxOn, 0.f, !vfxOn)) {
            bool nxt = !vfxOn;
            s.audio.setRealMicFxEnabled(nxt);
            if (nxt && !s.audio.isRealMicPassEnabled()) {
                s.audio.setRealMicPassEnabled(true);
                if (!s.audio.isRealMicActive() && s.audio.getRealMicInputDeviceIndex() >= 0) {
                    s.audio.setRealMicInputDevice(s.audio.getRealMicInputDeviceIndex());
                }
            }
            s.addToast(nxt ? "Voice FX ON" : "Voice FX OFF", nxt ? Color4{1.f, 0.46f, 0.12f, 1.f} : pal.textDim, 1.8f);
            s.dirtySave = true; s.saveCooldown = 0.15f;
        }

        // 5. 1-click Meme Bass button
        ImGui::TableNextColumn();
        ImGui::Dummy(ImVec2(0, 5.f));
        FxSettings fx = s.audio.getFxSettings();
        bool isMeme = (fx.preset == FxPresetId::BassBoostedMeme);
        float pulse = isMeme ? (0.5f + 0.5f * std::sin(s.vfx.getTime() * 7.f)) : 0.f;
        if (drawPillButton("memeB", isMeme ? "Meme Bass: ON" : "Bass Boosted Meme",
                           ImVec2(-1, 36), Color4{1.f, 0.34f, 0.06f, 1.f}, isMeme, pulse)) {
            s.applyPreset(isMeme ? FxPresetId::Clean : FxPresetId::BassBoostedMeme, true);
        }

        ImGui::EndTable();
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void UiRenderer::renderVirtualCableModal(AppState& s) {
    if (!s.showVirtualCableModal) return;
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    if (!ImGui::IsPopupOpen("Virtual Mic Setup")) ImGui::OpenPopup("Virtual Mic Setup");
    ImGui::SetNextWindowSize(ImVec2(480, 290), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Virtual Mic Setup", &s.showVirtualCableModal, ImGuiWindowFlags_NoResize)) {
        ImGui::TextWrapped("To play sounds into Discord or games as a mic, install free VB-CABLE:");
        ImGui::Spacing();
        ImGui::BulletText("1. Install VB-CABLE and restart if prompted.");
        ImGui::BulletText("2. Settings -> Refresh (auto-connects VB-Audio).");
        ImGui::BulletText("3. Set Discord/Game mic to CABLE Output.");
        ImGui::Spacing();
        bool hasLocal = !s.findLocalVbCableInstaller().empty();
        if (drawPillButton("vbGo2", hasLocal ? "Install VB-CABLE (Downloaded)" : "Open Download Page", ImVec2(-1, 34), pal.primary, true)) {
            s.launchVbCableInstaller();
        }
        ImGui::Spacing();
        if (ImGui::Button("Copy Link", ImVec2(140, 30))) {
            ImGui::SetClipboardText("https://vb-audio.com/Cable/");
            s.addToast("Copied link!", pal.secondary, 1.8f);
        }
        ImGui::SameLine();
        if (ImGui::Button("Close", ImVec2(-1, 30))) { s.showVirtualCableModal = false; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}

void UiRenderer::renderUpdateModal(AppState& s) {
    if (!s.showUpdateModal) return;
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    const char* popTitle = s.updateAvailable ? "Update Available" : "What's New";
    if (!ImGui::IsPopupOpen(popTitle)) ImGui::OpenPopup(popTitle);
    ImGui::SetNextWindowSize(ImVec2(540, 380), ImGuiCond_Appearing);
    bool open = true;
    if (ImGui::BeginPopupModal(popTitle, &open, ImGuiWindowFlags_NoResize)) {
        std::string tag = s.updater.latestTag();
        ImGui::PushFont(m_fontBold);
        if (s.updateAvailable) {
            ImGui::TextColored(V4(pal.primary), "BOOMDECK %s is ready  (you have v%s)", tag.c_str(), kAppVersion);
        } else {
            ImGui::TextColored(V4(pal.primary), "BOOMDECK %s — Release Notes", tag.empty() ? kAppVersion : tag.c_str());
        }
        ImGui::PopFont();
        ImGui::Spacing();

        std::string notes = s.updater.releaseNotes();
        if (notes.empty()) notes = "No release notes available.";
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.05f, 0.06f, 0.12f, 0.85f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 10));
        ImGui::BeginChild("##UpdNotes", ImVec2(0, 224.f), ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::TextWrapped("%s", notes.c_str());
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        ImGui::Spacing();

        if (s.updater.isDownloading()) {
            float prog = s.updater.downloadProgress();
            char pbLbl[48];
            snprintf(pbLbl, sizeof(pbLbl), "Downloading update... %.0f%%", prog * 100.f);
            ImGui::ProgressBar(prog, ImVec2(-1, 24), pbLbl);
        } else if (s.updater.installFailed()) {
            ImGui::TextColored(ImVec4(1.f, 0.32f, 0.36f, 1.f), "%s", s.updater.installError().c_str());
        } else if (s.updateAvailable) {
            ImGui::PushFont(m_fontSmall);
            ImGui::TextDisabled("Replaces old BoomDeck.exe in-place and restarts — keeps all your playlists & settings.");
            ImGui::PopFont();
        }
        ImGui::Spacing();

        float bw = ImGui::GetContentRegionAvail().x;
        if (s.updateAvailable && !s.updater.isDownloading()) {
            if (drawPillButton("doUpd", "Update & Restart", ImVec2(bw * 0.50f, 34), pal.primary, true)) {
                s.updater.startInstall(s.getAppDir());
            }
            ImGui::SameLine(0, 8);
            if (drawPillButton("openGh", "Open GitHub", ImVec2(bw * 0.25f, 34), pal.secondary, false, 0.f, true)) {
                s.openUrl(s.updater.htmlUrl());
            }
            ImGui::SameLine(0, 8);
            if (drawPillButton("clsUpd", "Later", ImVec2(-1, 34), pal.textDim, false, 0.f, true)) {
                s.showUpdateModal = false;
                ImGui::CloseCurrentPopup();
            }
        } else {
            if (drawPillButton("openGh2", "Open GitHub", ImVec2(bw * 0.50f, 34), pal.secondary, false, 0.f, true)) {
                s.openUrl(s.updater.htmlUrl().empty() ? "https://github.com/BuilderH7X/BoomDeck/releases" : s.updater.htmlUrl());
            }
            ImGui::SameLine(0, 8);
            if (drawPillButton("clsUpd2", "Close", ImVec2(-1, 34), pal.primary, true)) {
                s.showUpdateModal = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
    if (!open) s.showUpdateModal = false;
}

void UiRenderer::renderSoundEditModal(AppState& s, HWND hwnd) {
    if (s.editingSoundId.empty()) return;
    SoundItem* item = s.findSoundById(s.editingSoundId);
    if (!item) { s.editingSoundId.clear(); return; }
    const ThemePalette& pal = s.vfx.getCurrentPalette();

    if (!ImGui::IsPopupOpen("Edit Sound")) ImGui::OpenPopup("Edit Sound");
    ImGui::SetNextWindowSize(ImVec2(450, 390), ImGuiCond_Appearing);
    bool open = true;
    if (ImGui::BeginPopupModal("Edit Sound", &open, ImGuiWindowFlags_NoResize)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 tp = ImGui::GetCursorScreenPos();
        const float thumbSz = 78.f;
        dl->AddRectFilled(tp, ImVec2(tp.x + thumbSz, tp.y + thumbSz), IM_COL32(18, 22, 38, 255), 10.f);
        const CachedImage* img = s.images.get(item->imagePath);
        if (img && img->srv) {
            float u0, v0, u1, v1;
            ImageCache::computeCoverUV(img->width, img->height, thumbSz, thumbSz, u0, v0, u1, v1);
            dl->AddImageRounded((ImTextureID)(intptr_t)img->srv, tp, ImVec2(tp.x + thumbSz, tp.y + thumbSz),
                                ImVec2(u0, v0), ImVec2(u1, v1), IM_COL32(255, 255, 255, 255), 10.f);
        } else {
            dl->AddText(m_fontSmall, 12.f, ImVec2(tp.x + 14.f, tp.y + 30.f), IM_COL32(150, 165, 195, 200), "No Img");
        }
        ImGui::Dummy(ImVec2(thumbSz, thumbSz));
        ImGui::SameLine(0, 14);
        ImGui::BeginGroup();
        ImGui::TextDisabled("Cover Image");
        if (drawPillButton("pkImg", "Choose Image...", ImVec2(146, 30), pal.primary, true)) {
            std::string chosen;
            if (s.openPickImageDialog(hwnd, chosen)) s.setSoundImage(item->id, chosen);
        }
        ImGui::SameLine(0, 6);
        if (!item->imagePath.empty() && ImGui::Button("Clear", ImVec2(66, 30))) s.setSoundImage(item->id, "");
        ImGui::EndGroup();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::InputText("Title", m_soundTitleBuf, sizeof(m_soundTitleBuf))) {
            item->title = m_soundTitleBuf;
            s.dirtySave = true; s.saveCooldown = 0.4f;
        }
        float vp = item->customVolume * 100.f;
        if (ImGui::SliderFloat("Volume", &vp, 10.f, 200.f, "%.0f%%")) {
            item->customVolume = vp / 100.f;
            s.dirtySave = true; s.saveCooldown = 0.4f;
        }
        ImGui::TextDisabled("Color");
        for (int i = 0; i < 8; ++i) {
            if (i > 0) ImGui::SameLine(0, 6);
            ImGui::PushID(i + 500);
            if (ImGui::ColorButton("##tc", V4(GetSoundTagColor(i)), 0, ImVec2(24, 24))) {
                item->colorTag = i;
                s.dirtySave = true; s.saveCooldown = 0.4f;
            }
            ImGui::PopID();
        }
        ImGui::Spacing();
        ImGui::Text("Hotkey: %s", item->hotkeyVk ? VkToShortName(item->hotkeyVk) : "None");
        if (s.awaitingHotkeyCapture) {
            ImGui::TextColored(ImVec4(1.f, 0.85f, 0.15f, 1.f), "Press any key... (Esc cancels)");
            int captured = AppState::CapturePressedVk();
            if (captured < 0) {
                s.awaitingHotkeyCapture = false;
            } else if (captured > 0) {
                item->hotkeyVk = captured;
                s.markKeyHeld(captured);
                s.awaitingHotkeyCapture = false;
                s.dirtySave = true; s.saveCooldown = 0.3f;
            }
        } else {
            if (ImGui::Button("Bind Key", ImVec2(100, 28))) s.awaitingHotkeyCapture = true;
            ImGui::SameLine();
            if (ImGui::Button("Clear Key", ImVec2(100, 28))) { item->hotkeyVk = 0; s.dirtySave = true; s.saveCooldown = 0.3f; }
        }
        ImGui::Spacing();
        if (drawPillButton("edDone", "Done", ImVec2(-1, 32), pal.primary, true)) {
            s.awaitingHotkeyCapture = false;
            s.editingSoundId.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!open) { s.awaitingHotkeyCapture = false; s.editingSoundId.clear(); }
}

void UiRenderer::renderPlaylistPopups(AppState& s) {
    if (s.showNewPlaylistPopup) {
        if (!ImGui::IsPopupOpen("New Playlist")) ImGui::OpenPopup("New Playlist");
        if (ImGui::BeginPopupModal("New Playlist", &s.showNewPlaylistPopup, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::InputText("Name", m_playlistNameBuf, sizeof(m_playlistNameBuf));
            if (ImGui::Button("Create", ImVec2(110, 0))) {
                s.createPlaylist(m_playlistNameBuf);
                s.showNewPlaylistPopup = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(110, 0))) { s.showNewPlaylistPopup = false; ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
    }
    if (s.showRenamePlaylistPopup) {
        if (!ImGui::IsPopupOpen("Rename Playlist")) ImGui::OpenPopup("Rename Playlist");
        if (ImGui::BeginPopupModal("Rename Playlist", &s.showRenamePlaylistPopup, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::InputText("Name", m_playlistNameBuf, sizeof(m_playlistNameBuf));
            if (ImGui::Button("Save", ImVec2(110, 0))) {
                s.renameActivePlaylist(m_playlistNameBuf);
                s.showRenamePlaylistPopup = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(110, 0))) { s.showRenamePlaylistPopup = false; ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
    }
}

void UiRenderer::renderToasts(AppState& s, float width, float height) {
    auto& toasts = s.getToasts();
    if (toasts.empty()) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    float y = height - 88.f;
    float maxToastW = std::min(width - 40.f, 420.f);
    for (int i = static_cast<int>(toasts.size()) - 1; i >= 0; --i) {
        const auto& t = toasts[i];
        float alpha = std::clamp(t.life / 0.45f, 0.f, 1.f);
        std::string shapedToast = ShapeArabicForImGui(t.text);
        ImVec2 tsz = m_fontBold->CalcTextSizeA(m_fontBold->LegacySize, maxToastW - 28.f, 0.f, shapedToast.c_str());
        float bw = std::min(maxToastW, tsz.x + 28.f);
        float bh = tsz.y + 16.f;
        ImVec2 b0 = Snap(width - bw - 18.f, y - bh);
        ImVec2 b1 = Snap(width - 18.f, y);
        dl->AddRectFilled(b0, b1, IM_COL32(12, 14, 26, static_cast<int>(alpha * 238)), 10.f);
        dl->AddRectFilled(b0, ImVec2(b0.x + 3.f, b1.y), U32(t.color, alpha), 10.f);
        dl->AddText(m_fontBold, m_fontBold->LegacySize, Snap(b0.x + 14.f, b0.y + 8.f),
                    IM_COL32(255, 255, 255, static_cast<int>(alpha * 255)), shapedToast.c_str(), nullptr, maxToastW - 28.f);
        y -= (bh + 8.f);
    }
}

void UiRenderer::renderDragOverlay(AppState& s, float width, float height) {
    if (!s.dragOverlayActive) return;
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(width, height), U32(pal.primary, 0.12f));
    dl->AddRect(ImVec2(14, 14), ImVec2(width - 14, height - 14), U32(pal.primary, 0.9f), 18.f, 0, 4.f);
    const char* msg = "DROP AUDIO OR IMAGE FILES";
    ImVec2 sz = m_fontBig->CalcTextSizeA(m_fontBig->LegacySize, FLT_MAX, 0.f, msg);
    dl->AddText(m_fontBig, m_fontBig->LegacySize, Snap((width - sz.x) * 0.5f, (height - sz.y) * 0.5f),
                IM_COL32(255, 255, 255, 255), msg);
}

} // namespace bd
