#include "render_mobile/dxt_neon.h"
#include "formats/texture_format.h"
#include <cassert>
#include <cstdio>
#include <random>
#include <chrono>
#include <algorithm>
#ifdef NDEBUG
#error "Compile the decoder check with assertions enabled"
#endif

using namespace render;
using namespace render::mobile::dxt;
// Alternate the order to share cache and allocator effects. Report medians,
// with the output comparison outside the timed interval.
static void benchmark(unsigned format, std::mt19937& rng)
{
    constexpr unsigned size = 256;
    const unsigned pitch = size/4 * (format == bc1 ? 8 : 16);
    std::vector<uint8_t> data(pitch*size/4);
    std::array<double, 40> reference{}, accelerated{};
    for (unsigned i = 0; i < reference.size(); ++i) {
        for (auto& b : data) b = rng();
        texel::Image original, neon;
        for (unsigned j = 0; j < 2; ++j) {
            const bool fast = (i+j)%2;
            const auto start = std::chrono::steady_clock::now();
            bool ok = fast ? decode(format, size, size, data, pitch, neon)
                           : texel::decode(format, size, size, data, pitch, &original);
            const auto end = std::chrono::steady_clock::now();
            assert(ok);
            (fast ? accelerated : reference)[i] = std::chrono::duration<double, std::milli>(end-start).count();
        }
        assert(original.texels == neon.texels);
    }
    const auto median = [](auto& v) {
        std::sort(v.begin(), v.end());
        return (v[19]+v[20])/2;
    };
    std::printf("DXT%c 256x256 reference=%.4fms neon=%.4fms\n", int(format>>24),
                median(reference), median(accelerated));
}

static void dictionary(const char* path)
{
    FILE* file = std::fopen(path, "rb");
    assert(file && std::fseek(file, 0, SEEK_END) == 0);
    const auto length = std::ftell(file);
    assert(length > 0);
    std::rewind(file);
    std::vector<uint8_t> bytes(length);
    assert(std::fread(bytes.data(), 1, bytes.size(), file) == bytes.size());
    std::fclose(file);
    util::ByteReader reader(bytes);
    texture_format::DictionaryHeader dict;
    assert(texture_format::read_dictionary_header(reader, &dict));
    unsigned images = 0;
    size_t pixels = 0;
    for (int i = 0; i < dict.count; ++i) {
        texture_format::TextureHeader h;
        assert(texture_format::read_texture_header(reader, &h) && reader.skip(h.palette_size));
        for (unsigned level = 0; level < h.levels; ++level) {
            uint32_t size;
            const uint8_t* src;
            assert(texture_format::read_level(reader, &src, &size));
            if (level || (h.compression != 1 && h.compression != 2 && h.compression != 5)) continue;
            const auto format = h.compression == 5 ? bc3 : bc1;
            const unsigned pitch = ((h.width + 3)/4) * (format == bc1 ? 8 : 16);
            texel::Image original, neon;
            assert(texel::decode(format, h.width, h.height, {src,size}, pitch, &original));
            const bool ok = decode(format, h.width, h.height, {src,size}, pitch, neon);
            if ((h.width | h.height) % 4) {
                assert(!ok);
                continue;
            }
            assert(ok && original.texels == neon.texels);
            ++images;
            pixels += neon.texels.size();
        }
    }
    assert(images);
    std::printf("%s matched %u textures, %zu pixels\n", path, images, pixels);
}

int main(int argc, char** argv)
{
    std::mt19937 rng(309);
    size_t pixels = 0;
    for (auto format : {bc1, bc2, bc3}) {
        for (unsigned i = 0; i < 512; ++i) {
            unsigned w = 4*(1+rng()%48), h = 4*(1+rng()%32);
            unsigned block = format == bc1 ? 8 : 16;
            unsigned pitch = w/4*block + i%5;
            std::vector<uint8_t> data(h/4*pitch+1);
            for (auto& b : data) b = rng();
            auto bytes = std::span(data).subspan(1);
            if (!(i % 3)) {
                auto c = bytes.subspan(block-8);
                c[0] = c[2];
                c[1] = c[3];
                if (format == bc3) bytes[0] = bytes[1];
            }
            texel::Image expected, got;
            assert(texel::decode(format, w, h, bytes, pitch, &expected));
            assert(decode(format, w, h, bytes, pitch, got));
            assert(expected.width == got.width && expected.height == got.height && expected.texels == got.texels);
            pixels += w*h;
            assert(!decode(format, w, h, bytes.first(bytes.size()-1), pitch, got));
            assert(!decode(format, w, h, bytes, w/4*block-1, got));
            assert(!decode(format, w-1, h, bytes, pitch, got));
            assert(!decode(format, w, h-2, bytes, pitch, got));
            assert(!decode(21, w, h, bytes, pitch, got));
        }
    }
    std::printf("Matched %zu RGBA pixels\n", pixels);
    for (auto format : {bc1, bc2, bc3}) benchmark(format, rng);
    for (int i = 1; i < argc; ++i) dictionary(argv[i]);
}
