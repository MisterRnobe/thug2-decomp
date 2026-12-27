#import <AppKit/AppKit.h>

#include "engine/config/ini_text.h"

namespace {
std::string value(const std::string& ini, const char* key, const char* fallback)
{
    std::string result;
    return config::ini_get(ini, {"Graphics", key}, &result) ? result : fallback;
}

NSData* read_ini(NSURL* url, NSError** error)
{
    NSData* data = [NSData dataWithContentsOfURL:url options:0 error:error];
    if (!data && [(*error).domain isEqualToString:NSCocoaErrorDomain] && (*error).code == NSFileReadNoSuchFileError) {
        *error = nil;
        return [NSData data];
    }
    return data;
}

std::string contents(NSData* data)
{
    return data.length ? std::string(static_cast<const char*>(data.bytes), data.length) : std::string();
}

NSPopUpButton* choices(NSArray<NSString*>* items)
{
    NSPopUpButton* popup = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
    [popup addItemsWithTitles:items];
    return popup;
}
}

int main()
{
    @autoreleasepool {
        NSApplication* app = NSApplication.sharedApplication;
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        [app activateIgnoringOtherApps:YES];
        NSURL* directory = NSBundle.mainBundle.bundleURL.URLByDeletingLastPathComponent;
        NSURL* ini = [directory URLByAppendingPathComponent:@"thug2-decomp.ini"];
        NSError* error = nil;
        NSData* data = read_ini(ini, &error);
        if (!data) {
            [[NSAlert alertWithError:error] runModal];
            return 1;
        }
        auto settings = contents(data);
        NSPopUpButton* resolution = choices(@[@"640 × 480", @"1024 × 768", @"1280 × 720", @"1600 × 900",
                                              @"1920 × 1080", @"2560 × 1440", @"3840 × 2160"]);
        NSString* width = @(value(settings, "ResolutionX", "1600").c_str());
        NSString* height = @(value(settings, "ResolutionY", "900").c_str());
        NSString* size = [NSString stringWithFormat:@"%ld × %ld", width.integerValue > 0 ? width.integerValue : 1600L,
                                                     height.integerValue > 0 ? height.integerValue : 900L];
        if (![resolution itemWithTitle:size]) [resolution addItemWithTitle:size];
        [resolution selectItemWithTitle:size];
        NSString* fullscreen = @"Во весь экран (по размеру дисплея)";
        [resolution addItemWithTitle:fullscreen];
        if (value(settings, "Windowed", "1") == "0") [resolution selectItemWithTitle:fullscreen];
#ifdef THUG2_VULKAN
        NSPopUpButton* renderer = choices(@[@"Vulkan (MoltenVK)", @"Metal"]);
        if ([@(value(settings, "renderer", "vulkan").c_str()) caseInsensitiveCompare:@"metal"] == NSOrderedSame)
            [renderer selectItemAtIndex:1];
#else
        NSPopUpButton* renderer = choices(@[@"Metal"]);
        renderer.enabled = NO;
#endif
        NSGridView* grid = [NSGridView gridViewWithViews:@[
            @[[NSTextField labelWithString:@"Разрешение"], resolution],
            @[[NSTextField labelWithString:@"Рендерер"], renderer]
        ]];
        grid.rowSpacing = 10;
        [grid setFrameSize:grid.fittingSize];
        NSAlert* panel = [[NSAlert alloc] init];
        panel.messageText = @"Tony Hawk’s Underground 2";
        panel.accessoryView = grid;
        [panel addButtonWithTitle:@"Играть"];
        [panel addButtonWithTitle:@"Отмена"];
        if ([panel runModal] != NSAlertFirstButtonReturn) return 0;

        data = read_ini(ini, &error);
        if (!data) {
            [[NSAlert alertWithError:error] runModal];
            return 1;
        }
        settings = contents(data);
        NSString* selected = resolution.titleOfSelectedItem;
        bool windowed = ![selected isEqualToString:fullscreen];
        settings = config::ini_set(settings, {"Graphics", "Windowed"}, windowed ? "1" : "0");
        if (windowed) {
            NSArray<NSString*>* dimensions = [selected componentsSeparatedByString:@" × "];
            settings = config::ini_set(settings, {"Graphics", "ResolutionX"}, dimensions[0].UTF8String);
            settings = config::ini_set(settings, {"Graphics", "ResolutionY"}, dimensions[1].UTF8String);
        }
        settings = config::ini_set(settings, {"Graphics", "renderer"},
                                   [renderer.titleOfSelectedItem isEqualToString:@"Metal"] ? "metal" : "vulkan");
        NSData* updated = [NSData dataWithBytes:settings.data() length:settings.size()];
        NSTask* game = [[NSTask alloc] init];
        game.executableURL = [directory URLByAppendingPathComponent:@"thug2-decomp"];
        game.currentDirectoryURL = [NSURL fileURLWithPath:@THUG2_PROJECT_DIR isDirectory:YES];
        if (![updated writeToURL:ini options:NSDataWritingAtomic error:&error] || ![game launchAndReturnError:&error]) {
            [[NSAlert alertWithError:error] runModal];
            return 1;
        }
    }
    return 0;
}
