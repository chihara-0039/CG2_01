"""Check that engine/audio declarations stay in Engine and headers do not import namespaces."""
import argparse
import json
from pathlib import Path

from AuditSourceStyle import PARSER, ROOT, sources, walk


def inspect_source(data, is_header=False, allow_imgui_declaration=False):
    """定義の所属・includeの位置・ヘッダーの名前空間汚染を構文で検査する。"""
    result = {"outside_engine": [], "nested_includes": [], "header_namespace_imports": []}
    tree = PARSER.parse(data)
    engine_blocks = 0
    declarations = {"class_specifier", "struct_specifier", "enum_specifier", "function_definition",
                    "declaration", "alias_declaration", "type_definition", "using_declaration"}
    for node in walk(tree.root_node):
        text = data[node.start_byte:node.end_byte].decode("utf-8-sig")
        engine_scope = False
        ancestor = node.parent
        while ancestor:
            if ancestor.type == "namespace_definition":
                name = ancestor.child_by_field_name("name")
                if name and data[name.start_byte:name.end_byte] == b"Engine":
                    engine_scope = True
            ancestor = ancestor.parent
        if node.type == "namespace_definition":
            name = node.child_by_field_name("name")
            if name and data[name.start_byte:name.end_byte] == b"Engine":
                engine_blocks += 1
                continue
            if not engine_scope:
                result["outside_engine"].append({"line": node.start_point.row + 1, "kind": node.type})
        if node.type in declarations and not engine_scope:
            # ImGuiの実装関数は外部ライブラリのグローバル関数として宣言する。
            if (allow_imgui_declaration and node.type == "declaration" and
                    "ImGui_ImplWin32_WndProcHandler" in text):
                continue
            result["outside_engine"].append({"line": node.start_point.row + 1, "kind": node.type})
        if node.type == "preproc_include" and engine_scope:
            result["nested_includes"].append({"line": node.start_point.row + 1, "text": text})
        if is_header and node.type == "using_declaration" and text.startswith("using namespace"):
            result["header_namespace_imports"].append({"line": node.start_point.row + 1, "text": text})
    result["engine_blocks"] = engine_blocks
    return result


def main():
    """エンジンと共通音声基盤を対象にし、Gameはヘッダーのusing指令だけ検査する。"""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", required=True, type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    engine_files = sorted(path for area in ("Engine", "Sound") for path in (ROOT / "project" / area).rglob("*")
                          if path.suffix in {".h", ".hpp", ".cpp"})
    findings = []
    for path in engine_files:
        checked = inspect_source(path.read_bytes(), path.suffix != ".cpp", path.name == "WinApp.cpp")
        if (not checked["engine_blocks"] or checked["outside_engine"] or checked["nested_includes"] or
                checked["header_namespace_imports"]):
            findings.append({"file": path.relative_to(ROOT).as_posix(), **checked})
    header_imports = []
    for path in sources():
        if path.suffix not in {".h", ".hpp"}:
            continue
        data = path.read_bytes()
        for node in walk(PARSER.parse(data).root_node):
            if node.type == "using_declaration" and data[node.start_byte:node.end_byte].startswith(b"using namespace"):
                header_imports.append({"file": path.relative_to(ROOT).as_posix(), "line": node.start_point.row + 1})
    result = {"engine_audio_files": len(engine_files), "namespace_violations": findings,
              "header_namespace_imports": header_imports,
              "scope": "authored engine/audio C++; includes remain global; external ImGui forward declaration allowed",
              "note": "Syntax check, complemented by native all-header and game builds; not a full C++ name resolver."}
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding="utf-8")
    print(json.dumps({"engine_audio_files": len(engine_files), "namespace_violations": len(findings),
                      "header_namespace_imports": len(header_imports)}))
    if args.check and (findings or header_imports):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
