param(
    [switch]$Release,
    [switch]$Test,
    [switch]$Package,
    [switch]$Clean
)

$ErrorActionPreference = 'Stop'

$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$BuildDir = Join-Path $Root 'build'
$ReleaseDir = Join-Path $Root 'release-artifacts'

if ($Clean) {
    if (Test-Path $BuildDir) {
        Remove-Item -Recurse -Force $BuildDir
    }
    Write-Host 'Cleaned build directory.'
    exit 0
}

if (-not (Test-Path $BuildDir)) {
    New-Item -ItemType Directory -Path $BuildDir | Out-Null
}

$CoreSources = @(
    'src/fs_ops.cpp',
    'src/fuzzy.cpp',
    'src/viewer.cpp',
    'src/git_status.cpp',
    'src/bookmarks.cpp',
    'src/terminal.cpp',
    'src/ui.cpp'
) | ForEach-Object { Join-Path $Root $_ }

$Flags = @('-std=c++23', '-O2', '-Wall', '-Wextra', '-Werror', "-I$(Join-Path $Root 'include')")
$LinkFlags = @('-static', '-static-libgcc', '-static-libstdc++')
if ($Release -or $Package) {
    $Flags += '-s'
}

$AppOut = Join-Path $BuildDir 'commander-26.exe'
$MainSrc = Join-Path $Root 'src/main.cpp'

Write-Host '[build] Compiling commander-26.exe...'
& g++ @Flags @CoreSources $MainSrc -o $AppOut @LinkFlags
if ($LASTEXITCODE -ne 0) {
    throw "Compilation of commander-26.exe failed with exit code $LASTEXITCODE"
}
Write-Host "[ok] Built $AppOut"

if ($Test) {
    $TestOut = Join-Path $BuildDir 'test_commander26.exe'
    $TestSrc = Join-Path $Root 'tests/test_commander26.cpp'
    Write-Host '[test] Compiling test_commander26.exe...'
    & g++ '-std=c++23' '-O2' '-Wall' '-Wextra' '-Werror' "-I$(Join-Path $Root 'include')" @CoreSources $TestSrc -o $TestOut @LinkFlags
    if ($LASTEXITCODE -ne 0) {
        throw "Compilation of test_commander26.exe failed with exit code $LASTEXITCODE"
    }
    Write-Host '[test] Running test suite...'
    & $TestOut
    if ($LASTEXITCODE -ne 0) {
        throw "Test suite failed with exit code $LASTEXITCODE"
    }
}

if ($Package) {
    if (-not (Test-Path $ReleaseDir)) {
        New-Item -ItemType Directory -Path $ReleaseDir | Out-Null
    }
    $Artifact = Join-Path $ReleaseDir 'commander-26-v1.0.0-windows-x64.exe'
    Copy-Item -Force $AppOut $Artifact
    $Size = (Get-Item $Artifact).Length
    Write-Host "[package] Packaged $Artifact ($Size bytes)"
}
