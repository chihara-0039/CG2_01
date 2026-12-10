# 静的監査とCPU回帰テストを実行する。-BuildGameで本体、-CheckNamingでC++命名検査も追加する。
param(
    [switch]$BuildGame,
    [switch]$CheckNaming,
    [ValidateSet('Debug', 'Development', 'Release')][string]$Configuration = 'Development'
)
$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$python = Join-Path $repoRoot '.venv/Scripts/python.exe'
if (!(Test-Path -LiteralPath $python)) {
    throw '監査用Python環境がありません。CODE_READABILITY.mdの監査環境を確認してください。'
}
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$msbuild = @(& $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild/**/Bin/MSBuild.exe') |
    Select-Object -First 1
if (!$msbuild) {
    throw 'Visual Studio MSBuildが見つかりません。'
}

Push-Location $repoRoot
try {
    if ($CheckNaming) {
        & $python project/Tools/CheckCppNaming.py
        if ($LASTEXITCODE -ne 0) {
            throw 'C++の命名検査に失敗しました。generated/naming-check/report.jsonを確認してください。'
        }
    }
    foreach ($audit in @('AuditSourceStyle', 'AuditEncapsulation', 'AuditArchitecture')) {
        & $python "project/Tools/$audit.py" --check --report "generated/code-review/$audit.json"
        if ($LASTEXITCODE -ne 0) {
            throw "静的監査に失敗しました: $audit"
        }
    }
    foreach ($test in @(
        @{ Project = 'StageEditorTests'; Exe = 'generated/editor-tests/StageEditorTests.exe' },
        @{ Project = 'FogExplorerTests'; Exe = 'generated/PR1_01/tests/FogExplorerTests.exe' },
        @{ Project = 'CodeQualityTests'; Exe = 'generated/code-quality-tests/CodeQualityTests.exe' }
    )) {
        & $msbuild "project/Tests/$($test.Project).vcxproj" /m:2 /nr:false /p:Configuration=Release /p:Platform=x64 /v:quiet /clp:ErrorsOnly
        if ($LASTEXITCODE -ne 0) {
            throw "テストのビルドに失敗しました: $($test.Project)"
        }
        & $test.Exe
        if ($LASTEXITCODE -ne 0) {
            throw "テストに失敗しました: $($test.Project)"
        }
    }
    if ($BuildGame) {
        & $msbuild project/CG2_01.sln /m:2 /nr:false "/p:Configuration=$Configuration" /p:Platform=x64 /p:CL_MPCount=2 /v:quiet /clp:ErrorsOnly
        if ($LASTEXITCODE -ne 0) {
            throw "本体のビルドに失敗しました: $Configuration"
        }
    }
} finally {
    Pop-Location
}
