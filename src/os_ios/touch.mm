#include "overlay.h"
#include "render_mobile/gles/targets.h"
#include "render_mobile/gles/effects.h"
#include "render_mobile/gles/control_overlay.h"
#include "render_mobile/world.h"
#include "render_mobile/mobile_range.h"
#include "render_mobile/mobile_particles.h"
#import <UIKit/UIKit.h>
#import <OpenGLES/ES2/gl.h>
#include <SDL3/SDL.h>
#include <array>
#include <cmath>

namespace {
#ifdef IPAD_OVERLAY_COMPARE
bool overlayHidden{};
#endif
UIView* controlPad;
bool useGLControls{};
UILabel* fpsLabel;
#if !defined(IPAD_DIAGNOSTIC_LEVEL) || defined(IPAD_RETINA_PROFILE) || defined(IPAD_GURNEY)
constexpr bool startRetina = true;
#else
constexpr bool startRetina = false;
#endif
bool directScene = startRetina;
GLuint drawableColour{};
unsigned drawableScale = 8;

// SDL's UIKit GL view resizes both renderbuffers in layoutSubviews.
// Change density only after presenting, leaving touch coordinates in points.
bool resize_drawable(unsigned eighths)
{
    UIView* view = controlPad.superview;
    if (!view || !drawableColour || ![NSThread isMainThread]) return false;
    render::gles::restore_drawable_depth();
    const CGFloat density = CGFloat(eighths) / 8;
    view.contentScaleFactor = density;
    [view setNeedsLayout];
    [view layoutIfNeeded];
    GLint old = 0, w = 0, h = 0;
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &old);
    glBindRenderbuffer(GL_RENDERBUFFER, drawableColour);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &w);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &h);
    glBindRenderbuffer(GL_RENDERBUFFER, old);
    SDL_Log("Display scale %u/8 drawable %dx%d", eighths, w, h);
    return w == std::lround(view.bounds.size.width * density) &&
           h == std::lround(view.bounds.size.height * density) &&
           glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}
UILabel* rangeLabel;
UILabel* effectsLabel;
UILabel* rendererLabel;
UILabel* lateLabel;
void refresh_late_label()
{
    const bool mobile = render::mobile::requested;
    const bool visible = render::mobile::lateWorld;
    lateLabel.text = !mobile ? @"Late: —" : visible ? @"Late: вкл." : @"Late: выкл.";
    lateLabel.textColor = !mobile ? UIColor.lightGrayColor :
        visible ? UIColor.whiteColor : [UIColor colorWithRed:1 green:.76 blue:.25 alpha:1];
}
#ifdef IPAD_DIAGNOSTIC_LEVEL
#ifdef IPAD_CITY_ROUTE
unsigned sceneEighths = startRetina ? 16 : 5;
#else
unsigned sceneEighths = 8;
#endif
SDL_Joystick* testPad{};
bool manualInput{};
#else
unsigned sceneEighths = 16;
#endif

