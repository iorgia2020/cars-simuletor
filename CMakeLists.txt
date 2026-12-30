cmake_minimum_required(VERSION 3.22)
project(GreeceCarSimulator VERSION 0.26.1 LANGUAGES C CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

if(NOT WIN32)
    message(FATAL_ERROR "The engine renders with DirectX 12 and builds for Windows only. On Linux use the toolchain file cmake/mingw-w64.cmake.")
endif()
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# The program must start on a PC without Visual Studio: the C++ runtime goes into the .exe
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(MSVC)
    add_compile_options(/utf-8 /MP)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
    add_compile_options(-msse4.2 -mpopcnt)
endif()
add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)

# ---------------------------------------------------------------- libraries
set(TP ${CMAKE_SOURCE_DIR}/third_party)

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_AUDIO OFF CACHE BOOL "" FORCE)
set(SDL_RENDER OFF CACHE BOOL "" FORCE)
set(SDL_GPU OFF CACHE BOOL "" FORCE)
set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(${TP}/SDL EXCLUDE_FROM_ALL)

set(DOUBLE_PRECISION ON CACHE BOOL "" FORCE)
set(GENERATE_DEBUG_SYMBOLS OFF CACHE BOOL "" FORCE)
set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF CACHE BOOL "" FORCE)
set(USE_AVX OFF CACHE BOOL "" FORCE)
set(USE_AVX2 OFF CACHE BOOL "" FORCE)
set(USE_LZCNT OFF CACHE BOOL "" FORCE)
set(USE_TZCNT OFF CACHE BOOL "" FORCE)
set(USE_F16C OFF CACHE BOOL "" FORCE)
set(USE_FMADD OFF CACHE BOOL "" FORCE)
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(ENABLE_OBJECT_STREAM OFF CACHE BOOL "" FORCE)
set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(JPH_USE_DX12 OFF CACHE BOOL "" FORCE)
set(JPH_USE_VK OFF CACHE BOOL "" FORCE)
set(JPH_USE_CPU_COMPUTE OFF CACHE BOOL "" FORCE)
add_subdirectory(${TP}/JoltPhysics/Build ${CMAKE_BINARY_DIR}/jolt EXCLUDE_FROM_ALL)

# OpenAL Soft is LGPL and therefore stays a separate, replaceable DLL
set(LIBTYPE SHARED CACHE STRING "" FORCE)
set(ALSOFT_UTILS OFF CACHE BOOL "" FORCE)
set(ALSOFT_EXAMPLES OFF CACHE BOOL "" FORCE)
set(ALSOFT_TESTS OFF CACHE BOOL "" FORCE)
set(ALSOFT_INSTALL OFF CACHE BOOL "" FORCE)
set(ALSOFT_STATIC_LIBGCC ON CACHE BOOL "" FORCE)
set(ALSOFT_STATIC_STDCXX ON CACHE BOOL "" FORCE)
set(ALSOFT_STATIC_WINPTHREAD ON CACHE BOOL "" FORCE)
set(ALSOFT_NO_UID_DEFS OFF CACHE BOOL "" FORCE)
add_subdirectory(${TP}/openal-soft EXCLUDE_FROM_ALL)

