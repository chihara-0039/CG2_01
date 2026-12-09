#include "DirectXCommon.h"
#include "WinApp.h"
#include "LifecycleTrace.h"
#include "RuntimeDiagnostics.h"
#include <vector>
#include <cassert>
#include <format>
#include <thread>
#include <stdexcept>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <iterator>
#include <cstdlib>

#include "externals/imgui/imgui.h"
#include "externals/imgui/imgui_impl_win32.h"
#include "externals/imgui/imgui_impl_dx12.h"

using namespace Microsoft::WRL;

// 保持するGPU資源と参照を解放する。
DirectXCommon::~DirectXCommon() {
    if (diagnosticQueue_ && diagnosticRegistered_) {
        diagnosticQueue_->UnregisterMessageCallback(diagnosticCookie_);
    }
    if (frameTimer_) {
        CloseHandle(frameTimer_);
    }
}

namespace {
// デバイス喪失時だけ、GPUが最後に処理した命令とページフォルトを保存する。
void RecordDeviceRemoval(ID3D12Device *device) {
    Microsoft::WRL::ComPtr<ID3D12DeviceRemovedExtendedData1> dred;
    if (!device || FAILED(device->QueryInterface(IID_PPV_ARGS(&dred)))) {
        return;
    }
    D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT1 breadcrumbs{};
    const HRESULT breadcrumbResult = dred->GetAutoBreadcrumbsOutput1(&breadcrumbs);
    if (SUCCEEDED(breadcrumbResult)) {
        int count = 0;
        for (auto *node = breadcrumbs.pHeadAutoBreadcrumbNode; node && count < 16; node = node->pNext, ++count) {
            const UINT completed = node->pLastBreadcrumbValue ? *node->pLastBreadcrumbValue : 0;
            char message[256]{};
            char name[128] = "unnamed";
            if (node->pCommandListDebugNameA) {
                std::snprintf(name, sizeof(name), "%s", node->pCommandListDebugNameA);
            } else if (node->pCommandListDebugNameW) {
                WideCharToMultiByte(CP_UTF8, 0, node->pCommandListDebugNameW, -1, name, sizeof(name), nullptr, nullptr);
            }
            const UINT last = completed > 0 && completed <= node->BreadcrumbCount && node->pCommandHistory
                                  ? static_cast<UINT>(node->pCommandHistory[completed - 1]) : 0;
            std::snprintf(message, sizeof(message), "commands=%u/%u lastOperation=%u list=%s", completed,
                node->BreadcrumbCount, last, name);
            RuntimeDiagnostics::Write("GPU breadcrumb", message);
        }
    }
    D3D12_DRED_PAGE_FAULT_OUTPUT1 fault{};
    const HRESULT faultResult = dred->GetPageFaultAllocationOutput1(&fault);
    // 外部リセットでは履歴を取得できない場合もある。空の履歴と取得失敗を区別して残す。
    char status[192]{};
    std::snprintf(status, sizeof(status), "breadcrumbQuery=0x%08X hasHistory=%u pageFaultQuery=0x%08X",
        static_cast<unsigned>(breadcrumbResult), breadcrumbs.pHeadAutoBreadcrumbNode ? 1u : 0u,
        static_cast<unsigned>(faultResult));
    RuntimeDiagnostics::Write("GPU diagnostics", status);
    if (SUCCEEDED(faultResult) && fault.PageFaultVA != 0) {
        char message[128]{};
        std::snprintf(message, sizeof(message), "address=0x%llX", fault.PageFaultVA);
        RuntimeDiagnostics::Write("GPU page fault", message);
    }
}
// 通常の計測は600フレーム。長時間の安定性確認時だけ環境変数で延長する。
size_t PerformanceSampleTarget() {
    static const size_t target = [] {
        char text[16]{};
        const DWORD length = GetEnvironmentVariableA("CG2_PERF_FRAMES", text, sizeof(text));
        if (length == 0 || length >= sizeof(text)) {
            return size_t{600};
        }
        char *end = nullptr;
        const auto count = std::strtoul(text, &end, 10);
        return end == text + length && count >= 60 && count <= 18000 ? static_cast<size_t>(count) : size_t{600};
    }();
    return target;
}
// デバッグ停止の原因となるDirect3Dエラーを、その場で保存する。停止設定は変更しない。
void CALLBACK RecordGraphicsError(D3D12_MESSAGE_CATEGORY, D3D12_MESSAGE_SEVERITY severity,
                                  D3D12_MESSAGE_ID, LPCSTR description, void *) {
    if (severity == D3D12_MESSAGE_SEVERITY_ERROR || severity == D3D12_MESSAGE_SEVERITY_CORRUPTION) {
        RuntimeDiagnostics::Write("Direct3D", description);
    }
}
// シェーダー名・設定から、コンパイル済みバイナリの保存先を決める。
std::filesystem::path MakeShaderCachePath(const std::filesystem::path &absolutePath, const wchar_t *profile) {
    const std::wstring profileName = profile ? profile : L"unknown";
    // stashから戻した古いcsoは更新日時だけ新しくなる場合がある。
    // 本体と同じフォルダの共通ヘッダーの内容もキーへ含め、誤再利用を防ぐ。
    std::vector<std::filesystem::path> sources{absolutePath};
    for (const auto &entry : std::filesystem::directory_iterator(absolutePath.parent_path())) {
        if (entry.is_regular_file() && entry.path().extension() == L".hlsli") {
            sources.push_back(entry.path());
        }
    }
    std::sort(sources.begin(), sources.end());
    std::wstring contentKey;
    for (const auto &source : sources) {
        std::ifstream input(source, std::ios::binary);
        if (!input) {
            throw std::runtime_error("Cannot read shader source for cache validation");
        }
        const std::string content((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
        contentKey += L"|" + source.filename().wstring() + L":" + std::to_wstring(std::hash<std::string>{}(content));
    }
    const size_t hash = std::hash<std::wstring>{}(absolutePath.wstring() + L"|" + profileName + contentKey);
    const std::wstring cacheName =
        absolutePath.stem().wstring() + L"_" + profileName + L"_" + std::format(L"{:016x}", hash) + L".cso";
    return absolutePath.parent_path() / L"Compiled" / cacheName;
}

// ソースと依存ファイルの更新時刻を調べ、キャッシュを再利用できるか判定する。
bool IsShaderCacheFresh(const std::filesystem::path &sourcePath, const std::filesystem::path &cachePath) {
    std::error_code ec;
    if (!std::filesystem::exists(cachePath, ec)) {
        return false;
    }

    const auto sourceTime = std::filesystem::last_write_time(sourcePath, ec);
    if (ec) {
        return false;
    }

    const auto cacheTime = std::filesystem::last_write_time(cachePath, ec);
    if (ec) {
        return false;
    }

    return cacheTime >= sourceTime;
}

// キャッシュのバイナリを読み、DXCから扱えるシェーダーブロブへ戻す。
ComPtr<IDxcBlob> LoadCachedShaderBlob(IDxcUtils *dxcUtils, const std::filesystem::path &cachePath) {
    ComPtr<IDxcBlobEncoding> cachedEncoding;
    HRESULT hr = dxcUtils->LoadFile(cachePath.wstring().c_str(), nullptr, &cachedEncoding);
    if (FAILED(hr)) {
        return nullptr;
    }

    ComPtr<IDxcBlob> cachedBlob;
    cachedEncoding.As(&cachedBlob);
    return cachedBlob;
}

// コンパイル結果を保存し、次回起動のシェーダー生成を省く。
void SaveCachedShaderBlob(const std::filesystem::path &cachePath, IDxcBlob *shaderBlob) {
    if (!shaderBlob) {
        return;
    }

    std::error_code ec;
    std::filesystem::create_directories(cachePath.parent_path(), ec);
    if (ec) {
        return;
    }

    std::ofstream file(cachePath, std::ios::binary);
    if (!file) {
        return;
    }

    file.write(static_cast<const char *>(shaderBlob->GetBufferPointer()),
               static_cast<std::streamsize>(shaderBlob->GetBufferSize()));
}
}

// DirectXのデバイス・描画先・同期を準備し、初期値と必要なリソースを設定する。
void DirectXCommon::Initialize(WinApp *winApp) {
    assert(winApp);
    winApp_ = winApp;

    InitializeFixFPS();
    InitializeDevice();
    LifecycleTrace::Mark("dx-device");
    InitializeCommand();
    InitializeSwapChain();
    LifecycleTrace::Mark("dx-swapchain");
    InitializeRenderTargetView();
    InitializeDepthStencilView();
    InitializeFence();
    LifecycleTrace::Mark("dx-targets");
    InitializeDXC();
    LifecycleTrace::Mark("dx-compiler");
    InitializePerformanceCapture();

#ifdef USE_IMGUI

    // --- ImGuiの初期化 ---
    // 1. Context作成
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();

    // 日本語の標準範囲だけでは「掴」などの漢字や矢印が欠けるため、UI用の範囲を含める。
    // フォント構築まで参照されるので、範囲配列は静的に保持する。
    static const ImWchar uiGlyphRanges[] = {
        0x0020, 0x00FF, 0x2000, 0x27FF, 0x3000, 0x31FF, 0x4E00, 0x9FFF, 0xFF00, 0xFFEF, 0,
    };
    ImGuiIO &imguiIO = ImGui::GetIO();
    ImFont *japaneseFont =
        imguiIO.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/meiryo.ttc", 16.0f, nullptr, uiGlyphRanges);

    // Windows側でフォントが削除・変更されていても、ImGui自体は起動できるようにする。
    if (japaneseFont != nullptr) {
        imguiIO.FontDefault = japaneseFont;
    } else {
        imguiIO.Fonts->AddFontDefault();
    }

    LifecycleTrace::Mark("dx-imgui-font");
    // 2. Win32バックエンドの初期化
    ImGui_ImplWin32_Init(winApp_->GetHwnd());
    ImGui_ImplWin32_SetLogicalDisplaySize(
        ImVec2(static_cast<float>(WinApp::kWindowWidth), static_cast<float>(WinApp::kWindowHeight)));

    // 3. DX12用SRVヒープの作成 (ImGuiのフォントテクスチャ用)
    imguiSrvManager_.Initialize(this, kMaxImGuiSrvDescriptors);
    const uint32_t fontSrvIndex = imguiSrvManager_.Allocate();
    assert(fontSrvIndex == 0);

    // 4. DX12バックエンドの初期化
    ImGui_ImplDX12_Init(device_.Get(),
                        2,                          // バックバッファ数
                        DXGI_FORMAT_R8G8B8A8_UNORM, // swapChainDesc.Formatと合わせる
                        imguiSrvManager_.GetDescriptorHeap(), imguiSrvManager_.GetCPUDescriptorHandle(fontSrvIndex),
                        imguiSrvManager_.GetGPUDescriptorHandle(fontSrvIndex));

#endif
}

// 使用可能なGPUを探し、DirectX 12デバイスを作成する。
void DirectXCommon::InitializeDevice() {
    // リセットの再発時に、GPU側の停止位置をRelease版でも取得できるようにする。
    ComPtr<ID3D12DeviceRemovedExtendedDataSettings> dredSettings;
    if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&dredSettings)))) {
        dredSettings->SetAutoBreadcrumbsEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
        dredSettings->SetPageFaultEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
    }
    // DXGIファクトリーの生成
