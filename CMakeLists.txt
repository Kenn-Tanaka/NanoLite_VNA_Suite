cmake_minimum_required(VERSION 3.20)

if(CMAKE_GENERATOR MATCHES "Visual Studio")
    message(FATAL_ERROR "Visual Studio / MSVC generators are disabled for this project. Use MinGW-w64 g++ (e.g. run build.bat or configure with -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++).")
endif()

# Extract Calendar Version (Ver. yyyymmdd.n -> YYYY.M.D.N) from src/app_version.hpp
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/app_version.hpp" _APP_VER_HDR)
string(REGEX MATCH "#define[ \t]+NANOLITE_VER_YEAR[ \t]+([0-9]+)" _ "${_APP_VER_HDR}")
set(_NANOLITE_VER_Y "${CMAKE_MATCH_1}")
string(REGEX MATCH "#define[ \t]+NANOLITE_VER_MONTH[ \t]+([0-9]+)" _ "${_APP_VER_HDR}")
set(_NANOLITE_VER_M "${CMAKE_MATCH_1}")
string(REGEX MATCH "#define[ \t]+NANOLITE_VER_DAY[ \t]+([0-9]+)" _ "${_APP_VER_HDR}")
set(_NANOLITE_VER_D "${CMAKE_MATCH_1}")
string(REGEX MATCH "#define[ \t]+NANOLITE_VER_REV[ \t]+([0-9]+)" _ "${_APP_VER_HDR}")
set(_NANOLITE_VER_R "${CMAKE_MATCH_1}")
project(NanoLite_VNA_Suite VERSION "${_NANOLITE_VER_Y}.${_NANOLITE_VER_M}.${_NANOLITE_VER_D}.${_NANOLITE_VER_R}" LANGUAGES C CXX)

if(MSVC OR (WIN32 AND NOT MINGW))
    message(FATAL_ERROR "MSVC and non-MinGW Windows compilers are disabled for this project. Use MinGW-w64 g++ (e.g. run build.bat or pass -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++).")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(FORCE_PORTABLE_WX "Ignore prebuilt C:/wxWidgets-* and build wxWidgets 3.2.6 from source via FetchContent" OFF)

# Prefer prebuilt MinGW static wxWidgets if available (unless FORCE_PORTABLE_WX is ON)
set(DEFAULT_WX_ROOT "")
if(NOT FORCE_PORTABLE_WX)
    foreach(_root IN ITEMS "C:/wxWidgets-3.2.6-src" "C:/wxWidgets-3.2.6")
        if(EXISTS "${_root}/lib/gcc_lib/libwxbase32u.a" OR EXISTS "${_root}/lib/gcc_x64_lib/libwxbase32u.a")
            set(DEFAULT_WX_ROOT "${_root}")
            break()
        endif()
    endforeach()
endif()

set(WX_ROOT "${DEFAULT_WX_ROOT}" CACHE PATH "Path to prebuilt MinGW static wxWidgets source/build tree")
option(USE_FETCHCONTENT_WX "Download and statically build wxWidgets 3.2.6 via FetchContent when WX_ROOT is unavailable" OFF)

# Detect prebuilt MinGW static wxWidgets library directory
set(WX_LIB_DIR "")
if(WX_ROOT AND NOT FORCE_PORTABLE_WX)
    foreach(_cand IN ITEMS
        "${WX_ROOT}/lib/gcc_lib"
        "${WX_ROOT}/lib/gcc_x64_lib")
        if(EXISTS "${_cand}/libwxbase32u.a" AND EXISTS "${_cand}/mswu/wx/setup.h")
            set(WX_LIB_DIR "${_cand}")
            break()
        endif()
    endforeach()
endif()

if(NOT WX_LIB_DIR AND NOT USE_FETCHCONTENT_WX)
    message(STATUS "Prebuilt MinGW static wxWidgets not found under WX_ROOT='${WX_ROOT}'. Enabling USE_FETCHCONTENT_WX=ON.")
    set(USE_FETCHCONTENT_WX ON CACHE BOOL "" FORCE)
endif()