file(GLOB ZSTD_SRC ${TP}/zstd/lib/common/*.c ${TP}/zstd/lib/decompress/*.c)
add_library(zstddec STATIC ${ZSTD_SRC})
target_compile_definitions(zstddec PRIVATE ZSTD_DISABLE_ASM=1)
target_include_directories(zstddec PUBLIC ${TP}/zstd/lib)

file(GLOB WEBP_SRC ${TP}/libwebp/src/dec/*.c ${TP}/libwebp/src/dsp/*.c ${TP}/libwebp/src/utils/*.c)
add_library(webpdec STATIC ${WEBP_SRC})
target_include_directories(webpdec PUBLIC ${TP}/libwebp ${TP}/libwebp/src)

# Opus, for the voices: only what decodes is linked
file(GLOB OPUS_SRC ${TP}/opus/celt/*.c ${TP}/opus/silk/*.c ${TP}/opus/silk/float/*.c ${TP}/opus/src/*.c)
list(FILTER OPUS_SRC EXCLUDE REGEX "_demo|opus_compare|dump_modes")
add_library(opusdec STATIC ${OPUS_SRC})
target_compile_definitions(opusdec PRIVATE OPUS_BUILD USE_ALLOCA HAVE_LRINT HAVE_LRINTF PACKAGE_VERSION="1.5.2")
target_include_directories(opusdec PUBLIC ${TP}/opus/include PRIVATE ${TP}/opus/celt ${TP}/opus/silk ${TP}/opus/silk/float ${TP}/opus)

add_library(imgui STATIC
    ${TP}/imgui/imgui.cpp ${TP}/imgui/imgui_draw.cpp ${TP}/imgui/imgui_tables.cpp ${TP}/imgui/imgui_widgets.cpp
    ${TP}/imgui/backends/imgui_impl_sdl3.cpp)
target_include_directories(imgui PUBLIC ${TP}/imgui ${TP}/imgui/backends)
target_link_libraries(imgui PUBLIC SDL3::SDL3-static)

file(GLOB MESHOPT_SRC ${TP}/meshoptimizer/*.cpp)
add_library(meshopt STATIC ${MESHOPT_SRC})
target_include_directories(meshopt PUBLIC ${TP}/meshoptimizer)

# ---------------------------------------------------------------- the engine
file(GLOB_RECURSE GAME_SRC CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cpp ${CMAKE_SOURCE_DIR}/src/*.h)
add_executable(GreeceCarSimulator WIN32 ${GAME_SRC} ${CMAKE_SOURCE_DIR}/src/app.rc)
source_group(TREE ${CMAKE_SOURCE_DIR}/src FILES ${GAME_SRC})
target_include_directories(GreeceCarSimulator PRIVATE
    ${CMAKE_SOURCE_DIR}/shaders
    ${CMAKE_SOURCE_DIR}/src ${TP}/DirectX-Headers/include/directx ${TP}/DirectX-Headers/include ${TP}/stb ${TP}/JoltPhysics ${TP}/openal-soft/include)
target_link_libraries(GreeceCarSimulator PRIVATE
    SDL3::SDL3-static Jolt OpenAL imgui zstddec webpdec opusdec meshopt d3d12 dxgi dxguid user32 shell32 ole32 dbghelp winmm ws2_32 iphlpapi winhttp)
target_compile_definitions(GreeceCarSimulator PRIVATE
    GAME_VERSION="${PROJECT_VERSION}" $<$<CONFIG:Debug>:GAME_DEBUG=1>)
if(MSVC)
    target_compile_options(GreeceCarSimulator PRIVATE /W3 /fp:fast)
else()
    target_compile_options(GreeceCarSimulator PRIVATE -Wall -Wno-unused-function -Wno-unknown-pragmas -Wno-misleading-indentation -fno-math-errno)
    target_link_options(GreeceCarSimulator PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# ---------------------------------------------------------------- a room without a game, for a computer that is always on
add_executable(GreeceCarServer ${CMAKE_SOURCE_DIR}/server/main.cpp ${CMAKE_SOURCE_DIR}/src/online/Socket.cpp ${CMAKE_SOURCE_DIR}/src/online/Server.cpp)
target_include_directories(GreeceCarServer PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(GreeceCarServer PRIVATE ws2_32 iphlpapi)
if(NOT MSVC)
    target_link_options(GreeceCarServer PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# ---------------------------------------------------------------- shaders: HLSL -> DXIL
set(GAME_DIR ${CMAKE_SOURCE_DIR}/game)            # the folder that is shipped
find_package(Python3 COMPONENTS Interpreter)
file(GLOB SHADERS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/shaders/*.hlsl ${CMAKE_SOURCE_DIR}/shaders/*.hlsli ${CMAKE_SOURCE_DIR}/shaders/shaders.txt)
if(Python3_FOUND)
    add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/shaders.stamp
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/build_shaders.py ${GAME_DIR}/data/shaders
        COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_BINARY_DIR}/shaders.stamp
        DEPENDS ${SHADERS} ${CMAKE_SOURCE_DIR}/tools/build_shaders.py COMMENT "Compiling shaders" VERBATIM)
    add_custom_target(shaders DEPENDS ${CMAKE_BINARY_DIR}/shaders.stamp)
    add_dependencies(GreeceCarSimulator shaders)
endif()

# ---------------------------------------------------------------- put the program next to its data
set_target_properties(GreeceCarSimulator PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY ${GAME_DIR})
add_custom_command(TARGET GreeceCarSimulator POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${GAME_DIR}
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:GreeceCarSimulator> ${GAME_DIR}/GreeceCarSimulator$<$<CONFIG:Debug>:_debug>.exe
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:OpenAL> ${GAME_DIR}/OpenAL32.dll)
add_custom_command(TARGET GreeceCarServer POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:GreeceCarServer> ${GAME_DIR}/GreeceCarServer.exe)