#if !defined(NDEBUG) || defined(ENABLE_D3D12_DEBUG_LAYER)
    ComPtr<ID3D12Debug1> debugController = nullptr;
    if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController)))) {
        debugController->EnableDebugLayer();
        // GPU Based Validationは起動時のPSO作成や実行時検証がかなり重い。
        // 必要な調査時だけTRUEに戻す。
        wchar_t validation[2]{};
        const bool gpuValidation = GetEnvironmentVariableW(L"CG2_GPU_VALIDATION", validation, 2) == 1 && validation[0] == L'1';
        debugController->SetEnableGPUBasedValidation(gpuValidation);
        RuntimeDiagnostics::Write("Graphics validation", gpuValidation ? "debug layer + GPU validation enabled" : "debug layer enabled");
    } else {
        RuntimeDiagnostics::Write("Graphics validation", "debug interface unavailable");
    }
#endif

    HRESULT hr = CreateDXGIFactory(IID_PPV_ARGS(&dxgiFactory_));
    CheckGraphicsResult(hr, "Create DXGI factory");

    // アダプターの列挙とデバイス生成
    ComPtr<IDXGIAdapter4> useAdapter = nullptr;
    for (UINT i = 0;; ++i) {
        hr = dxgiFactory_->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                                                     IID_PPV_ARGS(&useAdapter));
        if (hr == DXGI_ERROR_NOT_FOUND) {
            break;
        }
        CheckGraphicsResult(hr, "Enumerate graphics adapter");
        DXGI_ADAPTER_DESC3 adapterDesc{};
        hr = useAdapter->GetDesc3(&adapterDesc);
        if (FAILED(hr)) {
            continue;
        }

        if (!(adapterDesc.Flags & DXGI_ADAPTER_FLAG3_SOFTWARE)) {
            // D3D12デバイス生成を試みる
            hr = D3D12CreateDevice(useAdapter.Get(), D3D_FEATURE_LEVEL_12_2, IID_PPV_ARGS(&device_));
            if (SUCCEEDED(hr)) {
                char adapterName[256]{};
                WideCharToMultiByte(CP_UTF8, 0, adapterDesc.Description, -1, adapterName, sizeof(adapterName), nullptr, nullptr);
                RuntimeDiagnostics::Write("Graphics adapter", adapterName);
                break;
            }
            char failure[128]{};
            std::snprintf(failure, sizeof(failure), "Create D3D12 device failed: HRESULT=0x%08X adapterIndex=%u",
                static_cast<unsigned>(hr), i);
            RuntimeDiagnostics::Write("Graphics adapter unavailable", failure);
        }
        useAdapter = nullptr;
    }
    if (!device_) {
        // ドライバー更新直後など、利用可能なGPUがない状態でNULLを参照しない。
        throw std::runtime_error("No available GPU supports Direct3D 12 feature level 12_2. "
            "Restart Windows after a graphics driver update. If this persists, check Device Manager.");
    }

