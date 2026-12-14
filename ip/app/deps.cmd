@echo off
setlocal EnableExtensions
rem ---------------------------------------------------------------------------
rem deps.cmd — install drone-cam-viewer dependencies on Windows via MSYS2.
rem Idempotent: already-installed packages are skipped.
rem ---------------------------------------------------------------------------

rem Locate MSYS2 (an MSYS2_ROOT env var override is honoured automatically).
for %%D in ("%ProgramFiles%\msys64" "C:\msys64" "D:\msys64" "%LOCALAPPDATA%\msys64") do (
    if not defined MSYS2_ROOT if exist "%%~D\usr\bin\pacman.exe" set "MSYS2_ROOT=%%~D"
)
if not defined MSYS2_ROOT (
    echo MSYS2 was not found.
    echo Install it from https://www.msys2.org/ then re-run this script.
    exit /b 1
)

rem Prefer the UCRT64 environment; fall back to MINGW64.
set "MINGW_PREFIX="
if exist "%MSYS2_ROOT%\ucrt64\bin\gcc.exe" (
    set "MINGW_PREFIX=mingw-w64-ucrt-x86_64"
) else if exist "%MSYS2_ROOT%\mingw64\bin\gcc.exe" (
    set "MINGW_PREFIX=mingw-w64-x86_64"
) else (
    echo No MSYS2 mingw environment found (expected ucrt64 or mingw64).
    echo Open "MSYS2 UCRT64" from the Start menu once to initialize it, then re-run.
    exit /b 1
)

echo Installing build tools and GStreamer/GTK dependencies (this may take a while)...
"%MSYS2_ROOT%\usr\bin\pacman.exe" -Sy --noconfirm --needed %MINGW_PREFIX%-toolchain %MINGW_PREFIX%-pkgconf make %MINGW_PREFIX%-gtk3 %MINGW_PREFIX%-gstreamer %MINGW_PREFIX%-gst-plugins-base %MINGW_PREFIX%-gst-plugins-good %MINGW_PREFIX%-gst-plugins-bad
if errorlevel 1 (
    echo Dependency installation failed. See README-windows.md for manual steps.
    exit /b 1
)

echo Dependencies are up to date.
exit /b 0
