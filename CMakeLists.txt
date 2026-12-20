# Call of Duty 3 (Xbox 360), statically recompiled

cmake_minimum_required(VERSION 3.25)
project(cod3 LANGUAGES C CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# the SDK: sdk/ here, a checkout beside this repository, else downloaded
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/sdk/cmake/XexRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/sdk)
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../Xbox360XEX-Recomp/cmake/XexRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/../Xbox360XEX-Recomp)
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../Xbox360XEXRecomp/cmake/XexRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/../Xbox360XEXRecomp)
else()
    include(FetchContent)
    FetchContent_Declare(xex_sdk GIT_REPOSITORY https://github.com/TGP482/Xbox360XEX-Recomp.git GIT_TAG main)
    FetchContent_MakeAvailable(xex_sdk)
    set(SDK ${xex_sdk_SOURCE_DIR})
endif()
include(${SDK}/cmake/XexRecomp.cmake)
# src/d3d and src/xaudio replace the SDK's D3D HLE, renderer and XAudio HLE
list(FILTER XEX_RUNTIME_SOURCES EXCLUDE REGEX "/(xdk/d3d9|xdk/xaudio|gpu/d3d1[12]|gpu/vulkan)\\.cpp$")
# gyro aiming reads the controllers through SDL
set_source_files_properties(src/common/gyro.cpp PROPERTIES INCLUDE_DIRECTORIES "${sdl3_SOURCE_DIR}/include")

file(GLOB XEX_HOST_SOURCES CONFIGURE_DEPENDS src/*/*.cpp)
list(FILTER XEX_HOST_SOURCES EXCLUDE REGEX "/src/(game|mp)/")

# partitions as each config sets them; no game.toml yet: build.bat writes it with xex_symbols, the change reconfigures
foreach(image game mp)
    set(PARTITIONS_${image} 8)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS config/${image}.toml)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/config/${image}.toml)
        file(STRINGS config/${image}.toml parts REGEX "^partitions *=")
        string(REGEX MATCH "[0-9]+" PARTITIONS_${image} "${parts}")
    endif()
endforeach()

# single player, the one build.bat starts
add_xex_image(CoD3 default.xex game.toml ${PARTITIONS_game} game)
# multiplayer, which single player's main menu starts
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/assets/codmp_xenonf.xex)
    add_xex_image(CoD3mp codmp_xenonf.xex mp.toml ${PARTITIONS_mp} mp)
endif()

# build_info.h for the version resource, rewritten only when the commit changes
find_package(Git QUIET)
set(BUILD_INFO ${CMAKE_CURRENT_BINARY_DIR}/build_info.h)
add_custom_target(build_info
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_CURRENT_SOURCE_DIR} -DOUT=${BUILD_INFO} -DGIT=${GIT_EXECUTABLE}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/build_info.cmake
    BYPRODUCTS ${BUILD_INFO}
    VERBATIM)
# the recorded shader and pipeline lists ship inside the exe
set(SHADER_LISTS ${CMAKE_CURRENT_SOURCE_DIR}/src/d3d/pipeline_list.bin ${CMAKE_CURRENT_SOURCE_DIR}/src/d3d/shader_list.bin)
set_source_files_properties(src/common/version.rc PROPERTIES
    INCLUDE_DIRECTORIES ${CMAKE_CURRENT_BINARY_DIR}
    OBJECT_DEPENDS "${BUILD_INFO};${SHADER_LISTS}")
foreach(target CoD3 CoD3mp)
    if(TARGET ${target})
        target_sources(${target} PRIVATE src/common/version.rc)
        add_dependencies(${target} build_info)
    endif()
endforeach()
