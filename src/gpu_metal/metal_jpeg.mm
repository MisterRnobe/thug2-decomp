#include "gpu_metal/metal_gpu.h"
#include "gpu_metal/metal_formats.h"
#include "engine/file/disk.h"
#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>

namespace render::metal {
long MetalGpu::save_surface_jpeg(const char* file, GpuSurface* surface)
{
    using namespace gpu_value;
    @autoreleasepool {
        GpuSurfaceDesc desc{};
        if (!file || surface_desc(surface, &desc) != kResultOk)
            return kResultInvalidCall;
        auto format = format_layout(desc.format);
        if (format.block_side != 1 || format.metal_bytes != 4)
            return kResultInvalidCall;
        NSMutableData* bgra = [NSMutableData dataWithLength:size_t(desc.width) * desc.height * 4];
        if (!bgra)
            return kResultFail;
        GpuLockedRect locked{};
        if (lock_surface(surface, &locked, nullptr, kLockReadOnly) != kResultOk)
            return kResultFail;
        const size_t pitch = size_t(desc.width) * 4;
        for (size_t y = 0; y < desc.height; ++y) {
            upload_row(desc.format, static_cast<const uint8_t*>(locked.bits) + y * locked.pitch,
                       static_cast<uint8_t*>(bgra.mutableBytes) + y * pitch, desc.width);
        }
        unlock_surface(surface);
        auto provider = CGDataProviderCreateWithCFData((__bridge CFDataRef)bgra);
        auto space = CGColorSpaceCreateDeviceRGB();
        auto image = CGImageCreate(desc.width, desc.height, 8, 32, pitch, space,
                                   uint32_t(kCGBitmapByteOrder32Little) | uint32_t(kCGImageAlphaNoneSkipFirst),
                                   provider, nullptr, false, kCGRenderingIntentDefault);
        CGColorSpaceRelease(space);
        CGDataProviderRelease(provider);
        if (!image)
            return kResultFail;
        NSMutableData* jpeg = [NSMutableData data];
        auto dest = CGImageDestinationCreateWithData((__bridge CFMutableDataRef)jpeg, CFSTR("public.jpeg"), 1, nullptr);
        if (dest)
            CGImageDestinationAddImage(dest, image, nullptr);
        CGImageRelease(image);
        if (!dest)
            return kResultFail;
        const bool ok = CGImageDestinationFinalize(dest);
        CFRelease(dest);
        if (!ok)
            return kResultFail;
        auto& disk = fs::disk();
        auto* output = disk.open_stream(file, "wb", fs::StreamSharing::kAll);
        if (!output)
            return kResultFail;
        const auto written = disk.stream_write(output, jpeg.bytes, 1, jpeg.length);
        return disk.stream_close(output) == 0 && written == jpeg.length ? kResultOk : kResultFail;
    }
}
} // namespace render::metal
