#pragma once

#include "AppState.h"
#include "imgui.h"

struct ImFont;
struct HWND__;
typedef HWND__* HWND;

namespace bd {

enum class AppTab : int {
    Soundboard = 0,
    Fx         = 1,
    Stats      = 2,
    Settings   = 3
};

class UiRenderer {
public:
    void setupStyleAndFonts();
    void render(AppState& state, HWND hwnd, float width, float height);
    void setActiveTab(AppTab tab) { m_activeTab = tab; }

private:
    ImFont* m_fontMain = nullptr;
    ImFont* m_fontBold = nullptr;
    ImFont* m_fontTitle = nullptr;
    ImFont* m_fontSmall = nullptr;
    ImFont* m_fontMono = nullptr;

    AppTab m_activeTab = AppTab::Soundboard;
    bool m_confirmResetStats = false;

    void applyImGuiColors(const ThemePalette& p);

    void renderTopBar(AppState& s, float width);
    void renderSidebar(AppState& s, HWND hwnd, float width, float height);
    void renderMainStage(AppState& s, HWND hwnd, float width, float height);
    void renderFxTab(AppState& s, float width, float height);
    void renderStatsTab(AppState& s, float width, float height);
    void renderSettingsTab(AppState& s, float width, float height);
    void renderBottomDock(AppState& s, float width);

    void renderSpectrumHero(AppState& s, float width);
    void renderWaveformSeekBar(AppState& s, float width);
    void renderSoundGrid(AppState& s, HWND hwnd, float availH);
    void renderSoundList(AppState& s, HWND hwnd, float availH);

    void renderVirtualCableModal(AppState& s);
    void renderSoundEditModal(AppState& s, HWND hwnd);
    void renderPlaylistPopups(AppState& s);
    void renderToasts(AppState& s, float width, float height);
    void renderDragOverlay(AppState& s, float width, float height);

    bool drawGlowButton(const char* id, const char* label, const ImVec2& size,
                        const Color4& accent, bool active = false, float pulse = 0.f);
    void drawMiniMeter(float level, float boostDb, bool clip, const Color4& lowCol, const Color4& highCol, float width, float height);

    char m_playlistNameBuf[64]{};
    char m_soundTitleBuf[128]{};
    char m_customPresetNameBuf[64]{};
    bool m_isDraggingSeek = false;
    float m_dragSeekFrac = 0.f;
};

} // namespace bd
