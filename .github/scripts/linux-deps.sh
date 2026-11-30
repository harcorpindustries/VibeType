#!/usr/bin/env bash
# Packages needed to build the UI (GLFW: X11 + Wayland) and to render
# headless (Mesa's software Vulkan driver).
set -euo pipefail
sudo apt-get update -qq
sudo apt-get install -y -qq --no-install-recommends \
  libwayland-dev libxkbcommon-dev wayland-protocols \
  libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev \
  mesa-vulkan-drivers libvulkan1 libdbus-1-dev dbus >/dev/null
