#include "platform/gamespy.h"
#include "base/core/checked_index.h"

#include <array>
#include <cctype>
#include <cstring>
#include <span>
#include <string_view>

namespace game_spy {

void fix_nick(char* new_nick, const char* old_nick)
{
    static const auto kValid = std::to_array("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789[]\\`_^{|}-");
    const std::string_view old_text(old_nick);
    // (the new nick is at most one longer, and ends with its NUL: the caller's buffer holds that, as the original's did)
    const std::span<char> out(new_nick, old_text.size() + 2);
    size_t at = 0;
    const char first = old_text.empty() ? '\0' : old_text.front();
    if ((std::isdigit(static_cast<unsigned char>(first)) != 0) || first == '-') {
        core::at(out, at++) = '_';
    }
    for (const char character : old_text) {
        core::at(out, at++) = std::strchr(kValid.data(), character) ? character : '_';
    }
    core::at(out, at) = '\0';
}

} // namespace game_spy
