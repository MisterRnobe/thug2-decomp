#pragma once
#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <string_view>
#include "engine/ui/ru_language.h"
#include "platform/run_log.h"

namespace ru_ui {
// A complete external dictionary replaces the embedded demonstration, including
// when deliberately empty. Never expose a partially parsed pack.
inline bool fits_words(std::string_view text)
{
    size_t length = 0;
    for (char c : text) {
        if (c == ' ') length = 0;
        else if (++length >= 95) return false;
    }
    return true;
}

struct Pack {
    std::map<std::string, std::string, std::less<>> rows;
    bool active = false;

    bool load(const std::string& path)
    {
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        if (!in || in.tellg() > 4194304) return false;
        in.seekg(0);
        std::string line;
        if (!std::getline(in, line) || line != "THUG2-RU-1" || in.eof()) return false;
        decltype(rows) parsed;
        while (std::getline(in, line)) {
            const auto tab = line.find('\t');
            if (in.eof() || tab == std::string::npos || tab == 0 || tab > 1003 ||
                tab + 1 == line.size() || line.size() - tab - 1 > 1003 ||
                line.find('\t', tab + 1) != std::string::npos || line.find('\0') != std::string::npos ||
                !fits_words(std::string_view(line).substr(tab + 1)) ||
                !parsed.emplace(line.substr(0, tab), line.substr(tab + 1)).second) return false;
        }
        if (!in.eof() || in.bad()) return false;
        rows.swap(parsed);
        active = true;
        return true;
    }
};

inline const char* lookup(std::string_view key)
{
    static const Pack pack = [] {
        Pack result;
        const char* path = std::getenv("THUG2_UI_PACK");
        if (result.load(path ? path : game_folder_path("ui.ru.pack")))
            std::fprintf(stderr, "ru-ui: loaded %zu captions\n", result.rows.size());
        else if (path)
            std::fprintf(stderr, "ru-ui: cannot load %s, using embedded demo\n", path);
        return result;
    }();
    if (pack.active) {
        const auto it = pack.rows.find(key);
        return it == pack.rows.end() ? nullptr : it->second.c_str();
    }
    struct Row { std::string_view english; const char* russian; };
    static constexpr Row rows[] = {
#include "engine/ui/ru_strings.inc"
    };
    const auto it = std::lower_bound(std::begin(rows), std::end(rows), key,
        [](const Row& row, std::string_view value) { return row.english < value; });
    return it != std::end(rows) && it->english == key ? it->russian : nullptr;
}

// FormatText also constructs hashes and script data. Keep the original result
// intact and associate recent formatted labels only for the UI thread.
struct Recent {
    std::map<std::string, std::string, std::less<>> captions;
    std::array<std::string, 256> keys;
    size_t next = 0;

    void put(const char* key, std::string value)
    {
        auto [it, inserted] = captions.insert_or_assign(key, std::move(value));
        if (!inserted) return;
        if (!keys[next].empty()) captions.erase(keys[next]);
        keys[next] = it->first;
        next = (next + 1) % keys.size();
    }
};
inline Recent& recent()
{
    static Recent cache;
    return cache;
}

// Scripted dialogs can wrap the translated text in speaker, colour and prompt
// fields. Keep the script's layout and try the longest whole field first, since
// goal descriptions can themselves contain line breaks and button escapes.
inline std::string composed_caption(std::string_view text)
{
    if (text.size() > 1003 || text.find_first_of(" \\:\n") == text.npos) return {};
    std::array<size_t, 64> edges{};
    size_t count = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\n' && text[i] != ':' &&
            !(text[i] == '\\' && i+1 < text.size() &&
              std::string_view("nNcC").find(text[i+1]) != text.npos)) continue;
        if (count == edges.size()-1) return {};
        edges[count++] = i;
    }
    edges[count] = text.size();
    std::string result;
    size_t copied = 0;
    for (size_t start = 0; start <= count; ++start) {
        size_t i = start ? edges[start-1] : 0;
        if (start) {
            if (text[i] == '\\') i += (text[i+1] == 'n' || text[i+1] == 'N') ? 2 : 3;
            else ++i;
        }
        while (i < text.size() && text[i] == ' ') ++i;
        if (i < copied || i >= text.size()) continue;
        for (size_t stop = count+1; stop > start; --stop) {
            size_t end = edges[stop-1];
            while (end > i && text[end-1] == ' ') --end;
            if (end <= i || end-i < 4 || end-i == text.size()) continue;
            if (const char* value = lookup(text.substr(i, end-i))) {
                result.append(text.substr(copied, i-copied));
                result.append(value);
                copied = end;
                break;
            }
        }
    }
    if (!copied) return {};
    result.append(text.substr(copied));
    if (result.size() > 1003 || !fits_words(result)) return {};
    return result;
}

inline const char* caption(const char* original)
{
    if (!original || !enabled()) return original;
    const char* translated = lookup(original);
    if (!translated) {
        const auto& rows = recent().captions;
        const auto it = rows.find(original);
        if (it != rows.end()) return it->second.c_str();
        auto composed = composed_caption(original);
        if (composed.empty()) return original;
        recent().put(original, std::move(composed));
        translated = rows.find(original)->second.c_str();
    }
    static const bool trace = std::getenv("THUG2_UI_TRACE") != nullptr;
    if (trace) std::fprintf(stderr, "ru-ui: %s\n", original);
    return translated;
}

class Format {
    std::string_view remaining;
    std::string result;
    bool valid;
    bool dialog = false;

    void literal()
    {
        while (!remaining.empty()) {
            if (remaining.starts_with("\\%")) remaining.remove_prefix(1);
            else if (remaining.front() == '%') break;
            result += remaining.front();
            remaining.remove_prefix(1);
        }
    }

public:
    explicit Format(const char* source) : valid(false)
    {
        if (!source || !enabled()) return;
        if (const char* value = lookup(source)) {
            // The tutorial script inserts the full speaker and instruction as %s.
            // Other formats may contain user names or save slots. Leave those alone.
            dialog = std::string_view(source).starts_with("%s\\nPress ");
            remaining = value;
            valid = true;
        }
    }

    void argument(std::string_view token, std::string_view bytes)
    {
        if (!valid) return;
        literal();
        if (!remaining.starts_with(token) || result.size() + bytes.size() > 1003) {
            valid = false;
            return;
        }
        remaining.remove_prefix(token.size());
        if (dialog && token == "%s") {
            const std::string field(bytes);
            result += caption(field.c_str());
        } else {
            result += bytes;
        }
    }

    void finish(const char* original)
    {
        if (!valid || !*original) return;
        literal();
        if (remaining.empty() && result.size() <= 1003 && fits_words(result))
            recent().put(original, std::move(result));
    }
};
}