#ifdef USE_IMGUI
    // デバッグ時のエラー停止設定
    ComPtr<ID3D12InfoQueue> infoQueue = nullptr;
    if (SUCCEEDED(device_->QueryInterface(IID_PPV_ARGS(&infoQueue)))) {
        if (SUCCEEDED(device_.As(&diagnosticQueue_))) {
            diagnosticRegistered_ = SUCCEEDED(diagnosticQueue_->RegisterMessageCallback(
                RecordGraphicsError, D3D12_MESSAGE_CALLBACK_FLAG_NONE, nullptr, &diagnosticCookie_));
        }
        infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, true);
        infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, true);
        // infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_WARNING, true);
    }
#endif
}

// 描画コマンドの記録・実行に使うキューとリストを作成する。
void DirectXCommon::InitializeCommand() {
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    HRESULT hr = device_->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&commandQueue_));
    assert(SUCCEEDED(hr));
    commandQueue_->SetName(L"Main graphics queue");

    hr = device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&commandAllocator_));
    assert(SUCCEEDED(hr));

    hr = device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, commandAllocator_.Get(), nullptr,
                                    IID_PPV_ARGS(&commandList_));
    assert(SUCCEEDED(hr));
    commandList_->SetName(L"Main graphics command list");
}

// ウィンドウへ表示するバックバッファと交換用スワップチェーンを作成する。
void DirectXCommon::InitializeSwapChain() {
    DXGI_SWAP_CHAIN_DESC1 swapChainDesc{};
    swapChainDesc.Width = WinApp::kWindowWidth;
    swapChainDesc.Height = WinApp::kWindowHeight;
    swapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    //swapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    swapChainDesc.SampleDesc.Count = 1;
    swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapChainDesc.BufferCount = 2;
    swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

    HRESULT hr =
        dxgiFactory_->CreateSwapChainForHwnd(commandQueue_.Get(), winApp_->GetHwnd(), &swapChainDesc, nullptr, nullptr,
                                             reinterpret_cast<IDXGISwapChain1 **>(swapChain_.GetAddressOf()));
    assert(SUCCEEDED(hr));
}

