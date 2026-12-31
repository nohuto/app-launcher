@echo off
cd /d "%~dp0"
set "ISCC=%userprofile%\AppData\Local\Programs\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%ProgramFiles%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" echo Inno Setup 6 was not found. & exit /b 1
"%ISCC%" app-launcher.iss || exit /b 1
for /f "delims=" %%v in ('powershell -NoProfile -Command "(Get-Item '..\build\x64-release\Release\app-launcher.exe').VersionInfo.FileVersion"') do set "VERSION=%%v"
powershell -NoProfile -ExecutionPolicy Bypass -File ..\sign.ps1 "..\build\dist\app-launcher-Setup-%VERSION%-x64.exe"
exit /b %errorlevel%
