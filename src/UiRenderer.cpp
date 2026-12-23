#include "UiRenderer.h"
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

void UiRenderer::setupStyleAndFonts() {
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;

    auto loadIfExists = [&](const char* path, float size) -> ImFont* {
        if (fs::exists(path)) return io.Fonts->AddFontFromFileTTF(path, size);
        return nullptr;
    };

    m_fontMain  = loadIfExists("C:\\Windows\\Fonts\\segoeui.ttf", 16.0f);
    m_fontBold  = loadIfExists("C:\\Windows\\Fonts\\segoeuib.ttf", 16.5f);
    m_fontTitle = loadIfExists("C:\\Windows\\Fonts\\segoeuib.ttf", 25.0f);
    m_fontSmall = loadIfExists("C:\\Windows\\Fonts\\segoeui.ttf", 13.5f);
    m_fontMono  = loadIfExists("C:\\Windows\\Fonts\\consolab.ttf", 13.5f);

    if (!m_fontMain)  m_fontMain  = io.Fonts->AddFontDefault();
    if (!m_fontBold)  m_fontBold  = m_fontMain;
    if (!m_fontTitle) m_fontTitle = m_fontMain;
    if (!m_fontSmall) m_fontSmall = m_fontMain;
    if (!m_fontMono)  m_fontMono  = m_fontMain;

    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowPadding = ImVec2(14, 14);
    st.FramePadding = ImVec2(10, 7);
    st.ItemSpacing = ImVec2(10, 9);
    st.ItemInnerSpacing = ImVec2(6, 4);
    st.WindowRounding = 12.0f;
    st.ChildRounding = 14.0f;
    st.FrameRounding = 9.0f;
    st.PopupRounding = 12.0f;
    st.ScrollbarRounding = 8.0f;
    st.GrabRounding = 8.0f;
    st.ChildBorderSize = 1.0f;
    st.FrameBorderSize = 0.0f;
    st.ScrollbarSize = 7.0f;
    st.GrabMinSize = 12.0f;
}

void UiRenderer::applyImGuiColors(const ThemePalette& p) {
    ImVec4* c = ImGui::GetStyle().Colors;
    c[ImGuiCol_Text]                 = V4(p.textMain);
    c[ImGuiCol_TextDisabled]         = V4(p.textDim);
    c[ImGuiCol_WindowBg]             = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ChildBg]              = V4(p.panelBg, 0.66f);
    c[ImGuiCol_PopupBg]              = ImVec4(p.bgDeep.r * 1.15f, p.bgDeep.g * 1.15f, p.bgDeep.b * 1.15f, 0.97f);
    c[ImGuiCol_Border]               = V4(p.primary, 0.20f);
    c[ImGuiCol_BorderShadow]         = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg]              = ImVec4(1.f, 1.f, 1.f, 0.07f);
    c[ImGuiCol_FrameBgHovered]       = V4(p.primary, 0.16f);
    c[ImGuiCol_FrameBgActive]        = V4(p.primary, 0.26f);
    c[ImGuiCol_TitleBg]              = V4(p.bgDeep, 0.96f);
    c[ImGuiCol_TitleBgActive]        = V4(p.bgMid, 0.96f);
    c[ImGuiCol_CheckMark]            = V4(p.primary);
    c[ImGuiCol_SliderGrab]           = V4(p.primary);
    c[ImGuiCol_SliderGrabActive]     = V4(p.accent);
    c[ImGuiCol_Button]               = ImVec4(1.f, 1.f, 1.f, 0.08f);
    c[ImGuiCol_ButtonHovered]        = V4(p.primary, 0.26f);
    c[ImGuiCol_ButtonActive]         = V4(p.accent, 0.40f);
    c[ImGuiCol_Header]               = V4(p.primary, 0.20f);
    c[ImGuiCol_HeaderHovered]        = V4(p.primary, 0.30f);
    c[ImGuiCol_HeaderActive]         = V4(p.accent, 0.38f);
    c[ImGuiCol_Separator]            = V4(p.primary, 0.16f);
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0, 0, 0, 0.08f);
    c[ImGuiCol_ScrollbarGrab]        = V4(p.primary, 0.28f);
    c[ImGuiCol_ScrollbarGrabHovered] = V4(p.primary, 0.50f);
    c[ImGuiCol_ScrollbarGrabActive]  = V4(p.accent, 0.68f);
}

bool UiRenderer::drawGlowButton(const char* id, const char* label, const ImVec2& size,
                                const Color4& accent, bool active, float pulse) {
    ImGui::PushID(id);
    ImVec2 actual = size;
    if (actual.x <= 0.f) actual.x = ImGui::GetContentRegionAvail().x;
    if (actual.y <= 0.f) actual.y = 34.f;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton("##btn", actual);
    bool hovered = ImGui::IsItemHovered();
    bool held = ImGui::IsItemActive();
    ImVec2 p1(p0.x + actual.x, p0.y + actual.y);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    float glow = (active ? 0.38f : 0.0f) + (hovered ? 0.20f : 0.f) + pulse * 0.24f;
    float round = 10.0f;

    if (glow > 0.10f) {
        dl->AddRectFilled(ImVec2(p0.x - 3, p0.y - 3), ImVec2(p1.x + 3, p1.y + 3),
                          U32(accent, glow * 0.24f), round + 3.f);
    }

    Color4 fillTop = active ? Color4{accent.r * 0.85f, accent.g * 0.85f, accent.b * 0.85f, 0.36f}
                            : Color4{1.f, 1.f, 1.f, hovered ? 0.12f : 0.05f};
    if (held) fillTop.a += 0.16f;
    dl->AddRectFilledMultiColor(p0, p1,
        U32(fillTop, 1.f), U32(fillTop, 1.f),
        U32(Color4{accent.r * 0.22f, accent.g * 0.22f, accent.b * 0.22f, fillTop.a * 0.82f}, 1.f),
        U32(Color4{accent.r * 0.22f, accent.g * 0.22f, accent.b * 0.22f, fillTop.a * 0.82f}, 1.f));
    dl->AddRect(p0, p1, U32(accent, active ? 0.88f : (hovered ? 0.65f : 0.22f)), round, 0, active ? 1.6f : 1.0f);

    ImFont* font = m_fontBold ? m_fontBold : ImGui::GetFont();
    float fsize = font->LegacySize * 0.90f;
    ImVec2 tsz = font->CalcTextSizeA(fsize, FLT_MAX, 0.f, label);
    ImVec2 tpos(p0.x + (actual.x - tsz.x) * 0.5f, p0.y + (actual.y - tsz.y) * 0.5f);
    ImVec4 clip(p0.x + 4.f, p0.y, p1.x - 4.f, p1.y);
    dl->AddText(font, fsize, tpos,
                IM_COL32(255, 255, 255, (active || hovered) ? 255 : 220), label, nullptr, 0.f, &clip);

    ImGui::PopID();
    return clicked;
}

void UiRenderer::drawMiniMeter(float level, float boostDb, bool clip,
                               const Color4& lowCol, const Color4& highCol, float width, float height) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    level = std::clamp(level, 0.f, 1.f);
    dl->AddRectFilled(p0, ImVec2(p0.x + width, p0.y + height), IM_COL32(255, 255, 255, 18), height * 0.5f);
    if (level > 0.01f) {
        Color4 col = (clip || boostDb >= 40.f) ? Color4{1.f, 0.16f, 0.22f, 1.f}
                   : (boostDb >= 28.f)         ? Color4{1.f, 0.44f, 0.10f, 1.f}
                   : Color4::Lerp(lowCol, highCol, level);
        dl->AddRectFilled(p0, ImVec2(p0.x + width * level, p0.y + height), U32(col, 0.92f), height * 0.5f);
    }
    ImGui::Dummy(ImVec2(width, height));
}

void UiRenderer::render(AppState& s, HWND hwnd, float width, float height) {
    s.lastWindowW = width;
    s.lastWindowH = height;

    const ThemePalette& pal = s.vfx.getCurrentPalette();
    applyImGuiColors(pal);

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        ImVec2 mp = ImGui::GetMousePos();
        s.vfx.spawnClickRipple(mp.x, mp.y, pal.primary);
    }

    s.vfx.renderBackParticles(ImGui::GetBackgroundDrawList());

    // Keep UI rock-steady so buttons/sliders never jitter under your mouse
    ImGui::SetNextWindowPos(ImVec2(0.f, 0.f));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGuiWindowFlags rootFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                                 ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoBackground;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 14));
    ImGui::Begin("##BoomDeckRoot", nullptr, rootFlags);

    const float innerW = width - 32.f;
    const float topH = 58.f;
    const float dockH = 96.f;
    const float bodyH = std::max(260.f, height - topH - dockH - 48.f);

    renderTopBar(s, innerW);

    switch (m_activeTab) {
        case AppTab::Soundboard: {
            float sideW = std::clamp(innerW * 0.19f, 215.f, 260.f);
            float mainW = std::max(400.f, innerW - sideW - 14.f);
            ImGui::BeginGroup();
            renderSidebar(s, hwnd, sideW, bodyH);
            ImGui::EndGroup();
            ImGui::SameLine(0.f, 14.f);
            ImGui::BeginGroup();
            renderMainStage(s, hwnd, mainW, bodyH);
            ImGui::EndGroup();
            break;
        }
        case AppTab::Fx:
            renderFxTab(s, innerW, bodyH);
            break;
        case AppTab::Stats:
            renderStatsTab(s, innerW, bodyH);
            break;
        case AppTab::Settings:
            renderSettingsTab(s, innerW, bodyH);
            break;
    }

    renderBottomDock(s, innerW);

    ImGui::End();
    ImGui::PopStyleVar();

    renderVirtualCableModal(s);
    renderSoundEditModal(s, hwnd);
    renderPlaylistPopups(s);
    renderDragOverlay(s, width, height);
    renderToasts(s, width, height);

    s.vfx.renderFrontVfx(ImGui::GetForegroundDrawList());
}