// バックバッファを描画先として使うRTVを作成する。
void DirectXCommon::InitializeRenderTargetView() {
    D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc{};
    rtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    rtvHeapDesc.NumDescriptors = 2;
    HRESULT hr = device_->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(&rtvDescriptorHeap_));
    assert(SUCCEEDED(hr));

    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = rtvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart();
    UINT handleSize = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    for (UINT i = 0; i < 2; ++i) {
        hr = swapChain_->GetBuffer(i, IID_PPV_ARGS(&swapChainResources_[i]));
        assert(SUCCEEDED(hr));
        device_->CreateRenderTargetView(swapChainResources_[i].Get(), nullptr, rtvHandle);
        rtvHandle.ptr += handleSize;
    }
}

// 奥行き判定に必要な深度バッファとDSVを作成する。
void DirectXCommon::InitializeDepthStencilView() {
    // DSV用ヒープ生成
    D3D12_DESCRIPTOR_HEAP_DESC dsvHeapDesc{};
    dsvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
    dsvHeapDesc.NumDescriptors = 1;
    dsvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    HRESULT hr = device_->CreateDescriptorHeap(&dsvHeapDesc, IID_PPV_ARGS(&dsvDescriptorHeap_));
    assert(SUCCEEDED(hr));

    // 深度リソース生成
    D3D12_RESOURCE_DESC resourceDesc{};
    resourceDesc.Width = WinApp::kWindowWidth;
    resourceDesc.Height = WinApp::kWindowHeight;
    resourceDesc.MipLevels = 1;
    resourceDesc.DepthOrArraySize = 1;
    resourceDesc.Format = DXGI_FORMAT_R24G8_TYPELESS;
    resourceDesc.SampleDesc.Count = 1;
    resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    resourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

    D3D12_HEAP_PROPERTIES heapProps{D3D12_HEAP_TYPE_DEFAULT, D3D12_CPU_PAGE_PROPERTY_UNKNOWN, D3D12_MEMORY_POOL_UNKNOWN,
                                    1, 1};
    D3D12_CLEAR_VALUE clearValue{};
    clearValue.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    clearValue.DepthStencil.Depth = 1.0f;

    hr = device_->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &resourceDesc,
                                          D3D12_RESOURCE_STATE_DEPTH_WRITE, &clearValue,
                                          IID_PPV_ARGS(&depthStencilResource_));
    assert(SUCCEEDED(hr));

    D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
    dsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
    device_->CreateDepthStencilView(depthStencilResource_.Get(), &dsvDesc,
                                    dsvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart());
}

// CPUがGPUの完了を待つためのフェンスとイベントを作成する。
void DirectXCommon::InitializeFence() {
    HRESULT hr = device_->CreateFence(fenceValue_, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_));
    assert(SUCCEEDED(hr));
    fenceEvent_ = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    assert(fenceEvent_ != nullptr);
}

// HLSLコンパイラとインクルード処理を準備する。
void DirectXCommon::InitializeDXC() {
    HRESULT hr = DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&dxcUtils_));
    assert(SUCCEEDED(hr));
    hr = DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&dxcCompiler_));
    assert(SUCCEEDED(hr));
    hr = dxcUtils_->CreateDefaultIncludeHandler(&includeHandler_);
    assert(SUCCEEDED(hr));
}

// HRESULTとデバイス喪失理由を一緒に記録し、呼び出し元の更新・描画を中断する。
void DirectXCommon::CheckGraphicsResult(HRESULT result, const char *operation, const std::string &context) {
    if (SUCCEEDED(result)) {
        return;
    }
    const HRESULT reason = device_ ? device_->GetDeviceRemovedReason() : S_OK;
    const auto message = std::format("{} failed: HRESULT=0x{:08X}, DeviceRemovedReason=0x{:08X} {}",
        operation, static_cast<unsigned>(result), static_cast<unsigned>(reason), context);
    RuntimeDiagnostics::Write("Graphics failure", message.c_str());
    // メモリ不足と実行停止を区別できるよう、選択したGPUの使用量も保存する。
    ComPtr<IDXGIAdapter3> adapter;
    if (device_ && dxgiFactory_ && SUCCEEDED(dxgiFactory_->EnumAdapterByLuid(device_->GetAdapterLuid(), IID_PPV_ARGS(&adapter)))) {
        DXGI_QUERY_VIDEO_MEMORY_INFO memory{};
        if (SUCCEEDED(adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &memory))) {
            char details[192]{};
            std::snprintf(details, sizeof(details), "localUsageBytes=%llu budgetBytes=%llu",
                static_cast<unsigned long long>(memory.CurrentUsage), static_cast<unsigned long long>(memory.Budget));
            RuntimeDiagnostics::Write("Graphics memory", details);
        }
    }
    if (FAILED(reason)) {
        RecordDeviceRemoval(device_.Get());
    }
    throw std::runtime_error(message);
}

// 正常なデバイスだけを待つ。リセット済みGPUへの終了処理で待ち続けない。
void DirectXCommon::WaitForGpu() {
    if (!device_ || !commandQueue_ || !fence_ || FAILED(device_->GetDeviceRemovedReason())) {
        return;
    }
    // 1. フェンス値を更新
    fenceValue_++;
    // 2. GPUに「ここまで実行したらフェンス値をこの値にしてね」という信号を送る
    if (FAILED(commandQueue_->Signal(fence_.Get(), fenceValue_))) {
        return;
    }

    // 3. GPUがまだその値に達していなければ待機する
    if (fence_->GetCompletedValue() < fenceValue_) {
        // フェンスが指定値に達したらイベントを発行するように設定
        if (FAILED(fence_->SetEventOnCompletion(fenceValue_, fenceEvent_))) {
            return;
        }
        // イベントが発生する（GPUが完了する）までCPUを止める
        WaitForSingleObject(fenceEvent_, INFINITE);
    }
}

