<#
.SYNOPSIS
Build a clean Release Player, validate the staged module and scene, and publish an unsigned ZIP.
.EXAMPLE
.\scripts\package_windows.ps1 -Destination C:\packages -VulkanSdk C:\VulkanSDK\version
#>
[CmdletBinding()]
param(
    [string]$Destination = (Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'dist'),
    [string]$VulkanSdk = $env:VULKAN_SDK,
    [switch]$CleanBuild
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($env:OS -ne 'Windows_NT') { throw 'Run this script on Windows.' }
$null = Get-Command cmake -ErrorAction Stop
if (-not $VulkanSdk -or -not (Test-Path -LiteralPath $VulkanSdk -PathType Container)) {
    throw 'Set VULKAN_SDK or pass -VulkanSdk.'
}
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$driver = Join-Path $root 'cmake\sdk\BuildRelease.cmake'
if (-not (Test-Path -LiteralPath $driver -PathType Leaf)) { throw "Missing $driver. Run Update." }
$output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Destination)
$output = [IO.Path]::GetFullPath($output).TrimEnd('\')
if (-not $output -or $output -eq $root -or $output -match '^[A-Za-z]:$') { throw 'Unsafe destination.' }
if ($output.StartsWith("$root\", [StringComparison]::OrdinalIgnoreCase) -and
    $output -ne "$root\dist" -and -not $output.StartsWith("$root\dist\", [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Use dist or a destination outside the application project.'
}
for ($dir = [IO.DirectoryInfo]::new($output); $null -ne $dir; $dir = $dir.Parent) {
    if ($dir.Exists -and ($dir.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Refusing redirected destination: $dir"
    }
}
$sdk = (Resolve-Path -LiteralPath $VulkanSdk).ProviderPath
$null = [IO.Directory]::CreateDirectory($output)
$work = Join-Path $output ('.bg2e-' + [guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $work
. (Join-Path $PSScriptRoot "WindowsBuildDrive.ps1")
$drive = $null
try {
    $drive = Mount-Bg2eBuildDrive $root
    & cmake "-Dclean_build=$($CleanBuild.IsPresent)" "-Dwork:PATH=$work" "-DVULKAN_SDK:PATH=$sdk" -P $driver
    if ($LASTEXITCODE -ne 0) { throw 'Player build or package validation failed.' }
    $name = [IO.File]::ReadAllText((Join-Path $work 'product-name.txt'))
    if ($name -cnotmatch '^[A-Za-z][A-Za-z0-9_-]*_[0-9]+\.[0-9]+\.[0-9]+_windows_x86_64$') {
        throw 'Invalid package name.'
    }
    $archive = Join-Path $output "$name.zip"
    $temporary = Join-Path $work 'portable.zip'
    Push-Location -LiteralPath $work
    try {
        & cmake -E tar cf $temporary --format=zip -- $name
        if ($LASTEXITCODE -ne 0) { throw 'ZIP creation failed.' }
        $entries = @(& cmake -E tar tf $temporary)
        if ($LASTEXITCODE -ne 0 -or $entries -notcontains "$name/build-info.json" -or
            $entries -notcontains "$name/library/library.json" -or
            $entries -notcontains "$name/library/library/" -or
            $entries -contains "$name/library-location.txt" -or
            $entries -notcontains "$name/scene-config.json" -or $entries -notcontains "$name/bg2e.dll") {
            throw 'ZIP verification failed.'
        }
    } finally { Pop-Location }
    # File.Move refuses an existing archive, even if another writer won a race.
    [IO.File]::Move($temporary, $archive)
    Write-Host "Unsigned Windows package: $archive"
} finally {
    Dismount-Bg2eBuildDrive $drive
    Remove-Item -LiteralPath $work -Recurse -Force
}