void UiRenderer::renderTopBar(AppState& s, float width) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 10));
    ImGui::BeginChild("##TopBar", ImVec2(width, 58.f), true, ImGuiWindowFlags_NoScrollbar);

    ImDrawList* dl = ImGui::GetWindowDrawList();

    if (ImGui::BeginTable("##TopBarTbl", 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoBordersInBody)) {
        ImGui::TableSetupColumn("Brand", ImGuiTableColumnFlags_WidthFixed, 190.f);
        ImGui::TableSetupColumn("Tabs",  ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Route", ImGuiTableColumnFlags_WidthFixed, 320.f);
        ImGui::TableNextRow(0, 38.f);

        // Col 0: Clickable Logo -> Soundboard
        ImGui::TableNextColumn();
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##logoClick", ImVec2(184.f, 38.f))) {
            m_activeTab = AppTab::Soundboard;
        }
        float bassR = 12.f + s.meters.bassEnergy * 4.f + s.meters.beatPunch * 2.5f;
        ImVec2 orb(p.x + 17.f, p.y + 19.f);
        dl->AddCircleFilled(orb, bassR * 1.4f, U32(pal.primary, 0.18f + s.meters.bassEnergy * 0.2f), 24);
        dl->AddCircleFilled(orb, bassR * 0.85f, U32(pal.primary, 0.94f), 24);
        dl->AddCircle(orb, bassR * 1.08f, U32(pal.accent, 0.80f), 24, 1.8f);
        dl->AddText(m_fontTitle, 24.f, ImVec2(p.x + 44.f, p.y + 6.f), U32(pal.textMain), "BOOM");
        float boomW = m_fontTitle->CalcTextSizeA(24.f, FLT_MAX, 0.f, "BOOM").x;
        dl->AddText(m_fontTitle, 24.f, ImVec2(p.x + 44.f + boomW, p.y + 6.f), U32(pal.primary), "DECK");

        // Col 1: Navigation Tabs (Soundboard | FX | Stats | Settings)
        ImGui::TableNextColumn();
        bool micReady = s.audio.isMicOutputActive();
        float tabsW = 104 + 62 + 70 + 96 + 18;
        float colW = ImGui::GetContentRegionAvail().x;
        if (colW > tabsW) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (colW - tabsW) * 0.5f);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2.f);

        if (drawGlowButton("tabSb", "Soundboard", ImVec2(104, 34), pal.primary, m_activeTab == AppTab::Soundboard))
            m_activeTab = AppTab::Soundboard;
        ImGui::SameLine(0, 6);
        if (drawGlowButton("tabFx", "FX", ImVec2(62, 34), pal.accent, m_activeTab == AppTab::Fx))
            m_activeTab = AppTab::Fx;
        ImGui::SameLine(0, 6);
        if (drawGlowButton("tabSt", "Stats", ImVec2(70, 34), pal.secondary, m_activeTab == AppTab::Stats))
            m_activeTab = AppTab::Stats;
        ImGui::SameLine(0, 6);
        if (drawGlowButton("tabSet", micReady ? "Settings" : "Settings *", ImVec2(96, 34),
                           micReady ? pal.primary : Color4{1.f, 0.72f, 0.18f, 1.f},
                           m_activeTab == AppTab::Settings))
            m_activeTab = AppTab::Settings;

        // Col 2: Quick Route Toggle + Panic STOP
        ImGui::TableNextColumn();
        RouteMode rm = s.audio.getRouteMode();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2.f);
        if (drawGlowButton("rtSpk", "Speaker", ImVec2(78, 34), pal.primary, rm == RouteMode::SpeakerOnly)) {
            s.audio.setRouteMode(RouteMode::SpeakerOnly);
            s.dirtySave = true; s.saveCooldown = 0.25f;
        }
        ImGui::SameLine(0, 5);
        if (drawGlowButton("rtMic", "Mic", ImVec2(54, 34), pal.accent, rm == RouteMode::MicOnly)) {
            s.audio.setRouteMode(RouteMode::MicOnly);
            if (!s.audio.isMicOutputActive()) {
                m_activeTab = AppTab::Settings;
                s.addToast("Select a VB-CABLE Mic Output in Settings!", Color4{1.f, 0.72f, 0.18f, 1.f}, 3.5f);
            }
            s.dirtySave = true; s.saveCooldown = 0.25f;
        }
        ImGui::SameLine(0, 5);
        if (drawGlowButton("rtBoth", "Both", ImVec2(64, 34), pal.secondary, rm == RouteMode::Both)) {
            s.audio.setRouteMode(RouteMode::Both);
            s.dirtySave = true; s.saveCooldown = 0.25f;
        }
        ImGui::SameLine(0, 10);
        if (drawGlowButton("stopBtn", "STOP", ImVec2(82, 34), pal.danger, true,
                           s.playback.isPlaying ? (0.35f + 0.3f * std::sin(s.vfx.getTime() * 6.f)) : 0.f)) {
            s.stopAll();
        }

        ImGui::EndTable();
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
}

void UiRenderer::renderSidebar(AppState& s, HWND hwnd, float width, float height) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    ImGui::BeginChild("##Sidebar", ImVec2(width, height), true);

    ImGui::PushFont(m_fontBold);
    ImGui::TextColored(V4(pal.primary), "Playlists");
    ImGui::PopFont();
    ImGui::SameLine(std::max(90.f, ImGui::GetContentRegionAvail().x - 16.f));
    if (ImGui::SmallButton("+")) {
        s.showNewPlaylistPopup = true;
        m_playlistNameBuf[0] = '\0';
    }

    float bottomReserve = 148.f;
    ImGui::BeginChild("##PlList", ImVec2(0, std::max(80.f, ImGui::GetContentRegionAvail().y - bottomReserve)), false);
    auto& playlists = s.getPlaylists();
    for (int i = 0; i < static_cast<int>(playlists.size()); ++i) {
        const auto& pl = playlists[i];
        bool sel = (i == s.getActivePlaylistIndex());
        char lbl[128];
        snprintf(lbl, sizeof(lbl), "%s##pl_%d", pl.name.c_str(), i);
        if (sel) ImGui::PushStyleColor(ImGuiCol_Header, V4(pal.primary, 0.24f));
        if (ImGui::Selectable(lbl, sel, 0, ImVec2(0, 32))) {
            s.setActivePlaylistIndex(i);
        }
        if (sel) ImGui::PopStyleColor();

        if (ImGui::BeginPopupContextItem()) {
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

        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 rmax = ImGui::GetItemRectMax();
        ImVec2 rmin = ImGui::GetItemRectMin();
        char cnt[16];
        snprintf(cnt, sizeof(cnt), "%zu", pl.sounds.size());
        ImVec2 csz = ImGui::CalcTextSize(cnt);
        dl->AddText(ImVec2(rmax.x - csz.x - 10, (rmin.y + rmax.y - csz.y) * 0.5f),
                    sel ? U32(pal.primary) : U32(pal.textDim, 0.75f), cnt);
    }
    ImGui::EndChild();

    ImGui::Separator();

    if (auto* pl = s.getActivePlaylist()) {
        ImGui::PushFont(m_fontSmall);
        ImGui::TextColored(V4(pal.textMain), "%zu sounds  ·  %s",
                           pl->sounds.size(), FormatDuration(s.getPlaylistTotalDuration()).c_str());
        ImGui::TextDisabled("%llu plays total", s.getPlaylistTotalPlays());
        if (s.comboCount >= 2) {
            ImGui::TextColored(ImVec4(1.f, 0.78f, 0.16f, 1.f), "COMBO x%u!", s.comboCount);
        }
        ImGui::PopFont();
    }

    ImGui::Spacing();
    if (drawGlowButton("addFiles", "+ Add Sounds", ImVec2(-1, 32), pal.primary, true)) {
        s.openAddFilesDialog(hwnd);
    }
    if (drawGlowButton("addDir", "+ Add Folder", ImVec2(-1, 28), pal.secondary, false)) {
        s.openAddFolderDialog(hwnd);
    }

    ImGui::EndChild();
}

