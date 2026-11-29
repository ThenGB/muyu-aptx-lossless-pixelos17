#!/usr/bin/env python3
"""
Patch Android 17 Soong so ALLOW_MISSING_DEPENDENCIES=true also skips:
  1. Java sdk_library prebuilt latest API compat checks (avoids syncing 10 GB prebuilts/sdk)
  2. Missing team / default_team metadata modules (avoids syncing Automotive/Car)
  3. Missing license metadata modules from trimmed projects
"""

import sys
from pathlib import Path


def patch_file(path: Path, needle: str, replacement: str, label: str) -> None:
    text = path.read_text(encoding="utf-8")
    if replacement in text:
        print(f"  [SKIP] {label}")
        return
    if needle not in text:
        raise RuntimeError(f"Needle not found in {path} for {label}")
    path.write_text(text.replace(needle, replacement, 1), encoding="utf-8")
    print(f"  [OK]   {label}")


def main() -> None:
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} /path/to/aosp_root", file=sys.stderr)
        sys.exit(2)

    root = Path(sys.argv[1]).resolve()

    patch_file(
        root / "build/soong/java/sdk_library.go",
        "\tif len(missingApiModules) != 0 && !module.sdkLibraryProperties.Unsafe_ignore_missing_latest_api {",
        "\tif ctx.Config().AllowMissingDependencies() {\n"
        "\t\tmodule.sdkLibraryProperties.Unsafe_ignore_missing_latest_api = true\n"
        "\t}\n"
        "\tif len(missingApiModules) != 0 && !module.sdkLibraryProperties.Unsafe_ignore_missing_latest_api {",
        "sdk_library.go: AllowMissingDependencies skips latest API check",
    )

    patch_file(
        root / "build/soong/android/package.go",
        "\tif p.properties.Default_team != nil {",
        "\tif p.properties.Default_team != nil && (!ctx.Config().AllowMissingDependencies() || ctx.OtherModuleExists(*p.properties.Default_team)) {",
        "package.go: AllowMissingDependencies guards Default_team",
    )

    patch_file(
        root / "build/soong/android/module.go",
        '\tif m.Team() != "" {',
        '\tif m.Team() != "" && (!ctx.Config().AllowMissingDependencies() || ctx.OtherModuleExists(m.Team())) {',
        "module.go: AllowMissingDependencies guards module Team",
    )

    patch_file(
        root / "build/soong/android/licenses.go",
        "\tctx.AddVariationDependencies(nil, licensesTag, fullyQualifiedLicenseNames...)",
        "\tif ctx.Config().AllowMissingDependencies() {\n"
        "\t\tfiltered := fullyQualifiedLicenseNames[:0]\n"
        "\t\tfor _, l := range fullyQualifiedLicenseNames {\n"
        "\t\t\tif ctx.OtherModuleExists(l) {\n"
        "\t\t\t\tfiltered = append(filtered, l)\n"
        "\t\t\t}\n"
        "\t\t}\n"
        "\t\tfullyQualifiedLicenseNames = filtered\n"
        "\t}\n"
        "\tctx.AddVariationDependencies(nil, licensesTag, fullyQualifiedLicenseNames...)",
        "licenses.go: AllowMissingDependencies filters missing license modules",
    )

    patch_file(
        root / "build/soong/genrule/genrule.go",
        '\t\t\t\t\t\tif len(paths) == 0 {\n\t\t\t\t\t\t\treturn reportError("label %q has no files", label)\n',
        '\t\t\t\t\t\tif len(paths) == 0 {\n'
        '\t\t\t\t\t\t\tif ctx.Config().AllowMissingDependencies() {\n'
        '\t\t\t\t\t\t\t\tctx.AddMissingDependencies([]string{label})\n'
        '\t\t\t\t\t\t\t\treturn "***missing " + label + "***", nil\n'
        '\t\t\t\t\t\t\t}\n'
        '\t\t\t\t\t\t\treturn reportError("label %q has no files", label)\n',
        "genrule.go: AllowMissingDependencies defers empty label errors",
    )

    patch_file(
        root / "build/soong/genrule/genrule.go",
        '\t\t\t\t\t\tif len(paths) == 0 {\n\t\t\t\t\t\t\treturn reportError("label %q has no files", label)\n\t\t\t\t\t\t}\n\t\t\t\t\t\treturn strings.Join(proptools.ShellEscapeList(paths), " "), nil',
        '\t\t\t\t\t\tif len(paths) == 0 {\n'
        '\t\t\t\t\t\t\tif ctx.Config().AllowMissingDependencies() {\n'
        '\t\t\t\t\t\t\t\tctx.AddMissingDependencies([]string{label})\n'
        '\t\t\t\t\t\t\t\treturn "***missing " + label + "***", nil\n'
        '\t\t\t\t\t\t\t}\n'
        '\t\t\t\t\t\t\treturn reportError("label %q has no files", label)\n'
        '\t\t\t\t\t\t}\n'
        '\t\t\t\t\t\treturn strings.Join(proptools.ShellEscapeList(paths), " "), nil',
        "genrule.go: AllowMissingDependencies defers empty locations errors",
    )

    patch_file(
        root / "build/soong/java/droidstubs.go",
        '\t\tif extensions_dir == "" {\n\t\t\tctx.ModuleErrorf("extensions_info_file set, but no SDK extension dirs found")\n\t\t}',
        '\t\tif extensions_dir == "" && !ctx.Config().AllowMissingDependencies() {\n\t\t\tctx.ModuleErrorf("extensions_info_file set, but no SDK extension dirs found")\n\t\t}',
        "droidstubs.go: AllowMissingDependencies skips missing prebuilts/sdk/extensions",
    )

    patch_file(
        root / "build/soong/cmd/soong_build/main.go",
        '\t"runtime"\n',
        '\t"runtime"\n\t"runtime/debug"\n',
        "soong_build/main.go: import runtime/debug",
    )

    patch_file(
        root / "build/soong/cmd/soong_build/main.go",
        "func init() {\n",
        "func init() {\n\tdebug.SetGCPercent(25)\n\tdebug.SetMemoryLimit(11 << 30)\n",
        "soong_build/main.go: cap Go heap to 11 GiB (GOGC=25) to avoid 16 GB runner swap thrash",
    )

    patch_file(
        root / "build/soong/java/ravenwood.go",
        "\tutils := ctx.GetDirectDepsProxyWithTag(ravenwoodUtilsTag)[0]\n",
        "\tif ctx.Config().AllowMissingDependencies() && (len(ctx.GetDirectDepsProxyWithTag(ravenwoodUtilsTag)) == 0 || len(ctx.GetDirectDepsProxyWithTag(ravenwoodRuntimeTag)) == 0) {\n"
        "\t\treturn\n"
        "\t}\n"
        "\tutils := ctx.GetDirectDepsProxyWithTag(ravenwoodUtilsTag)[0]\n",
        "ravenwood.go: guard empty ravenwood runtime deps under AllowMissingDependencies",
    )

    patch_file(
        root / "build/soong/apex/apex.go",
        "\t\t\tif vctx.checkDuplicate && f.builtFile.String() != e.builtFile.String() {",
        "\t\t\tif vctx.checkDuplicate && !mctx.Config().AllowMissingDependencies() && f.builtFile.String() != e.builtFile.String() {",
        "apex.go: skip unrelated apex_test duplicate check under AllowMissingDependencies",
    )

    patch_file(
        root / "build/soong/filesystem/android_device.go",
        "func (a *androidDevice) GenerateAndroidBuildActions(ctx android.ModuleContext) {\n",
        "func (a *androidDevice) GenerateAndroidBuildActions(ctx android.ModuleContext) {\n"
        "\tif ctx.Config().AllowMissingDependencies() {\n"
        "\t\treturn\n"
        "\t}\n",
        "android_device.go: skip full ROM/target-files image packaging when building single library",
    )

    patch_file(
        root / "build/soong/filesystem/android_device.go",
        '\tif proptools.Bool(a.deviceProps.Main_device) {\n\t\treturn []android.ModuleMakeVarsValue{{"SOONG_ONLY_ALL_IMAGES_ZIP", a.allImagesZip.String()}}\n\t}',
        '\tif proptools.Bool(a.deviceProps.Main_device) && a.allImagesZip != nil {\n\t\treturn []android.ModuleMakeVarsValue{{"SOONG_ONLY_ALL_IMAGES_ZIP", a.allImagesZip.String()}}\n\t}',
        "android_device.go: nil-guard a.allImagesZip in MakeVars",
    )

    patch_file(
        root / "build/soong/android/all_teams.go",
        "\t\tif found {\n\t\t\ttrendy_team_id = *teamProperties.Trendy_team_id\n\t\t}",
        "\t\tif found && teamProperties.Trendy_team_id != nil {\n\t\t\ttrendy_team_id = *teamProperties.Trendy_team_id\n\t\t}",
        "all_teams.go: nil-guard teamProperties.Trendy_team_id",
    )

    print("All Soong reduced-manifest guards applied cleanly!")


if __name__ == "__main__":
    main()
