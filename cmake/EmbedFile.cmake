# cmake -DIN=<binary file> -DOUT=<header> -DNAME=<C identifier> -P EmbedFile.cmake
#
# Writes the file as a constexpr byte array, so shaders ship inside the executable.

file(READ "${IN}" hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
file(WRITE "${OUT}"
    "// Generated from ${IN}; do not edit.\n"
    "#pragma once\n"
    "#include <cstddef>\n"
    "namespace f2d_shaders\n{\n"
    "inline constexpr unsigned char ${NAME}[] = {${bytes}};\n"
    "inline constexpr std::size_t ${NAME}_SIZE = sizeof(${NAME});\n"
    "}\n")
