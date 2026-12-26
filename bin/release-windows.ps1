param(
    [Parameter(Mandatory = $true)][string]$QtRoot,
    [Parameter(Mandatory = $true)][string]$FfmpegDir,
    [Parameter(Mandatory = $true)][string]$FontsDir,
    [Parameter(Mandatory = $true)][string]$NoticesDir
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Invoke-Checked {
    param([string]$Program, [string[]]$Arguments)
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$Program exited with code $LASTEXITCODE"
    }
}

function Assert-X64Exe {
    param([string]$Path)
    $stream = [IO.File]::OpenRead($Path)
    try {
        $reader = [IO.BinaryReader]::new($stream)
        if ($reader.ReadUInt16() -ne 0x5A4D) { throw "Not a Windows executable: $Path" }
        $stream.Position = 0x3C
        $stream.Position = $reader.ReadUInt32()
        if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664) {
            throw "Not a Windows x64 executable: $Path"
        }
    } finally {
        $stream.Dispose()
    }
}

if ($env:OS -ne 'Windows_NT') { throw 'Run this script on Windows.' }
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$QtRoot = (Resolve-Path $QtRoot).Path
$FfmpegDir = (Resolve-Path $FfmpegDir).Path
$FontsDir = (Resolve-Path $FontsDir).Path
$NoticesDir = (Resolve-Path $NoticesDir).Path
$qtBin = Join-Path $QtRoot 'bin'
$deployQt = Join-Path $qtBin 'windeployqt.exe'
$ffmpeg = Join-Path $FfmpegDir 'ffmpeg.exe'
$ffprobe = Join-Path $FfmpegDir 'ffprobe.exe'
$regular = Join-Path $FontsDir 'LiberationSans-Regular.ttf'
$bold = Join-Path $FontsDir 'LiberationSans-Bold.ttf'
foreach ($path in @($deployQt, $ffmpeg, $ffprobe, $regular, $bold)) {
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing dependency: $path" }
}
if (!(Get-ChildItem -LiteralPath $NoticesDir -Recurse -File | Select-Object -First 1)) {
    throw 'NoticesDir must contain the third-party license and notice files.'
}
Assert-X64Exe $ffmpeg
Assert-X64Exe $ffprobe

$out = Join-Path $root 'build/windows-release'
$build = Join-Path $out 'build'
$work = Join-Path $out ([Guid]::NewGuid().ToString('N'))
$stage = Join-Path $work 'Keyfable'
$testTools = Join-Path $build 'tools'
$savedPath = $env:PATH
$savedBackend = $env:QT_QUICK_BACKEND
$savedPlatform = $env:QT_QPA_PLATFORM
$savedScreenshot = $env:OMARCHY_LOOK_SCREENSHOT
$savedKeys = $env:OMARCHY_LOOK_KEYS
$qtOverrides = @('QT_PLUGIN_PATH', 'QT_QPA_PLATFORM_PLUGIN_PATH', 'QML_IMPORT_PATH', 'QML2_IMPORT_PATH')
$savedQtOverrides = @{}
foreach ($name in $qtOverrides) {
    $savedQtOverrides[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
}

try {
    New-Item -ItemType Directory -Force -Path $testTools, $stage | Out-Null
    $env:PATH = "$qtBin;$testTools;$FfmpegDir;$savedPath"
    # Run in an x64 Native Tools Command Prompt (MSVC + Ninja).
    Invoke-Checked cmake @('-S', $root, '-B', $build, '-G', 'Ninja',
        '-DCMAKE_BUILD_TYPE=Release', "-DCMAKE_PREFIX_PATH=$QtRoot", '-DCMAKE_CXX_COMPILER=cl')
    Invoke-Checked cmake @('--build', $build, '--parallel')
    $exe = Join-Path $build 'Keyfable.exe'
    Assert-X64Exe $exe
    Copy-Item $ffmpeg, $ffprobe -Destination $testTools -Force
    $env:QT_QUICK_BACKEND = 'software'
    Invoke-Checked ctest @('--test-dir', $build, '--output-on-failure', '--no-tests=error')

    Copy-Item $exe -Destination $stage
    Invoke-Checked $deployQt @('--release', '--qmldir', (Join-Path $root 'src'),
        '--compiler-runtime', (Join-Path $stage 'Keyfable.exe'))
    New-Item -ItemType Directory -Path (Join-Path $stage 'tools'), (Join-Path $stage 'fonts'), (Join-Path $stage 'licenses') | Out-Null
    Copy-Item $ffmpeg -Destination (Join-Path $stage 'tools')
    Copy-Item $regular, $bold -Destination (Join-Path $stage 'fonts')
    Copy-Item (Join-Path $NoticesDir '*') -Destination (Join-Path $stage 'licenses') -Recurse
    foreach ($name in @('LICENSE', 'README.md', 'CHANGELOG.md')) {
        Copy-Item (Join-Path $root $name) -Destination $stage
    }
    if (!(Test-Path (Join-Path $stage 'platforms/qwindows.dll'))) {
        throw 'Missing Qt Windows platform plugin.'
    }

    $candidate = Join-Path $work 'Keyfable-Windows-x64.zip'
    Compress-Archive -Path $stage -DestinationPath $candidate
    $unpacked = Join-Path $work 'unpacked'
    Expand-Archive -LiteralPath $candidate -DestinationPath $unpacked
    $portable = Join-Path $unpacked 'Keyfable'
    $portableExe = Join-Path $portable 'Keyfable.exe'
    Assert-X64Exe $portableExe

    # Do not use the development Qt or FFmpeg on PATH during the portable check.
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    foreach ($name in $qtOverrides) {
        [Environment]::SetEnvironmentVariable($name, $null, 'Process')
    }
    Invoke-Checked (Join-Path $portable 'tools/ffmpeg.exe') @('-version')
    $env:QT_QPA_PLATFORM = 'windows'
    $env:OMARCHY_LOOK_SCREENSHOT = Join-Path $work 'smoke.png'
    $env:OMARCHY_LOOK_KEYS = 'F3'
    $process = Start-Process -FilePath $portableExe -WorkingDirectory $portable -PassThru
    if (!$process.WaitForExit(30000)) {
        $process.Kill()
        throw 'Portable Keyfable did not exit after the screenshot smoke test.'
    }
    if ($process.ExitCode -ne 0 -or !(Test-Path $env:OMARCHY_LOOK_SCREENSHOT -PathType Leaf) -or
            (Get-Item -LiteralPath $env:OMARCHY_LOOK_SCREENSHOT).Length -eq 0) {
        throw 'Portable Keyfable failed its launch and lesson-library smoke test.'
    }

    $zip = Join-Path $out 'Keyfable-Windows-x64.zip'
    Copy-Item $candidate -Destination $zip -Force
    $hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  Keyfable-Windows-x64.zip" | Set-Content -Encoding ascii (Join-Path $out 'SHA256SUMS')
    Write-Host "Verified archive: $zip"
    Write-Host "Smoke screenshot: $env:OMARCHY_LOOK_SCREENSHOT"
} finally {
    $env:PATH = $savedPath
    $env:QT_QUICK_BACKEND = $savedBackend
    $env:QT_QPA_PLATFORM = $savedPlatform
    $env:OMARCHY_LOOK_SCREENSHOT = $savedScreenshot
    $env:OMARCHY_LOOK_KEYS = $savedKeys
    foreach ($name in $qtOverrides) {
        [Environment]::SetEnvironmentVariable($name, $savedQtOverrides[$name], 'Process')
    }
}
