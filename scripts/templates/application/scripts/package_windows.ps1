# Project-owned entry point. The SDK supplies the maintainable implementation.
[CmdletBinding()]
param(
    [string]$Destination = (Join-Path (Split-Path -Parent $PSScriptRoot) 'dist'),
    [string]$VulkanSdk = $env:VULKAN_SDK,
    [switch]$CleanBuild
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
& (Join-Path $root 'cmake\sdk\PackageWindows.ps1') -Destination $Destination -VulkanSdk $VulkanSdk -CleanBuild:$CleanBuild
