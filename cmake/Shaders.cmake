# GLSL -> SPIR-V at build time, embedded in the binary.
#
#   f2d_compile_shaders(f2d_render sprite.vert sprite.frag)
#
# Sources are read from <repo>/shaders/. Each one becomes the header
# "shaders/<name>_<stage>_spv.hpp" (include path: <build>/generated) holding
# f2d_shaders::<NAME>_<STAGE>_SPV and ..._SPV_SIZE. SDL_GPU runs Vulkan on every OS (see
# docs/ARCHITECTURE.md 1.3), so SPIR-V is the only format needed.

find_program(F2D_GLSLC glslc
    HINTS "$ENV{VULKAN_SDK}/bin" "$ENV{VULKAN_SDK}/Bin")
if(NOT F2D_GLSLC)
    message(FATAL_ERROR
        "glslc (the GLSL -> SPIR-V compiler) was not found.\n"
        "  Linux:   sudo apt install glslc\n"
        "  Windows: install the Vulkan SDK (https://vulkan.lunarg.com) and open a new shell\n"
        "  macOS:   brew install shaderc")
endif()

function(f2d_compile_shaders target)
    set(out_dir "${CMAKE_BINARY_DIR}/generated/shaders")
    file(MAKE_DIRECTORY "${out_dir}")

    set(headers "")
    foreach(shader IN LISTS ARGN)
        set(input "${CMAKE_SOURCE_DIR}/shaders/${shader}")
        string(MAKE_C_IDENTIFIER "${shader}" id)             # sprite.vert -> sprite_vert
        string(TOUPPER "${id}_SPV" symbol)                   # SPRITE_VERT_SPV
        set(spirv "${out_dir}/${shader}.spv")
        set(header "${out_dir}/${id}_spv.hpp")

        add_custom_command(
            OUTPUT "${header}"
            COMMAND "${F2D_GLSLC}" -O -o "${spirv}" "${input}"
            COMMAND ${CMAKE_COMMAND} -DIN=${spirv} -DOUT=${header} -DNAME=${symbol}
                    -P "${CMAKE_SOURCE_DIR}/cmake/EmbedFile.cmake"
            DEPENDS "${input}" "${CMAKE_SOURCE_DIR}/cmake/EmbedFile.cmake"
            COMMENT "Compiling shader ${shader}"
            VERBATIM)
        list(APPEND headers "${header}")
    endforeach()

    target_sources(${target} PRIVATE ${headers})
    target_include_directories(${target} PRIVATE "${CMAKE_BINARY_DIR}/generated")
endfunction()