void UiRenderer::renderMainStage(AppState& s, HWND hwnd, float width, float height) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    ImGui::BeginChild("##MainStage", ImVec2(width, height), true, ImGuiWindowFlags_NoScrollbar);

    float innerW = ImGui::GetContentRegionAvail().x;
    renderSpectrumHero(s, innerW);
    renderWaveformSeekBar(s, innerW);

    if (ImGui::BeginTable("##TransRow", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoBordersInBody)) {
        ImGui::TableSetupColumn("Controls", ImGuiTableColumnFlags_WidthFixed, 424.f);
        ImGui::TableSetupColumn("Search", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableNextRow(0, 36.f);

        ImGui::TableNextColumn();
        if (drawGlowButton("shuf", "Shuf", ImVec2(54, 34), pal.secondary, s.shuffle)) {
            s.shuffle = !s.shuffle;
            s.dirtySave = true; s.saveCooldown = 0.5f;
        }
        ImGui::SameLine(0, 6);
        if (drawGlowButton("prev", "<<", ImVec2(40, 34), pal.primary)) s.playPrev();
        ImGui::SameLine(0, 6);
        const char* playLbl = (!s.playback.isPlaying || s.playback.isPaused) ? "PLAY" : "PAUSE";
        if (drawGlowButton("play", playLbl, ImVec2(76, 34), pal.primary,
                           s.playback.isPlaying && !s.playback.isPaused, s.meters.beatPunch * 0.55f)) {
            if (s.playback.isPlaying) s.audio.pauseToggle();
            else if (auto* pl = s.getActivePlaylist(); pl && !pl->sounds.empty()) s.playSoundItem(pl->sounds[0]);
        }
        ImGui::SameLine(0, 6);
        if (drawGlowButton("next", ">>", ImVec2(40, 34), pal.primary)) s.playNext(false);
        ImGui::SameLine(0, 6);
        const char* repLbl = (s.repeatMode == RepeatMode::Off) ? "Loop: Off"
                           : (s.repeatMode == RepeatMode::RepeatOne) ? "Loop: 1"
                           : "Loop: All";
        if (drawGlowButton("rep", repLbl, ImVec2(84, 34), pal.accent, s.repeatMode != RepeatMode::Off)) {
            s.repeatMode = static_cast<RepeatMode>((static_cast<int>(s.repeatMode) + 1) % 3);
            s.audio.setLoopActiveVoice(s.repeatMode == RepeatMode::RepeatOne);
            s.dirtySave = true; s.saveCooldown = 0.5f;
        }
        ImGui::SameLine(0, 6);
        if (drawGlowButton("ovlp", s.overlapMode ? "Overlap" : "Single", ImVec2(76, 34),
                           s.overlapMode ? pal.secondary : pal.primary, !s.overlapMode)) {
            s.overlapMode = !s.overlapMode;
            s.addToast(s.overlapMode ? "Overlap ON — sounds stack together"
                                     : "Single Mode ON — new sound stops previous",
                       pal.primary, 2.2f);
            s.dirtySave = true; s.saveCooldown = 0.25f;
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip(s.overlapMode
                              ? "Click for Single mode (stop previous sound when playing a new one)"
                              : "Single mode active: playing a new sound stops the previous one");
        }

        ImGui::TableNextColumn();
        float remW = ImGui::GetContentRegionAvail().x;
        if (remW > 140.f) {
            ImGui::SetNextItemWidth(std::max(80.f, remW - 60.f));
            ImGui::InputTextWithHint("##search", "Search...", s.searchQuery, sizeof(s.searchQuery));
            ImGui::SameLine(0, 6);
            if (drawGlowButton("vmode", s.viewMode == ViewMode::Grid ? "List" : "Grid", ImVec2(52, 34), pal.primary)) {
                s.viewMode = (s.viewMode == ViewMode::Grid) ? ViewMode::List : ViewMode::Grid;
                s.dirtySave = true; s.saveCooldown = 0.5f;
            }
        }
        ImGui::EndTable();
    }

    ImGui::Spacing();

    float availH = ImGui::GetContentRegionAvail().y;
    if (s.viewMode == ViewMode::Grid) renderSoundGrid(s, hwnd, availH);
    else renderSoundList(s, hwnd, availH);

    ImGui::EndChild();
}

void UiRenderer::renderSpectrumHero(AppState& s, float width) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    const float heroH = 122.f;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImVec2 p1(p0.x + width, p0.y + heroH);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(p0, p1, U32(Color4{pal.bgDeep.r, pal.bgDeep.g, pal.bgDeep.b, 0.72f}), 12.f);
    dl->AddRect(p0, p1, U32(pal.primary, 0.18f + s.meters.bassEnergy * 0.38f), 12.f, 0, 1.2f);

    ImVec2 orbC(p0.x + 62.f, p0.y + heroH * 0.5f);
    float baseR = 25.f + s.meters.bassEnergy * 9.f + s.meters.beatPunch * 6.f;
    dl->AddCircleFilled(orbC, baseR * 1.5f, U32(pal.accent, 0.10f + s.meters.bassEnergy * 0.20f), 32);

    const int radBars = 24;
    float spin = s.vfx.getTime() * (0.42f + s.getMemeIntensity() * 0.85f);
    for (int i = 0; i < radBars; ++i) {
        float ang = spin + (i * 6.28318f / radBars);
        float mag = s.meters.spectrum[(i * kSpectrumBars) / radBars];
        float r0 = baseR + 2.f;
        float r1 = r0 + 4.f + mag * 20.f;
        Color4 col = Color4::Lerp(pal.primary, pal.accent, static_cast<float>(i) / radBars);
        dl->AddLine(ImVec2(orbC.x + std::cos(ang) * r0, orbC.y + std::sin(ang) * r0),
                    ImVec2(orbC.x + std::cos(ang) * r1, orbC.y + std::sin(ang) * r1),
                    U32(col, 0.90f), 2.5f);
    }
    dl->AddCircleFilled(orbC, baseR * 0.76f, U32(pal.bgDeep, 0.96f), 28);
    dl->AddCircle(orbC, baseR * 0.76f, U32(pal.primary, 0.92f), 28, 2.0f);

    float tx = p0.x + 126.f;
    std::string title = s.playback.activeTitle.empty()
                        ? "Ready — click a pad or press F1–F8"
                        : s.playback.activeTitle;
    dl->AddText(m_fontBold, 19.f, ImVec2(tx, p0.y + 12.f), U32(pal.textMain), title.c_str());

    FxSettings fx = s.audio.getFxSettings();
    if (fx.preset != FxPresetId::Clean || !s.activeCustomPresetId.empty()) {
        std::string pNameStr = s.getActivePresetDisplayName();
        const char* pName = pNameStr.c_str();
        ImVec2 psz = m_fontSmall->CalcTextSizeA(12.f, FLT_MAX, 0.f, pName);
        Color4 pc = (s.getMemeIntensity() > 0.5f) ? Color4{1.f, 0.36f, 0.08f, 1.f} : pal.accent;
        ImVec2 b0(p1.x - psz.x - 28.f, p0.y + 12.f);
        ImVec2 b1(p1.x - 14.f, p0.y + 34.f);
        dl->AddRectFilled(b0, b1, U32(pc, 0.25f), 10.f);
        dl->AddRect(b0, b1, U32(pc, 0.80f), 10.f, 0, 1.0f);
        dl->AddText(m_fontSmall, 12.f, ImVec2(b0.x + 7.f, b0.y + 4.f), IM_COL32(255, 255, 255, 245), pName);
    }

    constexpr int bars = 48;
    float sx0 = tx, sx1 = p1.x - 18.f;
    float syBot = p1.y - 14.f;
    float maxH = 62.f;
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
        dl->AddRectFilled(ImVec2(bx, syBot - bh), ImVec2(bx + bw, syBot), U32(top, 0.88f), 2.5f);
    }

    ImGui::Dummy(ImVec2(width, heroH));
}