// 利用可能なキャッシュを確認し、必要な場合だけHLSLをコンパイルする。
ComPtr<IDxcBlob> DirectXCommon::CompileShader(const std::wstring &filePath, const wchar_t *profile) {
    // 1. 絶対パスに事前変換する（これで相対インクルード解決が完全に保証されます）
    std::filesystem::path absolutePath = std::filesystem::absolute(filePath);
    std::wstring absFilePath = absolutePath.wstring();
    std::wstring absDirectoryPath = absolutePath.parent_path().wstring();
    const std::wstring cacheKey = absFilePath + L"|" + (profile ? profile : L"");
    if (auto it = shaderBlobCache_.find(cacheKey); it != shaderBlobCache_.end()) {
        return it->second;
    }

    const std::filesystem::path cachePath = MakeShaderCachePath(absolutePath, profile);
    if (IsShaderCacheFresh(absolutePath, cachePath)) {
        if (ComPtr<IDxcBlob> cachedBlob = LoadCachedShaderBlob(dxcUtils_.Get(), cachePath)) {
            shaderBlobCache_[cacheKey] = cachedBlob;
            return cachedBlob;
        }
    }

    // --- デバッグログ：何を読み込もうとしているか出力 ---
    OutputDebugStringW(L"----------------------------------------\n");
    OutputDebugStringW(L"Begin CompileShader (Absolute): ");
    OutputDebugStringW(absFilePath.c_str());
    OutputDebugStringW(L"\n");

    // 2. hlslファイルを読む
    ComPtr<IDxcBlobEncoding> shaderSource = nullptr;
    HRESULT hr = dxcUtils_->LoadFile(absFilePath.c_str(), nullptr, &shaderSource);

    // ★ここが最重要：ファイルが見つからなかったら例外を投げる
    if (FAILED(hr)) {
        OutputDebugStringA("ERROR: Failed to load shader file.\n");
        OutputDebugStringA("Please check if the file path is correct and the file exists.\n");
        OutputDebugStringW(absFilePath.c_str()); // 失敗したパスを表示
        OutputDebugStringA("\n----------------------------------------\n");
        // 警告回避：一文字ずつ明示的に char にキャストして変換する
        std::string pathStr;
        for (wchar_t w : absFilePath) {
            pathStr += static_cast<char>(w);
        }

        throw std::runtime_error("Shader File Not Found: " + pathStr);
    }

    // 3. コンパイル引数準備
    DxcBuffer shaderSourceBuffer;
    shaderSourceBuffer.Ptr = shaderSource->GetBufferPointer();
    shaderSourceBuffer.Size = shaderSource->GetBufferSize();
    shaderSourceBuffer.Encoding = DXC_CP_UTF8;

    // 様々な表記法に対応するため、-I 展開形と結合形、相対/絶対の全てをインクルードパスに登録
    std::wstring includeOptionCombined = L"-I" + absDirectoryPath;
    std::wstring includeOptionCombinedRel = L"-I" + filePath.substr(0, filePath.find_last_of(L"/\\"));

    std::vector<LPCWSTR> compileArgs = {
        absFilePath.c_str(),
        L"-E",
        L"main",
        L"-T",
        profile,
        L"-Zi",
        L"-Qembed_debug",
        L"-Od",
        L"-Zpr",
        L"-I",
        absDirectoryPath.c_str(),         // -I 絶対パス (分離)
        includeOptionCombined.c_str(),    // -I絶対パス (結合)
        includeOptionCombinedRel.c_str(), // -I相対パス (結合)
    };

    // 4. コンパイル実行
    ComPtr<IDxcResult> shaderResult = nullptr;
    hr = dxcCompiler_->Compile(&shaderSourceBuffer, compileArgs.data(), static_cast<UINT32>(compileArgs.size()),
                               includeHandler_.Get(), IID_PPV_ARGS(&shaderResult));

    // コンパイル自体の失敗チェック
    if (FAILED(hr)) {
        OutputDebugStringA("ERROR: DxcCompiler::Compile failed completely.\n");
        throw std::runtime_error("DxcCompiler::Compile failed");
    }

    // 4. エラーメッセージ取得
    ComPtr<IDxcBlobUtf8> shaderError = nullptr;
    shaderResult->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&shaderError), nullptr);

    if (shaderError != nullptr && shaderError->GetStringLength() != 0) {
        std::string errorMsg = shaderError->GetStringPointer();
        OutputDebugStringA("----------------------------------------\n");
        OutputDebugStringA("HLSL Compile Error:\n");
        OutputDebugStringA(errorMsg.c_str());
        OutputDebugStringA("----------------------------------------\n");
        throw std::runtime_error(std::string("HLSL Compile Error: ") + errorMsg);
    }

    // 5. 結果の取得
    ComPtr<IDxcBlob> shaderBlob = nullptr;
    hr = shaderResult->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&shaderBlob), nullptr);
    assert(SUCCEEDED(hr));

    OutputDebugStringA("CompileShader Success!\n");
    OutputDebugStringA("----------------------------------------\n");

    SaveCachedShaderBlob(cachePath, shaderBlob.Get());
    shaderBlobCache_[cacheKey] = shaderBlob;
    return shaderBlob;
}

