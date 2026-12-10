# Packages NanoLiteVNA.exe, NanoLiteVNA_MCP.exe, documentation, and sample calibration kits
# into dist/NanoLite_VNA_Suite_win64.zip while keeping unzipped .exe files in build/.

if(NOT DEFINED SRC_DIR OR NOT DEFINED BIN_DIR OR NOT DEFINED GUI_EXE OR NOT DEFINED MCP_EXE OR NOT DEFINED OUT_ZIP)
    message(FATAL_ERROR "package_dist.cmake requires SRC_DIR, BIN_DIR, GUI_EXE, MCP_EXE, and OUT_ZIP")
endif()

set(STAGE_ROOT "${BIN_DIR}/_pkg_stage")
set(PKG_DIR "${STAGE_ROOT}/NanoLite_VNA_Suite")

file(REMOVE_RECURSE "${STAGE_ROOT}")
file(MAKE_DIRECTORY "${PKG_DIR}")
file(MAKE_DIRECTORY "${PKG_DIR}/docs")
file(MAKE_DIRECTORY "${PKG_DIR}/calkits")

get_filename_component(DIST_DIR "${OUT_ZIP}" DIRECTORY)
file(MAKE_DIRECTORY "${DIST_DIR}")

file(COPY "${GUI_EXE}" DESTINATION "${PKG_DIR}")
file(COPY "${MCP_EXE}" DESTINATION "${PKG_DIR}")
file(COPY
    "${SRC_DIR}/README.md"
    "${SRC_DIR}/LICENSE"
    "${SRC_DIR}/THIRD_PARTY_NOTICES.md"
    DESTINATION "${PKG_DIR}"
)
file(COPY
    "${SRC_DIR}/docs/REFERENCE_MANUAL.md"
    "${SRC_DIR}/docs/REFERENCE_MANUAL_EN.md"
    "${SRC_DIR}/docs/MCP_SERVER.md"
    DESTINATION "${PKG_DIR}/docs"
)
file(GLOB CALKIT_FILES "${SRC_DIR}/calkits/*.calkit.json")
if(CALKIT_FILES)
    file(COPY ${CALKIT_FILES} DESTINATION "${PKG_DIR}/calkits")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E tar cf "${OUT_ZIP}" --format=zip "NanoLite_VNA_Suite"
    WORKING_DIRECTORY "${STAGE_ROOT}"
    RESULT_VARIABLE TAR_RC
)

file(REMOVE_RECURSE "${STAGE_ROOT}")

if(NOT TAR_RC EQUAL 0)
    message(FATAL_ERROR "Failed to create distribution ZIP archive: ${OUT_ZIP} (rc=${TAR_RC})")
endif()
