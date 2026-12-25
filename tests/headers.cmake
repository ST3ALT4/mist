# Games must not come to depend on what the engine is made with, or it could never change:
#   cmake -DENGINE=<engine directory> -P headers.cmake
file(GLOB headers "${ENGINE}/include/mist/*.h")
foreach(header ${headers})
  file(STRINGS "${header}" found REGEX "SDL|Vk[A-Z]|[Vv]ulkan|ma_[a-z]|miniaudio|stb")
  if(found)
    message(SEND_ERROR "${header} shows the inside of the engine: ${found}")
  endif()
endforeach()

# SDL is used only where the engine meets the system.
set(platform app.h app.cpp assets.cpp entry.cpp input.h input.cpp log.cpp shader_watch.cpp window.cpp)
file(GLOB sources "${ENGINE}/src/*.h" "${ENGINE}/src/*.cpp")
foreach(source ${sources})
  get_filename_component(name "${source}" NAME)
  file(STRINGS "${source}" found REGEX "#include <SDL3")
  if(found AND NOT name IN_LIST platform)
    message(SEND_ERROR "${name} uses SDL, which belongs into: ${platform}")
  endif()
endforeach()
