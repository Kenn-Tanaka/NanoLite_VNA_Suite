# Packages a clean, self-bootstrapping source & build kit into
# dist/NanoLite_VNA_Suite_builder.zip so recipient Windows 10/11 x64 PCs can
# build NanoLiteVNA.exe and NanoLiteVNA_MCP.exe from source even without
# MinGW-w64, CMake, Ninja, or wxWidgets pre-installed.

if(NOT DEFINED SRC_DIR OR NOT DEFINED BIN_DIR OR NOT DEFINED OUT_ZIP)
    message(FATAL_ERROR "package_builder.cmake requires SRC_DIR, BIN_DIR, and OUT_ZIP")
endif()

set(STAGE_ROOT "${BIN_DIR}/_builder_stage")
set(PKG_DIR "${STAGE_ROOT}/NanoLite_VNA_Suite_builder")

file(REMOVE_RECURSE "${STAGE_ROOT}")
file(MAKE_DIRECTORY "${PKG_DIR}")
file(MAKE_DIRECTORY "${PKG_DIR}/cmake")
file(MAKE_DIRECTORY "${PKG_DIR}/scripts")
file(MAKE_DIRECTORY "${PKG_DIR}/src")
file(MAKE_DIRECTORY "${PKG_DIR}/resources")
file(MAKE_DIRECTORY "${PKG_DIR}/tests")
file(MAKE_DIRECTORY "${PKG_DIR}/calkits")
file(MAKE_DIRECTORY "${PKG_DIR}/docs")

get_filename_component(DIST_DIR "${OUT_ZIP}" DIRECTORY)
file(MAKE_DIRECTORY "${DIST_DIR}")

# Top-level build & documentation files
file(COPY
    "${SRC_DIR}/CMakeLists.txt"
    "${SRC_DIR}/build.bat"
    "${SRC_DIR}/setup_and_build.bat"
    "${SRC_DIR}/prepare_offline_cache.bat"
    "${SRC_DIR}/README.md"
    "${SRC_DIR}/AGENTS.md"
    "${SRC_DIR}/LICENSE"
    "${SRC_DIR}/THIRD_PARTY_NOTICES.md"
    DESTINATION "${PKG_DIR}"
)

# CMake helper scripts
file(GLOB CMAKE_SCRIPTS "${SRC_DIR}/cmake/*.cmake")
file(COPY ${CMAKE_SCRIPTS} DESTINATION "${PKG_DIR}/cmake")

# Portable toolchain bootstrap script
file(GLOB BOOTSTRAP_SCRIPTS "${SRC_DIR}/scripts/*.ps1")
file(COPY ${BOOTSTRAP_SCRIPTS} DESTINATION "${PKG_DIR}/scripts")

# Application C++17 sources & headers
file(GLOB SRC_FILES "${SRC_DIR}/src/*.hpp" "${SRC_DIR}/src/*.cpp")
file(COPY ${SRC_FILES} DESTINATION "${PKG_DIR}/src")

# Win32 resources (manifest, multi-resolution icon, .rc)
file(COPY
    "${SRC_DIR}/resources/app.rc"
    "${SRC_DIR}/resources/app.manifest"
    "${SRC_DIR}/resources/app_icon.ico"
    DESTINATION "${PKG_DIR}/resources"
)

# Unit & hardware test suite
file(COPY "${SRC_DIR}/tests/test_vna_core.cpp" DESTINATION "${PKG_DIR}/tests")

# Sample Keysight-compatible calibration kit JSON definitions
file(GLOB CALKIT_FILES "${SRC_DIR}/calkits/*.calkit.json")
if(CALKIT_FILES)
    file(COPY ${CALKIT_FILES} DESTINATION "${PKG_DIR}/calkits")
endif()

# Reference manuals (embedded at build time + user docs) & builder guide
file(COPY
    "${SRC_DIR}/docs/BUILDER_GUIDE.md"
    "${SRC_DIR}/docs/REFERENCE_MANUAL.md"
    "${SRC_DIR}/docs/REFERENCE_MANUAL_EN.md"
    "${SRC_DIR}/docs/MCP_SERVER.md"
    DESTINATION "${PKG_DIR}/docs"
)
if(EXISTS "${SRC_DIR}/docs/DEVELOPMENT_LOG.md")
    file(COPY "${SRC_DIR}/docs/DEVELOPMENT_LOG.md" DESTINATION "${PKG_DIR}/docs")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E tar cf "${OUT_ZIP}" --format=zip "NanoLite_VNA_Suite_builder"
    WORKING_DIRECTORY "${STAGE_ROOT}"
    RESULT_VARIABLE TAR_RC
)

file(REMOVE_RECURSE "${STAGE_ROOT}")

if(NOT TAR_RC EQUAL 0)
    message(FATAL_ERROR "Failed to create builder ZIP archive: ${OUT_ZIP} (rc=${TAR_RC})")
endif()
