$ErrorActionPreference = 'Stop'
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    [Console]::Error.WriteLine('CMake 3.23 or newer is required')
    exit 3
}
$statusFile = [IO.Path]::GetTempFileName()
try {
    foreach ($value in $args) {
        if ([string]::IsNullOrEmpty($value)) { exit 2 }
    }
    & cmake -P (Join-Path $PSScriptRoot 'sdk/Update.cmake') -- $statusFile @args
    if ($LASTEXITCODE -eq 0) { exit 0 }
    $code = [IO.File]::ReadAllText($statusFile)
    if ($code -match '^[2345678]$') { exit ([int]$code) }
    exit 3
} finally {
    [IO.File]::Delete($statusFile)
}
