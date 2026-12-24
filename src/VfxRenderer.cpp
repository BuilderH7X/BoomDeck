#include "VfxRenderer.h"
#include "imgui.h"
#include <d3dcompiler.h>
#include <cmath>
#include <algorithm>

namespace bd {

static const char* kVfxShaderSource = R"(
cbuffer VfxCB : register(b0)
{
    float2 uRes;
    float  uTime;
    float  uBass;
    float  uMid;
    float  uHigh;
    float  uBeat;
    float  uMeme;
    float  uVfx;
    float  uFlash;
    float2 uShake;
    float4 uBgDeep;
    float4 uBgMid;
    float4 uPrimary;
    float4 uSecondary;
    float4 uAccent;
};

struct VSOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

VSOut VSMain(uint id : SV_VertexID) {
    VSOut o;
    float2 uv = float2((id << 1) & 2, id & 2);
    o.uv = uv;
    o.pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    return o;
}

float hash21(float2 p) {
    p = frac(p * float2(234.34, 435.345));
    p += dot(p, p + 34.23);
    return frac(p.x * p.y);
}

float noise(float2 p) {
    float2 i = floor(p);
    float2 f = frac(p);
    float2 u = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + float2(1.0, 0.0));
    float c = hash21(i + float2(0.0, 1.0));
    float d = hash21(i + float2(1.0, 1.0));
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

float fbm(float2 p) {
    float v = 0.0;
    float a = 0.5;
    float2x2 rot = float2x2(0.80, 0.60, -0.60, 0.80);
    for (int i = 0; i < 4; ++i) {
        v += a * noise(p);
        p = mul(rot, p) * 2.05;
        a *= 0.5;
    }
    return v;
}

float3 sceneColor(float2 uv, float aspect) {
    float2 p = (uv - 0.5) * float2(aspect, 1.0);
    p += uShake * 0.0025;

    // Subtle bass radial zoom pulse
    float zoom = 1.0 - (uBass * 0.035 + uBeat * 0.025) * uVfx;
    p *= zoom;

    float dist = length(p);
    float t = uTime * (0.28 + uBass * 0.25 + uMeme * 0.45);

    // Multi-layered aurora / nebula flow field
    float2 q = float2(
        fbm(p * 1.45 + float2(t * 0.25, -t * 0.18)),
        fbm(p * 1.45 + float2(-t * 0.22, t * 0.30) + 4.3)
    );
    float neb = fbm(p * 1.85 + q * (1.2 + uBass * 0.9 * uVfx) + float2(0.0, -t * 0.15));

    float3 col = lerp(uBgDeep.rgb, uBgMid.rgb, smoothstep(0.0, 0.9, uv.y));
    float orbGlow = exp(-dist * 1.9) * (0.28 + uBass * 0.55 * uVfx + uBeat * 0.35 * uVfx);

    col += uPrimary.rgb   * pow(saturate(neb), 2.1) * (0.22 + uBass * 0.35 * uVfx);
    col += uSecondary.rgb * pow(saturate(1.0 - neb), 2.6) * (0.18 + uMid * 0.28 * uVfx);
    col += uAccent.rgb    * orbGlow * 0.48;

    // Perspective glowing synthwave horizon grid in lower half
    float horizon = 0.56;
    if (uv.y > horizon && uVfx > 0.05) {
        float y = uv.y - horizon;
        float z = 0.18 / max(y, 0.008);
        float scroll = uTime * (1.1 + uMeme * 2.2) + uBass * 0.35;
        float2 g = float2((uv.x - 0.5) * z * 1.65, z + scroll);
        float2 grid = abs(frac(g - 0.5) - 0.5) / max(fwidth(g), 0.002);
        float lineVal = 1.0 - saturate(min(grid.x, grid.y));
        float fade = smoothstep(0.0, 0.22, y) * exp(-z * 0.14);
        float3 gridCol = lerp(uPrimary.rgb, uAccent.rgb, saturate(uMeme + uBeat * 0.6));
        col += gridCol * lineVal * fade * (0.34 + uBass * 0.45 + uBeat * 0.32) * uVfx;
    }

    // Horizon glow line
    float hGlow = exp(-abs(uv.y - horizon) * (24.0 - uBass * 10.0 * uVfx));
    col += lerp(uPrimary.rgb, uAccent.rgb, 0.5) * hGlow * (0.14 + uBass * 0.35 * uVfx);

    // Expanding beat shockwave ring
    if (uBeat > 0.05 && uVfx > 0.05) {
        float ringR = (1.0 - uBeat) * 1.25 + 0.05;
        float ring = exp(-abs(dist - ringR) * 18.0) * uBeat;
        col += lerp(uPrimary.rgb, uAccent.rgb, uMeme) * ring * 0.55 * uVfx;
    }

    // Meme chaos fiery vignette / overdrive rim
    float vig = smoothstep(0.32, 1.15, dist);
    float memePulse = uMeme * (0.45 + 0.55 * uBass);
    col += float3(1.0, 0.18, 0.06) * vig * memePulse * 0.42 * uVfx;
    col *= (1.0 - vig * (0.42 - memePulse * 0.18));

    // Flash burst on big triggers
    col += lerp(uAccent.rgb, float3(1.0, 0.92, 0.8), 0.35) * uFlash * 0.28 * uVfx;

    return col;
}

float4 PSMain(VSOut i) : SV_TARGET {
    float aspect = uRes.x / max(uRes.y, 1.0);
    float2 uv = i.uv;

    // Chromatic aberration edge shift on Bass Boosted Meme hits!
    float ca = (uMeme * 0.0045 + uBeat * 0.0032 * (0.4 + uBass)) * uVfx;
    float3 col;
    if (ca > 0.0005) {
        float2 dir = uv - 0.5;
        float shift = ca * (0.4 + length(dir) * 1.8);
        col.r = sceneColor(uv + dir * shift, aspect).r;
        col.g = sceneColor(uv, aspect).g;
        col.b = sceneColor(uv - dir * shift, aspect).b;
    } else {
        col = sceneColor(uv, aspect);
    }

    // Subtle dithering grain to eliminate banding
    float grain = (hash21(uv * uRes + frac(uTime) * 100.0) - 0.5) * 0.012;
    col += grain;

    return float4(saturate(col), 1.0);
}
)";