void UiRenderer::renderWaveformSeekBar(AppState& s, float width) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    const float barH = 34.f;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImVec2 p1(p0.x + width, p0.y + barH);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    double dur = s.playback.durationSec;
    double pos = s.playback.positionSec;
    float prog = (dur > 0.01) ? static_cast<float>(std::clamp(pos / dur, 0.0, 1.0)) : 0.f;
    if (m_isDraggingSeek) prog = m_dragSeekFrac;

    const SoundItem* activeItem = s.findSoundById(s.playback.activeSoundId);

    ImGui::InvisibleButton("##SeekBar", ImVec2(width, barH));
    bool hov = ImGui::IsItemHovered();
    bool act = ImGui::IsItemActive();

    if (act && dur > 0.01) {
        m_isDraggingSeek = true;
        m_dragSeekFrac = std::clamp((ImGui::GetMousePos().x - (p0.x + 56.f)) / std::max(1.f, width - 112.f), 0.f, 1.f);
        prog = m_dragSeekFrac;
    } else if (m_isDraggingSeek) {
        s.audio.seek(m_dragSeekFrac * dur);
        m_isDraggingSeek = false;
    }

    const float padX = 56.f;
    const float waveW = std::max(40.f, width - padX * 2.f);
    const float midY = (p0.y + p1.y) * 0.5f;
    const int drawBars = 88;
    const float gap = 2.5f;
    const float bw = std::max(1.5f, (waveW - gap * (drawBars - 1)) / drawBars);

    for (int i = 0; i < drawBars; ++i) {
        float f = static_cast<float>(i) / (drawBars - 1);
        float amp = 0.20f;
        if (activeItem && !activeItem->waveform.empty()) {
            size_t wi = std::min(activeItem->waveform.size() - 1, static_cast<size_t>(f * activeItem->waveform.size()));
            amp = std::clamp(activeItem->waveform[wi], 0.14f, 1.0f);
        } else {
            amp = 0.14f + 0.08f * std::sin(i * 0.35f + s.vfx.getTime() * 1.8f);
        }
        float bh = amp * (barH - 12.f);
        float bx = p0.x + padX + i * (bw + gap);
        bool played = (f <= prog);
        Color4 col = played ? Color4::Lerp(pal.primary, pal.accent, f) : Color4{1.f, 1.f, 1.f, 0.22f};
        dl->AddRectFilled(ImVec2(bx, midY - bh * 0.5f), ImVec2(bx + bw, midY + bh * 0.5f),
                          U32(col, played ? 0.95f : (hov ? 0.55f : 0.34f)), 2.f);
    }

    float px = p0.x + padX + prog * waveW;
    dl->AddLine(ImVec2(px, p0.y + 4), ImVec2(px, p1.y - 4), IM_COL32(255, 255, 255, 240), 2.2f);

    std::string curT = FormatDurationPrecise(m_isDraggingSeek ? m_dragSeekFrac * dur : pos);
    std::string totT = FormatDuration(dur);
    dl->AddText(m_fontMono, 12.5f, ImVec2(p0.x + 6, midY - 6.f), IM_COL32(240, 245, 255, 225), curT.c_str());
    ImVec2 tsz = m_fontMono->CalcTextSizeA(12.5f, FLT_MAX, 0.f, totT.c_str());
    dl->AddText(m_fontMono, 12.5f, ImVec2(p1.x - tsz.x - 6, midY - 6.f), U32(pal.textDim, 0.95f), totT.c_str());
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

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 8));
    ImGui::BeginChild("##GridScroll", ImVec2(0, availH), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_None);
    auto indices = FilterSounds(*pl, s.searchQuery);

    if (indices.empty()) {
        ImGui::Dummy(ImVec2(0, 50));
        ImGui::TextDisabled("Drop MP3 / WAV / M4A / FLAC / OGG files here or click '+ Add Sounds'.");
        ImGui::EndChild();
        ImGui::PopStyleVar();
        return;
    }

    const float availW = ImGui::GetContentRegionAvail().x;
    const int cols = std::clamp(static_cast<int>(availW / 205.f), 2, 5);
    const float gap = 12.f;
    const float cardW = (availW - gap * (cols - 1)) / cols;
    const float cardH = 112.f;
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
        float expand = item.hoverAnim * 2.5f + item.pressFlash * 4.0f;
        ImVec2 c0(p0.x - expand, p0.y - expand);
        ImVec2 c1(p0.x + cardW + expand, p0.y + cardH + expand);

        if (item.hoverAnim > 0.05f || isActive || item.pressFlash > 0.05f) {
            float ga = 0.14f * item.hoverAnim + (isActive ? 0.25f + s.meters.bassEnergy * 0.15f : 0.f) + item.pressFlash * 0.45f;
            dl->AddRectFilled(ImVec2(c0.x - 4, c0.y - 4), ImVec2(c1.x + 4, c1.y + 4), U32(tagCol, ga), 14.f);
        }

        dl->AddRectFilled(c0, c1, U32(Color4{0.05f, 0.06f, 0.12f, 0.90f}), 12.f);

        const CachedImage* img = s.images.get(item.imagePath);
        if (img && img->srv) {
            float u0, v0, u1, v1;
            ImageCache::computeCoverUV(img->width, img->height, c1.x - c0.x, c1.y - c0.y, u0, v0, u1, v1);
            dl->AddImageRounded((ImTextureID)(intptr_t)img->srv, c0, c1,
                                ImVec2(u0, v0), ImVec2(u1, v1),
                                IM_COL32(255, 255, 255, hov ? 255 : 225), 12.f);
            dl->AddRectFilledMultiColor(c0, c1,
                IM_COL32(6, 8, 18, 145), IM_COL32(6, 8, 18, 110),
                IM_COL32(6, 8, 18, 225), IM_COL32(6, 8, 18, 225));
        }

        if (isActive && s.playback.durationSec > 0.01) {
            float pf = static_cast<float>(std::clamp(s.playback.positionSec / s.playback.durationSec, 0.0, 1.0));
            dl->AddRectFilled(c0, ImVec2(c0.x + (c1.x - c0.x) * pf, c1.y), U32(tagCol, 0.24f), 12.f);
        }
        dl->AddRectFilled(ImVec2(c0.x, c0.y), ImVec2(c0.x + 4.f, c1.y), U32(tagCol, 0.92f), 12.f);
        dl->AddRect(c0, c1, U32(tagCol, isActive ? 0.95f : (hov ? 0.75f : 0.28f)), 12.f, 0, isActive ? 2.0f : 1.0f);

        ImVec4 clip(c0.x + 14, c0.y + 10, c1.x - 14, c1.y - 30);
        dl->AddText(m_fontBold, 16.f, ImVec2(c0.x + 17, c0.y + 15), IM_COL32(0, 0, 0, 190),
                    item.title.c_str(), nullptr, cardW - 32.f, &clip);
        dl->AddText(m_fontBold, 16.f, ImVec2(c0.x + 16, c0.y + 14), IM_COL32(252, 253, 255, 255),
                    item.title.c_str(), nullptr, cardW - 32.f, &clip);

        float metaY = c1.y - 24.f;
        float mx = c0.x + 16.f;
        if (item.hotkeyVk > 0) {
            const char* hk = VkToShortName(item.hotkeyVk);
            ImVec2 hsz = m_fontSmall->CalcTextSizeA(11.5f, FLT_MAX, 0.f, hk);
            dl->AddRectFilled(ImVec2(mx, metaY - 2), ImVec2(mx + hsz.x + 10, metaY + 15), U32(tagCol, 0.42f), 5.f);
            dl->AddText(m_fontSmall, 11.5f, ImVec2(mx + 5, metaY - 1), IM_COL32(255, 255, 255, 245), hk);
            mx += hsz.x + 18.f;
        }
        dl->AddText(m_fontMono, 12.f, ImVec2(mx, metaY), IM_COL32(225, 232, 248, 225), FormatDuration(item.durationSec).c_str());

        if (item.playCount > 0) {
            char pc[24];
            snprintf(pc, sizeof(pc), "%u", item.playCount);
            ImVec2 pcsz = m_fontSmall->CalcTextSizeA(12.f, FLT_MAX, 0.f, pc);
            dl->AddText(m_fontSmall, 12.f, ImVec2(c1.x - pcsz.x - 14, metaY), U32(tagCol, 0.95f), pc);
        }

        if (clicked) s.playSoundItem(item, p0.x + cardW * 0.5f, p0.y + cardH * 0.5f);
        ImGui::PopID();
    }
    dl->PopClipRect();
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