# Generate embedded Reference Manual C++ header from docs/REFERENCE_MANUAL*.md at build time
set(EMBEDDED_MANUAL_HPP "${CMAKE_CURRENT_BINARY_DIR}/generated/embedded_manual.hpp")
add_custom_command(
    OUTPUT "${EMBEDDED_MANUAL_HPP}"
    COMMAND "${CMAKE_COMMAND}"
        "-DIN_JA=${CMAKE_CURRENT_SOURCE_DIR}/docs/REFERENCE_MANUAL.md"
        "-DIN_EN=${CMAKE_CURRENT_SOURCE_DIR}/docs/REFERENCE_MANUAL_EN.md"
        "-DOUT_HPP=${EMBEDDED_MANUAL_HPP}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_manual.cmake"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/docs/REFERENCE_MANUAL.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/docs/REFERENCE_MANUAL_EN.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_manual.cmake"
    COMMENT "Embedding Reference Manual (JA/EN) into C++ header"
    VERBATIM
)

# Core VNA library (pure C++17 + Win32 API only)
add_library(vna_core STATIC
    src/axis_format.cpp
    src/json_mini.cpp
    src/cal_kit.cpp
    src/trl_cal.cpp
    src/vna_math.cpp
    src/vna_state.cpp
    src/manual_render.cpp
    src/serial_win32.cpp
    src/nanovna_v2.cpp
    "${EMBEDDED_MANUAL_HPP}"
)
target_include_directories(vna_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
)
if(WIN32)
    target_link_libraries(vna_core PUBLIC setupapi)
endif()
target_compile_options(vna_core PRIVATE -O2 -Wall -Wextra -finput-charset=UTF-8 -fexec-charset=UTF-8)

