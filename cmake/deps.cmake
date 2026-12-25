# Pinned dependencies, cloned once and shared by every game and every version of the
# engine. `mist` passes MIST_DEPS, the third_party/ of the checkout it belongs to.
if(NOT MIST_DEPS)
  set(MIST_DEPS "${MIST_SDK}/third_party")
endif()
find_package(Git REQUIRED)

# `tag` is a tag, or a full commit id for projects that have none.
function(mist_dep out name tag url)
  set(dir "${MIST_DEPS}/${name}-${tag}")
  if(NOT EXISTS "${dir}")
    message(STATUS "mist: fetching ${name} ${tag}")
    # Fetch beside the final path and rename, so an interrupted fetch is never used.
    file(REMOVE_RECURSE "${dir}.tmp")
    foreach(step "init --quiet" "fetch --quiet --depth 1 ${url} ${tag}" "checkout --quiet FETCH_HEAD")
      separate_arguments(step)
      file(MAKE_DIRECTORY "${dir}.tmp")
      execute_process(
        COMMAND ${GIT_EXECUTABLE} -c advice.detachedHead=false ${step}
        WORKING_DIRECTORY "${dir}.tmp" COMMAND_ERROR_IS_FATAL ANY)
    endforeach()
    file(RENAME "${dir}.tmp" "${dir}")
  endif()
  set(${out} "${dir}" PARENT_SCOPE)
endfunction()

mist_dep(VKH_DIR  vulkan-headers vulkan-sdk-1.4.370.0 https://github.com/KhronosGroup/Vulkan-Headers)
mist_dep(VOLK_DIR volk           vulkan-sdk-1.4.370.0 https://github.com/zeux/volk)
mist_dep(VMA_DIR  vma            v3.5.0               https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator)
mist_dep(GLM_DIR  glm            1.0.3                https://github.com/g-truc/glm)
mist_dep(CGLTF_DIR cgltf         v1.15                https://github.com/jkuhlmann/cgltf)
mist_dep(MINIAUDIO_DIR miniaudio 0.11.26 https://github.com/mackron/miniaudio)
mist_dep(STB_DIR  stb 21866938dc8288aec83f31bb02e655a0d3847cd7 https://github.com/nothings/stb)

# Use the system SDL when it is new enough (3.4 has the PNG loader), else build it.
if(NOT ANDROID)
  find_package(SDL3 3.4 QUIET CONFIG GLOBAL)
endif()
if(NOT SDL3_FOUND)
  mist_dep(SDL_DIR sdl release-3.4.22 https://github.com/libsdl-org/SDL)
  enable_language(C)
  add_subdirectory("${SDL_DIR}" "${CMAKE_BINARY_DIR}/sdl" EXCLUDE_FROM_ALL SYSTEM)
endif()
