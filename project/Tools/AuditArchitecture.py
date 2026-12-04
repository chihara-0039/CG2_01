"""Check engine/game dependency direction and authored C++ project registration."""
from pathlib import Path
import argparse
import json
import re
import xml.etree.ElementTree as ET


def main():
    """エンジンからゲームへの参照と、ビルド対象への登録漏れを調べる。"""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    project = root / "project"
    headers = {}
    for area in ("Engine", "Game"):
        for path in (project / area).rglob("*.h"):
            headers.setdefault(path.name, []).append(path)

    dependencies = []
    sources = sorted(p for p in (project / "Engine").rglob("*") if p.suffix in (".h", ".cpp"))
    for path in sources:
        for number, line in enumerate(path.read_text(encoding="utf-8-sig").splitlines(), 1):
            include = re.match(r'\s*#\s*include\s*[<"]([^">]+)[">]', line)
            if not include:
                continue
            name = include[1].replace("\\", "/")
            candidates = [path.parent / name, project / name]
            if "/" not in name:
                candidates.extend(headers.get(name, []))
            if any(p.resolve().is_relative_to((project / "Game").resolve()) and p.is_file()
                   for p in candidates):
                dependencies.append({"file": path.relative_to(root).as_posix(), "line": number, "include": name})

    namespace = {"msbuild": "http://schemas.microsoft.com/developer/msbuild/2003"}
    tree = ET.parse(project / "CG2_01.vcxproj")
    registered = {(project / node.attrib["Include"].replace("\\", "/")).resolve()
                  for node in tree.findall(".//msbuild:ClCompile", namespace) if "Include" in node.attrib}
    reference_only = {(project / node.attrib["Include"].replace("\\", "/")).resolve()
                      for node in tree.findall(".//msbuild:None", namespace) if "Include" in node.attrib}
    authored = sorted(path for area in ("Engine", "Game") for path in (project / area).rglob("*.cpp"))
    missing = [path.relative_to(root).as_posix() for path in authored
               if path.resolve() not in registered | reference_only]
    report = {"scope": "authored Engine/Game headers and C++ sources; direct includes only",
              "engine_files": len(sources), "authored_cpp": len(authored),
              "engine_to_game_includes": dependencies, "unregistered_cpp": missing,
              "reference_only_cpp": [path.relative_to(root).as_posix() for path in authored
                                     if path.resolve() in reference_only and path.resolve() not in registered]}
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    print(json.dumps({"engine_files": len(sources), "authored_cpp": len(authored),
                      "engine_to_game_includes": len(dependencies), "unregistered_cpp": len(missing)}))
    if args.check and (dependencies or missing):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
