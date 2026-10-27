# Builds RYTE on Windows with CMake + Ninja + MSVC.
# Usage:  .\scripts\build.ps1 [-Config Release|Debug] [-QtDir C:\Qt\6.8.3\msvc2022_64] [-NoDeploy]
# By default the Qt DLLs and plugins are deployed next to RYTE.exe so it runs by double-click.
param(
	[ValidateSet('Debug', 'Release')][string]$Config = 'Release',
	[string]$QtDir = $env:QT_ROOT_DIR,
	[switch]$NoDeploy
)
$ErrorActionPreference = 'Continue' # native tools write progress to stderr; rely on exit codes
$root = Split-Path -Parent $PSScriptRoot

if (-not $QtDir) {
	$candidate = Get-ChildItem 'C:\Qt' -Directory -ErrorAction SilentlyContinue |
		Where-Object { $_.Name -match '^6\.' } | Sort-Object Name -Descending | Select-Object -First 1
	if ($candidate) { $QtDir = Join-Path $candidate.FullName 'msvc2022_64' }
}
if (-not (Test-Path "$QtDir\lib\cmake\Qt6")) { throw "Qt 6 not found. Pass -QtDir or set QT_ROOT_DIR." }

# Import the MSVC developer environment so Ninja can find cl.exe.
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
	$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
	$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
	if (-not $vs) { throw 'Visual Studio with the C++ workload was not found.' }
	$env:PATH = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer;$env:PATH"
	$vars = cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>&1 && set"
	foreach ($line in $vars) {
		if ($line -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($matches[1])" -Value $matches[2] }
	}
}

$preset = $Config.ToLower()
# "cmake --build --preset" reads CMakePresets.json from the current folder: build from the
# repository root wherever the script was started (e.g. from inside scripts\).
Push-Location $root
try {
	cmake --preset $preset -S $root "-DCMAKE_PREFIX_PATH=$QtDir"
	if ($LASTEXITCODE) { exit $LASTEXITCODE }
	cmake --build --preset $preset
	if ($LASTEXITCODE) { exit $LASTEXITCODE }
} finally {
	Pop-Location
}

if (-not $NoDeploy) {
	# Copy every Qt DLL and plugin RYTE needs (Multimedia, FFmpeg, image formats…) next to RYTE.exe.
	$out = Join-Path $root "build\Windows\$preset"
	$mode = if ($Config -eq 'Debug') { '--debug' } else { '--release' }
	& "$QtDir\bin\windeployqt.exe" $mode --no-translations --no-system-d3d-compiler --no-opengl-sw --skip-plugin-types position "$out\RYTE.exe" 2>&1 | Out-Null
	if ($LASTEXITCODE) { exit $LASTEXITCODE }
}
Write-Host "Built $root\build\Windows\$preset\RYTE.exe"
