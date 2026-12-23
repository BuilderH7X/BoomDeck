#pragma once

#include <d3d11.h>
#include <string>
#include <unordered_map>

namespace bd {

struct CachedImage {
    ID3D11ShaderResourceView* srv = nullptr;
    int width = 0;
    int height = 0;
    bool failed = false;
};

class ImageCache {
public:
    void initialize(ID3D11Device* device);
    void shutdown();

    // Returns cached texture info (loads on first request). Returns nullptr if invalid/failed.
    const CachedImage* get(const std::string& path);

    // Reload a specific path (useful if user replaces the image file)
    void invalidate(const std::string& path);

    // Helper: object-fit: cover UV coordinates so images never stretch!
    static void computeCoverUV(int imgW, int imgH, float boxW, float boxH,
                               float& u0, float& v0, float& u1, float& v1);

private:
    ID3D11Device* m_device = nullptr;
    std::unordered_map<std::string, CachedImage> m_cache;
};

} // namespace bd