NSString* effect_title(render::mobile_particles::Mode m)
{
    using render::mobile_particles::Mode;
    switch(m) {
    case Mode::limited: return @"Частицы: эко";
    case Mode::full: return @"Частицы: все";
    case Mode::half: return @"Частицы: ½";
    case Mode::quarter: return @"Частицы: ¼";
    case Mode::off: return @"Частицы: выкл";
    }
    return @"";
}
void install_fps_label(UIView* root)
{
    fpsLabel = [[UILabel alloc] initWithFrame:CGRectMake((root.bounds.size.width - 284) / 2, 12, 284, 32)];
    fpsLabel.autoresizingMask = UIViewAutoresizingFlexibleLeftMargin | UIViewAutoresizingFlexibleRightMargin;
    fpsLabel.userInteractionEnabled = NO;
    fpsLabel.textAlignment = NSTextAlignmentCenter;
    fpsLabel.font = [UIFont monospacedDigitSystemFontOfSize:15 weight:UIFontWeightSemibold];
    fpsLabel.adjustsFontSizeToFitWidth = YES;
    fpsLabel.minimumScaleFactor = .8;
    fpsLabel.textColor = UIColor.whiteColor;
    fpsLabel.backgroundColor = [UIColor colorWithWhite:0 alpha:0.72];
    fpsLabel.layer.cornerRadius = 8;
    fpsLabel.clipsToBounds = YES;
    fpsLabel.text = @"— FPS";
    [root addSubview:fpsLabel];
    rangeLabel = [[UILabel alloc] initWithFrame:CGRectMake(CGRectGetMaxX(fpsLabel.frame) + 8, 12, 108, 32)];
    rangeLabel.autoresizingMask = fpsLabel.autoresizingMask;
    rangeLabel.font = fpsLabel.font;
    rangeLabel.textAlignment = NSTextAlignmentCenter;
    rangeLabel.textColor = UIColor.whiteColor;
    rangeLabel.backgroundColor = fpsLabel.backgroundColor;
    rangeLabel.layer.cornerRadius = 8;
    rangeLabel.clipsToBounds = YES;
    rangeLabel.text = render::mobile_range::requested ? @"Вид 60 м" : @"Вид: макс.";
    [root addSubview:rangeLabel];
    rendererLabel = [[UILabel alloc] initWithFrame:CGRectMake(CGRectGetMaxX(rangeLabel.frame) + 8, 12, 108, 32)];
    rendererLabel.autoresizingMask = fpsLabel.autoresizingMask;
    rendererLabel.font = fpsLabel.font;
    rendererLabel.textAlignment = NSTextAlignmentCenter;
    rendererLabel.textColor = UIColor.whiteColor;
    rendererLabel.backgroundColor = fpsLabel.backgroundColor;
    rendererLabel.layer.cornerRadius = 8;
    rendererLabel.clipsToBounds = YES;
    rendererLabel.text = render::mobile::native_only() ? @"Native" : @"Mobile";
    [root addSubview:rendererLabel];
    effectsLabel = [[UILabel alloc] initWithFrame:CGRectMake(CGRectGetMinX(fpsLabel.frame) - 144, 12, 136, 32)];
    effectsLabel.autoresizingMask = fpsLabel.autoresizingMask;
    effectsLabel.font = fpsLabel.font;
    effectsLabel.textAlignment = NSTextAlignmentCenter;
    effectsLabel.textColor = UIColor.whiteColor;
    effectsLabel.backgroundColor = fpsLabel.backgroundColor;
    effectsLabel.layer.cornerRadius = 8;
    effectsLabel.clipsToBounds = YES;
    effectsLabel.text = effect_title(render::mobile_particles::mode);
    [root addSubview:effectsLabel];
    lateLabel = [[UILabel alloc] initWithFrame:CGRectMake(CGRectGetMinX(effectsLabel.frame) - 114, 12, 106, 32)];
    lateLabel.autoresizingMask = fpsLabel.autoresizingMask;
    lateLabel.font = fpsLabel.font;
    lateLabel.textAlignment = NSTextAlignmentCenter;
    lateLabel.backgroundColor = fpsLabel.backgroundColor;
    lateLabel.layer.cornerRadius = 8;
    lateLabel.clipsToBounds = YES;
    refresh_late_label();
    [root addSubview:lateLabel];
}

constexpr int LT = SDL_GAMEPAD_BUTTON_COUNT;
constexpr int RT = LT + 1;
struct Key {
    const char* title;
    int button;
    CGFloat x, y;
};
// Coordinates relative to the closest edges of a 1024 x 768 landscape display.
constexpr Key keys[] = {{"▲", SDL_GAMEPAD_BUTTON_DPAD_UP, 138, -216},
                        {"▼", SDL_GAMEPAD_BUTTON_DPAD_DOWN, 138, -64},
                        {"◀", SDL_GAMEPAD_BUTTON_DPAD_LEFT, 62, -140},
                        {"▶", SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 214, -140},
                        {"A", SDL_GAMEPAD_BUTTON_SOUTH, -138, -64},
                        {"B", SDL_GAMEPAD_BUTTON_EAST, -62, -140},
                        {"X", SDL_GAMEPAD_BUTTON_WEST, -214, -140},
                        {"Y", SDL_GAMEPAD_BUTTON_NORTH, -138, -216},
                        {"LB", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 62, -320},
                        {"LT", LT, 154, -320},
                        {"RB", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, -62, -320},
                        {"RT", RT, -154, -320},
                        {"L3", SDL_GAMEPAD_BUTTON_LEFT_STICK, 312, -64},
                        {"R3", SDL_GAMEPAD_BUTTON_RIGHT_STICK, -312, -64},
                        {"View", SDL_GAMEPAD_BUTTON_BACK, 64, 54},
                        {"Ⅱ", SDL_GAMEPAD_BUTTON_START, -64, 54}};