VfxRenderer::~VfxRenderer() {
    shutdown();
}

float VfxRenderer::m_rand01() {
    uint32_t x = m_rngState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    m_rngState = x;
    return static_cast<float>(x & 0xFFFFFF) / static_cast<float>(0x1000000);
}

float VfxRenderer::m_randRange(float a, float b) {
    return a + (b - a) * m_rand01();
}

bool VfxRenderer::initialize(ID3D11Device* device, ID3D11DeviceContext* /*context*/) {
    if (!device) return false;

    ID3DBlob* vsBlob = nullptr;
    ID3DBlob* psBlob = nullptr;
    ID3DBlob* errBlob = nullptr;

    HRESULT hr = D3DCompile(kVfxShaderSource, strlen(kVfxShaderSource), "BoomDeckVfx.hlsl",
                            nullptr, nullptr, "VSMain", "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL1, 0, &vsBlob, &errBlob);
    if (FAILED(hr)) {
        if (errBlob) errBlob->Release();
        return false;
    }
    hr = D3DCompile(kVfxShaderSource, strlen(kVfxShaderSource), "BoomDeckVfx.hlsl",
                    nullptr, nullptr, "PSMain", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL1, 0, &psBlob, &errBlob);
    if (FAILED(hr)) {
        if (vsBlob) vsBlob->Release();
        if (errBlob) errBlob->Release();
        return false;
    }

    device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &m_vs);
    device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_ps);
    vsBlob->Release();
    psBlob->Release();

    D3D11_BUFFER_DESC cbd{};
    cbd.ByteWidth = sizeof(ShaderConstants);
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&cbd, nullptr, &m_cb);

    return m_vs && m_ps && m_cb;
}

void VfxRenderer::shutdown() {
    if (m_cb) { m_cb->Release(); m_cb = nullptr; }
    if (m_ps) { m_ps->Release(); m_ps = nullptr; }
    if (m_vs) { m_vs->Release(); m_vs = nullptr; }
}

