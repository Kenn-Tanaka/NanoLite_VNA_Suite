@echo off
setlocal EnableExtensions

set "NO_PAUSE=0"
set "PASS_ARGS="

:parse
if "%~1"=="" goto :run
if /I "%~1"=="--no-pause" (
    set "NO_PAUSE=1"
) else (
    call :append_arg "%~1"
)
shift
goto :parse

:run
echo ============================================================================
echo  NanoLite VNA Suite - Standalone Portable Builder
echo  (Auto-provisions portable MinGW-w64 + CMake + static wxWidgets if needed)
echo ============================================================================
echo.

call "%~dp0build.bat" --test %PASS_ARGS%
set "RC=%errorlevel%"

echo.
if "%RC%"=="0" (
    echo ============================================================================
    echo  [SUCCESS] Build and verification completed successfully!
    echo    - GUI Application : build\NanoLiteVNA.exe
    echo    - MCP Server      : build\NanoLiteVNA_MCP.exe
    echo    - Release Package : dist\NanoLite_VNA_Suite_win64.zip
    echo ============================================================================
) else (
    echo ============================================================================
    echo  [FAILED] Build or verification exited with code %RC%.
    echo           See docs\BUILDER_GUIDE.md for troubleshooting tips.
    echo ============================================================================
)

if "%NO_PAUSE%"=="1" exit /b %RC%
echo %CMDCMDLINE% | findstr /I /C:"/c" >nul 2>&1
if not errorlevel 1 pause
exit /b %RC%

:append_arg
if defined PASS_ARGS (
    set "PASS_ARGS=%PASS_ARGS% %~1"
) else (
    set "PASS_ARGS=%~1"
)
exit /b 0