using render::gles::ControlPage;
using render::gles::ControlOverlay;
ControlOverlay controls;
std::array<uint8_t, 320 * 320 * 4> keyPixels;
constexpr unsigned statusWidth = 768; // five labels and four points of padding per label
std::array<uint8_t, statusWidth * 36 * 4> textPixels;
bool statusDirty = true;

// Keep the UIKit labels for layout and hit testing. Rasterize only their
// artwork, with button opacity supplied separately for instant press feedback.
template<size_t N>
void rasterize(ControlPage& page, unsigned width, unsigned height, std::array<uint8_t, N>& bytes,
               NSArray<UILabel*>* labels)
{
    bytes.fill(0);
    auto space = CGColorSpaceCreateDeviceRGB();
    auto ctx = CGBitmapContextCreate(bytes.data(), width, height, 8, 4*width, space,
                                     CGBitmapInfo(kCGImageAlphaPremultipliedLast) | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(space);
    if (!ctx) return;
    CGContextTranslateCTM(ctx, 0, height);
    CGContextScaleCTM(ctx, 1, -1);
    UIGraphicsPushContext(ctx);
    unsigned i = 0;
    for (UILabel* label in labels) {
        const auto& q = page.quads[i++];
        CGRect rect = CGRectMake(q.u, q.v, q.w, q.h);
        auto path = [UIBezierPath bezierPathWithRoundedRect:rect cornerRadius:label.layer.cornerRadius];
        [label.backgroundColor setFill];
        [path fill];
        if (label.layer.borderWidth) {
            [UIColor.whiteColor setStroke];
            auto border = [UIBezierPath bezierPathWithOvalInRect:CGRectInset(rect, 1, 1)];
            border.lineWidth = 2;
            [border stroke];
        }
        NSDictionary* attrs = @{NSFontAttributeName:label.font, NSForegroundColorAttributeName:label.textColor};
        CGSize size = [label.text sizeWithAttributes:attrs];
        [label.text drawAtPoint:CGPointMake(CGRectGetMidX(rect)-size.width/2, CGRectGetMidY(rect)-size.height/2)
                 withAttributes:attrs];
    }
    UIGraphicsPopContext();
    CGContextRelease(ctx);
    page.pixels = bytes.data();
    page.width = width;
    page.height = height;
    ++page.version;
}

void setup_controls(UIView* pad)
{
    static_assert(std::size(keys) <= std::tuple_size_v<decltype(controls.buttons.quads)>);
    auto labels = [NSMutableArray<UILabel*> array];
    auto& buttons = controls.buttons;
    buttons.count = 0;
    for (auto k : keys) {
        auto label = (UILabel*)[pad viewWithTag:k.button + 1];
        [labels addObject:label];
        unsigned i = buttons.count++;
        buttons.quads[i] = {0, 0, 76, 76, float(2 + 80*(i%4)), float(2 + 80*(i/4)), .43f};
    }
    rasterize(buttons, 320, 320, keyPixels, labels);
}

void set_gl_controls(bool enabled)
{
    useGLControls = enabled && controls.buttons.pixels;
    statusDirty = true;
    for (auto key : keys) [controlPad viewWithTag:key.button + 1].hidden = useGLControls;
    fpsLabel.hidden = rangeLabel.hidden = effectsLabel.hidden = rendererLabel.hidden = lateLabel.hidden = useGLControls;
}
} // namespace

