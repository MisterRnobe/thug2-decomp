#include "platform/registry.h"

#include <CoreFoundation/CoreFoundation.h>

namespace sys {
namespace {
CFStringRef domain() { return CFSTR("org.thug2-decomp.game"); }
} // namespace

void load_gamma_settings(float& red, float& green, float& blue)
{
    CFPropertyListRef value = CFPreferencesCopyAppValue(CFSTR("Gamma"), domain());
    if (!value) {
        return;
    }
    if (CFGetTypeID(value) == CFArrayGetTypeID()) {
        auto channels = static_cast<CFArrayRef>(value);
        float rgb[3]{};
        bool valid = CFArrayGetCount(channels) == 3;
        for (CFIndex i = 0; valid && i < 3; ++i) {
            auto number = static_cast<CFNumberRef>(CFArrayGetValueAtIndex(channels, i));
            valid = CFGetTypeID(number) == CFNumberGetTypeID() && CFNumberGetValue(number, kCFNumberFloatType, &rgb[i]);
        }
        if (valid) {
            red = rgb[0];
            green = rgb[1];
            blue = rgb[2];
        }
    }
    CFRelease(value);
}

void save_gamma_settings(float red, float green, float blue)
{
    const void* values[] = {CFNumberCreate(nullptr, kCFNumberFloatType, &red),
                            CFNumberCreate(nullptr, kCFNumberFloatType, &green),
                            CFNumberCreate(nullptr, kCFNumberFloatType, &blue)};
    CFArrayRef channels = CFArrayCreate(nullptr, values, 3, &kCFTypeArrayCallBacks);
    CFPreferencesSetAppValue(CFSTR("Gamma"), channels, domain());
    CFPreferencesAppSynchronize(domain());
    CFRelease(channels);
    for (auto number : values) {
        CFRelease(number);
    }
}
} // namespace sys
