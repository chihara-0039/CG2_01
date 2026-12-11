#pragma once
#include <Windows.h>
#include <format>
#include <stdexcept>

namespace Engine {
// assertの有無に依存せず、APIの失敗を操作名とHRESULT付きで呼出元へ伝える。
inline void CheckHResult(HRESULT result, const char *operation) {
    if (FAILED(result)) {
        throw std::runtime_error(
            std::format("{} failed: HRESULT=0x{:08X}", operation, static_cast<unsigned long>(result)));
    }
}
} // namespace Engine
