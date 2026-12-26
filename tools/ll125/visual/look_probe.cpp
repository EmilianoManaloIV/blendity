// SPDX-License-Identifier: GPL-2.0-or-later
// CPU helper for look_proof.py. Only the caller verifies raw images and provenance.
#include "../../../src/scene/ll125/ll125_look.h"

#include <array>
#include <iostream>
#include <string>

int main()
{
    using namespace bl::ll125;
    // Bounded ASCII input: evidence digest, then Path and URP for ticks 0 and 66.
    std::array<std::string, 5> lines;
    for (auto &line : lines) {
        char buffer[1024];
        if (!std::cin.getline(buffer, sizeof(buffer)) || std::cin.eof()) return 1;
        line.assign(buffer, static_cast<std::size_t>(std::cin.gcount() - 1));
    }
    if (std::cin.peek() != std::char_traits<char>::eof() || std::cin.bad() ||
        lines[0].size() != 64 || lines[0].find_first_not_of("0123456789abcdef") != std::string::npos)
        return 1;
    for (int i : {1, 3})
        if (compare_look_sampling(lines[i], lines[i+1]) != LookSamplingResult::ControlsOnly)
            return 1;
    std::cout << "sampling-controls-only\n";
    for (const auto &line : lines) std::cout << line << '\n';
    return std::cout ? 0 : 1;
}
