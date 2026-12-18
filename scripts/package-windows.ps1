# Builds dist\RYTE-Setup-<version>-x64.exe, RYTE's installer for Windows.
# Usage:  .\scripts\package-windows.ps1 [-QtDir C:\Qt\6.8.3\msvc2022_64] [-SkipBuild]
#
#   1. Release build of RYTE and the installer tools (scripts\build.ps1)
#   2. dist\stage\app: RYTE.exe + Qt (windeployqt) + the VC++ runtime
#   3. dist\stage\kit: the setup window (RYTE-Installer.exe) + its Qt runtime
#   4. ryte_pack joins the setup stub, the kit and the app into one .exe
param(
	[string]$QtDir = $env:QT_ROOT_DIR,
	[switch]$SkipBuild
)
$ErrorActionPreference = 'Continue' # native tools write warnings to stderr; rely on exit codes
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'build\Windows\release'
$dist = Join-Path $root 'dist'

if (-not $QtDir) {
	$candidate = Get-ChildItem 'C:\Qt' -Directory -ErrorAction SilentlyContinue |
		Where-Object { $_.Name -match '^6\.' } | Sort-Object Name -Descending | Select-Object -First 1
	if ($candidate) { $QtDir = Join-Path $candidate.FullName 'msvc2022_64' }
}

if (-not $SkipBuild) {
	& (Join-Path $PSScriptRoot 'build.ps1') -Config Release -QtDir $QtDir -NoDeploy
	if ($LASTEXITCODE) { exit $LASTEXITCODE }
}
foreach ($exe in 'RYTE.exe', 'RYTE-Installer.exe', 'RYTE-Setup-stub.exe', 'ryte_pack.exe') {
	if (-not (Test-Path (Join-Path $build $exe))) { throw "$exe was not built" }
}

# The VC++ runtime DLLs, shipped next to the programs (app-local deployment).
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$crt = Get-ChildItem "$vs\VC\Redist\MSVC" -Directory | Sort-Object Name -Descending |
	ForEach-Object { Get-ChildItem "$($_.FullName)\x64" -Directory -Filter 'Microsoft.VC*.CRT' -ErrorAction SilentlyContinue } |
	Select-Object -First 1
if (-not $crt) { throw 'VC++ redistributable files not found' }

$deployArgs = '--release', '--no-translations', '--no-system-d3d-compiler', '--no-opengl-sw', '--no-compiler-runtime', '--skip-plugin-types', 'position'

Remove-Item -Recurse -Force (Join-Path $dist 'stage') -ErrorAction SilentlyContinue
$app = Join-Path $dist 'stage\app'
$kit = Join-Path $dist 'stage\kit'
New-Item -ItemType Directory -Force $app, $kit | Out-Null

Write-Host 'Staging RYTE...'
Copy-Item (Join-Path $build 'RYTE.exe') $app
& "$QtDir\bin\windeployqt.exe" @deployArgs (Join-Path $app 'RYTE.exe') 2>&1 | Out-Null
if ($LASTEXITCODE) { throw 'windeployqt failed for RYTE' }
# The extension host (runs JavaScript extensions); it needs only Qt Core, already deployed.
$exthost = Join-Path $build 'ryte-exthost.exe'
if (Test-Path $exthost) { Copy-Item $exthost $app }
# Reversing: Ghidra's decompiler with its CPU specs, and the Java decompilers (CFR, Vineflower).
$decompile = Join-Path $build 'ryte-decompile.exe'
if (Test-Path $decompile) { Copy-Item $decompile $app }
foreach ($dir in 'decompiler', 'java', 'licenses') {
	$from = Join-Path $build $dir
	if (Test-Path $from) { Copy-Item -Recurse $from $app }
}
# The terminal edition, `ryte` (bin\ is what the installer puts on PATH).
$cli = Join-Path $build 'bin\ryte.exe'
if (Test-Path $cli) {
	New-Item -ItemType Directory -Force (Join-Path $app 'bin') | Out-Null
	Copy-Item $cli (Join-Path $app 'bin')
} else {
	Write-Warning 'bin\ryte.exe was not built (is Rust installed?); the package has no terminal edition'
}
Copy-Item "$($crt.FullName)\*.dll" $app

Write-Host 'Staging the setup window...'
Copy-Item (Join-Path $build 'RYTE-Installer.exe') $kit
& "$QtDir\bin\windeployqt.exe" @deployArgs --no-quick-import (Join-Path $kit 'RYTE-Installer.exe') 2>&1 | Out-Null
if ($LASTEXITCODE) { throw 'windeployqt failed for the installer' }
# The setup window only needs Qt Core/Gui/Widgets and the Windows platform plugin; keep the splash short.
foreach ($extra in 'generic', 'iconengines', 'imageformats', 'networkinformation', 'tls', 'Qt6Network.dll', 'Qt6Pdf.dll', 'Qt6Svg.dll') {
	Remove-Item -Recurse -Force (Join-Path $kit $extra) -ErrorAction SilentlyContinue
}
Copy-Item "$($crt.FullName)\*.dll" $kit

$version = (Select-String -Path (Join-Path $root 'CMakeLists.txt') -Pattern '^\s*VERSION\s+([0-9.]+)').Matches[0].Groups[1].Value
$out = Join-Path $dist "RYTE-Setup-$version-x64.exe"
& (Join-Path $build 'ryte_pack.exe') --stub (Join-Path $build 'RYTE-Setup-stub.exe') --kit $kit --app $app --version $version --out $out | Select-Object -Last 1
if ($LASTEXITCODE) { throw 'ryte_pack failed' }
Write-Host "Created $out"
