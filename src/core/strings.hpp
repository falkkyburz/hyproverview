#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>

namespace Hypro {
    inline std::string trim(std::string_view text) {
        auto       notSpace = [](unsigned char c) { return !std::isspace(c); };
        const auto BEGIN    = std::ranges::find_if(text, notSpace);
        const auto END      = std::ranges::find_if(text.rbegin(), text.rend(), notSpace).base();
        return std::string(BEGIN, BEGIN < END ? END : BEGIN);
    }

    inline std::string lowercase(std::string text) {
        std::ranges::transform(text, text.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return text;
    }

    inline std::string trimmedLower(std::string_view text) {
        return lowercase(trim(text));
    }

    inline bool eraseLastCodepoint(std::string& text) {
        if (text.empty())
            return false;
        auto start = text.size() - 1;
        while (start > 0 && (static_cast<unsigned char>(text[start]) & 0xC0) == 0x80)
            --start;
        text.erase(start);
        return true;
    }
}
