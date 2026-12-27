#import <AppKit/AppKit.h>
#include "formats/image_format.h"

// Convert the bundled menu sprite to the iPad icon sizes during packaging.
int main(int argc, char** argv)
{
    @autoreleasepool {
        if (argc != 3) return 1;
        NSData* data = [NSData dataWithContentsOfFile:@(argv[1])];
        util::ByteReader reader(data.bytes, data.length);
        image_format::ImageHeader header;
        if (!image_format::read_image_header(reader, &header) || header.width != 64 || header.height != 128 ||
            header.format != 19 || header.palette_size != 1024 || reader.remaining() < 1024 + 8192) return 2;
        const auto* palette = reader.cursor();
        uint8_t indices[8192];
        image_format::unswizzle(indices, {palette + 1024, sizeof(indices)}, 64, 128, 1);
        for (int size : {76, 152, 167}) {
            NSBitmapImageRep* icon = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:size
                pixelsHigh:size bitsPerSample:8 samplesPerPixel:3 hasAlpha:NO isPlanar:NO
                colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:size * 3 bitsPerPixel:24];
            for (int y = 0; y < size; ++y) {
                for (int x = 0; x < size; ++x) {
                    int u = x * 112 / size - 24;
                    int v = y * 112 / size - 7;
                    const uint8_t background[] = {27, 24, 21};
                    auto* pixel = icon.bitmapData + 3 * (y * size + x);
                    memcpy(pixel, background, 3);
                    if (u < 0 || u >= 64 || v < 0 || v >= 98) continue;
                    auto* color = palette + 4 * indices[(127 - v) * 64 + u];
                    for (int c = 0; c < 3; ++c)
                        pixel[c] = (color[2-c] * color[3] + background[c] * (255-color[3])) / 255;
                }
            }
            NSString* path = [NSString stringWithFormat:@"%s/Icon%d.png", argv[2], size];
            if (![[icon representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:path atomically:YES]) return 3;
        }
    }
}
