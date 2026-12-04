#pragma once
#include <filesystem>
#include <string>

// 編集ツール内で共有するパスの解釈。ファイルを読み書きしない。
namespace EditorAssetPaths {
// 資産のパスから、一覧に表示するファイル名を取り出す。
inline std::string GetDisplayFileName(const std::string &path, const std::string &fallback) {
    if (path == "Default") {
        return fallback;
    }

    std::filesystem::path filePath(path);
    std::string fileName = filePath.filename().string();
    return fileName.empty() ? fallback : fileName;
}
// モデルの参照先を、ディレクトリとファイル名へ分ける。
inline bool SplitModelPath(const std::string &fullPath, std::string &directory, std::string &fileName) {
    if (fullPath.empty() || fullPath == "Default") {
        return false;
    }

    std::filesystem::path path(fullPath);
    directory = path.parent_path().generic_string();
    fileName = path.filename().generic_string();
    return !directory.empty() && !fileName.empty();
}
}