void UiRenderer::renderSoundList(AppState& s, HWND hwnd, float availH) {
    auto* pl = s.getActivePlaylist();
    if (!pl) return;
    const ThemePalette& pal = s.vfx.getCurrentPalette();

    ImGui::BeginChild("##ListScroll", ImVec2(0, availH), false);
    auto indices = FilterSounds(*pl, s.searchQuery);

    if (ImGui::BeginTable("##PlTbl", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Title", ImGuiTableColumnFlags_WidthStretch, 3.0f);
        ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthFixed, 52.f);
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
            if (ImGui::Selectable(item.title.c_str(), isActive, ImGuiSelectableFlags_SpanAllColumns, ImVec2(0, 28))) {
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

            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", item.hotkeyVk ? VkToShortName(item.hotkeyVk) : "-");
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", FormatDuration(item.durationSec).c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%u", item.playCount);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
}

void UiRenderer::renderFxTab(AppState& s, float width, float height) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    FxSettings fx = s.audio.getFxSettings();

    if (ImGui::BeginTable("##FxTabTbl", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoBordersInBody)) {
        ImGui::TableNextRow();

        // Left Card: Presets + Mic Boost + Live Voice FX
        ImGui::TableNextColumn();
        ImGui::BeginChild("##FxLeftCard", ImVec2(0, height), true);
        ImGui::PushFont(m_fontTitle);
        ImGui::TextColored(V4(pal.accent), "FX Presets");
        ImGui::PopFont();
        ImGui::TextDisabled("One-click sound & live voice effects");
        ImGui::Spacing();

        float pw = (ImGui::GetContentRegionAvail().x - 10.f) * 0.5f;
        auto pb = [&](const char* id, const char* lbl, FxPresetId pid, Color4 col, float h = 40.f) {
            if (drawGlowButton(id, lbl, ImVec2(pw, h), col, fx.preset == pid)) s.applyPreset(pid, true);
        };
        pb("fpMeme",  "BASS BOOSTED MEME", FxPresetId::BassBoostedMeme, Color4{1.f, 0.34f, 0.06f, 1.f}, 44.f);
        ImGui::SameLine(0, 10);
        pb("fpFried", "DEEP FRIED",        FxPresetId::DeepFried,       Color4{1.f, 0.14f, 0.22f, 1.f}, 44.f);
        pb("fpEar",   "EARRAPE +45 dB",    FxPresetId::EarrapeWarning,  Color4{1.f, 0.05f, 0.10f, 1.f});
        ImGui::SameLine(0, 10);
        pb("fpBass",  "Bass Boost",        FxPresetId::BassBoost,       pal.primary);
        pb("fpMega",  "Megaphone",         FxPresetId::Megaphone,       Color4{1.f, 0.78f, 0.16f, 1.f});
        ImGui::SameLine(0, 10);
        pb("fpNc",    "Nightcore",         FxPresetId::Nightcore,       pal.secondary);
        pb("fpSlow",  "Slowed + Reverb",   FxPresetId::SlowedReverb,    Color4{0.35f, 0.85f, 1.f, 1.f});
        ImGui::SameLine(0, 10);
        pb("fpClean", "Clean (Reset)",     FxPresetId::Clean,           pal.textDim);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // Mic Boost Quick Controls
        float boostDb = s.audio.getMicBoostDb();
        Color4 bCol = (boostDb >= 40.f) ? Color4{1.f, 0.14f, 0.20f, 1.f}
                    : (boostDb >= 28.f) ? Color4{1.f, 0.42f, 0.08f, 1.f}
                    : (boostDb >= 14.f) ? Color4{1.f, 0.80f, 0.12f, 1.f}
                    : pal.primary;
        ImGui::PushFont(m_fontBold);
        ImGui::TextColored(V4(bCol), "Mic Boost: +%.1f dB", boostDb);
        ImGui::PopFont();
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, V4(bCol));
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SliderFloat("##fxBoost", &boostDb, 0.f, 48.f, "+%.1f dB (0 -> +48)")) {
            s.audio.setMicBoostDb(boostDb);
            s.dirtySave = true; s.saveCooldown = 0.4f;
        }
        ImGui::PopStyleColor();

        const float qbVals[4] = {0.f, 18.f, 32.f, 42.f};
        const char* qbLbls[4] = {"0 dB", "+18 dB", "+32 dB", "+42 dB"};
        float qbw = (ImGui::GetContentRegionAvail().x - 18.f) * 0.25f;
        for (int i = 0; i < 4; ++i) {
            if (i > 0) ImGui::SameLine(0, 6);
            Color4 qc = (i == 3) ? Color4{1.f, 0.14f, 0.2f, 1.f} : (i == 2 ? Color4{1.f, 0.42f, 0.08f, 1.f} : pal.primary);
            if (drawGlowButton(qbLbls[i], qbLbls[i], ImVec2(qbw, 30), qc, std::fabs(s.audio.getMicBoostDb() - qbVals[i]) < 1.f)) {
                s.audio.setMicBoostDb(qbVals[i]);
                s.dirtySave = true; s.saveCooldown = 0.4f;
            }
        }

        ImGui::Spacing();
        ImGui::TextDisabled("Clipping Mode");
        float cmw = (ImGui::GetContentRegionAvail().x - 12.f) / 3.f;
        auto cb = [&](const char* id, const char* lbl, BoostClipMode m, Color4 col) {
            if (drawGlowButton(id, lbl, ImVec2(cmw, 32), col, fx.clipMode == m)) {
                fx.clipMode = m;
                s.audio.setFxSettings(fx);
                s.dirtySave = true; s.saveCooldown = 0.4f;
            }
        };
        cb("fmLim", "Limiter", BoostClipMode::Limiter, pal.primary);
        ImGui::SameLine(0, 6);
        cb("fmSat", "Saturate", BoostClipMode::Saturate, Color4{1.f, 0.68f, 0.12f, 1.f});
        ImGui::SameLine(0, 6);
        cb("fmHrd", "HardClip", BoostClipMode::HardClip, Color4{1.f, 0.16f, 0.24f, 1.f});

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        bool vfxMic = s.audio.isRealMicFxEnabled();
        if (ImGui::Checkbox("Apply Active Preset & Boost to My Real Mic Voice", &vfxMic)) {
            s.audio.setRealMicFxEnabled(vfxMic);
            if (vfxMic && !s.audio.isRealMicPassEnabled()) {
                s.audio.setRealMicPassEnabled(true);
                if (!s.audio.isRealMicActive() && s.audio.getRealMicInputDeviceIndex() >= 0) {
                    s.audio.setRealMicInputDevice(s.audio.getRealMicInputDeviceIndex());
                }
            }
            s.dirtySave = true; s.saveCooldown = 0.15f;
        }
        if (ImGui::Checkbox("Auto-boost Mic when selecting Meme Presets", &s.autoBoostOnMemePreset)) {
            s.dirtySave = true; s.saveCooldown = 0.3f;
        }
        ImGui::EndChild();

        // Right Card: Fine-Tune EQ & Meme DSP
        ImGui::TableNextColumn();
        ImGui::BeginChild("##FxRightCard", ImVec2(0, height), true);
        ImGui::PushFont(m_fontTitle);
        ImGui::TextColored(V4(pal.primary), "Fine-Tune EQ & DSP");
        ImGui::PopFont();
        ImGui::TextDisabled("Dial in your custom sound signature");
        ImGui::Spacing();

        bool ch = false;
        ImGui::PushItemWidth(-1);
        ImGui::TextDisabled("Equalizer");
        ch |= ImGui::SliderFloat("##sub",  &fx.subBassDb,   -12.f, 28.f, "Sub Bass (60 Hz): %+.1f dB");
        ch |= ImGui::SliderFloat("##bass", &fx.bassDb,      -12.f, 24.f, "Bass (145 Hz): %+.1f dB");
        ch |= ImGui::SliderFloat("##mid",  &fx.midDb,       -12.f, 18.f, "Mid (900 Hz): %+.1f dB");
        ch |= ImGui::SliderFloat("##treb", &fx.trebleDb,    -12.f, 18.f, "Treble (6 kHz): %+.1f dB");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextDisabled("Meme & Space Processors");
        ch |= ImGui::SliderFloat("##subh", &fx.subHarmonic,  0.0f,  1.8f, "Sub-Harmonic Rumble: %.0f%%");
        ch |= ImGui::SliderFloat("##drv",  &fx.drive,        0.0f,  1.0f, "Overdrive / Crunch: %.0f%%");
        ch |= ImGui::SliderFloat("##bc",   &fx.bitcrush,     0.0f,  1.0f, "Bitcrush (Deep Fry): %.0f%%");
        ch |= ImGui::SliderFloat("##rev",  &fx.reverb,       0.0f,  1.0f, "Reverb Space: %.0f%%");
        ch |= ImGui::SliderFloat("##spd",  &fx.speed,        0.5f,  2.0f, "Clip Speed / Pitch: %.2fx");
        ch |= ImGui::Checkbox("Radio / Megaphone Bandpass (450–3200 Hz)", &fx.bandpass);
        ImGui::PopItemWidth();

        if (ch) {
            fx.preset = FxPresetId::Custom;
            s.activeCustomPresetId.clear();
            s.audio.setFxSettings(fx);
            s.dirtySave = true; s.saveCooldown = 0.5f;
        }

        ImGui::Spacing();
        if (drawGlowButton("resetEq", "Reset All FX to Clean", ImVec2(-1, 34), pal.textDim, false)) {
            s.applyPreset(FxPresetId::Clean, false);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // Save & Load Custom Presets
        ImGui::PushFont(m_fontBold);
        ImGui::TextColored(V4(pal.accent), "Saved Custom Presets");
        ImGui::PopFont();
        float availRight = ImGui::GetContentRegionAvail().x;
        ImGui::SetNextItemWidth(std::max(120.f, availRight - 118.f));
        bool enterSave = ImGui::InputTextWithHint("##cpName", "Name your preset...",
                                                  m_customPresetNameBuf, sizeof(m_customPresetNameBuf),
                                                  ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine(0, 8);
        if (drawGlowButton("saveCp", "Save Preset", ImVec2(108, 30), pal.primary, true) || enterSave) {
            s.saveCustomPreset(m_customPresetNameBuf);
            m_customPresetNameBuf[0] = '\0';
        }

        if (s.customPresets.empty()) {
            ImGui::TextDisabled("Tweak EQ / DSP / Mic Boost above, type a name, and hit Save Preset.");
        } else {
            ImGui::Spacing();
            std::string toDelete;
            for (const auto& cp : s.customPresets) {
                ImGui::PushID(cp.id.c_str());
                bool isActive = (s.activeCustomPresetId == cp.id);
                char btnLbl[128];
                snprintf(btnLbl, sizeof(btnLbl), "%s  (+%.0f dB)", cp.name.c_str(), cp.micBoostDb);
                float rowW = ImGui::GetContentRegionAvail().x;
                if (drawGlowButton("loadCp", btnLbl, ImVec2(std::max(120.f, rowW - 38.f), 30.f),
                                   isActive ? pal.accent : pal.secondary, isActive)) {
                    s.applyCustomPreset(cp.id, true);
                }
                ImGui::SameLine(0, 6);
                if (drawGlowButton("delCp", "X", ImVec2(30.f, 30.f), pal.danger, false)) {
                    toDelete = cp.id;
                }
                ImGui::PopID();
            }
            if (!toDelete.empty()) s.deleteCustomPreset(toDelete);
        }
        ImGui::EndChild();

        ImGui::EndTable();
    }
}

void UiRenderer::renderStatsTab(AppState& s, float width, float height) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    ImGui::BeginChild("##StatsTab", ImVec2(width, height), true);

    ImGui::PushFont(m_fontTitle);
    ImGui::TextColored(V4(pal.primary), "Stats & Vibes");
    ImGui::PopFont();
    ImGui::TextDisabled("Lifetime soundpad metrics  ·  %.0f FPS (%.1f ms)", s.fpsSmoothed, s.frameMsSmoothed);
    ImGui::Spacing();

    auto metricCard = [&](const char* id, const char* lbl, const std::string& val, const Color4& col) {
        ImGui::BeginChild(id, ImVec2(0, 86.f), true);
        ImGui::PushFont(m_fontSmall);
        ImGui::TextDisabled("%s", lbl);
        ImGui::PopFont();
        ImGui::Spacing();
        ImGui::PushFont(m_fontTitle);
        ImGui::TextColored(V4(col), "%s", val.c_str());
        ImGui::PopFont();
        ImGui::EndChild();
    };

    if (ImGui::BeginTable("##MetricGrid", 3, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoBordersInBody)) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn(); metricCard("m1", "TOTAL SOUNDS",        std::to_string(s.getTotalSoundCount()), pal.primary);
        ImGui::TableNextColumn(); metricCard("m2", "TOTAL PLAYS",         std::to_string(s.stats.totalPlaysAllTime), pal.accent);
        ImGui::TableNextColumn(); metricCard("m3", "BASS BOOSTED PLAYS",  std::to_string(s.stats.totalBassBoostPlays), Color4{1.f, 0.44f, 0.10f, 1.f});

        ImGui::TableNextRow();
        char peakBuf[32]; snprintf(peakBuf, sizeof(peakBuf), "%+.1f dB", s.stats.peakDbEver);
        ImGui::TableNextColumn(); metricCard("m4", "TIME PLAYED",         FormatDuration(s.stats.totalPlaySeconds), pal.secondary);
        ImGui::TableNextColumn(); metricCard("m5", "PEAK dB EVER HIT",    peakBuf, Color4{1.f, 0.22f, 0.26f, 1.f});
        ImGui::TableNextColumn(); metricCard("m6", "HIGHEST COMBO",       "x" + std::to_string(s.stats.highestCombo), Color4{1.f, 0.84f, 0.16f, 1.f});
        ImGui::EndTable();
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::PushFont(m_fontBold);
    ImGui::TextColored(V4(pal.accent), "Top Played in Active Playlist");
    ImGui::PopFont();
    ImGui::Spacing();

    if (auto* pl = s.getActivePlaylist()) {
        std::vector<const SoundItem*> sorted;
        for (const auto& item : pl->sounds) sorted.push_back(&item);
        std::sort(sorted.begin(), sorted.end(), [](const SoundItem* a, const SoundItem* b) {
            return a->playCount > b->playCount;
        });
        int shown = std::min(6, static_cast<int>(sorted.size()));
        uint32_t maxP = (shown > 0 && sorted[0]->playCount > 0) ? sorted[0]->playCount : 1;
        for (int i = 0; i < shown; ++i) {
            char ov[48];
            snprintf(ov, sizeof(ov), "%u plays  (%u bass boosted)", sorted[i]->playCount, sorted[i]->bassBoostPlays);
            ImGui::Text("%d. %s", i + 1, sorted[i]->title.c_str());
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, V4(GetSoundTagColor(sorted[i]->colorTag)));
            ImGui::ProgressBar(static_cast<float>(sorted[i]->playCount) / maxP, ImVec2(-1, 18), ov);
            ImGui::PopStyleColor();
            ImGui::Spacing();
        }
        if (shown == 0) ImGui::TextDisabled("No sounds in this playlist yet.");
    }

    ImGui::EndChild();
}

