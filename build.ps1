$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$outDir = Join-Path $root "build"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

# Auto-locate clang++ & windres (llvm-mingw or Windhawk Compiler or PATH)
$clangCandidates = @(
    "$env:LOCALAPPDATA\Programs\llvm-mingw\bin\x86_64-w64-mingw32-clang++.exe",
    "C:\Program Files\Windhawk\Compiler\bin\clang++.exe",
    "clang++.exe"
)
$cxx = $null
foreach ($c in $clangCandidates) {
    if ((Test-Path $c) -or (Get-Command $c -ErrorAction SilentlyContinue)) {
        $cxx = $c
        break
    }
}
if (-not $cxx) { throw "Nie znaleziono kompilatora clang++ (llvm-mingw)." }

$windresCandidates = @(
    "$env:LOCALAPPDATA\Programs\llvm-mingw\bin\x86_64-w64-mingw32-windres.exe",
    "C:\Program Files\Windhawk\Compiler\bin\windres.exe",
    "x86_64-w64-mingw32-windres.exe",
    "windres.exe"
)
$windres = $null
foreach ($w in $windresCandidates) {
    if ((Test-Path $w) -or (Get-Command $w -ErrorAction SilentlyContinue)) {
        $windres = $w
        break
    }
}
if (-not $windres) { throw "Nie znaleziono narzedzia windres." }

# 1. Compile application Windows resources (multi-res icon + manifest + version info)
$appRc  = Join-Path $root "src\resources.rc"
$appRes = Join-Path $outDir "app.res"
Write-Host "Kompiluje zasoby aplikacji ($appRc)..."
& $windres -I (Join-Path $root "src") -i $appRc -O coff -o $appRes
if ($LASTEXITCODE -ne 0) { throw "windres app.res blad: $LASTEXITCODE" }

# 2. Build IslandPerfHud.exe (portable single-EXE with embedded icon)
$sources = @(
    "src\main.cpp",
    "src\config\config.cpp",
    "src\telemetry\etw_fps.cpp",
    "src\telemetry\gpu_provider.cpp",
    "src\telemetry\cpu_provider.cpp",
    "src\telemetry\telemetry_hub.cpp",
    "src\ui\overlay_window.cpp",
    "src\ui\tray_icon.cpp",
    "src\ui\settings_window.cpp",
    "src\utils\updater.cpp"
) | ForEach-Object { Join-Path $root $_ }

$exePath = Join-Path $outDir "IslandPerfHud.exe"
Write-Host "Kompiluje $exePath ..."
$commonFlags = @(
    "-std=c++20",
    "-O2",
    "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-DUNICODE", "-D_UNICODE", "-DNOMINMAX", "-DWIN32_LEAN_AND_MEAN",
    "-D_WIN32_WINNT=0x0A00", "-DNTDDI_VERSION=0x0A00000C",
    "-municode",
    "-mwindows",
    "-static"
)

& $cxx @commonFlags @sources $appRes -o $exePath `
    -ld3d11 -ldxgi -ld2d1 -ldwrite -ldcomp -ldwmapi -luxtheme -lwinhttp `
    -lpdh -lpowrprof -ladvapi32 -lcomctl32 -lcomdlg32 -lshell32 -luser32 -lgdi32 -lole32 -lpsapi
if ($LASTEXITCODE -ne 0) { throw "Kompilacja IslandPerfHud.exe nie powiodla sie ($LASTEXITCODE)" }

$info = Get-Item $exePath
Write-Host "OK: $exePath ($([math]::Round($info.Length / 1KB, 1)) KB)"

# 3. Compile installer resources (embeds freshly built IslandPerfHud.exe + icon + manifest)
$setupRc  = Join-Path $root "installer\setup.rc"
$setupRes = Join-Path $outDir "setup.res"
Write-Host "Kompiluje zasoby instalatora ($setupRc)..."
& $windres -I (Join-Path $root "installer") -i $setupRc -O coff -o $setupRes
if ($LASTEXITCODE -ne 0) { throw "windres setup.res blad: $LASTEXITCODE" }

# 4. Build IslandPerfHud-Setup.exe (dark-themed installer with uninstaller + GitHub updater)
$setupExe = Join-Path $outDir "IslandPerfHud-Setup.exe"
Write-Host "Kompiluje $setupExe ..."
$setupSources = @(
    (Join-Path $root "installer\setup.cpp"),
    (Join-Path $root "src\utils\updater.cpp")
)
& $cxx @commonFlags @setupSources $setupRes -o $setupExe `
    -lwinhttp -ldwmapi -lcomctl32 -lshell32 -lole32 -luuid -ladvapi32 -luser32 -lgdi32
if ($LASTEXITCODE -ne 0) { throw "Kompilacja IslandPerfHud-Setup.exe nie powiodla sie ($LASTEXITCODE)" }

$sInfo = Get-Item $setupExe
Write-Host "OK: $setupExe ($([math]::Round($sInfo.Length / 1KB, 1)) KB)"
