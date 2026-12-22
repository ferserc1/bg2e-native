<#
.SYNOPSIS
Build and package the engine and apps from a clean Git checkout.
.EXAMPLE
.\scripts\package_windows.ps1 -Configuration Debug -Destination C:\packages
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('Debug', 'Release')][string]$Configuration,
    [Parameter(Mandatory = $true)]
    [ValidateNotNullOrEmpty()][string]$Destination,
    [string]$VulkanSdk = $env:VULKAN_SDK,
    [switch]$CleanBuild
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
function Invoke-Checked {
    param([string]$Command, [string[]]$Arguments)
    & $Command @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Command failed with exit code $LASTEXITCODE" }
}
$repo = Split-Path -Parent $PSScriptRoot
# Read-only preflight must precede directory creation and every build command.
$status = @(Invoke-Checked git @('-C', $repo, 'status', '--porcelain=v1', '--untracked-files=all'))
if ($status.Count) { throw "Repository has pending changes. Commit or resolve them first:`n$($status -join "`n")" }
$commit = (Invoke-Checked git @('-C', $repo, 'rev-parse', 'HEAD')).Trim()
$buildId = (Invoke-Checked git @('-C', $repo, 'rev-parse', '--short=12', 'HEAD')).Trim()
if ($env:OS -ne 'Windows_NT') { throw 'Run this script on Windows.' }
$null = Get-Command cmake -ErrorAction Stop
if (-not $VulkanSdk -or -not (Test-Path -LiteralPath $VulkanSdk -PathType Container)) { throw 'Specify -VulkanSdk or set VULKAN_SDK.' }
$destinationPath = [IO.Path]::GetFullPath($Destination)
$repoPrefix = [IO.Path]::GetFullPath($repo).TrimEnd('\') + '\'
if ($destinationPath -eq $repoPrefix.TrimEnd('\') -or $destinationPath.StartsWith($repoPrefix, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Destination must be outside the repository.'
}
$name = "bg2engine_$buildId"
$package = Join-Path $destinationPath $name
$archive = "$package.zip"
if ((Test-Path -LiteralPath $package) -or (Test-Path -LiteralPath $archive)) { throw "Output already exists: $package or $archive" }
. (Join-Path $PSScriptRoot 'sdk/WindowsBuildDrive.ps1')
$drive = Mount-Bg2eBuildDrive $repo
try {
    $build = "$drive/build-scripts/$Configuration"
    Write-Host "Building $commit ($Configuration) in $build"
    Invoke-Checked cmake @("-DVULKAN_SDK=$VulkanSdk", "-Dconfiguration=$Configuration",
        "-Dclean_build=$($CleanBuild.IsPresent)", '-Ddistribution=ON', '-P', (Join-Path $PSScriptRoot 'sdk/BuildEngine.cmake'))
    $status = @(Invoke-Checked git @('-C', $repo, 'status', '--porcelain=v1', '--untracked-files=all'))
    $currentCommit = (Invoke-Checked git @('-C', $repo, 'rev-parse', 'HEAD')).Trim()
    if ($status.Count -or $currentCommit -ne $commit) { throw 'Repository changed during the build; package aborted.' }
    $null = New-Item -ItemType Directory -Path $package
    Invoke-Checked cmake @('--install', $build, '--config', $Configuration, '--prefix', $package, '--component', 'Distribution')
    # Verify canonical executable names before archiving.
    foreach ($app in @('bg2e_composer', 'bg2e_player', 'model_edit', 'lightmap_generator')) {
        if (-not (Test-Path -LiteralPath (Join-Path $package "$app.exe") -PathType Leaf)) {
            throw "Missing packaged application: $app.exe"
        }
    }
    @{ commit = $commit; configuration = $Configuration; platform = 'windows'; builtAtUtc = [DateTime]::UtcNow.ToString('o') } |
        ConvertTo-Json | Set-Content -LiteralPath (Join-Path $package 'build-info.json') -Encoding UTF8
    # CMake ZIP avoids Compress-Archive's per-file size limitation.
    Push-Location -LiteralPath $destinationPath
    try { Invoke-Checked cmake @('-E', 'tar', 'cf', $archive, '--format=zip', '--', $name) }
    finally { Pop-Location }
    Write-Host "Package: $package`nArchive: $archive`nBuild files retained: $(Join-Path $repo "build-scripts/$Configuration")"
} finally { Dismount-Bg2eBuildDrive $drive }