void UiRenderer::renderSettingsTab(AppState& s, float width, float height) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    ImGui::BeginChild("##SettingsScroll", ImVec2(width, height), false);

    const auto& playDevs = s.audio.getPlaybackDevices();
    const auto& capDevs  = s.audio.getCaptureDevices();

    if (ImGui::BeginTable("##SetGrid", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoBordersInBody)) {
        // ---- Row 1: Audio Devices | Real Mic & Voice FX ----
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::BeginChild("##CardAudioDev", ImVec2(0, 265.f), true);
        ImGui::PushFont(m_fontBold);
        ImGui::TextColored(V4(pal.primary), "Audio Devices");
        ImGui::PopFont();
        ImGui::SameLine(std::max(140.f, ImGui::GetContentRegionAvail().x - 86.f));
        if (ImGui::SmallButton("Refresh")) {
            s.audio.refreshDevices();
            s.addToast(s.audio.hasVirtualCableDetected()
                       ? "Devices refreshed — VB-CABLE detected!"
                       : "Devices refreshed.",
                       s.audio.hasVirtualCableDetected() ? Color4{0.18f, 1.f, 0.56f, 1.f} : pal.primary, 2.4f);
        }

        ImGui::Spacing();
        ImGui::TextDisabled("Speaker Output (What You Hear)");
        ImGui::SetNextItemWidth(-1);
        std::string spkCur = "(None)";
        if (s.audio.getSpeakerDeviceIndex() >= 0 && s.audio.getSpeakerDeviceIndex() < (int)playDevs.size())
            spkCur = playDevs[s.audio.getSpeakerDeviceIndex()].name;
        if (ImGui::BeginCombo("##SetSpk", spkCur.c_str())) {
            for (const auto& d : playDevs) {
                if (ImGui::Selectable(d.name.c_str(), d.deviceIndex == s.audio.getSpeakerDeviceIndex())) {
                    if (s.audio.setSpeakerDevice(d.deviceIndex)) { s.dirtySave = true; s.saveCooldown = 0.15f; }
                    else s.addToast(s.audio.getLastError(), pal.danger, 3.5f);
                }
            }
            ImGui::EndCombo();
        }

        ImGui::Spacing();
        ImGui::TextDisabled("Mic Output (VB-CABLE Bridge)");
        ImGui::SameLine();
        if (s.audio.isMicOutputActive()) ImGui::TextColored(ImVec4(0.18f, 1.f, 0.56f, 1.f), "● LIVE");
        else ImGui::TextColored(ImVec4(1.f, 0.72f, 0.2f, 1.f), "● NOT SET");

        ImGui::SetNextItemWidth(-1);
        std::string micOutCur = "(Disabled)";
        if (s.audio.getMicOutputDeviceIndex() >= 0 && s.audio.getMicOutputDeviceIndex() < (int)playDevs.size())
            micOutCur = playDevs[s.audio.getMicOutputDeviceIndex()].name;
        if (ImGui::BeginCombo("##SetMicOut", micOutCur.c_str())) {
            if (ImGui::Selectable("(Disabled)", s.audio.getMicOutputDeviceIndex() < 0)) {
                s.audio.setMicOutputDevice(-1);
                s.dirtySave = true; s.saveCooldown = 0.15f;
            }
            for (const auto& d : playDevs) {
                std::string lbl = d.name + (d.isVirtualCable ? "  [VB-CABLE]" : "");
                if (ImGui::Selectable(lbl.c_str(), d.deviceIndex == s.audio.getMicOutputDeviceIndex())) {
                    if (s.audio.setMicOutputDevice(d.deviceIndex)) {
                        s.addToast("Mic Output -> " + d.name, pal.accent, 2.5f);
                        s.dirtySave = true; s.saveCooldown = 0.15f;
                    } else s.addToast(s.audio.getLastError(), pal.danger, 3.5f);
                }
            }
            ImGui::EndCombo();
        }

        ImGui::Spacing();
        bool hearFx = s.audio.getSpeakerHearFx();
        if (ImGui::Checkbox("Hear Bass / FX Through My Speaker", &hearFx)) {
            s.audio.setSpeakerHearFx(hearFx);
            s.dirtySave = true; s.saveCooldown = 0.15f;
        }
        bool spkMute = s.audio.isSpeakerMuted();
        if (ImGui::Checkbox("Mute Speaker", &spkMute)) {
            s.audio.setSpeakerMuted(spkMute);
            s.dirtySave = true; s.saveCooldown = 0.15f;
        }
        ImGui::SameLine(180);
        bool micMute = s.audio.isMicSendMuted();
        if (ImGui::Checkbox("Mute Mic Send", &micMute)) {
            s.audio.setMicSendMuted(micMute);
            s.dirtySave = true; s.saveCooldown = 0.15f;
        }

        if (s.audio.hasVirtualCableDetected()) {
            bool usingVirt = false;
            int mIdx = s.audio.getMicOutputDeviceIndex();
            if (mIdx >= 0 && mIdx < (int)playDevs.size()) usingVirt = playDevs[mIdx].isVirtualCable;
            if (!usingVirt) {
                ImGui::Spacing();
                if (drawGlowButton("useVbSet", "Switch Mic Output to VB-Audio Virtual Cable", ImVec2(-1, 28),
                                   Color4{0.18f, 1.f, 0.56f, 1.f}, true)) {
                    for (const auto& d : playDevs) {
                        if (d.isVirtualCable && d.name.find("16 Ch") == std::string::npos) {
                            if (s.audio.setMicOutputDevice(d.deviceIndex)) {
                                s.addToast("Connected to " + d.name + "!", Color4{0.18f, 1.f, 0.56f, 1.f}, 3.0f);
                                s.dirtySave = true; s.saveCooldown = 0.15f;
                            }
                            break;
                        }
                    }
                }
            }
        } else {
            ImGui::Spacing();
            bool hasLocal = !s.findLocalVbCableInstaller().empty();
            if (drawGlowButton("vbSetBtn",
                               hasLocal ? "Install VB-CABLE (Already Downloaded)" : "VB-CABLE Setup Guide",
                               ImVec2(-1, 28), Color4{1.f, 0.72f, 0.16f, 1.f}, true)) {
                if (hasLocal) s.launchVbCableInstaller();
                else s.showVirtualCableModal = true;
            }
        }
        ImGui::EndChild();

        // Card 2: Real Microphone & Live Voice FX
        ImGui::TableNextColumn();
        ImGui::BeginChild("##CardRealMic", ImVec2(0, 265.f), true);
        ImGui::PushFont(m_fontBold);
        ImGui::TextColored(V4(pal.accent), "Real Microphone & Voice FX");
        ImGui::PopFont();
        ImGui::Spacing();

        bool passOn = s.audio.isRealMicPassEnabled();
        if (ImGui::Checkbox("Mix My Real Mic Voice Into Output", &passOn)) {
            s.audio.setRealMicPassEnabled(passOn);
            if (passOn && !s.audio.isRealMicActive() && s.audio.getRealMicInputDeviceIndex() >= 0) {
                s.audio.setRealMicInputDevice(s.audio.getRealMicInputDeviceIndex());
            }
            s.dirtySave = true; s.saveCooldown = 0.15f;
        }

        ImGui::TextDisabled("Your Real Microphone");
        ImGui::SetNextItemWidth(-1);
        std::string rc = "(Pick Mic)";
        if (s.audio.getRealMicInputDeviceIndex() >= 0 && s.audio.getRealMicInputDeviceIndex() < (int)capDevs.size())
            rc = capDevs[s.audio.getRealMicInputDeviceIndex()].name;
        if (ImGui::BeginCombo("##SetRMic", rc.c_str())) {
            for (const auto& d : capDevs) {
                if (ImGui::Selectable(d.name.c_str(), d.deviceIndex == s.audio.getRealMicInputDeviceIndex())) {
                    if (s.audio.setRealMicInputDevice(d.deviceIndex)) { s.dirtySave = true; s.saveCooldown = 0.15f; }
                    else s.addToast(s.audio.getLastError(), pal.danger, 3.5f);
                }
            }
            ImGui::EndCombo();
        }

        float rv = s.audio.getRealMicPassVolume() * 100.f;
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SliderFloat("##setRv", &rv, 0.f, 250.f, "Voice Level: %.0f%%")) {
            s.audio.setRealMicPassVolume(rv / 100.f);
            s.dirtySave = true; s.saveCooldown = 0.25f;
        }

        bool vfx = s.audio.isRealMicFxEnabled();
        if (ImGui::Checkbox("Apply FX & Boost to My Voice", &vfx)) {
            s.audio.setRealMicFxEnabled(vfx);
            s.dirtySave = true; s.saveCooldown = 0.15f;
        }
        ImGui::SameLine();
        bool mon = s.audio.isMonitorRealMic();
        if (ImGui::Checkbox("Hear Myself", &mon)) {
            s.audio.setMonitorRealMic(mon);
            if (mon && !s.audio.isRealMicActive() && s.audio.getRealMicInputDeviceIndex() >= 0) {
                s.audio.setRealMicInputDevice(s.audio.getRealMicInputDeviceIndex());
            }
            s.dirtySave = true; s.saveCooldown = 0.15f;
        }

        float gdb = s.audio.getRealMicGateDb();
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SliderFloat("##setGate", &gdb, -65.f, -18.f, "Noise Gate: %.0f dB")) {
            s.audio.setRealMicGateDb(gdb);
            s.dirtySave = true; s.saveCooldown = 0.25f;
        }
        ImGui::PushFont(m_fontSmall);
        ImGui::TextDisabled("In Discord/games, set Microphone to: CABLE Output (VB-Audio Virtual Cable)");
        ImGui::PopFont();
        ImGui::EndChild();

        // ---- Row 2: General & Playback | Visuals & Theme ----
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::BeginChild("##CardGeneral", ImVec2(0, 210.f), true);
        ImGui::PushFont(m_fontBold);
        ImGui::TextColored(V4(pal.secondary), "General & Playback");
        ImGui::PopFont();
        ImGui::Spacing();
        bool stopPrev = !s.overlapMode;
        if (ImGui::Checkbox("Stop previous sound when playing a new one", &stopPrev)) {
            s.overlapMode = !stopPrev;
            s.dirtySave = true; s.saveCooldown = 0.2f;
        }
        if (ImGui::Checkbox("Auto-Boost Mic on Meme Presets", &s.autoBoostOnMemePreset)) {
            s.dirtySave = true; s.saveCooldown = 0.25f;
        }
        if (ImGui::Checkbox("Global Hotkeys Enabled (F1–F12 / custom keys)", &s.globalHotkeysEnabled)) {
            s.dirtySave = true; s.saveCooldown = 0.25f;
        }

        ImGui::Spacing();
        float bw = (ImGui::GetContentRegionAvail().x - 12.f) / 3.f;
        if (drawGlowButton("saveNow", "Save Now", ImVec2(bw, 32), pal.primary, true)) {
            s.save();
            s.addToast("Settings saved!", pal.primary, 1.8f);
        }
        ImGui::SameLine(0, 6);
        if (drawGlowButton("openSnd", "Sounds Folder", ImVec2(bw, 32), pal.secondary)) {
            s.openSoundsFolder();
        }
        ImGui::SameLine(0, 6);
        if (!m_confirmResetStats) {
            if (drawGlowButton("rstSt", "Reset Stats", ImVec2(bw, 32), pal.danger)) m_confirmResetStats = true;
        } else {
            if (drawGlowButton("rstOk", "Confirm?", ImVec2(bw, 32), pal.danger, true)) {
                s.stats = GlobalStats{};
                for (auto& pl : s.getPlaylists()) {
                    for (auto& item : pl.sounds) { item.playCount = 0; item.bassBoostPlays = 0; }
                }
                m_confirmResetStats = false;
                s.save();
                s.addToast("Stats reset", pal.danger, 2.0f);
            }
        }
        ImGui::EndChild();

        ImGui::TableNextColumn();
        ImGui::BeginChild("##CardVisuals", ImVec2(0, 210.f), true);
        ImGui::PushFont(m_fontBold);
        ImGui::TextColored(V4(pal.primary), "Visuals & Theme");
        ImGui::PopFont();
        ImGui::Spacing();
        float vfxPct = s.vfxIntensity * 100.f;
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SliderFloat("##setVfx", &vfxPct, 0.f, 140.f, "VFX Intensity: %.0f%%")) {
            s.vfxIntensity = vfxPct / 100.f;
            s.dirtySave = true; s.saveCooldown = 0.4f;
        }
        if (ImGui::Checkbox("Background Shake on Big Drops", &s.screenShakeEnabled)) {
            s.dirtySave = true; s.saveCooldown = 0.25f;
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("Reduced Motion", &s.reducedMotion)) {
            s.dirtySave = true; s.saveCooldown = 0.25f;
        }
        ImGui::Spacing();
        ImGui::TextDisabled("Theme Palette");
        float tw = (ImGui::GetContentRegionAvail().x - 20.f) / 5.f;
        for (int t = 0; t < 5; ++t) {
            if (t > 0) ImGui::SameLine(0, 5);
            const ThemePalette& tp = GetThemePalette(static_cast<ThemeId>(t));
            const char* shortNames[5] = {"Neon", "Inferno", "Vapor", "Matrix", "Aurora"};
            if (drawGlowButton(tp.name, shortNames[t], ImVec2(tw, 30), tp.primary,
                               s.savedUserTheme == static_cast<ThemeId>(t))) {
                s.savedUserTheme = static_cast<ThemeId>(t);
                s.theme = s.savedUserTheme;
                s.dirtySave = true; s.saveCooldown = 0.25f;
            }
        }
        ImGui::EndChild();

        ImGui::EndTable();
    }

    ImGui::Spacing();
    ImGui::BeginChild("##CardAbout", ImVec2(0, 82.f), true);
    ImGui::PushFont(m_fontBold);
    ImGui::TextColored(V4(pal.textMain), "BOOMDECK v1.1.0");
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::TextDisabled("  ·  C++20  ·  Direct3D 11  ·  Dear ImGui  ·  miniaudio WASAPI  ·  Media Foundation");
    ImGui::TextDisabled("Shortcuts:  Space = Play/Pause   |   Esc = Stop All   |   Left/Right = Seek ±5s   |   Right-click card = Edit / Image / Hotkey");
    ImGui::TextDisabled("Formats:  WAV, MP3, FLAC, OGG, M4A, AAC, WMA, MP4, OPUS, WEBM   |   Images: PNG, JPG, BMP, GIF, TGA");
    ImGui::EndChild();

    ImGui::EndChild();
}

