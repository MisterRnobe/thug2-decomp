#ifdef IPAD_ISOLATE
#include "platform/isolate.h"
#endif
#import <Foundation/Foundation.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <cstdio>

int boot_engine(const char* directory);

int main(int argc, char** argv)
{
    @autoreleasepool {
        #ifdef IPAD_TRIPLE
        NSString* path = [NSTemporaryDirectory() stringByAppendingPathComponent:@"thug2-triple.log"];
#else
        NSString* path = [NSTemporaryDirectory() stringByAppendingPathComponent:@"thug2-engine.log"];
#endif
        if (freopen(path.fileSystemRepresentation, "w", stderr))
            setbuf(stderr, nullptr);
        SDL_SetLogOutputFunction([](void*, int, SDL_LogPriority, const char* text) { fprintf(stderr, "%s\n", text); },
                                 nullptr);
        if ([NSFileManager.defaultManager fileExistsAtPath:[NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"no-discard"]]) {
            setenv("THUG2_WORLD_NO_DISCARD", "1", 1);
            fprintf(stderr, "world: no-discard enabled\n");
        }
        // A live update keeps the old process reading its original, time-fitted takes.
        NSString* preview = [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"ru-natural"];
        if (![NSFileManager.defaultManager fileExistsAtPath:[preview stringByAppendingPathComponent:@"ui.ru.pack"]])
            preview = [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"ru-preview"];
        NSString* captions = [preview stringByAppendingPathComponent:@"ui.ru.pack"];
        if ([NSFileManager.defaultManager isReadableFileAtPath:captions]) {
            setenv("THUG2_UI_LANGUAGE", "ru", 1);
            setenv("THUG2_UI_PACK", captions.fileSystemRepresentation, 1);
            setenv("THUG2_VOICE_DIR", preview.fileSystemRepresentation, 1);
            fprintf(stderr, "ru-preview: enabled\n");
        }
        NSString* data = @"/var/mobile/Media/THUG2-ipad4/Data/";
        if (![NSFileManager.defaultManager fileExistsAtPath:[data stringByAppendingString:@"pre/qb_scripts.prx"]])
            data = [NSBundle.mainBundle.resourcePath stringByAppendingString:@"/Data/"];
        if (![NSFileManager.defaultManager fileExistsAtPath:[data stringByAppendingString:@"pre/qb_scripts.prx"]]) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "THUG2",
                                     "Missing game data in /var/mobile/Media/THUG2-ipad4/Data/", nullptr);
            return 1;
        }
        fprintf(stderr, "Starting THUG2 with %s\n", data.fileSystemRepresentation);
#ifdef IPAD_ISOLATE
        island::mode=IPAD_TEST_MODE[0];
        SDL_Log("isolate start %c %s",island::mode,IPAD_DIAGNOSTIC_LEVEL);
        if(island::mode=='I' && [NSBundle.mainBundle pathForResource:@"BO" ofType:@"drive"])
            island::mode='J';
#endif
        return boot_engine(data.fileSystemRepresentation);
    }
}
