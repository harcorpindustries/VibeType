#!/bin/sh
# VibeType installer for Linux and macOS.
#
#   curl -fsSL https://raw.githubusercontent.com/harcorpindustries/VibeType/main/install/install.sh | sh
#
# Options (environment variables):
#   VIBETYPE_VERSION=v0.1.0   install a specific release (default: latest)
#   VIBETYPE_ARCHIVE=path     install from a local release archive
#   VIBETYPE_PREFIX=dir       install prefix (default: ~/.local)
#   VIBETYPE_NO_SERVICE=1     do not register/start the background service
#   VIBETYPE_YES=1            do not ask before using sudo (Linux)
#   VIBETYPE_SKIP_VERIFY=1    install even if the download cannot be checked
#                             against its published SHA-256 (not recommended)
#
# Uninstall: vibetype uninstall   (or: sh install.sh --uninstall)
set -eu

REPO="harcorpindustries/VibeType"
PREFIX="${VIBETYPE_PREFIX:-$HOME/.local}"
# When run as <prefix>/share/vibetype/install.sh, act on that prefix.
case "$0" in
  */share/vibetype/install.sh) [ -n "${VIBETYPE_PREFIX:-}" ] || PREFIX="${0%/share/vibetype/install.sh}" ;;
esac
BIN_DIR="$PREFIX/bin"
SHARE_DIR="$PREFIX/share/vibetype"
OS="$(uname -s)"
ARCH="$(uname -m)"

say() { printf '\033[1m==>\033[0m %s\n' "$*"; }
warn() { printf '\033[33mwarning:\033[0m %s\n' "$*" >&2; }
die() { printf '\033[31merror:\033[0m %s\n' "$*" >&2; exit 1; }

case "$OS" in
  Linux) PLATFORM=linux ;;
  Darwin) PLATFORM=macos ;;
  *) die "unsupported OS: $OS (use install.ps1 on Windows)" ;;
esac
case "$ARCH" in
  x86_64|amd64) ARCH=x86_64 ;;
  aarch64|arm64) ARCH=arm64 ;;
  *) die "unsupported CPU architecture: $ARCH" ;;
esac

LAUNCH_AGENT="$HOME/Library/LaunchAgents/com.harcorpindustries.vibetype.plist"
SYSTEMD_UNIT="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user/vibetype.service"
UDEV_RULE="/etc/udev/rules.d/70-vibetype.rules"

need() { command -v "$1" >/dev/null 2>&1 || die "'$1' is required"; }

sudo_run() {
  if [ "$(id -u)" -eq 0 ]; then "$@"; return; fi
  need sudo
  sudo "$@"
}

stop_service() {
  if [ "$PLATFORM" = linux ]; then
    if command -v systemctl >/dev/null 2>&1; then
      systemctl --user disable --now vibetype.service >/dev/null 2>&1 || true
    fi
  else
    launchctl bootout "gui/$(id -u)" "$LAUNCH_AGENT" >/dev/null 2>&1 ||
      launchctl bootout "user/$(id -u)" "$LAUNCH_AGENT" >/dev/null 2>&1 || true
  fi
  if [ -x "$BIN_DIR/vibetype" ]; then "$BIN_DIR/vibetype" quit >/dev/null 2>&1 || true; fi
}

uninstall() {
  say "Stopping VibeType"
  stop_service
  rm -f "$SYSTEMD_UNIT" "$LAUNCH_AGENT"
  if [ "$PLATFORM" = linux ] && command -v systemctl >/dev/null 2>&1; then
    systemctl --user daemon-reload >/dev/null 2>&1 || true
  fi
  rm -f "$BIN_DIR/vibetype" "$BIN_DIR/vibetype-ui"
  rm -rf "$SHARE_DIR"
  if [ "$PLATFORM" = linux ] && [ -f "$UDEV_RULE" ]; then
    say "Removing $UDEV_RULE (needs sudo)"
    sudo_run rm -f "$UDEV_RULE" /etc/modules-load.d/vibetype.conf || warn "could not remove $UDEV_RULE"
  fi
  cfg="${XDG_CONFIG_HOME:-$HOME/.config}/vibetype"
  say "VibeType removed. Your chords are kept in $cfg (delete it to remove them too)."
}

if [ "${1:-}" = "--uninstall" ]; then uninstall; exit 0; fi