const render::gles::ControlOverlay* control_overlay()
{
    if (!useGLControls || !controlPad) return nullptr;
    if (statusDirty) {
        auto labels = @[lateLabel, effectsLabel, fpsLabel, rangeLabel, rendererLabel];
        auto& status = controls.status;
        status.count = 0;
        float u = 2;
        for (UILabel* label in labels) {
            auto f = label.frame;
            status.quads[status.count++] = {f.origin.x, f.origin.y, f.size.width, f.size.height, u, 2, 1};
            u += f.size.width + 4;
        }
        rasterize(status, statusWidth, 36, textPixels, labels);
        statusDirty = false;
    }
    return &controls;
}

@interface TouchPad : UIView
@property(nonatomic, assign) SDL_Joystick* pad;
@end
@implementation TouchPad
- (void)layoutSubviews
{
    [super layoutSubviews];
    controls.width = self.bounds.size.width;
    controls.height = self.bounds.size.height;
    statusDirty = true;
    unsigned index = 0;
    for (auto k : keys) {
        UIView* key = [self viewWithTag:k.button + 1];
        key.center =
            CGPointMake(k.x < 0 ? self.bounds.size.width + k.x : k.x, k.y < 0 ? self.bounds.size.height + k.y : k.y);
        auto& q = controls.buttons.quads[index++];
        q.x = key.frame.origin.x;
        q.y = key.frame.origin.y;
    }
}
- (void)updateButtons:(UIEvent*)event
{
#ifdef IPAD_DIAGNOSTIC_LEVEL
    if (event) manualInput = true;
#endif
    std::array<bool, RT + 1> active{};
    for (UITouch* touch in event.allTouches) {
        if (touch.phase == UITouchPhaseEnded || touch.phase == UITouchPhaseCancelled)
            continue;
        CGPoint p = [touch locationInView:self];
        CGFloat dx = p.x - 138, dy = p.y - (self.bounds.size.height - 140);
        if (std::hypot(dx, dy) < 124) {
            if (dx < -28)
                active[SDL_GAMEPAD_BUTTON_DPAD_LEFT] = true;
            if (dx > 28)
                active[SDL_GAMEPAD_BUTTON_DPAD_RIGHT] = true;
            if (dy < -28)
                active[SDL_GAMEPAD_BUTTON_DPAD_UP] = true;
            if (dy > 28)
                active[SDL_GAMEPAD_BUTTON_DPAD_DOWN] = true;
            continue;
        }
        for (auto k : keys) {
            CGPoint center = [self viewWithTag:k.button + 1].center;
            if (std::hypot(p.x - center.x, p.y - center.y) < 50)
                active[k.button] = true;
        }
    }
    unsigned index = 0;
    for (auto k : keys) {
        bool on = active[k.button];
        float opacity = on ? .95f : .43f;
        controls.buttons.quads[index++].opacity = opacity;
        [self viewWithTag:k.button + 1].alpha = opacity;
        if (k.button >= LT)
            SDL_SetJoystickVirtualAxis(self.pad,
                                       k.button == LT ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
                                       on ? 32767 : -32768);
        else
            SDL_SetJoystickVirtualButton(self.pad, k.button, on);
    }
}
- (void)touchesBegan:(NSSet*)touches withEvent:(UIEvent*)event
{
    statusDirty = true;
    for (UITouch* touch in touches) {
        if (CGRectContainsPoint(rendererLabel.bounds, [touch locationInView:rendererLabel])) {
            if (render::mobile::native_only()) continue;
            auto& on = render::mobile::requested;
            on = !on;
            rendererLabel.text = on ? @"Mobile" : @"Classic";
            refresh_late_label();
            continue;
        }
        if (CGRectContainsPoint(lateLabel.bounds, [touch locationInView:lateLabel])) {
            if (!render::mobile::requested) continue;
            auto& late = render::mobile::lateWorld;
            late = !late;
            refresh_late_label();
            SDL_Log("world: late pass %s", late ? "on" : "off");
            continue;
        }
        if (CGRectContainsPoint(effectsLabel.bounds, [touch locationInView:effectsLabel])) {
            using render::mobile_particles::Mode;
            auto& m = render::mobile_particles::requested;
            m = m == Mode::limited ? Mode::full : m == Mode::full ? Mode::half :
                m == Mode::half ? Mode::quarter : m == Mode::quarter ? Mode::off : Mode::limited;
            effectsLabel.text = effect_title(m);
            continue;
        }
        if (CGRectContainsPoint(rangeLabel.bounds, [touch locationInView:rangeLabel])) {
            auto& range = render::mobile_range::requested;
            range = range == 60 ? 35 : range == 35 ? 0 : 60;
            rangeLabel.text = range ? [NSString stringWithFormat:@"Вид %u м", range] : @"Вид: макс.";
            continue;
        }
        if (CGRectContainsPoint(fpsLabel.bounds, [touch locationInView:fpsLabel])) {
            // Above 1x, scale the drawable too. Keep all input in UIKit points.
            if (sceneEighths == 8 && !directScene) {
                directScene = true;
            } else if (directScene && sceneEighths < 16) {
                sceneEighths += 2;
            } else {
                directScene = false;
                sceneEighths = sceneEighths == 4 ? 5 : sceneEighths == 5 ? 6 : sceneEighths == 6 ? 8 : 4;
            }
            break;
        }
    }
    [self updateButtons:event];
}
- (void)touchesMoved:(NSSet*)touches withEvent:(UIEvent*)event
{
    [self updateButtons:event];
}
- (void)touchesEnded:(NSSet*)touches withEvent:(UIEvent*)event
{
    [self updateButtons:event];
}
- (void)touchesCancelled:(NSSet*)touches withEvent:(UIEvent*)event
{
    [self updateButtons:nil];
}
@end

