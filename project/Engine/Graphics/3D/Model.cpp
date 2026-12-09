#include "Model.h"
#include <array>
#include <string_view>
#include <cassert>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <filesystem>

using namespace Microsoft::WRL;

// OBJを読み込み、描画可能なモデルとして返す。
std::unique_ptr<Model> Model::CreateFromOBJ(DirectXCommon *dxCommon, const std::string &directoryPath,
                                            const std::string &filename, TextureManager *textureManager) {
    std::unique_ptr<Model> model = std::make_unique<Model>();
    model->Initialize(dxCommon, directoryPath, filename, textureManager);
    return model;
}

// 3Dモデルを準備し、初期値と必要なリソースを設定する。
void Model::Initialize(DirectXCommon *dxCommon, const std::string &directoryPath, const std::string &filename,
                       TextureManager *textureManager) {
    // OBJから頂点、法線、UV、インデックス、MTLのテクスチャパスを読み込む。
    LoadObjFile(directoryPath, filename);

    // 頂点がないモデルはGPUバッファを作れないため、描画不能モデルとして早期終了する。
    if (vertices_.empty()) {
        OutputDebugStringA("Error: Model vertices are empty!\n");
        return;
    }

    // CPU側で読み込んだ頂点/インデックスをGPU用バッファへ転送する。
    CreateBuffers(dxCommon);

    // MTLから見つかったテクスチャをTextureManagerへ登録する。
    if (textureManager && !textureFilePath_.empty()) {
        textureHandle_ = textureManager->LoadTexture(textureFilePath_);
    }
}

