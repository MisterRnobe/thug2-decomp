#pragma once

#include <string>
#include <vector>

#include "base/core/checked_index.h"
#include "base/core/str.h"

namespace ini {


inline std::string get_trim(const std::string& text)
{
    const size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }
    const size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

inline bool get_same(const std::string& a, const std::string& b)
{
    return a.size() == b.size() && ::text::compare_caseless(a.c_str(), b.c_str()) == 0;
}

// One line of the text: where it starts, ends (before its line break) and where the next one starts.
struct Seg {
    size_t start, end, next;
};
inline std::vector<Seg> get_lines(const std::string& text)
{
    std::vector<Seg> lines;
    size_t at = 0;
    while (at < text.size()) {
        const size_t nl = text.find('\n', at);
        const size_t end = nl == std::string::npos ? text.size() : nl;
        const size_t content = end > at && core::at(text, end - 1) == '\r' ? end - 1 : end;
        lines.push_back({.start = at, .end = content, .next = nl == std::string::npos ? text.size() : nl + 1});
        at = nl == std::string::npos ? text.size() : nl + 1;
    }
    return lines;
}

// The line's section name if it is a section header ("[name]"), else false.
inline bool section_of(const std::string& line, std::string* name)
{
    const std::string trimmed = get_trim(line);
    if (trimmed.size() < 2 || trimmed.front() != '[') {
        return false;
    }
    const size_t close = trimmed.find(']');
    if (close == std::string::npos) {
        return false;
    }
    *name = get_trim(trimmed.substr(1, close - 1));
    return true;
}

// The line's key if it is a key=value line (not a comment), and where its '=' is.
inline bool get_key_of(const std::string& line, std::string* key, size_t* equals)
{
    const std::string trimmed = get_trim(line);
    if (trimmed.empty() || core::at(trimmed, 0) == ';' || core::at(trimmed, 0) == '#' || core::at(trimmed, 0) == '[') {
        return false;
    }
    const size_t eq = line.find('=');
    if (eq == std::string::npos) {
        return false;
    }
    *key = get_trim(line.substr(0, eq));
    *equals = eq;
    return !key->empty();
}

inline bool find_value(const std::string& text, const std::string& section, const std::string& key, std::string* value)
{
    bool in_section = false;
    for (const Seg& segment : get_lines(text)) {
        const std::string line = text.substr(segment.start, segment.end - segment.start);
        std::string name;
        if (section_of(line, &name)) {
            if (in_section) {
                return false; // (only the first section of the name: Windows reads no other)
            }
            in_section = get_same(name, section);
            continue;
        }
        size_t eq = 0;
        if (in_section && get_key_of(line, &name, &eq) && get_same(name, key)) {
            if (value != nullptr) {
                *value = get_trim(line.substr(eq + 1));
            }
            return true;
        }
    }
    return false;
}

} // namespace ini
