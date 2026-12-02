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

/* See-through: the system blurs the desktop behind the window (a visual
 * effect view under the content view) and our layer blends over it. */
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
