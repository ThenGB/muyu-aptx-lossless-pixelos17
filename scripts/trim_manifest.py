#!/usr/bin/env python3
"""
Generate .repo/local_manifests/trim.xml for a minimal AOSP / PixelOS 17 sync
capable of building `libbluetooth_jni` (APEX com.android.bt) within a
GitHub Actions runner's ~75 GB free disk budget.
"""

import sys
import xml.etree.ElementTree as ET
from pathlib import Path

REMOVE_PREFIXES = (
    "cts",
    "developers/",
    "development",
    "device/",
    "kernel/",
    "pdk",
    "platform_testing",
    "sdk",
    "test/",
    "trusty/",
    "bootable/",
    "vendor/",
    "packages/apps/",
    "packages/inputmethods/",
    "packages/providers/",
    "packages/screensavers/",
    "packages/services/",
    "packages/wallpapers/",
    "prebuilts/abi-dumps/",
    "prebuilts/android-emulator",
    "prebuilts/asuite",
    "prebuilts/bazel/",
    "prebuilts/bundletool",
    "prebuilts/checkcolor",
    "prebuilts/checkstyle",
    "prebuilts/cipd",
    "prebuilts/clang-tools",
    "prebuilts/clang/host/darwin-x86",
    "prebuilts/cmake/",
    "prebuilts/cmdline-tools",
    "prebuilts/devtools",
    "prebuilts/gcc/linux-x86/host/x86_64-w64-mingw32-4.8",
    "prebuilts/go/darwin-x86",
    "prebuilts/gradle-plugin",
    "prebuilts/jdk/jdk8",
    "prebuilts/ktlint",
    "prebuilts/manifest-merger",
    "prebuilts/maven_repo/",
    "prebuilts/ndk",
    "prebuilts/qemu-kernel",
    "prebuilts/r8",
    "prebuilts/remoteexecution-client",
    "prebuilts/rust-toolchain/darwin",
    "prebuilts/rust-toolchain/linux-musl-x86",
    "prebuilts/sdk",
    "prebuilts/vndk/",
    "external/angle",
    "external/chromium",
    "external/clang",
    "external/cldr",
    "external/cronet",
    "frameworks/compile/",
    "external/deqp",
    "external/ffmpeg",
    "external/google-fonts",
    "external/hyphenation-patterns",
    "external/icu4j",
    "external/ImageMagick",
    "external/kotlinc",
    "external/ktlint",
    "external/llvm",
    "external/mesa3d",
    "external/noto-fonts",
    "external/opencv",
    "external/roboto-fonts",
    "external/robolectric",
    "external/skia",
    "external/swiftshader",
    "external/tensorflow",
    "external/trusty/",
    "external/vulkan-validation-layers",
    "external/webrtc",
    "external/wmediumd",
    "hardware/google/",
    "hardware/nxp/",
    "hardware/st/",
    "hardware/qcom/",
    "hardware/qcom-caf/",
    "hardware/lineage/",
    "hardware/ti/",
    "hardware/knowles/",
    "hardware/invensense",
    "hardware/broadcom/",
)

KEEP_PATHS = {
    "kernel/configs",
    "test/app_compat/csuite",
    "packages/modules/Bluetooth",
    "packages/modules/common",
    "packages/modules/StatsD",
    "packages/modules/adb",
    "prebuilts/module_sdk/Bluetooth",
    "prebuilts/module_sdk/art",
    "prebuilts/module_sdk/StatsD",
}


def should_remove(path: str) -> bool:
    if path in KEEP_PATHS:
        return False
    if path.startswith("packages/modules/") and path not in KEEP_PATHS:
        return True
    if path.startswith("prebuilts/module_sdk/") and path not in KEEP_PATHS:
        return True
    for pref in REMOVE_PREFIXES:
        if pref.endswith("/"):
            if path.startswith(pref):
                return True
        else:
            if path == pref or path.startswith(pref + "/"):
                return True
    return False


def collect_projects(manifest_dir: Path) -> dict[str, str]:
    """Parse default.xml + included snippets, honoring remove-project."""
    projects: dict[str, str] = {}

    def parse_xml(xml_path: Path) -> None:
        if not xml_path.exists():
            return
        root = ET.parse(xml_path).getroot()
        for child in root:
            if child.tag == "include":
                inc = child.attrib.get("name")
                if inc:
                    parse_xml(xml_path.parent / inc)
            elif child.tag == "remove-project":
                name = child.attrib.get("name")
                if name:
                    for k in [p for p, n in projects.items() if n == name]:
                        del projects[k]
            elif child.tag == "project":
                name = child.attrib["name"]
                path = child.attrib.get("path", name)
                projects[path] = name

    parse_xml(manifest_dir / "default.xml")
    return projects


def main() -> None:
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} /path/to/aosp_root", file=sys.stderr)
        sys.exit(2)

    aosp_root = Path(sys.argv[1]).resolve()
    manifests_dir = aosp_root / ".repo/manifests"
    local_dir = aosp_root / ".repo/local_manifests"
    local_dir.mkdir(parents=True, exist_ok=True)

    projects = collect_projects(manifests_dir)
    to_remove = sorted(
        {name for path, name in projects.items() if should_remove(path)}
    )
    kept = len(projects) - sum(1 for path in projects if should_remove(path))

    lines = ['<?xml version="1.0" encoding="UTF-8"?>', "<manifest>"]
    for name in to_remove:
        lines.append(f'  <remove-project name="{name}" />')
    lines.append("</manifest>")

    out_file = local_dir / "trim.xml"
    out_file.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"Wrote {out_file}: removing {len(to_remove)} projects, keeping ~{kept} projects.")


if __name__ == "__main__":
    main()
