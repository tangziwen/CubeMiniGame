get_filename_component(CUBEENGINE_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(CUBEENGINE_LIBVC_DIR "${CUBEENGINE_ROOT_DIR}/CubeEngine/libVC")

function(cubeengine_add_imported_library target_name library_name)
    set(library_path "${CUBEENGINE_LIBVC_DIR}/${library_name}.lib")
    if(NOT EXISTS "${library_path}")
        message(FATAL_ERROR "Missing prebuilt library for ${target_name}: ${library_path}")
    endif()

    add_library(${target_name} UNKNOWN IMPORTED GLOBAL)
    set_target_properties(${target_name} PROPERTIES
        IMPORTED_LOCATION "${library_path}"
    )
endfunction()

cubeengine_add_imported_library(thirdparty_freetype freetype)
set_target_properties(thirdparty_freetype PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${CUBEENGINE_ROOT_DIR}/external/FreeType"
)

cubeengine_add_imported_library(thirdparty_glfw3 glfw3)
set_target_properties(thirdparty_glfw3 PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${CUBEENGINE_ROOT_DIR}/external/GLFW3/include"
)

cubeengine_add_imported_library(thirdparty_glew glew32s)
set_target_properties(thirdparty_glew PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${CUBEENGINE_ROOT_DIR}/external/GLEW"
    INTERFACE_COMPILE_DEFINITIONS GLEW_STATIC
)

cubeengine_add_imported_library(thirdparty_vulkan vulkan-1)
set_target_properties(thirdparty_vulkan PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${CUBEENGINE_ROOT_DIR}/external/vulkan"
)

cubeengine_add_imported_library(thirdparty_spirv_cross_core spirv-cross-core)
set_target_properties(thirdparty_spirv_cross_core PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${CUBEENGINE_ROOT_DIR}/external/spirv_cross"
)

# The DXC distributed with the Windows SDK may lack the SPIR-V backend.
set(CUBEENGINE_DXC_DIR "" CACHE PATH "Extracted Microsoft DXC release with SPIR-V support")
if(NOT CUBEENGINE_DXC_DIR)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    include(FetchContent)
    FetchContent_Declare(cube_dxc
        URL https://github.com/microsoft/DirectXShaderCompiler/releases/download/v1.8.2505.1/dxc_2025_07_14.zip
        URL_HASH SHA256=9ad895a6b039e3a8f8c22a1009f866800b840a74b50db9218d13319e215ea8a4
    )
    FetchContent_MakeAvailable(cube_dxc)
    set(CUBEENGINE_DXC_DIR "${cube_dxc_SOURCE_DIR}")
endif()
add_library(thirdparty_dxc SHARED IMPORTED GLOBAL)
set_target_properties(thirdparty_dxc PROPERTIES
    IMPORTED_IMPLIB "${CUBEENGINE_DXC_DIR}/lib/x64/dxcompiler.lib"
    IMPORTED_LOCATION "${CUBEENGINE_DXC_DIR}/bin/x64/dxcompiler.dll"
    INTERFACE_INCLUDE_DIRECTORIES "${CUBEENGINE_DXC_DIR}/inc"
)

cubeengine_add_imported_library(thirdparty_python python314)
set_target_properties(thirdparty_python PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${CUBEENGINE_ROOT_DIR}/external/Python/include"
)

cubeengine_add_imported_library(thirdparty_fmod fmodex_vc)
set_target_properties(thirdparty_fmod PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${CUBEENGINE_ROOT_DIR}/external/FMod"
)

cubeengine_add_imported_library(thirdparty_soloud soloud_static)
set_target_properties(thirdparty_soloud PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${CUBEENGINE_ROOT_DIR}/external/SoLoud/include"
)

cubeengine_add_imported_library(thirdparty_box2d box2d)
set_target_properties(thirdparty_box2d PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${CUBEENGINE_ROOT_DIR}/external/box2d"
)

cubeengine_add_imported_library(thirdparty_zlib zlib)

cubeengine_add_imported_library(thirdparty_libpng libpng)

add_library(thirdparty_opengl INTERFACE)
target_link_libraries(thirdparty_opengl INTERFACE opengl32)

add_library(thirdparty_dbghelp INTERFACE)
target_link_libraries(thirdparty_dbghelp INTERFACE Dbghelp)
