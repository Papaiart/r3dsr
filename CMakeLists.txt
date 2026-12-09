cmake_minimum_required(VERSION 3.16)

project(R3DSR
    VERSION 0.2.0
    DESCRIPTION "R3DSR - a portable C99 software rasterizer with OBJ, Quake .map and IQM loaders"
    LANGUAGES C
)

# R3DSR builds on its own (libraries, demo, tests) or as a subdirectory of an application,
# e.g. a git submodule: add_subdirectory(r3dsr), then link r3dsr::r3dsr (and r3dsr::model for the loaders).
#
# The UI is UI3DSR (https://github.com/Papaiart/ui3dsr), a library of its own with an R3DSR backend. The showcase
# draws its captions and menus with it: CMake downloads it the first time it configures (the commit below, checked
# against its hash). To build it from a copy you already have instead: -DFETCHCONTENT_SOURCE_DIR_UI3DSR=path/to/ui3dsr

if(CMAKE_VERSION VERSION_LESS 3.21) # PROJECT_IS_TOP_LEVEL came with 3.21
    string(COMPARE EQUAL "${CMAKE_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}" PROJECT_IS_TOP_LEVEL)
endif()
option(R3DSR_BUILD_DEMO "Build r3dsr_demo, the benchmark scene" ${PROJECT_IS_TOP_LEVEL})
option(R3DSR_BUILD_TESTS "Build the test programs and register them with CTest" ${PROJECT_IS_TOP_LEVEL})
option(R3DSR_BUILD_EXAMPLES "Build r3dsr_showcase, which renders the README pictures" ${PROJECT_IS_TOP_LEVEL})
set(R3DSR_UI3DSR_COMMIT 538451b385628ba6cbc10820747cade2118df232 CACHE INTERNAL "The UI3DSR commit the demos use")
set(R3DSR_UI3DSR_SHA256 21a17826872a2c1f81d73175331ee85b7729bcac14fa03cdfe29e200e0103889 CACHE INTERNAL "Its archive's SHA-256")
set(R3DSR_TEST_IQM "" CACHE FILEPATH
    "Optional real IQM file (mrfixit.iqm from github.com/lsalzman/iqm, demo/) the tests check the IQM conventions against")

function(r3dsr_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
endfunction()

# The renderer and the particle emitters: no allocation, no I/O, only libc.
add_library(r3dsr STATIC r3dsr.c r3dsr.h r3dsr_particles.c r3dsr_particles.h)
add_library(r3dsr::r3dsr ALIAS r3dsr)
target_include_directories(r3dsr PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(r3dsr PUBLIC c_std_99)
if(NOT MSVC)
    target_link_libraries(r3dsr PUBLIC m)
endif()
r3dsr_warnings(r3dsr)

# The loaders: OBJ + MTL, Quake .map, IQM with skinning. Allocate through R3DSR_REALLOC / R3DSR_FREE.
add_library(r3dsr_model STATIC
    r3dsr_model.h
    r3dsr_model_internal.h
    r3dsr_model.c
    r3dsr_obj.c
    r3dsr_map.c
    r3dsr_iqm.c
)
add_library(r3dsr::model ALIAS r3dsr_model)
target_link_libraries(r3dsr_model PUBLIC r3dsr)
r3dsr_warnings(r3dsr_model)

if(R3DSR_BUILD_DEMO)
    add_executable(r3dsr_demo demo.c)
    target_link_libraries(r3dsr_demo PRIVATE r3dsr)
    r3dsr_warnings(r3dsr_demo)
endif()

if(R3DSR_BUILD_EXAMPLES)
    include(FetchContent)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW) # extracted files get the time they were extracted
    endif()
    FetchContent_Declare(ui3dsr
        URL https://github.com/Papaiart/ui3dsr/archive/${R3DSR_UI3DSR_COMMIT}.zip
        URL_HASH SHA256=${R3DSR_UI3DSR_SHA256}
    )
    FetchContent_MakeAvailable(ui3dsr) # as a subproject UI3DSR builds its libraries, the R3DSR backend with this R3DSR
    add_executable(r3dsr_showcase examples/showcase.c)
    target_link_libraries(r3dsr_showcase PRIVATE r3dsr_model ui3dsr::r3dsr)
    r3dsr_warnings(r3dsr_showcase)
endif()

if(R3DSR_BUILD_TESTS)
    enable_testing()
    add_executable(r3dsr_test_models tests/test_models.c)
    target_link_libraries(r3dsr_test_models PRIVATE r3dsr_model)
    set(R3DSR_TEST_OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/test_output)
    file(MAKE_DIRECTORY ${R3DSR_TEST_OUTPUT})
    add_test(NAME r3dsr_models
             COMMAND r3dsr_test_models ${CMAKE_CURRENT_SOURCE_DIR}/tests/assets ${R3DSR_TEST_OUTPUT} 1000
                     ${R3DSR_TEST_IQM})

    add_executable(r3dsr_test_effects tests/test_effects.c)
    target_link_libraries(r3dsr_test_effects PRIVATE r3dsr_model)
    add_test(NAME r3dsr_effects COMMAND r3dsr_test_effects ${R3DSR_TEST_OUTPUT})

    add_executable(r3dsr_test_lighting tests/test_lighting.c)
    target_link_libraries(r3dsr_test_lighting PRIVATE r3dsr_model)
    add_test(NAME r3dsr_lighting COMMAND r3dsr_test_lighting ${R3DSR_TEST_OUTPUT})

    add_executable(r3dsr_test_mipmaps tests/test_mipmaps.c)
    target_link_libraries(r3dsr_test_mipmaps PRIVATE r3dsr)
    add_test(NAME r3dsr_mipmaps COMMAND r3dsr_test_mipmaps ${R3DSR_TEST_OUTPUT})

    add_executable(r3dsr_test_fog tests/test_fog.c)
    target_link_libraries(r3dsr_test_fog PRIVATE r3dsr)
    add_test(NAME r3dsr_fog COMMAND r3dsr_test_fog ${R3DSR_TEST_OUTPUT})

    add_executable(r3dsr_test_bands tests/test_bands.c)
    target_link_libraries(r3dsr_test_bands PRIVATE r3dsr)
    add_test(NAME r3dsr_bands COMMAND r3dsr_test_bands ${R3DSR_TEST_OUTPUT})

    add_executable(r3dsr_test_lines tests/test_lines.c)
    target_link_libraries(r3dsr_test_lines PRIVATE r3dsr)
    add_test(NAME r3dsr_lines COMMAND r3dsr_test_lines ${R3DSR_TEST_OUTPUT})

    add_executable(r3dsr_test_culling tests/test_culling.c)
    target_link_libraries(r3dsr_test_culling PRIVATE r3dsr)
    add_test(NAME r3dsr_culling COMMAND r3dsr_test_culling ${R3DSR_TEST_OUTPUT})

    add_executable(r3dsr_test_images tests/test_images.c)
    target_link_libraries(r3dsr_test_images PRIVATE r3dsr)
    add_test(NAME r3dsr_images COMMAND r3dsr_test_images)

    add_executable(r3dsr_test_robustness tests/test_robustness.c)
    target_link_libraries(r3dsr_test_robustness PRIVATE r3dsr_model)
    add_test(NAME r3dsr_robustness COMMAND r3dsr_test_robustness ${R3DSR_TEST_OUTPUT})
endif()
