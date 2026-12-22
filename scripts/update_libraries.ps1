# update_libraries.ps1
#
# Builds the bg2e library with CMake and updates the bg2e headers and Windows
# libraries in a standalone project previously created with
# create_standalone_project.ps1.
#
# The build reuses the per-configuration build-scripts/ cache shared with the
# application SDK and packaging scripts, isolated from IDE build trees.
#
#
# Usage:
#   scripts\update_libraries.ps1 <standalone_project_path> -Configuration Debug|Release [-VulkanSdk <path>] [-CleanBuild]

param(
    [Parameter(Mandatory=$true, Position=0)]
    [string]$TargetPath,
    [Parameter(Mandatory=$true)]
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration,
    [string]$VulkanSdk = $env:VULKAN_SDK,
    [switch]$CleanBuild
)

$ErrorActionPreference = "Stop"

function Stop-WithError {
    param([string]$Message)
    Write-Error $Message
    exit 1
}

function Invoke-Checked {
    param([string]$Command, [string[]]$Arguments)
    & $Command @Arguments
    if ($LASTEXITCODE -ne 0) { Stop-WithError "$Command failed with exit code $LASTEXITCODE" }
}

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot = Split-Path -Parent $ScriptDir

if (-not $VulkanSdk -or -not (Test-Path -LiteralPath $VulkanSdk -PathType Container)) {
    Stop-WithError "Specify -VulkanSdk or set the VULKAN_SDK environment variable to a valid Vulkan SDK directory."
}

$null = Get-Command cmake -ErrorAction Stop

if (-not (Test-Path -Path $TargetPath -PathType Container)) {
    Stop-WithError "Standalone project directory does not exist: $TargetPath"
}

$ResolvedTargetPath = (Resolve-Path $TargetPath).Path
$ResolvedRepoRoot = (Resolve-Path $RepoRoot).Path

if ($ResolvedTargetPath -eq $ResolvedRepoRoot) {
    Stop-WithError "Refusing to use the bg2e-native repository as the target"
}

$SourceIncludeDir = "$ResolvedRepoRoot\lib\include"
$TargetIncludeDir = "$ResolvedTargetPath\include"
$TargetLibraryDir = "$ResolvedTargetPath\lib\windows"

if (-not (Test-Path "$SourceIncludeDir\bg2e.hpp" -PathType Leaf)) {
    Stop-WithError "Cannot find bg2e.hpp at $SourceIncludeDir\bg2e.hpp"
}
if (-not (Test-Path "$SourceIncludeDir\bg2e" -PathType Container)) {
    Stop-WithError "Cannot find bg2e headers at $SourceIncludeDir\bg2e"
}

if (-not (Test-Path "$ResolvedTargetPath\CMakeLists.txt" -PathType Leaf)) {
    Stop-WithError "Target does not look like a standalone project: missing CMakeLists.txt"
}
if (-not (Test-Path "$ResolvedTargetPath\cmake\standalone_utils.cmake" -PathType Leaf)) {
    Stop-WithError "Target does not look like a generated standalone project: missing cmake\standalone_utils.cmake"
}
if (-not (Test-Path $TargetIncludeDir -PathType Container)) {
    Stop-WithError "Target does not contain an include directory"
}
if (-not (Test-Path $TargetLibraryDir -PathType Container)) {
    Stop-WithError "Target does not contain lib\windows"
}

