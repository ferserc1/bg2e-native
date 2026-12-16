# Project-owned entry point. The SDK supplies the maintainable implementation.
[CmdletBinding()]
param(
    [string]$Destination = (Join-Path (Split-Path -Parent $PSScriptRoot) 'dist'),
    [string]$VulkanSdk = $env:VULKAN_SDK
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
& (Join-Path $root 'cmake\sdk\PackageWindows.ps1') -Destination $Destination -VulkanSdk $VulkanSdk
