# Pinned dependencies, cloned once into <sdk>/third_party and shared by every game.
find_package(Git REQUIRED)

function(mist_dep out name tag url)
  set(dir "${MIST_SDK}/third_party/${name}-${tag}")
  if(NOT EXISTS "${dir}")
    message(STATUS "mist: fetching ${name} ${tag}")
    # Clone beside the final path and rename, so an interrupted clone is never used.
    file(REMOVE_RECURSE "${dir}.tmp")
    execute_process(
      COMMAND ${GIT_EXECUTABLE} -c advice.detachedHead=false clone --quiet --depth 1 --branch ${tag} ${url} "${dir}.tmp"
      COMMAND_ERROR_IS_FATAL ANY)
    file(RENAME "${dir}.tmp" "${dir}")
  endif()
  set(${out} "${dir}" PARENT_SCOPE)
endfunction()

mist_dep(VKH_DIR  vulkan-headers vulkan-sdk-1.4.370.0 https://github.com/KhronosGroup/Vulkan-Headers)
mist_dep(VOLK_DIR volk           vulkan-sdk-1.4.370.0 https://github.com/zeux/volk)
mist_dep(VMA_DIR  vma            v3.5.0               https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator)
mist_dep(GLM_DIR  glm            1.0.3                https://github.com/g-truc/glm)
mist_dep(CGLTF_DIR cgltf         v1.15                https://github.com/jkuhlmann/cgltf)

# Use the system SDL when it is new enough (3.4 has the PNG loader), else build it.
if(NOT ANDROID)
  find_package(SDL3 3.4 QUIET CONFIG)
endif()
if(NOT SDL3_FOUND)
  mist_dep(SDL_DIR sdl release-3.4.22 https://github.com/libsdl-org/SDL)
  enable_language(C)
  add_subdirectory("${SDL_DIR}" "${CMAKE_BINARY_DIR}/sdl" EXCLUDE_FROM_ALL SYSTEM)
endif()
