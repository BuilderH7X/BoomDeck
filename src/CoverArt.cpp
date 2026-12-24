#include "CoverArt.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <vector>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <cctype>

namespace fs = std::filesystem;

namespace bd {

static std::wstring CoverUtf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring out(sz > 0 ? sz - 1 : 0, L'\0');
    if (sz > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), sz);
    return out;
}

static std::string CoverWideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int sz = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(sz > 0 ? sz - 1 : 0, '\0');
    if (sz > 1) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, out.data(), sz, nullptr, nullptr);
    return out;
}

static uint32_t ReadBE32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

static uint32_t ReadSynchsafe(const uint8_t* p) {
    return (uint32_t(p[0] & 0x7F) << 21) | (uint32_t(p[1] & 0x7F) << 14) |
           (uint32_t(p[2] & 0x7F) << 7)  | uint32_t(p[3] & 0x7F);
}

static const char* DetectImageExt(const uint8_t* data, size_t len) {
    if (len >= 8 && data[0] == 0x89 && data[1] == 'P' && data[2] == 'N' && data[3] == 'G') return ".png";
    if (len >= 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF) return ".jpg";
    if (len >= 3 && data[0] == 'G' && data[1] == 'I' && data[2] == 'F') return ".gif";
    if (len >= 2 && data[0] == 'B' && data[1] == 'M') return ".bmp";
    return nullptr;
}

static std::string SaveCoverBytes(const uint8_t* data, size_t len,
                                  const std::string& coversDir, const std::string& soundId) {
    const char* ext = DetectImageExt(data, len);
    if (!ext || len < 64) return {};

    std::error_code ec;
    fs::path dir(CoverUtf8ToWide(coversDir));
    fs::create_directories(dir, ec);
    fs::path outPath = dir / CoverUtf8ToWide(soundId + ext);

    std::ofstream out(outPath, std::ios::binary);
    if (!out) return {};
    out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(len));
    out.close();
    return CoverWideToUtf8(fs::absolute(outPath, ec).wstring());
}

// Parse MP3 ID3v2.3 / ID3v2.4 APIC frame
static std::string TryExtractMp3Id3(const std::vector<uint8_t>& buf,
                                    const std::string& coversDir, const std::string& soundId) {
    if (buf.size() < 10 || buf[0] != 'I' || buf[1] != 'D' || buf[2] != '3') return {};
    uint8_t verMajor = buf[3];
    if (verMajor < 3 || verMajor > 4) return {};
    uint32_t tagSize = ReadSynchsafe(&buf[6]);
    size_t limit = std::min(buf.size(), size_t(10) + tagSize);

    size_t pos = 10;
    // Skip extended header if present
    if (buf[5] & 0x40 && pos + 4 <= limit) {
        uint32_t extSz = (verMajor == 4) ? ReadSynchsafe(&buf[pos]) : ReadBE32(&buf[pos]);
        pos += (verMajor == 4) ? extSz : (extSz + 4);
    }

    while (pos + 10 <= limit) {
        if (buf[pos] == 0) break;
        const char* id = reinterpret_cast<const char*>(&buf[pos]);
        uint32_t fsz = (verMajor == 4) ? ReadSynchsafe(&buf[pos + 4]) : ReadBE32(&buf[pos + 4]);
        if (fsz == 0 || pos + 10 + fsz > limit) break;

        if (std::memcmp(id, "APIC", 4) == 0 && fsz > 16) {
            const uint8_t* f = &buf[pos + 10];
            uint8_t enc = f[0];
            size_t off = 1;
            // Skip MIME string (null-terminated ASCII)
            while (off < fsz && f[off] != 0) ++off;
            if (off + 2 >= fsz) { pos += 10 + fsz; continue; }
            ++off; // null
            ++off; // picture type byte
            // Skip description string based on text encoding
            if (enc == 0 || enc == 3) {
                while (off < fsz && f[off] != 0) ++off;
                if (off < fsz) ++off;
            } else {
                // UTF-16: skip until double-null
                while (off + 1 < fsz && !(f[off] == 0 && f[off + 1] == 0)) off += 2;
                if (off + 1 < fsz) off += 2;
            }
            if (off < fsz) {
                std::string saved = SaveCoverBytes(f + off, fsz - off, coversDir, soundId);
                if (!saved.empty()) return saved;
            }
        }
        pos += 10 + fsz;
    }
    return {};
}

