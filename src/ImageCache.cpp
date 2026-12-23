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

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(w);
    desc.Height = static_cast<UINT>(h);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initData{};
    initData.pSysMem = pixels;
    initData.SysMemPitch = static_cast<UINT>(w * 4);

    ID3D11Texture2D* tex = nullptr;
    HRESULT hr = m_device->CreateTexture2D(&desc, &initData, &tex);
    stbi_image_free(pixels);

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
    entry.width = w;
    entry.height = h;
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
