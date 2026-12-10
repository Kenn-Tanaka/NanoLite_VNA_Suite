@echo off
setlocal EnableExtensions
set "SRC_DIR=%~dp0"
if "%SRC_DIR:~-1%"=="\" set "SRC_DIR=%SRC_DIR:~0,-1%"

set "BUILD_DRV="
for %%D in (V W X Y Z U T S R) do (
    if not exist %%D:\ (
        call :set_drv_if_empty %%D:
    )
)
if not defined BUILD_DRV (
    subst V: /D >nul 2>&1
    set "BUILD_DRV=V:"
)

subst %BUILD_DRV% "%SRC_DIR%"
if errorlevel 1 (
    echo [ERROR] Failed to map virtual drive %BUILD_DRV% to "%SRC_DIR%".
    exit /b 1
)

echo ============================================================================
echo  NanoLite VNA Suite - Offline Toolchain Cache Downloader
echo  Populates toolchain_cache\ (MinGW-w64 + CMake + wxWidgets 3.2.6)
echo  so this folder can be copied and built on an air-gapped / offline PC.
echo ============================================================================
echo.

powershell -NoProfile -ExecutionPolicy Bypass -File "%BUILD_DRV%\scripts\bootstrap_toolchain.ps1" -RootDir %BUILD_DRV% -PopulateOfflineCache
set "RC=%errorlevel%"

subst %BUILD_DRV% /D >nul 2>&1
exit /b %RC%

:set_drv_if_empty
if not defined BUILD_DRV set "BUILD_DRV=%~1"
exit /b 0
