cmake_minimum_required(VERSION 3.22)
project(BattleZoneRampage VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ---- Dependencies -----------------------------------------------------------
# Prebuilt SDKs are expected under libs/ (see README). Override with
# -DBZR_SFML_DIR=... / -DBZR_TGUI_DIR=... to use other installs.
set(BZR_SFML_DIR "${CMAKE_SOURCE_DIR}/libs/SFML-3.0.0" CACHE PATH "SFML 3.0.0 SDK root")
set(BZR_TGUI_DIR "${CMAKE_SOURCE_DIR}/libs/TGUI-1.10" CACHE PATH "TGUI 1.x SDK root")
set(SFML_DIR "${BZR_SFML_DIR}/lib/cmake/SFML")
set(TGUI_DIR "${BZR_TGUI_DIR}/lib/cmake/TGUI")

find_package(SFML 3.0 REQUIRED COMPONENTS Graphics Window Audio Network System Main CONFIG)
find_package(TGUI 1 REQUIRED CONFIG)

# ---- Warnings ---------------------------------------------------------------
set(BZR_WARNINGS -Wall -Wextra -Wshadow=local -Wno-missing-field-initializers)

# ---- Engine library: core + simulation + networking (no rendering) ----------
file(GLOB_RECURSE BZR_ENGINE_SOURCES CONFIGURE_DEPENDS
    src/core/*.cpp src/sim/*.cpp src/net/*.cpp)
add_library(bzr_engine STATIC ${BZR_ENGINE_SOURCES})
target_include_directories(bzr_engine PUBLIC src)
target_link_libraries(bzr_engine PUBLIC SFML::System SFML::Network SFML::Graphics)
if(WIN32)
    target_link_libraries(bzr_engine PUBLIC ws2_32)  # local adapter enumeration for room discovery
endif()
target_compile_options(bzr_engine PRIVATE ${BZR_WARNINGS})

# ---- Game executable --------------------------------------------------------
file(GLOB_RECURSE BZR_GAME_SOURCES CONFIGURE_DEPENDS
    src/client/*.cpp src/ui/*.cpp src/app/*.cpp)
add_executable(bzr src/main.cpp ${BZR_GAME_SOURCES})
target_link_libraries(bzr PRIVATE bzr_engine SFML::Graphics SFML::Window SFML::Audio TGUI::TGUI)
target_compile_options(bzr PRIVATE ${BZR_WARNINGS})
option(BZR_CONSOLE "Build the game with a console window (logs also go to bzr.log)" OFF)
if(WIN32)
    target_link_libraries(bzr PRIVATE SFML::Main)  # provides WinMain for the GUI subsystem
    if(NOT BZR_CONSOLE)
        set_target_properties(bzr PROPERTIES WIN32_EXECUTABLE ON)
    endif()
endif()

# ---- Tests ------------------------------------------------------------------
file(GLOB BZR_TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
add_executable(bzr_tests ${BZR_TEST_SOURCES})
target_link_libraries(bzr_tests PRIVATE bzr_engine SFML::Graphics SFML::Network)
target_compile_options(bzr_tests PRIVATE ${BZR_WARNINGS})

# ---- Output layout: bin/ with every runtime DLL next to the executables -----
foreach(tgt bzr bzr_tests)
    set_target_properties(${tgt} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/bin"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/bin"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/bin")
endforeach()

if(WIN32)
    file(GLOB BZR_SDK_DLLS "${BZR_SFML_DIR}/bin/*.dll" "${BZR_TGUI_DIR}/bin/*.dll")
    if(MINGW)
        get_filename_component(BZR_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(dll libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
            if(EXISTS "${BZR_MINGW_BIN}/${dll}")
                list(APPEND BZR_SDK_DLLS "${BZR_MINGW_BIN}/${dll}")
            endif()
        endforeach()
    endif()
    add_custom_command(TARGET bzr POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${BZR_SDK_DLLS} "${CMAKE_SOURCE_DIR}/bin"
        COMMENT "Copying runtime DLLs to bin/")
endif()

enable_testing()
add_test(NAME bzr_tests COMMAND bzr_tests WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# ---- Asset tool (not built by default): WAV -> Ogg Vorbis for music ----------
add_executable(bzr_wav2ogg EXCLUDE_FROM_ALL tools/wav2ogg.cpp)
target_link_libraries(bzr_wav2ogg PRIVATE SFML::Audio)
set_target_properties(bzr_wav2ogg PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/bin")
