#include "LevelDataLoader.h"
#include "MathConstants.h"

#include "json.hpp"

#include <cassert>
#include <array>
#include <exception>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {
using Json = nlohmann::json;

constexpr float kDegreesToRadians = Engine::Math::kPi / 180.0f;

// JSON配列を3成分のベクトルへ変換し、足りない要素を補う。
Engine::Vector3 ReadVector3Array(const Json &value, const Engine::Vector3 &fallback) {
    if (!value.is_array() || value.size() < 3) {
        return fallback;
    }

    return {value.at(0).get<float>(), value.at(1).get<float>(), value.at(2).get<float>()};
}

// テキストの前後にある空白を除き、値の比較と読み取りをそろえる。
std::string Trim(const std::string &text) {
    const size_t begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) {
        return "";
    }
    const size_t end = text.find_last_not_of(" \t\r\n");
    return text.substr(begin, end - begin + 1);
}

// 行頭のタブ数を数え、テキスト形式の親子階層を判定する。
int CountIndentTabs(const std::string &line) {
    int count = 0;
    while (count < static_cast<int>(line.size()) && line[count] == '\t') {
        ++count;
    }
    return count;
}

Engine::Vector3 ConvertBlenderVector(const Engine::Vector3 &value) {
    return {value.x, value.z, value.y};
}

// Blenderの角度表現を、エンジンで使う回転値へ変換する。
Engine::Vector3 ConvertBlenderEulerDegrees(const Engine::Vector3 &degrees) {
    const Engine::Vector3 radians = {degrees.x * kDegreesToRadians, degrees.y * kDegreesToRadians,
                                     degrees.z * kDegreesToRadians};
    return {-radians.x, -radians.z, radians.y};
}

