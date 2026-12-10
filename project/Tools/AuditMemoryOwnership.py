"""Detect manual heap allocation in authored C++ without flagging deleted functions.

Third-party code is outside this assignment. ComPtr and persistent Map pointers
are not heap allocation expressions and must be reviewed by resource lifetime.
"""
import argparse
import json
import re
from pathlib import Path

from AuditSourceStyle import PARSER, ROOT, sources, walk


def inspect_source(data, inspect_macros=True):
    """コメント・文字列・コピー禁止宣言を除き、手動確保と解放の構文を検出する。"""
    findings = []
    for node in walk(PARSER.parse(data).root_node):
        kind = node.type
        if kind == "call_expression":
            function = node.child_by_field_name("function")
            if function is None:
                continue
            name = data[function.start_byte:function.end_byte].decode("utf-8")
            if re.fullmatch(r"(?:::|std::)?(?:malloc|calloc|realloc|free)", name):
                kind = "manual_heap_call"
            elif re.fullmatch(r"(?:::|std::)?operator\s+(?:new|delete)(?:\s*\[\s*\])?", name):
                kind = "manual_heap_call"
        if kind in {"new_expression", "delete_expression", "manual_heap_call"}:
            findings.append({"line": node.start_point.row + 1, "kind": kind,
                             "text": data[node.start_byte:node.end_byte].decode("utf-8")})
        elif inspect_macros and kind == "preproc_arg":
            # マクロ本体もC++文として解析し、記号の単純検索による誤検出を避ける。
            body = data[node.start_byte:node.end_byte].replace(b"\\\r\n", b" \r\n").replace(b"\\\n", b" \n")
            wrapped = b"void AuditMacro() {\n" + body + b";\n}"
            for finding in inspect_source(wrapped, inspect_macros=False):
                findings.append({**finding, "line": node.start_point.row + finding["line"] - 1,
                                 "kind": "macro_" + finding["kind"]})
    return findings


def main():
    """自作C++全体を検査し、CIとローカルで同じ違反判定を使用する。"""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    files = [path for path in sources() if path.suffix in {".cpp", ".h", ".hpp"}]
    findings = []
    for path in files:
        findings.extend({"file": path.relative_to(ROOT).as_posix(), **finding}
                        for finding in inspect_source(path.read_bytes()))
    result = {"scope": "authored C++ only; externals and third_party excluded",
              "files": len(files), "violations": findings,
              "notes": ["Deleted functions (= delete), comments and string literals are allowed.",
                        "Library allocation through make_unique/make_shared/ComPtr is allowed.",
                        "Map pointers borrow resource storage; persistent Map does not require Unmap.",
                        "Syntax audit; not a preprocessor expansion or general memory-leak proof."]}
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding="utf-8")
    print(json.dumps({"files": len(files), "manual_heap_operations": len(findings)}))
    if args.check and findings:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
