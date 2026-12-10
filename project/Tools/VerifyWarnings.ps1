# 増分ビルドで警告を見落とさないよう、ソリューションとCPUテストをリビルドして記録する。
param(
    [ValidateSet('Debug', 'Development', 'Release')]
    [string[]]$Configuration = @('Debug', 'Development', 'Release'),
    [string]$ReportDirectory = 'generated/warnings-check',
    [switch]$SkipTests
)
$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$msbuild = @(& $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild/**/Bin/MSBuild.exe') |
    Select-Object -First 1
if (!$msbuild) {
    throw 'Visual Studio MSBuildが見つかりません。'
}

# ビルド終了コードに加え、ログの警告も検査して、設定の退行による見逃しを防ぐ。
function Invoke-WarningRebuild {
    param([string]$Project, [string]$BuildConfiguration, [string]$Name)
    $logPath = Join-Path $reportRoot "$Name.log"
    Write-Output "Rebuilding $Name with compiler/linker/librarian warnings as errors"
    & $msbuild $Project /t:Rebuild /m:2 /nr:false "/p:Configuration=$BuildConfiguration" /p:Platform=x64 /nologo /v:quiet /fl "/flp:logfile=$logPath;verbosity=normal;encoding=UTF-8"
    $buildExit = $LASTEXITCODE
    $text = Get-Content -LiteralPath $logPath -Raw -Encoding utf8
    $warnings = @([regex]::Matches($text, '(?im)^.*\bwarning\s+(?:C|D|LNK|MSB)\d+\b.*$') |
        ForEach-Object { $_.Value.Trim() -replace '^\d+>', '' } | Sort-Object -Unique)
    $results.Add([pscustomobject]@{
        Name = $Name
        Project = $Project
        Configuration = $BuildConfiguration
        ExitCode = $buildExit
        WarningCount = $warnings.Count
        Warnings = $warnings
        Log = $logPath
    })
    if ($buildExit -ne 0 -or $warnings.Count -ne 0) {
        throw "警告ゼロのリビルドに失敗しました: $Name（ログ: $logPath）"
    }
    Write-Output "PASS: $Name, 0 warnings"
}

Push-Location $repoRoot
try {
    $reportPath = if ([IO.Path]::IsPathRooted($ReportDirectory)) { $ReportDirectory } else { Join-Path $repoRoot $ReportDirectory }
    $reportRoot = [IO.Path]::GetFullPath($reportPath)
    New-Item -ItemType Directory -Path $reportRoot -Force | Out-Null
    $results = [System.Collections.Generic.List[object]]::new()
    $success = $false
    try {
        foreach ($buildConfiguration in $Configuration) {
            Invoke-WarningRebuild 'project/CG2_01.sln' $buildConfiguration "solution-$buildConfiguration"
        }
        if (!$SkipTests) {
            foreach ($testProject in @('EngineNamespaceTests', 'StageEditorTests', 'AdjustmentTests', 'CodeQualityTests', 'FogExplorerTests')) {
                Invoke-WarningRebuild "project/Tests/$testProject.vcxproj" 'Release' $testProject
            }
        }
        $success = $true
    } finally {
        [pscustomobject]@{ Success = $success; Rebuild = $true; Results = $results.ToArray() } |
            ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $reportRoot 'report.json') -Encoding utf8
    }
} finally {
    Pop-Location
}
