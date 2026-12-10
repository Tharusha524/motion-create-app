qt_add_executable(CartoonForgeStudio WIN32
    main.cpp
)

set_target_properties(CartoonForgeStudio PROPERTIES
    OUTPUT_NAME "CartoonForgeStudio"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

target_link_libraries(CartoonForgeStudio PRIVATE cf_ui)

cf_deploy_qt(CartoonForgeStudio)
