/* Gives a GLFW window a CAMetalLayer for wgpu to render into. */
#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>
#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

void *vt_macos_metal_layer(GLFWwindow *window);
void vt_macos_glass(GLFWwindow *window, int see_through);
int vt_macos_prefers(int which);

void *vt_macos_metal_layer(GLFWwindow *window) {
  NSWindow *ns = glfwGetCocoaWindow(window);
  CAMetalLayer *layer = [CAMetalLayer layer];
  [ns.contentView setWantsLayer:YES];
  [ns.contentView setLayer:layer];
  return (__bridge void *)layer;
}

/* See-through: the system's glass (macOS 26+) or blur shows the desktop
 * behind the window, under the content view; our layer blends over it. */
void vt_macos_glass(GLFWwindow *window, int see_through) {
  NSWindow *ns = glfwGetCocoaWindow(window);
  NSView *content = ns.contentView;
  CALayer *layer = content.layer;
  NSVisualEffectView *fx;
  if (!see_through) {
    layer.opaque = YES;
    return;
  }
  ns.opaque = NO;
  ns.backgroundColor = [NSColor clearColor];
  layer.opaque = NO;
  {
    /* macOS 26 and later: the system's own Liquid Glass behind the window,
     * so the desktop is bent through real glass, not only blurred. Looked
     * up at run time so VibeType still builds and runs on older systems. */
    Class glass_class = NSClassFromString(@"NSGlassEffectView");
    if (glass_class) {
      NSView *g = [[glass_class alloc] initWithFrame:content.frame];
      if (g) {
        g.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        g.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
        if ([g respondsToSelector:NSSelectorFromString(@"setTintColor:")])
          [g setValue:[NSColor colorWithWhite:0.0 alpha:0.25] forKey:@"tintColor"];
        [content.superview addSubview:g positioned:NSWindowBelow relativeTo:content];
        return;
      }
    }
  }
  fx = [[NSVisualEffectView alloc] initWithFrame:content.frame];
  fx.blendingMode = NSVisualEffectBlendingModeBehindWindow;
  /* A light, dark-toned material; our own veil sets how much shows. It
   * stays active while another app is in front. */
  fx.material = NSVisualEffectMaterialHUDWindow;
  fx.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
  fx.state = NSVisualEffectStateActive;
  fx.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  [content.superview addSubview:fx positioned:NSWindowBelow relativeTo:content];
}

/* Accessibility settings: 0 = Reduce transparency, 1 = Reduce motion. */
int vt_macos_prefers(int which) {
  NSWorkspace *ws = [NSWorkspace sharedWorkspace];
  return which == 0 ? ws.accessibilityDisplayShouldReduceTransparency
                    : ws.accessibilityDisplayShouldReduceMotion;
}
