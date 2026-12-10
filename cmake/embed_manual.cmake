# Embeds docs/REFERENCE_MANUAL.md and docs/REFERENCE_MANUAL_EN.md into a C++17 header
# without requiring Python or any external scripting runtime.

if(NOT DEFINED IN_JA OR NOT DEFINED IN_EN OR NOT DEFINED OUT_HPP)
    message(FATAL_ERROR "embed_manual.cmake requires IN_JA, IN_EN, and OUT_HPP")
endif()

file(READ "${IN_JA}" HEX_JA HEX)
file(READ "${IN_EN}" HEX_EN HEX)

string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," BYTES_JA "${HEX_JA}")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," BYTES_EN "${HEX_EN}")

get_filename_component(OUT_DIR "${OUT_HPP}" DIRECTORY)
file(MAKE_DIRECTORY "${OUT_DIR}")

file(WRITE "${OUT_HPP}"
"#pragma once\n"
"#include <string>\n\n"
"namespace vna {\n\n"
"inline std::string getEmbeddedReferenceManualUtf8(bool english) {\n"
"    static const unsigned char kManualJa[] = { ${BYTES_JA} 0x00 };\n"
"    static const unsigned char kManualEn[] = { ${BYTES_EN} 0x00 };\n"
"    if (english) {\n"
"        return std::string(reinterpret_cast<const char*>(kManualEn), sizeof(kManualEn) - 1);\n"
"    }\n"
"    return std::string(reinterpret_cast<const char*>(kManualJa), sizeof(kManualJa) - 1);\n"
"}\n\n"
"}  // namespace vna\n"
)
