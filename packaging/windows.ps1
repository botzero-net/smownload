# Build a portable Windows zip: smownload.exe + Qt runtime + helper tools.
# Run from the repository root on Windows with MSVC and Qt 6.8.3 on PATH
# (CI uses jurplel/install-qt-action, which provides both and windeployqt).
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Invoke-Native([string]$File, [string[]]$Arguments) {
    & $File @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$File $($Arguments -join ' ') failed with exit $LASTEXITCODE" }
}

$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    Invoke-Native cmake @('-S', '.', '-B', 'build')
    Invoke-Native cmake @('--build', 'build', '--config', 'Release')
    $env:QT_QUICK_BACKEND = 'software'
    # Qt's offscreen plugin doesn't use the native Windows font database.
    $env:QT_QPA_FONTDIR = Join-Path $env:WINDIR 'Fonts'
    $env:QT_FORCE_STDERR_LOGGING = '1'
    $env:SMOWNLOAD_TEST_SCREENSHOT = Join-Path $root 'build\completed.png'
    try {
        Invoke-Native ctest @('--test-dir', 'build', '-C', 'Release',
                             '--output-on-failure', '--no-tests=error')
    } finally {
        if (Test-Path 'build\smownload-tests.txt') { Get-Content 'build\smownload-tests.txt' }
    }

    $stage = Join-Path $root ("build\stage-" + [guid]::NewGuid().ToString('N'))
    $app   = Join-Path $stage 'Smownload'
    New-Item -ItemType Directory -Path $app | Out-Null
    Copy-Item 'build\Release\smownload.exe' $app

    # Deploy Qt: QML imports, SVG imageformat, offscreen + windows platforms,
    # Schannel TLS backend. windeployqt is on PATH with Qt.
    Invoke-Native windeployqt @(
        '--release', '--qmldir', 'src', '--no-translations',
        '--no-compiler-runtime', '--no-system-d3d-compiler',
        '--no-system-dxc-compiler', '--no-opengl-sw',
        (Join-Path $app 'smownload.exe'))
    # windeployqt covers what the binary imports, but a few plugins we need at
    # runtime are loaded dynamically -- copy them explicitly.
    $qtBin = Split-Path -Parent (Get-Command windeployqt).Source
    $qtDir = Split-Path -Parent $qtBin
    foreach ($file in 'imageformats\qsvg.dll', 'iconengines\qsvgicon.dll',
                      'platforms\qoffscreen.dll', 'tls\qschannelbackend.dll') {
        $target = Join-Path $app $file
        New-Item -Force -ItemType Directory -Path (Split-Path -Parent $target) | Out-Null
        Copy-Item -Force (Join-Path $qtDir "plugins\$file") $target
    }
    Copy-Item -Force (Join-Path $qtBin 'Qt6Svg.dll') $app

    # The package must not contain system redistributables.
    if (Get-ChildItem -Path $app -File -Recurse | Where-Object {
            $_.Name -match '^(D3Dcompiler_.*|dxcompiler|dxil|opengl32sw|vcruntime\d+.*|msvcp\d+.*)\.dll$|^vc_redist.*\.exe$' }) {
        throw 'Unexpected bundled system runtime'
    }

    # Helper tools, hash-verified, under tools/ next to the exe.
    Invoke-Native python @('packaging\fetch.py', 'windows', (Join-Path $app 'tools'))
    Invoke-Native (Join-Path $app 'tools\yt-dlp.exe') @('--version')
    Invoke-Native (Join-Path $app 'tools\ffmpeg.exe') @('-version')
    Invoke-Native (Join-Path $app 'tools\deno.exe') @('--version')

    # Notices and licenses.
    Copy-Item 'LICENSE' $app
    Copy-Item 'packaging\THIRD-PARTY-NOTICES.md' $app
    Copy-Item -Recurse 'packaging\licenses' (Join-Path $app 'licenses')

    # Release builds embed the first-party source archive + commit created by
    # the workflow; plain local builds skip this.
    if ($env:GITHUB_ACTIONS -eq 'true') {
        Copy-Item 'build\source\smownload-source.zip', 'build\source\SOURCE-COMMIT.txt' $app
    }

    # Offscreen smoke: the app must start, paint a frame, and exit cleanly.
    $png = Join-Path $stage 'smoke.png'
    $env:QT_QPA_PLATFORM = 'offscreen'
    $env:QT_QUICK_BACKEND = 'software'
    $env:OMARCHY_LOOK_SCREENSHOT = $png
    $p = Start-Process -FilePath (Join-Path $app 'smownload.exe') -Wait -PassThru
    if ($p.ExitCode -ne 0) { throw "offscreen smoke exited $($p.ExitCode)" }
    if (-not (Test-Path $png)) { throw 'offscreen smoke produced no screenshot' }

    New-Item -ItemType Directory -Force -Path 'dist' | Out-Null
    $zip = Join-Path $root 'dist\Smownload-Windows-x64.zip'
    Compress-Archive -Force -Path $app -DestinationPath $zip
    (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower() +
        "  Smownload-Windows-x64.zip" |
        Out-File -Encoding ascii "$zip.sha256"
    Write-Host "ok -> $zip"

    # The NSIS setup is built from the same staged payload: CI always, local
    # builds only when asked (needs NSIS + ImageMagick + Python).
    if ($env:GITHUB_ACTIONS -eq 'true' -or $env:SMOWNLOAD_BUILD_INSTALLER -eq '1') {
        $versionLine = Select-String -Path 'build\CMakeCache.txt' `
            -Pattern '^CMAKE_PROJECT_VERSION:STATIC=(\S+)$'
        $ver = $versionLine.Matches[0].Groups[1].Value
        & "$PSScriptRoot\windows-installer.ps1" -AppDir $app -Version $ver
    }
} finally {
    Pop-Location
}
