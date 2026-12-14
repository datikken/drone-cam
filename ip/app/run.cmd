@echo off
setlocal EnableExtensions
rem ---------------------------------------------------------------------------
rem run.cmd — build (if needed), verify/install dependencies, and launch
rem drone-cam-viewer on Windows 10/11.
rem ---------------------------------------------------------------------------

set "SCRIPT_DIR=%~dp0"

rem Locate MSYS2 (an MSYS2_ROOT env var override is honoured automatically).
for %%D in ("%ProgramFiles%\msys64" "C:\msys64" "D:\msys64" "%LOCALAPPDATA%\msys64") do (
    if not defined MSYS2_ROOT if exist "%%~D\usr\bin\pacman.exe" set "MSYS2_ROOT=%%~D"
)
if not defined MSYS2_ROOT (
    echo MSYS2 was not found. Install it from https://www.msys2.org/ and re-run.
    exit /b 1
)

rem Prefer UCRT64; fall back to MINGW64.
set "MINGW_BIN="
set "MSYS_BIN_DIR="
if exist "%MSYS2_ROOT%\ucrt64\bin\gcc.exe" (
    set "MINGW_BIN=%MSYS2_ROOT%\ucrt64\bin"
    set "MSYS_BIN_DIR=/ucrt64/bin"
) else if exist "%MSYS2_ROOT%\mingw64\bin\gcc.exe" (
    set "MINGW_BIN=%MSYS2_ROOT%\mingw64\bin"
    set "MSYS_BIN_DIR=/mingw64/bin"
) else (
    echo No MSYS2 mingw environment found. Open "MSYS2 UCRT64" once, then re-run.
    exit /b 1
)

rem 1. Ensure dependencies are installed.
call "%SCRIPT_DIR%deps.cmd"
if errorlevel 1 exit /b 1

rem 2. Build if the executable is missing.
set "EXE=%SCRIPT_DIR%drone-cam-viewer.exe"
if not exist "%EXE%" (
    echo Building drone-cam-viewer.exe ...
    call :to_msys "%SCRIPT_DIR%"
    "%MSYS2_ROOT%\usr\bin\bash.exe" -lc "export PATH=%MSYS_BIN_DIR%:/usr/bin:/bin; cd '%MSYS_PATH%' && make"
    if errorlevel 1 (
        echo Build failed. Open the MSYS2 UCRT64 shell and run `make` manually.
        exit /b 1
    )
)

rem 3. Launch with the MSYS2 DLL directories on PATH.
set "PATH=%MINGW_BIN%;%MSYS2_ROOT%\usr\bin;%PATH%"
start "" "%EXE%"
exit /b 0

rem ---- helpers ---------------------------------------------------------------
:to_msys
rem Convert a Windows path (e.g. C:\msys64\foo) to an MSYS path (/c/msys64/foo).
set "WP=%~1"
set "WP=%WP:\=/%"
set "DRV=%WP:~0,1%"
for %%L in (a b c d e f g h i j k l m n o p q r s t u v w x y z) do if /I "%DRV%"=="%%L" set "MSYS_PATH=/%%L%WP:~2%"
goto :eof
