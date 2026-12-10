"""Test namespace boundaries and intentional external declarations."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Tools"))
from AuditEngineNamespace import inspect_source


class EngineNamespaceAuditTests(unittest.TestCase):
    def test_owned_types_and_nested_helpers(self):
        """専用名前空間の型と匿名ヘルパーを許可する。"""
        result = inspect_source(b'#include <vector>\nnamespace Engine { struct Vector3 {}; namespace { int helper(); } }', True)
        self.assertEqual(result["outside_engine"], [])
        self.assertEqual(result["nested_includes"], [])

    def test_global_declarations_are_rejected(self):
        """クラスだけでなく、関数・変数・既存の別名前空間の残存も検出する。"""
        result = inspect_source(b'struct Vector3 {}; void Tick(); int count; namespace Math { int Lerp(); }')
        self.assertGreaterEqual(len(result["outside_engine"]), 4)

    def test_header_imports_and_wrapped_includes(self):
        """SDKを囲い込むincludeや、ヘッダーからのusing指令を検出する。"""
        result = inspect_source(b'namespace Engine {\n#include <vector>\nusing namespace std;\n}', True)
        self.assertEqual(len(result["nested_includes"]), 1)
        self.assertEqual(len(result["header_namespace_imports"]), 1)

    def test_external_imgui_declaration_is_explicit(self):
        """外部関数の例外は指定したソースだけに限定する。"""
        source = b'extern long ImGui_ImplWin32_WndProcHandler(); namespace Engine { struct WinApp {}; }'
        self.assertEqual(len(inspect_source(source)["outside_engine"]), 1)
        self.assertEqual(inspect_source(source, allow_imgui_declaration=True)["outside_engine"], [])


if __name__ == "__main__":
    unittest.main()
