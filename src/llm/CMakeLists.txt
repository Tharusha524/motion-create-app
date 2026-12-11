# cf_llm: the local language-model helper for the Story Studio's AI writer
# (TD-027). Built only when llama.cpp (static, CPU) is available; the editor
# works without it.
enable_language(C) # the llama package asks for a C standard
find_package(llama CONFIG REQUIRED PATHS "${CF_LLAMA_DIR}/lib/cmake/llama" NO_DEFAULT_PATH)

add_executable(cf_llm main.cpp)
set_target_properties(cf_llm PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
target_link_libraries(cf_llm PRIVATE Qt6::Core llama)
if(MSVC)
    # llama.h and ggml.h are third-party headers.
    target_compile_options(cf_llm PRIVATE /W3 /wd4996)
endif()