// Blenderから出力された位置・回転・拡縮を読み取る。
Engine::Transform ReadBlenderTransform(const Json &object) {
    Engine::Transform transform = {{1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};

    if (!object.contains("transform") || !object.at("transform").is_object()) {
        return transform;
    }

    const Json &source = object.at("transform");
    const Engine::Vector3 translation =
        ReadVector3Array(source.value("translation", Json::array()), transform.translate);
    const Engine::Vector3 rotation = ReadVector3Array(source.value("rotation", Json::array()), transform.rotate);
    const Engine::Vector3 scaling = ReadVector3Array(source.value("scaling", Json::array()), transform.scale);

    // Blender is Z-up while this game uses Y-up.
    // Mapping follows the assignment slides:
    //   game X <- Blender X
    //   game Y <- Blender Z
    //   game Z <- Blender Y
    transform.translate = {translation.x, translation.z, translation.y};
    // PythonアドオンはBlenderのEuler角を「度」でJSONへ出力する。
    // Object3dは「ラジアン」を要求するため、軸入れ替えと同時に単位も変換する。
    transform.rotate = {-rotation.x * kDegreesToRadians, -rotation.z * kDegreesToRadians,
                        rotation.y * kDegreesToRadians};
    transform.scale = {scaling.x, scaling.z, scaling.y};
    return transform;
}

// JSONの当たり判定設定を、レベル用の衝突データへ変換する。
LevelColliderData ReadColliderFromJson(const Json &object) {
    LevelColliderData collider;
    if (!object.contains("collider")) {
        return collider;
    }

    if (object.at("collider").is_string()) {
        collider.enabled = true;
        collider.type = object.at("collider").get<std::string>();
    } else if (object.at("collider").is_object()) {
        const Json &source = object.at("collider");
        collider.enabled = true;
        collider.type = source.value("type", "BOX");
        collider.center =
            ConvertBlenderVector(ReadVector3Array(source.value("center", Json::array()), collider.center));
        collider.size = ConvertBlenderVector(ReadVector3Array(source.value("size", Json::array()), collider.size));
    }

    return collider;
}

LevelSpawnPointData ReadSpawnPointFromJson(const Json &object);

// 点へ変換行列を適用し、変換後の座標を求める。
Engine::Vector3 TransformPoint(const Engine::Vector3 &point, const Engine::Transform &transform) {
    const Engine::Matrix4x4 matrix =
        Engine::Math::MakeAffineMatrix(transform.scale, transform.rotate, transform.translate);
    return {point.x * matrix.m[0][0] + point.y * matrix.m[1][0] + point.z * matrix.m[2][0] + matrix.m[3][0],
            point.x * matrix.m[0][1] + point.y * matrix.m[1][1] + point.z * matrix.m[2][1] + matrix.m[3][1],
            point.x * matrix.m[0][2] + point.y * matrix.m[1][2] + point.z * matrix.m[2][2] + matrix.m[3][2]};
}

// 親と子の移動・回転・拡縮を合成する。
Engine::Transform ComposeTransform(const Engine::Transform &parent, const Engine::Transform &local) {
    Engine::Transform world = {};

    // This engine stores Object3d transforms as separate scale / Euler rotation / translation values.
    // For level placement we keep that format and bake parent influence into the child at load time.
    world.scale = {parent.scale.x * local.scale.x, parent.scale.y * local.scale.y, parent.scale.z * local.scale.z};
    world.rotate = {parent.rotate.x + local.rotate.x, parent.rotate.y + local.rotate.y,
                    parent.rotate.z + local.rotate.z};
    world.translate = TransformPoint(local.translate, parent);
    return world;
}

// JSONの親子階層をたどり、レベルオブジェクトを再帰的に読み取る。
LevelObjectData ReadObjectRecursive(const Json &object, const Engine::Transform &parentTransform) {
    assert(object.is_object());
    assert(object.contains("type"));

    LevelObjectData result;
    result.type = object.at("type").get<std::string>();
    result.name = object.value("name", result.type);
    result.fileName = object.value("file_name", "");
    result.disabled = object.value("disabled", false);
    result.collider = ReadColliderFromJson(object);
    result.spawnPoint = ReadSpawnPointFromJson(object);
    result.transform = ComposeTransform(parentTransform, ReadBlenderTransform(object));

    if (object.contains("children") && object.at("children").is_array()) {
        const Json &children = object.at("children");
        result.children.reserve(children.size());
        for (const Json &child : children) {
            if (!child.is_object() || !child.contains("type")) {
                continue;
            }
            result.children.push_back(ReadObjectRecursive(child, result.transform));
        }
    }

    return result;
}

// テキスト行の数値を3成分のベクトルとして取り出す。
bool ReadVector3FromLine(const std::string &line, const std::string &prefix, Engine::Vector3 &outValue) {
    std::istringstream stream(line);
    std::string token;
    stream >> token;
    if (token != prefix) {
        return false;
    }

    return static_cast<bool>(stream >> outValue.x >> outValue.y >> outValue.z);
}

// テキスト行から、キーに対応する文字列の値を取り出す。
std::string ReadTextValueFromLine(const std::string &line, const std::string &prefix) {
    if (line.rfind(prefix + " ", 0) != 0) {
        return "";
    }

    return Trim(line.substr(prefix.size() + 1));
}

bool ReadBoolText(const std::string &value) {
    return value == "1" || value == "true" || value == "True" || value == "TRUE" || value == "yes" || value == "Yes" ||
           value == "ON" || value == "on";
}

// JSONから、プレイヤーの開始位置と向きを読み取る。
LevelSpawnPointData ReadSpawnPointFromJson(const Json &object) {
    LevelSpawnPointData spawnPoint;
    if (!object.contains("spawn_point")) {
        return spawnPoint;
    }

    if (object.at("spawn_point").is_string()) {
        spawnPoint.enabled = true;
        spawnPoint.type = object.at("spawn_point").get<std::string>();
    } else if (object.at("spawn_point").is_object()) {
        const Json &source = object.at("spawn_point");
        spawnPoint.enabled = source.value("enabled", true);
        spawnPoint.type = source.value("type", "Player");
    } else if (object.at("spawn_point").is_boolean()) {
        spawnPoint.enabled = object.at("spawn_point").get<bool>();
        spawnPoint.type = "Player";
    }

    return spawnPoint;
}

// テキスト形式の各項目を、共通の照合・変換の入口へ登録する。
void ApplySceneProperty(const std::string &line, LevelObjectData &object, Engine::Transform &transform) {
    using Apply =
        void (*)(LevelObjectData &, Engine::Transform &, const std::string &, const Engine::Vector3 &, const char *);
    struct Property { const char *key; bool vector; Apply apply; };
    static constexpr Apply kDisabled = [](LevelObjectData &o, Engine::Transform &, const std::string &line,
                                          const Engine::Vector3 &, const char *key) {
        o.disabled = ReadBoolText(ReadTextValueFromLine(line,key));
    };
    static constexpr Apply kSpawn = [](LevelObjectData &o, Engine::Transform &, const std::string &line,
                                       const Engine::Vector3 &, const char *key) {
        const auto value = ReadTextValueFromLine(line,key);
        o.spawnPoint.enabled = true;
        o.spawnPoint.type = value.empty() ? "Player" : value;
    };
    static constexpr std::array<Property, 11> kProperties{{
        {"T", true,
         [](LevelObjectData &, Engine::Transform &t, const std::string &, const Engine::Vector3 &v, const char *) {
             t.translate = ConvertBlenderVector(v);
         }},
        {"R", true,
         [](LevelObjectData &, Engine::Transform &t, const std::string &, const Engine::Vector3 &v, const char *) {
             t.rotate = ConvertBlenderEulerDegrees(v);
         }},
        {"S", true,
         [](LevelObjectData &, Engine::Transform &t, const std::string &, const Engine::Vector3 &v, const char *) {
             t.scale = ConvertBlenderVector(v);
         }},
        {"N", false,
         [](LevelObjectData &o, Engine::Transform &, const std::string &line, const Engine::Vector3 &,
            const char *key) {
             o.fileName = ReadTextValueFromLine(line, key);
             o.name = o.fileName.empty() ? o.name : o.fileName;
         }},
        {"C", false,
         [](LevelObjectData &o, Engine::Transform &, const std::string &line, const Engine::Vector3 &,
            const char *key) {
             o.collider.enabled = true;
             o.collider.type = ReadTextValueFromLine(line, key);
         }},
        {"CC", true,
         [](LevelObjectData &o, Engine::Transform &, const std::string &, const Engine::Vector3 &v, const char *) {
             o.collider.center = ConvertBlenderVector(v);
             o.collider.enabled = true;
         }},
        {"CS", true,
         [](LevelObjectData &o, Engine::Transform &, const std::string &, const Engine::Vector3 &v, const char *) {
             o.collider.size = ConvertBlenderVector(v);
             o.collider.enabled = true;
         }},
        {"D", false, kDisabled},
        {"DISABLED", false, kDisabled},
        {"SP", false, kSpawn},
        {"SPAWN", false, kSpawn},
    }};
    for (const auto &property : kProperties) {
        Engine::Vector3 value{};
        const bool matches = property.vector ? ReadVector3FromLine(line,property.key,value)
                                             : line.rfind(std::string(property.key)+" ",0) == 0;
        if (matches) {
            property.apply(object,transform,line,value,property.key);
            return;
        }
    }
}

// シーンの親子構造と変換を引き継ぎ、オブジェクト一覧へ展開する。
LevelObjectData ReadSceneObjectRecursive(const std::vector<std::string> &lines, size_t &index, int level,
                                         const Engine::Transform &parentTransform) {

    LevelObjectData result;
    result.type = Trim(lines[index].substr(level));
    result.name = result.type;

    Engine::Transform localTransform = {{1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};

    ++index;
    while (index < lines.size()) {
        const int indent = CountIndentTabs(lines[index]);
        if (indent < level) {
            break;
        }
        if (indent > level) {
            break;
        }

        const std::string line = Trim(lines[index]);
        if (line == "END") {
            ++index;
            break;
        }

        ApplySceneProperty(line, result, localTransform);

        ++index;
    }

    result.transform = ComposeTransform(parentTransform, localTransform);

    while (index < lines.size()) {
        const int childIndent = CountIndentTabs(lines[index]);
        if (childIndent <= level) {
            break;
        }
        result.children.push_back(ReadSceneObjectRecursive(lines, index, childIndent, result.transform));
    }

    return result;
}

// テキスト形式の外部シーンを読み、モデル・変換・階層を復元する。
bool LoadSceneText(const std::string &filePath, LevelData &outLevelData, std::string *outStatus) {
    std::ifstream file(filePath);
    if (!file.is_open()) {
        if (outStatus) {
            *outStatus = "Scene load failed: cannot open file.";
        }
        return false;
    }

    std::vector<std::string> lines;
    std::string line;
    while (std::getline(file, line)) {
        if (!Trim(line).empty()) {
            lines.push_back(line);
        }
    }

    if (lines.empty() || Trim(lines.front()) != "SCENE") {
        if (outStatus) {
            *outStatus = "Scene load failed: invalid .scene header.";
        }
        return false;
    }

    outLevelData.name = std::filesystem::path(filePath).stem().string();
    const Engine::Transform rootTransform = {{1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};

    size_t index = 1;
    while (index < lines.size()) {
        const int level = CountIndentTabs(lines[index]);
        outLevelData.objects.push_back(ReadSceneObjectRecursive(lines, index, level, rootTransform));
    }

    if (outStatus) {
        *outStatus = "Scene loaded: " + filePath;
    }
    return true;
}
} // namespace

bool LevelDataLoader::Load(const std::string &filePath, LevelData &outLevelData, std::string *outStatus) {
    outLevelData = {};

    const std::filesystem::path path(filePath);
    if (path.extension() == ".scene") {
        return LoadSceneText(filePath, outLevelData, outStatus);
    }

    try {
        std::ifstream file(filePath);
        if (!file.is_open()) {
            if (outStatus) {
                *outStatus = "Level load failed: cannot open file.";
            }
            return false;
        }

        Json deserialized;
        file >> deserialized;

        if (!deserialized.is_object() || !deserialized.contains("name") || !deserialized.contains("objects") ||
            !deserialized.at("objects").is_array()) {
            if (outStatus) {
                *outStatus = "Level load failed: invalid level json format.";
            }
            return false;
        }

        outLevelData.name = deserialized.at("name").get<std::string>();
        const Json &objects = deserialized.at("objects");
        outLevelData.objects.reserve(objects.size());
        const Engine::Transform rootTransform = {{1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};

        for (const Json &object : objects) {
            if (!object.is_object() || !object.contains("type")) {
                if (outStatus) {
                    *outStatus = "Level load failed: object without type.";
                }
                return false;
            }
            outLevelData.objects.push_back(ReadObjectRecursive(object, rootTransform));
        }

        if (outStatus) {
            *outStatus = "Level loaded: " + filePath;
        }
        return true;
    } catch (const std::exception &e) {
        if (outStatus) {
            *outStatus = std::string("Level load failed: ") + e.what();
        }
        return false;
    }
}
