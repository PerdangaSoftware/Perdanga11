@echo off
setlocal EnableDelayedExpansion

:: Check for Administrator privileges
net session >nul 2>&1
if %ERRORLEVEL% neq 0 (
    echo [INFO] Requesting Administrator privileges to install Visual Studio Build Tools...
    powershell -Command "Start-Process cmd -ArgumentList '/c \"\"%~f0\"\"' -Verb RunAs"
    exit /b
)

title Installing Perdanga11 Build Tools
cls
echo =======================================================
echo          Perdanga11 Build Environment Setup
echo =======================================================
echo.
echo [1/2] Installing Inno Setup 6...
winget install --id JRSoftware.InnoSetup --exact --accept-package-agreements --accept-source-agreements --silent
if %ERRORLEVEL% equ 0 (
    echo [OK] Inno Setup 6 installed successfully.
) else (
    echo [INFO] Inno Setup installation finished or was already present.
)

echo.
echo [2/2] Installing Visual Studio 2022 Build Tools (C++ Workload)...
echo Downloading MSVC compiler, Windows 11/10 SDK, and x64 Native Tools.
echo A progress dialog from Visual Studio Installer will appear...
echo Please wait, this may take a few minutes depending on your internet speed.
echo.

winget install --id Microsoft.VisualStudio.2022.BuildTools --exact --accept-package-agreements --accept-source-agreements --override "--passive --wait --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"

echo.
echo =======================================================
echo [OK] Setup completed!
echo.
echo You can now:
echo  1. Open "x64 Native Tools Command Prompt for VS 2022" from Start Menu
echo  2. Or simply run "build.bat" directly to compile Perdanga11!
echo =======================================================
echo.
pause
