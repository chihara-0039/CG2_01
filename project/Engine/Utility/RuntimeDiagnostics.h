#pragma once
#include <Windows.h>
#include <cstdio>
#include <cstring>

namespace Engine {
namespace RuntimeDiagnostics {
// 例外・Direct3Dエラーだけをローカルへ残す。エラー処理中に動的メモリを確保しない。
inline void Write(const char *source, const char *message) noexcept {
    static SRWLOCK lock = SRWLOCK_INIT;
    AcquireSRWLockExclusive(&lock);
    wchar_t overridePath[2048]{};
    const DWORD lengthOverride = GetEnvironmentVariableW(L"CG2_DIAGNOSTICS_LOG", overridePath, 2048);
    const bool overridden = lengthOverride > 0 && lengthOverride < 2048;
    if (!overridden) {
        CreateDirectoryW(L"logs", nullptr);
    }
    const HANDLE file = CreateFileW(overridden ? overridePath : L"logs/runtime.log", FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                     nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        SYSTEMTIME time{};
        GetLocalTime(&time);
        char prefix[160]{};
        const int length = std::snprintf(prefix, sizeof(prefix), "%04u-%02u-%02u %02u:%02u:%02u [%s] ",
            time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond, source ? source : "Unknown");
        DWORD written = 0;
        if (length > 0) {
            const auto available = static_cast<int>(sizeof(prefix) - 1);
            WriteFile(file, prefix, static_cast<DWORD>(length < available ? length : available), &written, nullptr);
        }
        if (message) {
            WriteFile(file, message, static_cast<DWORD>(strnlen_s(message, 8192)), &written, nullptr);
        }
        WriteFile(file, "\r\n", 2, &written, nullptr);
        CloseHandle(file);
    }
    ReleaseSRWLockExclusive(&lock);
}
}

} // namespace Engine