// Parse FLAC METADATA_BLOCK_PICTURE (type 6)
static std::string TryExtractFlac(const std::vector<uint8_t>& buf,
                                  const std::string& coversDir, const std::string& soundId) {
    if (buf.size() < 8 || std::memcmp(buf.data(), "fLaC", 4) != 0) return {};
    size_t pos = 4;
    while (pos + 4 <= buf.size()) {
        uint8_t header = buf[pos];
        bool isLast = (header & 0x80) != 0;
        uint8_t type = header & 0x7F;
        uint32_t len = (uint32_t(buf[pos + 1]) << 16) | (uint32_t(buf[pos + 2]) << 8) | uint32_t(buf[pos + 3]);
        pos += 4;
        if (pos + len > buf.size()) break;
        if (type == 6 && len > 32) {
            const uint8_t* p = &buf[pos];
            size_t o = 4; // picture type
            uint32_t mimeLen = ReadBE32(p + o); o += 4 + mimeLen;
            if (o + 4 <= len) {
                uint32_t descLen = ReadBE32(p + o); o += 4 + descLen + 16; // skip w,h,depth,colors
                if (o + 4 <= len) {
                    uint32_t imgLen = ReadBE32(p + o); o += 4;
                    if (o + imgLen <= len) {
                        std::string saved = SaveCoverBytes(p + o, imgLen, coversDir, soundId);
                        if (!saved.empty()) return saved;
                    }
                }
            }
        }
        pos += len;
        if (isLast) break;
    }
    return {};
}

// Parse MP4 / M4A `covr` atom inside metadata
static std::string TryExtractMp4Covr(const std::vector<uint8_t>& buf,
                                     const std::string& coversDir, const std::string& soundId) {
    // Search for `covr` atom followed by `data` atom (robust & fast!)
    if (buf.size() < 32) return {};
    for (size_t i = 4; i + 20 < buf.size(); ++i) {
        if (buf[i] == 'c' && buf[i + 1] == 'o' && buf[i + 2] == 'v' && buf[i + 3] == 'r') {
            uint32_t covrSize = ReadBE32(&buf[i - 4]);
            if (covrSize < 24 || (i - 4) + covrSize > buf.size()) continue;
            size_t dataAtom = i + 4;
            if (dataAtom + 16 <= buf.size() &&
                buf[dataAtom + 4] == 'd' && buf[dataAtom + 5] == 'a' &&
                buf[dataAtom + 6] == 't' && buf[dataAtom + 7] == 'a') {
                uint32_t dataSize = ReadBE32(&buf[dataAtom]);
                if (dataSize > 16 && dataAtom + dataSize <= buf.size()) {
                    std::string saved = SaveCoverBytes(&buf[dataAtom + 16], dataSize - 16, coversDir, soundId);
                    if (!saved.empty()) return saved;
                }
            }
        }
    }
    return {};
}

std::string ExtractEmbeddedCoverArt(const std::string& audioPath,
                                    const std::string& coversDir,
                                    const std::string& soundId) {
    fs::path p(CoverUtf8ToWide(audioPath));
    std::error_code ec;
    if (!fs::exists(p, ec)) return {};

    // Read up to first 6 MB (covers 99.9% of ID3v2 / FLAC / M4A embedded art cleanly)
    auto fsize = fs::file_size(p, ec);
    if (ec || fsize < 32) return {};
    size_t toRead = static_cast<size_t>(std::min<uintmax_t>(fsize, 6ULL * 1024 * 1024));

    std::ifstream in(p, std::ios::binary);
    if (!in) return {};
    std::vector<uint8_t> buf(toRead);
    in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(toRead));
    buf.resize(static_cast<size_t>(in.gcount()));

    std::string ext = CoverWideToUtf8(p.extension().wstring());
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });

    if (ext == ".mp3") return TryExtractMp3Id3(buf, coversDir, soundId);
    if (ext == ".flac") return TryExtractFlac(buf, coversDir, soundId);
    if (ext == ".m4a" || ext == ".mp4" || ext == ".mov" || ext == ".aac") return TryExtractMp4Covr(buf, coversDir, soundId);
    return {};
}

} // namespace bd
