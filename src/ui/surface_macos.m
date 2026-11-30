/* Gives a GLFW window a CAMetalLayer for wgpu to render into. */
#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>
#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

void *vt_macos_metal_layer(GLFWwindow *window);

void *vt_macos_metal_layer(GLFWwindow *window) {
  NSWindow *ns = glfwGetCocoaWindow(window);
  CAMetalLayer *layer = [CAMetalLayer layer];
  [ns.contentView setWantsLayer:YES];
  [ns.contentView setLayer:layer];
  return (__bridge void *)layer;
}
