// NOT ORIGINAL - thug2-decomp.ini as text (ini_text.h).

#include "engine/config/ini_text.h"

#include <cctype>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "base/core/checked_index.h"
#include "base/util/ini_lines.h"
#include "engine/config/settings_model.h"

namespace config {

using ini::get_lines;
using ini::get_same;
using ini::get_key_of;
using ini::get_trim;
using ini::section_of;
using ini::Seg;

bool ini_get(const std::string& text, const IniKey& at, std::string* value)
{
    return ini::find_value(text, at.section, at.key, value);
}

std::string ini_set(const std::string& text, const IniKey& at, const std::string& value)
{
    const std::string eol =
        text.find("\r\n") != std::string::npos || text.find('\n') == std::string::npos ? "\r\n" : "\n";
    const std::vector<Seg> lines = get_lines(text);
    bool in_section = false;
    bool found = false;
    size_t insert_at = std::string::npos; // after the section's last line that isn't blank
    for (const Seg& segment : lines) {
        const std::string line = text.substr(segment.start, segment.end - segment.start);
        std::string name;
        if (section_of(line, &name)) {
            if (in_section) {
                break; // (the section ended)
            }
            in_section = get_same(name, at.section);
            if (in_section) {
                found = true;
                insert_at = segment.next;
            }
            continue;
        }
        if (!in_section) {
            continue;
        }
        size_t eq = 0;
        if (get_key_of(line, &name, &eq) && get_same(name, at.key)) {
            // (the value replaced; whatever stood after the line - its break - kept)
            return text.substr(0, segment.start + eq + 1) + value + text.substr(segment.end);
        }
        if (!get_trim(line).empty()) {
            insert_at = segment.next;
        }
    }
    const std::string added = at.key + "=" + value;
    if (found) {
        std::string before = text.substr(0, insert_at);
        // (the line before has no break when it is the file's last)
        if (!before.empty() && before.back() != '\n') {
            before += eol;
        }
        return before + added + eol + text.substr(insert_at);
    }
    std::string out = text;
    if (!out.empty() && out.back() != '\n') {
        out += eol;
    }
    if (!out.empty()) {
        out += eol;
    }
    return out + "[" + at.section + "]" + eol + added + eol;
}

std::string ini_remove(const std::string& text, const IniKey& at)
{
    bool in_section = false;
    for (const Seg& segment : get_lines(text)) {
        const std::string line = text.substr(segment.start, segment.end - segment.start);
        std::string name;
        if (section_of(line, &name)) {
            if (in_section) {
                break; // (only the first section of the name)
            }
            in_section = get_same(name, at.section);
            continue;
        }
        size_t eq = 0;
        if (in_section && get_key_of(line, &name, &eq) && get_same(name, at.key)) {
            return text.substr(0, segment.start) + text.substr(segment.next); // (the line and its break)
        }
    }
    return text;
}

IniValues ini_values(const std::string& text)
{
    IniValues values;
    std::set<std::string> sections_seen;
    std::string section;
    bool counted = false; // (the first section of its name: its keys count)
    for (const Seg& segment : get_lines(text)) {
        const std::string line = text.substr(segment.start, segment.end - segment.start);
        std::string name;
        if (section_of(line, &name)) {
            section = name;
            std::string lowered = name;
            for (char& ch : lowered) {
                ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            }
            counted = sections_seen.insert(lowered).second;
            continue;
        }
        size_t eq = 0;
        if (counted && get_key_of(line, &name, &eq)) {
            values.emplace(ini_slot(section.c_str(), name.c_str()), get_trim(line.substr(eq + 1))); // (the first kept)
        }
    }
    return values;
}

} // namespace config
