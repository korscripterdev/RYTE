@echo off
rem Double-click to open the RYTE build menu. The menu is a small Rust program: a prebuilt copy
rem in build-tools\bin is used when present, otherwise it is compiled once with cargo.
setlocal EnableDelayedExpansion
cd /d "%~dp0.."
if exist build-tools\bin\ryte-build.exe ( build-tools\bin\ryte-build.exe %* & goto done )
if exist cli\target\release\ryte-build.exe ( cli\target\release\ryte-build.exe %* & goto done )
set "CARGO="
for /f "delims=" %%c in ('where cargo 2^>nul') do set "CARGO=%%c"
if not defined CARGO if exist "%USERPROFILE%\.cargo\bin\cargo.exe" set "CARGO=%USERPROFILE%\.cargo\bin\cargo.exe"
rem Rust on Windows links with the MSVC tools, so those come first.
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "HASVS="
if exist "%VSWHERE%" for /f "delims=" %%v in ('"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath') do set "HASVS=1"
if not defined HASVS (
  echo The Visual Studio C++ build tools are needed and not installed.
  set /p ANSWER=Install them now with winget? [y/n] 
  if /i "!ANSWER!"=="y" ( winget install -e --id Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended" ) else ( echo Get them from https://visualstudio.microsoft.com/visual-cpp-build-tools/ & goto done )
)
if not defined CARGO (
  echo The build menu is compiled with Rust once, and Rust is not installed.
  set /p ANSWER=Install Rust now with winget? [y/n] 
  if /i not "!ANSWER!"=="y" ( echo Get Rust from https://rustup.rs, then run this again. & goto done )
  winget install -e --accept-package-agreements --accept-source-agreements --id Rustlang.Rustup || ( echo Installing Rust failed. Get it from https://rustup.rs & goto done )
  set "CARGO=%USERPROFILE%\.cargo\bin\cargo.exe"
)
"!CARGO!" run --quiet --release --manifest-path cli\Cargo.toml --bin ryte-build -- %*
:done
pause
