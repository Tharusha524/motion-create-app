# cf_model3d: the optional 3D module (Phase 8, TD-033). Reads glTF 2.0
# models and draws them as cartoon pictures for 2D scenes. Our own code on
# Qt Gui only: no third-party 3D library. Models load on demand, when a
# scene first shows one.

add_library(cf_model3d STATIC
    Model.h             Model.cpp
    ModelRenderer.h     ModelRenderer.cpp
    ModelBuilder.h      ModelBuilder.cpp
)

target_include_directories(cf_model3d PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(cf_model3d PUBLIC Qt6::Core Qt6::Gui)
