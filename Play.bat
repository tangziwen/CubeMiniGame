@echo off
setlocal
set "GAME_ROOT=%~dp0"
set "GAME_EXE=%GAME_ROOT%build\windows-msvc\RelWithDebInfo\CubeClient.exe"

if not exist "%GAME_EXE%" (
    echo CubeClient.exe was not found. Build the windows-msvc-relwithdebinfo preset first.
    pause
    exit /b 1
)

rem Minimize the debug console. The game creates its own window.
start "" /min /d "%GAME_ROOT%" "%GAME_EXE%" --root-dir .
if errorlevel 1 (
    pause
    exit /b 1
)
