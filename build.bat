@echo off
cd /d "%~dp0"

if /I "%~1"=="dev" goto :dev

cmake --preset x64-release || exit /b 1
cmake --build --preset x64-release || exit /b 1

set "OUT=build\x64-release\Release"
for /f "delims=" %%v in ('powershell -NoProfile -Command "(Get-Item '%OUT%\app-launcher.exe').VersionInfo.FileVersion"') do set "VERSION=%%v"
set "ZIP=build\dist\app-launcher-Portable-%VERSION%-x64.zip"
if exist "%OUT%\app-launcher.exe.sig" del "%OUT%\app-launcher.exe.sig"
if exist "%OUT%\app-launcher.exe.sig" exit /b 1
if exist "%ZIP%.sig" del "%ZIP%.sig"
if exist "%ZIP%.sig" exit /b 1
powershell -NoProfile -ExecutionPolicy Bypass -File sign.ps1 "%OUT%\app-launcher.exe" || exit /b 1
set "FILES=app-launcher.exe"
if exist "%OUT%\app-launcher.exe.sig" set "FILES=app-launcher.exe app-launcher.exe.sig"
if not exist build\dist mkdir build\dist
"%SystemRoot%\System32\tar.exe" -a -cf "%ZIP%" -C "%OUT%" %FILES% || exit /b 1
powershell -NoProfile -ExecutionPolicy Bypass -File sign.ps1 "%ZIP%"
exit /b %errorlevel%

:dev
cmake --preset x64-dev || exit /b 1
cmake --build --preset x64-dev
exit /b %errorlevel%
