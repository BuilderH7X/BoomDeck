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
    ImFont* m_fontBig = nullptr;
    ImFont* m_fontSmall = nullptr;
    ImFont* m_fontMono = nullptr;

    AppTab m_activeTab = AppTab::Soundboard;
    AppTab m_prevTab = AppTab::Soundboard;
    float m_tabTrans = 1.0f;       // 0 -> 1 smooth fade + slide-in on tab switch
    float m_navPillY = 0.0f;       // animated gliding active indicator in left rail
    bool  m_navPillInit = false;
    bool m_confirmResetStats = false;

    void applyImGuiColors(const ThemePalette& p);

    void renderLeftRail(AppState& s, HWND hwnd, float width, float height);
    void renderHeader(AppState& s, float width);
    void renderSoundboardView(AppState& s, HWND hwnd, float width, float height);
    void renderFxView(AppState& s, float width, float height);
    void renderStatsView(AppState& s, float width, float height);
    void renderSettingsView(AppState& s, float width, float height);
    void renderBottomBar(AppState& s, float width);

    void renderHeroVisualizer(AppState& s, float width);
    void renderWaveformBar(AppState& s, float width);
    void renderSoundGrid(AppState& s, HWND hwnd, float availH);
    void renderSoundList(AppState& s, HWND hwnd, float availH);

    void renderVirtualCableModal(AppState& s);
    void renderUpdateModal(AppState& s);
    void renderSoundEditModal(AppState& s, HWND hwnd);
    void renderPlaylistPopups(AppState& s);
    void renderToasts(AppState& s, float width, float height);
    void renderDragOverlay(AppState& s, float width, float height);

    // Sleek minimal custom widgets
    bool drawNavItem(const char* id, const char* label, const Color4& accent, bool active, bool dot = false);
    bool drawPillButton(const char* id, const char* label, const ImVec2& size,
                        const Color4& accent, bool active = false, float pulse = 0.f, bool subtle = false);
    void drawThinSlider(const char* id, float* val, float vmin, float vmax,
                        const Color4& accent, float width, float height = 22.f);
    void drawThinMeter(float level, const Color4& colA, const Color4& colB, float width, float height = 3.f);

    char m_playlistNameBuf[64]{};
    char m_soundTitleBuf[128]{};
    char m_customPresetNameBuf[64]{};
    bool m_isDraggingSeek = false;
    float m_dragSeekFrac = 0.f;
};

} // namespace bd
