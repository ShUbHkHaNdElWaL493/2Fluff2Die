# One static library per engine system: include/<name>/ + src/<name>/
#
#   f2d_add_module(core DEPS logger LIBS glm::glm)
#
# DEPS are other f2d modules; a module may only #include headers from itself and
# from its DEPS (transitively). f2d_check_layers enforces that rule on every build.

define_property(GLOBAL PROPERTY F2D_MODULES BRIEF_DOCS "f2d modules" FULL_DOCS "f2d modules")

function(f2d_add_module name)
    cmake_parse_arguments(M "" "" "DEPS;LIBS" ${ARGN})

    file(GLOB_RECURSE sources CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/src/${name}/*.cpp")
    file(GLOB_RECURSE headers CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/include/${name}/*.hpp")
    if(NOT sources)
        message(FATAL_ERROR "f2d module '${name}' has no sources in src/${name}/")
    endif()

    add_library(f2d_${name} STATIC ${sources} ${headers})
    add_library(f2d::${name} ALIAS f2d_${name})
    target_include_directories(f2d_${name} PUBLIC "${CMAKE_SOURCE_DIR}/include")
    target_link_libraries(f2d_${name} PUBLIC f2d_options)

    # Allowed include set = own deps + everything they may include
    set(allowed "")
    foreach(dep IN LISTS M_DEPS)
        if(NOT TARGET f2d_${dep})
            message(FATAL_ERROR "f2d module '${name}' depends on '${dep}', which is not defined yet "
                                "(declare modules bottom-up)")
        endif()
        target_link_libraries(f2d_${name} PUBLIC f2d_${dep})
        get_property(dep_allowed GLOBAL PROPERTY F2D_ALLOWED_${dep})
        list(APPEND allowed ${dep} ${dep_allowed})
    endforeach()
    list(REMOVE_DUPLICATES allowed)

    if(M_LIBS)
        target_link_libraries(f2d_${name} PUBLIC ${M_LIBS})
    endif()

    set_property(GLOBAL PROPERTY F2D_ALLOWED_${name} "${allowed}")
    set_property(GLOBAL APPEND PROPERTY F2D_MODULES ${name})
endfunction()

# Writes the layer rules and adds the f2d_check_layers target (runs on every build)
function(f2d_add_layer_check)
    get_property(modules GLOBAL PROPERTY F2D_MODULES)
    set(rules "set(F2D_MODULES \"${modules}\")\n")
    foreach(m IN LISTS modules)
        get_property(allowed GLOBAL PROPERTY F2D_ALLOWED_${m})
        string(APPEND rules "set(F2D_ALLOWED_${m} \"${allowed}\")\n")
    endforeach()
    file(WRITE "${CMAKE_BINARY_DIR}/f2d_layer_rules.cmake" "${rules}")

    add_custom_target(f2d_check_layers ALL
        COMMAND ${CMAKE_COMMAND}
            -DF2D_SOURCE_DIR=${CMAKE_SOURCE_DIR}
            -DF2D_RULES=${CMAKE_BINARY_DIR}/f2d_layer_rules.cmake
            -P "${CMAKE_SOURCE_DIR}/cmake/CheckLayers.cmake"
        COMMENT "Checking module layering"
        VERBATIM
    )
    foreach(m IN LISTS modules)
        add_dependencies(f2d_${m} f2d_check_layers)
    endforeach()
endfunction()