void UiRenderer::renderBottomDock(AppState& s, float width) {
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 12));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10, 6));
    ImGui::BeginChild("##BottomDock", ImVec2(width, 96.f), true, ImGuiWindowFlags_NoScrollbar);

    if (ImGui::BeginTable("##DockTbl", 6, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoBordersInBody | ImGuiTableFlags_PadOuterX)) {
        ImGui::TableSetupColumn("Ears",    ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("MicSend", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Boost",   ImGuiTableColumnFlags_WidthStretch, 1.15f);
        ImGui::TableSetupColumn("VoiceFx", ImGuiTableColumnFlags_WidthFixed, 96.f);
        ImGui::TableSetupColumn("MemeBtn", ImGuiTableColumnFlags_WidthFixed, 206.f);
        ImGui::TableSetupColumn("MoreFx",  ImGuiTableColumnFlags_WidthFixed, 92.f);
        ImGui::TableNextRow(0, 72.f);

        ImGui::TableNextColumn();
        float cw1 = std::max(80.f, ImGui::GetContentRegionAvail().x - 8.f);
        float spkPct = s.audio.getSpeakerVolume() * 100.f;
        ImGui::PushFont(m_fontSmall);
        ImGui::TextColored(s.audio.isSpeakerMuted() ? V4(pal.textDim) : V4(pal.primary), "MY EARS  %.0f%%", spkPct);
        ImGui::PopFont();
        ImGui::SetNextItemWidth(cw1);
        if (ImGui::SliderFloat("##earVol", &spkPct, 0.f, 200.f, "")) {
            s.audio.setSpeakerVolume(spkPct / 100.f);
            s.dirtySave = true; s.saveCooldown = 0.6f;
        }
        drawMiniMeter(std::max(s.meters.speakerPeakL, s.meters.speakerPeakR), 0.f, s.meters.speakerClip,
                      pal.primary, pal.secondary, cw1, 5.f);

        ImGui::TableNextColumn();
        float cw2 = std::max(80.f, ImGui::GetContentRegionAvail().x - 8.f);
        float micPct = s.audio.getMicSendVolume() * 100.f;
        ImGui::PushFont(m_fontSmall);
        ImGui::TextColored(s.audio.isMicSendMuted() ? V4(pal.textDim) : V4(pal.accent), "MIC SEND  %.0f%%", micPct);
        ImGui::PopFont();
        ImGui::SetNextItemWidth(cw2);
        if (ImGui::SliderFloat("##micVol", &micPct, 0.f, 200.f, "")) {
            s.audio.setMicSendVolume(micPct / 100.f);
            s.dirtySave = true; s.saveCooldown = 0.6f;
        }
        drawMiniMeter(std::max(s.meters.micPeakL, s.meters.micPeakR), s.audio.getMicBoostDb(), s.meters.micClip,
                      pal.accent, Color4{1.f, 0.45f, 0.08f, 1.f}, cw2, 5.f);

        ImGui::TableNextColumn();
        float cw3 = std::max(80.f, ImGui::GetContentRegionAvail().x - 8.f);
        float boostDb = s.audio.getMicBoostDb();
        Color4 bCol = (boostDb >= 40.f) ? Color4{1.f, 0.14f, 0.20f, 1.f}
                    : (boostDb >= 28.f) ? Color4{1.f, 0.42f, 0.08f, 1.f}
                    : (boostDb >= 14.f) ? Color4{1.f, 0.80f, 0.12f, 1.f}
                    : pal.primary;
        ImGui::PushFont(m_fontSmall);
        ImGui::TextColored(V4(bCol), "MIC BOOST  +%.0f dB", boostDb);
        ImGui::PopFont();
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, V4(bCol));
        ImGui::SetNextItemWidth(cw3);
        if (ImGui::SliderFloat("##boostDb", &boostDb, 0.f, 48.f, "")) {
            s.audio.setMicBoostDb(boostDb);
            s.dirtySave = true; s.saveCooldown = 0.5f;
        }
        ImGui::PopStyleColor();
        ImGui::PushFont(m_fontSmall);
        ImGui::TextDisabled(boostDb >= 40.f ? "NUCLEAR +40 dB" : (boostDb >= 28.f ? "MEME ZONE" : "0 to +48 dB"));
        ImGui::PopFont();

        ImGui::TableNextColumn();
        ImGui::Dummy(ImVec2(0, 12.f));
        bool vfxOn = s.audio.isRealMicFxEnabled();
        if (drawGlowButton("voiceFxBtn", vfxOn ? "VOICE: FX" : "Voice FX",
                           ImVec2(-1.f, 42.f), vfxOn ? Color4{1.f, 0.42f, 0.08f, 1.f} : pal.primary, vfxOn)) {
            bool nxt = !vfxOn;
            s.audio.setRealMicFxEnabled(nxt);
            if (nxt && !s.audio.isRealMicPassEnabled()) {
                s.audio.setRealMicPassEnabled(true);
                if (!s.audio.isRealMicActive() && s.audio.getRealMicInputDeviceIndex() >= 0) {
                    s.audio.setRealMicInputDevice(s.audio.getRealMicInputDeviceIndex());
                }
            }
            s.addToast(nxt ? "Voice FX ON — real mic uses active preset & boost!"
                           : "Voice FX OFF — real mic is clean again",
                       nxt ? Color4{1.f, 0.48f, 0.12f, 1.f} : pal.textDim, 2.5f);
            s.dirtySave = true; s.saveCooldown = 0.15f;
        }

        ImGui::TableNextColumn();
        ImGui::Dummy(ImVec2(0, 12.f));
        FxSettings fx = s.audio.getFxSettings();
        bool isMeme = (fx.preset == FxPresetId::BassBoostedMeme);
        float pulse = isMeme ? (0.5f + 0.5f * std::sin(s.vfx.getTime() * 7.f)) : 0.f;
        if (drawGlowButton("memeBtn", isMeme ? "MEME BASS: ON" : "BASS BOOSTED MEME",
                           ImVec2(-1.f, 42.f), Color4{1.f, 0.34f, 0.06f, 1.f}, isMeme, pulse)) {
            s.applyPreset(isMeme ? FxPresetId::Clean : FxPresetId::BassBoostedMeme, true);
        }

        ImGui::TableNextColumn();
        ImGui::Dummy(ImVec2(0, 12.f));
        if (drawGlowButton("moreFx", "More FX", ImVec2(-1.f, 42.f), pal.secondary, m_activeTab == AppTab::Fx)) {
            m_activeTab = (m_activeTab == AppTab::Fx) ? AppTab::Soundboard : AppTab::Fx;
        }

        ImGui::EndTable();
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(3);
}

void UiRenderer::renderVirtualCableModal(AppState& s) {
    if (!s.showVirtualCableModal) return;
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    if (!ImGui::IsPopupOpen("Virtual Mic Setup")) {
        ImGui::OpenPopup("Virtual Mic Setup");
    }
    ImGui::SetNextWindowSize(ImVec2(500, 310), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Virtual Mic Setup", &s.showVirtualCableModal, ImGuiWindowFlags_NoResize)) {
        ImGui::TextWrapped("Windows requires a free virtual audio cable driver to send soundpad audio into Discord or games as a microphone:");
        ImGui::Spacing();
        ImGui::BulletText("1. Download & install VB-CABLE (free) and restart if prompted.");
        ImGui::BulletText("2. In BoomDeck -> Settings -> click 'Refresh'.");
        ImGui::BulletText("3. BoomDeck auto-selects 'Speakers (VB-Audio Virtual Cable)'.");
        ImGui::BulletText("4. In Discord / Game Settings, set Microphone to 'CABLE Output'.");
        ImGui::Spacing();
        bool hasLocal = !s.findLocalVbCableInstaller().empty();
        if (drawGlowButton("vbUrl",
                           hasLocal ? "Install VB-CABLE (Already Downloaded)" : "Open VB-CABLE Download Page",
                           ImVec2(-1, 36), pal.primary, true)) {
            s.launchVbCableInstaller();
        }
        ImGui::Spacing();
        if (ImGui::Button("Copy Link", ImVec2(140, 30))) {
            ImGui::SetClipboardText("https://vb-audio.com/Cable/");
            s.addToast("Copied link to clipboard!", pal.secondary, 2.0f);
        }
        ImGui::SameLine();
        if (ImGui::Button("Close", ImVec2(-1, 30))) {
            s.showVirtualCableModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void UiRenderer::renderSoundEditModal(AppState& s, HWND hwnd) {
    if (s.editingSoundId.empty()) return;
    SoundItem* item = s.findSoundById(s.editingSoundId);
    if (!item) { s.editingSoundId.clear(); return; }
    const ThemePalette& pal = s.vfx.getCurrentPalette();

    if (!ImGui::IsPopupOpen("Edit Sound")) {
        ImGui::OpenPopup("Edit Sound");
    }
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
        dl->AddRect(tp, ImVec2(tp.x + thumbSz, tp.y + thumbSz), U32(GetSoundTagColor(item->colorTag), 0.7f), 10.f, 0, 1.4f);
        ImGui::Dummy(ImVec2(thumbSz, thumbSz));

        ImGui::SameLine(0, 14);
        ImGui::BeginGroup();
        ImGui::TextDisabled("Cover Image (PNG / JPG / BMP / GIF)");
        if (drawGlowButton("pickImg", "Choose Image...", ImVec2(150, 30), pal.primary, true)) {
            std::string chosen;
            if (s.openPickImageDialog(hwnd, chosen)) s.setSoundImage(item->id, chosen);
        }
        ImGui::SameLine(0, 6);
        if (!item->imagePath.empty() && ImGui::Button("Clear", ImVec2(72, 30))) s.setSoundImage(item->id, "");
        ImGui::EndGroup();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::InputText("Title", m_soundTitleBuf, sizeof(m_soundTitleBuf))) {
            item->title = m_soundTitleBuf;
            s.dirtySave = true; s.saveCooldown = 0.5f;
        }
        float vp = item->customVolume * 100.f;
        if (ImGui::SliderFloat("Volume", &vp, 10.f, 200.f, "%.0f%%")) {
            item->customVolume = vp / 100.f;
            s.dirtySave = true; s.saveCooldown = 0.5f;
        }
        ImGui::Text("Color:");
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
            ImGui::TextColored(ImVec4(1.f, 0.85f, 0.15f, 1.f), "Press any key...");
            for (int vk = 0x30; vk <= 0x87; ++vk) {
                if (GetAsyncKeyState(vk) & 0x8000) {
                    item->hotkeyVk = vk;
                    s.awaitingHotkeyCapture = false;
                    s.dirtySave = true; s.saveCooldown = 0.4f;
                    break;
                }
            }
            if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) s.awaitingHotkeyCapture = false;
        } else {
            if (ImGui::Button("Bind Key", ImVec2(100, 28))) s.awaitingHotkeyCapture = true;
            ImGui::SameLine();
            if (ImGui::Button("Clear Key", ImVec2(100, 28))) { item->hotkeyVk = 0; s.dirtySave = true; s.saveCooldown = 0.4f; }
        }
        ImGui::Spacing();
        if (drawGlowButton("editDone", "Done", ImVec2(-1, 32), pal.primary, true)) {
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
            if (ImGui::Button("Cancel", ImVec2(110, 0))) {
                s.showNewPlaylistPopup = false;
                ImGui::CloseCurrentPopup();
            }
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
            if (ImGui::Button("Cancel", ImVec2(110, 0))) {
                s.showRenamePlaylistPopup = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }
}

void UiRenderer::renderToasts(AppState& s, float width, float height) {
    auto& toasts = s.getToasts();
    if (toasts.empty()) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    float y = height - 114.f;
    float maxToastW = std::min(width - 40.f, 440.f);
    for (int i = static_cast<int>(toasts.size()) - 1; i >= 0; --i) {
        const auto& t = toasts[i];
        float alpha = std::clamp(t.life / 0.45f, 0.f, 1.f);
        ImVec2 tsz = m_fontBold->CalcTextSizeA(14.f, maxToastW - 28.f, 0.f, t.text.c_str());
        float bw = std::min(maxToastW, tsz.x + 28.f);
        float bh = tsz.y + 18.f;
        ImVec2 b0(width - bw - 18.f, y - bh);
        ImVec2 b1(width - 18.f, y);
        dl->AddRectFilled(b0, b1, IM_COL32(10, 12, 24, static_cast<int>(alpha * 235)), 10.f);
        dl->AddRectFilled(b0, ImVec2(b0.x + 4.f, b1.y), U32(t.color, alpha), 10.f);
        dl->AddRect(b0, b1, U32(t.color, alpha * 0.65f), 10.f, 0, 1.0f);
        dl->AddText(m_fontBold, 14.f, ImVec2(b0.x + 14.f, b0.y + 9.f),
                    IM_COL32(255, 255, 255, static_cast<int>(alpha * 255)), t.text.c_str(), nullptr, maxToastW - 28.f);
        y -= (bh + 8.f);
    }
}

void UiRenderer::renderDragOverlay(AppState& s, float width, float height) {
    if (!s.dragOverlayActive) return;
    const ThemePalette& pal = s.vfx.getCurrentPalette();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(width, height), U32(pal.primary, 0.12f));
    dl->AddRect(ImVec2(14, 14), ImVec2(width - 14, height - 14), U32(pal.primary, 0.9f), 18.f, 0, 4.f);
    const char* msg = "DROP AUDIO FILES OR FOLDERS";
    ImVec2 sz = m_fontTitle->CalcTextSizeA(28.f, FLT_MAX, 0.f, msg);
    dl->AddText(m_fontTitle, 28.f, ImVec2((width - sz.x) * 0.5f, (height - sz.y) * 0.5f),
                IM_COL32(255, 255, 255, 255), msg);
}

} // namespace bd
