@echo off
setlocal EnableExtensions
set "SRC_DIR=%~dp0"
if "%SRC_DIR:~-1%"=="\" set "SRC_DIR=%SRC_DIR:~0,-1%"

set "FORCE_PORTABLE=0"
set "FORCE_CLEAN=0"
set "RUN_TESTS=0"
if "%NANOLITE_FORCE_PORTABLE%"=="1" set "FORCE_PORTABLE=1"

:parse_args
if "%~1"=="" goto :args_done
if /I "%~1"=="--portable" set "FORCE_PORTABLE=1"
if /I "%~1"=="--clean" set "FORCE_CLEAN=1"
if /I "%~1"=="--test" set "RUN_TESTS=1"
shift
goto :parse_args
:args_done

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

set "PREBUILT_WX_ROOT="
if not "%FORCE_PORTABLE%"=="1" (
    if exist "C:\wxWidgets-3.2.6-src\lib\gcc_lib\libwxbase32u.a" set "PREBUILT_WX_ROOT=C:/wxWidgets-3.2.6-src"
    if not defined PREBUILT_WX_ROOT if exist "C:\wxWidgets-3.2.6-src\lib\gcc_x64_lib\libwxbase32u.a" set "PREBUILT_WX_ROOT=C:/wxWidgets-3.2.6-src"
    if not defined PREBUILT_WX_ROOT if exist "C:\wxWidgets-3.2.6\lib\gcc_lib\libwxbase32u.a" set "PREBUILT_WX_ROOT=C:/wxWidgets-3.2.6"
    if not defined PREBUILT_WX_ROOT if exist "C:\wxWidgets-3.2.6\lib\gcc_x64_lib\libwxbase32u.a" set "PREBUILT_WX_ROOT=C:/wxWidgets-3.2.6"
)

if "%FORCE_PORTABLE%"=="1" (
    set "PATH=%SystemRoot%\System32;%SystemRoot%;%SystemRoot%\System32\Wbem;%SystemRoot%\System32\WindowsPowerShell\v1.0"
    goto :run_bootstrap
)

if not defined PREBUILT_WX_ROOT (
    if not exist "%BUILD_DRV%\toolchain_cache\wxWidgets-3.2.6.tar.bz2" goto :run_bootstrap
)

where gcc >nul 2>&1
if errorlevel 1 goto :run_bootstrap
where g++ >nul 2>&1
if errorlevel 1 goto :run_bootstrap
where windres >nul 2>&1
if errorlevel 1 goto :run_bootstrap
where cmake >nul 2>&1
if errorlevel 1 goto :run_bootstrap

where ninja >nul 2>&1
if not errorlevel 1 goto :check_arch
where mingw32-make >nul 2>&1
if errorlevel 1 goto :run_bootstrap

:check_arch
g++ -dumpmachine 2>nul | findstr /I "x86_64" | findstr /I "mingw" >nul 2>&1
if errorlevel 1 goto :run_bootstrap
goto :toolchain_ready

:run_bootstrap
echo [INFO] Checking / bootstrapping portable MinGW-w64 (UCRT x86_64) and CMake ...
set "EMIT_CMD=%BUILD_DRV%\.toolchain_paths.cmd"
if exist "%EMIT_CMD%" del /F /Q "%EMIT_CMD%" >nul 2>&1
set "PS_BOOT_ARGS=-RootDir %BUILD_DRV% -EmitCmd %EMIT_CMD%"
if "%FORCE_PORTABLE%"=="1" set "PS_BOOT_ARGS=-RootDir %BUILD_DRV% -EmitCmd %EMIT_CMD% -ForcePortable"
powershell -NoProfile -ExecutionPolicy Bypass -File "%BUILD_DRV%\scripts\bootstrap_toolchain.ps1" %PS_BOOT_ARGS%
if errorlevel 1 (
    if exist "%EMIT_CMD%" del /F /Q "%EMIT_CMD%" >nul 2>&1
    echo [ERROR] Automatic portable toolchain bootstrap failed.
    echo         Check internet connectivity or run prepare_offline_cache.bat on an online PC first.
    goto :fail_cleanup
)
if exist "%EMIT_CMD%" (
    call "%EMIT_CMD%"
    del /F /Q "%EMIT_CMD%" >nul 2>&1
)

:toolchain_ready
where gcc >nul 2>&1
if errorlevel 1 (
    echo [ERROR] MinGW-w64 gcc was not found in PATH. MSVC is disabled for this project.
    goto :fail_cleanup
)
where g++ >nul 2>&1
if errorlevel 1 (
    echo [ERROR] MinGW-w64 g++ was not found in PATH. MSVC is disabled for this project.
    goto :fail_cleanup
)
where windres >nul 2>&1
if errorlevel 1 (
    echo [ERROR] MinGW-w64 windres was not found in PATH.
    goto :fail_cleanup
)
where cmake >nul 2>&1
if errorlevel 1 (
    echo [ERROR] CMake was not found in PATH.
    goto :fail_cleanup
)

set "GEN="
where ninja >nul 2>&1
if not errorlevel 1 set "GEN=Ninja"
if not defined GEN (
    where mingw32-make >nul 2>&1
    if not errorlevel 1 set "GEN=MinGW Makefiles"
)
if not defined GEN (
    echo [ERROR] Neither Ninja nor mingw32-make was found in PATH. Visual Studio generators are disabled.
    goto :fail_cleanup
)

