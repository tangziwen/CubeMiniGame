add_executable(TinaCli main.cpp)
target_link_libraries(TinaCli PRIVATE Tina)
set_target_properties(TinaCli PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}"
    VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
)
if(MSVC)
    target_compile_options(TinaCli PRIVATE /utf-8)
endif()
