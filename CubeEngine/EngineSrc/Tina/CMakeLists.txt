add_library(Tina STATIC
    TinaBytecode.cpp
    TinaBytecode.h
    TinaCompiler.cpp
    TinaCompiler.h
    TinaParser.cpp
    TinaParser.h
    TinaRunTime.cpp
    TinaRunTime.h
    TinaTokenizer.cpp
    TinaTokenizer.h
    TinaStorage.cpp
    TinaValue.cpp
    TinaValue.h
)
target_compile_features(Tina PUBLIC cxx_std_17)
get_filename_component(TINA_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
target_include_directories(Tina PUBLIC "${TINA_INCLUDE_DIR}")
if(MSVC)
    target_compile_options(Tina PRIVATE /utf-8)
endif()
