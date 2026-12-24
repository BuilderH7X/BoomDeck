#pragma once

#include <string>

namespace bd {

// Extracts embedded cover art (ID3v2 APIC for MP3, PICTURE block for FLAC, `covr` atom for M4A/MP4)
// into `coversDir` and returns the saved image file path (empty if none found).
std::string ExtractEmbeddedCoverArt(const std::string& audioPath,
                                    const std::string& coversDir,
                                    const std::string& soundId);

} // namespace bd