if "%FORCE_CLEAN%"=="1" (
    if exist "%BUILD_DRV%\build" (
        echo [INFO] Cleaning %BUILD_DRV%\build ...
        rmdir /S /Q "%BUILD_DRV%\build"
    )
)

set "STALE_CACHE=0"
if not exist "%BUILD_DRV%\build\CMakeCache.txt" goto :cache_check_done

findstr /R /C:"^CMAKE_GENERATOR:INTERNAL=Visual Studio" /C:"^CMAKE_C_COMPILER:FILEPATH=.*cl\.exe" /C:"^CMAKE_CXX_COMPILER:FILEPATH=.*cl\.exe" /C:"^CMAKE_C_COMPILER_ID:INTERNAL=MSVC" /C:"^CMAKE_CXX_COMPILER_ID:INTERNAL=MSVC" "%BUILD_DRV%\build\CMakeCache.txt" >nul 2>&1
if not errorlevel 1 set "STALE_CACHE=1"

findstr /I /R /C:"^CMAKE_HOME_DIRECTORY:INTERNAL=%BUILD_DRV%/" "%BUILD_DRV%\build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 set "STALE_CACHE=1"

findstr /I /R /C:"^CMAKE_GENERATOR:INTERNAL=%GEN%$" "%BUILD_DRV%\build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 set "STALE_CACHE=1"

if "%FORCE_PORTABLE%"=="1" (
    findstr /R /C:"^FORCE_PORTABLE_WX:BOOL=ON$" "%BUILD_DRV%\build\CMakeCache.txt" >nul 2>&1
    if errorlevel 1 set "STALE_CACHE=1"
)

for /f "tokens=2 delims==" %%P in ('findstr /R /C:"^CMAKE_CXX_COMPILER:FILEPATH=" "%BUILD_DRV%\build\CMakeCache.txt" 2^>nul') do (
    if not exist "%%P" set "STALE_CACHE=1"
)
for /f "tokens=2 delims==" %%P in ('findstr /R /C:"^WX_ROOT:PATH=." "%BUILD_DRV%\build\CMakeCache.txt" 2^>nul') do (
    if not exist "%%P\include\wx\wx.h" set "STALE_CACHE=1"
)

if "%STALE_CACHE%"=="1" (
    echo [INFO] Removing stale or cross-PC build cache in %BUILD_DRV%\build ...
    rmdir /S /Q "%BUILD_DRV%\build"
    if exist "%BUILD_DRV%\build" (
        echo [ERROR] Failed to remove stale %BUILD_DRV%\build directory. Make sure NanoLiteVNA.exe is closed.
        goto :fail_cleanup
    )
)
:cache_check_done

set "CMAKE_POLICY_VERSION_MINIMUM=3.5"
set "COMPILER_ARGS=-DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DCMAKE_RC_COMPILER=windres"
set "WX_ARG=-DFORCE_PORTABLE_WX=OFF -DUSE_FETCHCONTENT_WX=ON"

if "%FORCE_PORTABLE%"=="1" (
    set "WX_ARG=-DFORCE_PORTABLE_WX=ON -DUSE_FETCHCONTENT_WX=ON"
    goto :wx_selected
)

if defined PREBUILT_WX_ROOT (
    set "WX_ARG=-DFORCE_PORTABLE_WX=OFF -DWX_ROOT=%PREBUILT_WX_ROOT%"
)

:wx_selected
cmake -S %BUILD_DRV%/ -B %BUILD_DRV%/build -G "%GEN%" -DCMAKE_BUILD_TYPE=Release %COMPILER_ARGS% %WX_ARG%
if errorlevel 1 goto :fail_cleanup

if exist "%BUILD_DRV%\build\NanoVNA_V2_Analyzer.exe" del /F /Q "%BUILD_DRV%\build\NanoVNA_V2_Analyzer.exe" >nul 2>&1
if exist "%BUILD_DRV%\build\NanoVNA_V2_MCP.exe" del /F /Q "%BUILD_DRV%\build\NanoVNA_V2_MCP.exe" >nul 2>&1

cmake --build %BUILD_DRV%/build -j
if errorlevel 1 goto :fail_cleanup

if "%RUN_TESTS%"=="1" (
    echo [INFO] Running core unit tests ...
    "%BUILD_DRV%\build\vna_core_tests.exe"
    if errorlevel 1 goto :fail_cleanup
    echo [INFO] Running GUI smoke test ...
    "%BUILD_DRV%\build\NanoLiteVNA.exe" --smoke-test
    if errorlevel 1 goto :fail_cleanup
)

echo [OK] Binaries:    build\NanoLiteVNA.exe , build\NanoLiteVNA_MCP.exe
echo [OK] Release ZIP: dist\NanoLite_VNA_Suite_win64.zip
echo [OK] Builder ZIP: dist\NanoLite_VNA_Suite_builder.zip
subst %BUILD_DRV% /D >nul 2>&1
exit /b 0

:fail_cleanup
subst %BUILD_DRV% /D >nul 2>&1
exit /b 1

:set_drv_if_empty
if not defined BUILD_DRV set "BUILD_DRV=%~1"
exit /b 0
