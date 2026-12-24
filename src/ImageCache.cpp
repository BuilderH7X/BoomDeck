#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include "ImageCache.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <vector>

namespace fs = std::filesystem;

namespace bd {

static std::wstring ImgUtf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring out(sz > 0 ? sz - 1 : 0, L'\0');
    if (sz > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), sz);
    return out;
}

void ImageCache::initialize(ID3D11Device* device) {
    m_device = device;
}

void ImageCache::shutdown() {
    for (auto& kv : m_cache) {
        if (kv.second.srv) {
            kv.second.srv->Release();
            kv.second.srv = nullptr;
        }
    }
    m_cache.clear();
    m_device = nullptr;
}

void ImageCache::invalidate(const std::string& path) {
    auto it = m_cache.find(path);
    if (it != m_cache.end()) {
        if (it->second.srv) it->second.srv->Release();
        m_cache.erase(it);
    }
}

const CachedImage* ImageCache::get(const std::string& path) {
    if (path.empty() || !m_device) return nullptr;

    auto it = m_cache.find(path);
    if (it != m_cache.end()) {
        return it->second.failed ? nullptr : &it->second;
    }

    CachedImage entry;
    std::wstring pathW = ImgUtf8ToWide(path);
    FILE* f = _wfopen(pathW.c_str(), L"rb");
    if (!f) {
        entry.failed = true;
        m_cache[path] = entry;
        return nullptr;
    }

    int w = 0, h = 0, comp = 0;
    unsigned char* pixels = stbi_load_from_file(f, &w, &h, &comp, 4);
    fclose(f);
    if (!pixels || w <= 0 || h <= 0) {
        if (pixels) stbi_image_free(pixels);
        entry.failed = true;
        m_cache[path] = entry;
        return nullptr;
    }

    // Downsample oversized cover art to max 512px to keep VRAM/RAM lean
    constexpr int kMaxCoverDim = 512;
    const unsigned char* uploadPtr = pixels;
    int uploadW = w;
    int uploadH = h;
    std::vector<unsigned char> resized;
    if (w > kMaxCoverDim || h > kMaxCoverDim) {
        float scale = static_cast<float>(kMaxCoverDim) / static_cast<float>(std::max(w, h));
        uploadW = std::max(1, static_cast<int>(w * scale));
        uploadH = std::max(1, static_cast<int>(h * scale));
        resized.resize(static_cast<size_t>(uploadW) * uploadH * 4);
        for (int dy = 0; dy < uploadH; ++dy) {
            float sy = (dy + 0.5f) * static_cast<float>(h) / static_cast<float>(uploadH) - 0.5f;
            int y0 = std::clamp(static_cast<int>(sy), 0, h - 1);
            int y1 = std::min(y0 + 1, h - 1);
            float fy = std::clamp(sy - y0, 0.f, 1.f);
            for (int dx = 0; dx < uploadW; ++dx) {
                float sx = (dx + 0.5f) * static_cast<float>(w) / static_cast<float>(uploadW) - 0.5f;
                int x0 = std::clamp(static_cast<int>(sx), 0, w - 1);
                int x1 = std::min(x0 + 1, w - 1);
                float fx = std::clamp(sx - x0, 0.f, 1.f);
                const unsigned char* p00 = pixels + (static_cast<size_t>(y0) * w + x0) * 4;
                const unsigned char* p10 = pixels + (static_cast<size_t>(y0) * w + x1) * 4;
                const unsigned char* p01 = pixels + (static_cast<size_t>(y1) * w + x0) * 4;
                const unsigned char* p11 = pixels + (static_cast<size_t>(y1) * w + x1) * 4;
                unsigned char* dst = resized.data() + (static_cast<size_t>(dy) * uploadW + dx) * 4;
                for (int c = 0; c < 4; ++c) {
                    float top = p00[c] + (p10[c] - p00[c]) * fx;
                    float bot = p01[c] + (p11[c] - p01[c]) * fx;
                    dst[c] = static_cast<unsigned char>(std::clamp(top + (bot - top) * fy + 0.5f, 0.f, 255.f));
                }
            }
        }
        uploadPtr = resized.data();
    }

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(uploadW);
    desc.Height = static_cast<UINT>(uploadH);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initData{};
    initData.pSysMem = uploadPtr;
    initData.SysMemPitch = static_cast<UINT>(uploadW * 4);

    ID3D11Texture2D* tex = nullptr;
    HRESULT hr = m_device->CreateTexture2D(&desc, &initData, &tex);
    stbi_image_free(pixels);
    resized.clear();

    if (FAILED(hr) || !tex) {
        entry.failed = true;
        m_cache[path] = entry;
        return nullptr;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = desc.Format;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = 1;

    ID3D11ShaderResourceView* srv = nullptr;
    hr = m_device->CreateShaderResourceView(tex, &srvDesc, &srv);
    tex->Release();

    if (FAILED(hr) || !srv) {
        entry.failed = true;
        m_cache[path] = entry;
        return nullptr;
    }

    entry.srv = srv;
    entry.width = uploadW;
    entry.height = uploadH;
    entry.failed = false;
    auto [insIt, ok] = m_cache.emplace(path, entry);
    return &insIt->second;
}

void ImageCache::computeCoverUV(int imgW, int imgH, float boxW, float boxH,
                                float& u0, float& v0, float& u1, float& v1) {
    if (imgW <= 0 || imgH <= 0 || boxW <= 0.f || boxH <= 0.f) {
        u0 = 0.f; v0 = 0.f; u1 = 1.f; v1 = 1.f;
        return;
    }
    float imgAspect = static_cast<float>(imgW) / static_cast<float>(imgH);
    float boxAspect = boxW / boxH;
    if (imgAspect > boxAspect) {
        // Image is wider than box: crop left/right
        float vis = boxAspect / imgAspect;
        float pad = (1.f - vis) * 0.5f;
        u0 = pad; u1 = 1.f - pad;
        v0 = 0.f; v1 = 1.f;
    } else {
        // Image is taller than box: crop top/bottom
        float vis = imgAspect / boxAspect;
        float pad = (1.f - vis) * 0.5f;
        u0 = 0.f; u1 = 1.f;
        v0 = pad; v1 = 1.f - pad;
    }
}

} // namespace bd
