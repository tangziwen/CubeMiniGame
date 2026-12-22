cmake_minimum_required(VERSION 3.12)

if(POLICY CMP0091)
    cmake_policy(SET CMP0091 NEW)
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type")
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS
        Debug Release RelWithDebInfo MinSizeRel)
endif()

project(CubeMiniGame)

include(CTest)
option(CUBEENGINE_BUILD_CLIENT "Build the graphical game client" ON)
option(CUBEENGINE_USE_VULKAN "Build Vulkan backend" ON)
option(CUBEENGINE_USE_OPENGL "Build OpenGL backend" ON)
option(CUBEENGINE_USE_PYTHON_SCRIPTING "Build Python scripting support" ON)
option(CUBEENGINE_USE_FMOD "Build FMOD audio support" ON)
option(CUBEENGINE_USE_SOLOUD "Build SoLoud audio support" ON)
option(CUBEENGINE_BUILD_BULLET_FROM_SOURCE "Build Bullet from checked-in source" ON)

add_subdirectory(CubeEngine/EngineSrc/Tina)
add_subdirectory(CubeEngine/Application/TinaCli)

if(BUILD_TESTING)
    add_executable(TinaTests Tests/TinaTests.cpp)
    target_link_libraries(TinaTests PRIVATE Tina)
    add_test(NAME TinaTests COMMAND TinaTests)
    add_test(NAME TinaCliLegacyScript COMMAND TinaCli run "${CMAKE_CURRENT_SOURCE_DIR}/TinaTest/test.tina")
    set_tests_properties(TinaCliLegacyScript PROPERTIES PASS_REGULAR_EXPRESSION "120")
    set(TINA_TEST_BYTECODE "${CMAKE_CURRENT_BINARY_DIR}/tina-test-$<CONFIG>.tinac")
    add_test(NAME TinaCliCompileBytecode COMMAND TinaCli compile "${CMAKE_CURRENT_SOURCE_DIR}/TinaTest/test.tina"
        -o "${TINA_TEST_BYTECODE}")
    set_tests_properties(TinaCliCompileBytecode PROPERTIES FIXTURES_SETUP TinaBytecode)
    add_test(NAME TinaCliRunBytecode COMMAND TinaCli run "${TINA_TEST_BYTECODE}")
    set_tests_properties(TinaCliRunBytecode PROPERTIES FIXTURES_REQUIRED TinaBytecode PASS_REGULAR_EXPRESSION "120")
    add_test(NAME TinaCliDisasmBytecode COMMAND TinaCli disasm "${TINA_TEST_BYTECODE}")
    set_tests_properties(TinaCliDisasmBytecode PROPERTIES FIXTURES_REQUIRED TinaBytecode
        PASS_REGULAR_EXPRESSION "call r[0-9]+, r[0-9]+, r[0-9]+, 2")
endif()

if(NOT CUBEENGINE_BUILD_CLIENT)
    set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT TinaCli)
    return()
endif()

set(CUBE_CLIENT_TARGET CubeClient)

include(cmake/PrebuiltTargets.cmake)
include(cmake/ThirdPartyTargets.cmake)

# ------------------------------------------------------------------------------
# Engine and Application are built as separate static libraries.
# Each subdirectory lists its own source files explicitly.
# Target names:
#   CubeEngine - engine static library
#   CubeGame   - application/game static library
#   CubeClient - final executable
# ------------------------------------------------------------------------------
add_subdirectory(CubeEngine/EngineSrc)
add_subdirectory(CubeEngine/Application)

# ------------------------------------------------------------------------------
# Main executable
# ------------------------------------------------------------------------------
add_executable(${CUBE_CLIENT_TARGET} CubeEngine/main.cpp)

if(WIN32)
    # Client and engine tests share the preset's per-configuration output directory.
    file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/RuntimeDlls.txt" CUBE_RUNTIME_DLLS)
    list(REMOVE_ITEM CUBE_RUNTIME_DLLS dxcompiler.dll)
    list(TRANSFORM CUBE_RUNTIME_DLLS PREPEND "${CUBEENGINE_LIBVC_DIR}/")
    list(APPEND CUBE_RUNTIME_DLLS "$<TARGET_FILE:thirdparty_dxc>")
    set(CUBE_RUNTIME_DIR "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>")
    add_custom_target(CubeRuntimeDlls
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CUBE_RUNTIME_DIR}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CUBE_RUNTIME_DLLS} "${CUBE_RUNTIME_DIR}"
        DEPENDS ${CUBE_RUNTIME_DLLS}
        VERBATIM
    )
    add_dependencies(CubeEngine CubeRuntimeDlls)
endif()