// OBJの位置・UV・法線・面を読み、頂点列へ展開する。
void Model::LoadObjFile(const std::string &directoryPath, const std::string &filename) {
    textureFilePath_.clear();
    textureHandle_ = 0;
    const std::string fullPath = directoryPath + "/" + filename;
    std::ifstream file(fullPath);
    if (!file.is_open()) {
        const std::string message = "[Recovery] Missing OBJ; using unit box: " + fullPath;
        OutputDebugStringA((message + "\n").c_str());
        CreateRecoveryBox();
        return;
    }

    OutputDebugStringA(("---- Loading: " + fullPath + " ----\n").c_str());

    std::vector<Vector4> positions;
    std::vector<Vector3> normals;
    std::vector<Vector2> texcoords;
    std::unordered_map<std::string, uint32_t> vertexIndexMap;
    std::string line;
    int lineCount = 0;

    vertices_.clear();
    indices_.clear();

    // OBJの項目ごとの読み込み先を束ね、パーサー登録表から同じ入口で処理する。
    struct ParseContext {
        Model &model;
        const std::string &directoryPath;
        std::vector<Vector4> &positions;
        std::vector<Vector3> &normals;
        std::vector<Vector2> &texcoords;
        std::unordered_map<std::string, uint32_t> &vertexIndexMap;
        std::vector<ModelVertexData> &vertices;
        std::vector<uint32_t> &indices;
    };
    ParseContext context{*this,directoryPath,positions,normals,texcoords,vertexIndexMap,vertices_,indices_};
    struct Parser {
        std::string_view keyword;
        void (*read)(ParseContext &, std::stringstream &);
    };
    static constexpr std::array<Parser, 5> parsers{{
        {"v", [](ParseContext &context, std::stringstream &lineStream) {
            // OBJの位置座標。w=1.0を補って同次座標として保持する。
            Vector4 position;
            lineStream >> position.x >> position.y >> position.z;
            position.w = 1.0f;
            context.positions.push_back(position);
        }},
        {"vt", [](ParseContext &context, std::stringstream &lineStream) {
            // OBJとDirectXでV方向が逆なので、読み込み時にYを反転する。
            Vector2 texcoord;
            lineStream >> texcoord.x >> texcoord.y;
            texcoord.y = 1.0f - texcoord.y;
            context.texcoords.push_back(texcoord);
        }},
        {"vn", [](ParseContext &context, std::stringstream &lineStream) {
            Vector3 normal;
            lineStream >> normal.x >> normal.y >> normal.z;
            context.normals.push_back(normal);
        }},
        {"f", [](ParseContext &context, std::stringstream &lineStream) {
            // faceは三角形前提。position/texcoord/normal の組み合わせを1頂点として重複をまとめる。
            for (int faceVertexIndex = 0; faceVertexIndex < 3; faceVertexIndex++) {
                std::string faceVertexToken;
                lineStream >> faceVertexToken;

                auto existing = context.vertexIndexMap.find(faceVertexToken);
                if (existing != context.vertexIndexMap.end()) {
                    context.indices.push_back(existing->second);
                    continue;
                }

                std::stringstream faceVertexStream(faceVertexToken);
                std::string componentIndexText;
                int positionIndex = 0;
                int texcoordIndex = 0;
                int normalIndex = 0;

                std::getline(faceVertexStream, componentIndexText, '/');
                if (!componentIndexText.empty()) {
                    positionIndex = std::stoi(componentIndexText) - 1;
                }
                std::getline(faceVertexStream, componentIndexText, '/');
                if (!componentIndexText.empty()) {
                    texcoordIndex = std::stoi(componentIndexText) - 1;
                }
                std::getline(faceVertexStream, componentIndexText, '/');
                if (!componentIndexText.empty()) {
                    normalIndex = std::stoi(componentIndexText) - 1;
                }

                ModelVertexData vertex;
                vertex.position = context.positions[positionIndex];
                if (texcoordIndex >= 0 && texcoordIndex < static_cast<int>(context.texcoords.size())) {
                    vertex.texcoord = context.texcoords[texcoordIndex];
                }
                if (normalIndex >= 0 && normalIndex < static_cast<int>(context.normals.size())) {
                    vertex.normal = context.normals[normalIndex];
                }

                // OBJは右手座標系、エンジンは左手座標系なのでZ軸を反転する。
                vertex.position.z *= -1.0f;
                vertex.normal.z *= -1.0f;

                const uint32_t newIndex = static_cast<uint32_t>(context.vertices.size());
                context.vertexIndexMap.emplace(faceVertexToken, newIndex);
                context.vertices.push_back(vertex);
                context.indices.push_back(newIndex);
            }
        }},
        {"mtllib", [](ParseContext &context, std::stringstream &lineStream) {
            std::string materialFilename;
            lineStream >> materialFilename;
            context.model.LoadMaterialFile(context.directoryPath, materialFilename);
        }},
    }};

    while (std::getline(file, line)) {
        lineCount++;
        std::stringstream lineStream(line);
        std::string identifier;
        lineStream >> identifier;

        for (const auto &parser : parsers) {
            if (parser.keyword == identifier) {
                parser.read(context, lineStream);
                break;
            }
        }
    }

    const std::string report = "Read Lines: " + std::to_string(lineCount) +
                               ", Parsed Vertices: " + std::to_string(vertices_.size()) +
                               ", Parsed Indices: " + std::to_string(indices_.size()) + "\n";
    OutputDebugStringA(report.c_str());

    if (vertices_.empty()) {
        OutputDebugStringA(("Error: Model vertices are empty! File: " + filename + "\n").c_str());
    }
}

