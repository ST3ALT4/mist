include("${ENG_SDK}/cmake/deps.cmake")

find_program(SLANGC slangc HINTS /opt/slang/bin "$ENV{VULKAN_SDK}/bin" REQUIRED)

set(sprite_h "${CMAKE_CURRENT_BINARY_DIR}/shaders/sprite.spv.h")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/shaders")
add_custom_command(
  OUTPUT "${sprite_h}"
  COMMAND ${SLANGC} "${CMAKE_CURRENT_SOURCE_DIR}/shaders/sprite.slang"
          -target spirv -profile spirv_1_5 -fvk-use-entrypoint-name
          -matrix-layout-column-major -warnings-as-errors all
          -source-embed-style u32 -source-embed-name sprite_spv -o "${sprite_h}"
  DEPENDS shaders/sprite.slang
  COMMENT "slangc sprite.slang"
  VERBATIM)

add_library(eng STATIC
  src/animation.cpp
  src/app.cpp
  src/collision.cpp
  src/components.cpp
  src/gpu.cpp
  src/renderer.cpp
  src/shapes.cpp
  src/sprite_pass.cpp
  src/swapchain.cpp
  src/textures.cpp
  src/vk_impl.cpp
  "${sprite_h}")
target_compile_features(eng PUBLIC cxx_std_20)
target_include_directories(eng PUBLIC include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/shaders")
target_include_directories(eng SYSTEM PUBLIC "${GLM_DIR}")
target_include_directories(eng SYSTEM PRIVATE "${VKH_DIR}/include" "${VOLK_DIR}" "${VMA_DIR}/include")
target_compile_definitions(eng
  PUBLIC GLM_FORCE_DEPTH_ZERO_TO_ONE
  PRIVATE VK_NO_PROTOTYPES $<$<CONFIG:Debug>:ENG_VALIDATION>)
target_link_libraries(eng PUBLIC SDL3::SDL3 PRIVATE ${CMAKE_DL_LIBS})
if(NOT MSVC)
  target_compile_options(eng PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
endif()
