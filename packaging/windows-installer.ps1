# Build the per-user NSIS setup from a staged portable payload.
# Called by windows.ps1 (CI, or SMOWNLOAD_BUILD_INSTALLER=1 locally).
param(
    [Parameter(Mandatory)][string]$AppDir,
    [Parameter(Mandatory)][string]$Version
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Invoke-Native([string]$File, [string[]]$Arguments) {
    & $File @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$File $($Arguments -join ' ') failed with exit $LASTEXITCODE" }
}

$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw "bad version '$Version'" }
    $app   = (Resolve-Path $AppDir).Path
    $stage = Split-Path -Parent $app

    $command = Get-Command makensis.exe -ErrorAction SilentlyContinue
    $makensis = if ($command) { $command.Source } else {
        Join-Path ${env:ProgramFiles(x86)} 'NSIS\makensis.exe' }
    if (-not (Test-Path -LiteralPath $makensis -PathType Leaf)) {
        throw 'makensis not found'
    }
    $nsisVersion = (& $makensis /VERSION | Out-String).Trim()
    Write-Host "NSIS $nsisVersion"
    Set-Content -Encoding ascii -Path (Join-Path $app 'NSIS-VERSION.txt') -Value $nsisVersion

    # Installer + shortcut icon, shipped inside the payload.
    $ico = Join-Path $app 'smownload.ico'
    Invoke-Native magick @('-background', 'none', '-density', '384',
        'share\smownload.svg', '-define', 'icon:auto-resize=256,128,64,48,32,16', $ico)

    # Exact delete list for the uninstaller, generated outside the payload.
    $uninstallList = Join-Path $stage 'uninstall-list.nsh'
    Invoke-Native python @('packaging\gen-uninstall-list.py', $app, $uninstallList)

    New-Item -ItemType Directory -Force -Path 'dist' | Out-Null
    $exe = Join-Path $root 'dist\Smownload-Setup-x64.exe'
    Invoke-Native $makensis @(
        "/DOUTPUT=$exe", "/DPAYLOAD=$app", "/DVERSION=$Version",
        "/DICONFILE=$ico", "/DUNINSTALL_LIST=$uninstallList",
        'packaging\windows.nsi')
    (Get-FileHash $exe -Algorithm SHA256).Hash.ToLower() +
        '  Smownload-Setup-x64.exe' | Out-File -Encoding ascii "$exe.sha256"
    Write-Host "ok -> $exe"

    # CI-only smoke: silent install on the ephemeral runner, verify, remove.
    if ($env:GITHUB_ACTIONS -eq 'true') {
        $installDir = Join-Path $env:LOCALAPPDATA 'Programs\Smownload'
        $lnk = Join-Path ([Environment]::GetFolderPath(
            [Environment+SpecialFolder]::Programs)) 'Smownload.lnk'
        $key   = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Smownload'
        foreach ($p in $installDir, $lnk, $key) {
            if (Test-Path $p) { throw "smoke precondition failed: $p exists" }
        }

        Write-Host 'smoke: silent install'
        $p = Start-Process -FilePath $exe -ArgumentList '/S' -Wait -PassThru
        if ($p.ExitCode -ne 0) { throw "installer exited $($p.ExitCode)" }
        foreach ($f in 'smownload.exe','tools\yt-dlp.exe','smownload.ico',
                      'smownload-source.zip','SOURCE-COMMIT.txt') {
            if (-not (Test-Path (Join-Path $installDir $f))) { throw "missing installed $f" }
        }
        if (-not (Test-Path $lnk)) { throw 'missing start menu shortcut' }
        $shown = (Get-ItemProperty $key).DisplayVersion
        if ($shown -ne $Version) { throw "registry DisplayVersion $shown != $Version" }
        $commit = [IO.File]::ReadAllText((Join-Path $installDir 'SOURCE-COMMIT.txt')).Trim()
        if ($commit -ne $env:GITHUB_SHA) { throw "installed commit $commit != $env:GITHUB_SHA" }

        Write-Host 'smoke: installed app renders offscreen'
        $png = Join-Path $stage 'installed-smoke.png'
        $env:QT_QPA_PLATFORM = 'offscreen'
        $env:QT_QUICK_BACKEND = 'software'
        $env:OMARCHY_LOOK_SCREENSHOT = $png
        $p = Start-Process -FilePath (Join-Path $installDir 'smownload.exe') -Wait -PassThru
        if ($p.ExitCode -ne 0) { throw "installed app exited $($p.ExitCode)" }
        if (-not (Test-Path $png)) { throw 'installed app produced no screenshot' }

        Write-Host 'smoke: silent uninstall keeps foreign files'
        $sentinel = Join-Path $installDir 'not-ours.txt'
        Set-Content -Path $sentinel -Value 'leave me'
        $p = Start-Process -FilePath (Join-Path $installDir 'Uninstall.exe') `
            -ArgumentList '/S', "_?=$installDir" -Wait -PassThru
        if ($p.ExitCode -ne 0) { throw "uninstaller exited $($p.ExitCode)" }
        if (Test-Path (Join-Path $installDir 'smownload.exe')) { throw 'app still installed' }
        if (Test-Path $lnk) { throw 'shortcut left behind' }
        if (Test-Path $key) { throw 'uninstall registry key left behind' }
        if (-not (Test-Path $sentinel)) { throw 'uninstaller removed a foreign file' }
        Remove-Item $sentinel
        # A silent in-place uninstall can leave Uninstall.exe behind.
        $leftover = Join-Path $installDir 'Uninstall.exe'
        if (Test-Path -LiteralPath $leftover -PathType Leaf) { Remove-Item -LiteralPath $leftover }
        if ((Get-ChildItem -LiteralPath $installDir -Force -ErrorAction SilentlyContinue |
                Measure-Object).Count -eq 0) {
            Remove-Item -LiteralPath $installDir
        }
        Write-Host 'smoke: passed'
    }
} finally {
    Pop-Location
}