// モデル読み込み失敗時にも形状を確認できる代替ボックスを作る。
void Model::CreateRecoveryBox() {
    // 左手座標系の頂点を直接作るため、OBJ用のZ反転は不要。
    // 素材が失われても衝突やシーン更新の処理はそのまま動作する。
    vertices_.clear();
    indices_.clear();
    textureFilePath_.clear();
    textureHandle_ = 0; // TextureManagerの白テクスチャ
    const Vector3 normals[6] = {{0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
    const Vector4 faces[6][4] = {
        {{-.5f, -.5f, -.5f, 1}, {-.5f, .5f, -.5f, 1}, {.5f, .5f, -.5f, 1}, {.5f, -.5f, -.5f, 1}},
        {{.5f, -.5f, .5f, 1}, {.5f, .5f, .5f, 1}, {-.5f, .5f, .5f, 1}, {-.5f, -.5f, .5f, 1}},
        {{-.5f, -.5f, .5f, 1}, {-.5f, .5f, .5f, 1}, {-.5f, .5f, -.5f, 1}, {-.5f, -.5f, -.5f, 1}},
        {{.5f, -.5f, -.5f, 1}, {.5f, .5f, -.5f, 1}, {.5f, .5f, .5f, 1}, {.5f, -.5f, .5f, 1}},
        {{-.5f, .5f, -.5f, 1}, {-.5f, .5f, .5f, 1}, {.5f, .5f, .5f, 1}, {.5f, .5f, -.5f, 1}},
        {{-.5f, -.5f, .5f, 1}, {-.5f, -.5f, -.5f, 1}, {.5f, -.5f, -.5f, 1}, {.5f, -.5f, .5f, 1}}};
    const Vector2 uv[4] = {{0, 1}, {0, 0}, {1, 0}, {1, 1}};
    for (int face = 0; face < 6; ++face) {
        const uint32_t base = static_cast<uint32_t>(vertices_.size());
        for (int corner = 0; corner < 4; ++corner) {
            ModelVertexData vertex{};
            vertex.position = faces[face][corner];
            vertex.texcoord = uv[corner];
            vertex.normal = normals[face];
            vertices_.push_back(vertex);
        }
        // OBJのZ反転後と同じ巻き順にし、既存PSOのFrontCounterClockwiseに合わせる。
        indices_.insert(indices_.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
    }
}

// モデル描画や変形に使う頂点・定数などのGPUバッファを確保する。
void Model::CreateBuffers(DirectXCommon *dxCommon) {
    auto device = dxCommon->GetDevice();
    const UINT vertexBufferSize = static_cast<UINT>(sizeof(ModelVertexData) * vertices_.size());

    D3D12_HEAP_PROPERTIES heapProps = {D3D12_HEAP_TYPE_UPLOAD, D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
                                       D3D12_MEMORY_POOL_UNKNOWN, 1, 1};
    D3D12_RESOURCE_DESC resourceDesc = {};
    resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    resourceDesc.Width = vertexBufferSize;
    resourceDesc.Height = 1;
    resourceDesc.DepthOrArraySize = 1;
    resourceDesc.MipLevels = 1;
    resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    resourceDesc.SampleDesc.Count = 1;

    // 頂点バッファをUpload Heapに作成し、CPUから直接書き込めるようにする。
    HRESULT resultCode =
        device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &resourceDesc,
                                        D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&vertexBuffer_));

    if (FAILED(resultCode)) {
        assert(false && "Failed to create Vertex Buffer");
        return;
    }

    ModelVertexData *mappedVertexBuffer = nullptr;
    resultCode = vertexBuffer_->Map(0, nullptr, reinterpret_cast<void **>(&mappedVertexBuffer));
    if (SUCCEEDED(resultCode)) {
        std::copy(vertices_.begin(), vertices_.end(), mappedVertexBuffer);
        vertexBuffer_->Unmap(0, nullptr);
    }

    vertexBufferView_.BufferLocation = vertexBuffer_->GetGPUVirtualAddress();
    vertexBufferView_.SizeInBytes = vertexBufferSize;
    vertexBufferView_.StrideInBytes = sizeof(ModelVertexData);

    if (!indices_.empty()) {
        const UINT indexBufferSize = static_cast<UINT>(sizeof(uint32_t) * indices_.size());
        resourceDesc.Width = indexBufferSize;

        resultCode =
            device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &resourceDesc,
                                            D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&indexBuffer_));

        if (FAILED(resultCode)) {
            assert(false && "Failed to create Index Buffer");
            return;
        }

        uint32_t *mappedIndexBuffer = nullptr;
        resultCode = indexBuffer_->Map(0, nullptr, reinterpret_cast<void **>(&mappedIndexBuffer));
        if (SUCCEEDED(resultCode)) {
            std::copy(indices_.begin(), indices_.end(), mappedIndexBuffer);
            indexBuffer_->Unmap(0, nullptr);
        }

        indexBufferView_.BufferLocation = indexBuffer_->GetGPUVirtualAddress();
        indexBufferView_.SizeInBytes = indexBufferSize;
        indexBufferView_.Format = DXGI_FORMAT_R32_UINT;
    }
}

