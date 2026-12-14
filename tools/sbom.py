#!/usr/bin/env python3
"""Writes a CycloneDX 1.6 software bill of materials for one VibeType release.

Every third-party component is read from the build files that download it
(cmake/UiDeps.cmake, cmake/Audio.cmake), with its version or commit and the
SHA-256 the build checks, so the SBOM cannot drift from what is built.

    python3 tools/sbom.py v0.20.0 > vibetype-v0.20.0.cdx.json
"""
import datetime
import json
import os
import re
import sys
import uuid

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as f:
        return f.read()


def one(pattern, text, what):
    m = re.search(pattern, text)
    if not m:
        sys.exit(f"sbom: cannot find {what}")
    return m.group(1)


def component(name, version, licence, url, sha256=None, purl=None, scope="required"):
    c = {
        "type": "library",
        "bom-ref": f"{name}@{version}",
        "name": name,
        "version": version,
        "scope": scope,
        "licenses": [{"expression": licence}],
        "externalReferences": [{"type": "distribution", "url": url}],
    }
    if sha256:
        c["hashes"] = [{"alg": "SHA-256", "content": sha256}]
    if purl:
        c["purl"] = purl
    return c


def main():
    if len(sys.argv) != 2 or not re.fullmatch(r"v\d+\.\d+\.\d+", sys.argv[1]):
        sys.exit("usage: sbom.py vMAJOR.MINOR.PATCH")
    tag = sys.argv[1]
    ui = read("cmake/UiDeps.cmake")
    audio = read("cmake/Audio.cmake")

    wgpu = one(r"set\(VT_WGPU_VERSION\s+(\S+)\)", ui, "the wgpu-native version")
    glfw_url = one(r"(https://github\.com/glfw/glfw/releases/download/\S+)", ui, "the GLFW URL")
    glfw = one(r"/download/([^/]+)/", glfw_url, "the GLFW version")
    glfw_sha = one(r"glfw-[^\n]*\n\s*URL_HASH SHA256=([0-9a-f]{64})", ui, "the GLFW checksum")
    ft = one(r"set\(VT_FREETYPE_VERSION\s+(\S+)\)", ui, "the FreeType version")
    ft_url = one(r"(https://github\.com/freetype/freetype/archive/\S+)", ui, "the FreeType URL")
    ft_sha = one(r"freetype/archive/[^\n]*\n\s*URL_HASH SHA256=([0-9a-f]{64})", ui,
                 "the FreeType checksum")
    hb = one(r"set\(VT_HARFBUZZ_VERSION\s+(\S+)\)", ui, "the HarfBuzz version")
    hb_url = one(r"(https://github\.com/harfbuzz/harfbuzz/releases/download/\S+)", ui,
                 "the HarfBuzz URL")
    hb_sha = one(r"harfbuzz-[^\n]*\.tar\.xz\n\s*URL_HASH SHA256=([0-9a-f]{64})", ui,
                 "the HarfBuzz checksum")
    inter = one(r"set\(_inter_commit\s+([0-9a-f]{40})\)", ui, "the Inter commit")
    inter_sha = one(r"InterVariable\.ttf\s+([0-9a-f]{64})\)", ui, "the Inter checksum")
    noto = one(r"set\(_noto_commit\s+([0-9a-f]{40})\)", ui, "the Noto commit")
    icons = read("tools/make_icons.py")
    ms = one(r'COMMIT = "([0-9a-f]{40})"', icons, "the Material Symbols commit")
    ms_sha = one(r'FONT_SHA = "([0-9a-f]{64})"', icons, "the Material Symbols checksum")
    ak = one(r"set\(VT_ACCESSKIT_VERSION\s+(\S+)\)", ui, "the AccessKit version")
    ak_sha = one(r"accesskit-c-\$\{VT_ACCESSKIT_VERSION\}\.zip\n\s*URL_HASH SHA256=([0-9a-f]{64})", ui,
                 "the AccessKit checksum")
    ma = one(r"set\(VT_MINIAUDIO_VERSION\s+(\S+)\)", audio, "the miniaudio version")
    ma_sha = one(r"EXPECTED_HASH SHA256=([0-9a-f]{64})", audio, "the miniaudio checksum")

    components = [
        component("wgpu-native", wgpu, "MIT OR Apache-2.0",
                  f"https://github.com/gfx-rs/wgpu-native/releases/tag/{wgpu}",
                  purl=f"pkg:github/gfx-rs/wgpu-native@{wgpu}"),
        component("glfw", glfw, "Zlib", glfw_url, glfw_sha, f"pkg:github/glfw/glfw@{glfw}"),
        component("freetype", ft, "FTL OR GPL-2.0-only", ft_url, ft_sha,
                  f"pkg:github/freetype/freetype@VER-{ft.replace('.', '-')}"),
        component("harfbuzz", hb, "MIT", hb_url, hb_sha, f"pkg:github/harfbuzz/harfbuzz@{hb}"),
        component("accesskit-c", ak, "(MIT OR Apache-2.0) AND BSD-3-Clause",
                  f"https://github.com/AccessKit/accesskit-c/releases/download/{ak}/accesskit-c-{ak}.zip",
                  ak_sha, f"pkg:github/AccessKit/accesskit-c@{ak}"),
        component("miniaudio", ma, "Unlicense OR MIT-0",
                  f"https://github.com/mackron/miniaudio/releases/tag/{ma}", ma_sha,
                  f"pkg:github/mackron/miniaudio@{ma}"),
        component("inter", "4.1", "OFL-1.1",
                  f"https://raw.githubusercontent.com/rsms/inter/{inter}/docs/font-files/InterVariable.ttf",
                  inter_sha, "pkg:github/rsms/inter@v4.1"),
        component("noto-fonts", noto, "OFL-1.1",
                  f"https://github.com/notofonts/notofonts.github.io/tree/{noto}",
                  purl=f"pkg:github/notofonts/notofonts.github.io@{noto}"),
        component("material-symbols", ms, "Apache-2.0",
                  f"https://github.com/google/material-design-icons/tree/{ms}", ms_sha,
                  f"pkg:github/google/material-design-icons@{ms}"),
    ]
    version = tag[1:]
    bom = {
        "bomFormat": "CycloneDX",
        "specVersion": "1.6",
        "serialNumber": f"urn:uuid:{uuid.uuid4()}",
        "version": 1,
        "metadata": {
            "timestamp": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
            "component": {
                "type": "application",
                "bom-ref": f"vibetype@{version}",
                "name": "vibetype",
                "version": version,
                "licenses": [{"expression": "MIT"}],
                "purl": f"pkg:github/harcorpindustries/VibeType@{tag}",
                "supplier": {"name": "Harcorp Industries"},
            },
        },
        "components": components,
        "dependencies": [
            {"ref": f"vibetype@{version}", "dependsOn": [c["bom-ref"] for c in components]},
        ],
    }
    json.dump(bom, sys.stdout, indent=2)
    sys.stdout.write("\n")


if __name__ == "__main__":
    main()
