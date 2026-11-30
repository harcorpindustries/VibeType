#!/usr/bin/env bash
# Fills in the package files for a release.
#   packaging/render.sh VERSION DIST OUT [URL_BASE]
# DIST holds the release archives' .sha256 files; URL_BASE defaults to the
# GitHub release. Writes OUT/vibetype.rb, OUT/PKGBUILD, OUT/vibetype-bin.install.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="${1#v}"
DIST="$2"
OUT="$3"
BASE="${4:-https://github.com/harcorpindustries/VibeType/releases/download/v$VERSION}"

sha() {
  local f="$DIST/$1.sha256"
  if [ -f "$f" ]; then cut -d' ' -f1 < "$f"; else printf '%064d' 0; fi
}

mkdir -p "$OUT"
for t in homebrew/vibetype.rb aur/PKGBUILD aur/vibetype-bin.install; do
  sed -e "s|@VERSION@|$VERSION|g" -e "s|@URL_BASE@|$BASE|g" \
      -e "s|@SHA_MACOS_ARM64@|$(sha vibetype-macos-arm64.tar.gz)|g" \
      -e "s|@SHA_MACOS_X86_64@|$(sha vibetype-macos-x86_64.tar.gz)|g" \
      -e "s|@SHA_LINUX_ARM64@|$(sha vibetype-linux-arm64.tar.gz)|g" \
      -e "s|@SHA_LINUX_X86_64@|$(sha vibetype-linux-x86_64.tar.gz)|g" \
      "$ROOT/packaging/$t.in" > "$OUT/$(basename "$t")"
done
echo "wrote $OUT/vibetype.rb $OUT/PKGBUILD $OUT/vibetype-bin.install"