void install_touch(SDL_Window* window)
{
    UIWindow* ui = (__bridge UIWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                                              SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
    if (!ui)
        return;
    drawableColour = GLuint(SDL_GetNumberProperty(SDL_GetWindowProperties(window),
        SDL_PROP_WINDOW_UIKIT_OPENGL_RENDERBUFFER_NUMBER, 0));
#if defined(IPAD_GAME_LOD) || (defined(IPAD_RETINA_PROFILE) && !defined(IPAD_RETINA_LIMIT_RANGE))
    render::mobile_range::requested = render::mobile_range::metres = 0;
#endif
#ifdef IPAD_RETINA_QUARTER
    render::mobile_particles::mode = render::mobile_particles::requested = render::mobile_particles::Mode::quarter;
#endif
    install_fps_label(ui.rootViewController.view);
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.name = "iPad Touch";
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    auto idPad = SDL_AttachVirtualJoystick(&desc);
    SDL_Joystick* joystick = SDL_OpenJoystick(idPad);
    if (!joystick) {
        SDL_Log("Touch setup failed: %s", SDL_GetError());
        return;
    }
    UIView* root = ui.rootViewController.view;
    TouchPad* overlay = [[TouchPad alloc] initWithFrame:root.bounds];
    overlay.pad = joystick;
    controlPad = overlay;
#ifdef IPAD_DIAGNOSTIC_LEVEL
    testPad = joystick;
#endif
    overlay.multipleTouchEnabled = YES;
    overlay.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    for (auto k : keys) {
        UILabel* label = [[UILabel alloc] initWithFrame:CGRectMake(0, 0, 76, 76)];
        label.tag = k.button + 1;
        label.text = [NSString stringWithUTF8String:k.title];
        label.textAlignment = NSTextAlignmentCenter;
        label.textColor = UIColor.whiteColor;
        label.backgroundColor = [UIColor colorWithWhite:0.08 alpha:0.8];
        label.font = [UIFont boldSystemFontOfSize:22];
        label.layer.cornerRadius = 38;
        label.layer.borderWidth = 2;
        label.layer.borderColor = UIColor.whiteColor.CGColor;
        label.clipsToBounds = YES;
        [overlay addSubview:label];
    }
    setup_controls(overlay);
    [root addSubview:overlay];
    [overlay setNeedsLayout];
    [overlay layoutIfNeeded];
    [overlay updateButtons:nil];
#ifndef IPAD_OVERLAY_COMPARE
    set_gl_controls(true);
    SDL_Log("Touch display: %s", useGLControls ? "GLES" : "UIKit");
#endif
    SDL_Log("Touch controls attached: %d", SDL_IsGamepad(idPad));
}

#ifdef IPAD_DIAGNOSTIC_LEVEL
#ifdef IPAD_OVERLAY_COMPARE
void diagnostic_hide_overlay(bool hidden)
{
    if (overlayHidden == hidden) return;
    overlayHidden = hidden;
    dispatch_async(dispatch_get_main_queue(), ^{
#ifdef IPAD_OVERLAY_GL
        set_gl_controls(hidden);
#else
        controlPad.hidden = hidden;
        fpsLabel.hidden = rangeLabel.hidden = effectsLabel.hidden = rendererLabel.hidden = lateLabel.hidden = hidden;
#endif
        SDL_Log("overlay applied hidden=%d attached=%d", int(hidden), int(controlPad.window != nil));
    });
}
#endif
#ifdef IPAD_GURNEY
void diagnostic_gurney(unsigned scale, bool particles)
{
    using namespace render::mobile_particles;
    sceneEighths = scale;
    directScene = true;
    requested = particles ? Mode::limited : Mode::off;
}
#endif
bool diagnostic_control() { return testPad && !manualInput; }
void diagnostic_input(bool forward, bool jump)
{
    if (!testPad || manualInput)
        return;
    SDL_SetJoystickVirtualButton(testPad, SDL_GAMEPAD_BUTTON_SOUTH, jump);
    SDL_SetJoystickVirtualButton(testPad, SDL_GAMEPAD_BUTTON_DPAD_UP, forward);
    SDL_Log("diagnostic: forward=%d jump=%d", int(forward), int(jump));
}
#endif

unsigned requested_scene_eighths()
{
    unsigned target = sceneEighths > 8 ? sceneEighths : 8;
    if (target != drawableScale) {
        if (!resize_drawable(target)) {
            SDL_Log("Display resize failed, returning to 1x");
            target = sceneEighths = 8;
            directScene = false;
            resize_drawable(8);
        }
        drawableScale = target;
    }
    render::mobile_particles::limitReduced = directScene;
    render::gles::directRequested = directScene;
    return sceneEighths;
}

// Count complete swap intervals, excluding the initial load and long suspensions.
void record_presented_frame(unsigned sceneWidth, unsigned sceneHeight)
{
#ifdef IPAD_DIAGNOSTIC_LEVEL
    using render::mobile_particles::Mode;
    static auto previousMode = render::mobile_particles::mode;
    const auto effect = render::mobile_particles::mode;
    if (previousMode != effect && !manualInput) {
        previousMode = effect;
        effectsLabel.text = effect_title(effect);
        statusDirty = true;
    }
#endif
    static Uint64 start = 0, last = 0;
#if defined(IPAD_OVERLAY_COMPARE) && !defined(IPAD_OVERLAY_GL)
    if (overlayHidden) {
        last = 0;
        return;
    }
#endif
    static unsigned frames = 0, previousWidth = 0;
    static bool wasMobile = true, wasDirect = false, wasLate = true;
    const bool direct = render::gles::directRequested;
    const auto now = SDL_GetTicksNS();
    if (wasLate != render::mobile::lateWorld || direct != wasDirect || wasMobile != render::mobile::enabled || previousWidth != sceneWidth || !last ||
        now - last > 2 * SDL_NS_PER_SECOND) {
        wasLate = render::mobile::lateWorld;
        wasDirect = direct;
        wasMobile = render::mobile::enabled;
        previousWidth = sceneWidth;
        start = last = now;
        frames = 0;
        return;
    }
    last = now;
    ++frames;
    if (now - start < SDL_NS_PER_SECOND / 2)
        return;
    const double ms = double(now - start) / (1.0e6 * frames);
    frames = 0;
    start = now;
    dispatch_async(dispatch_get_main_queue(), ^{
      statusDirty = true;
      fpsLabel.text = direct
          ? [NSString stringWithFormat:@"%u×%u Direct · %.1f FPS · %.1f ms", sceneWidth, sceneHeight, 1000.0 / ms, ms]
          : [NSString stringWithFormat:@"%u×%u  ·  %.1f FPS  ·  %.1f ms", sceneWidth, sceneHeight, 1000.0 / ms, ms];
    });
}
