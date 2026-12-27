// Standalone macOS check. No game installation, window or connected device needed.
#include "engine/ui/ru_caption.h"
#include "render_pc/ru_font.h"
#include <cassert>
#include <cstring>

namespace game_config {
std::string language_code() { return "en"; }
}

std::string game_folder_path(const char*) { return "/nonexistent/ru-test"; }

int main()
{
    const char* unknown = "Not in the dictionary";
    assert(ru_ui::caption(unknown) == unknown);
    assert(!ru_ui::caption(nullptr));
    struct Pair { const char* source; const char* destination; };
    const Pair entries[] = {
#include "engine/ui/ru_strings.inc"
    };
    if (std::getenv("THUG2_UI_PACK")) {
        assert(ru_ui::enabled());
        assert(ru_ui::lookup("         Story Mode"));
        if (ru_ui::lookup(R"(%s\nPress \m0 to continue.)")) {
            for (const char* body : {
                R"(Hey! Let's start out with some basics. Just Ollie (\b3) a few times.)",
                R"(Now grind the top of this QP.\nGo up at an angle, and grind (\b0) at the top.)"}) {
                const char* expected = ru_ui::lookup(body);
                if (!expected) continue;
                const std::string field = std::string(R"(\c5Speaker :\n\c0)") + body;
                const auto original = field + R"(\nPress \m0 to continue.)";
                ru_ui::Format prompt(R"(%s\nPress \m0 to continue.)");
                prompt.argument("%s", field);
                prompt.finish(original.c_str());
                const std::string_view translated = ru_ui::caption(original.c_str());
                assert(translated.starts_with(R"(\c5Speaker :\n\c0)"));
                assert(translated.find(expected) != translated.npos);
                assert(translated.find(R"(\m0)") != translated.npos);
                assert(translated.find("Press ") == translated.npos);
            }
        }
        ru_ui::Format format("Load %m");
        format.argument("%m", "Slot 1");
        format.finish("Load Slot 1");
        assert(std::string_view(ru_ui::caption("Load Slot 1")).ends_with("\"Slot 1\""));
        assert(std::string_view(ru_ui::caption("Load Slot 2")) == "Load Slot 2");
        for (int i = 0; i < 300; ++i) ru_ui::recent().put(std::to_string(i).c_str(), "item");
        assert(ru_ui::recent().captions.size() == 256);
        assert(std::string_view(ru_ui::caption("Load Slot 1")) == "Load Slot 1");
        return 0;
    }
    for (auto entry : entries) {
        const auto* expected = ru_ui::enabled() ? entry.destination : entry.source;
        assert(std::strcmp(ru_ui::caption(entry.source), expected) == 0);
    }
    assert(ru_ui::Atlas::latin(17) == 'C' && ru_ui::Atlas::latin(5) == 'E' && ru_ui::Atlas::latin(18) == 'T');
    for (std::string_view face : {"small", "testtitle", "dialog", "newtrickfont"}) {
        ru_ui::Atlas atlas;
        assert(atlas.build(face));
        for (int i = 0; i < atlas.letters; ++i) {
            assert(atlas.widths[i] > 2 && atlas.widths[i] <= 30);
            bool ink = false;
            for (int y = 1; y <= 26; ++y)
                for (int x = 1; x <= atlas.widths[i]; ++x)
                    ink |= (atlas.pixels[(i / 8 * 28 + y) * 256 + i % 8 * 32 + x] >> 24) != 0;
            assert(ink);
            if (face == "small" && (i == 6 || i == 30)) {
                for (int y = 0; y < 26; ++y) {
                    bool row = false;
                    for (int x = 1; x <= atlas.widths[i]; ++x)
                        row |= (atlas.pixels[(i / 8 * 28 + 1 + y) * 256 + i % 8 * 32 + x] >> 24) != 0;
                    assert(row == (y >= 3 && y <= 16));
                }
            }
        }
    }
}
