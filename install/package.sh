#!/usr/bin/env bash
# Builds the release archive for this machine into dist/.
#   install/package.sh <build-dir>
set -euo pipefail

BUILD="${1:-build}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
case "$(uname -s)" in
  Linux) OS=linux ;;
  Darwin) OS=macos ;;
  MINGW*|MSYS*|CYGWIN*) OS=windows ;;
  *) echo "unsupported OS" >&2; exit 1 ;;
esac
case "$(uname -m)" in
  x86_64|amd64) ARCH=x86_64 ;;
  aarch64|arm64) ARCH=arm64 ;;
  *) echo "unsupported arch" >&2; exit 1 ;;
esac

STAGE="$(mktemp -d)"
cmake --install "$BUILD" --config Release --prefix "$STAGE" >/dev/null
# Program sizes, for the build log (stdout carries only the archive path).
for f in "$STAGE"/bin/* "$STAGE"/*.exe; do
  [ -f "$f" ] && printf 'size %10s  %s\n' "$(wc -c < "$f" | tr -d ' ')" "$(basename "$f")" >&2
done
# macOS: sign with VibeType's own certificate (VT_SIGN_IDENTITY, set up by
# .github/scripts/macos-signing.sh). macOS keeps Accessibility and Input
# Monitoring permission for a program only while its signature stays the
# same, so every release must be signed by the same certificate and under
# the same identifier, or each update loses the permission.
if [ "$OS" = macos ] && [ -n "${VT_SIGN_IDENTITY:-}" ]; then
  for prog in "$STAGE"/bin/*; do
    codesign --force --timestamp=none --sign "$VT_SIGN_IDENTITY" \
      --identifier "com.harcorpindustries.$(basename "$prog")" "$prog"
    codesign --verify --strict "$prog"
    codesign -d -r- "$prog" 2>&1 | grep -q 'certificate' || {
      echo "$prog: designated requirement does not name the certificate" >&2
      exit 1
    }
  done
fi
mkdir -p "$ROOT/dist"
NAME="vibetype-$OS-$ARCH"
if [ "$OS" = windows ]; then
  OUT="$ROOT/dist/$NAME.zip"
  rm -f "$OUT"
  (cd "$STAGE" && powershell -NoProfile -Command "Compress-Archive -Path * -DestinationPath '$(cygpath -w "$OUT")'")
else
  OUT="$ROOT/dist/$NAME.tar.gz"
  tar -czf "$OUT" -C "$STAGE" .
fi
if command -v sha256sum >/dev/null 2>&1; then
  (cd "$ROOT/dist" && sha256sum "$(basename "$OUT")" > "$(basename "$OUT").sha256")
else
  (cd "$ROOT/dist" && shasum -a 256 "$(basename "$OUT")" > "$(basename "$OUT").sha256")
fi
rm -rf "$STAGE"
if [ "$OS" = windows ]; then cygpath -w "$OUT"; else echo "$OUT"; fi
