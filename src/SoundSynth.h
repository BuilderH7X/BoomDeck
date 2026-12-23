#pragma once

#include <string>
#include <vector>

namespace bd {

// Generates a fun starter pack of synthesized meme WAV files if the folder is empty.
std::vector<std::string> EnsureStarterSounds(const std::string& soundsDir);

} // namespace bd