// DirectXのデバイス・描画先・同期に使うパイプラインと参照先をコマンドリストへ設定する。
// ポストエフェクトで外した深度を戻し、重ねる3D同士の前後判定を有効にする。
void DirectXCommon::BindBackBufferWithDepth() {
    auto rtv = rtvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart();
    rtv.ptr += swapChain_->GetCurrentBackBufferIndex() *
               device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    const auto dsv = dsvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart();
    commandList_->OMSetRenderTargets(1, &rtv, false, &dsv);
}

// バックバッファを描画先へ切り替え、背景色と必要な深度を初期化する。
void DirectXCommon::PreDraw(bool clearDepth) {
    // バックバッファのインデックス取得
    UINT backBufferIndex = swapChain_->GetCurrentBackBufferIndex();

    // リソースバリア（Present -> RenderTarget）
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    barrier.Transition.pResource = swapChainResources_[backBufferIndex].Get();
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    commandList_->ResourceBarrier(1, &barrier);

    // RTV / DSV セット
    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = rtvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart();
    rtvHandle.ptr += (backBufferIndex * device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV));
    D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = dsvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart();
    if (clearDepth) {
        commandList_->OMSetRenderTargets(1, &rtvHandle, false, &dsvHandle);
    } else {
        commandList_->OMSetRenderTargets(1, &rtvHandle, false, nullptr);
    }

    // クリア処理
    commandList_->ClearRenderTargetView(rtvHandle, clearColor_, 0, nullptr);
    if (clearDepth) {
        commandList_->ClearDepthStencilView(dsvHandle, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
    }

#ifdef NDEBUG
    D3D12_VIEWPORT viewport{};
    viewport.Width = static_cast<float>(WinApp::kWindowWidth);
    viewport.Height = static_cast<float>(WinApp::kWindowHeight);
    viewport.TopLeftX = 0.0f;
    viewport.TopLeftY = 0.0f;
    viewport.MinDepth = 0.0f;
    viewport.MaxDepth = 1.0f;
    commandList_->RSSetViewports(1, &viewport);

    D3D12_RECT scissorRect{};
    scissorRect.left = 0;
    scissorRect.top = 0;
    scissorRect.right = WinApp::kWindowWidth;
    scissorRect.bottom = WinApp::kWindowHeight;
    commandList_->RSSetScissorRects(1, &scissorRect);
#else
    // Unity風ワークスペース:
    // 上Toolbar、左Hierarchy、中央Scene、右Inspector、下Console。
    constexpr float hierarchyWidth = static_cast<float>(WinApp::kWindowWidth) * 0.15f;
    constexpr float inspectorWidth = static_cast<float>(WinApp::kWindowWidth) * 0.20f;
    constexpr float toolbarHeight = 38.0f;
    constexpr float consoleHeight = static_cast<float>(WinApp::kWindowHeight) * 0.32f;
    constexpr float editorViewportWidth = static_cast<float>(WinApp::kWindowWidth) - hierarchyWidth - inspectorWidth;
    constexpr float editorViewportHeight = static_cast<float>(WinApp::kWindowHeight) - toolbarHeight - consoleHeight;

    D3D12_VIEWPORT viewport{};
    viewport.Width = editorViewportWidth;
    viewport.Height = editorViewportHeight;
    viewport.TopLeftX = hierarchyWidth;
    viewport.TopLeftY = toolbarHeight;
    viewport.MinDepth = 0.0f;
    viewport.MaxDepth = 1.0f;
    commandList_->RSSetViewports(1, &viewport);

    D3D12_RECT scissorRect{};
    scissorRect.left = static_cast<LONG>(hierarchyWidth);
    scissorRect.top = static_cast<LONG>(toolbarHeight);
    scissorRect.right = static_cast<LONG>(hierarchyWidth + editorViewportWidth);
    scissorRect.bottom = static_cast<LONG>(toolbarHeight + editorViewportHeight);
    commandList_->RSSetScissorRects(1, &scissorRect);
#endif
}

