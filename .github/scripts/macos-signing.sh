#!/usr/bin/env bash
# Puts VibeType's signing certificate (repository secrets MACOS_SIGN_P12,
# base64, and MACOS_SIGN_P12_PASSWORD) into a temporary keychain and
# exports VT_SIGN_IDENTITY for install/package.sh. Without the secrets
# (forks) it does nothing and the build stays ad-hoc signed.
set -euo pipefail
if [ -z "${MACOS_SIGN_P12:-}" ] || [ -z "${MACOS_SIGN_P12_PASSWORD:-}" ]; then
  echo "no signing certificate available: release stays ad-hoc signed"
  exit 0
fi
KC="$RUNNER_TEMP/vibetype-signing.keychain-db"
KC_PW="$(openssl rand -hex 16)"
P12="$RUNNER_TEMP/vibetype-signing.p12"
printf '%s' "$MACOS_SIGN_P12" | base64 --decode > "$P12"
security create-keychain -p "$KC_PW" "$KC"
security set-keychain-settings -lut 21600 "$KC"
security unlock-keychain -p "$KC_PW" "$KC"
security import "$P12" -k "$KC" -P "$MACOS_SIGN_P12_PASSWORD" -f pkcs12 -T /usr/bin/codesign
security set-key-partition-list -S apple-tool:,apple:,codesign: -s -k "$KC_PW" "$KC" >/dev/null
security list-keychains -d user -s "$KC" $(security list-keychains -d user | tr -d '"')
rm -f "$P12"
# The certificate is self-issued, so it is not "valid" for find-identity -v;
# select it by its SHA-1 hash.
ID="$(security find-identity -p codesigning "$KC" | awk '/Harcorp Industries VibeType/ {print $2; exit}')"
if [ -z "$ID" ]; then
  echo "signing certificate not found in the keychain" >&2
  security find-identity -p codesigning "$KC" >&2
  exit 1
fi
# Users keep their permissions across updates only while releases are
# signed by this exact certificate: refuse any other.
WANT="$(tr -d ' \n' < "$(dirname "$0")/../../packaging/macos/signing-certificate.sha1")"
if [ "$ID" != "$WANT" ]; then
  echo "the signing certificate is $ID, but releases must be signed by $WANT" >&2
  echo "(packaging/macos/signing-certificate.sha1); replacing it makes every user re-grant access" >&2
  exit 1
fi
echo "VT_SIGN_IDENTITY=$ID" >> "$GITHUB_ENV"
echo "signing with certificate $ID"