void VfxRenderer::update(float dt, float width, float height, const ThemePalette& targetTheme,
                         float bassEnergy, float midEnergy, float highEnergy, float beatPunch,
                         float memeIntensity, float vfxIntensity, bool shakeEnabled) {
    m_width = std::max(1.f, width);
    m_height = std::max(1.f, height);
    m_time += dt;
    m_bass = bassEnergy;
    m_mid = midEnergy;
    m_high = highEnergy;
    m_beatPunch = beatPunch;
    m_memeIntensity = std::clamp(memeIntensity, 0.f, 1.5f);
    m_vfxIntensity = std::clamp(vfxIntensity, 0.f, 1.5f);
    m_memeFlash *= std::exp(-dt * 4.5f);

    // Smooth theme palette interpolation
    float lerpAmt = 1.0f - std::exp(-dt * 5.0f);
    m_curTheme.bgDeep    = Color4::Lerp(m_curTheme.bgDeep, targetTheme.bgDeep, lerpAmt);
    m_curTheme.bgMid     = Color4::Lerp(m_curTheme.bgMid, targetTheme.bgMid, lerpAmt);
    m_curTheme.primary   = Color4::Lerp(m_curTheme.primary, targetTheme.primary, lerpAmt);
    m_curTheme.secondary = Color4::Lerp(m_curTheme.secondary, targetTheme.secondary, lerpAmt);
    m_curTheme.accent    = Color4::Lerp(m_curTheme.accent, targetTheme.accent, lerpAmt);
    m_curTheme.danger    = Color4::Lerp(m_curTheme.danger, targetTheme.danger, lerpAmt);
    m_curTheme.panelBg   = Color4::Lerp(m_curTheme.panelBg, targetTheme.panelBg, lerpAmt);
    m_curTheme.textMain  = Color4::Lerp(m_curTheme.textMain, targetTheme.textMain, lerpAmt);
    m_curTheme.textDim   = Color4::Lerp(m_curTheme.textDim, targetTheme.textDim, lerpAmt);

    // Punchy, restrained impact shake ONLY on button flashes or big beat drops (never continuous!)
    float shakeAmp = 0.f;
    if (shakeEnabled) {
        float flashShake = (m_memeFlash > 0.15f) ? (m_memeFlash * 4.5f) : 0.f;
        float dropShake = (m_beatPunch > 0.72f) ? ((m_beatPunch - 0.72f) * 8.0f) : 0.f;
        shakeAmp = std::min(5.0f, (flashShake + dropShake) * m_vfxIntensity);
    }
    if (shakeAmp > 0.25f) {
        m_shakeX = m_randRange(-shakeAmp, shakeAmp);
        m_shakeY = m_randRange(-shakeAmp, shakeAmp);
    } else {
        m_shakeX = 0.f;
        m_shakeY = 0.f;
    }

    // Seed ambient floating neon particles
    if (!m_ambientSeeded && m_width > 100.f) {
        m_ambientSeeded = true;
        for (int i = 0; i < 48; ++i) {
            Particle p;
            p.x = m_randRange(0.f, m_width);
            p.y = m_randRange(0.f, m_height);
            p.vx = m_randRange(-12.f, 12.f);
            p.vy = m_randRange(-38.f, -12.f);
            p.size = m_randRange(1.5f, 4.2f);
            p.life = m_randRange(0.f, 1.f);
            p.maxLife = 1.f;
            p.ambient = true;
            p.additive = true;
            p.color = (i % 3 == 0) ? m_curTheme.primary : ((i % 3 == 1) ? m_curTheme.secondary : m_curTheme.accent);
            m_particles.push_back(p);
        }
    }

    // Beat burst spawns occasional ambient spark
    if (m_beatPunch > 0.5f && m_vfxIntensity > 0.1f && m_particles.size() < 260) {
        int extra = m_memeIntensity > 0.5f ? 8 : 3;
        for (int i = 0; i < extra; ++i) {
            Particle p;
            p.x = m_randRange(m_width * 0.1f, m_width * 0.9f);
            p.y = m_height + 10.f;
            p.vx = m_randRange(-40.f, 40.f);
            p.vy = m_randRange(-260.f, -120.f) * (0.7f + m_bass);
            p.size = m_randRange(2.0f, 5.0f);
            p.life = p.maxLife = m_randRange(0.8f, 1.8f);
            p.ambient = false;
            p.additive = true;
            p.color = (m_memeIntensity > 0.5f) ? Color4{1.f, m_randRange(0.2f, 0.7f), 0.1f, 1.f} : m_curTheme.accent;
            m_particles.push_back(p);
        }
    }

    // Update particles
    for (size_t i = 0; i < m_particles.size(); ) {
        auto& p = m_particles[i];
        if (p.ambient) {
            float speedBoost = 1.0f + m_bass * 2.8f * m_vfxIntensity;
            p.x += p.vx * dt * speedBoost + std::sin(m_time * 1.4f + i) * 8.f * dt;
            p.y += p.vy * dt * speedBoost;
            if (p.y < -15.f) {
                p.y = m_height + 15.f;
                p.x = m_randRange(0.f, m_width);
                p.color = (i % 3 == 0) ? m_curTheme.primary : ((i % 3 == 1) ? m_curTheme.secondary : m_curTheme.accent);
            }
            if (p.x < -15.f) p.x = m_width + 15.f;
            if (p.x > m_width + 15.f) p.x = -15.f;
            ++i;
        } else {
            p.life -= dt;
            if (p.life <= 0.f) {
                m_particles.erase(m_particles.begin() + i);
                continue;
            }
            p.vx *= std::exp(-dt * 2.2f);
            p.vy += 280.f * dt; // subtle gravity for explosive spark arcs
            p.x += p.vx * dt;
            p.y += p.vy * dt;
            ++i;
        }
    }

    // Update shockwaves
    for (size_t i = 0; i < m_shockwaves.size(); ) {
        auto& s = m_shockwaves[i];
        s.life -= dt;
        if (s.life <= 0.f) {
            m_shockwaves.erase(m_shockwaves.begin() + i);
            continue;
        }
        float prog = 1.0f - (s.life / s.maxLife);
        float ease = 1.0f - std::pow(1.0f - prog, 3.0f);
        s.radius = s.maxRadius * ease;
        ++i;
    }

    // Update floating text popups
    for (size_t i = 0; i < m_popups.size(); ) {
        auto& f = m_popups[i];
        f.life -= dt;
        if (f.life <= 0.f) {
            m_popups.erase(m_popups.begin() + i);
            continue;
        }
        f.y += f.vy * dt;
        f.vy *= std::exp(-dt * 1.8f);
        ++i;
    }
}

