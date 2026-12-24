#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <algorithm>

namespace bd {

// Lightweight pure-C++20 Arabic contextual shaper + BiDi visual reorderer.
// Converts logical UTF-8 containing Arabic into Presentation Forms A/B in visual LTR order
// so Dear ImGui renders connected, properly ordered Arabic & mixed Arabic+English text!

inline std::vector<uint32_t> Utf8ToCodepoints(const std::string& s) {
    std::vector<uint32_t> out;
    out.reserve(s.size());
    size_t i = 0;
    const size_t n = s.size();
    while (i < n) {
        uint8_t c = static_cast<uint8_t>(s[i]);
        if (c < 0x80) {
            out.push_back(c);
            i += 1;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < n) {
            uint32_t cp = ((c & 0x1F) << 6) | (static_cast<uint8_t>(s[i + 1]) & 0x3F);
            out.push_back(cp);
            i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < n) {
            uint32_t cp = ((c & 0x0F) << 12) |
                          ((static_cast<uint8_t>(s[i + 1]) & 0x3F) << 6) |
                          (static_cast<uint8_t>(s[i + 2]) & 0x3F);
            out.push_back(cp);
            i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < n) {
            uint32_t cp = ((c & 0x07) << 18) |
                          ((static_cast<uint8_t>(s[i + 1]) & 0x3F) << 12) |
                          ((static_cast<uint8_t>(s[i + 2]) & 0x3F) << 6) |
                          (static_cast<uint8_t>(s[i + 3]) & 0x3F);
            out.push_back(cp);
            i += 4;
        } else {
            ++i;
        }
    }
    return out;
}

inline void AppendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

inline bool IsArabicChar(uint32_t cp) {
    return (cp >= 0x0600 && cp <= 0x06FF) ||
           (cp >= 0x0750 && cp <= 0x077F) ||
           (cp >= 0xFB50 && cp <= 0xFDFF) ||
           (cp >= 0xFE70 && cp <= 0xFEFF);
}

inline bool IsArabicTashkeel(uint32_t cp) {
    return (cp >= 0x064B && cp <= 0x065F) || cp == 0x0670 || cp == 0x0640;
}

struct ArabicForms {
    uint32_t base;
    uint32_t isolated;
    uint32_t finalF;
    uint32_t initialF; // 0 if non-left-joining
    uint32_t medialF;  // 0 if non-left-joining
};

inline const ArabicForms* FindArabicForms(uint32_t cp) {
    static const ArabicForms kTable[] = {
        {0x0621, 0xFE80, 0xFE80, 0,      0     }, // Hamza
        {0x0622, 0xFE81, 0xFE82, 0,      0     }, // Alef Madda
        {0x0623, 0xFE83, 0xFE84, 0,      0     }, // Alef Hamza Above
        {0x0624, 0xFE85, 0xFE86, 0,      0     }, // Waw Hamza
        {0x0625, 0xFE87, 0xFE88, 0,      0     }, // Alef Hamza Below
        {0x0626, 0xFE89, 0xFE8A, 0xFE8B, 0xFE8C}, // Yeh Hamza
        {0x0627, 0xFE8D, 0xFE8E, 0,      0     }, // Alef
        {0x0628, 0xFE8F, 0xFE90, 0xFE91, 0xFE92}, // Beh
        {0x0629, 0xFE93, 0xFE94, 0,      0     }, // Teh Marbuta
        {0x062A, 0xFE95, 0xFE96, 0xFE97, 0xFE98}, // Teh
        {0x062B, 0xFE99, 0xFE9A, 0xFE9B, 0xFE9C}, // Theh
        {0x062C, 0xFE9D, 0xFE9E, 0xFE9F, 0xFEA0}, // Jeem
        {0x062D, 0xFEA1, 0xFEA2, 0xFEA3, 0xFEA4}, // Hah
        {0x062E, 0xFEA5, 0xFEA6, 0xFEA7, 0xFEA8}, // Khah
        {0x062F, 0xFEA9, 0xFEAA, 0,      0     }, // Dal
        {0x0630, 0xFEAB, 0xFEAC, 0,      0     }, // Thal
        {0x0631, 0xFEAD, 0xFEAE, 0,      0     }, // Reh
        {0x0632, 0xFEAF, 0xFEB0, 0,      0     }, // Zain
        {0x0633, 0xFEB1, 0xFEB2, 0xFEB3, 0xFEB4}, // Seen
        {0x0634, 0xFEB5, 0xFEB6, 0xFEB7, 0xFEB8}, // Sheen
        {0x0635, 0xFEB9, 0xFEBA, 0xFEBB, 0xFEBC}, // Sad
        {0x0636, 0xFEBD, 0xFEBE, 0xFEBF, 0xFEC0}, // Dad
        {0x0637, 0xFEC1, 0xFEC2, 0xFEC3, 0xFEC4}, // Tah
        {0x0638, 0xFEC5, 0xFEC6, 0xFEC7, 0xFEC8}, // Zah
        {0x0639, 0xFEC9, 0xFECA, 0xFECB, 0xFECC}, // Ain
        {0x063A, 0xFECD, 0xFECE, 0xFECF, 0xFED0}, // Ghain
        {0x0641, 0xFED1, 0xFED2, 0xFED3, 0xFED4}, // Feh
        {0x0642, 0xFED5, 0xFED6, 0xFED7, 0xFED8}, // Qaf
        {0x0643, 0xFED9, 0xFEDA, 0xFEDB, 0xFEDC}, // Kaf
        {0x0644, 0xFEDD, 0xFEDE, 0xFEDF, 0xFEE0}, // Lam
        {0x0645, 0xFEE1, 0xFEE2, 0xFEE3, 0xFEE4}, // Meem
        {0x0646, 0xFEE5, 0xFEE6, 0xFEE7, 0xFEE8}, // Noon
        {0x0647, 0xFEE9, 0xFEEA, 0xFEEB, 0xFEEC}, // Heh
        {0x0648, 0xFEED, 0xFEEE, 0,      0     }, // Waw
        {0x0649, 0xFEEF, 0xFEF0, 0,      0     }, // Alef Maksura
        {0x064A, 0xFEF1, 0xFEF2, 0xFEF3, 0xFEF4}, // Yeh
        // Persian/Urdu extras
        {0x067E, 0xFB56, 0xFB57, 0xFB58, 0xFB59}, // Peh
        {0x0686, 0xFB7A, 0xFB7B, 0xFB7C, 0xFB7D}, // Tcheh
        {0x0698, 0xFB8A, 0xFB8B, 0,      0     }, // Jeh
        {0x06AF, 0xFB92, 0xFB93, 0xFB94, 0xFB95}, // Gaf
        {0x06A9, 0xFB8E, 0xFB8F, 0xFB90, 0xFB91}, // Keheh
        {0x06CC, 0xFBFC, 0xFBFD, 0xFBFE, 0xFBFF}, // Farsi Yeh
    };
    for (const auto& f : kTable) {
        if (f.base == cp) return &f;
    }
    return nullptr;
}

inline uint32_t LamAlefLigature(uint32_t alef, bool prevJoins) {
    switch (alef) {
        case 0x0622: return prevJoins ? 0xFEF6 : 0xFEF5;
        case 0x0623: return prevJoins ? 0xFEF8 : 0xFEF7;
        case 0x0625: return prevJoins ? 0xFEFA : 0xFEF9;
        case 0x0627: return prevJoins ? 0xFEFC : 0xFEFB;
        default: return 0;
    }
}

inline bool CanJoinNext(uint32_t cp) {
    const auto* f = FindArabicForms(cp);
    return f && f->initialF != 0;
}

inline bool CanJoinPrev(uint32_t cp) {
    return FindArabicForms(cp) != nullptr;
}

inline uint32_t MirrorBracket(uint32_t cp) {
    switch (cp) {
        case '(': return ')'; case ')': return '(';
        case '[': return ']'; case ']': return '[';
        case '{': return '}'; case '}': return '{';
        default: return cp;
    }
}

inline std::string ShapeArabicForImGui(const std::string& input) {
    if (input.empty()) return input;
    auto cps = Utf8ToCodepoints(input);

    // Fast path: if no Arabic codepoints exist, return input unchanged!
    bool hasArabic = false;
    for (uint32_t cp : cps) {
        if (cp >= 0x0600 && cp <= 0x06FF) { hasArabic = true; break; }
    }
    if (!hasArabic) return input;

    // Step 1: Contextual shaping + Lam-Alef ligatures
    std::vector<uint32_t> shaped;
    shaped.reserve(cps.size());
    const size_t n = cps.size();

    auto prevBase = [&](size_t idx) -> uint32_t {
        if (idx == 0) return 0;
        for (size_t j = idx; j > 0; --j) {
            if (!IsArabicTashkeel(cps[j - 1])) return cps[j - 1];
        }
        return 0;
    };
    auto nextBase = [&](size_t idx) -> uint32_t {
        for (size_t j = idx + 1; j < n; ++j) {
            if (!IsArabicTashkeel(cps[j])) return cps[j];
        }
        return 0;
    };

    for (size_t i = 0; i < n; ++i) {
        uint32_t cp = cps[i];
        if (cp == 0x0640) continue; // skip tatweel
        if (IsArabicTashkeel(cp)) continue; // keep clean without misaligned combining marks

        const auto* forms = FindArabicForms(cp);
        if (!forms) {
            shaped.push_back(cp);
            continue;
        }

        uint32_t pCp = prevBase(i);
        uint32_t nCp = nextBase(i);
        bool joinPrev = CanJoinNext(pCp);

        // Handle Lam-Alef ligatures
        if (cp == 0x0644) {
            uint32_t lig = LamAlefLigature(nCp, joinPrev);
            if (lig != 0) {
                shaped.push_back(lig);
                // skip next base alef
                while (i + 1 < n && IsArabicTashkeel(cps[i + 1])) ++i;
                if (i + 1 < n) ++i;
                continue;
            }
        }

        bool joinNext = CanJoinPrev(nCp) && forms->initialF != 0;
        if (joinPrev && joinNext)      shaped.push_back(forms->medialF);
        else if (joinPrev)             shaped.push_back(forms->finalF);
        else if (joinNext)             shaped.push_back(forms->initialF);
        else                           shaped.push_back(forms->isolated);
    }

    // Step 2: BiDi visual reordering — reverse RTL runs (keeping LTR words/numbers intact!)
    // Split into runs of RTL (Arabic + shared spaces/punct between Arabic) vs LTR
    auto isRtl = [](uint32_t cp) { return IsArabicChar(cp); };
    auto isStrongLtr = [](uint32_t cp) {
        return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') || (cp >= '0' && cp <= '9');
    };

    // Reverse every contiguous RTL segment (including Arabic-connected spaces/commas)
    size_t i = 0;
    const size_t sn = shaped.size();
    while (i < sn) {
        if (!isRtl(shaped[i])) {
            ++i;
            continue;
        }
        size_t start = i;
        size_t lastRtl = i;
        while (i < sn && !isStrongLtr(shaped[i])) {
            if (isRtl(shaped[i])) lastRtl = i;
            ++i;
        }
        size_t end = lastRtl + 1;
        std::reverse(shaped.begin() + start, shaped.begin() + end);
        for (size_t k = start; k < end; ++k) shaped[k] = MirrorBracket(shaped[k]);
        i = end;
    }

    std::string out;
    out.reserve(input.size() + 16);
    for (uint32_t cp : shaped) AppendUtf8(out, cp);
    return out;
}

} // namespace bd