set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT ${CUBE_CLIENT_TARGET})

target_compile_features(${CUBE_CLIENT_TARGET} PRIVATE cxx_std_17)

target_include_directories(${CUBE_CLIENT_TARGET}
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/CubeEngine
)

# ------------------------------------------------------------------------------
# The executable only depends on the application target; engine and third-party
# dependencies are expressed by their owning targets.
# ------------------------------------------------------------------------------
target_link_libraries(${CUBE_CLIENT_TARGET}
    PRIVATE
        CubeGame
)

# ------------------------------------------------------------------------------
# Compiler options
# ------------------------------------------------------------------------------
if(MSVC)
    target_compile_options(${CUBE_CLIENT_TARGET} PRIVATE /utf-8)
endif()

if(BUILD_TESTING)
    add_executable(AssetSearchPathTests Tests/AssetSearchPathTests.cpp)
    target_link_libraries(AssetSearchPathTests PRIVATE CubeEngine)
    if(MSVC)
        target_compile_options(AssetSearchPathTests PRIVATE /utf-8)
    endif()
    add_test(NAME AssetSearchPathTests COMMAND AssetSearchPathTests)
    add_test(NAME ProjectAssetPaths COMMAND AssetSearchPathTests
        "MatLibs/ModelPBR.matdef" "HLSL/TSAA_f.hlsl")

    add_executable(GUILayoutTests Tests/GUILayoutTests.cpp)
    target_compile_features(GUILayoutTests PRIVATE cxx_std_17)
    target_link_libraries(GUILayoutTests PRIVATE CubeEngine)
    add_test(NAME GUILayoutTests COMMAND GUILayoutTests)

    add_executable(BuilderInteractionTests Tests/BuilderInteractionTests.cpp)
    target_compile_features(BuilderInteractionTests PRIVATE cxx_std_17)
    target_include_directories(BuilderInteractionTests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/CubeEngine
        ${CMAKE_CURRENT_SOURCE_DIR}/CubeEngine/Application
    )
    target_link_libraries(BuilderInteractionTests PRIVATE CubeGame)
    if(MSVC)
        target_compile_options(BuilderInteractionTests PRIVATE /utf-8)
    endif()
    add_test(NAME BuilderInteractionTests COMMAND BuilderInteractionTests)

    add_executable(TerrainSeamTests Tests/TerrainSeamTests.cpp)
    target_compile_features(TerrainSeamTests PRIVATE cxx_std_17)
    target_link_libraries(TerrainSeamTests PRIVATE CubeEngine)
    if(MSVC)
        target_compile_options(TerrainSeamTests PRIVATE /utf-8)
    endif()
    add_test(NAME TerrainSeamTests COMMAND TerrainSeamTests)

    add_executable(RenderGraphTests Tests/RenderGraphTests.cpp)
    target_compile_features(RenderGraphTests PRIVATE cxx_std_17)
    target_link_libraries(RenderGraphTests PRIVATE CubeEngine)
    if(MSVC)
        target_compile_options(RenderGraphTests PRIVATE /utf-8)
    endif()
    add_test(NAME RenderGraphTests COMMAND RenderGraphTests)
    add_test(NAME HiZTests COMMAND RenderGraphTests --hiz "${CMAKE_CURRENT_SOURCE_DIR}/Asset")
    add_test(NAME ModelMaterialTests COMMAND RenderGraphTests --model-materials)

    add_executable(HlslTests Tests/HlslTests.cpp Tests/HlslMatrixProbe.cpp)
    target_link_libraries(HlslTests PRIVATE CubeEngine)
    target_compile_features(HlslTests PRIVATE cxx_std_17)
    if(MSVC)
        target_compile_options(HlslTests PRIVATE /utf-8)
    endif()
    add_test(NAME HlslTests COMMAND HlslTests "${CMAKE_CURRENT_SOURCE_DIR}/Asset/HLSL")

    add_executable(TSAATests Tests/TSAATests.cpp)
    target_compile_features(TSAATests PRIVATE cxx_std_17)
    target_link_libraries(TSAATests PRIVATE CubeEngine)
    if(MSVC)
        target_compile_options(TSAATests PRIVATE /utf-8)
    endif()
    add_test(NAME TSAATests COMMAND TSAATests "${CMAKE_CURRENT_SOURCE_DIR}/Asset/HLSL/TSAA_f.hlsl")

    if(WIN32)
        set_tests_properties(AssetSearchPathTests BuilderInteractionTests TerrainSeamTests ModelMaterialTests
            PROPERTIES ENVIRONMENT "TMP=${CMAKE_CURRENT_BINARY_DIR}")
    endif()
endif()