// 描画の終了
void DirectXCommon::PostDraw() {
    CheckGraphicsResult(device_->GetDeviceRemovedReason(), "Begin frame submission");
    const auto cpuSubmit = std::chrono::steady_clock::now();
    UINT backBufferIndex = swapChain_->GetCurrentBackBufferIndex();

    recorder_.Prepare(device_.Get(), commandList_.Get(), swapChainResources_[backBufferIndex].Get());

    // リソースバリア（RenderTarget -> Present）
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    barrier.Transition.pResource = swapChainResources_[backBufferIndex].Get();
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    commandList_->ResourceBarrier(1, &barrier);

    // コマンドクローズ & 実行
    if (performanceQueries_) {
        commandList_->EndQuery(performanceQueries_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 1);
        commandList_->ResolveQueryData(performanceQueries_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, 2,
                                       performanceReadback_.Get(), 0);
    }
    HRESULT hr = commandList_->Close();
    CheckGraphicsResult(hr, "Close graphics command list");

    // コマンドリストをGPUに渡す
    ID3D12CommandList *commandLists[] = {commandList_.Get()};
    commandQueue_->ExecuteCommandLists(1, commandLists);

    // フリップ
    const auto presentStart = std::chrono::steady_clock::now();
    hr = swapChain_->Present(legacyFramePacing_ ? 1 : 0, 0);
    const auto presentEnd = std::chrono::steady_clock::now();
    CheckGraphicsResult(hr, "Present frame");

    // フェンスでGPU完了待ち
    fenceValue_++;
    hr = commandQueue_->Signal(fence_.Get(), fenceValue_);
    CheckGraphicsResult(hr, "Signal frame fence");
    if (fence_->GetCompletedValue() < fenceValue_) {
        CheckGraphicsResult(fence_->SetEventOnCompletion(fenceValue_, fenceEvent_), "Arm frame fence");
        const auto wait = WaitForSingleObject(fenceEvent_, INFINITE);
        if (wait != WAIT_OBJECT_0) {
            const auto error = GetLastError();
            CheckGraphicsResult(error ? HRESULT_FROM_WIN32(error) : E_FAIL, "Wait for frame fence");
        }
    }
    CheckGraphicsResult(device_->GetDeviceRemovedReason(), "Complete frame fence");
    frameResources_.clear();

    // 既存フェンスの完了後に読むため、録画用の追加GPU待ちは発生しない。
    const auto fenceEnd = std::chrono::steady_clock::now();
    double gpuMs = -1.0;
    if (performanceReadback_) {
        uint64_t *timestamps = nullptr;
        const D3D12_RANGE readRange{0, 2 * sizeof(uint64_t)};
        if (SUCCEEDED(performanceReadback_->Map(0, &readRange, reinterpret_cast<void **>(&timestamps)))) {
            gpuMs = static_cast<double>(timestamps[1] - timestamps[0]) * 1000.0 / performanceFrequency_;
            const D3D12_RANGE writtenRange{0, 0};
            performanceReadback_->Unmap(0, &writtenRange);
        }
    }
    recorder_.SubmitCompletedFrame();

    // 次フレーム用にコマンドリセット
    hr = commandAllocator_->Reset();
    CheckGraphicsResult(hr, "Reset command allocator");
    hr = commandList_->Reset(commandAllocator_.Get(), nullptr);
    CheckGraphicsResult(hr, "Reset graphics command list");

    const auto limiterStart = std::chrono::steady_clock::now();
    UpdateFixFPS();
    const auto frameEnd = std::chrono::steady_clock::now();
    if (!performancePath_.empty()) {
        auto milliseconds = [](auto duration) { return std::chrono::duration<double, std::milli>(duration).count(); };
        if (++performanceFrames_ > 120) {
            performanceSamples_.push_back({milliseconds(frameEnd - performanceFrameEnd_),
                                           milliseconds(cpuSubmit - performanceFrameEnd_),
                                           milliseconds(presentEnd - presentStart), milliseconds(fenceEnd - presentEnd),
                                           milliseconds(frameEnd - limiterStart), gpuMs});
        }
        performanceFrameEnd_ = frameEnd;
        if (performanceSamples_.size() == PerformanceSampleTarget()) {
            const std::filesystem::path path(performancePath_);
            std::filesystem::create_directories(path.parent_path());
            std::ofstream csv(path);
            csv << "frame_ms,cpu_update_draw_ms,present_ms,fence_wait_ms,limiter_ms,gpu_ms\n";
            for (const auto &sample : performanceSamples_) {
                for (size_t i = 0; i < sample.size(); ++i) {
                    csv << sample[i] << (i + 1 == sample.size() ? '\n' : ',');
                }
            }
            csv.close();
            PostQuitMessage(0);
        }
    }
}

// 計測用のGPUクエリと読み戻しバッファを準備する。
void DirectXCommon::InitializePerformanceCapture() {
    wchar_t path[32768]{};
    const DWORD length = GetEnvironmentVariableW(L"CG2_PERF_LOG", path, 32768);
    if (length == 0 || length >= 32768) {
        return;
    }
    performancePath_ = path;
    performanceFrameEnd_ = std::chrono::steady_clock::now();
    performanceSamples_.reserve(PerformanceSampleTarget());
    D3D12_QUERY_HEAP_DESC query{};
    query.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    query.Count = 2;
    const auto queryResult = device_->CreateQueryHeap(&query, IID_PPV_ARGS(&performanceQueries_));
    if (FAILED(queryResult) || FAILED(commandQueue_->GetTimestampFrequency(&performanceFrequency_)) ||
        performanceFrequency_ == 0) {
        performanceQueries_.Reset();
        return;
    }
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC resource{};
    resource.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    resource.Width = 2 * sizeof(uint64_t);
    resource.Height = 1;
    resource.DepthOrArraySize = 1;
    resource.MipLevels = 1;
    resource.SampleDesc.Count = 1;
    resource.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &resource, D3D12_RESOURCE_STATE_COPY_DEST,
                                                nullptr, IID_PPV_ARGS(&performanceReadback_)))) {
        performanceQueries_.Reset();
    }
}

// フレーム間隔を一定に保つタイマーを準備する。
void DirectXCommon::InitializeFixFPS() {
    reference_ = std::chrono::steady_clock::now();
    wchar_t legacy[2]{};
    legacyFramePacing_ = GetEnvironmentVariableW(L"CG2_LEGACY_FRAME_PACING", legacy, 2) == 1 && legacy[0] == L'1';
    frameTimer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!frameTimer_) {
        frameTimer_ = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    }
}

