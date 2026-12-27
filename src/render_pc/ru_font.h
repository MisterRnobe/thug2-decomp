#pragma once
#ifdef __APPLE__
#include "render_pc/ru_condensed.h"
#include <CoreText/CoreText.h>
#include <string_view>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

// The lower half of an extended 256x512 page. CoreText is only used at load time.
// Return straight-alpha white pixels like the decoded game fonts.
namespace ru_ui {
struct Atlas {
    static constexpr int letters = 66;
    std::vector<uint32_t> pixels;
    std::array<int, letters> widths{};
    static int code(int i) { return i < 64 ? 192 + i : (i == 64 ? 168 : 184); }

    // Identical shapes use the original bitmap, including its side bearings,
    // baseline and any outline or shadow baked into that particular face.
    static char latin(int i)
    {
        switch (i) {
        case 0: return 'A'; case 2: return 'B'; case 5: return 'E';
        case 10: return 'K'; case 12: return 'M'; case 13: return 'H';
        case 14: return 'O'; case 16: return 'P'; case 17: return 'C';
        case 18: return 'T'; case 21: return 'X';
        case 32: return 'a'; case 37: return 'e'; case 46: return 'o';
        case 48: return 'p'; case 49: return 'c'; case 51: return 'y';
        case 53: return 'x'; default: return 0;
        }
    }

    void condensed()
    {
        pixels.assign(256 * 256, 0x00ffffffU);
        for (int i = 0; i < letters; ++i) {
            const bool lower = (i >= 32 && i < 64) || i == 65;
            const int c = i >= 64 ? 32 : i % 32;
            const int w = Condensed::width(c);
            const int h = lower && c != 1 && c != 20 ? 11 : 14;
            const int width = lower ? (w * 4 + 2) / 5 : w;
            widths[i] = width + 2;
            // Rect starts one row inside the cell. The Latin capitals of
            // small.fnt span rows -17..-4 relative to the game's baseline.
            const int origin = (i / 8 * 28 + 1) * 256 + i % 8 * 32 + 2;
            for (int y = 0; y < 20; ++y) {
                for (int x = 0; x < width; ++x) {
                    unsigned coverage = 0;
                    for (int sy = 0; sy < 4; ++sy)
                        for (int sx = 0; sx < 4; ++sx)
                            coverage += Condensed::ink(c, (x + (sx + 0.5) / 4) * w / width,
                                (y - (17 - h) + (sy + 0.5) / 4) * 14 / h);
                    pixels[origin + y * 256 + x] |= (coverage * 255 / 16) << 24;
                }
            }
        }
    }

    // Match testtitle's narrow stencil and dialog's wider outlined strokes.
    // The ink ends one pixel above the baseline, leaving room for descenders.
    void outlined(bool stencil)
    {
        pixels.assign(256 * 256, 0);
        for (int i = 0; i < letters; ++i) {
            const int c = i >= 64 ? 32 : i % 32;
            const bool lower = (i >= 32 && i < 64) || i == 65;
            const int h = lower && c != 1 && c != 20 ? 11 : (stencil ? 15 : 14);
            const int units = Condensed::width(c);
            const int width = (units * (stencil ? (lower ? 7 : 8) : (lower ? 9 : 10)) + 4) / 8;
            const int pad = stencil ? 2 : 3;
            widths[i] = width + pad * 2;
            const int origin = (i / 8 * 28 + 1) * 256 + i % 8 * 32 + 1;
            unsigned mask[26][32]{};
            for (int y = 0; y < 26; ++y) {
                for (int x = 0; x < widths[i]; ++x) {
                    for (int sy = 0; sy < 4; ++sy) {
                        for (int sx = 0; sx < 4; ++sx) {
                            const double u = (x - pad + (sx + 0.5)/4) * units / width;
                            const double v = (y - (19-h) + (sy + 0.5)/4) * 14 / h;
                            if (stencil && (c == 1 || c == 7 || c == 28 || c == 31 || c == 30)
                                && std::abs(u - units*0.52) < 0.52 && v > 5) continue;
                            mask[y][x] += Condensed::ink(c,u,v);
                        }
                    }
                }
            }
            for (int y = 0; y < 26; ++y) {
                for (int x = 0; x < widths[i]; ++x) {
                    unsigned alpha = mask[y][x];
                    for (int j = std::max(0,y-1); j <= std::min(25,y+1); ++j)
                        for (int k = std::max(0,x-1); k <= std::min(widths[i]-1,x+1); ++k)
                            alpha = std::max(alpha, mask[j][k]);
                    if (alpha) pixels[origin + y*256 + x] = ((alpha*255/16) << 24) |
                        ((mask[y][x]*255/alpha) * 0x010101U);
                }
            }
        }
    }

    bool build(std::string_view face)
    {
        if (face == "testtitle" || face == "dialog") {
            outlined(face == "testtitle");
            return true;
        }
        if (face == "small") {
            condensed();
            return true;
        }
        const int cap_height = face == "newtrickfont" ? 16 : 15;
        CTFontRef base = CTFontCreateWithName(CFSTR("HelveticaNeue-Bold"), 20, nullptr);
        if (!base) return false;
        CTFontRef font = CTFontCreateCopyWithAttributes(base, 20 * cap_height / CTFontGetCapHeight(base), nullptr, nullptr);
        CFRelease(base);
        if (!font) return false;
        std::array<UniChar, letters> chars{};
        std::array<CGGlyph, letters> glyphs{};
        for (int i = 0; i < letters; ++i)
            chars[i] = static_cast<UniChar>(i < 64 ? 0x410 + i : (i == 64 ? 0x401 : 0x451));
        std::vector<uint8_t> alpha(256 * 256);
        CGContextRef ctx = CGBitmapContextCreate(alpha.data(), 256, 256, 8, 256, nullptr, kCGImageAlphaOnly);
        if (!ctx || !CTFontGetGlyphsForCharacters(font, chars.data(), glyphs.data(), letters)) {
            if (ctx) CGContextRelease(ctx);
            CFRelease(font);
            return false;
        }
        CGContextSetGrayFillColor(ctx, 1, 1);
        CGContextSetShouldSmoothFonts(ctx, false);
        for (int i = 0; i < letters; ++i) {
            const CGRect box = CTFontGetBoundingRectsForGlyphs(font, kCTFontOrientationHorizontal, &glyphs[i], nullptr, 1);
            const CGFloat scale = std::min<CGFloat>(face == "testtitle" ? 0.72 : 1, 28 / box.size.width);
            const CGFloat left = (i % 8) * 32 + 2;
            const CGFloat baseline = 256 - (i / 8) * 28 - 21;
            CGContextSaveGState(ctx);
            CGContextTranslateCTM(ctx, left, baseline);
            CGContextScaleCTM(ctx, scale, 1);
            const CGPoint origin = CGPointMake(-box.origin.x, 0);
            CTFontDrawGlyphs(font, &glyphs[i], &origin, 1, ctx);
            CGContextRestoreGState(ctx);
            widths[i] = static_cast<int>(std::ceil(box.size.width * scale)) + 2;
        }
        CGContextRelease(ctx);
        CFRelease(font);
        pixels.reserve(alpha.size());
        for (uint32_t a : alpha) pixels.push_back(0x00ffffffU | (a << 24));
        return true;
    }
};
}
#endif
