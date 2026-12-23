#pragma once

#include "Types.h"
#include <d3d11.h>
#include <vector>
#include <string>

struct ImDrawList;

namespace bd {

struct Particle {
    float x, y;
    float vx, vy;
    float size;
    float life;
    float maxLife;
    Color4 color;
    bool additive;
    bool ambient;
};

struct Shockwave {
    float x, y;
    float radius;
    float maxRadius;
    float thickness;
    float life;
    float maxLife;
    Color4 color;
};

struct FloatingPopup {
    float x, y;
    float vy;
    float life;
    float maxLife;
    float scale;
    std::string text;
    Color4 color;
};

class VfxRenderer {
public:
    VfxRenderer() = default;
    ~VfxRenderer();

    bool initialize(ID3D11Device* device, ID3D11DeviceContext* context);
    void shutdown();

    void update(float dt, float width, float height, const ThemePalette& targetTheme,
                float bassEnergy, float midEnergy, float highEnergy, float beatPunch,
                float memeIntensity, float vfxIntensity, bool shakeEnabled = true);

    // Renders the fullscreen GPU-accelerated reactive HLSL shader
    void renderBackgroundShader(ID3D11DeviceContext* context, float width, float height);

    // Renders ambient particles & shockwaves behind UI panels
    void renderBackParticles(ImDrawList* dl);

    // Renders burst sparks, ripples & floating text popups over UI
    void renderFrontVfx(ImDrawList* dl);

    // Spawn helpers
    void spawnClickRipple(float x, float y, const Color4& color);
    void spawnPadBurst(float x, float y, const Color4& color, int count = 26, float power = 1.0f);
    void spawnShockwave(float x, float y, float maxRadius, const Color4& color, float thickness = 4.0f);
    void spawnMemeFlash(float strength = 1.0f);
    void spawnFloatingText(float x, float y, const std::string& text, const Color4& color, float scale = 1.0f);

    float getShakeX() const { return m_shakeX; }
    float getShakeY() const { return m_shakeY; }
    const ThemePalette& getCurrentPalette() const { return m_curTheme; }
    float getTime() const { return m_time; }
    float getFlash() const { return m_memeFlash; }

private:
    struct ShaderConstants {
        float resolution[2];
        float time;
        float bass;
        float mid;
        float high;
        float beatPunch;
        float memeIntensity;
        float vfxIntensity;
        float flash;
        float shake[2];
        float bgDeep[4];
        float bgMid[4];
        float primary[4];
        float secondary[4];
        float accent[4];
    };

    ID3D11VertexShader* m_vs = nullptr;
    ID3D11PixelShader*  m_ps = nullptr;
    ID3D11Buffer*       m_cb = nullptr;

    ThemePalette m_curTheme = GetThemePalette(ThemeId::CyberNeon);
    float m_time = 0.f;
    float m_bass = 0.f;
    float m_mid = 0.f;
    float m_high = 0.f;
    float m_beatPunch = 0.f;
    float m_memeIntensity = 0.f;
    float m_vfxIntensity = 1.0f;
    float m_memeFlash = 0.f;
    float m_shakeX = 0.f;
    float m_shakeY = 0.f;
    float m_width = 1280.f;
    float m_height = 720.f;

    std::vector<Particle> m_particles;
    std::vector<Shockwave> m_shockwaves;
    std::vector<FloatingPopup> m_popups;
    bool m_ambientSeeded = false;
    uint32_t m_rngState = 0x1337BEEF;
    float m_rand01();
    float m_randRange(float a, float b);
};

} // namespace bd