// フレームの残り時間を待ち、60Hzの更新間隔を保つ。
void DirectXCommon::UpdateFixFPS() {
    using namespace std::chrono;
    if (!legacyFramePacing_) {
        // 60Hzのゲーム進行は保ち、1us sleepのタイマー丸めとVSyncとの二重待ちを避ける。
        const auto period = duration_cast<steady_clock::duration>(duration<double>(1.0 / 60.0));
        const auto deadline = reference_ + period;
        const auto now = steady_clock::now();
        const auto sleepTime = deadline - now - microseconds(400);
        if (sleepTime > microseconds(0) && frameTimer_) {
            LARGE_INTEGER due{};
            due.QuadPart = -duration_cast<duration<int64_t, std::ratio<1, 10000000>>>(sleepTime).count();
            if (SetWaitableTimer(frameTimer_, &due, 0, nullptr, nullptr, FALSE)) {
                WaitForSingleObject(frameTimer_, INFINITE);
            }
        } else if (sleepTime > milliseconds(1)) {
            std::this_thread::sleep_for(sleepTime);
        }
        while (steady_clock::now() < deadline) {
            std::this_thread::yield();
        }
        const auto finished = steady_clock::now();
        reference_ = finished > deadline + period ? finished : deadline;
        return;
    }
    const microseconds kMinTime(static_cast<int64_t>(1000000.0f / 60.0f));
    const microseconds kMinCheckTime(static_cast<int64_t>(1000000.0f / 65.0f));

    steady_clock::time_point now = steady_clock::now();
    microseconds elapsed = duration_cast<microseconds>(now - reference_);

    if (elapsed < kMinCheckTime) {
        while (steady_clock::now() - reference_ < kMinTime) {
            std::this_thread::sleep_for(microseconds(1));
        }
    }
    reference_ = steady_clock::now();
}

// 描画の準備
void DirectXCommon::BeginImGui() {
    if (performanceQueries_) {
        commandList_->EndQuery(performanceQueries_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0);
    }

#ifdef USE_IMGUI
    // If ImGui context is not created, skip calling backend NewFrame
    if (ImGui::GetCurrentContext() == nullptr) {
        return;
    }
    ImGui_ImplDX12_NewFrame();
    ImGui_ImplWin32_NewFrame();

    // 座標変換はWin32側のイベント投入時に行う。ここでMousePosを上書きすると、
    // NewFrameが処理する入力キューの未変換座標に戻され、クリック位置がずれてしまう。
    ImGui::NewFrame();
#endif
}

// 描画の実行 (PostDrawの直前などで呼ぶ)
void DirectXCommon::EndImGui() {

#ifdef USE_IMGUI
    // If ImGui context is not created, skip
    if (ImGui::GetCurrentContext() == nullptr) {
        return;
    }

    ImGui::Render();
#ifdef NDEBUG
    // Releaseではエディタ用ImGuiの描画コマンドを一切GPUへ送らない。
    return;
#endif
    ImDrawData *draw_data = ImGui::GetDrawData();
    if (draw_data == nullptr) {
        return;
    }

    // コマンドリストにImGuiの描画コマンドを積む前に、
    // ゲーム描画用に小さくしたビューポート（1280x720）をフル画面（1920x1080）に戻す！
    D3D12_VIEWPORT viewport{};
    viewport.Width = static_cast<float>(WinApp::kWindowWidth);
    viewport.Height = static_cast<float>(WinApp::kWindowHeight);
    viewport.TopLeftX = 0;
    viewport.TopLeftY = 0;
    viewport.MinDepth = 0.0f;
    viewport.MaxDepth = 1.0f;
    commandList_->RSSetViewports(1, &viewport);

    D3D12_RECT scissorRect{};
    scissorRect.left = 0;
    scissorRect.top = 0;
    scissorRect.right = WinApp::kWindowWidth;
    scissorRect.bottom = WinApp::kWindowHeight;
    commandList_->RSSetScissorRects(1, &scissorRect);

    ID3D12DescriptorHeap *heaps[] = {imguiSrvManager_.GetDescriptorHeap()};
    commandList_->SetDescriptorHeaps(1, heaps);

    ImGui_ImplDX12_RenderDrawData(draw_data, commandList_.Get());
#endif
}

// DirectXCommon.h に Finalize() を追加するか、デストラクタで実行
D3D12_GPU_DESCRIPTOR_HANDLE DirectXCommon::RegisterImGuiTexture(ID3D12Resource *textureResource,
                                                                const D3D12_RESOURCE_DESC &resourceDesc) {
#ifdef USE_IMGUI
    if (!textureResource || imguiSrvManager_.GetUseCount() >= imguiSrvManager_.GetMaxCount()) {
        return {};
    }

    const uint32_t srvIndex = imguiSrvManager_.Allocate();
    D3D12_CPU_DESCRIPTOR_HANDLE destinationCPU = imguiSrvManager_.GetCPUDescriptorHandle(srvIndex);
    D3D12_GPU_DESCRIPTOR_HANDLE destinationGPU = imguiSrvManager_.GetGPUDescriptorHandle(srvIndex);

    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format = resourceDesc.Format;
    srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;

    if (resourceDesc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D && resourceDesc.DepthOrArraySize == 6) {
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
        srvDesc.TextureCube.MipLevels = resourceDesc.MipLevels;
        srvDesc.TextureCube.MostDetailedMip = 0;
        srvDesc.TextureCube.ResourceMinLODClamp = 0.0f;
    } else {
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Texture2D.MipLevels = resourceDesc.MipLevels;
        srvDesc.Texture2D.MostDetailedMip = 0;
        srvDesc.Texture2D.PlaneSlice = 0;
        srvDesc.Texture2D.ResourceMinLODClamp = 0.0f;
    }

    device_->CreateShaderResourceView(textureResource, &srvDesc, destinationCPU);

    return destinationGPU;
#else
    (void)textureResource;
    (void)resourceDesc;
    return {};
#endif
}

// ImGuiの描画バックエンドを終了し、所有リソースを解放する。
void DirectXCommon::FinalizeImGui() {
    ImGui_ImplDX12_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
}
