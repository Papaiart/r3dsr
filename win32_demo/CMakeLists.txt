cmake_minimum_required(VERSION 3.16)

# R3DSR Windows demo: a separate project that uses the engine from the outside, the way an application would.
#
#   cmake -S win32_demo -B win32_demo/build
#   cmake --build win32_demo/build --config Release
#   win32_demo/build/Release/r3dsr_win32_demo.exe
#
# R3DSR_ROOT points at the engine; by default the folder above this one. The panels are UI3DSR's, which CMake
# downloads the first time it configures (the commit set in the engine's CMakeLists.txt, checked against its hash);
# to use a copy you already have instead: -DFETCHCONTENT_SOURCE_DIR_UI3DSR=path/to/ui3dsr

project(R3DSR_Win32Demo LANGUAGES C)

if(NOT WIN32)
    message(FATAL_ERROR "The R3DSR Windows demo needs Windows (Win32 + GDI).")
endif()

set(R3DSR_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." CACHE PATH "Folder of the R3DSR engine (the one with r3dsr.h)")
add_subdirectory(${R3DSR_ROOT} r3dsr) # as a subproject R3DSR builds only its libraries

include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW) # extracted files get the time they were extracted
endif()
FetchContent_Declare(ui3dsr
    URL https://github.com/Papaiart/ui3dsr/archive/${R3DSR_UI3DSR_COMMIT}.zip
    URL_HASH SHA256=${R3DSR_UI3DSR_SHA256}
)
FetchContent_MakeAvailable(ui3dsr) # after R3DSR: its R3DSR backend is built with this R3DSR

add_executable(r3dsr_win32_demo WIN32 main.c)
target_link_libraries(r3dsr_win32_demo PRIVATE r3dsr::model ui3dsr::r3dsr user32 gdi32 dwmapi)
target_include_directories(r3dsr_win32_demo PRIVATE ${R3DSR_ROOT}/support) # r3dsr_bmp.h for screenshots
if(MSVC)
    target_compile_options(r3dsr_win32_demo PRIVATE /W4)
    target_compile_definitions(r3dsr_win32_demo PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(r3dsr_win32_demo PRIVATE -Wall -Wextra)
endif()

# The level and the model come from the engine's own example assets, copied next to the exe.
add_custom_command(TARGET r3dsr_win32_demo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:r3dsr_win32_demo>/assets
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${R3DSR_ROOT}/examples/assets/showcase.map
            ${R3DSR_ROOT}/tests/assets/suzanne.obj
            $<TARGET_FILE_DIR:r3dsr_win32_demo>/assets
)
