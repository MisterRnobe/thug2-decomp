#import <AppKit/AppKit.h>
#include "formats/image_format.h"

// Build the macOS icon from the same menu sprite as the iPad icon.
int main(int argc, char** argv)
{
    @autoreleasepool {
        if (argc != 3) return 1;
        NSString* folder = @(argv[2]);
        if (![NSFileManager.defaultManager createDirectoryAtPath:folder withIntermediateDirectories:YES
            attributes:nil error:nil]) return 1;
        NSData* data = [NSData dataWithContentsOfFile:@(argv[1])];
        if (!data) return 2;
        util::ByteReader reader(data.bytes, data.length);
        image_format::ImageHeader header;
        if (!image_format::read_image_header(reader, &header) || header.width != 64 || header.height != 128 ||
            header.format != 19 || header.palette_size != 1024 || reader.remaining() < 1024 + 8192) return 2;
        const auto* palette = reader.cursor();
        uint8_t indices[8192];
        image_format::unswizzle(indices, {palette + 1024, sizeof(indices)}, 64, 128, 1);
        NSBitmapImageRep* sprite = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:64
            pixelsHigh:98 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
            colorSpaceName:NSDeviceRGBColorSpace bitmapFormat:NSBitmapFormatAlphaNonpremultiplied
            bytesPerRow:256 bitsPerPixel:32];
        if (!sprite.bitmapData) return 2;
        for (int y = 0; y < 98; ++y) {
            for (int x = 0; x < 64; ++x) {
                const auto* color = palette + 4 * indices[(127 - y) * 64 + x];
                auto* pixel = sprite.bitmapData + 4 * (y * 64 + x);
                pixel[0] = color[2];
                pixel[1] = color[1];
                pixel[2] = color[0];
                pixel[3] = color[3];
            }
        }
        for (int points = 16; points <= 512; points *= 2) {
            for (int scale = 1; scale <= 2; ++scale) {
                int size = points * scale;
                NSBitmapImageRep* icon = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:size
                    pixelsHigh:size bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
                    colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:32];
                [NSGraphicsContext saveGraphicsState];
                NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:icon];
                CGContextScaleCTM(NSGraphicsContext.currentContext.CGContext, size / 128.0, size / 128.0);
                [[NSColor colorWithSRGBRed:0.106 green:0.094 blue:0.082 alpha:1] setFill];
                [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(5, 5, 118, 118) xRadius:26 yRadius:26] fill];
                [sprite drawInRect:NSMakeRect(32, 15, 64, 98)];
                [NSGraphicsContext restoreGraphicsState];
                NSString* file = [NSString stringWithFormat:@"icon_%dx%d%@.png", points, points,
                                  scale == 2 ? @"@2x" : @""];
                if (![[icon representationUsingType:NSBitmapImageFileTypePNG properties:@{}]
                    writeToFile:[folder stringByAppendingPathComponent:file] atomically:YES]) return 3;
            }
        }
    }
    return 0;
}
