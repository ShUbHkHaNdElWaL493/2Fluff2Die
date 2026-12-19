# cmake -DF2D_SOURCE_DIR=<repo> -DF2D_RULES=<rules file> -P CheckLayers.cmake
#
# Fails if a module includes a header from a module outside its allowed set.
# Every folder directly under include/ counts as a module, even before it is
# registered, so a new system can't be included before its dependencies are declared.

cmake_minimum_required(VERSION 3.24)

include("${F2D_RULES}")

file(GLOB include_dirs LIST_DIRECTORIES true RELATIVE "${F2D_SOURCE_DIR}/include" "${F2D_SOURCE_DIR}/include/*")
set(all_modules "")
foreach(d IN LISTS include_dirs)
    if(IS_DIRECTORY "${F2D_SOURCE_DIR}/include/${d}")
        list(APPEND all_modules ${d})
    endif()
endforeach()

set(violations "")
foreach(m IN LISTS F2D_MODULES)
    set(allowed ${m} ${F2D_ALLOWED_${m}})
    file(GLOB_RECURSE files
        "${F2D_SOURCE_DIR}/include/${m}/*.hpp" "${F2D_SOURCE_DIR}/include/${m}/*.h"
        "${F2D_SOURCE_DIR}/src/${m}/*.cpp"     "${F2D_SOURCE_DIR}/src/${m}/*.hpp")
    foreach(f IN LISTS files)
        file(STRINGS "${f}" lines REGEX "^[ \t]*#[ \t]*include[ \t]*\"[A-Za-z0-9_]+/")
        foreach(line IN LISTS lines)
            string(REGEX MATCH "\"([A-Za-z0-9_]+)/" _ "${line}")
            set(target_module "${CMAKE_MATCH_1}")
            if(target_module IN_LIST all_modules AND NOT target_module IN_LIST allowed)
                file(RELATIVE_PATH rel "${F2D_SOURCE_DIR}" "${f}")
                string(STRIP "${line}" line)
                string(APPEND violations
                    "  ${rel}: ${line}\n"
                    "    module '${m}' may only include: ${allowed}\n")
            endif()
        endforeach()
    endforeach()
endforeach()

if(violations)
    message(FATAL_ERROR "Layering violation(s):\n${violations}"
        "Add the dependency in CMakeLists.txt (f2d_add_module ... DEPS) if it is intended.")
endif()