# ---- fetch -----------------------------------------------------------------
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT INT TERM

ASSET="vibetype-$PLATFORM-$ARCH.tar.gz"
if [ -n "${VIBETYPE_ARCHIVE:-}" ]; then
  cp "$VIBETYPE_ARCHIVE" "$TMP/$ASSET"
else
  need curl
  VERSION="${VIBETYPE_VERSION:-latest}"
  if [ "$VERSION" = latest ]; then
    URL="https://github.com/$REPO/releases/latest/download/$ASSET"
  else
    URL="https://github.com/$REPO/releases/download/$VERSION/$ASSET"
  fi
  say "Downloading $ASSET"
  curl -fL --proto '=https' --tlsv1.2 -o "$TMP/$ASSET" "$URL" ||
    die "download failed: $URL"
  # Every release publishes a SHA-256 next to each archive: without a match
  # nothing is installed.
  if [ "${VIBETYPE_SKIP_VERIFY:-0}" = "1" ]; then
    warn "VIBETYPE_SKIP_VERIFY=1: installing without checking the download"
  else
    curl -fsSL --proto '=https' --tlsv1.2 -o "$TMP/$ASSET.sha256" "$URL.sha256" ||
      die "cannot download the checksum for $ASSET, so the download cannot be checked (set VIBETYPE_SKIP_VERIFY=1 to install anyway)"
    expected="$(cut -d' ' -f1 < "$TMP/$ASSET.sha256" | tr 'A-F' 'a-f')"
    case "$expected" in
      *[!0-9a-f]* | "") die "the checksum file for $ASSET is not a SHA-256" ;;
    esac
    [ "${#expected}" -eq 64 ] || die "the checksum file for $ASSET is not a SHA-256"
    if command -v sha256sum >/dev/null 2>&1; then
      actual="$(sha256sum "$TMP/$ASSET" | cut -d' ' -f1)"
    elif command -v shasum >/dev/null 2>&1; then
      actual="$(shasum -a 256 "$TMP/$ASSET" | cut -d' ' -f1)"
    else
      die "need sha256sum or shasum to check the download"
    fi
    [ "$expected" = "$actual" ] || die "checksum mismatch for $ASSET"
    say "Checksum OK"
  fi
fi

mkdir -p "$TMP/x"
tar -xzf "$TMP/$ASSET" -C "$TMP/x"
[ -x "$TMP/x/bin/vibetype" ] || die "archive does not contain bin/vibetype"