. (Join-Path $PSScriptRoot 'sdk/WindowsBuildDrive.ps1')
$drive = Mount-Bg2eBuildDrive $ResolvedRepoRoot
try {
    $BuildDir = "$drive/build-scripts/$Configuration"
    $Products = "$BuildDir/products"
    $LibDir = "$Products/$Configuration"
    Write-Host "bg2e Standalone Library Updater"
    Write-Host "================================"
    Write-Host "  Repository:    $ResolvedRepoRoot"
    Write-Host "  Target:        $ResolvedTargetPath"
    Write-Host "  Platform:      windows"
    Write-Host "  Configuration: $Configuration"
    Write-Host "  Build dir:     $BuildDir"
    Write-Host ""

    Write-Host "Configuring and building bg2e ($Configuration)..."
    Invoke-Checked cmake @("-DVULKAN_SDK=$VulkanSdk", "-Dconfiguration=$Configuration",
        "-Dclean_build=$($CleanBuild.IsPresent)", '-P', (Join-Path $PSScriptRoot 'sdk/BuildEngine.cmake'))

    if (-not (Test-Path "$LibDir\bg2e.dll" -PathType Leaf)) {
        Stop-WithError "Build finished but the library was not found at $LibDir\bg2e.dll"
    }
    if (-not (Test-Path "$LibDir\bg2e.lib" -PathType Leaf)) {
        Stop-WithError "Cannot find the import library at $LibDir\bg2e.lib"
    }

    $SourceShaders = "$Products\shaders"
    foreach ($Stage in @('draw\raster\gbuffer.frag.spv', 'bake\uv_surface\surface.frag.spv')) {
        if (-not (Test-Path "$SourceShaders\$Stage" -PathType Leaf)) {
            Stop-WithError "Build finished without required shader: $Stage"
        }
    }

    $SourceSdk = "$Products\sdk"
    foreach ($SdkFile in @('include\bg2e\plugin\BuildConfig.hpp', 'bg2e-sdk.cmake', 'include\bg2e\VersionConfig.hpp', 'version.json')) {
        if (-not (Test-Path "$SourceSdk\$SdkFile" -PathType Leaf)) {
            Stop-WithError "Build did not produce the paired plugin SDK file: $SdkFile"
        }
    }

    Write-Host "Updating engine headers..."
    $TargetHeaderTree = "$TargetIncludeDir\bg2e"
    if (Test-Path $TargetHeaderTree) {
        Remove-Item $TargetHeaderTree -Recurse -Force
    }
    Copy-Item "$SourceIncludeDir\bg2e.hpp" "$TargetIncludeDir\bg2e.hpp" -Force
    Copy-Item "$SourceIncludeDir\bg2e" $TargetHeaderTree -Recurse -Force

    Write-Host "Updating pre-compiled libraries..."
    Copy-Item "$LibDir\bg2e.dll" "$TargetLibraryDir\bg2e.dll" -Force
    Copy-Item "$LibDir\bg2e.lib" "$TargetLibraryDir\bg2e.lib" -Force

    Write-Host "Updating paired engine shaders and CMake helper..."
    New-Item -ItemType Directory -Path "$ResolvedTargetPath\shaders" -Force | Out-Null
    foreach ($Tree in @('draw', 'bake')) {
        $DestinationTree = "$ResolvedTargetPath\shaders\$Tree"
        if (Test-Path $DestinationTree) {
            Remove-Item $DestinationTree -Recurse -Force
        }
        Copy-Item "$SourceShaders\$Tree" $DestinationTree -Recurse -Force
    }
    Copy-Item "$ResolvedRepoRoot\cmake\standalone_utils.cmake" "$ResolvedTargetPath\cmake\standalone_utils.cmake" -Force
    Copy-Item "$ResolvedRepoRoot\cmake\plugins.cmake" "$ResolvedTargetPath\cmake\" -Force
    Copy-Item "$ResolvedRepoRoot\cmake\PLUGINS.md" "$ResolvedTargetPath\cmake\" -Force
    New-Item -ItemType Directory -Path "$ResolvedTargetPath\licenses\jolt" -Force | Out-Null
    Copy-Item "$ResolvedRepoRoot\lib\third_party\jolt\LICENSE" "$ResolvedTargetPath\licenses\jolt\" -Force
    New-Item -ItemType Directory -Path "$ResolvedTargetPath\doc\api\plugin" -Force | Out-Null
    Copy-Item "$ResolvedRepoRoot\doc\api\plugin\unloading.md" "$ResolvedTargetPath\doc\api\plugin\" -Force
    Copy-Item "$ResolvedRepoRoot\cmake\stage_engine_runtime.cmake" "$ResolvedTargetPath\cmake\" -Force
    Copy-Item "$ResolvedRepoRoot\cmake\Versions.cmake" "$ResolvedTargetPath\cmake\" -Force
    Copy-Item "$SourceSdk\bg2e-sdk.cmake" "$ResolvedTargetPath\cmake\" -Force
    Copy-Item "$SourceSdk\version.json" "$ResolvedTargetPath\cmake\" -Force
    Copy-Item "$SourceSdk\include\bg2e\plugin\BuildConfig.hpp" "$TargetIncludeDir\bg2e\plugin\" -Force
    Copy-Item "$SourceSdk\include\bg2e\VersionConfig.hpp" "$TargetIncludeDir\bg2e\" -Force

    Write-Host ""
    Write-Host "Standalone project libraries updated successfully."
} finally { Dismount-Bg2eBuildDrive $drive }
