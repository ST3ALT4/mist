include("${MIST_SDK}/cmake/deps.cmake")

find_program(SLANGC slangc HINTS /opt/slang/bin "$ENV{VULKAN_SDK}/bin" REQUIRED)

# Compiles shaders/<name>.slang into <name>.spv.h, which defines <name>_spv.
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/shaders")
set(shader_headers)
function(mist_shader name)
  set(out "${CMAKE_CURRENT_BINARY_DIR}/shaders/${name}.spv.h")
  add_custom_command(
    OUTPUT "${out}"
    COMMAND ${SLANGC} "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${name}.slang"
            -target spirv -profile spirv_1_5 -fvk-use-entrypoint-name
            -matrix-layout-column-major -warnings-as-errors all
            -source-embed-style u32 -source-embed-name ${name}_spv -o "${out}" -depfile "${out}.d"
    DEPENDS "shaders/${name}.slang"
    DEPFILE "${out}.d" # the modules it imports
    COMMENT "slangc ${name}.slang"
    VERBATIM)
  set(shader_headers ${shader_headers} "${out}" PARENT_SCOPE)
endfunction()
mist_shader(mesh)
mist_shader(overlay)
mist_shader(sprite)

add_library(mist STATIC
  src/animation.cpp
  src/app.cpp
  src/assets.cpp
  src/camera.cpp
  src/collision.cpp
  src/components.cpp
  src/gltf.cpp
  src/glyph_atlas.cpp
  src/gpu.cpp
  src/input.cpp
  src/light_math.cpp
  src/lighting.cpp
  src/mesh_pass.cpp
  src/overlay_pass.cpp
  src/pipeline.cpp
  src/pointers.cpp
  src/renderer.cpp
  src/shapes.cpp
  src/sprite_pass.cpp
  src/stb_impl.cpp
  src/swapchain.cpp
  src/text.cpp
  src/textures.cpp
  src/ui.cpp
  src/vk_impl.cpp
  ${shader_headers})
target_compile_features(mist PUBLIC cxx_std_20)
target_include_directories(mist PUBLIC include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/shaders")
target_include_directories(mist SYSTEM PUBLIC "${GLM_DIR}")
target_include_directories(mist SYSTEM PRIVATE "${VKH_DIR}/include" "${VOLK_DIR}" "${VMA_DIR}/include" "${CGLTF_DIR}")
target_include_directories(mist SYSTEM PRIVATE "${STB_DIR}")
target_compile_definitions(mist
  PUBLIC GLM_FORCE_DEPTH_ZERO_TO_ONE
  PRIVATE VK_NO_PROTOTYPES $<$<CONFIG:Debug>:MIST_VALIDATION>)
target_link_libraries(mist PUBLIC SDL3::SDL3 PRIVATE ${CMAKE_DL_LIBS})
if(NOT MSVC)
  target_compile_options(mist PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
endif()