# ---- install files ---------------------------------------------------------
stop_service
say "Installing to $BIN_DIR"
mkdir -p "$BIN_DIR" "$SHARE_DIR"
# Every program in the archive: vibetype, and the window (vibetype-ui).
for prog in "$TMP"/x/bin/*; do
  name="$(basename "$prog")"
  cp "$prog" "$BIN_DIR/$name.new"
  chmod 755 "$BIN_DIR/$name.new"
  mv -f "$BIN_DIR/$name.new" "$BIN_DIR/$name"
done
cp -R "$TMP/x/share/vibetype/." "$SHARE_DIR/"
cp "$0" "$SHARE_DIR/install.sh" 2>/dev/null || true
if [ "$PLATFORM" = macos ]; then
  # Downloaded binaries are quarantined; this one was fetched over HTTPS
  # from the official release and checksum-verified.
  for prog in "$TMP"/x/bin/*; do
    xattr -d com.apple.quarantine "$BIN_DIR/$(basename "$prog")" 2>/dev/null || true
  done
fi

# ---- permissions -----------------------------------------------------------
if [ "$PLATFORM" = linux ]; then
  NEED_RELOGIN=0
  if [ ! -f "$UDEV_RULE" ] || ! id -nG "$(id -un)" | tr ' ' '\n' | grep -qx input; then
    say "VibeType needs access to keyboards (/dev/input) and /dev/uinput."
    say "This adds a udev rule and adds $(id -un) to the 'input' group (sudo)."
    if [ -z "${VIBETYPE_YES:-}" ] && [ -t 0 ] || { [ -z "${VIBETYPE_YES:-}" ] && [ -r /dev/tty ]; }; then
      printf 'Continue? [Y/n] '
      read -r answer < /dev/tty || answer=y
      case "$answer" in n*|N*) die "aborted; nothing was changed for permissions" ;; esac
    fi
    printf '%s\n' 'KERNEL=="uinput", GROUP="input", MODE="0660", OPTIONS+="static_node=uinput"' \
      'SUBSYSTEM=="input", KERNEL=="event*", GROUP="input", MODE="0660"' > "$TMP/70-vibetype.rules"
    sudo_run cp "$TMP/70-vibetype.rules" "$UDEV_RULE"
    sudo_run modprobe uinput 2>/dev/null || true
    echo uinput | sudo_run tee /etc/modules-load.d/vibetype.conf >/dev/null 2>&1 || true
    sudo_run udevadm control --reload-rules 2>/dev/null || true
    sudo_run udevadm trigger --subsystem-match=input --subsystem-match=misc 2>/dev/null || true
    if ! id -nG "$(id -un)" | tr ' ' '\n' | grep -qx input; then
      sudo_run usermod -aG input "$(id -un)"
      NEED_RELOGIN=1
    fi
  fi
fi

# ---- background service ----------------------------------------------------
if [ -z "${VIBETYPE_NO_SERVICE:-}" ]; then
  if [ "$PLATFORM" = linux ]; then
    if command -v systemctl >/dev/null 2>&1 && systemctl --user show-environment >/dev/null 2>&1; then
      mkdir -p "$(dirname "$SYSTEMD_UNIT")"
      sed "s|@BIN@|$BIN_DIR/vibetype|g" "$SHARE_DIR/vibetype.service" > "$SYSTEMD_UNIT"
      systemctl --user daemon-reload
      systemctl --user enable vibetype.service >/dev/null 2>&1
      if [ "$NEED_RELOGIN" -eq 1 ]; then
        say "Log out and back in once so the new group applies; VibeType then starts automatically."
      else
        systemctl --user restart vibetype.service
        say "VibeType is running and will start automatically when you log in."
      fi
    else
      warn "systemd user services are not available; add '$BIN_DIR/vibetype daemon' to your session autostart."
    fi
  else
    mkdir -p "$(dirname "$LAUNCH_AGENT")" "$HOME/Library/Logs"
    sed -e "s|@BIN@|$BIN_DIR/vibetype|g" -e "s|@HOME@|$HOME|g" \
      "$SHARE_DIR/com.harcorpindustries.vibetype.plist" > "$LAUNCH_AGENT"
    domain="gui/$(id -u)"
    if ! launchctl bootstrap "$domain" "$LAUNCH_AGENT"; then
      # No GUI session (e.g. over SSH): fall back to the user domain.
      domain="user/$(id -u)"
      launchctl bootstrap "$domain" "$LAUNCH_AGENT" || launchctl load -w "$LAUNCH_AGENT" ||
        warn "could not register the LaunchAgent; it will load at next login"
    fi
    launchctl kickstart -k "$domain/com.harcorpindustries.vibetype" 2>/dev/null || true
    say "VibeType is running and will start automatically when you log in."
    # macOS keeps keyboard access per program file: after an update the old
    # entry can stay switched on without working. Check, and say so now.
    state=""
    for _ in 1 2 3 4 5 6 7 8 9 10; do
      state="$("$BIN_DIR/vibetype" status 2>/dev/null | sed -n 's/^state //p')"
      [ -n "$state" ] && break
      sleep 0.5
    done
    if [ "$state" = running ]; then
      say "VibeType can read the keyboard: chords work in every app."
    else
      warn "VibeType needs keyboard access (new installs, and often after an update):"
      warn "  1. System Settings > Privacy & Security > Accessibility: if 'vibetype' is"
      warn "     listed, remove it with the - button."
      warn "  2. Click +, press Cmd+Shift+G, enter  $BIN_DIR/vibetype  and click Open."
      warn "  3. Do the same under Input Monitoring."
      warn "  VibeType notices within a few seconds. Check with: vibetype status"
      if [ -z "${CI:-}" ]; then
        open "x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility" \
          >/dev/null 2>&1 || true
      fi
    fi
  fi
fi

case ":$PATH:" in
  *":$BIN_DIR:"*) ;;
  *) warn "$BIN_DIR is not on your PATH; add: export PATH=\"$BIN_DIR:\$PATH\"" ;;
esac

say "Done. Try: vibetype status   |   vibetype doctor   |   vibetype config-path"
