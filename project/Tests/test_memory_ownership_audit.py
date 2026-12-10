"""Exercise allocation detection and the assignment's intentional exceptions."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Tools"))
from AuditMemoryOwnership import inspect_source


class MemoryOwnershipAuditTests(unittest.TestCase):
    def test_scalar_array_and_placement_allocation(self):
        """通常・配列・配置形式も、直接確保として漏れなく検出する。"""
        code = b"void f() { auto a = new int; auto b = new int[3]; auto c = new (storage) Item; delete a; delete[] b; }"
        self.assertEqual([x["kind"] for x in inspect_source(code)],
                         ["new_expression"] * 3 + ["delete_expression"] * 2)

    def test_library_ownership_and_deleted_functions_are_allowed(self):
        """正当な所有方法やコピー禁止宣言を誤って違反にしない。"""
        code = b'''
            // new int; delete pointer;
            struct Item { Item(const Item&) = delete; };
            void f() {
                const char *text = "new int; delete pointer;";
                const char *raw = R"(new int; delete pointer;)";
                auto owned = std::make_unique<Item>();
                auto borrowed = owned.get();
                auto shared = std::make_shared<Item>();
                resource->Map(0, nullptr, &data);
            }
        '''
        self.assertEqual(inspect_source(code), [])

    def test_direct_allocation_calls(self):
        """演算子の直接呼出しやC形式への置換でも手動管理を見逃さない。"""
        code = b"void f() { auto p = ::operator new(8); ::operator delete(p); auto q = std::malloc(8); free(q); }"
        self.assertEqual(len(inspect_source(code)), 4)

    def test_macro_bodies_and_lines(self):
        """マクロに隠した確保を検出し、元の行を報告する。"""
        code = b"#define ALLOC(T) new T\n#define RELEASE(p) delete (p)\n#define TEXT \"new int\"\n"
        findings = inspect_source(code)
        self.assertEqual([(x["line"], x["kind"]) for x in findings],
                         [(1, "macro_new_expression"), (2, "macro_delete_expression")])


if __name__ == "__main__":
    unittest.main()
