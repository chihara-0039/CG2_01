#pragma once
#include <string>
#include <Windows.h>

// 自動検証や録画に使う環境変数を、安全な文字列として取得する。
inline std::string CaptureEnvironment(const char *name) {
    char value[32768]{};
    const DWORD length = GetEnvironmentVariableA(name, value, sizeof(value));
    return length && length < sizeof(value) ? std::string(value) : std::string{};
}