void VfxRenderer::renderBackgroundShader(ID3D11DeviceContext* context, float width, float height) {
    if (!context || !m_vs || !m_ps || !m_cb) return;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(context->Map(m_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        auto* cb = static_cast<ShaderConstants*>(mapped.pData);
        cb->resolution[0] = width;
        cb->resolution[1] = height;
        cb->time = m_time;
        cb->bass = m_bass;
        cb->mid = m_mid;
        cb->high = m_high;
        cb->beatPunch = m_beatPunch;
        cb->memeIntensity = m_memeIntensity;
        cb->vfxIntensity = m_vfxIntensity;
        cb->flash = m_memeFlash;
        cb->shake[0] = m_shakeX;
        cb->shake[1] = m_shakeY;
        cb->bgDeep[0] = m_curTheme.bgDeep.r; cb->bgDeep[1] = m_curTheme.bgDeep.g; cb->bgDeep[2] = m_curTheme.bgDeep.b; cb->bgDeep[3] = 1.f;
        cb->bgMid[0]  = m_curTheme.bgMid.r;  cb->bgMid[1]  = m_curTheme.bgMid.g;  cb->bgMid[2]  = m_curTheme.bgMid.b;  cb->bgMid[3]  = 1.f;
        cb->primary[0] = m_curTheme.primary.r; cb->primary[1] = m_curTheme.primary.g; cb->primary[2] = m_curTheme.primary.b; cb->primary[3] = 1.f;
        cb->secondary[0] = m_curTheme.secondary.r; cb->secondary[1] = m_curTheme.secondary.g; cb->secondary[2] = m_curTheme.secondary.b; cb->secondary[3] = 1.f;
        cb->accent[0] = m_curTheme.accent.r; cb->accent[1] = m_curTheme.accent.g; cb->accent[2] = m_curTheme.accent.b; cb->accent[3] = 1.f;
        context->Unmap(m_cb, 0);
    }

    D3D11_VIEWPORT vp{};
    vp.Width = width;
    vp.Height = height;
    vp.MaxDepth = 1.0f;
    context->RSSetViewports(1, &vp);
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(m_vs, nullptr, 0);
    context->PSSetShader(m_ps, nullptr, 0);
    context->PSSetConstantBuffers(0, 1, &m_cb);
    context->Draw(3, 0);
}

static ImU32 ToImU32(const Color4& c, float alphaScale = 1.0f) {
    int r = static_cast<int>(std::clamp(c.r, 0.f, 1.f) * 255.f);
    int g = static_cast<int>(std::clamp(c.g, 0.f, 1.f) * 255.f);
    int b = static_cast<int>(std::clamp(c.b, 0.f, 1.f) * 255.f);
    int a = static_cast<int>(std::clamp(c.a * alphaScale, 0.f, 1.f) * 255.f);
    return IM_COL32(r, g, b, a);
}

void VfxRenderer::renderBackParticles(ImDrawList* dl) {
    if (!dl || m_vfxIntensity <= 0.01f) return;
    for (const auto& p : m_particles) {
        if (!p.ambient) continue;
        float glow = (0.28f + m_bass * 0.45f) * m_vfxIntensity;
        float rad = p.size * (1.0f + m_bass * 0.55f);
        dl->AddCircleFilled(ImVec2(p.x, p.y), rad * 2.5f, ToImU32(p.color, glow * 0.16f), 12);
        dl->AddCircleFilled(ImVec2(p.x, p.y), rad, ToImU32(p.color, glow * 0.72f), 10);
    }
}

void VfxRenderer::renderFrontVfx(ImDrawList* dl) {
    if (!dl || m_vfxIntensity <= 0.01f) return;

    // Expanding shockwaves / click ripples
    for (const auto& s : m_shockwaves) {
        float a = std::clamp(s.life / s.maxLife, 0.f, 1.f);
        float thick = s.thickness * a + 0.5f;
        dl->AddCircle(ImVec2(s.x, s.y), s.radius, ToImU32(s.color, a * 0.78f * m_vfxIntensity), 48, thick);
        dl->AddCircle(ImVec2(s.x, s.y), s.radius * 0.92f, ToImU32(s.color, a * 0.28f * m_vfxIntensity), 48, thick * 0.5f);
    }

    // Burst spark particles
    for (const auto& p : m_particles) {
        if (p.ambient) continue;
        float a = std::clamp(p.life / p.maxLife, 0.f, 1.f);
        float rad = p.size * (0.4f + 0.6f * a);
        dl->AddCircleFilled(ImVec2(p.x, p.y), rad * 2.2f, ToImU32(p.color, a * 0.22f * m_vfxIntensity), 8);
        dl->AddCircleFilled(ImVec2(p.x, p.y), rad, ToImU32(p.color, a * 0.95f * m_vfxIntensity), 8);
    }

    // Floating combo / meme text popups
    ImFont* font = ImGui::GetFont();
    for (const auto& f : m_popups) {
        float a = std::clamp(f.life / f.maxLife, 0.f, 1.f);
        float popScale = f.scale * (0.9f + 0.25f * std::sin((1.f - a) * 3.14159f));
        float fsize = ImGui::GetFontSize() * 1.35f * popScale;
        ImVec2 sz = font->CalcTextSizeA(fsize, FLT_MAX, 0.f, f.text.c_str());
        ImVec2 pos(f.x - sz.x * 0.5f, f.y - sz.y * 0.5f);
        dl->AddText(font, fsize, ImVec2(pos.x + 2, pos.y + 2), IM_COL32(0, 0, 0, static_cast<int>(a * 200)), f.text.c_str());
        dl->AddText(font, fsize, pos, ToImU32(f.color, a), f.text.c_str());
    }
}

void VfxRenderer::spawnClickRipple(float x, float y, const Color4& color) {
    if (m_vfxIntensity <= 0.05f) return;
    spawnShockwave(x, y, 72.f, color, 2.6f);
}

void VfxRenderer::spawnPadBurst(float x, float y, const Color4& color, int count, float power) {
    if (m_vfxIntensity <= 0.05f) return;
    int actual = static_cast<int>(count * std::clamp(m_vfxIntensity, 0.25f, 1.5f));
    for (int i = 0; i < actual && m_particles.size() < 420; ++i) {
        float ang = m_randRange(0.f, 6.28318f);
        float spd = m_randRange(90.f, 340.f) * power;
        Particle p;
        p.x = x;
        p.y = y;
        p.vx = std::cos(ang) * spd;
        p.vy = std::sin(ang) * spd - 60.f;
        p.size = m_randRange(2.0f, 5.2f);
        p.life = p.maxLife = m_randRange(0.35f, 0.85f);
        p.ambient = false;
        p.additive = true;
        p.color = (i % 4 == 0) ? Color4{1.f, 1.f, 1.f, 1.f} : color;
        m_particles.push_back(p);
    }
    spawnShockwave(x, y, 130.f * power, color, 4.0f);
}

void VfxRenderer::spawnShockwave(float x, float y, float maxRadius, const Color4& color, float thickness) {
    if (m_vfxIntensity <= 0.05f) return;
    Shockwave s;
    s.x = x;
    s.y = y;
    s.radius = 8.f;
    s.maxRadius = maxRadius;
    s.thickness = thickness;
    s.life = s.maxLife = 0.55f;
    s.color = color;
    m_shockwaves.push_back(s);
}

void VfxRenderer::spawnMemeFlash(float strength) {
    m_memeFlash = std::min(1.5f, m_memeFlash + strength);
}

void VfxRenderer::spawnFloatingText(float x, float y, const std::string& text, const Color4& color, float scale) {
    FloatingPopup fp;
    fp.x = x;
    fp.y = y;
    fp.vy = -85.f;
    fp.life = fp.maxLife = 1.15f;
    fp.scale = scale;
    fp.text = text;
    fp.color = color;
    m_popups.push_back(std::move(fp));
}

} // namespace bd
