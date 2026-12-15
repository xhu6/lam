if(NOT DEFINED INPUT OR NOT DEFINED OUTPUT)
  message(FATAL_ERROR "embed_bitcode.cmake requires -DINPUT=<bitcode> and -DOUTPUT=<header>")
endif()

file(READ "${INPUT}" HEX HEX)
string(LENGTH "${HEX}" HEX_LENGTH)
math(EXPR BYTE_COUNT "${HEX_LENGTH} / 2")
string(REGEX REPLACE "(..)" "0x\\1," BYTE_LIST "${HEX}")

file(WRITE "${OUTPUT}"
  "// Generated from readback_runtime.cpp. Do not edit.\n"
  "namespace lam::codegen::runtime {\n"
  "inline constexpr unsigned char bitcode[] = {\n${BYTE_LIST}\n};\n"
  "inline constexpr unsigned long long bitcode_size = ${BYTE_COUNT}ULL;\n"
  "} // namespace lam::codegen::runtime\n")
