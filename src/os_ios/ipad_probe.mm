#import <Foundation/Foundation.h>
#import <OpenGLES/EAGL.h>
#import <OpenGLES/ES2/gl.h>
#include "os_ios/boot_archive.h"
#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv)
{
    @autoreleasepool {
        if (argc != 2) return 1;
        NSData* archive = [NSData dataWithContentsOfFile:@(argv[1])];
        int count = load_boot_archive(archive);
        if (!count) return 2;
        std::printf("Archive: %d files decoded\n", count);
        EAGLContext* context = [[EAGLContext alloc] initWithAPI:kEAGLRenderingAPIOpenGLES2];
        if (!context || ![EAGLContext setCurrentContext:context]) return 6;
        std::printf("GPU: %s (%s)\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));
        return 0;
    }
}
