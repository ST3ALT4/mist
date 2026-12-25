include("${MIST_SDK}/cmake/deps.cmake")

include("${MIST_SDK}/cmake/shaders.cmake")

# What every game contains: the engine's own look, and what puts a picture on the screen.
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/shaders")
set(shader_headers)
foreach(shader "lit mesh" "lit sprite" "enlarge effect" "overlay")
  separate_arguments(shader)
  string(REPLACE ";" "_" name "${shader}") # defines <name>_spv
  set(out "${CMAKE_CURRENT_BINARY_DIR}/shaders/${name}.spv.h")
  list(POP_FRONT shader file kind)
  if(NOT kind)
    set(source "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${file}.slang")
  elseif(kind STREQUAL "effect")
    mist_join_shader(source effect "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${file}.effect.slang")
  else()
    mist_join_shader(source ${kind} "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${file}.surface.slang")
  endif()
  mist_compile_shader("${out}" "${source}" "" -source-embed-style u32 -source-embed-name ${name}_spv)
  list(APPEND shader_headers "${out}")
endforeach()

find_package(Threads REQUIRED) # miniaudio

add_library(mist STATIC
  src/animation.cpp
  src/app.cpp
  src/assets.cpp
  src/attached.cpp
  src/audio.cpp
  src/audio_output.cpp
  src/camera.cpp
  src/canvas.cpp
  src/collision.cpp
  src/components.cpp
  src/effect_pass.cpp
  src/engine.cpp
  src/gltf.cpp
  src/glyph_atlas.cpp
  src/gpu.cpp
  src/input.cpp
  src/input_state.cpp
  src/library.cpp
  src/light_math.cpp
  src/lighting.cpp
  src/log.cpp
  src/mesh_pass.cpp
  src/miniaudio_impl.cpp
  src/overlay_pass.cpp
  src/pipeline.cpp
  src/pointers.cpp
  src/renderer.cpp
  src/scene.cpp
  src/settings.cpp
  src/settings_buffer.cpp
  src/shader_watch.cpp
  src/shapes.cpp
  src/sprite_pass.cpp
  src/stb_impl.cpp
  src/style_shaders.cpp
  src/swapchain.cpp
  src/text.cpp
  src/textures.cpp
  src/triangles.cpp
  src/ui.cpp
  src/vk_impl.cpp
  src/window.cpp
  ${shader_headers})
target_compile_features(mist PUBLIC cxx_std_20)
target_include_directories(mist PUBLIC include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/shaders")
target_include_directories(mist SYSTEM PUBLIC "${GLM_DIR}")
target_include_directories(mist SYSTEM PRIVATE "${VKH_DIR}/include" "${VOLK_DIR}" "${VMA_DIR}/include" "${CGLTF_DIR}"
  "${MINIAUDIO_DIR}" "${STB_DIR}")
target_compile_definitions(mist
  PUBLIC GLM_FORCE_DEPTH_ZERO_TO_ONE
  PRIVATE VK_NO_PROTOTYPES MA_NO_RESOURCE_MANAGER MA_NO_GENERATION $<$<CONFIG:Debug>:MIST_VALIDATION>)
# Games do not get to see SDL.
target_link_libraries(mist PRIVATE SDL3::SDL3 Threads::Threads ${CMAKE_DL_LIBS})
if(NOT MSVC)
  target_compile_options(mist PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
  # Its FLAC decoder relies on integers wrapping round when a file is damaged.
  set_source_files_properties(src/miniaudio_impl.cpp PROPERTIES COMPILE_OPTIONS -fwrapv)
endif()

# The platform's entry point (main, or SDL_main on Android). Compiled into each game rather
# than the library, so that it is always linked in.
add_library(mist_entry OBJECT src/entry.cpp)
target_link_libraries(mist_entry PRIVATE mist SDL3::SDL3)