// MTLから色やテクスチャ参照を読み、モデルの材質へ反映する。
void Model::LoadMaterialFile(const std::string &directoryPath, const std::string &filename) {
    const std::string fullPath = directoryPath + "/" + filename;
    std::ifstream file(fullPath);
    if (!file.is_open()) {
        OutputDebugStringA(("Warning: Failed to open material file: " + fullPath + "\n").c_str());
        return;
    }

    std::string line;
    while (std::getline(file, line)) {
        std::stringstream lineStream(line);
        std::string identifier;
        lineStream >> identifier;

        if (identifier == "map_Kd") {
            // map_Kd は拡散反射テクスチャ。現在のModelはこの1枚を描画テクスチャとして使う。
            std::string textureFilename;

            // 元PCの絶対パスがMTLに残っている場合は、同梱画像のbasenameを使う。
            // バックスラッシュも正規化し、空白を含む日本語パスを途中で切らない。
            std::getline(lineStream >> std::ws, textureFilename);
            for (char &character : textureFilename) {
                if (character == '\\') {
                    character = '/';
                }
            }
            if (textureFilename.size() >= 2 && textureFilename.front() == '"' && textureFilename.back() == '"') {
                textureFilename = textureFilename.substr(1, textureFilename.size() - 2);
            }
            const std::filesystem::path directory(directoryPath);
            std::filesystem::path candidate = directory / textureFilename;
            if (!std::filesystem::is_regular_file(candidate)) {
                candidate = directory / std::filesystem::path(textureFilename).filename();
            }
            textureFilePath_ = candidate.string();
            OutputDebugStringA(("Texture from MTL: " + textureFilePath_ + "\n").c_str());
            return;
        }
    }
}

// 渡された頂点列から描画用バッファと材質を準備する。
void Model::InitializeFromVertices(DirectXCommon *dxCommon, const std::vector<ModelVertexData> &vertices,
                                   uint32_t textureHandle) {
    // OBJを介さず、生成済み頂点データからModelを作る。スキニングや手続き型メッシュで使う。
    vertices_ = vertices;
    indices_.clear();
    textureHandle_ = textureHandle;

    if (vertices_.empty()) {
        OutputDebugStringA("Error: Vertices empty in InitializeFromVertices!\n");
        return;
    }

    CreateBuffers(dxCommon);
}

// 更新された頂点列を、描画で参照するバッファへ転送する。
void Model::UpdateVertexBuffer(const std::vector<ModelVertexData> &vertices) {
    // 頂点数は変えず、中身だけ更新する用途。スキニング済み頂点の反映などで使う。
    if (vertices.size() != vertices_.size()) {
        OutputDebugStringA("Warning: Vertex count mismatch in UpdateVertexBuffer!\n");
        vertices_ = vertices;
        return;
    }

    vertices_ = vertices;
    if (!vertexBuffer_) {
        return;
    }

    ModelVertexData *mappedVertexBuffer = nullptr;
    HRESULT resultCode = vertexBuffer_->Map(0, nullptr, reinterpret_cast<void **>(&mappedVertexBuffer));
    if (SUCCEEDED(resultCode)) {
        std::copy(vertices_.begin(), vertices_.end(), mappedVertexBuffer);
        vertexBuffer_->Unmap(0, nullptr);
    }
}

// 3Dモデルの表示対象を選び、描画コマンドを記録する。
void Model::Draw(ID3D12GraphicsCommandList *commandList) {
    // バッファがないモデルは描画できないため、何もせず戻る。
    if (!vertexBuffer_) {
        return;
    }

    commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);
    if (indexBuffer_ && !indices_.empty()) {
        commandList->IASetIndexBuffer(&indexBufferView_);
        commandList->DrawIndexedInstanced(UINT(indices_.size()), 1, 0, 0, 0);
    } else {
        commandList->DrawInstanced(UINT(vertices_.size()), 1, 0, 0);
    }
}

// 同じモデルを複数の変換でまとめて描き、描画呼び出しを減らす。
void Model::DrawInstanced(ID3D12GraphicsCommandList *commandList, UINT instanceCount) {
    if (!vertexBuffer_ || instanceCount == 0) {
        return;
    }

    commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);
    if (indexBuffer_ && !indices_.empty()) {
        commandList->IASetIndexBuffer(&indexBufferView_);
        commandList->DrawIndexedInstanced(UINT(indices_.size()), instanceCount, 0, 0, 0);
    } else {
        commandList->DrawInstanced(UINT(vertices_.size()), instanceCount, 0, 0);
    }
}
