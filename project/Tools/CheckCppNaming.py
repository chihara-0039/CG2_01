"""Check authored C++ naming with semantic clang-tidy analysis on Windows.

Run from any directory: python project/Tools/CheckCppNaming.py
Rules live in .clang-tidy. Both Debug and Release branches are checked;
third-party code and generated files are excluded. This command never edits sources.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
MSBUILD = {"m": "http://schemas.microsoft.com/developer/msbuild/2003"}


def find_environment(requested_clang):
    """プロジェクト指定のMSVC・SDKを使い、解析と実ビルドの環境を揃える。"""
    vswhere = Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)")) / "Microsoft Visual Studio/Installer/vswhere.exe"
    installation = Path(subprocess.check_output(
        [str(vswhere), "-latest", "-products", "*", "-requires", "Microsoft.Component.MSBuild",
         "-property", "installationPath"], encoding="utf-8").strip())
    clang = requested_clang or shutil.which("clang-tidy") or str(installation / "VC/Tools/Llvm/x64/bin/clang-tidy.exe")
    if not Path(clang).is_file():
        raise RuntimeError("clang-tidyがありません。Visual StudioのC++ Clangツールを追加してください。")
    versions = installation / "VC/Tools/MSVC"
    # v143は14.3x/14.4x。VSの最新版v145へ暗黙に切り替えない。
    toolsets = [path for path in versions.iterdir() if path.name.startswith(("14.3", "14.4"))]
    if not toolsets:
        raise RuntimeError("プロジェクトで使用するMSVC v143がありません。")
    msvc = max(toolsets, key=lambda path: tuple(map(int, path.name.split("."))))
    project = ET.parse(ROOT / "project/CG2_01.vcxproj")
    sdk_version = project.find(".//m:WindowsTargetPlatformVersion", MSBUILD).text
    sdk = Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)")) / "Windows Kits/10/Include" / sdk_version
    if not sdk.is_dir():
        raise RuntimeError(f"プロジェクト指定のWindows SDK {sdk_version}がありません。")
    return Path(clang), msvc, sdk, project


def build_database(folder, msvc, sdk, project):
    """Game・Engine・音声・全テストを含め、構成ごとの解析データベースを作る。"""
    project_dir = ROOT / "project"
    includes = {project_dir}
    for area in ("Engine", "Game", "Sound"):
        includes.update(path.parent for path in (project_dir / area).rglob("*.h"))
    settings = project.find(".//m:AdditionalIncludeDirectories", MSBUILD).text
    includes.update(project_dir / item.replace("$(ProjectDir)", "").replace("\\", "/")
                    for item in settings.split(";") if "%(" not in item)
    args = ["clang-cl", "/std:c++20", "/EHsc", "/MD", "/utf-8", "/DUNICODE", "/D_UNICODE", "/W0"]
    args += ["/I" + str(path) for path in sorted(includes)]
    args += ["-imsvc" + str(msvc / "include")]
    args += ["-imsvc" + str(sdk / area) for area in ("ucrt", "shared", "um", "winrt", "cppwinrt")]
    # VS付属clang-tidyにはcpuid.hが同梱されない場合がある。解析専用にMSVCの同等intrinsicへ接続する。
    # このヘッダーはgenerated内だけに置き、ゲームのビルド設定やソースには追加しない。
    bridge = folder / "analyzer-include"
    bridge.mkdir(parents=True, exist_ok=True)
    (bridge / "cpuid.h").write_text(
        "#pragma once\n#include <intrin.h>\n"
        "#define __cpuid_count(leaf, subleaf, a, b, c, d) do { int regs[4]; "
        "__cpuidex(regs, leaf, subleaf); a = regs[0]; b = regs[1]; c = regs[2]; d = regs[3]; } while (0)\n",
        encoding="utf-8")
    args += ["/I" + str(bridge)]
    sources = sorted(path for area in ("Engine", "Game", "Sound", "Tests", "src")
                     for path in (project_dir / area).rglob("*.cpp"))
    jobs = []
    for configuration in ("Debug", "Release"):
        target = folder / configuration
        target.mkdir(parents=True, exist_ok=True)
        entries = []
        for path in sources:
            is_test = "Tests" in path.relative_to(project_dir).parts
            # CPUテストはassertを有効にする構成で一度検査する。
            if is_test and configuration == "Release":
                continue
            flags = [] if is_test else ["/DUSE_IMGUI", "/DDEVELOPMENT" if configuration == "Debug" else "/DNDEBUG"]
            entries.append({"directory": str(project_dir), "file": str(path),
                            "arguments": args + flags + ["/c", str(path)]})
            jobs.append((path, configuration, target))
        (target / "compile_commands.json").write_text(json.dumps(entries, ensure_ascii=False, indent=2), encoding="utf-8")
    return jobs


def inspect_translation_unit(clang, item):
    """宣言だけでなく参照を含む翻訳単位を解析し、診断ログと終了コードを残す。"""
    path, configuration, database = item
    relative = path.relative_to(ROOT)
    stem = "-".join(relative.with_suffix("").parts)
    log_path = database / f"{stem}.log"
    process = subprocess.run([str(clang), str(path), "-p", str(database),
                              "--warnings-as-errors=readability-identifier-naming"],
                             cwd=ROOT, capture_output=True, encoding="utf-8", errors="replace")
    log = process.stdout + process.stderr
    log_path.write_text(log, encoding="utf-8")
    return {"file": relative.as_posix(), "configuration": configuration, "exit_code": process.returncode,
            "naming_diagnostics": len(re.findall(r"invalid case style for", log)), "log": str(log_path)}


def main():
    """全対象の結果を保存し、命名違反や解析失敗を成功扱いにしない。"""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", type=Path, default=ROOT / "generated/naming-check/report.json")
    parser.add_argument("--clang-tidy")
    parser.add_argument("--jobs", type=int, default=4, choices=range(1, 9))
    args = parser.parse_args()
    folder = args.report.resolve().parent
    folder.mkdir(parents=True, exist_ok=True)
    try:
        clang, msvc, sdk, project = find_environment(args.clang_tidy)
        jobs = build_database(folder, msvc, sdk, project)
        if not jobs:
            raise RuntimeError("解析対象のC++ソースが見つかりません。")
        results = []
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            for result in pool.map(lambda item: inspect_translation_unit(clang, item), jobs):
                results.append(result)
                if len(results) % 20 == 0:
                    print(f"Naming check: {len(results)}/{len(jobs)}", flush=True)
        success = all(item["exit_code"] == 0 and item["naming_diagnostics"] == 0 for item in results)
        report = {"success": success, "clang_tidy": str(clang), "msvc": str(msvc), "sdk": str(sdk),
                  "rules": ".clang-tidy", "checked_configurations": ["Debug", "Release"], "results": results}
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        report = {"success": False, "error": str(error)}
    args.report.resolve().write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    print(json.dumps({"success": report["success"], "report": str(args.report)}, ensure_ascii=False))
    if not report["success"]:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
