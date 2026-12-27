#include "formats/image_format.h"
#include "formats/byte_stream.h"

#include <cstdint>
#include <cstring>

namespace image_format {

constexpr int kTrueColourBits = 32;
constexpr int kHighColourBits = 16;
constexpr int kPalettedBits = 8;
constexpr int kPalettedFormat = 0x13;     // the 8-bit paletted format
constexpr int kPaletteFormatLimit = 0x10; // other formats below this have a palette, the rest are colour bit counts

bool read_image_header(util::ByteReader& reader, ImageHeader* out)
{
    out->id = reader.u32();
    out->unknown4 = reader.u32();
    out->width = reader.u32();
    out->height = reader.u32();
    out->format = reader.u32();
    out->unknown14 = reader.u32();
    out->image_width = reader.u16();
    out->image_height = reader.u16();
    out->palette_size = reader.u32();
    return reader.ok();
}

void decode_format(uint32_t format, uint32_t* bits, bool* palette)
{
    switch (format) {
    case 0:
        *bits = kTrueColourBits;
        *palette = false;
        break;
    case 2:
        *bits = kHighColourBits;
        *palette = false;
        break;
    case kPalettedFormat:
        *bits = kPalettedBits;
        *palette = true;
        break;
    default:
        *bits = format;
        *palette = format < kPaletteFormatLimit;
        break;
    }
}

namespace {
bool power_of_two(uint32_t value) { return (value & (value - 1)) == 0; }
} // namespace

bool stored_plain(const ImageHeader& header, bool memory)
{
    const bool plain =
        !((header.width != 0U) && power_of_two(header.width) && (header.height != 0U) && power_of_two(header.height));
    return plain || (memory && header.id == kUnswizzledId);
}

uint32_t texel_size(const ImageHeader& header, bool plain)
{
    uint32_t bits = 0;
    bool palette = false;
    decode_format(header.format, &bits, &palette);
    // (the sizes as the loaders keep them: 16 bits each)
    const uint32_t width = plain ? header.image_width : static_cast<uint16_t>(header.width);
    const uint32_t height = plain ? header.image_height : static_cast<uint16_t>(header.height);
    return (((bits >> 3) * height * width) + 3) & ~3U;
}

bool decodable(uint32_t bits, bool palette)
{
    return palette ? bits == kPalettedBits : (bits == kTrueColourBits || bits == kHighColourBits);
}

bool plan_image(const ImageHeader& header, bool memory, ImagePlan* plan)
{
    *plan = {};
    decode_format(header.format, &plan->bits, &plan->palette);
    if (!decodable(plan->bits, plan->palette)) {
        return false;
    }
    if (header.width == 0 || header.height == 0 || header.width > kMaxTextureSide || header.height > kMaxTextureSide) {
        return false;
    }
    plan->plain = stored_plain(header, memory);
    plan->level_texels = header.width * header.height; // (at most 2^28)
    // Plain: the image's texels within the texture's (the original's own test, kept); swizzled: the texture's sizes.
    if (plan->plain && static_cast<uint64_t>(header.image_width) * header.image_height > plan->level_texels) {
        return false;
    }
    plan->texel_bytes = texel_size(header, plan->plain);
    // What reaches the level: a 32 / 16-bit plain image's bytes as they are; a swizzled one width x height texels of
    // at most 4 bytes (inside by its sizes); a palette's indices one 4-byte texel each, at most level_texels of them.
    constexpr uint32_t kLevelTexelBytes = kTrueColourBits / 8;
    return plan->palette || !plan->plain ||
           static_cast<uint64_t>(plan->texel_bytes) <= static_cast<uint64_t>(plan->level_texels) * kLevelTexelBytes;
}

void unswizzle(std::span<uint8_t> out, std::span<const uint8_t> in, uint32_t width, uint32_t height,
              uint32_t bytes_per_texel)
{
    const uint32_t count = width * height;
    size_t from = 0; // (the next texel in `in`)
    for (uint32_t i = 0; i < count; ++i) {
        // The index's bits dealt out to x and y in turn (x first) while each has bits left.
        auto x_bits = width >> 1;
        auto y_bits = height >> 1;
        uint32_t bit = 1;
        uint32_t x_bit = 1;
        uint32_t y_bit = 1;
        uint32_t x = 0;
        uint32_t y = 0;
        while ((x_bits != 0U) || (y_bits != 0U)) {
            if (x_bits != 0U) {
                x_bits >>= 1;
                if ((i & bit) != 0U) {
                    x |= x_bit;
                }
                x_bit <<= 1;
                bit <<= 1;
            }
            if (y_bits != 0U) {
                y_bits >>= 1;
                if ((i & bit) != 0U) {
                    y |= y_bit;
                }
                y_bit <<= 1;
                bit <<= 1;
            }
        }
        std::memcpy(out.subspan(((y * width) + x) * bytes_per_texel, bytes_per_texel).data(),
                    in.subspan(from, bytes_per_texel).data(), bytes_per_texel);
        from += bytes_per_texel;
    }
}

} // namespace image_format
