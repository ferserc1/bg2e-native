# Dot-source this helper and release the mapping in a finally block.
function Mount-Bg2eBuildDrive {
    param([string]$Root)
    if ($env:OS -ne 'Windows_NT') { return }
    $physical = (Resolve-Path -LiteralPath $Root).ProviderPath.TrimEnd('\')
    $cache = Join-Path $physical 'build-scripts'
    if ((Test-Path -LiteralPath $cache) -and
        ((Get-Item -LiteralPath $cache -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Refusing redirected script cache: $cache"
    }
    $null = [IO.Directory]::CreateDirectory($cache)
    $record = Join-Path $cache 'drive-letter.txt'
    $preferred = if (Test-Path -LiteralPath $record -PathType Leaf) { [IO.File]::ReadAllText($record).Trim() }
    $letters = @(90..68 | ForEach-Object { [string][char]$_ })
    if ($preferred -cmatch '^[D-Z]$') {
        $letters = @($preferred) + @($letters | Where-Object { $_ -ne $preferred })
    }
    $occupied = @([IO.DriveInfo]::GetDrives() | ForEach-Object { $_.Name.Substring(0, 1) })
    $occupied += @(Get-PSDrive -PSProvider FileSystem | ForEach-Object { $_.Name })
    foreach ($letter in $letters) {
        if ($occupied -contains $letter) { continue }
        $drive = "${letter}:"
        & subst.exe $drive $physical | Out-Host
        if ($LASTEXITCODE -ne 0) { continue }
        try {
            [IO.File]::WriteAllText($record, $letter)
            $null = Get-PSDrive -PSProvider FileSystem
            $env:BG2E_SCRIPT_ROOT = "$drive"
            return $drive
        } catch {
            & subst.exe $drive /D | Out-Host
            throw
        }
    }
    throw 'No free drive letter available for the Windows script build.'
}

function Dismount-Bg2eBuildDrive {
    param([string]$Drive)
    if ($Drive) {
        Remove-Item Env:BG2E_SCRIPT_ROOT -ErrorAction SilentlyContinue
        & subst.exe $Drive /D | Out-Host
        if ($LASTEXITCODE -ne 0) { Write-Warning "Could not release build drive $Drive" }
    }
}