# MCP server library (pure C++17 JSON-RPC + vna_core, no GUI dependency)
add_library(vna_mcp_core STATIC
    src/mcp_server.cpp
)
target_include_directories(vna_mcp_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(vna_mcp_core PUBLIC vna_core)
target_compile_options(vna_mcp_core PRIVATE -O2 -Wall -Wextra -finput-charset=UTF-8 -fexec-charset=UTF-8)

# GUI application (build/NanoLiteVNA.exe)
set_source_files_properties(
    resources/app.rc
    PROPERTIES OBJECT_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/app_icon.ico;${CMAKE_CURRENT_SOURCE_DIR}/resources/app.manifest;${CMAKE_CURRENT_SOURCE_DIR}/src/app_version.hpp"
)
add_executable(NanoLiteVNA WIN32
    src/main.cpp
    src/i18n.cpp
    src/plot_panel.cpp
    src/cal_dialog.cpp
    src/manual_dialog.cpp
    src/main_frame.cpp
    resources/app.rc
)
target_include_directories(NanoLiteVNA PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(NanoLiteVNA PRIVATE vna_core)
target_compile_options(NanoLiteVNA PRIVATE
    -O2 -Wall -Wextra
    -finput-charset=UTF-8 -fexec-charset=UTF-8
    -D_UNICODE -DUNICODE -D__WXMSW__
)
target_link_options(NanoLiteVNA PRIVATE
    -static -static-libgcc -static-libstdc++ -mwindows
)

if(USE_FETCHCONTENT_WX)
    include(FetchContent)
    # Compatibility with CMake 4.x when configuring wxWidgets 3.2.6 (cmake_minimum_required 3.0)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)
    set(wxBUILD_SHARED OFF CACHE BOOL "" FORCE)
    set(wxBUILD_SAMPLES OFF CACHE BOOL "" FORCE)
    set(wxBUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(wxBUILD_DEMOS OFF CACHE BOOL "" FORCE)
    set(wxBUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
    set(wxBUILD_INSTALL OFF CACHE BOOL "" FORCE)
    set(wxBUILD_PRECOMP OFF CACHE STRING "" FORCE)
    set(wxUSE_LIBPNG builtin CACHE STRING "" FORCE)
    set(wxUSE_ZLIB builtin CACHE STRING "" FORCE)
    set(wxUSE_LIBJPEG builtin CACHE STRING "" FORCE)
    set(wxUSE_LIBTIFF builtin CACHE STRING "" FORCE)
    set(wxUSE_EXPAT builtin CACHE STRING "" FORCE)
    set(wxUSE_REGEX builtin CACHE STRING "" FORCE)
    set(wxUSE_NANOSVG builtin CACHE STRING "" FORCE)
    # Build only modules required by NanoLiteVNA (base, core, adv, html) for fast portable builds
    set(wxUSE_HTML ON CACHE BOOL "" FORCE)
    set(wxUSE_AUI OFF CACHE BOOL "" FORCE)
    set(wxUSE_PROPGRID OFF CACHE BOOL "" FORCE)
    set(wxUSE_RIBBON OFF CACHE BOOL "" FORCE)
    set(wxUSE_RICHTEXT OFF CACHE BOOL "" FORCE)
    set(wxUSE_WEBVIEW OFF CACHE BOOL "" FORCE)
    set(wxUSE_STC OFF CACHE BOOL "" FORCE)
    set(wxUSE_XRC OFF CACHE BOOL "" FORCE)
    set(wxUSE_MEDIACTRL OFF CACHE BOOL "" FORCE)
    set(wxUSE_OPENGL OFF CACHE BOOL "" FORCE)
    set(wxUSE_DEBUGREPORT OFF CACHE BOOL "" FORCE)
    set(wxUSE_WEBREQUEST OFF CACHE BOOL "" FORCE)

    set(_WX_FETCH_URL "https://github.com/wxWidgets/wxWidgets/releases/download/v3.2.6/wxWidgets-3.2.6.tar.bz2")
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/toolchain_cache/wxWidgets-3.2.6.tar.bz2")
        file(TO_CMAKE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/toolchain_cache/wxWidgets-3.2.6.tar.bz2" _WX_LOCAL_ARCHIVE)
        set(_WX_FETCH_URL "${_WX_LOCAL_ARCHIVE}")
        message(STATUS "Using offline cached wxWidgets archive: ${_WX_FETCH_URL}")
    elseif(DEFINED ENV{NANOLITE_WX_ARCHIVE} AND EXISTS "$ENV{NANOLITE_WX_ARCHIVE}")
        file(TO_CMAKE_PATH "$ENV{NANOLITE_WX_ARCHIVE}" _WX_LOCAL_ARCHIVE)
        set(_WX_FETCH_URL "${_WX_LOCAL_ARCHIVE}")
        message(STATUS "Using bootstrapped wxWidgets archive: ${_WX_FETCH_URL}")
    endif()

    FetchContent_Declare(
        wxWidgets
        URL "${_WX_FETCH_URL}"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(wxWidgets)
    target_link_libraries(NanoLiteVNA PRIVATE wx::html wx::core wx::base gdiplus msimg32 imm32)
else()
    message(STATUS "Using prebuilt MinGW static wxWidgets from: ${WX_ROOT} (${WX_LIB_DIR})")
    target_include_directories(NanoLiteVNA PRIVATE
        "${WX_LIB_DIR}/mswu"
        "${WX_ROOT}/include"
    )
    target_link_directories(NanoLiteVNA PRIVATE "${WX_LIB_DIR}")
    target_link_libraries(NanoLiteVNA PRIVATE
        wxmsw32u_html
        wxmsw32u_core
        wxbase32u
        wxpng
        wxjpeg
        wxtiff
        wxzlib
        wxregexu
        wxexpat
        gdiplus
        uxtheme
        uuid
        oleacc
        comctl32
        ole32
        oleaut32
        rpcrt4
        shell32
        shlwapi
        comdlg32
        winspool
        winmm
        msimg32
        imm32
        gdi32
        user32
        advapi32
        version
        ws2_32
        wininet
        setupapi
        kernel32
    )
endif()

# Standalone static console MCP server (build/NanoLiteVNA_MCP.exe)
add_executable(NanoLiteVNA_MCP src/mcp_main.cpp resources/app.rc)
target_compile_definitions(NanoLiteVNA_MCP PRIVATE NANOLITE_IS_MCP)
target_link_libraries(NanoLiteVNA_MCP PRIVATE vna_mcp_core)
target_compile_options(NanoLiteVNA_MCP PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-O2 -Wall -Wextra -finput-charset=UTF-8 -fexec-charset=UTF-8>)
target_link_options(NanoLiteVNA_MCP PRIVATE -static -static-libgcc -static-libstdc++)

# Unit & Hardware Test Executable (build/vna_core_tests.exe)
enable_testing()
add_executable(vna_core_tests tests/test_vna_core.cpp)
target_link_libraries(vna_core_tests PRIVATE vna_mcp_core)
target_compile_options(vna_core_tests PRIVATE -O2 -Wall -Wextra -finput-charset=UTF-8 -fexec-charset=UTF-8)
target_link_options(vna_core_tests PRIVATE -static -static-libgcc -static-libstdc++)
add_test(NAME vna_core_unit_tests COMMAND vna_core_tests)

# Automated Distribution ZIP Package (dist/NanoLite_VNA_Suite_win64.zip)
# Unzipped executables remain directly in build/ (NanoLiteVNA.exe & NanoLiteVNA_MCP.exe).
set(DIST_ZIP_PATH "${CMAKE_CURRENT_SOURCE_DIR}/dist/NanoLite_VNA_Suite_win64.zip")
add_custom_command(
    OUTPUT "${DIST_ZIP_PATH}"
    COMMAND "${CMAKE_COMMAND}"
        "-DSRC_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DBIN_DIR=${CMAKE_CURRENT_BINARY_DIR}"
        "-DGUI_EXE=$<TARGET_FILE:NanoLiteVNA>"
        "-DMCP_EXE=$<TARGET_FILE:NanoLiteVNA_MCP>"
        "-DOUT_ZIP=${DIST_ZIP_PATH}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/package_dist.cmake"
    DEPENDS
        NanoLiteVNA
        NanoLiteVNA_MCP
        "${CMAKE_CURRENT_SOURCE_DIR}/README.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
        "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/docs/REFERENCE_MANUAL.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/docs/REFERENCE_MANUAL_EN.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/docs/MCP_SERVER.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/calkits/Keysight_85031B_APC7.calkit.json"
        "${CMAKE_CURRENT_SOURCE_DIR}/calkits/Keysight_85032F_TypeN_50.calkit.json"
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/package_dist.cmake"
    COMMENT "Creating release package dist/NanoLite_VNA_Suite_win64.zip"
    VERBATIM
)
add_custom_target(package_dist ALL DEPENDS "${DIST_ZIP_PATH}")

# Automated Standalone Builder ZIP Package (dist/NanoLite_VNA_Suite_builder.zip)
# Allows building on recipient Windows x64 PCs even without MinGW-w64 or CMake installed.
file(GLOB _BUILDER_DEPS_SRC CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/*"
    "${CMAKE_CURRENT_SOURCE_DIR}/calkits/*.calkit.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/*.cmake"
    "${CMAKE_CURRENT_SOURCE_DIR}/scripts/*.ps1"
)
set(BUILDER_ZIP_PATH "${CMAKE_CURRENT_SOURCE_DIR}/dist/NanoLite_VNA_Suite_builder.zip")
add_custom_command(
    OUTPUT "${BUILDER_ZIP_PATH}"
    COMMAND "${CMAKE_COMMAND}"
        "-DSRC_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DBIN_DIR=${CMAKE_CURRENT_BINARY_DIR}"
        "-DOUT_ZIP=${BUILDER_ZIP_PATH}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/package_builder.cmake"
    DEPENDS
        ${_BUILDER_DEPS_SRC}
        "${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt"
        "${CMAKE_CURRENT_SOURCE_DIR}/build.bat"
        "${CMAKE_CURRENT_SOURCE_DIR}/setup_and_build.bat"
        "${CMAKE_CURRENT_SOURCE_DIR}/prepare_offline_cache.bat"
        "${CMAKE_CURRENT_SOURCE_DIR}/README.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/AGENTS.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
        "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/docs/BUILDER_GUIDE.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/docs/REFERENCE_MANUAL.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/docs/REFERENCE_MANUAL_EN.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/docs/MCP_SERVER.md"
    COMMENT "Creating standalone builder package dist/NanoLite_VNA_Suite_builder.zip"
    VERBATIM
)
add_custom_target(package_builder ALL DEPENDS "${BUILDER_ZIP_PATH}")
